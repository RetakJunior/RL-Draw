// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "Paper.h"
#include <kis_annotation.h>
#include <kis_image.h>

namespace RL
{
// Store the support independently of wet layers. A dry or empty KRA still
// needs the same surface after reopening.
inline const QString paperKey = QStringLiteral("rldraw-paper");
inline Paper documentPaper(KisImageSP image)
{
    if (image) {
        auto annotation = image->annotation(paperKey);
        if (annotation) {
            const auto data = annotation->annotation();
            if (data.size() == 1 && validPaper(data[0]))
                return Paper(data[0]);
        }
    }
    return Paper::ColdPress;
}
}
