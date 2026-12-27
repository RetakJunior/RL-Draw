"""Stage the desktop's data files without installing development files or external plugins."""
from pathlib import Path
import re
import shutil
import subprocess
import sys

from presets import generate

src, binary, root = (Path(arg).resolve() for arg in sys.argv[1:])
project = Path(__file__).resolve().parents[2]
share = root / 'share'
data = share / 'rldraw'
assets = project / 'resources'
app = 'org.rldraw.RLDraw'


def write(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding='utf-8')


def copy(source, dest):
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, dest)


# Use the configured install lists. Some tools install their action XML and
# icons alongside the main data files, independently of the core application.
install = re.compile(r'file\(INSTALL DESTINATION "\$\{CMAKE_INSTALL_PREFIX\}/share/(krita/[^"]+|color/icc/krita)" TYPE FILE FILES\s+((?:"[^"]+"\s*)+)\)')
for manifest in binary.rglob('cmake_install.cmake'):
    for folder, files in install.findall(manifest.read_text()):
        relative = folder.removeprefix('krita/')
        if relative.split('/')[0] in {'brushes', 'bundles', 'paintoppresets', 'preset_icons', 'templates'}:
            continue
        out = share / 'color/icc/rldraw' if folder == 'color/icc/krita' else data / relative
        for name in re.findall(r'"([^"]+)"', files):
            f = Path(name)
            if f.name == 'kritadefault.profile':
                write(out / 'rldrawdefault.profile', f.read_text().replace('Krita Default', 'RL Draw'))
            elif f.name == 'kritamenu.action':
                # The foreground fill command normally only appears in a menu.
                content = f.read_text().replace(
                    '<Action name="fill_selection_foreground_color">\n      <icon></icon>',
                    '<Action name="fill_selection_foreground_color">\n      <icon>krita_tool_color_fill</icon>')
                write(out / f.name, content)
            elif f.name != 'BG-Krita2.ggr':
                copy(f, out / f.name)

base = src / 'krita/data'
theme = (base / 'themes/BreezeDark.colors').read_text()
for old, new in [('Breeze Dark', 'RL Graphite'), ('49,54,59', '60,60,62'),
                 ('35,38,41', '45,45,47'), ('59,64,69', '67,67,69'),
                 ('61,174,233', '94,111,145'), ('29,153,243', '114,135,171'),
                 ('239,240,241', '226,227,231')]:
    theme = theme.replace(old, new)
write(share / 'color-schemes/RLGraphite.colors', theme)
write(data / 'notices.txt', '\n\n'.join(f.read_text(errors='replace') for f in
      [project / 'third_party/spectral/LICENSE', src / 'COPYING', base / 'aboutdata/LICENSE', base / 'aboutdata/developers.txt',
       base / 'aboutdata/credits.txt', base / 'aboutdata/libraries.txt', base / 'profiles/licenses.txt']))
generate(data)

# Keep the native translation keys and technical identifiers intact.
po = src / 'po/tr/krita.po'
if po.exists() and shutil.which('msgfmt'):
    mo = share / 'locale/tr/LC_MESSAGES/krita.mo'
    mo.parent.mkdir(parents=True, exist_ok=True)
    lines = []
    translating = False
    for line in po.read_text().splitlines(keepends=True):
        if not line.startswith('"'):
            translating = line.startswith('msgstr')
        lines.append(re.sub(r'\bKrita\b', 'RL Draw', line) if translating else line)
    subprocess.run(['msgfmt', '-o', mo, '-'], input=''.join(lines), text=True, check=True)

copy(assets / (app + '.desktop'), share / 'applications' / (app + '.desktop'))
copy(assets / (app + '.metainfo.xml'), share / 'metainfo' / (app + '.metainfo.xml'))
svg = assets / (app + '.svg')
icons = share / 'icons/hicolor'
copy(svg, icons / 'scalable/apps' / svg.name)
symbol = svg.read_text().replace('url(#ink)', '#303030')
write(icons / 'symbolic/apps' / (app + '-symbolic.svg'), re.sub(r'<rect [^>]+/>', '', symbol))
if shutil.which('rsvg-convert'):
    for size in (16, 22, 24, 32, 48, 64, 128, 256, 512):
        png = icons / f'{size}x{size}/apps' / (app + '.png')
        png.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(['rsvg-convert', '-w', str(size), '-o', png, svg], check=True)
shutil.copytree(project / 'third_party/clip_to_psd', data / 'clip_to_psd', dirs_exist_ok=True)
