"""Validate the complete shared asset set without a third-party decoder."""
from hashlib import sha256
from pathlib import Path
import sys
import wave
import array

def validate(root, create=False):
    names = ['Icon.png', 'hill0.png', 'hill1.png']
    names += [f'glass{i}{j}.png' for i in range(5) for j in range(2)]
    names += [f'note{i}.wav' for i in range(7)]
    lines = []
    for name in sorted(names):
        path = root / name
        data = path.read_bytes()
        if name.endswith('.wav'):
            with wave.open(str(path), 'rb') as f:
                duration = 10 if name[4] in '012' else 2
                assert f.getparams()[:4] == (2, 2, 44100, 44100 * duration)
                samples = array.array('h', f.readframes(f.getnframes()))
                assert samples[0] == samples[-1] == 0
                assert 0 < max(map(abs, samples)) < 32767
        else:
            assert data.startswith(b'\x89PNG\r\n\x1a\n') and data[-8:-4] == b'IEND'
        lines.append(sha256(data).hexdigest() + '  ' + name)
    manifest = root / 'SHA256SUMS'
    value = '\n'.join(lines) + '\n'
    if create:
        manifest.write_bytes(value.encode())
    if manifest.read_text() != value:
        raise SystemExit('Asset checksum mismatch')
    print('Verified 13 PNGs and 7 stereo WAVs')

if __name__ == '__main__':
    validate(Path(sys.argv[2]), sys.argv[1] == 'manifest')
