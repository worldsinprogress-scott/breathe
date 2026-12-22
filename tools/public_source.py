"""Scan the release surface and optionally export it without repository history."""
import re
import sys
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

root = Path(__file__).resolve().parents[1]
paths = [root / n for n in ('README.md','LICENSE','NOTICE.md','CMakeLists.txt',
                              '.gitignore','.clang-format','build.command','verify.command')]
for folder in ('src','tools','cmake','packaging','.github/workflows','tests'):
    paths.extend(p for p in (root/folder).rglob('*') if p.is_file() and p.name!='.DS_Store'
                 and '__pycache__' not in p.parts)
paths.extend((root/'verification').glob('*.png'))
assert len([p for p in paths if p.suffix=='.png'])==28
patterns = [
    r'(?i)(?:[/\\](?:users|home)[/\\][^/\\\s]+|[a-z]:[/\\]users[/\\])',
    r'(?i)[\w.+-]+@[\w.-]+\.[a-z]{2,}',
    r'(?i)(?:gh[pousr]_[a-z0-9]{20,}|github_pat_[a-z0-9_]{20,}|AKIA[A-Z0-9]{16}|sk-[A-Za-z0-9_-]{30,})',
    r'-----BEGIN (?:\w+ )?PRIVATE KEY-----',
    r'(?i)(?:password|secret|access[_-]?key|api[_-]?key|token)\s*[:=]\s*["\x27][^\s"\x27]+',
    r'(?i)\b(?:studio[.]\w+|[a-z]{3}[ -]studio|studio[-]notes|playtest[-]notes|brief\.md)\b'
]
for p in paths:
    if p.is_symlink() or not p.is_file(): raise SystemExit(f'Invalid release entry {p.name}')
    data = p.read_bytes()
    text = data.decode('utf-8',errors='ignore') if p.suffix!='.png' else '\n'.join(
        m.decode('ascii') for m in re.findall(rb'[\x20-\x7e]{12,}',data))
    for pattern in patterns:
        if re.search(pattern,text):
            raise SystemExit(f'Check private content in {p.relative_to(root)}')
print(f'PASS {len(paths)} public files scanned')
if len(sys.argv)>1:
    target=Path(sys.argv[1])
    target.parent.mkdir(exist_ok=True,parents=True)
    with ZipFile(target,'w',compression=ZIP_DEFLATED) as package:
        for p in sorted(paths):
            package.write(p,'Breathe/'+p.relative_to(root).as_posix())
    print('Exported',target.name)
