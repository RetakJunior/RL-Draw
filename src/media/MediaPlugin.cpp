// SPDX-License-Identifier: GPL-3.0-only
#include "Surface.h"
#include <KisDocument.h>
#include <KisInterstrokeData.h>
#include <KisInterstrokeDataFactory.h>
#include <KisOptimizedBrushOutline.h>
#include <KisPart.h>
#include <KisTransactionWrapperFactory.h>
#include <KisView.h>
#include <KoColorSpaceRegistry.h>
#include <KoCompositeOpRegistry.h>
#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QTimer>
#include <QtConcurrent/QtConcurrentMap>
#include <cmath>
#include <kis_annotation.h>
#include <kis_group_layer.h>
#include <kis_image.h>
#include <kis_lod_transform.h>
#include <kis_node.h>
#include <kis_paint_device.h>
#include <kis_paint_information.h>
#include <kis_painter.h>
#include <kis_paintop.h>
#include <kis_paintop_option.h>
#include <kis_paintop_registry.h>
#include <kis_paintop_settings_widget.h>
#include <kis_simple_paintop_factory.h>
#include <kis_spacing_information.h>
#include <kis_transaction.h>
#include <kpluginfactory.h>
#include <kundo2command.h>
#include <memory>
#include <vector>

namespace RL
{
namespace
{
    constexpr int N = Tile::side;
    QString keyFor(KisNodeSP node)
    {
        return "rldraw-paint-" + node->uuid().toString(QUuid::WithoutBraces);
    }

    bool native8(const KisPaintDeviceSP &device)
    {
        return device->colorSpace()->id() == "RGBA" && device->pixelSize() == 4;
    }
    QImage readPixels(KisPaintDeviceSP device, QRect rect)
    {
        if (!native8(device))
            return device->convertToQImage(nullptr, rect).convertToFormat(QImage::Format_ARGB32);
        QImage result(rect.size(), QImage::Format_ARGB32);
        device->readBytes(result.bits(), rect);
        return result;
    }

    // A drying update is part of the preceding stroke, not a separate undo step.
    // A no-op wrapper prevents a nested tile transaction from clearing wet paint.
    struct KeepSurface final : KisTransactionWrapperFactory {
        KUndo2Command *createBeginTransactionCommand(KisPaintDeviceSP) override { return nullptr; }
        KUndo2Command *createEndTransactionCommand() override { return nullptr; }
    };

    struct History {
        KisNodeWSP node;
        Surface after;
        std::vector<std::unique_ptr<KUndo2Command>> frames;
    };
    struct State final : KisInterstrokeData {
        explicit State(KisPaintDeviceSP dev)
            : KisInterstrokeData(dev)
            , device(dev)
        {
        }
        KisPaintDeviceWSP device;
        KisNodeWSP layer;
        Surface surface, before;
        std::weak_ptr<History> current, prior;
        void beginTransaction() override
        {
            prior = current;
            current.reset();
            surface.snapshot();
            before = surface;
        }
        KUndo2Command *endTransaction() override;
        void publish()
        {
            auto node = layer.toStrongRef();
            auto image = node ? node->image().toStrongRef() : KisImageSP();
            if (!image || node->isAnimated())
                return;
            const auto key = keyFor(node);
            if (surface.tiles.isEmpty())
                image->removeAnnotation(key);
            else
                image->addAnnotation(new KisAnnotation(key, "RL Draw", surface.pack()));
        }
    };

    void schedule(KisPaintDeviceWSP device, std::shared_ptr<History> pending);
    struct Stroke final : KUndo2Command {
        State *state;
        Surface before;
        std::weak_ptr<History> prior;
        std::shared_ptr<History> history = std::make_shared<History>();
        explicit Stroke(State *s)
            : state(s)
            , before(std::move(s->before))
            , prior(s->prior)
        {
            state->surface.snapshot();
            history->node = state->layer;
            history->after = state->surface;
        }
        void redo() override
        {
            for (auto &frame : history->frames)
                frame->redo();
            state->surface = history->after;
            state->current = history;
            state->publish();
            if (!state->surface.active.isEmpty())
                schedule(state->device, history);
        }
        void undo() override
        {
            for (auto it = history->frames.rbegin(); it != history->frames.rend(); ++it)
                (*it)->undo();
            state->surface = before;
            state->current = prior;
            state->publish();
        }
    };

    KUndo2Command *State::endTransaction()
    {
        return new Stroke(this);
    }
    struct Factory final : KisInterstrokeDataFactory {
        bool isCompatible(KisInterstrokeData *data) override { return dynamic_cast<State *>(data); }
        KisInterstrokeData *create(KisPaintDeviceSP device) override { return new State(device); }
    };

