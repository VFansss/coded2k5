"""Verifies Android DocumentsProvider manifest contract and path sandboxing."""

import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MANIFEST = ROOT / "android" / "app" / "src" / "main" / "AndroidManifest.xml"
PROVIDER = ROOT / "android" / "app" / "src" / "main" / "java" / "org" / "coded2k5" / "app" / "CodedDocumentsProvider.java"
ANDROID = "{http://schemas.android.com/apk/res/android}"


class AndroidDocumentsProviderTests(unittest.TestCase):
    def test_manifest_declares_valid_documents_provider(self) -> None:
        root = ET.parse(MANIFEST).getroot()
        provider = root.find("application/provider")
        self.assertIsNotNone(provider, "AndroidManifest.xml must declare a <provider>")
        assert provider is not None
        self.assertEqual(provider.get(ANDROID + "name"), ".CodedDocumentsProvider")
        self.assertEqual(provider.get(ANDROID + "authorities"), "${applicationId}.saves")
        self.assertEqual(provider.get(ANDROID + "exported"), "true")
        self.assertEqual(provider.get(ANDROID + "grantUriPermissions"), "true")
        self.assertEqual(provider.get(ANDROID + "permission"), "android.permission.MANAGE_DOCUMENTS")

        actions = [
            action.get(ANDROID + "name")
            for action in provider.findall("intent-filter/action")
        ]
        # Must be android.content.action.DOCUMENTS_PROVIDER (DocumentsContract.PROVIDER_INTERFACE),
        # NOT android.intent.action.DOCUMENTS_PROVIDER — otherwise DocumentsUI ignores the provider.
        self.assertIn("android.content.action.DOCUMENTS_PROVIDER", actions)
        self.assertNotIn("android.intent.action.DOCUMENTS_PROVIDER", actions)

    def test_provider_matches_authority_and_tree_flags(self) -> None:
        source = PROVIDER.read_text(encoding="utf-8")
        self.assertIn('getPackageName() + ".saves"', source)
        self.assertIn("Root.FLAG_LOCAL_ONLY", source)
        self.assertIn("Root.FLAG_SUPPORTS_CREATE", source)
        self.assertIn("Root.FLAG_SUPPORTS_IS_CHILD", source)
        self.assertIn("getCanonicalPath()", source)


if __name__ == "__main__":
    unittest.main()
