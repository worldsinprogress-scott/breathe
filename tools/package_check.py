"""Test extracted or installed packages using disposable local profiles."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess as sp
import sys
import tempfile
from media import validate

def run(*args, **options):
    return sp.run(list(map(str,args)), check=True, timeout=90, **options)

def smoke(exe, assets, work):
    validate(assets)
    assert (assets/'SHA256SUMS').read_bytes()==(work.parent/'assets/SHA256SUMS').read_bytes()
    home=work/'profile'
    home.mkdir(exist_ok=True)
    prefs=home/'settings.json'
    env=dict(os.environ,BREATHE_TEST_ROOT=str(home))
    for key in ('QML_IMPORT_PATH','QML2_IMPORT_PATH','QT_PLUGIN_PATH','LD_LIBRARY_PATH','QT_HOME','QT_ROOT_DIR'):
        env.pop(key,None)
    if sys.platform=='win32':
        env['PATH']=os.environ['SystemRoot']+r'\System32;'+os.environ['SystemRoot']
    # Both hosts must tolerate a corrupt profile and an abandoned lock.
    if not prefs.exists():
        prefs.write_text('{broken')
        (home/('.breathe.lock' if sys.platform=='darwin' else 'breathe.lock')).write_text('99999999\nBreathe\n\n')
    run(exe,'--smoke',env=env,cwd=work)
    state=json.loads(prefs.read_bytes())
    assert state['schema']==1 and state['interval'] in (15,37)
    actual=state['interval']
    if actual==37:
        print('PASS saved settings survived reinstall')
    else:
        state['interval']=37
        prefs.write_text(json.dumps(state))
    return actual

def mac(image,work):
    run('hdiutil','verify',image,stdout=sp.DEVNULL)
    mount=work/'mounted'
    mount.mkdir()
    run('hdiutil','attach','-readonly','-nobrowse','-mountpoint',mount,image)
    try:
        app=work/'Breathe.app'
        for expected in (15,37):
            run('ditto',mount/'Breathe.app',app)
            exe=app/'Contents/MacOS/Breathe'
            run('codesign','--verify','--deep','--strict',app)
            run('lipo',exe,'-verify_arch','arm64')
            for line in sp.check_output(['otool','-L',exe],text=True).splitlines()[1:]:
                assert line.strip().startswith(('/System/','/usr/lib/')),line
            assert smoke(exe,app/'Contents/Resources',work)==expected
            shutil.rmtree(app)
            assert not app.exists()
    finally:
        run('hdiutil','detach',mount)
    print('PASS DMG integrity, arm64, system dependencies, ad-hoc signature, copy, relaunch, removal')

def windows(installer,work):
    target=work/'installed'
    for expected in (15,37):
        run(installer,'/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART','/DIR='+str(target))
        exe=target/'Breathe.exe'
        with exe.open('rb') as f:
            f.seek(60);offset=int.from_bytes(f.read(4),'little');f.seek(offset)
            assert f.read(6)==b'PE\0\0\x64\x86'
        assert (target/'platforms/qwindows.dll').is_file()
        assert smoke(exe,target/'assets',work)==expected
    run(target/'unins000.exe','/VERYSILENT','/NORESTART')
    assert not exe.exists()

def linux(path,work):
    for expected in (15,37):
        if path.suffix=='.deb':
            dest=work/'deb'
            run('dpkg-deb','--extract',path,dest)
            root=dest/'opt/breathe'
            launcher=root/'AppRun'
        else:
            run(path,'--appimage-extract',cwd=work,stdout=sp.DEVNULL)
            dest=work/'squashfs-root'
            root=dest
            launcher=root/'AppRun'
        exe=root/'usr/bin/Breathe'
        assert 'x86-64' in sp.check_output(['file',exe],text=True)
        deps=sp.check_output(['ldd',exe],text=True,env=dict(os.environ,LD_LIBRARY_PATH=str(root/'usr/lib')))
        assert 'not found' not in deps
        assert smoke(launcher,root/'usr/bin/assets',work)==expected
        shutil.rmtree(dest)
        assert not dest.exists()
    print('PASS Linux extraction, dependencies, repeat install and removal')

if __name__=='__main__':
    build=Path(sys.argv[1]).resolve()
    for arg in sys.argv[2:]:
        artifact=Path(arg).resolve()
        with tempfile.TemporaryDirectory(dir=build) as temp:
            {'darwin':mac,'linux':linux,'win32':windows}[sys.platform](artifact,Path(temp))
        print(hashlib.sha256(artifact.read_bytes()).hexdigest(),artifact.name)
