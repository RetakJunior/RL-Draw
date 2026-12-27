// SPDX-License-Identifier: GPL-3.0-only
#include "../media/DocumentPaper.h"
#include <KisImageBarrierLock.h>
#include <KisMainWindow.h>
#include <KisResourceModel.h>
#include <KisResourceTypes.h>
#include <KisRunnableStrokeJobData.h>
#include <KisRunnableStrokeJobsInterface.h>
#include <KisViewManager.h>
#include <KoColorSpaceRegistry.h>
#include <KoCompositeOpRegistry.h>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDockWidget>
#include <QListWidget>
#include <QSettings>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>
#include <kis_canvas_resource_provider.h>
#include <kis_distance_information.h>
#include <kis_image.h>
#include <kis_node.h>
#include <kis_paint_device.h>
#include <kis_paint_information.h>
#include <kis_painter.h>
#include <kis_paintop.h>
#include <kis_paintop_box.h>
#include <kis_paintop_preset.h>
#include <kis_paintop_settings.h>
#include <kis_slider_spin_box.h>

namespace
{
struct Choice {
    const char *name;
    const char *label = nullptr;
};
struct Family {
    const char *name;
    QList<Choice> brushes;
};
const QList<Family> families = {
    { "Yağlı Boya", { { "Impasto" }, { "Kedi Dili" }, { "Domuz Kılı" } } },
    { "Sulu Boya", { { "Islak Yıkama" }, { "Granül" }, { "Samur" } } },
    { "Eskiz", { { "Graphite", "Grafit" }, { "Charcoal", "Kömür" }, { "Eskiz", "Eskiz Kalemi" } } },
    { "Mürekkep", { { "Çelik Uç", "G-Pen" }, { "Fineliner" }, { "Çini" } } },
    { "Akrilik ve Guaj", { { "Mat Guaj" }, { "Akrilik Düz" } } },
    { "Pastel", { { "Yumuşak Pastel" }, { "Tebeşir Taşı", "Tebeşir" } } },
    { "Karıştırma", { { "Yumuşak Karışım" }, { "Palet Bıçağı", "Spatula" } } },
    { "Silgi", { { "Eraser", "Sert" }, { "Soft Eraser", "Yumuşak" }, { "Detail Eraser", "Detay" } } },
};

// Draw onto a private paint device with the actual paint operation, never on the user's canvas.
QIcon stroke(const KisPaintOpPresetSP &preset)
{
    auto sample = preset->clone().dynamicCast<KisPaintOpPreset>();
    auto cfg = sample->settings();
    const bool eraser = cfg->getBool("EraserMode");
    cfg->setPaintOpSize(qBound(5., cfg->paintOpSize() * .65, 28.));
    const auto *rgb = KoColorSpaceRegistry::instance()->rgb8();
    KisPaintDeviceSP device(new KisPaintDevice(rgb));
    const QRect rect(0, 0, 160, 56);
    if (eraser)
        device->fill(rect, KoColor(QColor(222, 230, 243), rgb));
    KisPainter pen(device);
    pen.setPaintColor(KoColor(QColor(239, 244, 255), rgb));
    pen.setCompositeOpId(eraser ? COMPOSITE_ERASE : COMPOSITE_OVER);
    pen.setPaintOpPreset(sample, { }, { });
    KisDistanceInformation distance;
    KisPaintInformation last(QPointF(13, 36), .15);
    for (int x = 14; x <= 147; ++x) {
        const double t = (x - 13) / 134.;
        KisPaintInformation point(
            QPointF(x, 28 + 9 * std::cos(t * 8.2)), .15 + .85 * std::sin(t * 3.14159265));
        pen.paintLine(last, point, &distance);
        last = point;
    }
    // Krita's default pixel brush buffers dabs until the stroke flush.
    if (cfg->needsAsynchronousUpdates()) {
        bool more;
        do {
            QVector<KisRunnableStrokeJobData *> jobs;
            more = pen.paintOp()->doAsynchronousUpdate(jobs).second;
            pen.runnableStrokeJobsInterface()->addRunnableJobs(jobs);
        } while (more);
    }
    return QIcon(QPixmap::fromImage(device->convertToQImage(nullptr, rect)));
}

class BrushPanel : public QWidget
{
    KisMainWindow *window;
    KisResourceModel presets { ResourceType::PaintOpPresets };
    QComboBox *category = new QComboBox;
    QComboBox *paper = new QComboBox;
    QListWidget *list = new QListWidget;
    QStackedWidget *pages = new QStackedWidget;
    QSettings settings { QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
            + "/media.ini",
        QSettings::IniFormat };
    QHash<QString, QIcon> icons;
    KisSliderSpinBox *water = new KisSliderSpinBox;
    QAction *sliderAction = nullptr;
    QAction *mixing = new QAction(QStringLiteral("Renk Karıştırma"), this);
    QMetaObject::Connection update;

