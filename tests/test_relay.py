import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


class RelayConfigTests(unittest.TestCase):
    def test_relay_url_single_source_of_truth(self) -> None:
        portal = json.loads((ROOT / "config" / "web-portal.json").read_text(encoding="utf-8"))
        url = portal["relayUrl"]
        self.assertTrue(url.endswith("/v1/games/coded2k5"), url)
        # Ensure CMakeLists.txt reads relayUrl from config/web-portal.json rather than hardcoding it
        cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertNotIn("relay-save-now.sss-net.workers.dev", cmake)

    def test_readme_has_no_html_tags(self) -> None:
        import re
        readme = (ROOT / "README.md").read_text(encoding="utf-8")
        self.assertIsNone(re.search(r"<[a-zA-Z/][^>]*>", readme), "README.md must use pure Markdown with no HTML tags")

    def test_web_storage_prefixed_with_coded2k5(self) -> None:
        app_js = (ROOT / "web" / "app.js").read_text(encoding="utf-8")
        storage_js = (ROOT / "web" / "storage.js").read_text(encoding="utf-8")
        web_cpp = (ROOT / "src" / "web" / "main.cpp").read_text(encoding="utf-8")
        self.assertIn("/coded2k5/ms0", app_js)
        self.assertIn("/coded2k5/ms0", web_cpp)
        self.assertIn("coded2k5-settings", app_js)
        self.assertIn("coded2k5-disc.iso", app_js)
        self.assertIn("coded2k5-storage-asked", storage_js)
        self.assertNotIn("bomb2k5", app_js.lower().replace("https://github.com/vfansss/bomb2k5", ""))
        self.assertNotIn("hell2k-mc-", app_js)


if __name__ == "__main__":
    unittest.main()
