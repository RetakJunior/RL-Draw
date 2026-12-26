// SPDX-License-Identifier: GPL-3.0-only
#include "Surface.h"
#include <QDataStream>
#include <QIODevice>
#include <QtEndian>
#include <algorithm>
#include <cmath>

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
    inline float tooth(int x, int y)
    {
        quint32 n = quint32(x) * 0x9e3779b9u ^ quint32(y) * 0x85ebca6bu;
        n = (n ^ (n >> 16)) * 0x7feb352du;
        return ((n ^ (n >> 15)) & 65535) / 65535.f;
    }

    // Invert the infinite-layer Kubelka–Munk reflectance relation per band.
    // The three RGB bands approximate a spectrum; use the stable reciprocal form.
    inline float ks(int c)
    {
        const float r = (c + 6.f) / 261.f;
        return (1 - r) * (1 - r) / (2 * r);
    }
    inline int pigment(int a, int b, float t)
    {
        const float k = ks(a) * (1 - t) + ks(b) * t;
        float reflect = 261.f / (1 + k + std::sqrt(k * (k + 2))) - 6.f;
        return byte(.8f * reflect + .2f * (a + (b - a) * t));
    }
    QRgb mix(QRgb a, QRgb b, float t)
    {
        if (t <= 0 || a == b)
            return a;
        return qRgb(
            pigment(qRed(a), qRed(b), t), pigment(qGreen(a), qGreen(b), t), pigment(qBlue(a), qBlue(b), t));
    }
    // Fixed paper coordinates keep the fibres still as the tool moves or rotates.
    float noise(int x, int y, int scale)
    {
        const int i = x / scale - (x % scale < 0), j = y / scale - (y % scale < 0);
        const float u = (x - scale * i) / float(scale), v = (y - scale * j) / float(scale);
        return std::lerp(std::lerp(tooth(i, j), tooth(i + 1, j), u),
            std::lerp(tooth(i, j + 1), tooth(i + 1, j + 1), u), v);
    }
    float paperAt(int x, int y)
    {
        return .42f * tooth(x, y) + .33f * noise(x, y, 4) + .25f * noise(x, y, 13);
    }
    QRgb over(QRgb base, QRgb color, float mass)
    {
        if (mass <= 0.f)
            return base;
        const float opacity = 1.f - std::exp(-mass);
        const float a = opacity + (1.f - opacity) * qAlpha(base) / 255.f;
        if (a < .00001f)
            return base;
        const float k = opacity / a;
        return qRgba(byte(std::lerp(float(qRed(base)), float(qRed(color)), k)),
            byte(std::lerp(float(qGreen(base)), float(qGreen(color)), k)),
            byte(std::lerp(float(qBlue(base)), float(qBlue(color)), k)), byte(a * 255));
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

float spacing(const Recipe &p, float force, float speed)
{
    const float minor = p.diameter * (.12f + .88f * std::sqrt(unit(force))) * std::max(.06f, p.aspect);
    return std::clamp(minor * (.044f + .018f * unit(speed / 3.f)), .32f, 12.f);
}

void Surface::dab(const Recipe &p, Tool &tool, QPointF center, float force, QPointF tilt, QRgb ink,
    QImage &pixels, QPoint origin, float opacity, bool erase, bool animate)
{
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
    tool.flex = .58 * tool.flex + .42 * (tilt * radius * .24 - delta * (1 - p.stiffness));
    tool.last = center;
    tool.down = true;
    const auto relative = center - origin + tool.flex;
    const float a = p.angle + ((p.shape == 3) ? 0 : tool.heading);
    const float cs = std::cos(a), sn = std::sin(a);
    const float flatten = std::min(1., std::hypot(tilt.x(), tilt.y()));
    const float aspect
        = std::clamp(p.aspect + pressure * (.16f + .16f * flatten) * (1 - p.stiffness), .06f, 1.f);
    const int cx = std::clamp(int(relative.x()), 0, pixels.width() - 1);
    const int cy = std::clamp(int(relative.y()), 0, pixels.height() - 1);
    const auto sample = pixels.pixel(cx, cy);
    const auto samplePos = origin + QPoint(cx, cy);
    const auto sampleTile = tiles.value(block(samplePos.x(), samplePos.y()));
    const float wetPickup
        = sampleTile ? sampleTile->cells[offset(samplePos.x(), samplePos.y())].wet / 255.f : 0.f;
    const float exchange = 1.f - std::exp(-3.f * step);
    const float friction = !p.water && p.shape == 3 ? .72f : .28f;
    if (qAlpha(sample) && p.drag > 0 && (!p.water || wetPickup > 0)) {
        tool.stain = tool.pickup > 0 ? mix(tool.stain, sample, exchange) : sample;
        tool.pickup
            += (p.drag * qAlpha(sample) / 255.f * (p.water ? wetPickup : 1.f) - tool.pickup) * exchange;
    } else
        tool.pickup *= std::exp(-step);
    const auto color = mix(ink, tool.stain, tool.pickup * (friction + (.92f - friction) * (1 - tool.charge)));
    tool.charge *= std::exp(-travel / (std::max(p.diameter, 6.f) * (2.f + 26.f * p.load)));
    const float wetness = p.water ? p.liquid : .2f + .65f * p.liquid;
    const bool wash = p.water && animate && !erase;
    const float dry = unit((.36f - p.liquid) / .36f);
    const float moisture = wetness * (.7f + .3f * tool.charge) * (.45f + .55f * pressure) * opacity;
    const float aa = std::min(1.f, .55f / (radius * aspect));
    const float softness = p.water
        ? .04f + .20f * std::exp(-9.f * p.edge) + .08f * unit((p.liquid - .7f) * 4.f)
        : .33f * (1 - p.edge);
    const float width = std::max(2 * aa, .012f + softness);
    float scraped = 0, released = 0;
    const float volume = (.15f + .85f * tool.charge) * (.12f + .88f * p.load);
    for (int y = 0; y < pixels.height(); ++y) {
        auto *row = reinterpret_cast<QRgb *>(pixels.scanLine(y));
        const int gy = origin.y() + y;
        Tile *tile = nullptr;
        int lastBlock = 0;
        for (int x = 0; x < pixels.width(); ++x) {
            const int gx = origin.x() + x;
            const auto under = row[x];
            if (!wash)
                row[x] = 0;
            const float dx = x + .5 - relative.x(), dy = y + .5 - relative.y();
            const float u = (cs * dx + sn * dy) / (radius * aspect);
            const float v = (cs * dy - sn * dx) / radius;
            const float fan = p.shape == 2 ? 1.f + .45f * u : 1.f;
            // Rounded filbert and knife tips. Keep a broad edge without hard corners.
            const float U = std::abs(u), V = std::abs(v + .12f * u);
            const float corner = p.shape == 3 ? .20f : .56f;
            const float du = std::max(0.f, U - 1 + corner), dv = std::max(0.f, V - 1 + corner);
            const float d = p.shape == 1 || p.shape == 3 ? 1 - corner + std::sqrt(du * du + dv * dv)
                                                         : std::sqrt(u * u + v * v / (fan * fan + .0001f));
            if (d > 1.1f + 1.f / (radius * aspect))
                continue;
            const float paper = paperAt(gx, gy);
            const float hair
                = (v / std::max(.3f, fan) + 1) * std::min(86.f, radius * .68f) + u * (1 - p.stiffness) * .55f;
            const int lock = int(std::floor(hair));
            const float ridge = std::lerp(tooth(lock, 73), tooth(lock + 1, 73), hair - lock);
            const float strand = .72f * ridge + .28f * tooth(int(std::floor(hair * 2)), 127);
            const float feather
                = p.water ? p.grain * (.24f * (paper - .5f) + .34f * (noise(gx, gy, 9) - .5f)) : 0.f;
            float cover = unit((1 + aa + feather - d) / width);
            cover = cover * cover * (3 - 2 * cover);
            cover *= unit(1 - p.grain * (1 - paper) * (.62f + .46f * d));
            if (p.shape == 4 || (p.water && dry > 0)) {
                const float gaps = unit((paper + ridge - .87f + .24f * pressure) * 3.2f);
                cover *= std::lerp(1.f, gaps, p.shape == 4 ? 1.f : dry);
            }
            if (!p.water && p.shape != 3)
                cover *= unit(1 - p.stiffness * (1 - strand) * .89f);
            if (cover < .001f || opacity <= 0 || step <= 0 || (!erase && p.flow <= 0))
                continue;
            if (!tile || lastBlock != (gx & -N)) {
                const auto key = block(gx, gy);
                tile = &edit(key);
                lastBlock = key.x();
                if (animate)
                    active.insert(key);
            }
            auto &cell = tile->cells[offset(gx, gy)];
            const float damp = cell.wet / 255.f;
            const float strength = cover * (.35f + .65f * pressure) * opacity;
            if (erase) {
                if (!tile->water.empty())
                    tile->water[offset(gx, gy)] = { };
                cell = { };
                row[x] = qRgba(0, 0, 0, byte(255 * strength));
                continue;
            }
            const int ix = offset(gx, gy);
            if (wash) {
                // The contact line pins to the fibres. Concentrate colour there
                // instead of building rings around the individual dabs.
                const float rim = unit((std::abs(v) - .76f - feather) * 5.f);
                const float amount = strength * volume * p.flow * step * (2.25f + 4.3f * (1 - p.liquid))
                    * (1.f + p.grain * (.7f * paper + .3f * noise(gx, gy, 16) - .5f))
                    * (1.f + rim * rim * (2.35f - 1.65f * p.liquid));
                const auto wet = byte(255 * moisture * unit(cover * 1.65f));
                if ((wet < 3 || p.liquid <= .20f) && !cell.mobility) {
                    row[x] = over(under, color, amount);
                    continue;
                }
                const bool wasWet = cell.wet && cell.mobility;
                const bool old = tile->water.empty();
                auto &w = tile->wash(ix);
                if (!wasWet) {
                    w = { };
                    w.base = under;
                } else if (old)
                    w = legacy(under);
                addPigment(w.mobile, w.pigment, amount, color);
                cell.wet = std::max(cell.wet, quint8(wet));
                cell.drying = quint8(3 + 13 * p.drying);
                const float motion = unit((p.liquid - .2f) / .8f) * (1 - .38f * p.viscosity);
                cell.mobility = std::max(cell.mobility, quint8(std::max(1, byte(255 * motion))));
                row[x] = render(w);
                continue;
            }
            if (!tile->water.empty())
                tile->water[ix] = { };
            float transfer
                = unit(p.drag * (.24f + .66f * damp + .1f * (1 - p.viscosity)) * qAlpha(under) / 255.f);
            QRgb paint = mix(color, under, transfer);
            const float height = cell.height / 255.f;
            float deposit = strength * volume * step * 16.f;
            float light = 0;
            if (!p.water) {
                float layer = p.thickness * std::min(deposit, 1.f) * (.35f + .65f * ridge);
                if (p.shape == 3) {
                    // The palette knife pushes wet relief forward and leaves a bead on its edge.
                    const float lifted
                        = height * strength * p.drag * std::min(.95f, step * 8.f) * (.15f + .85f * damp);
                    const float bead = tool.carried * strength * (.3f + 2.f * u * u) * step * 4.f;
                    layer += bead - lifted;
                    deposit += bead;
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
            cell.wet = byte(std::max(float(cell.wet), 255 * wetness * strength));
            cell.drying = quint8(3 + 16 * p.drying);
            cell.mobility = 0;
            const float density = p.water ? (.13f + .26f * (1 - p.liquid)) * (1 + .48f * d * d) : .92f;
            row[x] = qRgba(byte(qRed(paint) + light), byte(qGreen(paint) + light), byte(qBlue(paint) + light),
                byte(255 * unit(deposit * density * p.flow)));
        }
    }
    if (!erase && !p.water && p.shape == 3)
        tool.carried
            = unit(tool.carried + (scraped - released) / std::max(1.f, 4.f * radius * radius * aspect));
}

// Flux is computed from the same pair of old cells on either side of each edge.
// The sender loses exactly the pigment that the receiver gains, even across tiles.
void evolve(Frame &frame, const Tiles &previous, QRect bounds)
{
    const QPoint start = frame.origin;
    const auto src = previous.value(start);
    frame.next = src ? QSharedPointer<Tile>::create(*src) : QSharedPointer<Tile>::create();
    frame.result = frame.halo.copy(1, 1, N, N);
    frame.wet = frame.relief = frame.changed = false;
    const Tile *around[3][3];
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i)
            around[j + 1][i + 1] = previous.value(start + QPoint(i * N, j * N)).data();
    bool keepWater = false;
    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            const int index = y * N + x;
            const QPoint pos = start + QPoint(x, y);
            Cell &cell = frame.next->cells[index];
            frame.relief |= cell.height != 0;
            if (!bounds.contains(pos))
                continue;
            const int wet = cell.wet;
            const QRgb base = frame.halo.pixel(x + 1, y + 1);
            if (wet && !cell.mobility) {
                cell.wet = std::max(0, wet - std::max(2, int(cell.drying)));
                frame.wet |= cell.wet != 0;
                continue;
            }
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
            const float fiber = paperAt(pos.x(), pos.y());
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
                    const Cell other = tile ? tile->cells[ix] : Cell { };
                    if ((!wet && !other.wet) || (other.wet && !other.mobility))
                        continue;
                    const float m = other.mobility / 255.f;
                    const float weight = dx && dy ? .5f : 1.f;
                    const float pore
                        = .54f + .46f * tooth(pos.x() + std::min(dx, 0), pos.y() + std::min(dy, 0));
                    // Capillary diffusion plus gravity on very wet, tilted paper.
                    const float pull = (int(other.wet) - wet) * .119f * pore;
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
            const float evaporation = std::max(2, rate) * (.69f + .62f * fiber);
            const int next = byte(wet + flux - evaporation);
            // Thin drying edges trap pigment, wet centres stay mobile.
            settle(wash,
                next ? .007f + .025f * fiber + (edge ? .26f : 0.f) + .68f * evaporation / (next + 1) : 1.f);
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
                    frame.next->water[index] = { };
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
