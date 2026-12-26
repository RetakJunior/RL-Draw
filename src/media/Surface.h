// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QHash>
#include <QImage>
#include <QPoint>
#include <QSet>
#include <QSharedPointer>

namespace RL
{
struct Recipe {
    bool water = false;
    float diameter = 40, aspect = .65, load = .85, liquid = .35, drag = .55;
    float thickness = .5, viscosity = .7, stiffness = .55, grain = .35;
    float drying = .45, edge = .5, flow = .6, angle = 0;
    int shape = 0; // round, flat, fan, knife, broken
};
struct Tool {
    QPointF last, flex;
    float charge = 1, pickup = 0, heading = 0;
    QRgb stain = 0;
    bool down = false;
};
struct Cell {
    quint8 wet = 0, height = 0, drying = 0, mobility = 0;
};
struct Tile {
    static constexpr int side = 32;
    Cell cells[side * side] { };
};
using Tiles = QHash<QPoint, QSharedPointer<Tile>>;
struct Surface {
    Tiles tiles;
    QSet<QPoint> active;
    QSet<QPoint> detached;
    // Detach only the blocks touched since the last undo snapshot.
    void snapshot() { detached.clear(); }
    Tile &edit(QPoint pos);
    void dab(const Recipe &, Tool &, QPointF center, float pressure, QPointF tilt, QRgb ink, QImage &pixels,
        QPoint origin, float opacity, bool erase, bool animate);
    QByteArray pack() const;
    bool restore(const QByteArray &, QRect bounds);
};
struct Frame {
    QPoint origin;
    QImage halo;
    QImage result;
    QSharedPointer<Tile> next;
    bool wet = false, relief = false, changed = false;
};
void evolve(Frame &, const Tiles &, QRect bounds);
}
