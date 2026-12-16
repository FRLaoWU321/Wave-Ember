import contextlib
import io
import shutil
import tempfile
import unittest
from pathlib import Path

from verify_fixture_layout import verify


class FixtureLayoutTests(unittest.TestCase):
    def test_source_fixtures_work_without_build_directory(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / 'fixtures'
            shutil.copytree(Path(__file__).parent / 'fixtures', root)
            self.assertFalse((Path(temporary) / 'build').exists())
            with contextlib.redirect_stdout(io.StringIO()):
                verify(root)

    def test_missing_and_changed_recording_are_rejected(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / 'fixtures'
            shutil.copytree(Path(__file__).parent / 'fixtures', root)
            recording = next(root.rglob('*.wav'))
            original = recording.read_bytes()
            recording.unlink()
            with self.assertRaisesRegex(AssertionError, 'Missing or changed'):
                verify(root)
            recording.write_bytes(original + b'changed')
            with self.assertRaisesRegex(AssertionError, 'Missing or changed'):
                verify(root)


if __name__ == '__main__':
    unittest.main()
