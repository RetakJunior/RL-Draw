// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QPointF>

struct RLStrokeSample {
    QPointF position;
    qreal pressure = 1;
    QPointF tilt = { };
    quint64 timestamp = 0;
};
