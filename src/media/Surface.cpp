// SPDX-License-Identifier: GPL-3.0-only
#include "Surface.h"
#include "Pigment.h"
#include <QDataStream>
#include <QIODevice>
#include <QVarLengthArray>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <memory>

namespace RL
{
namespace
{
    constexpr int N = Tile::side;
    inline int byte(float x)
    {
        return std::clamp(int(x + .5f), 0, 255);
    }
    inline float unit(float x)
    {
        return std::clamp(x, 0.f, 1.f);
    }
    inline float smooth(float x)
    {
        x = unit(x);
        return x * x * (3 - 2 * x);
    }
    // Integral of smoothstep, including its constant tails. Average the
    // contact over the segment so the leading edge doesn't print stamp rings.
    inline float integratedEdge(float x)
    {
        if (x <= 0)
            return 0;
        if (x >= 1)
            return x - .5f;
        return x * x * x * (1 - .5f * x);
    }
    inline float sweptEdge(float a, float b)
    {
        if (a >= 1 && b >= 1)
            return 1;
        if (a <= 0 && b <= 0)
            return 0;
        if (std::abs(a - b) < .002f)
            return smooth(.5f * (a + b));
        return unit((integratedEdge(a) - integratedEdge(b)) / (a - b));
    }
    inline float tooth(int x, int y)
    {
        quint32 n = quint32(x) * 0x9e3779b9u ^ quint32(y) * 0x85ebca6bu;
        n = (n ^ (n >> 16)) * 0x7feb352du;
        return ((n ^ (n >> 15)) & 65535) / 65535.f;
    }

