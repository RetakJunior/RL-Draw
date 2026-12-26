// SPDX-License-Identifier: GPL-3.0-only
#include "TestApp.h"

class HistoryTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void roundTrip()
    {
        RLCanvasController c({ 100, 100 });
        const auto pixels = [&] { return c.layerPixels({ 0, 0, 100, 100 }); };
        const QImage before = pixels();
        c.beginStroke({ { 10, 10 } });
        for (int x = 11; x < 90; ++x)
            c.appendStroke({ { double(x), double(x) } });
        c.endStroke();
        const QImage after = pixels();
        QVERIFY(before != after);
        QVERIFY(c.modified());
        c.undo();
        QCOMPARE(pixels(), before);
        QVERIFY(!c.modified() && c.canRedo() && !c.canUndo());
        c.redo();
        QCOMPARE(pixels(), after);
        c.undo();
        c.beginStroke({ { 30, 70 } });
        c.endStroke();
        QVERIFY(!c.canRedo());
    }
    void cancellation()
    {
        RLCanvasController c({ 64, 64 });
        c.beginStroke({ { 32, 32 } });
        c.cancelStroke();
        QCOMPARE(c.layerPixels({ 32, 32, 1, 1 }).pixelColor(0, 0).alpha(), 0);
        QVERIFY(!c.canUndo());
        c.beginStroke({ { 32, 32 }, 0 });
        c.endStroke();
        QVERIFY(!c.modified());
    }
};
int main(int argc, char **argv)
{
    return runTests<HistoryTest>(argc, argv);
}
#include "test_history.moc"
