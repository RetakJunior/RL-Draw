// SPDX-License-Identifier: GPL-3.0-only
#include "TestApp.h"
#include "ui/RLCanvasWidget.h"
#include "ui/RLMainWindow.h"
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QWheelEvent>
#include <xcb/xcb.h>

class ApplicationTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void identity()
    {
        QCOMPARE(qApp->applicationDisplayName(), QStringLiteral("RL Draw"));
        QCOMPARE(qApp->desktopFileName(), QStringLiteral("org.rldraw.RLDraw"));
        for (auto location : { QStandardPaths::AppDataLocation, QStandardPaths::AppConfigLocation,
                 QStandardPaths::CacheLocation })
            QVERIFY(QStandardPaths::writableLocation(location).endsWith(QStringLiteral("/rldraw")));
        QFile notices(QStringLiteral(":/licenses/notices.txt"));
        QVERIFY(notices.open(QIODevice::ReadOnly));
        const auto text = notices.readAll();
        QVERIFY(text.contains("GNU GENERAL PUBLIC LICENSE") && text.contains("Krita"));
        RLMainWindow window;
        QCOMPARE(window.windowTitle(), QStringLiteral("RL Draw"));
        for (auto *b : window.findChildren<QPushButton *>())
            QVERIFY(!b->text().contains(QStringLiteral("Krita"), Qt::CaseInsensitive));
        auto *canvas = window.findChild<RLCanvasController *>();
        QVERIFY(canvas);
        auto *spin = window.findChild<QSpinBox *>();
        QVERIFY(spin);
        spin->setValue(42);
        QCOMPARE(canvas->diameter(), 42);
    }
    void coordinates()
    {
        RLCanvasController c({ 512, 512 });
        RLCanvasWidget view(c);
        view.resize(768, 576);
        view.fit();
        QCOMPARE(view.imagePosition({ 384, 288 }), QPointF(256, 256));
        QCOMPARE(view.imagePosition({ 128, 32 }), QPointF(0, 0));
        QTest::mousePress(&view, Qt::LeftButton, Qt::NoModifier, { 384, 288 });
        QTest::mouseRelease(&view, Qt::LeftButton, Qt::NoModifier, { 400, 288 });
        QVERIFY(c.canUndo());
        QVERIFY(c.layerPixels({ 256, 256, 1, 1 }).pixelColor(0, 0).alpha() > 0);
    }
    void zoomAndPan()
    {
        RLCanvasController c({ 512, 512 });
        RLCanvasWidget view(c);
        view.resize(768, 576);
        view.fit();
        const QPointF anchor(310, 250);
        const auto before = view.imagePosition(anchor);
        QWheelEvent wheel(
            anchor, anchor, { }, { 0, 120 }, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(&view, &wheel);
        QVERIFY(view.zoom() > 1);
        QVERIFY(QLineF(view.imagePosition(anchor), before).length() < .0001);
        QTest::keyPress(&view, Qt::Key_Space);
        QTest::mousePress(&view, Qt::LeftButton, Qt::NoModifier, anchor.toPoint());
        QMouseEvent move(QEvent::MouseMove, anchor + QPointF(10, 10), anchor + QPointF(10, 10), Qt::NoButton,
            Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&view, &move);
        QTest::mouseRelease(&view, Qt::LeftButton, Qt::NoModifier, { 320, 260 });
        QTest::keyRelease(&view, Qt::Key_Space);
        QVERIFY(QLineF(view.imagePosition({ 320, 260 }), before).length() < .0001);
        QVERIFY(!c.modified());
    }
    void closeWarning()
    {
        RLMainWindow window;
        auto *canvas = window.findChild<RLCanvasController *>();
        QVERIFY(canvas);
        canvas->beginStroke({ { 50, 50 } });
        canvas->endStroke();
        QTimer::singleShot(0, &window, [&window] {
            if (auto *dialog = window.findChild<QMessageBox *>())
                dialog->reject();
        });
        QCloseEvent close;
        QApplication::sendEvent(&window, &close);
        QVERIFY(!close.isAccepted());
        QVERIFY(canvas->modified());
        canvas->undo();
        QApplication::sendEvent(&window, &close);
        QVERIFY(close.isAccepted());
    }
    void penEvents()
    {
        RLCanvasController c({ 128, 128 });
        RLCanvasWidget view(c);
        view.resize(192, 192);
        view.fit();
        c.setDiameter(32);
        const QPointingDevice pen(QStringLiteral("Test pen"), 82, QInputDevice::DeviceType::Stylus,
            QPointingDevice::PointerType::Pen,
            QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 1);
        auto send = [&](QEvent::Type type, QPointF point, qreal pressure) {
            QTabletEvent event(type, &pen, point, point, pressure, 12, 6, 0, 0, 0, Qt::NoModifier,
                type == QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton,
                type == QEvent::TabletRelease ? Qt::NoButton : Qt::LeftButton);
            QApplication::sendEvent(&view, &event);
            QVERIFY(event.isAccepted());
        };
        send(QEvent::TabletPress, { 64, 96 }, .25);
        send(QEvent::TabletMove, { 128, 96 }, 1);
        send(QEvent::TabletRelease, { 128, 96 }, 0);
        QVERIFY(!c.drawing());
        QVERIFY(c.canUndo());
        const auto pixels = c.layerPixels({ 0, 0, 128, 128 });
        QCOMPARE(pixels.pixelColor(32, 74).alpha(), 0);
        QCOMPARE(pixels.pixelColor(96, 74).alpha(), 255);
        c.undo();
        QVERIFY(!c.canUndo());
    }
    void liveView()
    {
        if (QGuiApplication::platformName() == QStringLiteral("offscreen"))
            QSKIP("Run rl_application on a real desktop to verify OpenGL.");
        RLMainWindow window;
        window.show();
        RLApplication::applyWindowIdentity(&window);
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(QTest::qWaitForWindowActive(&window));
#if QT_CONFIG(xcb)
        if (QGuiApplication::platformName() == QStringLiteral("xcb")) {
            auto *native = qApp->nativeInterface<QNativeInterface::QX11Application>();
            QVERIFY(native);
            auto *conn = native->connection();
            const auto cookie
                = xcb_get_property(conn, false, window.winId(), XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 0, 128);
            auto *reply = xcb_get_property_reply(conn, cookie, nullptr);
            QVERIFY(reply);
            const QByteArray actual(static_cast<const char *>(xcb_get_property_value(reply)),
                xcb_get_property_value_length(reply));
            free(reply);
            const QByteArray id("org.rldraw.RLDraw");
            QCOMPARE(actual, id + '\0' + id + '\0');
        }
#endif
        auto *view = window.findChild<RLCanvasWidget *>();
        auto *canvas = window.findChild<RLCanvasController *>();
        QVERIFY(view && canvas && view->isValid());
        const QPoint center(view->width() / 2, view->height() / 2);
        auto pixel = [view] {
            const QImage frame = view->grabFramebuffer();
            return frame.pixelColor(frame.width() / 2, frame.height() / 2);
        };
        QTRY_VERIFY(pixel().lightness() > 245);
        QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, center);
        QTRY_VERIFY(canvas->canUndo());
        QTRY_VERIFY(pixel().lightness() < 100);
        QTest::keyClick(view, Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(canvas->canRedo());
        QTRY_VERIFY(pixel().lightness() > 245);
        QTest::keyClick(view, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(canvas->canUndo());
        QTRY_VERIFY(pixel().lightness() < 100);
        QTest::keyClick(view, Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(canvas->canRedo());
        QTRY_VERIFY(pixel().lightness() > 245);
        QTest::keyClick(view, Qt::Key_E);
        QTRY_VERIFY(canvas->eraser());
        QTest::keyClick(view, Qt::Key_B);
        QTRY_VERIFY(!canvas->eraser());
        if (qEnvironmentVariableIsSet("RL_TEST_CAPTURE"))
            QVERIFY(window.grab().save(qEnvironmentVariable("RL_TEST_CAPTURE")));
        window.close();
    }
};
int main(int argc, char **argv)
{
    return runTests<ApplicationTest>(argc, argv);
}
#include "test_application.moc"
