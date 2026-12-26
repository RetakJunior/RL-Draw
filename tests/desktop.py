"""Exercise a fresh profile without touching the user's workspaces or documents."""
import os
import sqlite3
import shutil
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile
import zlib
from xml.etree import ElementTree as ET

binary = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory(prefix='rl-desktop-', dir='/dev/shm' if os.access('/dev/shm', os.W_OK) else None) as tmp:
    home = Path(tmp)
    config = home / 'config/rldraw'
    config.mkdir(parents=True)
    (config / 'kritadisplayrc').write_text('[General]\nOpenGLRenderer=none\n')
    env = dict(os.environ, HOME=tmp, XDG_CONFIG_HOME=str(home / 'config'),
               XDG_CACHE_HOME=str(home / 'cache'), XDG_DATA_HOME=str(home / 'data'),
               QT_QPA_PLATFORM='offscreen', QT_QPA_OFFSCREEN_NO_GLX='1',
               RLDRAW_SMOKE_TEST=tmp)
    samples = home / 'fixtures'
    samples.mkdir()
    engine = binary.parents[1] / 'engine-source/libs'
    shutil.copy(next((engine / 'brush/tests/data').glob('*.abr')), samples)
    shutil.copy(engine / 'image/tests/data/conflicting-patterns/preset-stripes-cross.kpp', samples)
    tip = binary.parents[1] / 'share/rldraw/patterns/01_canvas.png'
    db = sqlite3.connect(samples / 'ink.sut')
    db.executescript("""
        CREATE TABLE Node(NodeName TEXT);
        INSERT INTO Node VALUES ('Sample Ink');
        CREATE TABLE Variant(BrushSize REAL, Opacity REAL, BrushInterval REAL, BrushPatternImageArray BLOB, TextureImage BLOB);

        CREATE TABLE MaterialFile(FileData BLOB, OriginalPath TEXT);
    """)
    db.execute("INSERT INTO Variant VALUES(42,85,1,?,?)", ('brush.layer'.encode('utf-16le'), 'paper.layer'.encode('utf-16le')))
    for ref in ('paper.layer', 'brush.layer'):
        db.execute("INSERT INTO MaterialFile VALUES (?,?)", (b'container' + tip.read_bytes(), ref))
    db.commit()
    db.close()
    (home / 'invalid.sut').write_bytes(b'broken')
    # Old generated presets are repaired in place at startup. Intentional
    # stamps must survive migration byte for byte.
    imported = home / 'data/rldraw/paintoppresets'
    imported.mkdir(parents=True)
    stock = binary.parents[1] / 'share/rldraw/paintoppresets'
    legacy = imported / 'Ink_0123456789ab.kpp'
    dots = imported / 'Dots_0123456789ab.kpp'
    shutil.copy(stock / 'RL_Ink.kpp', legacy)
    shutil.copy(stock / 'RL_Dots.kpp', dots)
    subprocess.run([binary], env=env, timeout=120, check=True)
    assert 'LineSmoothingType=3' in (config / 'rldrawrc').read_text()
    assert dots.read_bytes() == (stock / 'RL_Dots.kpp').read_bytes()
    migrated = legacy.read_bytes()
    tree = ET.fromstring(zlib.decompress(migrated.split(b'preset\0\0', 1)[1]))
    definition = ET.fromstring(tree.find("param[@name='brush_definition']").text)
    assert float(definition.attrib['spacing']) == .045
    assert (home / "passed").exists()
    assert (home / 'stroke.png').read_bytes()[:8] == b'\x89PNG\r\n\x1a\n'
    with zipfile.ZipFile(home / 'stroke.kra') as project:
        assert 'maindoc.xml' in project.namelist()
    with zipfile.ZipFile(home / 'wet.kra') as wet:
        assert any('rldraw-paint-' in path for path in wet.namelist())
    assert len(list(imported.glob('RL_Media_*.kpp'))) == 48
    inks = list(imported.glob('Sample_Ink_*.kpp'))
    assert len(inks) == 1
    preset = zlib.decompress(inks[0].read_bytes().split(b'preset\0\0', 1)[1])
    assert b'spacing="0.01"' in preset
    assert (imported / 'preset-stripes-cross.kpp').exists()
    assert not (home / 'data/krita').exists()
    subprocess.run([binary, home / 'wet.kra'], env=dict(env, RL_VERIFY_WET_KRA='1'),
                   timeout=45, check=True)
    assert (home / 'resumed').exists()
    assert legacy.read_bytes() == migrated
    # Batch export should also work without the desktop timers.
    del env['RLDRAW_SMOKE_TEST']
    output = home / 'reopened.png'
    subprocess.run([binary, '--export', '--export-filename', output, home / 'wet.kra'],
                   env=env, timeout=45, check=True)
    assert output.read_bytes()[:8] == b'\x89PNG\r\n\x1a\n'
