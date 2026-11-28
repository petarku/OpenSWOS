import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'scripts'))
from challenge_groups import build, emit
from team_stars import team_half_stars


class GroupsTest(unittest.TestCase):
    def test_thresholds(self):
        self.assertEqual([team_half_stars(n) for n in (11, 12, 16, 17, 82, 83, 88, 89, 110)],
                         [1, 2, 2, 2, 7, 8, 8, 9, 9])

    def test_world_file_categories_and_deterministic_output(self):
        with tempfile.TemporaryDirectory() as folder:
            for file in (8, 72, 73, 80, 85, 100, 197):
                data = {'country': file, 'teams': [{'team': {
                    'country_number': file, 'team_ordinal': 0,
                    'player_numbers': list(range(16))},
                    'players': [{'price': 0} for _ in range(16)]}]}
                Path(folder, f'{file}.json').write_text(json.dumps(data), encoding='utf-8')
            groups, digest = build(folder)
            self.assertEqual(groups[0][0], [8 << 8, 73 << 8, 197 << 8])
            self.assertEqual(groups[1][0], [80 << 8, 85 << 8])
            again, again_digest = build(folder)
            self.assertEqual(emit('9697', groups, digest, ''), emit('9697', again, again_digest, ''))
            Path(folder, 'duplicate.json').write_bytes(Path(folder, '8.json').read_bytes())
            with self.assertRaisesRegex(ValueError, 'duplicate'):
                build(folder)


if __name__ == '__main__':
    unittest.main()
