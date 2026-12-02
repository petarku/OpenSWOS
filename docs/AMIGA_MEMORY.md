# Amiga memory: what the game keeps, and what a career needs

swos-united-amiga, measured 2026-12-02 on the A1200 build under FS-UAE (2 MB chip, 8 MB fast,
the minimum spec). Everything here is the Amiga's problem only: the PC never runs short.

## 1. The budget

| | size |
|---|---|
| fast RAM | 8 MB (0x200000-0xa00000) |
| the binary's own (code 1.86 MB, data 0.17 MB, BSS 4.8 MB) | 6.8 MB |
| **free at the main menu** | **1.28 MB, one piece** |
| chip RAM taken by the binary (`BSSInChip`) | 1.53 MB of 2 MB |

A World 2026-27 career save is ~0.9 MB of JSON. Saving streams it in 64 KB pieces, but **loading
reads it in one piece**. So a load needs ~0.9 MB free in ONE block, and the main menu has 1.28 MB.
After a season of the England national career, 909 KB was free in one block, against a 903 KB
save: 7 KB to spare. Loading only works because it first frees the team-file copy (175 KB) and the
team pool's cache (220 KB) (`dc6fde0b`).

**Every static array in C is part of the binary on the Amiga.** It is taken when SWOS2 loads and
held until the game quits, whether its screen is ever opened or not. PC code sizes such buffers
for the worst case, because on the PC that costs nothing. Here each one comes out of the 1.28 MB.

## 2. The check: `scripts/amiga/memory_budget.py`

It runs after every Amiga link (`Makefile.amiga`). It reads `bin/SWOS2.elf` and compares it with
`tests/amiga_memory_budget.txt`:

- chip and fast totals: the build warns when chip grows by more than 8 KB or fast by more than 32 KB;
- every buffer of 16 KB or more, by source file and name: a new one, or one grown by more than 4 KB.

The warning names the file and the buffer. Then either take the buffer from the heap only while
its screen is open, or, if it must live the whole game, record it with `--update` and say why in
the commit. Chip RAM is only for what the custom chips DMA (screens, copper, blitter sources,
samples).

Who holds heap memory at run time: build with `AMIGA_EXTRA_CFLAGS=-DSWOS_ALLOC_TRACE`. The
openswos-amiga-debug skill's probes (`memwalk.gdb`, `memchunks.gdb`, `allocdump.gdb`, `allocall.gdb`) list Exec's
free chunks and every live block with its caller.

## 3. Done (commits `dc6fde0b`, `3f636417`)

| what | memory |
|---|---|
| career save streamed in 64 KB pieces | ~0.9 MB block no longer needed to save |
| team-file copy and team-pool cache freed before a save or load | 175 + 220 KB |
| SWOS United's challenges screens: heap while open, not static | 216 KB |
| challenges mod's list (`mod_challenges.c`) freed when CHALLENGES closes | 445 KB |
| `AllocMemAny`: blocks >= 64 KB from the top of memory (`MEMF_REVERSE`) | keeps the free memory in one piece |

Before the last fix, after a visit to CHALLENGES there was 1.28 MB free but in two pieces, the
largest 834 KB. Menu layouts the game keeps for good (~1 KB) had been loaded above the freed list.

## 4. The four biggest buffers left

All predate the SWOS United merge.

### 4a. `s_early_cache`: the file cache, 1 MB (`platform_amiga_stubs.c`)

Keeps files the game has read, so they aren't read from disk again (`asset_loader.c`).

- **At start** the game loads a fixed list into it (`kCorePrecacheTable` + `kMenuPrecacheTable`):
  24 files, **450 KB**. These are the pitch maps, menu graphics, the sound banks, the player pool
  and `team.008`. If one does not fit, `AssetPrecacheOneMenu` **retries forever**, so the cache must
  be at least ~460 KB.
- **After that**, every file loaded through `LoadFileEx` is added if it fits and skipped if it
  doesn't. A full cache only means those files are read from disk again.
- The original SWOS's cache was 195,000 bytes, plus 512 KB banks only on machines with more
  memory (`AssetLoaderInitAltPathAndBanks`, `SWOS2.s`). Ours was raised to 1 MB "to match the PC".

