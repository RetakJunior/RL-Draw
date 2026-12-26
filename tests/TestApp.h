// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "app/RLApplication.h"
#include "bridge/RLCanvasController.h"
#include <QTemporaryDir>
#include <QtTest>

template <typename Suite> int runTests(int argc, char **argv)
{
    QTemporaryDir sandbox;
    if (!sandbox.isValid())
        return 2;
    qputenv("XDG_CONFIG_HOME", sandbox.filePath("config").toUtf8());
    qputenv("XDG_CACHE_HOME", sandbox.filePath("cache").toUtf8());
    qputenv("XDG_DATA_HOME", sandbox.filePath("data").toUtf8());
    RLApplication::prepare();
    RLApplication app(argc, argv);
    const auto error = app.initializationError();
    if (!error.isEmpty()) {
        qCritical() << error;
        return 3;
    }
    Suite test;
    return QTest::qExec(&test, argc, argv);
}
