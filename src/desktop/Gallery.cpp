// SPDX-License-Identifier: GPL-3.0-only
#include "../mobile/Replay.h"
#include <KisDocument.h>
#include <KisMainWindow.h>
#include <KisViewManager.h>
#include <QAction>
#include <QActionGroup>
#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QGraphicsOpacityEffect>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPointer>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QUuid>
#include <QVBoxLayout>
#include <QtConcurrentRun>
#include <kis_image.h>
#include <kis_paint_device.h>

namespace
{
QString projects()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/projects/";
}

void fadeIn(QWidget *widget)
{
    auto *effect = new QGraphicsOpacityEffect(widget);
    widget->setGraphicsEffect(effect);
    auto *animation = new QPropertyAnimation(effect, "opacity", effect);
    animation->setDuration(155);
    animation->setEasingCurve(QEasingCurve::OutCubic);
    animation->setStartValue(.25);
    animation->setEndValue(1.);
    QObject::connect(
        animation, &QPropertyAnimation::finished, widget, [widget] { widget->setGraphicsEffect(nullptr); },
        Qt::QueuedConnection);
    animation->start();
}

// Per-document session. Never record the screen, a different tab or a cursor.
// The projection is read through the engine's const tile accessor, the same
// interface used for its thumbnail jobs. At most one job per document.
class Session final : public QObject
{
    QTemporaryDir temp;
    Recording log;
    QTimer sample;
    QFutureWatcher<QImage> worker;
    KisImageWSP image;
    QRect dirty, pending;
    QImage preview;
    bool running = false;

    void apply()
    {
        if (!running || !worker.isFinished())
            return;
        running = false;
        auto patch = worker.future().takeResult();
        if (patch.isNull() || (!preview.isNull() && preview.copy(pending) == patch))
            return;
        if (preview.isNull()) {
            preview = QImage(log.size(), QImage::Format_RGB32);
            preview.fill(Qt::white);
        }
        QPainter p(&preview);
        p.drawImage(pending.topLeft(), patch);
        p.end();
        log.append(pending, std::move(patch));
        log.commit();
    }

    void capture(bool force)
    {
        const auto sheet = image.toStrongRef();
        if (!sheet || sheet->bounds().isEmpty() || !temp.isValid())
            return;
        if (running || (!force && log.busy())) {
            sample.start();
            return;
        }
        const auto bounds = sheet->bounds();
        const QSize size = log.size();
        const QRect target(QPoint(), size);
        const auto scale = QTransform::fromScale(
            qreal(size.width()) / bounds.width(), qreal(size.height()) / bounds.height());
        pending = force || preview.isNull()
            ? target
            : scale.mapRect(dirty.translated(-bounds.topLeft())).adjusted(-1, -1, 1, 1) & target;
        dirty = {};
        if (pending.isEmpty())
            return;
        auto projection = sheet->projection();
        if (!projection)
            return;
        running = true;
        worker.setFuture(QtConcurrent::run([projection, bounds, size, area = pending] {
            auto thumb = projection->createThumbnailDevice(size.width(), size.height(), bounds, area);
            const auto pixels = thumb->convertToQImage(nullptr, area);
            QImage result(area.size(), QImage::Format_RGB32);
            result.fill(Qt::white);
            QPainter painter(&result);
            painter.drawImage(0, 0, pixels);
            painter.end();
            return result;
        }));
    }

public:
    explicit Session(KisDocument *doc)
        : QObject(doc)
        , image(doc->image())
    {
        setObjectName("rl_gallery_session");
        auto sheet = image.toStrongRef();
        if (!sheet || !temp.isValid())
            return;
        log.open(temp.filePath("session.rlt"), sheet->bounds().size());
        sample.setSingleShot(true);
        sample.setInterval(100);
        connect(&sample, &QTimer::timeout, this, [this] { capture(false); });
        connect(&worker, &QFutureWatcherBase::finished, this, [this] { apply(); });
        connect(
            sheet.data(), &KisImage::sigImageUpdated, this,
            [this](const QRect &area) {
                dirty |= area;
                if (!sample.isActive())
                    sample.start();
            },
            Qt::QueuedConnection);
        capture(true);
    }
    ~Session() override { worker.waitForFinished(); }