    void tick(State &state, History &history, KisPaintDeviceSP device, QRect bounds)
    {
        auto &s = state.surface;
        QSet<QPoint> keys = s.active;
        for (const auto &k : s.active) {
            const auto tile = s.tiles.value(k);
            if (!tile)
                continue;
            for (int j = 0; j < N; ++j) {
                if (tile->cells[j].mobility)
                    keys.insert(k + QPoint(0, -N));
                if (tile->cells[(N - 1) * N + j].mobility)
                    keys.insert(k + QPoint(0, N));
                if (tile->cells[j * N].mobility)
                    keys.insert(k + QPoint(-N, 0));
                if (tile->cells[j * N + N - 1].mobility)
                    keys.insert(k + QPoint(N, 0));
            }
        }
        QVector<Frame> jobs;
        jobs.reserve(keys.size());
        for (const auto &k : keys) {
            const QRect tile(k, QSize(N, N));
            if (tile.intersects(bounds))
                jobs.append(Frame {
                    k, readPixels(device, tile.adjusted(-1, -1, 1, 1)), { }, { }, false, false, false });
        }
        const auto simulate = [&](Frame &job) { evolve(job, s.tiles, bounds); };
        if (jobs.size() >= 12)
            QtConcurrent::blockingMap(jobs, simulate);
        else
            for (auto &job : jobs)
                simulate(job);

        s.active.clear();
        QVector<QRect> dirty;
        std::unique_ptr<KisTransaction> transaction;
        for (auto &job : jobs) {
            if (job.wet)
                s.active.insert(job.origin);
            if (job.wet || job.relief)
                s.tiles.insert(job.origin, job.next);
            else
                s.tiles.remove(job.origin);
            if (!job.changed)
                continue;
            if (!transaction)
                transaction = std::make_unique<KisTransaction>(device, nullptr, -1, new KeepSurface);
            const QRect rect(job.origin, QSize(N, N));
            device->writeBytes(job.result.constBits(), rect);
            dirty.append(rect);
        }
        if (transaction) {
            history.frames.emplace_back(transaction->endAndTake());
            history.frames.back()->redo();
            device->setDirty(dirty);
        }
        history.after = s;
        state.publish();
    }

    void schedule(KisPaintDeviceWSP device, std::shared_ptr<History> pending)
    {
        QTimer::singleShot(125, qApp, [device, pending] {
            auto history = pending;
            auto dev = device.toStrongRef();
            if (!dev || !history || QCoreApplication::closingDown())
                return;
            auto node = history->node.toStrongRef();
            auto image = node ? node->image().toStrongRef() : KisImageSP();
            if (!image)
                return;
            if (!image->tryBarrierLock()) {
                schedule(device, pending);
                return;
            }
            auto state = dev->interstrokeData().dynamicCast<State>();
            if (state && state->current.lock() == history && state->isStillCompatible() && node->isEditable()
                && node->paintDevice() == dev && !node->isAnimated()) {
                tick(*state, *history, dev, image->bounds());
                if (!state->surface.active.isEmpty())
                    schedule(device, pending);
            }
            image->unlock();
        });
    }

    void resume(KisImageSP image, KisNodeSP node)
    {
        for (auto child = node->firstChild(); child; child = child->nextSibling())
            resume(image, child);
        auto data = image->annotation(keyFor(node));
        if (!data || node->isAnimated())
            return;
        auto dev = node->paintDevice();
        if (!dev || dev->interstrokeData() || !native8(dev))
            return;
        auto state = QSharedPointer<State>::create(dev);
        if (!state->surface.restore(data->annotation(), image->bounds()))
            return;
        state->layer = node;
        std::unique_ptr<KUndo2Command> attach(dev->createChangeInterstrokeDataCommand(state));
        attach->redo();
        if (!state->surface.active.isEmpty()) {
            auto history = std::make_shared<History>();
            history->node = node;
            state->current = history;
            schedule(dev, history);
        }
    }
    void resumeImage(KisImageWSP weak)
    {
        auto image = weak.toStrongRef();
        if (!image || image->beginAnnotations() == image->endAnnotations())
            return;
        if (!image->tryBarrierLock()) {
            QTimer::singleShot(100, qApp, [weak] { resumeImage(weak); });
            return;
        }
        resume(image, image->rootLayer());
        image->unlock();
    }

