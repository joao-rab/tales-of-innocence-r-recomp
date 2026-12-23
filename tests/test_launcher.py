"""Exercise the launcher driver with synthetic inputs and build outputs."""
import argparse
from contextlib import redirect_stdout
import io
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "kit"))
import launcher


def fake_build(args, game, stage):
    for name in launcher.REQUIRED + ["libc.img"]:
        path = stage / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(b"generated")


class LauncherSetup(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name).resolve()
        self.data = root / "recomp data"
        self.data.mkdir()
        game = root / "Vita copy"
        (game / "sce_sys").mkdir(parents=True)
        (game / "sce_sys/param.sfo").touch()
        (game / "eboot.bin").write_bytes(b"game")
        self.args = argparse.Namespace(game=game, nativ=root, pup=None, license=None)

    @patch.object(launcher, "check_inputs")
    @patch.object(launcher, "build", side_effect=fake_build)
    def test_reuse_and_rebuild_preserve_user_files(self, build, check):
        launcher.prepare(self.args, self.data)
        dest = self.data / "game"
        user_files = ["settings.ini", "fs/savedata0/slot", "cheats/PCSG00009.psv",
                      "textures/import/PCSG00009/test"]
        for name in user_files:
            (dest / name).write_bytes(b"keep")
        self.args.game = None
        output = io.StringIO()
        with redirect_stdout(output):
            launcher.prepare(self.args, self.data)
        self.assertIn("progress 1 Already built", output.getvalue())
        self.assertEqual(build.call_count, 1)

        (dest / "libc.img").unlink()
        build.side_effect = RuntimeError("interrupted")
        with self.assertRaisesRegex(RuntimeError, "interrupted"):
            launcher.prepare(self.args, self.data)
        leftover = self.data / "cache/build"
        leftover.mkdir()
        (leftover / "incomplete").touch()
        build.side_effect = fake_build
        launcher.prepare(self.args, self.data)
        self.assertTrue((dest / "libc.img").is_file())
        self.assertFalse(leftover.exists())
        for name in user_files:
            self.assertEqual((dest / name).read_bytes(), b"keep")

    def test_missing_game(self):
        self.args.game = None
        with self.assertRaisesRegex(SystemExit, "wrong-input game"):
            launcher.prepare(self.args, self.data)

    @patch.object(launcher, "check", return_value=None)
    @patch.object(launcher.subprocess, "run")
    def test_license_is_optional_and_checked_when_supplied(self, info, check):
        self.args.pup = self.data.parent / "firmware.pup"
        self.args.pup.write_bytes(b"SCEUF")
        info.return_value.stdout = "game PCSG00009 1.00"
        info.return_value.returncode = 0
        launcher.check_inputs(self.args, self.args.game)
        self.args.license = self.data.parent / "license.txt"
        self.args.license.touch()
        with self.assertRaisesRegex(SystemExit, "wrong-input license"):
            launcher.check_inputs(self.args, self.args.game)
        self.args.license = self.data.parent / "work.bin"
        self.args.license.touch()
        launcher.check_inputs(self.args, self.args.game)

    @patch.object(launcher, "check", return_value=None)
    @patch.object(launcher.subprocess, "run")
    def test_pfs_copy_uses_its_own_license(self, info, check):
        self.args.pup = self.data.parent / "firmware.pup"
        self.args.pup.write_bytes(b"SCEUF")
        info.return_value.stdout = "game PCSG00009 1.00"
        info.return_value.returncode = 0
        game = self.args.game
        (game / "sce_pfs").mkdir()
        with self.assertRaisesRegex(SystemExit, "wrong-input license"):
            launcher.check_inputs(self.args, game)
        (game / "sce_sys/package").mkdir()
        (game / "sce_sys/package/work.bin").touch()
        launcher.check_inputs(self.args, game)


if __name__ == "__main__":
    unittest.main()
