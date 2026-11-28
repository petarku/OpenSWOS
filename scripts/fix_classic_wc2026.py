#!/usr/bin/env python3
"""Repair the imported WC2026 preset's format and unplayed group-stage snapshot.

The original import carries 48 teams but six groups of eight. Keep all squads
and their order; the corrected preset groups consecutive sets of four.
"""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PATH = ROOT / "bin/mods/classics/classic/worldcup/WC2026.DIY"


def main():
    original = PATH.read_bytes()
    text = original.decode("utf-8")
    cup = json.loads(text)
    assert cup["num_diy_teams"] == 48
    assert all(row["gp"] == 0 for row in cup["stage_standings"])
    slot = cup["comp_slot"]["tournament_slots"][0]
    slot.update(groups=12, teams_per_group=4, matches_per_slot=3)
    stage = cup["comp_slot_stage"]
    stage.update(match_pairs_per_round=12, total_matches_in_round=4,
                 round_complete=2, competition_finished=1,
                 league_total_matches=3, section_half_group_count=2,
                 league_matches_per_section=6, league_matches_per_section_live=6)
    stage["phase_start_months"] = [40, 42, 44] + [0] * 125
    # matchdata_raw's two cached match counts are also represented by the typed
    # fields above. Keep the original little-endian snapshot consistent.
    stage["matchdata_raw"][6:10] = [6, 0, 6, 0]
    raw = cup["comp_scalars"]["primary_competition_context"]
    # DIYTournamentState's fixed, cross-target byte-array offsets (game_types.h).
    order = raw[0x41E:0x41E + 48]
    assert sorted(order) == list(range(48))
    for position, team in enumerate(order):
        raw[0x11A + team] = position // 4
    for offset, value in ((0x10, 12), (0x12, 4), (0x1A, 3)):
        raw[0x15A + offset:0x15C + offset] = [value, 0]
    raw[0x176:0x176 + 90] = [40, 42, 44] + [0] * 87
    # Preserve the compact one-root-field-per-line format and line endings.
    old = json.loads(text)
    for key in ("comp_scalars", "comp_slot", "comp_slot_stage"):
        before = json.dumps(old[key], separators=(",", ":"), ensure_ascii=False)
        after = json.dumps(cup[key], separators=(",", ":"), ensure_ascii=False)
        assert text.count(before) == 1, key
        text = text.replace(before, after, 1)
    PATH.write_bytes(text.encode("utf-8"))


if __name__ == "__main__":
    main()
