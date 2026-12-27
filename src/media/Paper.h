// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QPoint>
#include <QStringList>

namespace RL
{
// Stable document IDs. The two maps are evaluated in sheet coordinates, in
// the same units for every layer, independent of the view and brush rotation.
enum class Paper : quint8 { HotPress, ColdPress, Rough, Linen };
inline bool validPaper(int id)
{
    return id >= 0 && id <= int(Paper::Linen);
}
inline QStringList paperNames()
{
    return { QStringLiteral("Sıcak pres"), QStringLiteral("Soğuk pres"), QStringLiteral("Kaba kâğıt"),
        QStringLiteral("Keten tuval") };
}
struct Fibre {
    quint8 elevation, porosity;
    float height() const { return elevation / 255.f; }
    float absorption() const { return porosity / 255.f; }
};
struct PaperMap {
    static constexpr int side = 32;
    static constexpr int stride = side + 2;
    // One-cell border allows symmetric flow across wet tile boundaries.
    Fibre cells[stride * stride];
    const Fibre &at(int x, int y) const { return cells[(y + 1) * stride + x + 1]; }
    // The returned block is local to the caller thread; use before fetching another block.
    static const PaperMap &get(Paper paper, QPoint origin);
};
}