    using Spectral::mix;
    // Keep a closed stroke isolated while an adjacent wash is still evolving.
    constexpr quint8 sealed = 255;
    // Fixed paper coordinates keep the fibres still as the tool moves or rotates.
    float noise(int x, int y, int scale)
    {
        const int i = x / scale - (x % scale < 0), j = y / scale - (y % scale < 0);
        const float u = (x - scale * i) / float(scale), v = (y - scale * j) / float(scale);
        return std::lerp(std::lerp(tooth(i, j), tooth(i + 1, j), u),
            std::lerp(tooth(i, j + 1), tooth(i + 1, j + 1), u), v);
    }
    // Fibre noise is anchored to the document, so overlapping watercolor
    // samples can reuse the exact same values across dabs and layers.
    const float *featherRow(int x, int y)
    {
        struct Row {
            int x, y;
            bool ready;
            float samples[N];
        };
        static thread_local Row rows[256][8] {};
        auto &row = rows[y & 255][(x / N) & 7];
        if (!row.ready || row.x != x || row.y != y) {
            row.x = x;
            row.y = y;
            row.ready = true;
            for (int i = 0; i < N; ++i)
                row.samples[i] = noise(x + i, y, 9) - .5f;
        }
        return row.samples;
    }
    Fibre paperAt(Paper type, int x, int y)
    {
        const float speck = tooth(x, y) - .5f;
        const float sizing = noise(x, y, 17) - .5f;
        float height = .5f, absorption = .5f;
        switch (type) {
        case Paper::HotPress:
            height = .55f + .15f * speck + .10f * (noise(x, y, 3) - .5f);
            absorption = .27f + .16f * sizing - .10f * speck;
            break;
        case Paper::ColdPress:
            height = .42f * (speck + .5f) + .33f * noise(x, y, 4) + .25f * noise(x, y, 13);
            absorption = .56f + .29f * sizing + .37f * (.5f - height);
            break;
        case Paper::Rough:
            height = .5f + .19f * speck + .57f * (noise(x, y, 3) - .5f) + .88f * (noise(x, y, 9) - .5f)
                + .34f * sizing;
            absorption = .73f + .26f * (.5f - height) + .19f * (noise(x, y, 5) - .5f);
            break;
        case Paper::Linen: {
            // Rounded yarns cross alternately above and below each other.
            const float u = (x + .9f * sizing) / 6.f;
            const float v = (y + .8f * (noise(x, y, 23) - .5f)) / 7.f;
            const int i = int(std::floor(u)), j = int(std::floor(v));
            const float dx = 2.f * (u - i) - 1, dy = 2.f * (v - j) - 1;
            const float warp = 1 - dx * dx, weft = 1 - dy * dy;
            const float cross = ((i ^ j) & 1) ? warp : weft;
            height = .06f + .54f * cross + .31f * std::abs(warp - weft) + .16f * speck;
            absorption = .22f + .24f * (1 - warp * weft) + .12f * sizing;
            break;
        }
        }
        return { quint8(byte(255 * height)), quint8(byte(255 * absorption)) };
    }
    inline QRgb composite(QRgb base, QRgb color, float opacity)
    {
        if (opacity <= 0.f)
            return base;
        if (opacity >= 1.f)
            return color | 0xff000000u;
        if (!qAlpha(base))
            return (color & 0xffffffu) | (QRgb(byte(opacity * 255)) << 24);
        const float a = opacity + (1.f - opacity) * qAlpha(base) / 255.f;
        if (a < .00001f)
            return base;
        const float k = opacity / a;
        return qRgba(byte(std::lerp(float(qRed(base)), float(qRed(color)), k)),
            byte(std::lerp(float(qGreen(base)), float(qGreen(color)), k)),
            byte(std::lerp(float(qBlue(base)), float(qBlue(color)), k)), byte(a * 255));
    }
    inline QRgb over(QRgb base, QRgb color, float mass)
    {
        return mass <= 0.f ? base : composite(base, color, 1.f - std::exp(-mass));
    }
    QRgb render(const Wash &w)
    {
        return over(over(w.base, w.stain, w.fixed), w.pigment, w.mobile);
    }
    void addPigment(float &mass, QRgb &color, float amount, QRgb other)
    {
        if (amount <= 0.f)
            return;
        if (mass <= 0.f)
            color = other;
        else if (color != other)
            color = mix(color, other, amount / (mass + amount));
        mass += amount;
    }
    void settle(Wash &wash, float fraction)
    {
        const float amount = wash.mobile * unit(fraction);
        addPigment(wash.fixed, wash.stain, amount, wash.pigment);
        wash.mobile -= amount;
    }
    // Restore a v1 wet pixel once, without dragging an opaque paper layer along.
    Wash legacy(QRgb pixel)
    {
        Wash w;
        const float a = qAlpha(pixel) / 255.f;
        w.base = a == 1 ? qRgb(255, 255, 255) : 0;
        w.pigment = pixel | 0xff000000u;
        w.mobile = -std::log(std::max(1.f - a, .001f));
        return w;
    }
    inline QPoint block(int x, int y)
    {
        return { x & -N, y & -N };
    }
    inline int offset(int x, int y)
    {
        return (y & (N - 1)) * N + (x & (N - 1));
    }
}
const PaperMap &PaperMap::get(Paper paper, QPoint origin)
{
    // A bounded, lazily allocated cache. Neighboring blocks always sample the
    // same absolute coordinates, including negative brush fringes.
    struct Entry {
        QPoint origin;
        Paper paper;
        PaperMap map;
    };
    static thread_local std::unique_ptr<Entry> cache[8][16];
    auto &slot = cache[(origin.y() / side) & 7][(origin.x() / side) & 15];
    if (slot && slot->origin == origin && slot->paper == paper)
        return slot->map;
    if (!slot)
        slot.reset(new Entry);
    slot->origin = origin;
    slot->paper = paper;
    Fibre *pixel = slot->map.cells;
    for (int y = -1; y <= side; ++y)
        for (int x = -1; x <= side; ++x)
            *pixel++ = paperAt(paper, origin.x() + x, origin.y() + y);
    return slot->map;
}

Tile &Surface::edit(QPoint pos)
{
    auto &tile = tiles[pos];
    if (!tile)
        tile = QSharedPointer<Tile>::create();
    else if (!detached.contains(pos))
        tile = QSharedPointer<Tile>::create(*tile);
    detached.insert(pos);
    return *tile;
}

QSet<QPoint> Surface::simulationTiles(bool *hasFlow) const
{
    if (hasFlow)
        *hasFlow = false;
    QSet<QPoint> keys = active;
    for (const auto &k : active) {
        const auto tile = tiles.value(k);
        if (!tile)
            continue;
        if (hasFlow && !*hasFlow) {
            // Legacy washes can have mobility without the new Wash array.
            if (tile->water.empty() && std::none_of(std::begin(tile->cells), std::end(tile->cells),
                    [](const Cell &c) { return c.mobility != 0; }))
                continue;
            *hasFlow = true;
        }
        for (int dy : { -1, 1 })
            for (int dx : { -1, 1 })
                if (tile->cells[(dy > 0 ? (N - 1) * N : 0) + (dx > 0 ? N - 1 : 0)].mobility)
                    keys.insert(k + QPoint(dx * N, dy * N));
        for (int j = 0; j < N; ++j) {
            if (tile->cells[j].mobility)
                keys.insert(k + QPoint(0, -N));
            if (tile->cells[(N - 1) * N + j].mobility)
                keys.insert(k + QPoint(0, N));
            if (tile->cells[j * N].mobility)
                keys.insert(k + QPoint(-N, 0));
            if (tile->cells[j * N + N - 1].mobility)
                keys.insert(k + QPoint(N, 0));
        }
    }
    return keys;
}

float spacing(const Recipe &p, float force, float speed)
{
    const float minor = p.diameter * (.12f + .88f * std::sqrt(unit(force))) * std::max(.06f, p.aspect);
    // Integrate the swept tip over short segments, capped in document pixels.
    return std::clamp(minor * (.093f + .021f * unit(speed / 3.f)), .38f, 9.f);
}

void Surface::dab(const Recipe &p, Tool &tool, QPointF center, float force, QPointF tilt, QRgb ink,
    QImage &pixels, QPoint origin, float opacity, bool erase, bool animate, QRect region)
{
    const bool direct = region.isValid();
    if (!direct)
        region = pixels.rect();
    Q_ASSERT(pixels.rect().contains(region));
    const float pressure = unit(force);
    const float radius = std::max(.55f, p.diameter * (.12f + .88f * std::sqrt(pressure)) * .5f);
    const QPointF delta = tool.down ? center - tool.last : QPointF();
    const float travel = std::hypot(delta.x(), delta.y());
    const float step = tool.down
        ? std::clamp(travel / std::max(1.f, 2 * radius * std::max(.06f, p.aspect)), .018f, .16f)
        : .062f;
    if (travel > .01f) {
        const float direction = std::atan2(delta.y(), delta.x());
        if (!tool.oriented)
            tool.heading = direction;
        // The two directions along the axis produce the same bristle orientation.
        const float turn = std::remainder(direction - tool.heading, p.shape == 2 ? 6.2831853f : 3.14159265f);
        tool.heading += turn * (1.f - std::exp(-step * (5 + 12 * p.stiffness)));
        tool.oriented = true;
    }
    const auto previousFlex = tool.flex;
    const float lag = std::min(1.f, radius * .08f / std::max(.001f, travel));
    tool.flex = .58 * tool.flex + .42 * (tilt * radius * .24 - lag * delta * (1 - p.stiffness));
    tool.last = center;
    tool.down = true;
    const auto relative = center - origin + tool.flex;
    const float a = p.angle + ((p.shape == 3) ? 0 : tool.heading);
    const float cs = std::cos(a), sn = std::sin(a);
    const float flatten = std::min(1., std::hypot(tilt.x(), tilt.y()));
    const float aspect
        = std::clamp(p.aspect + pressure * (.16f + .16f * flatten) * (1 - p.stiffness), .06f, 1.f);
    // Continuous feed. A long wash loses at most 12% pigment density,
    // independent of event frequency, overlap, pressure and tip area.
    const bool pen = !p.water && p.thickness == 0 && p.drag <= .03f;
    const bool mixing = p.mixing && !erase && !pen;
    tool.distance += travel;
    const float fade = p.water ? unit((tool.distance - 160) / std::max(800.f, 28 * p.diameter)) : 0;
    const float load = p.load * (1 - .12f * fade * fade * (3 - 2 * fade));
    const float capacity = std::max(1.f, p.diameter * p.diameter * p.aspect * (3.f + 12.f * p.load));
    if (!mixing) {
        tool.collected = tool.pickup = 0;
        tool.stain = 0;
    }
    float used = 0;
    Spectral::Pickup pickup;
    const float release = tool.collected * (1 - std::exp(-step * 2.5f));
    const float blend = unit(release / std::max(.0001f, release + step * capacity * load * .08f));
    const auto color = mixing ? mix(ink, tool.stain, blend) : ink;
    const float wetness = p.water ? p.liquid : .2f + .65f * p.liquid;
    const bool wash = p.water && animate && !erase;
    const float dry = pen || erase ? 0.f
        : p.water                  ? unit((.42f - p.liquid) / .22f)
                                   : unit((.25f - p.liquid) / .17f);
    const float contact = p.shape == 4 && !erase ? std::max(dry, .82f) : dry;
    const float pooling = p.water ? (1 - dry) * p.liquid : 0.f;
    const float oilFill = p.water ? 0.f : (1 - contact) * p.thickness * p.grain * p.load;
    const float moisture = wetness * (.45f + .55f * pressure) * opacity;
    const float aa = std::min(1.f, .55f / (radius * aspect));
    const float softness = p.water
        ? .04f + .20f * std::exp(-9.f * p.edge) + .08f * unit((p.liquid - .7f) * 4.f)
        : .33f * (1 - p.edge);
    const float width = std::max(2 * aa, .012f + softness);
    float scraped = 0, released = 0;
    const float volume = unit(load + release / std::max(.001f, step * capacity) * 8);
    const float flow = volume * step * p.flow;
    const float forceScale = (.35f + .65f * pressure) * opacity;
    const float invWidth = 1.f / (radius * aspect), invHeight = 1.f / radius;
    const auto sweep = travel > 0 && travel <= .5f * radius ? delta + tool.flex - previousFlex : QPointF();
    const float sweepU = (cs * sweep.x() + sn * sweep.y()) * invWidth;
    const float sweepV = (cs * sweep.y() - sn * sweep.x()) * invHeight;
    const float span = std::hypot(sweepU, sweepV);
    const float edgeLimit = 1.1f + invWidth + span;
    const float hairs = std::min(86.f, radius * .68f);
    const bool flat = p.shape == 1 || p.shape == 3;
    const float corner = p.shape == 3 ? .20f : .56f;
    const auto edgeDistance = [flat, corner, shape = p.shape](float u, float v) {
        if (flat) {
            const float du = std::max(0.f, std::abs(u) - 1 + corner);
            const float dv = std::max(0.f, std::abs(v + .12f * u) - 1 + corner);
            return 1 - corner + std::sqrt(du * du + dv * dv);
        }
        const float fan = shape == 2 ? 1.f + .45f * u : 1.f;
        return std::sqrt(u * u + v * v / (fan * fan + .0001f));
    };
    const float tipSlope = (1 - p.stiffness) * .55f;
    const float motion = unit((p.liquid - .2f) / .8f) * (1 - .38f * p.viscosity);
    const float washFlow = flow * (2.25f + 4.3f * (1 - p.liquid));
    const int firstBlock = origin.x() & -N;
    QVarLengthArray<Tile *, 32> writable((region.width() + 2 * N - 2) / N);
    auto *bits = pixels.bits();
    const auto stride = pixels.bytesPerLine();
    for (int y = 0; y < region.height(); ++y) {
        auto *row = reinterpret_cast<QRgb *>(bits + (region.y() + y) * stride) + region.x();
        const int gy = origin.y() + y;
        if (!y || !(gy & (N - 1)))
            std::fill(writable.begin(), writable.end(), nullptr);
        Tile *tile = nullptr;
        const Fibre *fibres = nullptr;
        const float *feathers = nullptr;
        int mapX = 0, lastBlock = 0;
        // Intersect the scanline with the two rotated brush axes. Round
        // outwards and keep the exact coverage test for the edge pixels.
        int begin = 0, end = region.width();
        const float dy = y + .5 - relative.y();
        if (direct || wash) {
            const auto clip = [&](float slope, float bias, float extent) {
                if (std::abs(slope) < .001f)
                    return;
                const auto middle = relative.x() - .5 - bias / slope;
                const auto half = extent / std::abs(slope) + 2;
                begin = std::max(begin, int(middle - half));
                end = std::min(end, int(middle + half));
            };
            clip(cs, sn * dy, edgeLimit / invWidth);
            if (p.shape != 2)
                clip(-sn, cs * dy, edgeLimit * (flat ? 1.12f : 1.f) / invHeight);
        }
        for (int x = begin; x < end; ++x) {
            const int gx = origin.x() + x;
            const auto under = row[x];
            if (!wash && !direct)
                row[x] = 0;
            const float dx = x + .5 - relative.x();
            const float u = (cs * dx + sn * dy) * invWidth;
            const float v = (cs * dy - sn * dx) * invHeight;
            const float fan = p.shape == 2 ? 1.f + .45f * u : 1.f;
            if (std::abs(u) > edgeLimit)
                continue;
            const float d = edgeDistance(u, v);
            if (d > edgeLimit)
                continue;
            if (!fibres || mapX != (gx & -N)) {
                mapX = gx & -N;
                fibres = &PaperMap::get(p.paper, block(gx, gy)).at(0, gy & (N - 1));
                if (p.water)
                    feathers = featherRow(mapX, gy);
            }
            const Fibre fibre = fibres[gx - mapX];
            const float paper = fibre.height(), absorb = fibre.absorption();
            int lock = 0;
            float ridge = .5f, strand = .5f;
            if (!p.water || contact > 0) {
                const float hair = (v / std::max(.3f, fan) + 1) * hairs + u * tipSlope;
                lock = int(std::floor(hair));
                ridge = std::lerp(tooth(lock, 73), tooth(lock + 1, 73), hair - lock);
                strand = .72f * ridge + .28f * tooth(int(std::floor(hair * 2)), 127);
            }
            const float feather
                = p.water ? p.grain * (.24f * (paper - .5f) + .34f * feathers[gx - mapX]) : 0.f;
            const float border = 1 + aa + feather;
            float cover = 1;
            if (d + span > border - width) {
                const float prior = span > 0 ? edgeDistance(u + sweepU, v + sweepV) : d;
                cover = sweptEdge((border - d) / width, (border - prior) / width);
            }
            cover *= unit(1 - p.grain * (1 - paper) * (.62f + .46f * d) * (1 - .9f * pooling));
            if (contact > 0) {
                // Pressure compresses the tip into the sheet, but a dry tip
                // cannot reach the bottom of a pore.
                const float plane = .512f - .067f * pressure + .028f * (.5f - ridge);
                cover *= std::lerp(1.f, unit((paper - plane) / .115f), contact);
            }
            if (!p.water && p.shape != 3)
                cover *= unit(1 - p.stiffness * (1 - strand) * .89f);
            if (cover < .001f || opacity <= 0 || step <= 0
                || (!erase && (p.flow <= 0 || (!mixing && !volume))))
                continue;
            if (!tile || lastBlock != (gx & -N)) {
                const auto key = block(gx, gy);
                lastBlock = key.x();
                auto &blockTile = writable[(lastBlock - firstBlock) / N];
                if (!blockTile) {
                    blockTile = &edit(key);
                    if (animate && mixing)
                        active.insert(key);
                }
                tile = blockTile;
            }
            auto &cell = tile->cells[offset(gx, gy)];
            const float damp = cell.wet / 255.f;
            const float strength = cover * forceScale;
            if (erase) {
                if (!tile->water.empty())
                    tile->water[offset(gx, gy)] = {};
                cell = {};
                const int alpha = byte(qAlpha(under) * (1 - strength));
                row[x] = direct ? (alpha ? (under & 0xffffffu) | (QRgb(alpha) << 24) : 0)
                                : qRgba(0, 0, 0, byte(255 * strength));
                continue;
            }
            const int ix = offset(gx, gy);
            if (!mixing) {
                if (!tile->water.empty())
                    tile->water[ix] = {};
                cell.wet = cell.mobility = 0;
                cell.drying = sealed;
            } else if (cell.drying == sealed) {
                cell.drying = 0;
            }
            if (wash) {
                // The contact line pins to the fibres. Concentrate colour there
                // instead of building rings around the individual dabs.
                const float rim = unit((std::abs(v) - .76f - feather) * 5.f);
                const float amount = strength * washFlow
                    * (1.f + pooling * (.6f + .85f * p.grain) * (.5f - paper))
                    * (1.f + rim * rim * (2.35f - 1.65f * p.liquid));
                used += amount;
                const float retained = unit(1.f - .28f * absorb + .28f * (.5f - paper));
                const auto wet = byte(255 * moisture * unit(cover * 1.65f) * retained);
                if (!mixing || ((wet < 3 || p.liquid <= .20f) && !cell.mobility)) {
                    row[x] = over(under, color, amount);
                    continue;
                }
                const bool wasWet = cell.wet && cell.mobility;
                const bool old = tile->water.empty();
                auto &w = tile->wash(ix);
                if (!wasWet) {
                    w = {};
                    w.base = under;
                } else if (old)
                    w = legacy(under);
                const float lifted = w.mobile * unit(p.drag * strength * damp * step * 3);
                pickup.add(lifted, w.pigment);
                w.mobile -= lifted;
                addPigment(w.mobile, w.pigment, amount, color);
                cell.wet = std::max(cell.wet, quint8(wet));
                cell.drying = quint8(3 + 13 * p.drying);
                cell.mobility
                    = std::max(cell.mobility, quint8(std::max(1, byte(255 * motion * (1 - .22f * absorb)))));
                row[x] = render(w);
                continue;
            }
            if (!tile->water.empty())
                tile->water[ix] = {};
            const float transfer = mixing ? unit(p.drag
                                                * (.24f + 1.05f * std::sqrt(damp) + .55f * cell.height / 255.f
                                                    + .1f * (1 - p.viscosity))
                                                * std::sqrt(qAlpha(under) / 255.f))
                                          : 0.f;
            QRgb paint = mix(color, under, transfer);
            float height = cell.height / 255.f;
            // Thick paint fills low spots first. Existing impasto progressively
            // levels the support, reducing its influence on subsequent strokes.
            const float fill = 1 + 1.85f * oilFill * (.5f - paper) * (1 - height);
            float deposit = strength * flow * 16.f * fill;
            used += deposit;
            if (mixing && !p.water && p.shape != 3) {
                const float lifted = height * unit(transfer * strength * step * 2);
                pickup.add(lifted, under);
                height -= lifted;
            }
            float light = 0;
            if (!p.water) {
                float layer = p.thickness * std::min(deposit, 1.f) * (.35f + .65f * ridge);
                if (mixing && p.shape == 3) {
                    // The palette knife pushes wet relief forward and leaves a bead on its edge.
                    const float lifted
                        = height * strength * p.drag * std::min(.95f, step * 8.f) * (.15f + .85f * damp);
                    const float bead = tool.carried * strength * (.3f + 2.f * u * u) * step * 4.f;
                    layer += bead - lifted;
                    deposit += bead;
                    pickup.add(lifted, under);
                    scraped += lifted;
                    released += bead;
                }
                cell.height = byte(255 * (height + layer * (1 - .84f * height)));
                const float slope = strand - tooth(lock - 1, 73) * .78f;
                const auto neighbor = [&](int x, int y) -> float {
                    const auto t = tiles.value(block(x, y));
                    return t ? t->cells[offset(x, y)].height : 0;
                };
                const float left = ix % N ? tile->cells[ix - 1].height : neighbor(gx - 1, gy);
                const float above = ix >= N ? tile->cells[ix - N].height : neighbor(gx, gy - 1);
                const float relief = (cell.height - .5f * (left + above)) * .22f;
                light = p.thickness * (slope * 48.f - 11.f * v + 10.f * height + relief);
            }
            if (mixing) {
                cell.wet = byte(std::max(float(cell.wet), 255 * wetness * strength));
                cell.drying = quint8(3 + 16 * p.drying);
            }
            cell.mobility = 0;
            const float density = p.water ? (.13f + .26f * (1 - p.liquid)) * (1 + .48f * d * d) : .92f;
            const QRgb shaded
                = qRgb(byte(qRed(paint) + light), byte(qGreen(paint) + light), byte(qBlue(paint) + light));
            // Integrate two half-step opacity transfers for longer sweeps.
            const float half = unit(deposit * density * .5f);
            const float alpha = step > .075f ? half * (2 - half) : unit(deposit * density);
            row[x] = direct ? composite(under, shaded, alpha)
                            : (shaded & 0xffffffu) | (QRgb(byte(255 * alpha)) << 24);
        }
    }
    tool.collected -= std::min(release, used * blend);
    addPigment(tool.collected, tool.stain, pickup.mass, pickup.color());
    tool.pickup = unit(tool.collected / capacity);
    if (mixing && !p.water && p.shape == 3)
        tool.carried
            = unit(tool.carried + (scraped - released) / std::max(1.f, 4.f * radius * radius * aspect));
}

// Flux is computed from the same pair of old cells on either side of each edge.
// The sender loses exactly the pigment that the receiver gains, even across tiles.
void evolve(Frame &frame, const Tiles &previous, QRect bounds, Paper paper)
{
    const QPoint start = frame.origin;
    const auto src = previous.value(start);
    frame.next = src ? QSharedPointer<Tile>::create(*src) : QSharedPointer<Tile>::create();
    frame.result = frame.evaporationOnly ? QImage() : frame.halo.copy(1, 1, N, N);
    frame.wet = frame.relief = frame.changed = false;
    const Tile *around[3][3];
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i)
            around[j + 1][i + 1] = previous.value(start + QPoint(i * N, j * N)).data();
    const PaperMap *map = nullptr;
    bool keepWater = false;
    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            const int index = y * N + x;
            const QPoint pos = start + QPoint(x, y);
            Cell &cell = frame.next->cells[index];
            // Keep dry barriers across tile boundaries without scheduling them.
            frame.relief |= cell.height != 0 || cell.drying == sealed;
            if (!bounds.contains(pos))
                continue;
            if (cell.drying == sealed)
                continue;
            const int wet = cell.wet;
            if (wet && !cell.mobility) {
                cell.wet = std::max(0, wet - std::max(2, int(cell.drying)));
                frame.wet |= cell.wet != 0;
                continue;
            }
            if (frame.evaporationOnly)
                continue;
            const QRgb base = frame.halo.pixel(x + 1, y + 1);
            const auto load = [&](const Tile *tile, int ix, int xx, int yy) {
                if (tile && !tile->water.empty())
                    return tile->water[ix];
                return legacy(frame.halo.pixel(xx + 1, yy + 1));
            };
            Wash wash;
            if (wet)
                wash = load(src.data(), index, x, y);
            else
                wash.base = base;
            const float mobility = cell.mobility / 255.f;
            int nextMobility = cell.mobility, rate = cell.drying;
            float flux = 0, outgoing = 0;
            float incoming = 0;
            QRgb carried = 0;
            bool edge = false;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    if (!(dx || dy))
                        continue;
                    const int xx = x + dx, yy = y + dy;
                    if (!bounds.contains(pos + QPoint(dx, dy)))
                        continue;
                    const auto *tile = around[1 + (yy >= N) - (yy < 0)][1 + (xx >= N) - (xx < 0)];
                    const int ix = offset(xx, yy);
                    const Cell other = tile ? tile->cells[ix] : Cell {};
                    if (other.drying == sealed || (!wet && !other.wet) || (other.wet && !other.mobility))
                        continue;
                    const float m = other.mobility / 255.f;
                    const float weight = dx && dy ? .5f : 1.f;
                    const float pore
                        = .54f + .46f * tooth(pos.x() + std::min(dx, 0), pos.y() + std::min(dy, 0));
                    // Both sides evaluate opposite heads and the same conductance.
                    // Only an existing film can move pigment down into a depression.
                    if (!map)
                        map = &PaperMap::get(paper, start);
                    const auto fibre = map->at(x, y);
                    const auto neighbor = map->at(xx, yy);
                    const float head = int(other.wet) - wet
                        + (neighbor.height() - fibre.height()) * std::min(wet, int(other.wet)) * .72f;
                    const float pull
                        = head * .119f * pore * (1.12f - .18f * (fibre.absorption() + neighbor.absorption()));
                    const float gravity = dy > 0 ? -wet * unit((mobility - .79f) * 5.f)
                        : dy < 0                 ? other.wet * unit((m - .79f) * 5.f)
                                                 : 0;
                    const float drift = weight
                        * (std::max(pull, 0.f) * m + std::min(pull, 0.f) * mobility + .068f * gravity);
                    flux += drift;
                    const float diffusion
                        = weight * .068f * std::min(m, mobility) * std::min(wet, int(other.wet));
                    // A thinning film drags colour to the pinned drying front.
                    const float rimFlux = weight * .035f
                        * (std::min(1.f, other.wet / 32.f) * wet * mobility
                            - std::min(1.f, wet / 32.f) * other.wet * m);
                    const float transport = drift - rimFlux;
                    // Four axial + four half-weight diagonal neighbours. Bound the
                    // fraction per edge identically in both jobs to conserve pigment.
                    const float limit = weight / 6.f;
                    if (wet)
                        outgoing += std::min(limit, (std::max(-transport, 0.f) + diffusion) / wet);
                    if (other.wet && (transport > 0 || diffusion > 0)) {
                        const auto donor = load(tile, ix, xx, yy);
                        const float fraction
                            = std::min(limit, (std::max(transport, 0.f) + diffusion) / other.wet);
                        addPigment(incoming, carried, donor.mobile * fraction, donor.pigment);
                        if (drift > 0 && other.mobility > nextMobility) {
                            nextMobility = other.mobility;
                            rate = other.drying;
                        }
                    }
                    edge |= other.wet < wet * .48f;
                }
            if (!wet && flux <= 0 && incoming <= 0)
                continue;
            wash.mobile *= 1.f - unit(outgoing);
            addPigment(wash.mobile, wash.pigment, incoming, carried);
            if (!map)
                map = &PaperMap::get(paper, start);
            const auto fibre = map->at(x, y);
            const float absorb = fibre.absorption();
            const float evaporation = std::max(2, rate) * (.54f + .89f * absorb);
            const int next = byte(wet + flux - evaporation);
            // Thin drying edges trap pigment, wet centres stay mobile.
            settle(wash,
                next ? .005f + .024f * absorb + .045f * (1 - fibre.height()) * absorb + (edge ? .26f : 0.f)
                        + .68f * evaporation / (next + 1)
                     : 1.f);
            const auto pixel = render(wash);
            if (pixel != base) {
                frame.result.setPixel(x, y, pixel);
                frame.changed = true;
            }
            if (next) {
                cell = { quint8(next), cell.height, quint8(rate), quint8(nextMobility) };
                frame.next->wash(index) = wash;
                keepWater = frame.wet = true;
            } else {
                cell = { 0, cell.height, 0, 0 };
                if (!frame.next->water.empty())
                    frame.next->water[index] = {};
            }
        }
    }
    if (!keepWater)
        frame.next->water.clear();
}
QByteArray Surface::pack() const
{
    static_assert(sizeof(Cell) == 4 && sizeof(Wash) == 20);
    QByteArray raw;
    QDataStream stream(&raw, QIODevice::WriteOnly);
    stream << quint32(0x524c5002) << quint32(tiles.size());
    for (auto i = tiles.cbegin(); i != tiles.cend(); ++i) {
        stream << i.key();
        const Tile &tile = *i.value();
        stream.writeRawData(reinterpret_cast<const char *>(tile.cells), sizeof(tile.cells));
        stream << quint8(!tile.water.empty());
        if (!tile.water.empty())
            stream.writeRawData(reinterpret_cast<const char *>(tile.water.data()), N * N * sizeof(Wash));
    }
    return qCompress(raw, 1);
}

