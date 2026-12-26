// SPDX-License-Identifier: GPL-3.0-only
#include "RLMainWindow.h"
#include "RLCanvasWidget.h"
#include "bridge/RLCanvasController.h"
#include <QButtonGroup>
#include <QCloseEvent>
#include <QColorDialog>
#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QShortcut>
#include <QSlider>
#include <QSpinBox>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace
{
QString readText(const QString &name)
{
    QFile file(QStringLiteral(":/licenses/") + name);
    if (!file.open(QIODevice::ReadOnly))
        return { };
    return QString::fromUtf8(file.readAll());
}
}

RLMainWindow::RLMainWindow()
    : canvas(new RLCanvasController({ 2048, 2048 }, this))
{
    setWindowTitle(QStringLiteral("RL Draw"));
    resize(1200, 820);
    setMinimumSize(860, 480);
    setStyleSheet(QStringLiteral(R"(
        QWidget { background: #26292f; color: #e4e6ec; font-size: 13px; }
        QLabel#brand { font-size: 17px; font-weight: 700; color: #fafaff; }
        QLabel#meta { color: #b7bcc9; font-size: 12px; }
        QPushButton, QSpinBox { background: #343841; border: 1px solid #41454f;
            border-radius: 6px; padding: 6px 10px; min-height: 17px; }
        QPushButton:hover { background: #444957; }
        QPushButton:checked, QPushButton:pressed { background: #c3b8fd; color: #201c30; }
        QPushButton:disabled { color: #818694; background: #2b2e35; }
        QSlider::groove:horizontal { height: 4px; background: #515563; border-radius: 2px; }
        QSlider::sub-page:horizontal { background: #bfb3ff; }
        QSlider::handle:horizontal { width: 12px; margin: -4px 0; border-radius: 6px; background: #dfd9ff; }
        QTextBrowser { background: #1b1d22; border: 0; padding: 12px; }
    )"));
    auto *root = new QWidget(this);
    setCentralWidget(root);
    auto *stack = new QVBoxLayout(root);
    stack->setContentsMargins(0, 0, 0, 0);
    stack->setSpacing(0);
    auto *bar = new QHBoxLayout;
    bar->setContentsMargins(16, 12, 16, 12);
    bar->setSpacing(8);
    stack->addLayout(bar);
    auto *brand = new QLabel(QStringLiteral("RL Draw"));
    brand->setObjectName(QStringLiteral("brand"));
    bar->addWidget(brand);
    bar->addSpacing(16);
    const auto button = [bar](const QString &text) {
        auto *b = new QPushButton(text);
        b->setFocusPolicy(Qt::NoFocus);
        bar->addWidget(b);
        return b;
    };
    auto *brush = button(QStringLiteral("Fırça"));
    auto *eraser = button(QStringLiteral("Silgi"));
    auto *tools = new QButtonGroup(this);
    for (auto *b : { brush, eraser }) {
        b->setCheckable(true);
        tools->addButton(b);
    }
    brush->setChecked(true);
    // Invoke commands immediately, including repeated keys during long undo sequences.
    const auto bindKey = [this](QPushButton *button, const QKeySequence &key) {
        auto *shortcut = new QShortcut(key, this);
        connect(shortcut, &QShortcut::activated, button, &QPushButton::click);
        button->setToolTip(key.toString(QKeySequence::NativeText));
    };
    bindKey(brush, QKeySequence(Qt::Key_B));
    bindKey(eraser, QKeySequence(Qt::Key_E));
    connect(eraser, &QPushButton::toggled, canvas, &RLCanvasController::setEraser);
    bar->addSpacing(12);
    bar->addWidget(new QLabel(QStringLiteral("Boyut")));
    auto *slider = new QSlider(Qt::Horizontal);
    slider->setRange(1, 256);
    slider->setMaximumWidth(132);
    slider->setMinimumWidth(48);
    auto *width = new QSpinBox;
    width->setRange(1, 256);
    width->setSuffix(QStringLiteral(" px"));
    width->setButtonSymbols(QAbstractSpinBox::NoButtons);
    connect(slider, &QSlider::valueChanged, width, &QSpinBox::setValue);
    connect(width, &QSpinBox::valueChanged, slider, &QSlider::setValue);
    connect(width, &QSpinBox::valueChanged, canvas, &RLCanvasController::setDiameter);
    width->setValue(canvas->diameter());
    bar->addWidget(slider);
    bar->addWidget(width);
    auto *color = button(QStringLiteral("Renk"));
    const auto swatch = [this, color] {
        QPixmap chip(16, 16);
        chip.fill(canvas->color());
        color->setIcon(QIcon(chip));
    };
    swatch();
    connect(color, &QPushButton::clicked, this, [this, swatch, brush] {
        const auto c = QColorDialog::getColor(
            canvas->color(), this, QStringLiteral("Renk seç"), QColorDialog::DontUseNativeDialog);
        if (c.isValid()) {
            canvas->setColor(c);
            brush->click();
            swatch();
        }
    });
    bar->addStretch();
    auto *undo = button(QStringLiteral("Geri al"));
    auto *redo = button(QStringLiteral("Yinele"));
    bindKey(undo, QKeySequence(QStringLiteral("Ctrl+Z")));
    bindKey(redo, QKeySequence(QStringLiteral("Ctrl+Shift+Z")));
    connect(undo, &QPushButton::clicked, canvas, &RLCanvasController::undo);
    connect(redo, &QPushButton::clicked, canvas, &RLCanvasController::redo);
    const auto sync = [this, undo, redo] {
        undo->setEnabled(canvas->canUndo());
        redo->setEnabled(canvas->canRedo());
    };
    connect(canvas, &RLCanvasController::historyChanged, this, sync);
    sync();
    connect(button(QStringLiteral("Hakkında")), &QPushButton::clicked, this, &RLMainWindow::about);

    auto *view = new RLCanvasWidget(*canvas);
    stack->addWidget(view, 1);
    auto *line = new QHBoxLayout;
    line->setContentsMargins(16, 6, 16, 6);
    auto *dimensions = new QLabel(QStringLiteral("2048 × 2048 px     •     sRGB 8 bit"));
    auto *zoom = new QLabel;
    auto *pressure = new QLabel(QStringLiteral("Basınç  %0"));
    auto *fit = new QPushButton(QStringLiteral("Sığdır"));
    fit->setFocusPolicy(Qt::NoFocus);
    for (auto *label : { dimensions, zoom, pressure })
        label->setObjectName(QStringLiteral("meta"));
    line->addWidget(dimensions);
    line->addStretch();
    line->addWidget(pressure);
    line->addSpacing(24);
    line->addWidget(zoom);
    line->addSpacing(8);
    line->addWidget(fit);
    stack->addLayout(line);
    connect(fit, &QPushButton::clicked, view, &RLCanvasWidget::fit);
    connect(view, &RLCanvasWidget::zoomChanged, zoom,
        [zoom](qreal z) { zoom->setText(QStringLiteral("%%1").arg(z * 100, 0, 'f', 1)); });
    connect(view, &RLCanvasWidget::pressureChanged, pressure,
        [pressure](qreal p) { pressure->setText(QStringLiteral("Basınç  %%1").arg(qRound(p * 100))); });
    connect(
        view, &RLCanvasWidget::graphicsError, this,
        [this] {
            QMessageBox::critical(this, windowTitle(), QStringLiteral("OpenGL tuvali başlatılamadı."));
            close();
        },
        Qt::QueuedConnection);
    connect(width, &QSpinBox::editingFinished, view, [view] { view->setFocus(); });
    slider->setFocusPolicy(Qt::NoFocus);
    view->setFocus();
}

void RLMainWindow::about()
{
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("RL Draw hakkında"));
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->addWidget(new QLabel(QStringLiteral("RL Draw  0.1.0")));
    auto *licenses = new QPushButton(QStringLiteral("Açık Kaynak Lisansları"));
    layout->addWidget(licenses);
    connect(licenses, &QPushButton::clicked, &dialog, [&dialog] {
        QDialog viewer(&dialog);
        viewer.setWindowTitle(QStringLiteral("Açık Kaynak Lisansları"));
        viewer.resize(720, 540);
        auto *text = new QTextBrowser;
        text->setPlainText(readText(QStringLiteral("notices.txt")));
        (new QVBoxLayout(&viewer))->addWidget(text);
        viewer.exec();
    });
    dialog.exec();
}

void RLMainWindow::closeEvent(QCloseEvent *event)
{
    canvas->endStroke();
    if (canvas->modified()) {
        QMessageBox box(QMessageBox::Warning, windowTitle(),
            QStringLiteral("Bu sürümde kaydetme özelliği yok. Pencereyi kapatırsanız çiziminiz silinecek."),
            QMessageBox::NoButton, this);
        auto *stay = box.addButton(QStringLiteral("Çizime dön"), QMessageBox::RejectRole);
        auto *discard = box.addButton(QStringLiteral("Kaydetmeden kapat"), QMessageBox::DestructiveRole);
        box.setDefaultButton(stay);
        box.exec();
        if (box.clickedButton() != discard) {
            event->ignore();
            return;
        }
    }
    event->accept();
}
