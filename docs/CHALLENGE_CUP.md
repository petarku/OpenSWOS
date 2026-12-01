# Challenge Cup

Imported from `complete-work` (`47b6060e`) and generalized to selected clubs and
national teams in 96/97 and 26/27. Both targets share the implementation.

This is the maintenance reference for agents changing the feature or its input
data. The behaviour below records the user's accepted decisions from 2026-11-28.

## Playing

COMPETE -> PRESET COMPETITION -> CHALLENGE CUP, beside historic tournaments.
The entry remains visible in all worlds; starting a cup requires prepared groups.
Historic Tournaments uses the same blue-to-purple colour in both worlds.

The first screen offers CHOOSE TEAM, CHOOSE RANDOM TEAM, CHOOSE NATIONAL TEAM and
CHOOSE RANDOM NATIONAL TEAM. Exact selection uses the game's team picker. Random
selection opens nine star-rating buttons. Confirm with CREATE CHALLENGE, or draw
another team. Empty rating groups are disabled.

Six opponents are drawn up front. Clubs face clubs; nations face nations. The
player's team and duplicate opponents are excluded. A draw goes to extra time and
penalties; a defeat or leaving a match ends the run. Backing out before kick-off
does not play the round. NEW DRAW retains your team. Player condition resets between
rounds. Opponents can repeat between separate cups.

Runs use the normal main-menu CONTINUE, SAVE and LOAD OLD COMPETITION flow, like
careers and other competitions. EXIT on the ladder returns directly to main,
without a prompt, and retains the run for CONTINUE or SAVE. SAVE uses the usual
filename and overwrite dialogs. A completed or lost cup can also be saved.

Challenge Cup files use `.CHC`. They preserve the chosen squad, all six drawn
opponents, results/scores, skipped rounds and bonus progress, including a revealed
BEST XI. Loading never redraws opponents or refreshes squads from the database.
The current world must match the save's world. Files are portable between our
Amiga and SDL targets; invalid, truncated or unsupported files are refused.

Guest clubs may have a blank country on the pre-match screen: their team file
groups clubs by confederation, and the installed dataset may not supply each
club's country. The user accepted leaving this blank when country data is absent
(2026-11-28, Rahimo as the first opponent); do not infer a country from the squad.

## Prepared groups and ratings

`scripts/challenge_groups.py` generates nine club groups and nine national groups
per world. Compact team-ID tables are compiled from `src/generated/challenge_groups_9697.inc`
and `challenge_groups_2627.inc`. The Amiga loads selected teams only: no database
scan at runtime. Opponents' loaded ratings are checked against the prepared group.

Use the saved starting eleven's player value stars; reserves do not count.
Classify the unrounded average:

- Exactly 0.5 -> half-star group. All eleven players must have minimum stars.
- Any average above 0.5 -> at least the 1-star group.
- Intermediate groups round to the nearest half-star.
- 3.75 through exactly 4.00 -> 4-star group.
- Above 4.00 -> 4.5-star group.

Exact half-star pools: 96/97 has 8 clubs and 2 nations; current 26/27 has 35 clubs
and 2 nations. A half-star draw never substitutes a stronger team.

The final six-round mapping remains a separate design decision. Current targets
are 0.5, 2, 2.5, 3, 3.5, 4–4.5 for clubs; 0.5, 1.5, 2, 2.5, 3–3.5, 4–4.5 for nations.
Other empty bands use the nearest available group without decreasing difficulty.
The player's own rating does not change the schedule.

## Maintenance after team-data changes

**Regeneration is required** after changing player prices or squads, starting
lineups, team file numbers or ordinals, adding/removing teams, replacing a world
package, changing the player-value lookup table, or changing the rating rules.
Regenerate both club and national pools for every affected world. A shared rating
rule or value-table change affects both worlds.

1. Identify the authoritative data used by the target game. Use the complete
   effective team JSON database, including national teams, with the same prices
   and lineups as the Amiga's binary team files. A nearby worktree's loose data
   may be older than the installed world package; check its `WORLD.ini` rather
   than assuming it is current. Regenerate only after the data edits are final.
2. For 26/27, verify that `WORLD.ini` beside `teams/` identifies the same world
   fingerprint as the updated baked world data in `src/world_data.c`. Use the
   world-data preparation workflow to reconcile a mismatch. The current loader
   checks this fingerprint; it does not hash every loaded squad, so an unchanged
   fingerprint does **not** remove the need to regenerate after data edits.
