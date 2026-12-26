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
        if (t <= 0)
            return a;
        return qRgb(
            pigment(qRed(a), qRed(b), t), pigment(qGreen(a), qGreen(b), t), pigment(qBlue(a), qBlue(b), t));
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

void Surface::dab(const Recipe &p, Tool &tool, QPointF center, float force, QPointF tilt, QRgb ink,
    QImage &pixels, QPoint origin, float opacity, bool erase, bool animate)
{
    const float pressure = unit(force);
    const float radius = std::max(.55f, p.diameter * (.12f + .88f * std::sqrt(pressure)) * .5f);
    const QPointF delta = tool.down ? center - tool.last : QPointF();
    const float travel = std::hypot(delta.x(), delta.y());
    if (travel > .01f) {
        const float direction = std::atan2(delta.y(), delta.x());
        tool.heading += std::remainder(direction - tool.heading, 6.2831853f) * (.28f + .65f * p.stiffness);
    }
    tool.flex = .58 * tool.flex + .42 * (tilt * radius * .24 - delta * (1 - p.stiffness));
    tool.last = center;
    tool.down = true;
    const auto relative = center - origin + tool.flex;
    const float a = p.angle + ((p.shape == 3) ? 0 : tool.heading);
    const float cs = std::cos(a), sn = std::sin(a);
    const float aspect = std::clamp(p.aspect + pressure * .16f * (1 - p.stiffness), .06f, 1.f);
    const int cx = std::clamp(int(relative.x()), 0, pixels.width() - 1);
    const int cy = std::clamp(int(relative.y()), 0, pixels.height() - 1);
    const auto sample = pixels.pixel(cx, cy);
    if (qAlpha(sample) && p.drag > 0) {
        tool.stain = tool.pickup > 0 ? mix(tool.stain, sample, .22f) : sample;
        tool.pickup += (p.drag * qAlpha(sample) / 255.f - tool.pickup) * .12f;
    } else
        tool.pickup *= .95f;
    const auto color = mix(ink, tool.stain, tool.pickup * (.28f + .62f * (1 - tool.charge)));
    tool.charge *= std::exp(-travel / (std::max(p.diameter, 6.f) * (2.f + 26.f * p.load)));
    const float wetness = p.water ? .3f + .7f * p.liquid : .2f + .65f * p.liquid;
    const float volume = (.15f + .85f * tool.charge) * (.12f + .88f * p.load);
    for (int y = 0; y < pixels.height(); ++y) {
        auto *row = reinterpret_cast<QRgb *>(pixels.scanLine(y));
        const int gy = origin.y() + y;
        Tile *tile = nullptr;
        int lastBlock = 0;
        for (int x = 0; x < pixels.width(); ++x) {
            const int gx = origin.x() + x;
            const auto under = row[x];
            row[x] = 0;
            const float dx = x + .5 - relative.x(), dy = y + .5 - relative.y();
            const float u = (cs * dx + sn * dy) / (radius * aspect);
            const float v = (cs * dy - sn * dx) / radius;
            const float fan = p.shape == 2 ? 1.f + .45f * u : 1.f;
            const float d = p.shape == 1 || p.shape == 3 ? std::max(std::abs(u), std::abs(v + .17f * u))
                                                         : std::sqrt(u * u + v * v / (fan * fan + .0001f));
            if (d >= 1.02f)
                continue;
            const float paper = tooth(gx, gy);
            const int hair = int((v / std::max(.3f, fan) + 1) * std::min(86.f, radius * .77f));
            const float ridge = tooth(hair, 73);
            const float strand
                = std::sin(3.8f * hair + u * (1 - p.stiffness) + v * radius) * .22f + ridge * .78f;
            float cover = unit((1.01f - d) * std::min(radius + 1, 2.f + 18.f * p.edge));
            cover *= unit(1.f - p.grain * (1 - paper) * (.72f + .5f * d));
            if (p.shape == 4)
                cover *= unit((paper + ridge - .8f + .28f * pressure) * 3);
            if (!p.water && p.shape != 3)
                cover *= unit(1 - p.stiffness * (1 - strand) * .88f);
            if (cover < .005f)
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
                cell = { };
                row[x] = qRgba(0, 0, 0, byte(255 * strength));
                continue;
            }
            float transfer
                = unit(p.drag * (.24f + .66f * damp + .1f * (1 - p.viscosity)) * qAlpha(under) / 255.f);
            QRgb paint = mix(color, under, transfer);
            const float height = cell.height / 255.f;
            const float deposit = strength * volume;
            float light = 0;
            if (!p.water) {
                float layer = p.thickness * deposit * (.35f + .65f * ridge);
                if (p.shape == 3)
                    layer -= height * pressure * p.drag * .42f;
                cell.height = byte(255 * (height + layer * (1 - .84f * height)));
                const float slope = strand - tooth(hair - 1, 73) * .78f;
                const int ix = offset(gx, gy);
                const float left = ix % N ? tile->cells[ix - 1].height : height * 255;
                const float above = ix >= N ? tile->cells[ix - N].height : height * 255;
                const float relief = (cell.height - .5f * (left + above)) * .22f;
                light = p.thickness * (slope * 48.f - 11.f * v + 10.f * height + relief);
            }
            cell.wet = byte(std::max(float(cell.wet), 255 * wetness * strength));
            cell.drying = quint8(3 + 16 * p.drying);
            cell.mobility = animate && p.water ? byte(255 * p.liquid * (1 - .6f * p.viscosity)) : 0;
            const float density = p.water ? (.13f + .26f * (1 - p.liquid)) * (1 + .48f * d * d) : .92f;
            row[x] = qRgba(byte(qRed(paint) + light), byte(qGreen(paint) + light), byte(qBlue(paint) + light),
                byte(255 * unit(deposit * density * p.flow)));
        }
    }
}

