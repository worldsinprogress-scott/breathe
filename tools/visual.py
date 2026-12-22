"""Compare captures to the accepted 2x reference set. Keep diffs for human review."""
import sys
from pathlib import Path
from PIL import Image, ImageChops, ImageStat, ImageCms, ImageDraw
import io

def srgb(path):
    im = Image.open(path)
    rgb = im.convert("RGB")
    if "icc_profile" in im.info:
        return ImageCms.profileToProfile(rgb, io.BytesIO(im.info["icc_profile"]), ImageCms.createProfile("sRGB"))
    return rgb

base = Path(__file__).resolve().parents[1] / 'verification'
out = Path(sys.argv[1])
qt = sys.argv[2] == 'qt'
diffs = out.parent / 'diffs'
diffs.mkdir(exist_ok=True)
errors = []
count = 0
for theme in ('light','dark'):
    for name in 'idle hover rest paused reminder inhale hold exhale sip rhythm hours sound orb practice'.split():
        file = f'{theme}-{name}.png'
        a,b = (srgb(p/file) for p in (base,out))
        assert a.size == b.size, file
        delta = ImageChops.difference(a,b)
        delta.save(diffs/file)
        panel = a.width==848
        if panel:
            # The deadline and schedule status depend on the local clock.
            ImageDraw.Draw(delta).rectangle((48,168,480,228), fill='black')
        else:
            # Keep the comparison focused on the orb rather than its neutral surround.
            delta=delta.crop((92,68,388,364))
            if name=='hover':
                assert sum(ImageStat.Stat(b.crop((64,335,415,387))).mean)<360
        mae=sum(ImageStat.Stat(delta).mean)/3
        # Platform fonts, native controls and phase sampling times differ.
        limit=(16 if qt else 5) if panel else (14 if qt else 8)
        print(f'{file} mean error {mae:.3f}/255 (limit {limit})')
        if mae > limit: errors.append(file)
        count+=1
if errors:
    raise SystemExit('Inspect visual regressions: '+', '.join(errors))
print(f'{count} comparisons within tolerance. Review diff images before release.')
