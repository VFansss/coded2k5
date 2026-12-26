import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import publish_check  # noqa: E402


class PublishCheckTests(unittest.TestCase):
    def test_rules_customized(self) -> None:
        rules = publish_check.load_rules(ROOT)
        self.assertTrue(rules.customized)

    def test_rejects_kceo_archive_magic(self) -> None:
        rules = publish_check.load_rules(ROOT)
        problems = publish_check.check_blob("renamed.dat", b"KCEO\x00\x00\x00\x00", rules, built=True)
        self.assertTrue(any("KCEO" in p for p in problems))

    def test_rejects_kss_sound_magic(self) -> None:
        rules = publish_check.load_rules(ROOT)
        problems = publish_check.check_blob("sound.dat", b"KSS \x00\x00\x00\x00", rules, built=True)
        self.assertTrue(any("KSS" in p for p in problems))

    def test_rejects_generated_code(self) -> None:
        rules = publish_check.load_rules(ROOT)
        problems = publish_check.check_blob("unit.cpp", b"void sub_08804000(Runtime& rt) {}", rules, built=False)
        self.assertTrue(any("generated" in p for p in problems))


if __name__ == "__main__":
    unittest.main()
