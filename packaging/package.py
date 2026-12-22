"""Build native unsigned Windows and Linux packages from one CMake install tree."""
from pathlib import Path
import shutil
import subprocess as sp
import sys
import os
import tempfile
import re
import hashlib
import urllib.request

source=Path(__file__).resolve().parents[1]
build=Path(sys.argv[1]).resolve()
qt=Path(sys.argv[2]).resolve()
version=re.search(r'project\(Breathe VERSION ([\d.]+)',(source/'CMakeLists.txt').read_text())[1]
def run(*args,**kwargs):
    sp.run(list(map(str,args)),check=True,**kwargs)

def notices(dest):
    dest.mkdir(parents=True,exist_ok=True)
    for file in ('LICENSE','NOTICE.md'):
        shutil.copy2(source/file,dest)
    for name in ('GPL-3.0-only','LGPL-3.0-only'):
        url=f'https://raw.githubusercontent.com/qt/qtbase/v6.8.3/LICENSES/{name}.txt'
        with urllib.request.urlopen(url,timeout=45) as f:
            data=f.read()
        expected={'GPL-3.0-only':'8ceb4b9ee5adedde47b31e975c1d90c73ad27b6b165a1dcd80c7c545eb65b903',
                  'LGPL-3.0-only':'da7eabb7bafdf7d3ae5e9f223aa5bdc1eece45ac569dc21b3b037520b4464768'}
        if hashlib.sha256(data).hexdigest()!=expected[name]: raise ValueError(name)
        (dest/(name+'.txt')).write_bytes(data)

def windows(stage):
    target=stage/'bin'
    run(qt/'bin/windeployqt.exe','--release','--qmldir',source/'src/qt',
        '--no-translations','--no-ffmpeg','--no-compiler-runtime',target/'Breathe.exe')
    # App-local VC++ runtime, with no privileged runtime installer.
    msvc=Path(os.environ['VCToolsRedistDir'])/'x64'
    for dll in msvc.glob('Microsoft.VC*.CRT/*.dll'):
        shutil.copy2(dll,target)
    if not (target/'msvcp140.dll').exists(): raise RuntimeError('VC++ redistributable missing')
    notices(target/'licenses')
    iscc=shutil.which('ISCC') or Path(os.environ['ProgramFiles(x86)'])/'Inno Setup 6/ISCC.exe'
    run(iscc,'/DVersion='+version,'/DStage='+str(target),'/DDestination='+str(build),source/'packaging/windows.iss')

def linux(stage):
    root=stage.parent/'AppDir'
    root.mkdir()
    stage.rename(root/'usr')
    usr=root/'usr'
    lib=usr/'lib'
    lib.mkdir()
    notices(usr/'share/doc/breathe')
    shutil.copy2(source/'packaging/AppRun',root/'AppRun')
    (root/'AppRun').chmod(0o755)
    shutil.copy2(source/'packaging/breathe.desktop',root/'breathe.desktop')
    shutil.copy2(usr/'bin/assets/Icon.png',root/'breathe.png')
    # Include platform backends and only the QML imports used by the glass window.
    for item in ('platforms','platforminputcontexts','imageformats','iconengines',
                 'xcbglintegrations','wayland-decoration-client','wayland-graphics-integration-client',
                 'wayland-shell-integration'):
        src=qt/'plugins'/item
        if src.exists():shutil.copytree(src,usr/'plugins'/item)
    for item in ('QtQuick','QtQml','QtQml/Models','QtQml/WorkerScript','QtQuick/Window'):
        src=qt/'qml'/item
        if not src.is_dir():continue
        dst=usr/'qml'/item
        dst.mkdir(parents=True,exist_ok=True)
        for file in src.iterdir():
            if file.is_file():shutil.copy2(file,dst)
    for plugin in ('libqxcb.so','libqwayland-generic.so'):
        if not (usr/'plugins/platforms'/plugin).exists():raise RuntimeError(plugin+' missing')
    (usr/'bin/qt.conf').write_text('[Paths]\nPrefix=..\nLibraries=lib\nPlugins=plugins\nQmlImports=qml\n')
    env=dict(os.environ,LD_LIBRARY_PATH=str(qt/'lib'))
    for elf in [usr/'bin/Breathe',*usr.rglob('*.so')]:
        output=sp.check_output(['ldd',elf],text=True,env=env)
        for line in output.splitlines():
            if 'not found' in line: raise RuntimeError(str(elf)+' '+line)
            fields=line.strip().split()
            if len(fields)>2 and fields[1]=='=>' and fields[2].startswith(str(qt)+'/'):
                dest=lib/fields[0]
                if not dest.exists():shutil.copy2(fields[2],dest)
        run('patchelf','--remove-rpath',elf)
    image=build/f'Breathe-{version}-linux-x86_64.AppImage'
    tool=Path(sys.argv[3]).resolve()
    if hashlib.sha256(tool.read_bytes()).hexdigest()!='df3baf5ca5facbecfc2f3fa6713c29ab9cefa8fd8c1eac5d283b79cab33e4acb':
        raise ValueError('Unexpected AppImage tool')
    tool.chmod(0o755)
    run(tool,'--appimage-extract',cwd=root.parent,stdout=sp.DEVNULL)
    run(root.parent/'squashfs-root/AppRun',root,image,
        env=dict(os.environ,ARCH='x86_64',VERSION=version))
    image.chmod(0o755)
    deb=root.parent/'deb'
    for folder in ('DEBIAN','usr/bin','usr/share/applications','usr/share/icons/hicolor/1024x1024/apps','opt'):
        (deb/folder).mkdir(parents=True,exist_ok=True)
    shutil.copy2(root/'breathe.desktop',deb/'usr/share/applications/breathe.desktop')
    shutil.copy2(root/'breathe.png',deb/'usr/share/icons/hicolor/1024x1024/apps/breathe.png')
    root.rename(deb/'opt/breathe')
    (deb/'usr/bin/breathe').symlink_to('/opt/breathe/AppRun')
    (deb/'DEBIAN/control').write_text(f'''Package: breathe-desktop
Version: {version}
Section: utils
Priority: optional
Architecture: amd64
Maintainer: Breathe contributors
Depends: libc6 (>= 2.35), libstdc++6, libgl1, libegl1, libxkbcommon-x11-0, libxcb-cursor0, libxcb-icccm4, libxcb-keysyms1, libxcb-image0, libxcb-render-util0, libx11-xcb1, libxcb-xinerama0, libxcb-randr0, libxcb-shape0, libxcb-sync1, libxcb-xfixes0, libfontconfig1, libdbus-1-3, libpulse0, libwayland-client0, libwayland-egl1
Description: A quiet offline breathing reminder for the desktop
''')
    run('dpkg-deb','--root-owner-group','--build',deb,build/f'breathe-desktop_{version}_amd64.deb')

with tempfile.TemporaryDirectory(dir=build) as tmp:
    stage=Path(tmp)/'install'
    run('cmake','--install',build,'--config','Release','--prefix',stage)
    if sys.platform=='win32':windows(stage)
    elif sys.platform=='linux':linux(stage)
    else:raise SystemExit('Use CPack on macOS')
