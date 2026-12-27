"""Generate the starter set from brush parameters, without shipping a preset bundle."""
import math
import random
import struct
import zlib
from xml.etree import ElementTree as ET


def chunk(kind, body):
    return (struct.pack('>I', len(body)) + kind + body +
            struct.pack('>I', zlib.crc32(kind + body)))


def png(size, rows, preset=None):
    buf = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', size, size, 8, 0, 0, 0, 0))
    if preset:
        buf += chunk(b'tEXt', b'version\x002.2')
        buf += chunk(b'zTXt', b'preset\x00\x00' + zlib.compress(preset))
    return buf + chunk(b'IDAT', zlib.compress(b''.join(b'\0' + row for row in rows))) + chunk(b'IEND', b'')


def preview(width, fade, opacity, ratio, density, erase, spacing):
    rng = random.Random(172)
    rows = [bytearray([105 if erase else 248]) * 200 for _ in range(200)]
    for x in range(10, 190):
        t = (x - 10) / 180
        center = 100 - 34 * math.sin((t - 0.5) * 5.4)
        radius = min(46, 3 + math.sqrt(width) * 4) * (math.sin(t * math.pi) ** 0.7)
        if radius < 0.01 or (spacing > 0.5 and x % 19 > 10):
            continue
        for y in range(max(0, int(center - radius)), min(200, int(center + radius + 1))):
            d = abs(y - center) / (radius * math.sqrt(ratio))
            strength = max(0., min(1., (1 - d) / max(.04, 1 - fade)))
            if rng.random() <= density:
                rows[y][x] = round(rows[y][x] + (145 if erase else -213) * strength * opacity)
    return rows


def generate(data):
    tips = data / 'brushes'
    tips.mkdir(parents=True, exist_ok=True)
    mask = [bytes(0 if math.hypot(x-31.5, y-31.5) < 31 else 255 for x in range(64)) for y in range(64)]
    (tips / 'RL_Round.png').write_bytes(png(64, mask))
    folder = data / 'paintoppresets'
    folder.mkdir(parents=True, exist_ok=True)
    tags = {}

    def brush(tag, label, size, fade=1, opacity=1, ratio=1, density=1, angle=0, spacing=.055,
              smudge=None, erase=False, fixed=False, square=False):
        name = 'RL ' + label
        engine = 'colorsmudge' if smudge is not None else 'paintbrush'
        shape = 'rect' if square else 'circle'
        tip = (f'<Brush type="auto_brush" BrushVersion="2" angle="{angle}" spacing="{spacing}" '
               f'randomness="0" density="{density}" useAutoSpacing="0" autoSpacingCoeff="0.8">'
               f'<MaskGenerator type="{shape}" id="default" diameter="{size}" ratio="{ratio}" '
               f'spikes="2" hfade="{fade}" vfade="{fade}" antialiasEdges="{int(size > 1)}"/></Brush>')
        sensor = '<params id="pressure"><curve>0,0;0.45,0.32;1,1;</curve></params>'
        params = {'paintop': engine, 'brush_definition': tip, 'ColorSource/Type': 'plain',
                  'CompositeOp': 'erase' if erase else 'normal', 'EraserMode': erase,
                  'OpacityValue': opacity, 'OpacityVersion': 2, 'PressureOpacity': opacity < 1,
                  'FlowValue': 1, 'SizeValue': 1, 'PressureSize': not fixed,
                  'SizeSensor': sensor, 'SizeUseCurve': True, 'SpacingValue': 1}
        if smudge is not None:
            params.update(SmudgeRateValue=smudge, ColorRateValue=1-smudge, PressureColorRate=True,
                          PressureSmudgeRate=True, SmudgeMode=1, MergedPaint=False)
        preset = ET.Element('Preset', name=name, paintopid=engine)
        for key, value in params.items():
            ET.SubElement(preset, 'param', name=key).text = str(value).lower() if isinstance(value, bool) else str(value)
        file = name.replace(' ', '_') + '.kpp'
        rows = preview(size, fade, opacity, ratio, density, erase, spacing)
        (folder / file).write_bytes(png(200, rows, ET.tostring(preset)))
        tags.setdefault(tag, []).append(file)

    brush('Ink', 'Ink', 16)
    brush('Ink', 'Fineliner', 3, fixed=True)
    brush('Ink', 'Nib', 36, ratio=.22, angle=.7)
    brush('Ink', 'Lettering', 50, ratio=.38, angle=-.55)
    brush('Ink', 'Dots', 10, spacing=1.8, fixed=True)
    brush('Ink', 'Pixel', 1, fixed=True, square=True)
    brush('Sketch', 'Graphite', 7, .75, .72, density=.6)
    brush('Sketch', 'Charcoal', 28, .65, .8, .7, .38)
    brush('Sketch', 'Gesture', 15, .62, .5, .6, .67, -.65)
    brush('Sketch', 'Chalk', 48, .8, .68, .65, .28)
    brush('Paint', 'Round', 52)
    brush('Paint', 'Flat', 64, .88, ratio=.5)
    brush('Paint', 'Marker', 32, .93, .62, .65, angle=.5)
    brush('Paint', 'Glaze', 110, .45, .38)
    brush('Paint', 'Wash', 145, .18, .28, .8)
    brush('Paint', 'Dry', 65, .45, .84, .55, .14, .5)
    brush('Paint', 'Mist', 135, .05, .45, density=.26)
    brush('Paint', 'Air', 96, .04, .32)
    brush('Paint', 'Speckles', 170, .72, density=.025, spacing=.4)
    brush('Blend', 'Blend', 60, .4, smudge=1)
    brush('Blend', 'Soft Mix', 110, .12, smudge=.85)
    brush('Blend', 'Oil', 42, .85, ratio=.68, smudge=.48)
    brush('Blend', 'Wet Edge', 32, .6, ratio=.4, angle=.8, smudge=.64)
    brush('Erase', 'Eraser', 40, erase=True)
    brush('Erase', 'Soft Eraser', 84, .05, .75, erase=True)
    brush('Erase', 'Detail Eraser', 7, erase=True, fixed=True)
    tags['Favorites'] = [files[0] for files in tags.values()]
    for tag, files in tags.items():
        (folder / (tag + '.tag')).write_text(
            f'[Desktop Entry]\nType=Tag\nResourceType=paintoppreset\nName={tag}\nURL={tag}\nDefault Resources={",".join(files)}\n')

    natural_media(folder)


