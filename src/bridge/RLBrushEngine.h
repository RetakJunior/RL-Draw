// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "RLCanvasController.h"
#include <kis_types.h>
class RLBrushEngine {
public:
    RLBrushEngine();
    ~RLBrushEngine();
    int diameter=24;
    QColor color{0x22,0x24,0x2c};
    RLBrush settings;
    bool eraser=false;
    void start(bool eraserEnd, bool alphaLock, QImage mask);
    QRect paint(KisPaintDeviceSP target,QRect bounds,RLStrokeSample sample);
private:
    struct Stroke;
    std::unique_ptr<Stroke> stroke;
};
