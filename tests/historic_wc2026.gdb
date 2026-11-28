# Run from bin/ with a debug SDL build:
# SWOS_ASSETS=<assets> gdb -q -batch -x ../tests/historic_wc2026.gdb ./SWOS.x86_64
# Uses dummy SDL drivers; exercises the real preset loader and qualifier seeding.
set pagination off
set confirm off
set environment SDL_VIDEODRIVER dummy
set environment SDL_AUDIODRIVER dummy
set environment SWOS_WORLD 9697
break MenuInputInjectPoint
run --menu=swosMainMenu
delete breakpoints
set $loaded = ModApi_LoadCompetition("mods/classics/classic/worldcup/WC2026.DIY")
python
import gdb

def check(expr, expected):
    actual = int(gdb.parse_and_eval(expr))
    print("%s: %d (expected %d)" % (expr, actual, expected))
    if actual != expected:
        gdb.execute("quit 1")

check("$loaded", 0)
check("_numSelectedTeams", 48)
for group in range(12):
    actual = gdb.parse_and_eval("((char **)&_groupStringTable)[%d]" % group).string()
    expected_label = "GROUP " + chr(ord("A") + group)
    if actual != expected_label:
        print("FAIL group heading: %r (expected %r)" % (actual, expected_label))
        gdb.execute("quit 1")
print("PASS: group headings A-L")
check("_primaryCompetitionBuf.tourn.slots[0].groups", 12)
check("_primaryCompetitionBuf.tourn.slots[0].teamsPerGroup", 4)
check("_primaryCompetitionBuf.tourn.slots[0].divisionFactor", 32)
check("_primaryCompetitionBuf.tourn.slots[0].matchesPerSlot", 3)
stage = "((DIYCompetitionEx *)_primaryCompetitionBuf.stageSnapshot)"
check(stage + "->base.matchPairsPerRound", 12)
check(stage + "->base.totalMatchesInRound", 4)
check(stage + "->base.roundComplete", 2)
check(stage + "->base.competitionFinished", 1)
check(stage + "->leagueTotalMatches", 3)
check(stage + "->matchData.league.totalMatchesPerSection", 6)
check(stage + "->leagueSectionState.halfGroupCount", 2)
check(stage + "->leagueSectionState.matchesPerHalf", 24)
for i in range(48):
    check("_primaryCompetitionBuf.tourn.groupMap[%d]" % i, i // 4)
print("PASS: Historical 2026 World Cup loads 12 groups of 4, three matchdays, 32 qualifiers")
gdb.execute("set _diyCompetitionStart = *(DIYCompetitionEx *)_primaryCompetitionBuf.stageSnapshot")
gdb.execute("set _diyFileBufferCopy = _primaryCompetitionBuf.tourn")
for group in range(12):
    for rank, points in enumerate((9, 6, 3, 0)):
        row = "_diyCompetitionStart.leagueStandings[%d]" % (group * 4 + rank)
        gdb.execute("set %s.points = %d" % (row, points))
        gdb.execute("set %s.goalsFor = %d" % (row, group))
        gdb.execute("set %s.goalsAgainst = 12" % row)
gdb.execute("call DIY_BuildSeededBracketAndUpdateScores((uint8_t *)&_diyFileBufferCopy, (uint8_t *)&_diyFileBufferCopy, (uint8_t *)&_diyCompetitionStart, (uint8_t *)&_diyCompetitionStart)")
qualified = {int(gdb.parse_and_eval("_diyFileBufferCopy.teamIndexOrder[%d]" % i)) for i in range(32)}
expected = {g * 4 + r for g in range(12) for r in range(2)} | {g * 4 + 2 for g in range(4, 12)}
if qualified != expected:
    print("FAIL qualifiers: missing %s; unexpected %s" % (sorted(expected - qualified), sorted(qualified - expected)))
    gdb.execute("quit 1")
print("PASS: top two in every group plus the eight best third-placed teams qualify")
end
quit 0