def media_families():
    # Per-family defaults: load, liquid, pickup, thickness, viscosity,
    # stiffness, paper tooth, drying rate, edge hardness, flow.
    families = [
        ('Yağlı Boya', 'rloil', (94, 27, 52, 82, 83, 72, 26, 12, 78, 88), [
            ('Impasto', 65, 62, 0), ('Domuz Kılı', 44, 42, 1), ('Yuvarlak Yağ', 31, 96, 0),
            ('Kedi Dili', 50, 51, 0), ('Keten', 83, 45, 4), ('Yelpaze', 96, 25, 2),
            ('İnce Yağ', 9, 78, 0), ('Portre', 38, 72, 0), ('Kuru Yağ', 58, 60, 4),
            ('Geniş Yağ', 140, 36, 1), ('Sır', 104, 86, 0), ('Sert Düz', 42, 25, 1)]),
        ('Sulu Boya', 'rlwater', (63, 90, 25, 0, 9, 24, 48, 36, 32, 62), [
            ('Islak Yıkama', 114, 94, 0), ('Samur', 35, 63, 0), ('Damla', 58, 100, 0),
            ('Granül', 67, 77, 4), ('Sulu Yelpaze', 90, 39, 2), ('Kuru Kâğıt', 42, 70, 4),
            ('Çiçeklenme', 78, 90, 0), ('Lavi', 130, 58, 1), ('İnce Sulu', 12, 80, 0),
            ('Sisli Kenar', 100, 87, 0), ('Katmanlı Yıkama', 71, 56, 1), ('Sulu Detay', 18, 46, 0)]),
        ('Akrilik ve Guaj', 'rloil', (95, 19, 16, 35, 62, 48, 18, 83, 85, 93), [
            ('Mat Guaj', 60, 78, 0), ('Akrilik Düz', 74, 46, 1), ('Akrilik Lif', 56, 42, 4),
            ('Opak Guaj', 35, 92, 0), ('Akrilik Yelpaze', 78, 41, 2), ('Guaj Detay', 14, 75, 0)]),
        ('Pastel ve Kömür', 'rloil', (71, 2, 25, 13, 96, 88, 94, 96, 61, 65), [
            ('Kömür Çubuk', 52, 36, 4), ('Yumuşak Pastel', 44, 83, 0), ('Kömür Tozu', 95, 88, 4),
            ('Pastel Kenar', 28, 23, 1), ('Kömür Kalem', 8, 92, 0), ('Tebeşir Taşı', 53, 56, 1)]),
        ('Mürekkep ve Kalem', 'rloil', (100, 2, 2, 0, 28, 8, 5, 99, 98, 100), [
            ('Çelik Uç', 12, 34, 1), ('Çini', 15, 96, 0), ('Eskiz', 4, 82, 0),
            ('Kamış', 33, 21, 3), ('Kuru Mürekkep', 27, 60, 4), ('Kontur', 7, 100, 0)]),
        ('Spatula ve Karışım', 'rloil', (35, 46, 95, 68, 69, 93, 13, 21, 86, 86), [
            ('Palet Bıçağı', 86, 31, 3), ('Kazıma', 65, 13, 3), ('Geniş Spatula', 146, 43, 3),
            ('Yumuşak Karışım', 74, 94, 0), ('Lifli Karışım', 93, 56, 2), ('Keskin Spatula', 37, 16, 3)])
    ]
    overrides = {
        'Sır': dict(flow=.18, thickness=.08, stiffness=.13, drag=.08),
        'Portre': dict(stiffness=.19, thickness=.26, drag=.72),
        'Kuru Yağ': dict(load=.39, liquid=.05, grain=.81),
        'Granül': dict(grain=.99, liquid=.64), 'Çiçeklenme': dict(liquid=1, drying=.09, flow=.43),
        'Kuru Kâğıt': dict(liquid=.2, drying=.86), 'Sisli Kenar': dict(edge=.02, flow=.24),
        'Katmanlı Yıkama': dict(flow=.21, drag=.06), 'Damla': dict(load=.91, liquid=1, flow=.98),
        'Kömür Tozu': dict(flow=.31, edge=.09), 'Yumuşak Karışım': dict(stiffness=.08, thickness=.01, load=.08),
        'Kazıma': dict(load=.03, thickness=.18), 'Kamış': dict(angle=38),
        'Palet Bıçağı': dict(angle=-32, load=.8), 'Keskin Spatula': dict(angle=54),
    }
    keys = 'load liquid drag thickness viscosity stiffness grain drying edge flow'.split()
    for group, (tag, engine, values, brushes) in enumerate(families, 1):
        brushes_out = []
        for i, (label, diameter, ratio, shape) in enumerate(brushes, 1):
            params = dict(zip(keys, (v/100 for v in values)))
            params.update(diameter=diameter, aspect=ratio/100, shape=shape,
                          paintop=engine, OpacityValue=1, CompositeOp='normal')
            params.update(overrides.get(label, {}))
            brushes_out.append((label, params))
        yield group, tag, brushes_out


def natural_media(folder):
    for group, tag, brushes in media_families():
        names = []
        for i, (label, params) in enumerate(brushes, 1):
            engine, diameter, shape = params['paintop'], params['diameter'], params['shape']
            name = 'RL ' + label
            preset = ET.Element('Preset', name=name, paintopid=engine)
            for key, value in params.items():
                ET.SubElement(preset, 'param', name=key).text = str(value)
            rows = preview(diameter, params['edge'], .35+.65*params['flow'], params['aspect'],
                           1-params['grain']*(.7 if shape == 4 else .23), False, .1)
            filename = f'RL_Media_{group:02}_{i:02}.kpp'
            (folder / filename).write_bytes(png(200, rows, ET.tostring(preset)))
            names.append(filename)
        (folder / f'RL_Media_{group:02}.tag').write_text(
            f'[Desktop Entry]\nType=Tag\nResourceType=paintoppreset\nName={tag}\nURL=RL {tag}\nDefault Resources={",".join(names)}\n')


if __name__ == '__main__':
    import json
    print(json.dumps([dict(name=name, family=family, **params)
                      for _, family, brushes in media_families() for name, params in brushes]))