Measured:

| when | files | used | free in the cache |
|---|---|---|---|
| main menu, after a challenge match, a friendly and CHALLENGES | 36 | 580 KB | 467 KB |
| loading the England 2026-27 career | 36 | 580 KB | 467 KB |
| after a season of it (season runner) | 89 | **1,043 KB** | 1 KB |

A career season fills it to the top: 53 team files (3-63 KB each, `data/team.NNN`).

**The same file cached twice, under two names:**

- **`grafs/X` and `grafs_aga/X`**: the start-up list stores menu graphics as `grafs_aga/...` (the
  `GRAFS` macro), but the game asks for `grafs/...`. The file-open code turns `grafs/` into
  `grafs_aga/` (`resload.c`, AGA redirect), but the cache looks a file up by the name *before* that
  rewrite. So it misses, reads the disk again and stores a second copy. 10 files, **98 KB**, and the
  start-up copies are never used. (The sizes match: `menus.raw` is 5266 bytes in both, `menubg.raw`
  41022.)
- **`data/team.020` and `data/TEAM.020`**: the cache compares names case included; AmigaDOS
  doesn't. **63 KB**.

**Proposed:**

1. Compare cache names the way the file system does: case-insensitive, and `grafs/` the same as
   `grafs_aga/` on AGA. This frees ~160 KB of duplicates and the disk reads they cost. Small and safe.
2. Then shrink the cache to ~512 KB: the start-up list (450 KB once its copies are used) plus room
   for a few recent files. That gives **512 KB back** to the game. The cost is that in a career,
   team files are read from the hard drive more often (each 3-63 KB, a fraction of a second).
   Measure a season's time before and after.

### 4b. `s_rec`: club records for European qualification, 367 KB (`uefa_coef.c`)

World 2026-27 only (`SWOS_WORLDS`). Holds the team records (684 bytes) of up to 550 clubs. At
season end it gathers each country's top clubs and cup winner (`UefaQual_Country`), decides who
goes to which European competition (`UefaQual_Fill`), and puts those clubs' records in the cup
lists (`UefaQual_Post`). Only used **during the season-end processing**.

**Proposed:** take it from the heap at the first `UefaQual_Country` of a season end and free it after
`UefaQual_Post`. **367 KB back** outside the season end. Check the order of the calls against
`career_golden_test.sh` (its saves must not change) and on the Amiga with the season runner.

### 4c. `s_var` + `s_raw`: player looks, 240 + 40 KB (`player_looks.c`)

World 2026-27's receding, shaved and white-haired heads (the 96/97 Mod's looks). For each team,
the head frames redrawn in every look its players wear: 6 looks (3 × light/dark skin) × 2 teams,
10 K words each. Only used **during a match**. The chip slots (7.5 KB) the blitter draws from stay
in chip.

**Proposed:** take it from the heap when a match's sets are made, and free it after the match.
**280 KB back** outside matches. A match then needs 280 KB more free while it runs, which the menus
have.

### 4d. `s_rnc_scratch`: unpacking space for compressed files, 256 KB (`file_io.c`)

Many SWOS files are RNC-packed. Before unpacking, `LoadFileEx` copies the packed file here.
Unpacking straight from the screen buffer was corrupted when the VBlank swapped screens mid-unpack
(fixed 2026-06-16). Only used **while a packed file loads**.

**Proposed (last):** take it from the heap for the load and free it right after. A load when memory
is short would then fail, so it needs an error path back to the caller. That is the riskiest of the
four, for the least gain.

## 5. Order

| step | gain | risk |
|---|---|---|
| 4a.1 cache names: no duplicates | ~160 KB of cache, fewer disk reads | low |
| 4a.2 cache 1 MB -> 512 KB | 512 KB | low (a season a little slower: measure) |
| 4b UEFA records only at season end | 367 KB | medium (season-end order: golden test) |
| 4c player looks only in a match | 280 KB | low |
| 4d unpacking space only while loading | 256 KB | medium (error path) |

4a-4c together would take the main menu from 1.28 MB to ~2.4 MB free.