bool Surface::restore(const QByteArray &bytes, QRect bounds)
{
    if (bytes.size() < 5 || qFromBigEndian<quint32>(bytes.constData()) > 384u * 1024 * 1024)
        return false;
    auto raw = qUncompress(bytes);
    QDataStream in(raw);
    quint32 magic = 0, n = 0;
    in >> magic >> n;
    if ((magic != 0x524c5001 && magic != 0x524c5002) || n > 32768
        || raw.size() < 8 + qint64(n) * qint64(sizeof(Tile::cells) + 8))
        return false;
    Surface data;
    for (quint32 i = 0; i < n; ++i) {
        QPoint pos;
        in >> pos;
        if (block(pos.x(), pos.y()) != pos || data.tiles.contains(pos))
            return false;
        Tile &tile = data.edit(pos);
        if (in.readRawData(reinterpret_cast<char *>(tile.cells), sizeof(tile.cells)) != sizeof(tile.cells))
            return false;
        if (magic == 0x524c5002) {
            quint8 wet = 0;
            in >> wet;
            if (wet > 1)
                return false;
            if (wet) {
                tile.water.resize(N * N);
                if (in.readRawData(reinterpret_cast<char *>(tile.water.data()), N * N * sizeof(Wash))
                    != N * N * sizeof(Wash))
                    return false;
                for (const auto &w : tile.water)
                    if (!(w.fixed >= 0 && w.fixed < 1e6f && w.mobile >= 0 && w.mobile < 1e6f))
                        return false;
            }
        }
        // Brush fringes outside the page must not invalidate the visible wash.
        if (!QRect(pos, QSize(N, N)).intersects(bounds)) {
            data.tiles.remove(pos);
            continue;
        }
        for (const auto &pixel : tile.cells)
            if (pixel.wet) {
                data.active.insert(pos);
                break;
            }
    }
    if (in.status() != QDataStream::Ok || !in.atEnd())
        return false;
    *this = std::move(data);
    return true;
}
}