3. Run the appropriate command from the repository root:

```sh
python scripts/challenge_groups.py --world 9697 --teams <assets>/data_json/teams
python scripts/challenge_groups.py --world 2627 --teams <world>/teams
```

4. Review the generated `src/generated/challenge_groups_<world>.inc`: club and
   nation counts, all nine offsets, source SHA-256, and world fingerprint. Keep
   these generated references with the source change; game squads remain external.
   Re-running against unchanged input must produce identical output. Use
   `scripts/challenge_groups.py` for these pools, not the legacy fixed-round pool
   generator in `team_stars.py`. The latter also supplies the rating helper used
   by the new generator.
5. Run the checks below. If updating the world's fingerprint, update the matching
   fingerprint stub in the C test to the new baked value; retain its stale-data
   rejection check. A rating-rule change must update Python's `team_half_stars`
   and C's `TeamStars_HalfStars` together, with boundary coverage in both tests.
6. Build **Amiga first, then SDL**, sequentially. Use the machine's
   `openswos-build` skill where available. Both makefiles rewrite the build stamp.
   Regeneration changes compiled data: copying a new world package or rebuilding
   only its team files does not update an existing executable's pools.
7. Check both club and national selection/draws in each affected world on the
   rebuilt game: correct world, no self-opponent or duplicate opponent, and an
   exactly-half-star first opponent. Report what was actually exercised. For
   user hand-tests, launch normal FS-UAE without a debugger, preserve the chosen
   world and enabled mods, and leave control with the user.

The work is complete when the input data, generated pools and rebuilt executables
agree, the checks pass, and validation/remaining limits are reported.

`scripts/make_world_package.sh` regenerates the **26/27** tables during package
preparation. It does not rebuild the game. Other paths that edit/install data,
including 96/97 asset preparation and local repricing, still require the explicit
commands above. All generation happens during preparation; keep runtime draws
limited to reading prepared IDs and loading selected teams so the Amiga stays fast.

On this Windows machine, the source folders used for the current tables were:

- `C:/Users/A7126/Documents/SWOSUnited/assets/data_json/teams` (96/97).
- `C:/Users/A7126/Documents/SWOSUnited/mods/world2627/data_json/worlds/2627/teams`
  (26/27, with `WORLD.ini` in the parent folder).

These are source locations to verify, not a promise that their contents stay fixed.

2026-12-01: after merging SWOS United main (World 2026-27 package `cd1ce59c9df16481`, 211
nations) the 26/27 pools were regenerated from that package as it is -- plain prices, no FC27
repricing -- so a drawer must hold that package's team files, not the older FC27 ones.

## Installing into Amiberry or another drawer

Challenge Cup's menus and rating pools are compiled into `SWOS2`. Installing
challenge-pack mods or copying menu JSON does not add this feature to an older
executable. The separate CHALLENGES packs are a different feature.

On 2026-11-28, Amiberry's installed `SWOS2` still identified itself as `30148ef4`
(2026-11-25), predating Challenge Cup commit `57a7277e`. It had no `CHALLENGE CUP`
or random-team chooser strings and its SHA-256 matched the stale
`dist/amiberry-drop/SWOS/SWOS2`. The current `bin/SWOS2` and
`dist/SWOS-Amiga-full/SWOS/SWOS2` were already `e466bd71`. The installed
`data/MODS` already enabled `menus2020`: the executable had missed the update.
The old `amiberry-drop` was a partial overlay, not a full game drawer.

The local installed drawer is
`C:/Users/A7126/Amiberry/HardDrives/Shared/SWOS`. Amiberry's `default.uae`
configurations mount Shared as DH2; the drawer's `SWOS` launcher runs `SWOS2`.
Verify the active configuration and launcher when diagnosing another installation.

1. Select the intended release/worktree. Check the source executable's embedded
   build ID and that it contains the Challenge Cup chooser. A successful build
   updates `bin/`, not every installed drawer or old staging folder.
2. Check the destination's world and team-data variant against the executable's
   prepared pools. `e466bd71` uses FC27-adjusted England, France, Germany, Italy
   and Spain (`TEAM.008/013/014/020/035`); the plain package uses different pools
   despite sharing the same world fingerprint. Deploy a matching executable/data
   pair; retain the user's chosen variant when preparing a different release.
