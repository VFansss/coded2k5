import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))
import build  # noqa: E402


def make_fake_psp_iso(path: Path, disc_id: str) -> None:
    """Writes a minimal valid ISO 9660 image containing UMD_DATA.BIN with `disc_id`."""
    sector = 2048
    buf = bytearray(sector * 20)
    # Sector 16: Primary Volume Descriptor
    pvd = 16 * sector
    buf[pvd] = 1
    buf[pvd + 1:pvd + 6] = b"CD001"
    # Root directory record at PVD + 156: LBA=18 (at +158), size=2048 (at +166)
    struct.pack_into("<I", buf, pvd + 158, 18)
    struct.pack_into("<I", buf, pvd + 166, sector)

    # Sector 19: UMD_DATA.BIN content
    umd_bytes = f"{disc_id}|0000000000000000|0001|G".encode("ascii")
    buf[19 * sector:19 * sector + len(umd_bytes)] = umd_bytes

    # Sector 18: Root directory entry for UMD_DATA.BIN;1
    name = b"UMD_DATA.BIN;1"
    rec_len = 33 + len(name) + ((33 + len(name)) % 2)
    root_off = 18 * sector
    buf[root_off] = rec_len
    struct.pack_into("<I", buf, root_off + 2, 19)
    struct.pack_into("<I", buf, root_off + 10, len(umd_bytes))
    buf[root_off + 25] = 0  # regular file
    buf[root_off + 32] = len(name)
    buf[root_off + 33:root_off + 33 + len(name)] = name

    path.write_bytes(buf)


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

    def test_private_commands_route_only_to_private_dir(self) -> None:
        all_cmds = build.all_commands()
        priv_builds = [c for c in all_cmds["build"] if c.name.endswith("-private")]
        self.assertGreaterEqual(len(priv_builds), 5)  # windows/linux/macos/web/android-private
        for cmd in priv_builds:
            self.assertTrue(cmd.private, f"{cmd.name} must have private=True")
            self.assertEqual(build.output_dir(cmd).parent, build.PRIVATE_DIR)
        for_private = [c for c in all_cmds["chain"] if c.name == "for-private"]
        self.assertEqual(len(for_private), 1)
        self.assertTrue(for_private[0].private)

    def test_find_both_isos_errors_if_either_iso_is_missing(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            # Neither ISO present -> error mentions both
            with self.assertRaises(build.ToolError) as ctx:
                build.find_both_isos(t)
            self.assertIn("Coded Arms", str(ctx.exception))
            self.assertIn("Contagion", str(ctx.exception))

            # Only Coded Arms present -> error mentions Contagion
            ca1 = t / "ca1.iso"
            make_fake_psp_iso(ca1, "ULES-00124")
            with self.assertRaises(build.ToolError) as ctx:
                build.find_both_isos(t)
            self.assertIn("Contagion", str(ctx.exception))

            # Only Contagion present -> error mentions Coded Arms
            ca1.unlink()
            ca2 = t / "ca2.iso"
            make_fake_psp_iso(ca2, "ULES-00718")
            with self.assertRaises(build.ToolError) as ctx:
                build.find_both_isos(t)
            self.assertIn("Coded Arms (", str(ctx.exception))

            # Both present -> succeeds
            make_fake_psp_iso(ca1, "ULUS-10019")
            found_ca1, found_ca2 = build.find_both_isos(t)
            self.assertEqual(found_ca1, ca1)
            self.assertEqual(found_ca2, ca2)


if __name__ == "__main__":
    unittest.main()
