// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "Paper.h"
#include <QHash>
#include <QImage>
#include <QPoint>
#include <QSet>
#include <QSharedPointer>
#include <vector>

namespace RL
{
struct Recipe {
    bool water = false, mixing = true;
    Paper paper = Paper::ColdPress;
    float diameter = 40, aspect = .65, load = .85, liquid = .35, drag = .55;
    float thickness = .5, viscosity = .7, stiffness = .55, grain = .35;
    float drying = .45, edge = .5, flow = .6, angle = 0;
    int shape = 0; // round, flat, fan, knife, broken
};
struct Tool {
    QPointF last, flex;
    float distance = 0, pickup = 0, heading = 0, carried = 0;
    QRgb stain = 0;
    float collected = 0;
    bool down = false, oriented = false;
};
struct Cell {
    quint8 wet = 0, height = 0, drying = 0, mobility = 0;
};
// The dry substrate is immutable during a wash. Only suspended pigment travels.
struct Wash {
    QRgb base = 0, pigment = 0, stain = 0;
    float mobile = 0, fixed = 0;
};
struct Tile {
    static constexpr int side = PaperMap::side;
    Cell cells[side * side] {};
    std::vector<Wash> water;
    Wash &wash(int index)
    {
        if (water.empty())
            water.resize(side * side);
        return water[index];
    }
};
using Tiles = QHash<QPoint, QSharedPointer<Tile>>;
struct Surface {
    Tiles tiles;
    QSet<QPoint> active;
    QSet<QPoint> detached;
    // Detach only the blocks touched since the last undo snapshot.
    void snapshot() { detached.clear(); }
    Tile &edit(QPoint pos);
    QSet<QPoint> simulationTiles(bool *hasFlow = nullptr) const;
    // Pass an image-local region to composite directly into an ARGB32 layer.
    // The desktop keeps the original scratch-stamp contract.
    void dab(const Recipe &, Tool &, QPointF center, float pressure, QPointF tilt, QRgb ink, QImage &pixels,
        QPoint origin, float opacity, bool erase, bool animate, QRect region = {});
    QByteArray pack() const;
    bool restore(const QByteArray &, QRect bounds);
};
struct Frame {
    QPoint origin;
    QImage halo;
    QImage result;
    QSharedPointer<Tile> next;
    // If no mobile pigment exists in this layer, oil can dry without
    // copying the image or sampling the neighboring eight pixels.
    bool evaporationOnly = false;
    bool wet = false, relief = false, changed = false;
};
float spacing(const Recipe &, float pressure, float speed);
void evolve(Frame &, const Tiles &, QRect bounds, Paper paper = Paper::ColdPress);
}
