// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QMainWindow>
class RLCanvasController;

class RLMainWindow final : public QMainWindow
{
    Q_OBJECT
public:
    RLMainWindow();

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void about();
    RLCanvasController *canvas;
};