    void watchDocuments()
    {
        if (!KisPart::exists()) {
            if (!QCoreApplication::closingDown())
                QTimer::singleShot(100, qApp, watchDocuments);
            return;
        }
        auto *part = KisPart::instance();
        QObject::connect(part, &KisPart::sigViewAdded, part,
            [](KisView *view) { QTimer::singleShot(0, view, [view] { resumeImage(view->image()); }); });
        for (auto doc : part->documents())
            if (doc)
                resumeImage(doc->image());
    }

    struct Parameter {
        const char *key;
        const char *label;
        double value;
    };
    constexpr Parameter controls[] = { { "diameter", "Boyut (px)", 40 }, { "aspect", "Uç oranı", .65 },
        { "load", "Pigment yükü", .85 }, { "liquid", "Su / yağ", .35 }, { "drag", "Boya toplama", .55 },
        { "thickness", "Kalınlık", .5 }, { "viscosity", "Kıvam", .7 }, { "stiffness", "Kıl sertliği", .55 },
        { "grain", "Kâğıt dokusu", .35 }, { "drying", "Kuruma hızı", .45 }, { "edge", "Kenar sertliği", .5 },
        { "flow", "Akış", .6 }, { "angle", "Açı (°)", 0 }, { "OpacityValue", "Matlık", 1 } };
    struct Controls final : KisPaintOpOption {
        QList<QDoubleSpinBox *> inputs;
        QComboBox *shape = new QComboBox;
        explicit Controls(bool water)
            : KisPaintOpOption(QStringLiteral("Boya fiziği"), GENERAL, true)
        {
            auto *page = new QWidget;
            auto *form = new QFormLayout(page);
            shape->addItems({ "Yuvarlak", "Düz", "Yelpaze", "Spatula", "Kuru" });
            form->addRow("Uç tipi", shape);
            connect(shape, &QComboBox::currentIndexChanged, this, [this] { emitSettingChanged(); });
            for (const auto &p : controls) {
                auto *input = new QDoubleSpinBox;
                const auto key = QString::fromLatin1(p.key);
                if (key == "diameter")
                    input->setRange(1, 600);
                else if (key == "angle")
                    input->setRange(-180, 180);
                else
                    input->setRange(key == "aspect" ? .06 : 0, 1);
                input->setSingleStep(input->maximum() > 1 ? 1 : .05);
                input->setValue(p.value);
                form->addRow(
                    QString::fromUtf8(key == "liquid" ? (water ? "Su miktarı" : "Yağ miktarı") : p.label),
                    input);
                if (water && key == "thickness")
                    form->setRowVisible(input, false);
                inputs.append(input);
                connect(input, &QDoubleSpinBox::valueChanged, this, [this] { emitSettingChanged(); });
            }
            setConfigurationPage(page);
        }
        bool isCheckable() const override { return false; }
        void writeOptionSetting(KisPropertiesConfigurationSP cfg) const override
        {
            cfg->setProperty("shape", shape->currentIndex());
            for (int i = 0; i < inputs.size(); ++i)
                cfg->setProperty(controls[i].key, inputs[i]->value());
        }
        void readOptionSetting(const KisPropertiesConfigurationSP cfg) override
        {
            const QSignalBlocker guard(shape);
            shape->setCurrentIndex(qBound(0, cfg->getInt("shape"), 4));
            for (int i = 0; i < inputs.size(); ++i) {
                QSignalBlocker block(inputs[i]);
                inputs[i]->setValue(cfg->getDouble(controls[i].key, controls[i].value));
            }
        }
    };

    struct Settings final : KisPaintOpSettings {
        using KisPaintOpSettings::KisPaintOpSettings;
        void setPaintOpSize(qreal value) override { setProperty("diameter", qBound(1., value, 600.)); }
        qreal paintOpSize() const override { return getDouble("diameter", 40.); }
        void setPaintOpAngle(qreal value) override { setProperty("angle", value); }
        qreal paintOpAngle() const override { return getDouble("angle"); }
        KisOptimizedBrushOutline brushOutline(
            const KisPaintInformation &info, const OutlineMode &mode, qreal) override
        {
            if (!mode.isVisible)
                return { };
            auto path
                = ellipseOutline(paintOpSize() * getDouble("aspect", .65), paintOpSize(), 1, paintOpAngle());
            path.translate(info.pos());
            return path;
        }
    };

