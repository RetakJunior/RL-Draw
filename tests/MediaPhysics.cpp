// SPDX-License-Identifier: GPL-3.0-only
#include "Surface.h"
#include <QElapsedTimer>
#include <cstdio>

using namespace RL;
#define check(cond)                                                                                          \
    do {                                                                                                     \
        if (!(cond)) {                                                                                       \
            fprintf(stderr, "Failure line %d: %s\n", __LINE__, #cond);                                       \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (0)

int main()
{
    Surface s;
    Recipe oil;
    oil.diameter = 32;
    oil.thickness = .95;
    Tool brush;
    QImage sheet(64, 64, QImage::Format_ARGB32);
    const auto paint = [&](float force) {
        sheet.fill(qRgb(10, 60, 180));
        s.dab(oil, brush, { 32, 32 }, force, { }, qRgb(235, 168, 34), sheet, { }, 1, false, true);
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

    // A wet pixel against the tile boundary transfers pigment across it.
    Surface spread;
    spread.edit({ 0, 0 }).cells[31 + 16 * 32] = { 230, 0, 7, 245 };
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
    for (int i = 0; i < 40; ++i) {
        dry.wet = false;
        evolve(dry, water.tiles, sheet.rect());
        water.tiles.insert({ 0, 0 }, dry.next);
    }
    check(!dry.wet);
    QElapsedTimer timer;
    timer.start();
    for (int i = 0; i < 1000; ++i)
        paint(.8);
    printf("1000 oil dabs at 32 px: %lld ms\n", static_cast<long long>(timer.elapsed()));
}
