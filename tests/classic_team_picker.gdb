# From bin/: SWOS_ASSETS=<assets> gdb -q -batch -x ../tests/classic_team_picker.gdb ./SWOS.x86_64
# Open the actual picker, load the preset before its init, and exercise each toggle.
set pagination off
set confirm off
set environment SDL_VIDEODRIVER dummy
set environment SDL_AUDIODRIVER dummy
set environment SWOS_WORLD 9697
break mod_classics.c:teamsInit
run --menu=classics/teamsMenu
delete breakpoints
set $loaded = ModApi_LoadCompetition("mods/classics/classic/worldcup/WC2026.DIY")
python
import gdb

def require(ok, message):
    if not ok:
        print("FAIL: " + message)
        gdb.execute("quit 1")

require(int(gdb.parse_and_eval("$loaded")) == 0, "preset loads")
def snapshot():
    value = gdb.parse_and_eval("_primaryCompetitionBuf")
    return bytes(gdb.selected_inferior().read_memory(value.address, value.type.sizeof))

original = snapshot()
names = [gdb.parse_and_eval("(char *)_selectedTeams[%d].team.teamName" % i).string() for i in range(48)]
end
tbreak MenuInputInjectPoint
continue
python
labels = [gdb.parse_and_eval("(char *)_menuEntries[%d].fg" % (i + 2)).string() for i in range(48)]
require(labels == sorted(names), "national picker is alphabetical in reading order")
require(snapshot() == original, "opening the picker preserves all tournament state")
for position, name in enumerate(labels):
    team = names.index(name)
    gdb.execute("call ModApi_MenuSelect(%d)" % (position + 2))
    for control in (1, 2, 0):
        gdb.execute("call 'mod_classics.c'::toggleTeam()")
        for i in range(48):
            actual = int(gdb.parse_and_eval("_selectedTeams[%d].team.teamControls" % i))
            require(actual == (control + 1 if i == team else 1), "toggle selects " + name)
require(snapshot() == original, "toggling preserves all tournament state")
require(names == [gdb.parse_and_eval("(char *)_selectedTeams[%d].team.teamName" % i).string() for i in range(48)], "team storage order is unchanged")
print("PASS: 48 alphabetically displayed nations, all control toggles, fixed tournament and team order")
end
quit 0