3. Back up replaced files. Copy the verified release's `SWOS2`, matching
   `OpenSWOS.slave`, and any changed team files to the actual mounted drawer.
   Preserve saves and `data/MODS`; SWOS United requires `menus2020` there, and
   World 26/27 requires `world2627*`. Use the complete release for a new install.
4. Verify SHA-256 equality at the destination after copying, for the executable
   and changed data. Check all world `TEAM.*` against the selected release;
   a matching build stamp alone does not prove the pools match installed squads.
5. Restart the game to load the replacement executable, then check
   COMPETE -> PRESET COMPETITION -> CHALLENGE CUP and both club/national choices.
   Report file verification and runtime verification separately.

The 2026-11-28 repair installed the `e466bd71` release and its five FC27 team
files, retaining the existing world/mod settings and saves. The installed 72
base-world team files and 107 World 26/27 team files were compared with the
release. The agent did not run Amiberry during deployment; the user subsequently
reported reaching Rahimo as the first Challenge Cup opponent.

## Implementation map

| Files | Responsibility |
|---|---|
| `src/challenge_cup.c`, `include/challenge_cup.h` | Four-button chooser, rating selector, confirmation, six-round run and match hooks. Internal `Specials_*` names remain for packed-menu compatibility; the displayed name is CHALLENGE CUP. |
| `src/challenge_cup_save.c`, `include/challenge_cup_save.h` | Versioned `.CHC` snapshots: fixed-width header/results, canonical big-endian TEAM records and checksum. Validate into scratch storage before replacing a run. |
| `src/menus.c`, `src/file_io.c`, `src/resload.c` | Competition type 5; normal continue/save/load dispatch, file lists and save-directory routing on both targets. Matches temporarily use game type 0 to retain friendly match behaviour. |
| `src/challenge_groups.c`, `include/challenge_groups.h` | Select the active world's prepared groups, exclude used IDs, choose randomly, apply fallback rules. |
| `scripts/challenge_groups.py`, `src/generated/challenge_groups_*.inc` | Offline generation and compact per-world tables. IDs encode team file and ordinal. National files are 80–85; club files can also be above 85. |
| `src/team_stars.c`, `scripts/team_stars.py` | Runtime and preparation-time implementations of the same player-value and team-rating rules. |
| `src/teams.c`, `src/menus.c` | Preset-menu entry and return flow; historic-row colour is independent of world. |
| `src/menu_data.c`, `src/menu_load_json.c`, `bin/data_json/menus/specialsMenu.json` | Packed layout and SDL registration. New callbacks/strings require the existing symbol generators. |
| `src/ghost_teams.c`, `src/ghost_teams_data.c`, `scripts/ghost_teams.py` | Imported 96/97 BEST XI bonus and its player references. |

Adding another world requires its complete prepared database, generator support,
runtime dispatch/fingerprint handling and validation. Merely showing the menu or
renaming a generated file does not add that world's groups. Keep the six-round
mapping separate from the nine pool definitions: its final design is still pending.

## Bonus and validation

The imported BEST XI bonus remains for 96/97 club cups only, built after the final.
Other worlds and national cups have no bonus. Tester builds retain SKIP ROUND.

From the repository root, use Python and a native/Cygwin C compiler:

```sh
python3 tests/test_challenge_groups.py
gcc -DSWOS_WORLDS=1 -include include/swos_platform.h -Iinclude \
  tests/challenge_cup_save_test.c src/challenge_cup_save.c -o /tmp/challenge_save_test
/tmp/challenge_save_test
gcc -DSWOS_WORLDS=1 -include include/swos_platform.h -Iinclude \
  tests/challenge_groups_test.c src/challenge_groups.c src/team_stars.c \
  -o /tmp/challenge_groups_test
/tmp/challenge_groups_test
```

`tests/test_challenge_groups.py` checks generation and thresholds;
`tests/challenge_groups_test.c` checks runtime ratings, world separation, 8,000
ladders, exclusions and fallback. Both targets build. Selecting Arsenal in 26/27
and reaching its first pre-match screen were checked under FS-UAE. A full cup has
not yet been played through on this branch.
