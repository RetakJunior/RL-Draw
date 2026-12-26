// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QString>
class KisMainWindow;
class QMenu;

namespace ClipImport {
bool open(KisMainWindow *window, const QString &path, QString &details);
void install(KisMainWindow *window, QMenu *file);
}
