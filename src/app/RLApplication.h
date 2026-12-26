// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QApplication>

class RLApplication final : public QApplication
{
public:
    static void prepare();
    RLApplication(int &argc, char **argv);
    static void applyWindowIdentity(QWidget *window);
    static QString initializationError();
};