    bool snapshot(const QString &base)
    {
        if (!temp.isValid())
            return false;
        sample.stop();
        worker.waitForFinished();
        apply();
        capture(true);
        worker.waitForFinished();
        apply();
        if (!log.flush() || preview.isNull())
            return false;
        if (!preview.scaled(256, 256, Qt::KeepAspectRatio, Qt::SmoothTransformation).save(base + ".png"))
            return false;
        return QFile::copy(temp.filePath("session.rlt"), base + ".rlt");
    }
};

Session *session(KisDocument *doc)
{
    if (!doc || !doc->image())
        return nullptr;
    auto *s = doc->findChild<QObject *>("rl_gallery_session", Qt::FindDirectChildrenOnly);
    return s ? static_cast<Session *>(s) : new Session(doc);
}

void play(QWidget *parent, const QString &id)
{
    QDialog box(parent);
    box.setWindowTitle(QStringLiteral("Çizim tekrarı · 6×"));
    auto *layout = new QVBoxLayout(&box);
    auto *picture = new QLabel;
    picture->setAlignment(Qt::AlignCenter);
    picture->setMinimumSize(360, 240);
    picture->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    layout->addWidget(picture, 1);
    auto *toggle = new QPushButton;
    toggle->setObjectName("rl_replay_toggle");
    layout->addWidget(toggle);
    Replay player;
    auto display = [&] {
        if (!player.frame().isNull())
            picture->setPixmap(QPixmap::fromImage(player.frame())
                                   .scaled(picture->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
        toggle->setText(player.finished() ? "Baştan izle" : player.playing() ? "Duraklat" : "Devam et");
    };
    QObject::connect(toggle, &QPushButton::clicked, &player, &Replay::toggle);
    QObject::connect(&player, &Replay::stateChanged, &box, display);
    QObject::connect(&player, &Replay::damaged, &box, &QDialog::reject);
    box.resize(720, 600);
    if (!player.start(id)) {
        QMessageBox::information(parent, "6×", "Bu çizimde izlenebilir bir değişiklik yok.");
        return;
    }
    QTimer::singleShot(0, &box, display);
    box.exec();
}

// Count actual canvas paint events, without scheduling frames on idle documents.
class FrameMeter final : public QLabel
{
    QPointer<QWidget> canvas;
    QElapsedTimer clock;
    int frames = 0;

public:
    explicit FrameMeter(QWidget *parent)
        : QLabel(parent)
    {
        setText("— FPS");
    }
    void observe(QWidget *target)
    {
        if (canvas)
            canvas->removeEventFilter(this);
        canvas = target;
        if (canvas)
            canvas->installEventFilter(this);
        clock.invalidate();
        frames = 0;
    }

protected:
    bool eventFilter(QObject *target, QEvent *event) override
    {
        if (target == canvas && isVisible() && event->type() == QEvent::Paint) {
            if (!clock.isValid() || clock.elapsed() > 1500) {
                clock.start();
                frames = 0;
            } else {
                ++frames;
                if (clock.elapsed() >= 500) {
                    setText(QString::number(qRound(1000. * frames / clock.restart())) + " FPS");
                    frames = 0;
                }
            }
        }
        return false;
    }
};

void installPerformance(KisMainWindow *window, QMenu *menu)
{
    const auto file = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/media.ini";
    QSettings settings(file, QSettings::IniFormat);
    auto *meter = new FrameMeter(window->statusBar());
    window->statusBar()->addPermanentWidget(meter);
    auto *fps = menu->addAction("FPS göstergesi");
    fps->setObjectName("rl_fps");
    fps->setCheckable(true);
    fps->setChecked(settings.value("showFps", false).toBool());
    meter->setVisible(fps->isChecked());
    auto observe = [window, meter, fps] {
        meter->observe(fps->isChecked() ? window->viewManager()->canvas() : nullptr);
    };
    QObject::connect(fps, &QAction::toggled, window, [file, meter, observe](bool enabled) {
        QSettings(file, QSettings::IniFormat).setValue("showFps", enabled);
        meter->setVisible(enabled);
        observe();
    });
    QObject::connect(
        window->viewManager(), &KisViewManager::viewChanged, window, observe, Qt::QueuedConnection);
    observe();
    auto *quality = menu->addMenu("Kuruma sıklığı");
    auto *group = new QActionGroup(quality);
    int level = 0;
    for (const auto *text : { "Otomatik", "Ekonomik", "Yüksek" }) {
        auto *item = quality->addAction(text);
        item->setCheckable(true);
        item->setChecked(settings.value("quality", 0).toInt() == level);
        group->addAction(item);
        QObject::connect(item, &QAction::triggered, window,
            [level, file] { QSettings(file, QSettings::IniFormat).setValue("quality", level); });
        ++level;
    }
}

void gallery(KisMainWindow *window)
{
    QDialog box(window);
    box.setWindowTitle("Galerim");
    box.resize(760, 500);
    auto *layout = new QVBoxLayout(&box);
    auto *list = new QListWidget;
    list->setObjectName("rl_projects");
    list->setViewMode(QListView::IconMode);
    list->setMovement(QListView::Static);
    list->setIconSize({ 148, 148 });
    list->setGridSize({ 178, 190 });
    list->setResizeMode(QListView::Adjust);
    layout->addWidget(list);
    auto *actions = new QHBoxLayout;
    layout->addLayout(actions);
    auto button = [&](QString label, QString name) {
        auto *b = new QPushButton(label);
        b->setObjectName(name);
        b->setAutoDefault(false);
        actions->addWidget(b);
        return b;
    };
    auto *open = button("Aç", "rl_open");
    auto *watch = button("İzle · 6×", "rl_watch");
    auto *move = button("", "rl_move");
    auto *erase = button("Kalıcı olarak sil…", "rl_erase");
    actions->addStretch();
    auto *trash = button("Son silinenler", "rl_trash");
    trash->setCheckable(true);
    auto key = [&] {
        return list->currentItem() ? list->currentItem()->data(Qt::UserRole).toString() : QString();
    };
    auto selection = [&] {
        const bool selected = !key().isEmpty();
        open->setEnabled(selected);
        move->setEnabled(selected);
        erase->setEnabled(selected);
        watch->setEnabled(selected && QFile::exists(projects() + key() + ".rlt"));
    };
    auto reload = [&] {
        const bool deleted = trash->isChecked();
        open->setVisible(!deleted);
        erase->setVisible(deleted);
        move->setText(deleted ? "Geri yükle" : "Son silinenlere taşı");
        trash->setText(deleted ? "Galeriye dön" : "Son silinenler");
        list->clear();
        for (const auto &file :
            QDir(projects()).entryInfoList({ deleted ? "*.trash" : "*.kra" }, QDir::Files, QDir::Time)) {
            const auto id = file.completeBaseName();
            const QUuid uuid(id);
            if (uuid.isNull() || uuid.toString(QUuid::WithoutBraces) != id)
                continue;
            auto *item = new QListWidgetItem(
                QIcon(projects() + id + ".png"), file.lastModified().toString("dd.MM.yyyy  HH:mm:ss"), list);
            item->setData(Qt::UserRole, id);
        }
        list->setCurrentRow(0);
        selection();
        fadeIn(list);
    };
    QObject::connect(list, &QListWidget::itemSelectionChanged, &box, selection);
    QObject::connect(trash, &QPushButton::toggled, &box, reload);
    QObject::connect(watch, &QPushButton::clicked, &box, [&] { play(&box, key()); });
    QObject::connect(open, &QPushButton::clicked, &box, [&] {
        if (!trash->isChecked() && !key().isEmpty()
            && window->openDocument(projects() + key() + ".kra", KisMainWindow::Import))
            box.accept();
    });
    QObject::connect(list, &QListWidget::itemDoubleClicked, &box, [&] {
        if (!trash->isChecked())
            open->click();
    });
    QObject::connect(move, &QPushButton::clicked, &box, [&] {
        if (key().isEmpty())
            return;
        const QString base = projects() + key();
        const bool restore = trash->isChecked();
        if (!QFile::rename(base + (restore ? ".trash" : ".kra"), base + (restore ? ".kra" : ".trash")))
            QMessageBox::warning(&box, "Galerim", "Çizim taşınamadı.");
        reload();
    });
    QObject::connect(erase, &QPushButton::clicked, &box, [&] {
        if (key().isEmpty() || !trash->isChecked())
            return;
        const QString base = projects() + key();
        if (QMessageBox::question(&box, "Kalıcı olarak sil", "Çizim ve tekrarı kalıcı olarak silinsin mi?",
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
            != QMessageBox::Yes)
            return;
        for (const auto *suffix : { ".trash", ".rlt", ".png" }) {
            if (QFile::exists(base + suffix) && !QFile::remove(base + suffix)) {
                QMessageBox::warning(&box, "Galerim", "Silme işlemi tamamlanamadı.");
                break;
            }
        }
        reload();
    });
    reload();
    box.exec();
}
}

void installGallery(KisMainWindow *window)
{
    if (window->findChild<QAction *>("rl_gallery_save"))
        return;
    auto *menu = window->menuBar()->addMenu(QStringLiteral("Galerim"));
    auto add = [&](QString name, QString label, auto callback) {
        auto *action = menu->addAction(label);
        action->setObjectName(name);
        QObject::connect(action, &QAction::triggered, window, callback);
    };
    add("rl_gallery", "Galeriyi aç…", [window] { gallery(window); });
    auto save = [window](bool watch) {
        auto *doc = window->viewManager()->document();
        auto *s = session(doc);
        if (!s)
            return;
        const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const auto base = projects() + id;
        if (!QDir().mkpath(projects()) || !doc->exportDocumentSync(base + ".kra", "application/x-krita")) {
            QMessageBox::warning(window, "Galerim", "Çizim kaydedilemedi.");
            return;
        }
        const bool recorded = s->snapshot(base);
        window->statusBar()->showMessage(
            recorded ? "Galerim’e kaydedildi." : "Çizim kaydedildi. Tekrar kaydı oluşturulamadı.", 4000);
        if (recorded && watch)
            play(window, id);
    };
    add("rl_gallery_save", "Galeriye kopya kaydet", [save] { save(false); });
    add("rl_gallery_play", "Kaydet ve izle · 6×", [save] { save(true); });
    add("rl_gallery_png", "Resmi kaydet · PNG…", [window] {
        auto *doc = window->viewManager()->document();
        if (!doc)
            return;
        auto file = QFileDialog::getSaveFileName(window, "Resmi kaydet", "RL-Draw.png", "PNG (*.png)");
        if (file.isEmpty())
            return;
        if (!file.endsWith(".png", Qt::CaseInsensitive)) {
            file += ".png";
            if (QFile::exists(file)
                && QMessageBox::question(window, "PNG", "Var olan PNG değiştirilsin mi?",
                       QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
                    != QMessageBox::Yes)
                return;
        }
        if (!doc->exportDocumentSync(file, "image/png"))
            QMessageBox::warning(window, "PNG", "Resim kaydedilemedi.");
    });
    menu->addSeparator();
    installPerformance(window, menu);
    auto activate = [window] { session(window->viewManager()->document()); };
    QObject::connect(
        window->viewManager(), &KisViewManager::viewChanged, window, activate, Qt::QueuedConnection);
    activate();
}
