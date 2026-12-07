"""Release packaging for S31 and legacy-layout P4 boards."""
import contextlib
import importlib.util
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("make_release", ROOT / "tools" / "make_release.py")
release = importlib.util.module_from_spec(spec)
spec.loader.exec_module(release)


class ReleaseTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        common = self.root / "components" / "lx_common" / "include"
        common.mkdir(parents=True)
        (common / "lx_common.h").write_text('#define LX_LAUNCHER_VERSION "0.40.1"\n')
        (self.root / "boards").mkdir()

    def board(self, name, target):
        board = self.root / "boards" / name
        (board / "board").mkdir(parents=True)
        (board / "board" / "idf_component.yml").write_text("dependencies: {}\n")
        (board / "sdkconfig.board").write_text(f'CONFIG_IDF_TARGET="{target}"\n')
        build = self.root / "launcher" / f"build_{name}"
        (build / "config").mkdir(parents=True)
        (build / "config" / "sdkconfig.json").write_text(json.dumps({"IDF_TARGET": target}))
        (build / f"launcher_{name}.bin").write_bytes(b"0.40.1" + b"\0" * release.OLD_SLOT)

    def run_release(self):
        out = self.root / "out"
        with mock.patch.object(release, "ROOT", str(self.root)), \
                mock.patch.object(sys, "argv", ["make_release.py", "--out", str(out)]), \
                mock.patch.object(release.subprocess, "run") as merge, \
                contextlib.redirect_stdout(io.StringIO()):
            release.main()
        return json.loads((out / "latest.json").read_text()), merge

    def test_s31_large_image_uses_s31_and_needs_no_legacy_bridge(self):
        self.board("waveshare_s31_43", "esp32s31")
        manifest, merge = self.run_release()
        args = merge.call_args.args[0]
        self.assertEqual(args[args.index("--chip") + 1], "esp32s31")
        self.assertEqual(manifest["boards"]["waveshare_s31_43"]["version"], "0.40.1")

    def test_p4_large_image_still_requires_bridge(self):
        self.board("guition_p4_7", "esp32p4")
        with self.assertRaisesRegex(SystemExit, "need a bridge release"):
            self.run_release()


if __name__ == "__main__":
    unittest.main()
