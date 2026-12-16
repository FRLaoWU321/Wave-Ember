"""Validate source-owned audio fixtures before building; no build cache needed."""
import hashlib
import json
import sys
from pathlib import Path


def verify(root: Path) -> None:
    manifest = json.loads((root / 'manifest.json').read_text(encoding='utf-8'))
    if len(manifest) != 6:
        raise AssertionError('Expected the six reference recordings')
    for relative, expected in manifest.items():
        path = root / relative
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != expected:
            raise AssertionError(f'Missing or changed audio fixture: {path}')
    for script in Path(__file__).parent.glob('*.py'):
        if 'build' + '/demos' in script.read_text(encoding='utf-8'):
            raise AssertionError(f'Test still depends on disposable build recordings: {script}')
    print('Six source audio fixtures verified; tests do not depend on build-cache recordings.')


if __name__ == '__main__':
    verify(Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).parent / 'fixtures')