    template <bool Water> struct Editor final : KisPaintOpSettingsWidget {
        explicit Editor(QWidget *parent)
            : KisPaintOpSettingsWidget(parent)
        {
            addPaintOpOption(new Controls(Water));
        }
        KisPropertiesConfigurationSP configuration() const override
        {
            KisPaintOpSettingsSP cfg = new Settings(resourcesInterface());
            cfg->setProperty("paintop", Water ? "rlwater" : "rloil");
            writeConfiguration(cfg);
            return cfg;
        }
    };

    class MediaOp final : public KisPaintOp
    {
        KisNodeWSP layer;
        Recipe p;
        Tool tool;
        Surface local;
        KisPaintDeviceSP scratch;
        float opacity;

    public:
        MediaOp(KisPaintOpSettingsSP config, KisPainter *painter, KisNodeSP node, KisImageSP)
            : KisPaintOp(painter)
            , layer(node)
            , scratch(new KisPaintDevice(KoColorSpaceRegistry::instance()->rgb8()))
        {
            p.water = config->getString("paintop") == "rlwater";
            p.diameter = qBound(1., config->paintOpSize(), 600.);
            auto read = [&](const char *name, float fallback) {
                return float(qBound(0., config->getDouble(name, fallback), 1.));
            };
            p.aspect = read("aspect", p.aspect);
            p.load = read("load", p.load);
            p.liquid = read("liquid", p.liquid);
            p.drag = read("drag", p.drag);
            p.thickness = read("thickness", p.thickness);
            p.viscosity = read("viscosity", p.viscosity);
            p.stiffness = read("stiffness", p.stiffness);
            p.grain = read("grain", p.grain);
            p.drying = read("drying", p.drying);
            p.edge = read("edge", p.edge);
            p.flow = read("flow", p.flow);
            p.angle = qDegreesToRadians(config->getDouble("angle"));
            p.shape = config->getInt("shape", 0);
            opacity = read("OpacityValue", 1);
        }
        static KisInterstrokeDataFactory *createInterstrokeDataFactory(
            KisPaintOpSettingsSP, KisResourcesInterfaceSP)
        {
            return new Factory;
        }
        KisSpacingInformation updateSpacingImpl(const KisPaintInformation &info) const override
        {
            return KisSpacingInformation(
                std::max(.6, p.diameter * (.032 + .04 * p.aspect) * (.3 + .7 * info.pressure())));
        }
        KisSpacingInformation paintAt(const KisPaintInformation &info) override
        {
            auto *pen = painter();
            auto dev = pen->device();
            auto state = dev->interstrokeData().dynamicCast<State>();
            if (state)
                state->layer = layer;
            Surface &surface = state ? state->surface : local;
            Recipe recipe = p;
            recipe.diameter *= KisLodTransform::lodToScale(dev);
            const auto pos = info.pos();
            const int h = qCeil(.72 * recipe.diameter) + 2;
            const QRect rect(pos.toPoint() - QPoint(h, h), QSize(2 * h + 1, 2 * h + 1));
            auto pixels = readPixels(dev, rect);
            if (pixels.isNull())
                return updateSpacingImpl(info);
            const bool free = state && native8(dev) && !pen->selection() && pen->channelFlags().isEmpty();
            surface.dab(recipe, tool, pos, info.pressure(), QPointF(info.xTilt() / 60, info.yTilt() / 60),
                pen->paintColor().toQColor().rgba(), pixels, rect.topLeft(), opacity,
                pen->compositeOpId() == COMPOSITE_ERASE, free);
            scratch->writeBytes(pixels.constBits(), pixels.rect());
            pen->bitBlt(rect.topLeft(), scratch, pixels.rect());
            return updateSpacingImpl(info);
        }
    };
}
}

class RLMediaPlugin final : public QObject
{
    Q_OBJECT
public:
    RLMediaPlugin(QObject *parent, const QVariantList &)
        : QObject(parent)
    {
        using namespace RL;
        QTimer::singleShot(0, qApp, watchDocuments);
        auto *registry = KisPaintOpRegistry::instance();
        registry->add(new KisSimplePaintOpFactory<MediaOp, Settings, Editor<false>>("rloil",
            QStringLiteral("RL Yağlı Boya"), KisPaintOpFactory::categoryStable(), "krita-paintbrush.png"));
        registry->add(new KisSimplePaintOpFactory<MediaOp, Settings, Editor<true>>("rlwater",
            QStringLiteral("RL Sulu Boya"), KisPaintOpFactory::categoryStable(), "krita-sumi.png"));
    }
};
K_PLUGIN_FACTORY_WITH_JSON(RLMediaFactory, "kritarlmedia.json", registerPlugin<RLMediaPlugin>();)
#include "MediaPlugin.moc"
