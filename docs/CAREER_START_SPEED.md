# Starting a World 2026-27 career faster on the Amiga

Status: **options, nothing decided** (2026-12-02, branch `swos-united-amiga`).

## Where the time goes

A new career in World 2026-27 (club or national coach) spends most of its start in
`Career_LoadWorldEuropeTmd` (`src/career_teams.c`). That function fills the TMD pool with the
108 clubs of the three European league phases. To copy those 108 records it unpacks every team
file they come from, one at a time:

| What | Count (England national coach, PC, gdb) |
|---|---|
| team files unpacked in the European loop | 41 |
| team files unpacked in the rest of the start | 3 |

Earlier, each club loaded its own file: 108 loads took 24.5 s on the Amiga (the comment on
`appendClubsLoadingEachFileOnce`). That works out to about 0.23 s for each load. Today each file
is loaded once, so the loop should take about 9-10 s. **That figure is estimated, not measured.**

Each World 2026-27 team file is RNC-packed, about 7 KB on disk on average (97 files in
`mods/world2627/data`). It is unpacked into the 177 KB team file buffer by `LoadTeamFile` →
`LoadFileEx` → `RncDecompressV1/V2` (`src/teams.c`, `src/file_io.c`, `src/rnc.c`, plain C on
both targets).

The PC does the same work through its JSON loader in under a second, so the PC cannot show
where the Amiga's time goes.

Since 2026-12-02 the wait is drawn as **LOADING CAREER n%** on the career screen's START CAREER
button (`careerLoadProgress` in `src/career_init.c`). The percent counts the files of that loop,
5-90%. It shows 95% for `InitializeNewSeason`. 96/97 careers show nothing, because they start
quickly.

## Options

### 1. One ready-made file for the 108 clubs (biggest gain)

Ship the 108 league-phase club records, as they come out of the team files, in one small file in
the World 2026-27 package. The original Mod does the same with its `data\world05.tmd`. The start
then reads one file instead of unpacking 41, so that part should drop from about 10 s to about
1 s.

- **Who writes it:** `scripts/world_import.py` / `scripts/make_world_package.sh`, together with the
  team files, for both the PC tree (`data_json/worlds/2627`) and the Amiga drawer
  (`amiga/data/`).
- **Kept in step:** the file carries a fingerprint of the team files it was made from (or the
  WORLD.ini fingerprint `world_import.py` already writes). If the fingerprint does not match,
  the game falls back to today's loop. A stale file is then slow, never wrong.
- **Ratings variants:** the openswos-ratings switch (FC27 and later) rewrites team files, so it
  must regenerate this file too. Otherwise the variant's careers fall back to the loop, slow
  but correct.
- **Cost:** the most work of the three: the tooling, the package, the ratings switch, and a
  reader in `Career_LoadWorldEuropeTmd`. The careers must still pass the golden career test
  (`scripts/career_golden_test.sh`), because the pool must be the same record for record.

### 2. A faster RNC unpacker for the Amiga

Replace the C unpacker on the m68k target with hand-written 68k assembly (`asm/<name>.s`, as
CLAUDE.md "Writing new m68k assembly" describes). It would speed up **every** team-file load,
not only this one: the season end, call-ups, job offers, ALL PLAYERS (about 20 s today), the
team pickers.

- **Gain:** unknown until measured. It depends on how much of the 0.23 s is unpacking, as
  opposed to opening the file through `PROGDIR:` / the mod paths, or copying the buffer.
- **Licence:** must be our own code or clearly free. ProPack's own unpacker is Rob Northen's.
- **Cost:** moderate. One routine, with a byte-for-byte check against the C version over every
  team file.

### 3. Keep unpacked team files in fast RAM

Cache unpacked team files in the A1200's fast RAM (the minimum spec is 8 MB fast). The first
start gets no faster. Every later load of the same file becomes a copy: the end of each season,
a second career, ALL PLAYERS after the career has started.

- **Cost:** small to moderate: a cache in `LoadTeamFile`, limited to the memory left over. It
  must be dropped when a world, a ratings variant or a career changes the files.

## Recommended next step

Measure before building. Make one Amiga timing build that records, for each team file of the
loop, the ticks spent opening, unpacking and copying. Use the `SWOS_AMIGA_LOAD_TIMING` pattern
(`SaveJson_TimingAdd` in `src/save_format_json.c`, a `save/T_*.TXT` file). The result decides
whether option 2 is worth doing, and confirms what option 1 saves.
