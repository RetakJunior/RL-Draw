// SPDX-License-Identifier: GPL-3.0-only
#include "TestApp.h"

class CanvasTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void pixelsAndProjection()
    {
        RLCanvasController c({ 160, 120 });
        const QRect area(0, 0, 160, 120);
        QCOMPARE(c.layerPixels(area).pixelColor(40, 60).alpha(), 0);
        QCOMPARE(c.projection(area).pixelColor(40, 60), QColor(Qt::white));
        c.setColor(Qt::red);
        QSignalSpy updates(&c, &RLCanvasController::updated);
        c.beginStroke({ { 20, 60 } });
        c.appendStroke({ { 140, 60 } });
        QTRY_VERIFY(!updates.isEmpty());
        QCOMPARE(c.projection(area).pixelColor(80, 60), QColor(Qt::red));
        c.endStroke();
        const auto pixels = c.layerPixels(area);
        for (int x = 20; x <= 140; ++x)
            QCOMPARE(pixels.pixelColor(x, 60).alpha(), 255);
        QCOMPARE(pixels.pixelColor(40, 10).alpha(), 0);
    }
    void colorFidelity()
    {
        RLCanvasController c({ 128, 128 });
        const QRect center(64, 64, 1, 1);
        for (const auto &color :
            { QColor(Qt::blue), QColor(Qt::green), QColor(223, 107, 78), QColor(56, 87, 164) }) {
            c.setColor(color);
            c.beginStroke({ { 64, 64 } });
            c.endStroke();
            QCOMPARE(c.layerPixels(center).pixelColor(0, 0), color);
            QCOMPARE(c.projection(center).pixelColor(0, 0), color);
        }
    }
    void edges()
    {
        RLCanvasController c({ 64, 64 });
        c.beginStroke({ { -30, 2 } });
        QVERIFY(!c.drawing());
        c.beginStroke({ { 2, 2 } });
        c.appendStroke({ { 200, 200 } });
        c.endStroke();
        const auto pixels = c.layerPixels({ -50, -50, 220, 220 });
        QCOMPARE(pixels.size(), QSize(64, 64));
        QCOMPARE(pixels.pixelColor(0, 0).alpha(), 255);
        QCOMPARE(pixels.pixelColor(63, 63).alpha(), 255);
    }
};
int main(int argc, char **argv)
{
    return runTests<CanvasTest>(argc, argv);
}
#include "test_canvas.moc"
