// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QStringList>
class KisMainWindow;

namespace BrushImport {
struct Result {
    int imported = 0;
    QStringList errors;
};
Result importFiles(const QStringList &paths);
void install(KisMainWindow *window);
}
