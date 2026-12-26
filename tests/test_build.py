import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))
import build  # noqa: E402


class BuildTests(unittest.TestCase):
    def test_version_valid(self) -> None:
        self.assertRegex(build.project_version(), r"^\d+\.\d+\.\d+(-[0-9A-Za-z.-]+)?$")

    def test_building_md_mentions_every_public_command(self) -> None:
        doc = (ROOT / "BUILDING.md").read_text(encoding="utf-8")
        for category, commands in build.COMMANDS.items():
            for cmd in commands:
                if cmd.internal:
                    continue
                if cmd.systems and build.SYSTEM not in cmd.systems:
                    continue
                self.assertIn(cmd.name, doc, f"BUILDING.md does not mention {category} {cmd.name}")


if __name__ == "__main__":
    unittest.main()