    KisPaintOpPresetSP active() const
    {
        auto *provider = window->viewManager()->canvasResourceProvider();
        return provider && provider->resourceManager() ? provider->currentPreset() : KisPaintOpPresetSP();
    }
    void syncPaper()
    {
        auto image = window->viewManager()->image().toStrongRef();
        paper->setEnabled(bool(image));
        if (!image)
            return;
        KisImageReadOnlyBarrierLock lock(image);
        QSignalBlocker guard(paper);
        paper->setCurrentIndex(int(RL::documentPaper(image)));
    }
    void sync()
    {
        const auto preset = active();
        const bool visible = preset && preset->paintOp().id() == "rlwater";
        mixing->setEnabled(visible || (preset && preset->paintOp().id() == "rloil"));
        if (sliderAction)
            sliderAction->setVisible(visible);
        else
            water->setVisible(visible);
        if (visible) {
            QSignalBlocker guard(water);
            water->setValue(qRound(100 * preset->settings()->getDouble("liquid", .35)));
        }
        int row = -1;
        for (int i = 0; preset && i < list->count(); ++i)
            if (list->item(i)->data(Qt::UserRole).toString() == preset->name())
                row = i;
        list->setCurrentRow(row);
    }
    void selected()
    {
        disconnect(update);
        const auto preset = active();
        if (preset && preset->paintOp().id() == "rlwater")
            update = connect(preset->updateProxy(),
                &KisPaintOpPresetUpdateProxy::sigSettingsChangedUncompressed, this, &BrushPanel::sync);
        sync();
    }
    void populate(int index)
    {
        if (index < 0)
            return;
        settings.setValue("palette", category->itemText(index));
        list->clear();
        if (index >= families.size()) {
            pages->setCurrentIndex(1);
            return;
        }
        pages->setCurrentIndex(0);
        for (const auto &choice : families[index].brushes) {
            const QString name = QStringLiteral("RL ") + QString::fromUtf8(choice.name);
            const auto preset = presets.resourcesForName(name).value(0).dynamicCast<KisPaintOpPreset>();
            if (!preset || !preset->valid())
                continue;
            if (!icons.contains(name))
                icons.insert(name, stroke(preset));
            auto *item = new QListWidgetItem(
                icons[name], QString::fromUtf8(choice.label ? choice.label : choice.name), list);
            item->setData(Qt::UserRole, name);
            item->setToolTip(name);
            item->setSizeHint(QSize(145, 39));
        }
        sync();
    }

public:
    BrushPanel(KisMainWindow *w, QWidget *chooser)
        : window(w)
    {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(2, 2, 2, 2);
        layout->setSpacing(3);
        category->setObjectName("rl_brush_category");
        list->setObjectName("rl_brush_list");
        list->setIconSize(QSize(84, 30));
        list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list->setAlternatingRowColors(true);
        for (const auto &family : families)
            category->addItem(QString::fromUtf8(family.name));
        category->addItem(QStringLiteral("Tümü"));
        layout->addWidget(category);
        paper->setObjectName("rl_paper");
        paper->setAccessibleName(QStringLiteral("Kâğıt ve tuval"));
        paper->setToolTip(QStringLiteral("Belgenin yüzeyi tüm katmanlarda fırça temasını ve emiciliği belirler."));
        for (const auto &name : RL::paperNames())
            paper->addItem(QStringLiteral("Yüzey · ") + name);
        layout->addWidget(paper);
        connect(paper, &QComboBox::currentIndexChanged, this, [this](int index) {
            auto image = window->viewManager()->image().toStrongRef();
            if (!image || !RL::validPaper(index))
                return;
            KisImageBarrierLock lock(image);
            if (int(RL::documentPaper(image)) != index)
                image->addAnnotation(new KisAnnotation(
                    RL::paperKey, QStringLiteral("RL Draw"), QByteArray(1, char(index))));
        });
        connect(w->viewManager(), &KisViewManager::viewChanged, this, &BrushPanel::syncPaper);
        syncPaper();
        mixing->setObjectName("rl_mixing");
        mixing->setCheckable(true);
        mixing->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+M")));
        mixing->setAutoRepeat(false);
        w->addAction(mixing);
        auto *toggle = new QToolButton;
        toggle->setDefaultAction(mixing);
        toggle->setToolButtonStyle(Qt::ToolButtonTextOnly);
        const auto label = [this](bool on) {
            mixing->setText(on ? QStringLiteral("Renk Karıştırma ✓") : QStringLiteral("Renk Karıştırma ×"));
            mixing->setToolTip(mixing->text() + QStringLiteral(" (Ctrl+Shift+M)"));
        };
        mixing->setChecked(settings.value("mixing", true).toBool());
        label(mixing->isChecked());
        connect(mixing, &QAction::toggled, this, [this, label](bool on) {
            label(on);
            settings.setValue("mixing", on);
            settings.sync();
            for (auto *peer : QApplication::topLevelWidgets())
                for (auto *action : peer->findChildren<QAction *>("rl_mixing"))
                    if (action != mixing && action->isChecked() != on)
                        action->setChecked(on);
        });
        water->setObjectName("rl_water");
        water->setRange(0, 100);
        water->setPrefix(QStringLiteral("Su miktarı  "));
        water->setSuffix("%");
        water->setToolTip(QStringLiteral("Az su kuru iz bırakır. Bol su kâğıda yayılır ve aşağı süzülür."));
        water->setBlockUpdateSignalOnDrag(false);
        water->setMinimumWidth(138);
        if (auto *bar = w->findChild<QToolBar *>("BrushesAndStuff")) {
            QAction *before = nullptr;
            for (auto *a : bar->actions())
                if (a->objectName() == "brushslider1")
                    before = a;
            bar->insertWidget(before, toggle);
            sliderAction = bar->insertWidget(before ? before : bar->actions().value(0), water);
        } else {
            layout->addWidget(toggle);
            layout->addWidget(water);
        }
        pages->addWidget(list);
        pages->addWidget(chooser);
        layout->addWidget(pages);
        category->setCurrentIndex(
            qMax(0, category->findText(settings.value("palette", QStringLiteral("Mürekkep")).toString())));
        connect(category, &QComboBox::currentIndexChanged, this, &BrushPanel::populate);
        const auto choose = [this](QListWidgetItem *item) {
            auto brush = presets.resourcesForName(item->data(Qt::UserRole).toString()).value(0);
            if (brush)
                window->viewManager()->paintOpBox()->resourceSelected(brush);
        };
        connect(list, &QListWidget::itemClicked, this, choose);
        connect(list, &QListWidget::itemActivated, this, choose);
        connect(water, &QSpinBox::valueChanged, this, [this](int value) {
            const auto preset = active();
            if (preset && preset->paintOp().id() == "rlwater")
                preset->settings()->setProperty("liquid", value / 100.);
        });
        connect(w->viewManager()->canvasResourceProvider(),
            &KisCanvasResourceProvider::sigPaintOpPresetChanged, this, &BrushPanel::selected);
        populate(category->currentIndex());
        selected();
    }
};
}

void installBrushPanel(KisMainWindow *window)
{
    auto *dock = window->findChild<QDockWidget *>("PresetDocker");
    if (!dock || !dock->widget() || dock->findChild<QComboBox *>("rl_brush_category"))
        return;
    auto *chooser = dock->widget();
    dock->setWidget(nullptr);
    dock->setWidget(new BrushPanel(window, chooser));
}
