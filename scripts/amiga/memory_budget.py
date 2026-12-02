#!/usr/bin/env python3
"""memory_budget.py -- what the Amiga binary keeps for itself, before it has done anything.

Every static array in C is part of the program on the Amiga: SWOS2's hunks take it when the
binary loads and it stays taken until the game quits, whether the screen it belongs to is ever
opened or not. On the PC that costs nothing, so code written there sizes its buffers for the
worst case (128 KB for a list, 1024 rows "to be safe"). On an 8 MB A1200 the game has had
~1 MB of fast RAM left after loading since the SWOS United merge, and a career save is ~0.9 MB:
every such buffer comes straight out of what a career needs (2026-12-02, docs in the commit).
CHIP RAM is scarcer still: 2 MB for everything the custom chips read, of which the binary
already takes ~1.5 MB.

So this script reads the linked ELF and compares it with the record in
tests/amiga_memory_budget.txt:

  * the size of each region -- chip (BSSInChip), fast (code + data + bss);
  * every buffer of 16 KB or more, by source file and name.

It fails (exit 1) when a region grew by more than its slack, or a big buffer is new or grew,
and says which: then either make the buffer a heap block taken while its screen is open (see
src/united_challenges.c's challenge_mem) -- or, when it really must live for the whole game,
record it with --update and say why in the commit. Chip only for what the chips DMA.

  scripts/amiga/memory_budget.py [bin/SWOS2.elf] [--update] [--objdump PATH]

Makefile.amiga runs it after every link (a warning, not a stop).
"""
import os
import re
import shutil
import subprocess
import sys

BIG = 16 * 1024                   # a buffer this size or more is listed
GROW = 4 * 1024                   # a listed buffer may grow this much unremarked
SLACK = {"chip": 8 * 1024, "fast": 32 * 1024}
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
RECORD = os.path.join(ROOT, "tests", "amiga_memory_budget.txt")


def find_objdump(given):
    if given:
        return given
    for name in ("m68k-amiga-elf-objdump", "m68k-amiga-elf-objdump.exe"):
        p = shutil.which(name)
        if p:
            return p
    for p in (os.path.expanduser("~/tools/vscode-amiga-debug/bin/win32/opt/bin/m68k-amiga-elf-objdump.exe"),
              "/c/Users/A7126/tools/vscode-amiga-debug/bin/win32/opt/bin/m68k-amiga-elf-objdump.exe"):
        if os.path.exists(p):
            return p
    sys.exit("memory_budget: no m68k-amiga-elf-objdump on PATH (--objdump PATH)")


def region(section):
    if "MEMF_CHIP" in section or section.startswith("BSSInChip"):
        return "chip"
    if section in (".text", ".data", ".bss", ".rodata") or section.startswith((".text", ".data", ".bss", ".rodata")):
        return "fast"
    return None


def measure(elf, objdump):
    regions = {"chip": 0, "fast": 0}
    for line in subprocess.run([objdump, "-h", elf], capture_output=True, text=True, check=True).stdout.splitlines():
        m = re.match(r"\s*\d+\s+(\S+)\s+([0-9a-f]+)\s", line)
        if m and region(m.group(1)):
            regions[region(m.group(1))] += int(m.group(2), 16)
    bufs = []                          # (region, file, name, size)
    src = "?"
    for line in subprocess.run([objdump, "-t", elf], capture_output=True, text=True, check=True).stdout.splitlines():
        m = re.match(r"[0-9a-f]+ (.{7}) (\S+)\s+([0-9a-f]+) (.+)$", line)
        if not m:
            continue
        flags, section, size, name = m.group(1), m.group(2), int(m.group(3), 16), m.group(4).strip()
        if "f" in flags and "d" in flags:   # a source file: the statics after it are its own
            src = name
            continue
        if "O" not in flags or size < BIG or not region(section) or section.startswith(".text"):
            continue
        owner = src if flags[0] == "l" else "(global)"
        bufs.append((region(section), owner, re.sub(r"\.\d+$", "", name), size))
    return regions, bufs


def key(b):
    return f"{b[0]} {b[1]} {b[2]}"


def load_record():
    regions, bufs = {}, {}
    if not os.path.exists(RECORD):
        return None, None
    for line in open(RECORD, encoding="utf-8"):
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        f = line.split()
        if f[0] == "region":
            regions[f[1]] = int(f[2])
        elif f[0] == "buffer":
            bufs.setdefault(" ".join(f[1:4]), []).append(int(f[4]))
    return regions, bufs


def kb(n):
    return f"{n / 1024:.0f} KB"


def main():
    args = sys.argv[1:]
    update = "--update" in args
    objdump = None
    if "--objdump" in args:
        objdump = args[args.index("--objdump") + 1]
        del args[args.index("--objdump"):args.index("--objdump") + 2]
    args = [a for a in args if a != "--update"]
    elf = args[0] if args else os.path.join(ROOT, "bin", "SWOS2.elf")
    regions, bufs = measure(elf, find_objdump(objdump))

    if update:
        with open(RECORD, "w", encoding="utf-8", newline="\n") as out:
            out.write("# The Amiga binary's own memory (scripts/amiga/memory_budget.py --update).\n"
                      "# A new line here is memory every player loses for the whole game: say why in the commit.\n")
            for r in ("chip", "fast"):
                out.write(f"region {r} {regions[r]}    # {kb(regions[r])}\n")
            for b in sorted(bufs, key=lambda b: (b[0], -b[3], b[1], b[2])):
                out.write(f"buffer {key(b)} {b[3]}    # {kb(b[3])}\n")
        print(f"memory_budget: recorded chip {kb(regions['chip'])}, fast {kb(regions['fast'])}, "
              f"{len(bufs)} buffers >= {kb(BIG)} -> {os.path.relpath(RECORD, ROOT)}")
        return 0

    rec_regions, rec_bufs = load_record()
    if rec_regions is None:
        print(f"memory_budget: no record ({os.path.relpath(RECORD, ROOT)}); run with --update")
        return 1
    problems = []
    for r in ("chip", "fast"):
        was, now = rec_regions.get(r, 0), regions[r]
        if now > was + SLACK[r]:
            problems.append(f"{r.upper()} grew {kb(now - was)}: {kb(was)} -> {kb(now)}")
    seen = {}
    for b in sorted(bufs, key=lambda b: -b[3]):
        seen.setdefault(key(b), []).append(b[3])
    for k, sizes in seen.items():
        old = sorted(rec_bufs.get(k, []), reverse=True)
        for i, s in enumerate(sizes):
            if i >= len(old):
                problems.append(f"NEW {k.split()[0]} buffer {k.split()[1]}: {k.split()[2]} {kb(s)}")
            elif s > old[i] + GROW:
                problems.append(f"GREW {k.split()[0]} buffer {k.split()[1]}: {k.split()[2]} {kb(old[i])} -> {kb(s)}")
    print(f"memory_budget: chip {kb(regions['chip'])} (record {kb(rec_regions.get('chip', 0))}), "
          f"fast {kb(regions['fast'])} (record {kb(rec_regions.get('fast', 0))})")
    if not problems:
        return 0
    print("memory_budget: the binary keeps more memory for itself than recorded -- every player loses it,")
    print("  for the whole game (8 MB A1200: ~1 MB left for careers). Take it while its screen is open,")
    print("  or record it (--update) and say why in the commit:")
    for p in problems:
        print("  " + p)
    return 1


if __name__ == "__main__":
    sys.exit(main())
