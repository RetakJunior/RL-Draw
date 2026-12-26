// SPDX-License-Identifier: GPL-3.0-only
#include "TestApp.h"

class BrushTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void sizeAndPressure()
    {
        RLCanvasController c({ 128, 64 });
        c.setDiameter(-1);
        QCOMPARE(c.diameter(), 1);
        c.setDiameter(300);
        QCOMPARE(c.diameter(), 256);
        c.setDiameter(40);
        c.beginStroke({ { 32, 32 }, .25 });
        c.endStroke();
        c.beginStroke({ { 96, 32 }, 1 });
        c.endStroke();
        const auto pixels = c.layerPixels({ 0, 0, 128, 64 });
        QVERIFY(pixels.pixelColor(32, 32).alpha() > 0);
        QCOMPARE(pixels.pixelColor(32, 43).alpha(), 0);
        QCOMPARE(pixels.pixelColor(96, 43).alpha(), 255);
    }
    void erase()
    {
        RLCanvasController c({ 64, 64 });
        for (bool penEnd : { true, false }) {
            c.setEraser(false);
            c.beginStroke({ { 32, 32 } });
            c.endStroke();
            QCOMPARE(c.layerPixels({ 32, 32, 1, 1 }).pixelColor(0, 0).alpha(), 255);
            c.setEraser(!penEnd);
            c.beginStroke({ { 32, 32 } }, penEnd);
            c.endStroke();
            QCOMPARE(c.layerPixels({ 32, 32, 1, 1 }).pixelColor(0, 0).alpha(), 0);
        }
    }
};
int main(int argc, char **argv)
{
    return runTests<BrushTest>(argc, argv);
}
#include "test_brush.moc"