// Four-way capillary flow. Each worker reads the same time slice, including
// a one-pixel halo, and writes a private tile, so borders have no seams.
void evolve(Frame &frame, const Tiles &previous, QRect bounds)
{
    const QPoint start = frame.origin;
    const auto src = previous.value(start);
    frame.next = src ? QSharedPointer<Tile>::create(*src) : QSharedPointer<Tile>::create();
    frame.result = frame.halo.copy(1, 1, N, N);
    const auto sample = [&](int x, int y) -> Cell {
        if (x >= 0 && x < N && y >= 0 && y < N)
            return src ? src->cells[y * N + x] : Cell { };
        auto it = previous.constFind(block(x + start.x(), y + start.y()));
        return it == previous.cend() ? Cell { } : (*it)->cells[offset(x, y)];
    };
    constexpr int dx[] = { -1, 1, 0, 0 }, dy[] = { 0, 0, -1, 1 };
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const auto pos = start + QPoint(x, y);
            if (!bounds.contains(pos))
                continue;
            Cell &cell = frame.next->cells[y * N + x];
            frame.relief |= cell.height != 0;
            const int wet = cell.wet;
            const auto base = frame.halo.pixel(x + 1, y + 1);
            float alpha = qAlpha(base), r = qRed(base) * alpha, g = qGreen(base) * alpha,
                  b = qBlue(base) * alpha;
            float flux = 0, blend = 0;
            int mobility = cell.mobility, rate = cell.drying;
            const float fiber = tooth(pos.x(), pos.y());
            for (int j = 0; j < 4; ++j) {
                const Cell near = sample(x + dx[j], y + dy[j]);
                if (!near.wet || !near.mobility)
                    continue;
                const float flow = near.mobility / 255.f;
                const float incoming = std::max(0, int(near.wet) - wet) * .19f * flow;
                const float capillary = incoming * (.58f + .42f * fiber);
                if (capillary > 1) {
                    mobility = std::max(mobility, int(near.mobility));
                    rate = near.drying;
                }
                flux += capillary;
                // Carry more pigment to a drying edge than to saturated paper.
                const float weight = (capillary * .0034f + std::min(wet, int(near.wet)) * .00038f * flow);
                if (weight <= .001f)
                    continue;
                const auto other = frame.halo.pixel(x + 1 + dx[j], y + 1 + dy[j]);
                const float amount = qAlpha(other) * weight;
                blend += weight;
                r += amount * qRed(other);
                g += amount * qGreen(other);
                b += amount * qBlue(other);
                alpha += amount;
            }
            if (wet && cell.mobility) {
                for (int j = 0; j < 4; ++j)
                    flux -= std::max(0, wet - int(sample(x + dx[j], y + dy[j]).wet)) * .13f * cell.mobility
                        / 255.f;
            }
            const int next = byte(wet + flux - std::max(2, rate) * (.85f + .4f * fiber));
            if (next) {
                cell = { quint8(next), cell.height, quint8(rate), quint8(mobility) };
                frame.wet = true;
            } else
                cell = { 0, cell.height, 0, 0 };
            if (blend > 0 && alpha > 0) {
                auto px = qRgba(byte(r / alpha), byte(g / alpha), byte(b / alpha), byte(alpha / (1 + blend)));
                if (px != base) {
                    frame.result.setPixel(x, y, px);
                    frame.changed = true;
                }
            }
        }
}

QByteArray Surface::pack() const
{
    static_assert(sizeof(Tile) == N * N * 4);
    QByteArray raw;
    QDataStream stream(&raw, QIODevice::WriteOnly);
    stream << quint32(0x524c5001) << quint32(tiles.size());
    for (auto i = tiles.cbegin(); i != tiles.cend(); ++i) {
        stream << i.key();
        stream.writeRawData(reinterpret_cast<const char *>(i.value().data()), sizeof(Tile));
    }
    return qCompress(raw, 1);
}

bool Surface::restore(const QByteArray &bytes, QRect bounds)
{
    if (bytes.size() < 5 || qFromBigEndian<quint32>(bytes.constData()) > 128u * 1024 * 1024)
        return false;
    auto raw = qUncompress(bytes);
    QDataStream in(raw);
    quint32 magic = 0, n = 0;
    in >> magic >> n;
    if (magic != 0x524c5001 || n > 32768 || raw.size() != 8 + qint64(n) * qint64(sizeof(Tile) + 8))
        return false;
    Surface data;
    for (quint32 i = 0; i < n; ++i) {
        QPoint pos;
        in >> pos;
        if (!bounds.adjusted(-N, -N, N, N).contains(pos) || block(pos.x(), pos.y()) != pos)
            return false;
        Tile &tile = data.edit(pos);
        if (in.readRawData(reinterpret_cast<char *>(&tile), sizeof(Tile)) != sizeof(Tile))
            return false;
        for (const auto &pixel : tile.cells)
            if (pixel.wet) {
                data.active.insert(pos);
                break;
            }
    }
    *this = std::move(data);
    return true;
}
}
