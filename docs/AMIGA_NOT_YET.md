# What the PC has and the Amiga does not (swos-united-amiga)

The list of features the SDL/PC build has that the Amiga build of `swos-united-amiga` leaves out,
hides or stubs, made 2026-12-01 after merging SWOS United main 0a3044b1. **Online play is left
out on purpose** (matchmaking, netplay, log-in, live cast, chat, online records, Discord, the
news ticker, match reports): the Amiga has no network and the owner does not want it listed.

Each row says what the player misses, why the Amiga build leaves it out, and how hard a port
looks. Anything drawn by the blitter or the copper during a match (sprites, banners, flags,
overlays) must live in CHIP RAM (2 MB, mostly taken by the match), so it counts as hard however
small the code is; logic, tables and menus go in fast RAM and are cheap. "Easy" = the game logic already runs on the Amiga, only a screen or a button is missing.
Update this file when a merge brings a new SDL-only feature, or a port lands (move it to the
end, "Ported").

How it is left out, so a new one can be found:
- a whole source file in `SDL_ONLY_SRCS` (Makefile.amiga);
- a file or a block under `#ifdef SWOS_SDL_BUILD` with an Amiga `#else` stub;
- a mod whose `mod.json` `"targets"` has no `amiga`;
- a menu entry made invisible on the Amiga (`isInvisible`, usually in a menu's init in `menus.c`).

## Career and World 2026-27

| Feature | What the Amiga does instead | Why | Port |
|---|---|---|---|
| **CAREER YEARS** 20 / 30 / 40 seasons (career screen, under START CAREER AS; `career_init.c`) | Every new career is 40 seasons, no choice | Hidden by SWOS United (SDL only) | Easy: the season count is plain career data |
| **SEASON START** -- CLASSIC CAREER in another season (1994/95 ... 2019/20; `career_seasons.c`) | CLASSIC CAREER is 96/97 only | The seasons are SWOS 2020's team-database DLC as JSON mods | Hard: every season needs binary team files made for the Amiga |
| **Squads beyond 16** in a world's career (`squad_extras.c`) | 16 players a club | The bigger squads are the world's JSON; the Amiga's team files hold 16 | Hard: new binary team-file data + memory |
| **B-team call-ups** (squad screen's B TEAM; `bteam.c`) | No B TEAM button | Needs the world's `bteams.json` and squads of 30 | Hard: depends on the bigger squads |
| **National-team test offer** (`SWOS_TEST_NATIONAL_JOB`) | -- | An environment variable; the Amiga has none | A test switch, not a player feature |

## Matches

| Feature | What the Amiga does instead | Why | Port |
|---|---|---|---|
| **UNIFORM** on PLAY MATCH (a kit per side for one match; `uniform_menu.c`) | Each team's own kits | SDL only (kit art, chunky sprites) | Hard: recoloured kits mean extra player sprite sets in CHIP RAM |
| **GK / REF clash kits** (`clash_kits.c`) | The original's keeper and referee colours | Chunky-sprite recolouring, reads SWOS.ini | Medium |
| **QUIT THE MATCH?** on ESC (`esc_confirm.c`) | ESC leaves the match at once, as the original | SDL only | Easy |
| **Whole-match replays** (`LATEST.SRP`, REPLAYS; `replay_v2.c`) | The original highlights (`.HIL`) only | Files + memory; recorded per frame | Hard |
| **Arcade rules** in a friendly (golden goal ...; mod `arcade`) and the arcade cabinet mode | -- | SDL only | Medium |
| **Pitch selection** on PLAY MATCH (mod `pitchselect`) | The game picks the pitch | Its keys and drawing are SDL's | Easy-medium |
| **Weather** (rain, snow, mud; mod `weather`) | Dry pitches as the original | Per-frame drawing; costly on an A1200 | Hard (frame budget) |
| **Ball trails** (mod `balltrails`) | -- | Per-frame drawing | Hard (frame budget) |
| **New scoreboard** (clock, score, kits in a corner; mod `scoreboard`) | The original's | SDL drawing | Hard: its graphics are blitter-drawn, so they need CHIP RAM, which the match already fills |
| **Flags** beside the names on the score banner (mod `flags`) | -- | SDL drawing, PNG flags | Hard: every flag the match can show must sit in CHIP RAM |
| **Hair** (more than one head of hair; mod `hair`) | The world's player looks (receding, shaved, white) DO run on the Amiga | SDL sprites | Hard: every extra head is more player sprites in CHIP RAM |
| **Result display 2020** (kits under the names; mod `display2020`) | The original result | SDL drawing | Medium |

## Menus, options and controls

| Feature | What the Amiga does instead | Why | Port |
|---|---|---|---|
| **OPTIONS -> SETTINGS** (CONTROLS, VIDEO, AUDIO, GAMEPLAY; `settings_menus.c`, `controls_menu.c`) | The original OPTIONS | SDL settings (SWOS.ini, keys, video) | Partly: GAMEPLAY rows could be |
| **OPTIONS' WORLD, MODS, LANGUAGE rows** | The drawer decides world and mods (`data/WORLD`, `data/MODS`); English only | No SWOS.ini, no translations at run time | World/mods: by design. Language: hard |
| **XBOX and AMIGA 60 gameplay** | Amiga 50 Hz | No 60 Hz tick | No |
| **CREDITS screen, SDL version** (`credits_menu.c`) | The AGA credits screen (same words) | -- | Not needed |
| **Mouse in the menus, touch controls** | Joystick / keyboard | SDL input | Mouse: medium |
| **PC menu shading** (mod `dosmenus`) | Amiga menu look | Needs the PC game's data | No (PC data) |
| **Menu backgrounds** of your own (mod `backgrounds`) | -- | PNG/JPEG loading | Hard |
| **F5 switches menu look/background** | -- | Comes with `dosmenus` | No |
| **Speedrun: the run's time on the pitch** (mod `speedrun`, `sr_drawn`: time since kick-off top left) | The match clock (minutes) as in any match; the time only on the result screen | `#ifdef SWOS_SDL_BUILD`; drawn into the chunky frame | Easy-medium: put the run's whole SECONDS in the clock's place -- `GameState_BuildClock`'s 1/2/3-digit frames and digit sprites are already in CHIP RAM, so nothing new there (3 digits, no colon: ~0-180 in a 3-minute run; hundredths stay on the result screen) |
| **Speedrun: target/difficulty box** top right, and the **SPEEDRUN COMPLETED / FAILED band** at the final whistle (`sr_drawn`) | Straight to the result screen | SDL drawing | Hard: new graphics in CHIP RAM during the match |
| **Speedrun: DIFFICULTY SETTING** after a free team choice (the teams' skill points, the difficulty they give, PLAY / EXIT; `difficulty_setting`) | The match starts at once | `#ifdef SWOS_SDL_BUILD` | Easy: a menu |
| **Speedrun: TRY AGAIN / EXIT** when a run is left early (`retryExit`) | Back without asking | `#ifdef SWOS_SDL_BUILD` | Easy: a menu |
| **SWOS 2020's speedrun screens** (mod `speedrun2020`, `united_speedrun.c`: its look, LEADERBOARD, VIEW MY RECORDS, LATEST RUNS) | The speedrun mod's own screens (same targets, difficulties, records) | SDL screens; the boards are online | No: the boards are online, the rest is look only |
| **MY CUSTOM TEAMS** (`custom_team.c`) and import from SWOS 2020 | EDIT TEAMS as the original | JSON + team database | Medium |
| **Yellow arrows beside CHALLENGES** on COMPETE (menus2020; `mod_menus2020.c` competitionDraw) | No arrows | `ModApi_DrawMap` draws into a chunky frame | Medium |

## Sound, graphics and display

| Feature | What the Amiga does instead | Why | Port |
|---|---|---|---|
| **PC sound, commentary and PC music** (`dos_sound.c`, `dos_music.c`) | Amiga sound and music | PC sample data, MP3 | No (by design) |
| **PC cutscenes** in a career (mod `dosvideos`) | -- | PC video files | No |
| **Other graphics sets**: PC, SWOS 2020, arcade, Jaguar players | Amiga AGA graphics | SDL-only asset tiers (~50 MB) | No |
| **Wide screen, Retro TV / shaders, Retro palettes, CRT** | A real Amiga display | SDL rendering | No |
| **Pitch maps, pitch decals** (mods `pitchmaps`, `pitchdecals`) | The original pitches | SDL pitch drawing | Hard |

## Tools (not for players)

Career autopilot and the golden tests, `.CAR` rebuilder, DOS `.DIY` import, replay/rollback rigs,
the start-up assets check -- SDL only, by design.

## Ported

(Nothing yet. Move a row here with the commit when a port lands.)
