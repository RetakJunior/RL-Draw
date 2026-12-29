// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QListWidget>
#include <QString>
#include <QSettings>
#include <QTimer>

class KisMainWindow;
class HubFiles final : public QListWidget
{
public:
    HubFiles(KisMainWindow *window, QAbstractItemModel *recent);
    void reload() { refresh(); }
    void display(bool favorites, const QString &query);
    QString latest() const;
    void openPath(const QString &path);

private:
    KisMainWindow *window;
    QAbstractItemModel *recent;
    QSettings settings;
    QTimer refreshTimer;
    QString query;
    bool favorites = false;
    void refresh();
    void options(QPoint pos);
    void toggleStar(const QString &path);
};
