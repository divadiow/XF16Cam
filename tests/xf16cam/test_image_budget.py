"""Package-level regression tests using small synthetic XR872 artifacts."""

import hashlib
import lzma
import struct
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
CONFIG = ROOT / "project/example/xf16cam/image/xr872/image_auto_cal.cfg"
CHECK = ROOT / "tools/xf16cam/check_image_budget.py"


class ImageBudgetTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.directory = Path(temp.name)
        primary = bytearray(635 * 1024)
        header = b"AWIH" + bytes(60)
        for kib, name in [(0, "boot_40M"), (32, "app"), (96, "app_xip"),
                          (597, "wlan_bl"), (600, "wlan_fw"), (634, "wlan_sdd_40M")]:
            data = name.encode()
            (self.directory / (name + ".bin")).write_bytes(data)
            pos = kib * 1024
            primary[pos:pos + len(header) + len(data)] = header + data
        self.serial = self.directory / "xr_system.img"
        self.serial.write_bytes(primary)
        self.ota = self.directory / "xr_system_img_xz.img"
        compressed = lzma.compress(primary[32 * 1024:])
        (self.directory / "image.xz").write_bytes(compressed)
        self.ota.write_bytes(header + compressed + bytes(44))

    def check(self, error=None):
        result = subprocess.run([sys.executable, str(CHECK), "--config", str(CONFIG),
                                 "--image-dir", str(self.directory)],
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, int(error is not None), result.stderr)
        if error:
            self.assertIn(error, result.stderr)

    def test_matching_images(self):
        self.check()

    def test_variant_packaging(self):
        for variant, prefix, limit, addr, size, marker in (
                ("no_ptz", "image", 636, 640, 372, b""),
                ("kement_netlog", "kement", 1532, 1536, 1024, b"KEM4XZ01")):
            with self.subTest(variant=variant):
                name = prefix + "_auto_cal.cfg"
                (self.directory / name).write_bytes((CONFIG.parent / name).read_bytes())
                primary = bytearray(self.serial.read_bytes()[:635 * 1024])
                if marker:
                    primary.extend(bytes(896 * 1024))
                    primary[1493 * 1024:] = primary[597 * 1024:635 * 1024]
                layout = struct.pack("<III", 0x1000ff, addr * 1024, size << 16 | limit)
                primary[40:52] = layout
                self.serial.write_bytes(primary)
                payload = lzma.compress(primary[32 * 1024:])
                (self.directory / "image.xz").write_bytes(payload)
                header = bytearray(primary[:64])
                struct.pack_into("<I", header, 12, len(payload))
                raw = header + payload
                raw += struct.pack("<IHHHH16s16x", 0x55aaff, 16, 256, 2, 0,
                                   hashlib.md5(raw).digest())
                self.ota.write_bytes(raw)
                output = self.directory / "update.img"
                cmd = [sys.executable, str(CHECK), "--variant", variant,
                       "--image-dir", str(self.directory), "--ota-output", str(output)]
                result = subprocess.run(cmd, capture_output=True)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(output.read_bytes(), marker + raw)
                output.unlink()
                raw[-32] ^= 1
                self.ota.write_bytes(raw)
                result = subprocess.run(cmd, capture_output=True)
                self.assertIn(b"invalid OTA length or MD5", result.stderr)
                self.assertFalse(output.exists())

    def test_missing_package(self):
        self.ota.unlink()
        self.check("missing artifact")

    def test_section_header_counts(self):
        (self.directory / "wlan_fw.bin").write_bytes(bytes(34 * 1024 - 63))
        self.check("exceeds its partition by 1 bytes")

    def test_stale_update(self):
        with self.serial.open("ab") as image:
            image.write(b"x")
        self.check("decompressed bytes differ")

    def test_wrapper_counts_against_reserve(self):
        with self.ota.open("ab") as image:
            image.truncate(308 * 1024 + 1)
        self.check("packaged OTA image violates")


if __name__ == "__main__":
    unittest.main()
