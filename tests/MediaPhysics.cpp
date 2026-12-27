// SPDX-License-Identifier: GPL-3.0-only
#include "Pigment.h"
#include "Surface.h"
#include <QDataStream>
#include <QElapsedTimer>
#include <QIODevice>
#include <QPainter>
#include <cmath>
#include <cstdio>

using namespace RL;
#define check(cond)                                                                                          \
    do {                                                                                                     \
        if (!(cond)) {                                                                                       \
            fprintf(stderr, "Failure line %d: %s\n", __LINE__, #cond);                                       \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (0)

namespace
{
void advance(Surface &s, QImage &image, Paper paper = Paper::ColdPress)
{
    Tiles next;
    QPainter painter(&image);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    const auto old = image.copy();
    for (int y = 0; y < image.height(); y += 32)
        for (int x = 0; x < image.width(); x += 32) {
            Frame frame;
            frame.origin = { x, y };
            frame.halo = old.copy(x - 1, y - 1, 34, 34);
            evolve(frame, s.tiles, image.rect(), paper);
            if (frame.wet || frame.relief)
                next.insert(frame.origin, frame.next);
            if (frame.changed)
                painter.drawImage(frame.origin, frame.result);
        }
    s.tiles = next;
}

int paperTests()
{
    constexpr int size = 64, area = size * size;
    std::array<int, 4> contacts {}, moisture {}, retained {};
    QImage sheet(size, size, QImage::Format_ARGB32);
    const auto ink = qRgb(28, 68, 144);
    for (int id = 0; id < 4; ++id) {
        const auto paper = Paper(id);
        // Tile borders, including negative coordinates, must agree after eviction.
        const auto left = PaperMap::get(paper, { -32, 0 });
        PaperMap::get(paper, { 480, 0 });
        const auto &right = PaperMap::get(paper, { 0, 0 });
        for (int y = -1; y <= 32; ++y) {
            check(left.at(32, y).elevation == right.at(0, y).elevation);
            check(left.at(31, y).porosity == right.at(-1, y).porosity);
        }
        Recipe tip;
        tip.paper = paper;
        tip.water = true;
        tip.diameter = 180;
        tip.aspect = 1;
        tip.liquid = 0;
        tip.grain = .5f;
        Tool dry;
        Surface imprint;
        sheet.fill(Qt::transparent);
        imprint.dab(tip, dry, { 32, 32 }, 1, {}, ink, sheet, {}, 1, false, true);
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x) {
                const auto &map = PaperMap::get(paper, { x & -32, y & -32 });
                const float h = map.at(x & 31, y & 31).height();
                bool touched = qAlpha(sheet.pixel(x, y)) > 0;
                check(!touched || h > .42f);
                check(touched || h < .62f);
                contacts[id] += touched;
            }
        // A saturated wash settles more pigment in recesses than on raised fibres.
        Surface wash;
        Tool wet;
        tip.liquid = 1;
        sheet.fill(Qt::transparent);
        wash.dab(tip, wet, { 32, 32 }, 1, {}, ink, sheet, {}, 1, false, true);
        double depthMass = 0;
        for (auto it = wash.tiles.begin(); it != wash.tiles.end(); ++it) {
            const auto &map = PaperMap::get(paper, it.key());
            auto &tile = *it.value();
            check(tile.water.size() == 1024);
            double relief = 0, total = 0;
            for (int i = 0; i < 1024; ++i) {
                const float depth = 1 - map.at(i % 32, i / 32).height();
                moisture[id] += tile.cells[i].wet;
                const float mass = tile.water[i].mobile;
                relief += depth;
                total += mass;
                depthMass += depth * mass;
                // Replace by a uniform film to test downhill transport independently.
                tile.cells[i] = { 205, 0, 6, 180 };
                tile.water[i] = { 0, ink, 0, 1.f, 0 };
            }
            depthMass -= relief * total / 1024;
        }
        check(depthMass > 0);
        advance(wash, sheet, paper);
        double mass = 0, downhill = 0;
        for (auto it = wash.tiles.cbegin(); it != wash.tiles.cend(); ++it) {
            const auto &map = PaperMap::get(paper, it.key());
            const auto &tile = *it.value();
            for (int i = 0; i < 1024; ++i) {
                auto f = map.at(i % 32, i / 32);
                const auto &w = tile.water.at(i);
                mass += w.mobile + w.fixed;
                downhill += (1 - f.height()) * (w.mobile + w.fixed - 1);
                retained[id] += tile.cells[i].wet;
            }
        }
        check(std::abs(mass - area) < .001 && downhill > 0);
        printf("Paper %d: %d dry contacts, %.1f mean water, %.3f downhill, %.1f retained\n", id, contacts[id],
            double(moisture[id]) / area, downhill, double(retained[id]) / area);
    }
    check(contacts[0] > contacts[1] && contacts[0] > contacts[2] && contacts[2] != contacts[3]);
    check(moisture[0] > moisture[1] && moisture[1] > moisture[2]);
    check(retained[0] > retained[1] && retained[1] > retained[2]);
    return 0;
}

QImage proof(float liquid, bool oil = false, int shape = 0)
{
    Surface s;
    Recipe p;
    p.water = !oil;
    p.diameter = 68;
    p.aspect = shape == 1 ? .45 : .92;
    p.viscosity = .09;
    p.grain = .48;
    p.liquid = liquid;
    p.flow = .62;
    p.load = .63;
    p.edge = .32;
    p.drag = .25;
    p.drying = .36;
    p.shape = shape;
    QImage image(320, 156, QImage::Format_ARGB32);
    image.fill(qRgb(251, 248, 238));
    for (int i = 0; i < 2; ++i) {
        Tool tool;
        const QRgb color = i ? qRgb(0, 161, 122) : qRgb(100, 76, 216);
        for (float t = 0; t <= 1;) {
            const float pressure = .18f + .78f * std::sin(3.1415926f * t);
            const QPointF point(29 + 262 * t, 60 + 32 * i + 24 * std::cos(5 * t + i * .6));
            const auto rect = QRect(point.toPoint() - QPoint(54, 54), QSize(108, 108));
            auto pixels = image.copy(rect);
            s.dab(p, tool, point, pressure, {}, color, pixels, rect.topLeft(), 1, false, true);
            QPainter painter(&image);
            if (!oil)
                painter.setCompositionMode(QPainter::CompositionMode_Source);
            painter.drawImage(rect.topLeft(), pixels);
            t += spacing(p, pressure, 1) / 262;
        }
        if (!oil)
            for (int j = 0; j < (i ? 48 : 4) && !s.tiles.isEmpty(); ++j)
                advance(s, image);
    }
    return image;
}

void proofSheet(const QString &path)
{
    QImage sheet(960, 312, QImage::Format_ARGB32);
    QPainter painter(&sheet);
    for (int i = 0; i < 6; ++i)
        painter.drawImage(i % 3 * 320, i / 3 * 156, proof(i < 4 ? i / 3.f : .32f, i >= 4, i == 5));
    painter.end();
    sheet.save(path);
}
}

int main()
{
    check(paperTests() == 0);
    const auto blue = qRgb(0, 0, 255), yellow = qRgb(255, 255, 0);
    const auto green = Spectral::mix(blue, yellow, .5f);
    printf("Blue + yellow: #%06x\n", green & 0xffffff);
    check(qGreen(green) > qRed(green) + 20 && qGreen(green) > qBlue(green) + 20);
    check(Spectral::mix(yellow, blue, .5f) == green);
    check(Spectral::mix(blue, yellow, 0) == blue && Spectral::mix(blue, yellow, 1) == yellow);
    for (bool water : { false, true }) {
        // A composite of many imprints must mix in both stroke orders.
        // Exercise the same source/source-over distinction as the painters.
        for (int order : { 0, 1 }) {
            Recipe r;
            r.water = water;
            r.liquid = water ? .94f : .27f;
            r.load = water ? .63f : .94f;
            r.drag = water ? .25f : .52f;
            r.viscosity = water ? .09f : .83f;
            r.flow = water ? .62f : .88f;
            r.thickness = .82f;
            Surface surface;
            QImage image(120, 80, QImage::Format_ARGB32);
            image.fill(Qt::transparent);
            for (int pass = 0; pass < 2; ++pass) {
                Tool brush;
                for (int k = -6; k < 6; ++k) {
                    auto dab = image.copy();
                    surface.dab(r, brush, { 60 + k * 1.2, 40 }, 1, {}, pass == order ? yellow : blue, dab, {},
                        1, false, true);
                    QPainter painter(&image);
                    if (water)
                        painter.setCompositionMode(QPainter::CompositionMode_Source);
                    painter.drawImage(0, 0, dab);
                }
            }
            const auto result = image.pixel(60, 40);
            printf("%s order %d: #%06x\n", water ? "Wash" : "Oil", order, result & 0xffffff);
            check(qGreen(result) > std::max(qBlue(result), qRed(result)) + 15);
        }
        Recipe p;
        p.water = water;
        p.liquid = .95f;
        p.drag = .9f;
        p.diameter = 24;
        p.aspect = 1;
        p.thickness = .8f;
        Surface patch;
        Tool first, second;
        QImage art(96, 64, QImage::Format_ARGB32);
        art.fill(Qt::transparent);
        patch.dab(p, first, { 25, 32 }, 1, {}, blue, art, {}, 1, false, true);
        // The centre is on bare paper. Only the left bristles catch the blue.
        patch.dab(p, second, { 40, 32 }, 1, {}, yellow, art, {}, 1, false, true);
        check(second.collected > 0 && qBlue(second.stain) > qRed(second.stain));
        float collected = second.collected;
        patch.dab(p, second, { 76, 32 }, 1, {}, yellow, art, {}, 1, false, true);
        check(second.collected < collected && second.distance > 0);
        p.mixing = false;
        patch.dab(p, second, { 25, 32 }, 1, {}, yellow, art, {}, 1, false, true);
        check(second.collected == 0 && second.pickup == 0);
        const QRgb covered = art.pixel(25, 32);
        if (water) {
            for (int i = 0; i < 5; ++i)
                advance(patch, art);
            check(art.pixel(25, 32) == covered);
        } else {
            check(qRed(covered) > 150 && qGreen(covered) > 150 && qBlue(covered) < 60);
        }
    }
    // A 9 px tip must keep painting no matter how far it travels. Only a
    // wash becomes slightly lighter, and its concentration has a lower bound.
    for (bool water : { false, true }) {
        Recipe tip;
        tip.diameter = 9;
        tip.water = water;
        tip.mixing = false;
        tip.aspect = 1;
        tip.grain = 0;
        tip.liquid = .55f;
        Tool tool;
        Surface trail;
        QImage patch(16, 16, QImage::Format_ARGB32);
        int initial = 0, tail = 0;
        for (int i = 0; i <= 4096; ++i) {
            patch.fill(Qt::transparent);
            const int x = std::abs(i % 64 - 32); // Compare at the same fibre on every pass.
            trail.dab(tip, tool, { 8. + x, 8 }, 1, {}, blue, patch, { x, 0 }, 1, false, true);
            const int alpha = qAlpha(patch.pixel(8, 8));
            check(alpha > 0);
            if (i == 64)
                initial = alpha;
            if (i == 2048)
                tail = alpha;
            if (i == 4096) {
                check(alpha == tail);
                check(water ? (tail < initial && tail >= initial * .8f) : tail == initial);
            }
        }
    }
    Surface s;
    Recipe oil;
    oil.diameter = 32;
    oil.thickness = .95;
    Tool brush;
    QImage sheet(64, 64, QImage::Format_ARGB32);
    const auto paint = [&](float force) {
        sheet.fill(qRgb(10, 60, 180));
        s.dab(oil, brush, { 32, 32 }, force, {}, qRgb(235, 168, 34), sheet, {}, 1, false, true);
        int covered = 0;
        for (int i = 0; i < 64 * 64; ++i)
            covered += qAlpha(reinterpret_cast<QRgb *>(sheet.bits())[i]) != 0;
        return covered;
    };
    int small = paint(.1);
    check(small > 0 && paint(1) > small * 2);
    check(brush.pickup > 0);
    check(qBlue(sheet.pixel(32, 32)) > 34);
    auto bytes = s.pack();
    Surface restored;
    check(restored.restore(bytes, sheet.rect()));
    check(!restored.restore(bytes.left(3), sheet.rect()));
    check(restored.tiles.size() == s.tiles.size());
    s.snapshot();
    const auto keep = s;
    s.edit({ 0, 0 }).cells[0].height = 200;
    check(keep.tiles[QPoint(0, 0)]->cells[0].height == 0);

    // Old projects use 4-byte cells and no separate suspended pigment.
    QByteArray v1;
    QDataStream stream(&v1, QIODevice::WriteOnly);
    stream << quint32(0x524c5001) << quint32(1) << QPoint(0, 0);
    Tile old;
    old.cells[3] = { 191, 0, 8, 218 };
    stream.writeRawData(reinterpret_cast<const char *>(old.cells), sizeof(old.cells));
    check(restored.restore(qCompress(v1), sheet.rect()) && restored.active.contains({ 0, 0 }));
    check(!restored.restore(qCompress(v1.left(v1.size() - 1)), sheet.rect()));

    // Moving the same dry, grain-free stroke across a tile boundary cannot
    // change its shading. Both tips touch the boundary at a fractional position.
    Recipe flat = oil;
    flat.grain = 0;
    flat.shape = 1;
    auto flatDab = [&](int offset) {
        QImage buf(64, 64, QImage::Format_ARGB32);
        buf.fill(Qt::transparent);
        Surface relief;
        Tool tool;
        relief.dab(flat, tool, { 32.25 + offset, 32.25 + offset }, 1, {}, qRgb(90, 160, 70), buf,
            { offset, offset }, 1, false, true);
        return buf;
    };
    check(flatDab(0) == flatDab(11));
    check(spacing(oil, 1, 0) < spacing(oil, 1, 3));
    check(spacing(oil, .1, 1) < spacing(oil, 1, 1));

    // A wet pixel against the tile boundary transfers pigment across it.
    Surface spread;
    spread.edit({ 0, 0 }).cells[31 + 16 * 32] = { 230, 0, 7, 245 };
    bool flow = false;
    spread.active.insert({ 0, 0 });
    check(spread.simulationTiles(&flow).contains({ 32, 0 }) && flow);
    Frame adjacent;
    adjacent.origin = { 32, 0 };
    adjacent.halo = QImage(34, 34, QImage::Format_ARGB32);
    adjacent.halo.fill(Qt::transparent);
    adjacent.halo.setPixel(0, 17, qRgb(72, 38, 109));
    evolve(adjacent, spread.tiles, sheet.rect());
    check(adjacent.changed && adjacent.wet && qAlpha(adjacent.result.pixel(0, 16)) > 0);
    Frame dry;
    dry.halo = adjacent.halo;
    dry.origin = { 0, 0 };
    Surface water;
    water.edit({ 0, 0 }).cells[16 * 32 + 16] = { 200, 0, 8, 0 };
    water.active.insert({ 0, 0 });
    check(water.simulationTiles(&flow).size() == 1 && !flow);
    for (int i = 0; i < 40; ++i) {
        Frame oil;
        oil.origin = dry.origin;
        oil.evaporationOnly = true;
        evolve(oil, water.tiles, sheet.rect());
        dry.wet = false;
        evolve(dry, water.tiles, sheet.rect());
        check(!oil.changed && oil.result.isNull() && oil.wet == dry.wet && oil.relief == dry.relief);
        check(oil.next->cells[16 * 32 + 16].wet == dry.next->cells[16 * 32 + 16].wet);
        water.tiles.insert({ 0, 0 }, dry.next);
    }
    check(!dry.wet);
    Recipe wash;
    wash.water = true;
    wash.liquid = 0;
    Surface painted;
    Tool wetTool;
    sheet.fill(Qt::transparent);
    painted.dab(wash, wetTool, { 31.5, 32.5 }, 1, {}, qRgb(25, 56, 174), sheet, {}, 1, false, true);
    const int dryOpacity = qAlpha(sheet.pixel(31, 32));
    for (const auto &tile : painted.tiles)
        for (const auto &cell : tile->cells)
            check(!cell.wet);
    check(dryOpacity > 0);
    sheet.fill(Qt::transparent);
    wash.liquid = 1;
    wash.viscosity = .05;
    wetTool = {};
    painted.dab(wash, wetTool, { 31.5, 32.5 }, 1, {}, qRgb(25, 56, 174), sheet, {}, 1, false, true);
    check(qAlpha(sheet.pixel(31, 32)) < dryOpacity);
    check(restored.restore(painted.pack(), sheet.rect()));
    auto wetImage = sheet;
    advance(painted, sheet);
    advance(restored, wetImage);
    check(sheet == wetImage);
    wetTool = {};
    painted.dab(wash, wetTool, { 31.5, 32.5 }, 1, {}, qRgb(234, 45, 68), sheet, {}, 1, false, true);
    const auto mixed = sheet.pixel(31, 32);
    check(qBlue(mixed) > 68 && qRed(mixed) > 25);
    Recipe knife = oil;
    knife.shape = 3;
    knife.drag = .95;
    knife.thickness = .1;
    knife.load = .03;
    Surface impasto;
    Tool scraper;
    impasto.edit({ 0, 0 }).cells[31 + 31 * 32] = { 220, 210, 3, 0 };
    impasto.dab(knife, scraper, { 31.5, 31.5 }, 1, {}, qRgb(123, 100, 90), sheet, {}, 1, false, true);
    check(impasto.tiles[QPoint(0, 0)]->cells[31 + 31 * 32].height < 210 && scraper.carried > 0);

    // At a four-tile corner every outgoing pigment flux must have a matching receiver.
    Surface corner;
    auto &tile = corner.edit({ 0, 0 });
    tile.cells[1023] = { 255, 0, 3, 255 };
    tile.wash(1023) = { 0, qRgb(10, 100, 255), 0, 1, 0 };
    sheet.fill(Qt::transparent);
    advance(corner, sheet);
    float mass = 0, vertical = 0;
    for (auto it = corner.tiles.cbegin(); it != corner.tiles.cend(); ++it) {
        for (size_t i = 0; i < it.value()->water.size(); ++i) {
            const auto &w = it.value()->water[i];
            mass += w.mobile + w.fixed;
            vertical += (w.mobile + w.fixed) * (it.key().y() + int(i / 32) - 31);
        }
    }
    check(corner.tiles.size() == 4 && std::abs(mass - 1) < .0001 && vertical > 0);
    for (int i = 0; i < 150 && !corner.tiles.isEmpty(); ++i)
        advance(corner, sheet);
    check(corner.tiles.isEmpty());
    check(qAlpha(sheet.pixel(32, 32)) > 0);
    if (qEnvironmentVariableIsSet("RL_PAINT_PROOF"))
        proofSheet(qEnvironmentVariable("RL_PAINT_PROOF"));
    QElapsedTimer timer;
    timer.start();
    for (int i = 0; i < 1000; ++i)
        paint(.8);
    printf("1000 oil dabs at 32 px: %lld ms\n", static_cast<long long>(timer.elapsed()));
}
