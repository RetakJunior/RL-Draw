// SPDX-License-Identifier: GPL-3.0-only
#include "HubFiles.h"
#include <KisMainWindow.h>
#include <KoStore.h>
#include <QDateTime>
#include <QDesktopServices>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QImageReader>
#include <QMenu>
#include <QMessageBox>
#include <QCursor>
#include <QHash>
#include <QStyle>
#include <QPixmap>
#include <QPainter>
#include <QStandardPaths>
#include <QStyledItemDelegate>
#include <QUrl>
#include <QXmlStreamReader>
#include <QtConcurrentRun>
#include <memory>

namespace {
enum { Path = Qt::UserRole, Star, Details, Modified };
QString sourcePath(const QModelIndex &index)
{
    return index.data(Qt::UserRole + 1).toUrl().toLocalFile();
}

struct Metadata {
    QSize size;
    QImage preview;
};

// Decode only a bounded preview and header. Never load the canvas into the Hub.
Metadata inspect(const QString &path, bool needIcon)
{
    Metadata result;
    const QString type = QFileInfo(path).suffix().toLower();
    if (type == "kra" || type == "ora") {
        std::unique_ptr<KoStore> zip(KoStore::createStore(path, KoStore::Read));
        if (!zip || zip->bad())
            return result;
        const bool kra = type == "kra";
        if (zip->open(kra ? "maindoc.xml" : "stack.xml")) {
            QXmlStreamReader xml(zip->read(65536));
            zip->close();
            while (!xml.atEnd()) {
                xml.readNext();
                if (xml.isStartElement() && xml.name().compare(QLatin1String("image"), Qt::CaseInsensitive) == 0) {
                    const auto attrs = xml.attributes();
                    result.size = QSize(attrs.value(kra ? "width" : "w").toInt(),
                                        attrs.value(kra ? "height" : "h").toInt());
                    break;
                }
            }
        }
        if (needIcon && zip->open(kra ? "preview.png" : "Thumbnails/thumbnail.png")) {
            const auto data = zip->read(2 * 1024 * 1024);
            zip->close();
            result.preview = QImage::fromData(data, "PNG");
        }
    } else {
        QImageReader reader(path);
        result.size = reader.size();
        if (needIcon && result.size.isValid() && qint64(result.size.width()) * result.size.height() <= 40000000) {
            reader.setScaledSize(result.size.scaled(320, 210, Qt::KeepAspectRatio));
            result.preview = reader.read();
        }
    }
    return result;
}

class Cards final : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return {214, 200}; }
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &index) const override
    {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        const auto &palette = o.palette;
        const QRect box = o.rect.adjusted(5, 5, -5, -5);
        const bool focus = o.state & (QStyle::State_MouseOver | QStyle::State_Selected | QStyle::State_HasFocus);
        p->setPen(focus ? palette.highlight().color() : palette.mid().color());
        p->setBrush(palette.base());
        p->drawRoundedRect(box, 9, 9);
        const QRect image = box.adjusted(9, 9, -9, -78);
        index.data(Qt::DecorationRole).value<QIcon>().paint(p, image);
        const bool star = index.data(Star).toBool();
        p->setPen(star ? QColor("#e5ab35") : palette.text().color());
        QFont font = o.font;
        font.setPixelSize(19);
        p->setFont(font);
        p->drawText(QRect(box.right()-34, box.top()+4, 30, 30), Qt::AlignCenter, star ? "★" : "☆");
        font.setPixelSize(14);
        font.setBold(true);
        p->setFont(font);
        p->setPen(palette.text().color());
        const int left = box.left()+12;
        p->drawText(left, box.bottom()-52, p->fontMetrics().elidedText(index.data().toString(), Qt::ElideMiddle, box.width()-24));
        font.setBold(false);
        font.setPixelSize(12);
        p->setFont(font);
        p->setPen(palette.placeholderText().color());
        p->drawText(left, box.bottom()-32, index.data(Details).toString());
        p->drawText(left, box.bottom()-14, index.data(Modified).toString());
        p->restore();
    }
};
}

HubFiles::HubFiles(KisMainWindow *w, QAbstractItemModel *source)
    : window(w), recent(source),
      settings(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/hub.ini", QSettings::IniFormat)
{
    setObjectName("rl_hub_files");
    setViewMode(IconMode);
    setMovement(Static);
    setResizeMode(Adjust);
    setGridSize({214, 200});
    setMouseTracking(true);
    setAcceptDrops(false);
    setDragEnabled(false);
    setVerticalScrollMode(ScrollPerPixel);
    setContextMenuPolicy(Qt::CustomContextMenu);
    setItemDelegate(new Cards(this));
    refreshTimer.setSingleShot(true);
    refreshTimer.setInterval(40);
    connect(&refreshTimer, &QTimer::timeout, this, &HubFiles::refresh);
    const auto schedule = [this] { if (parentWidget() && parentWidget()->isVisible()) refreshTimer.start(); };
    connect(recent, &QAbstractItemModel::rowsInserted, this, schedule);
    connect(recent, &QAbstractItemModel::rowsRemoved, this, schedule);
    connect(recent, &QAbstractItemModel::modelReset, this, schedule);
    connect(recent, &QAbstractItemModel::dataChanged, this, [this](const QModelIndex &first, const QModelIndex &last) {
        for (int row = first.row(); row <= last.row(); ++row) {
            const auto index = recent->index(row, 0);
            for (int i = 0; i < count(); ++i)
                if (item(i)->data(Path).toString() == sourcePath(index))
                    item(i)->setIcon(index.data(Qt::DecorationRole).value<QIcon>());
        }
        // A full list renewal can replace all rows without changing rowCount.
        if (parentWidget() && parentWidget()->isVisible() && !favorites) {
            QStringList expected, actual;
            for (int row = 0; row < recent->rowCount(); ++row) {
                const auto path = sourcePath(recent->index(row, 0));
                if (!path.isEmpty()) expected << path;
            }
            for (int i = 0; i < count(); ++i) actual << item(i)->data(Path).toString();
            if (actual != expected) refreshTimer.start();
        }
    });
    connect(this, &QListWidget::customContextMenuRequested, this, &HubFiles::options);
    connect(this, &QListWidget::itemActivated, this, [this](QListWidgetItem *entry) {
        openPath(entry->data(Path).toString());
    });
    connect(this, &QListWidget::itemClicked, this, [this](QListWidgetItem *entry) {
        auto pos = viewport()->mapFromGlobal(QCursor::pos()) - visualItemRect(entry).topLeft();
        if (pos.x() >= 171 && pos.y() <= 43) {
            const auto path = entry->data(Path).toString();
            QTimer::singleShot(0, this, [this,path] { toggleStar(path); });
        }
    });
}

QString HubFiles::latest() const
{
    for (int i = 0; i < recent->rowCount(); ++i) {
        const auto path = sourcePath(recent->index(i, 0));
        if (!path.isEmpty()) return path;
    }
    return {};
}

void HubFiles::openPath(const QString &path)
{
    if (!QFileInfo(path).isFile()) {
        QMessageBox::information(window, "RL Draw", "Dosya bulunamadı. Taşınmış veya silinmiş olabilir.");
        return;
    }
    window->openDocument(path, KisMainWindow::None);
}

void HubFiles::toggleStar(const QString &path)
{
    auto paths = settings.value("favorites").toStringList();
    if (!paths.removeAll(path)) paths.prepend(path);
    settings.setValue("favorites", paths);
    refresh();
}

void HubFiles::options(QPoint pos)
{
    auto *entry = itemAt(pos);
    if (!entry) return;
    const auto path = entry->data(Path).toString();
    QMenu menu(this);
    auto *open = menu.addAction("Aç");
    auto *star = menu.addAction(entry->data(Star).toBool() ? "Favorilerden çıkar" : "Favorilere ekle");
    auto *folder = menu.addAction("Klasörü aç");
    auto *forget = favorites ? nullptr : menu.addAction("Son çalışmalardan kaldır");
    auto *selected = menu.exec(viewport()->mapToGlobal(pos));
    if (!selected) return;
    if (selected == open) openPath(path);
    else if (selected == star) toggleStar(path);
    else if (selected == folder) QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
    else if (selected == forget) window->removeRecentFile(path);
}

void HubFiles::display(bool starred, const QString &filter)
{
    query = filter.trimmed();
    if (favorites != starred) {
        favorites = starred;
        refresh();
    } else {
        for (int i = 0; i < count(); ++i)
            item(i)->setHidden(!item(i)->text().contains(query, Qt::CaseInsensitive));
    }
}

void HubFiles::refresh()
{
    refreshTimer.stop();
    clear();
    QHash<QString, QIcon> icons;
    QStringList paths;
    const auto stars = settings.value("favorites").toStringList();
    for (int i = 0; i < recent->rowCount(); ++i) {
        const auto index = recent->index(i, 0);
        const auto path = sourcePath(index);
        if (path.isEmpty()) continue;
        paths << path;
        icons.insert(path, index.data(Qt::DecorationRole).value<QIcon>());
    }
    if (favorites) paths = stars;
    for (const auto &path : paths) {
        const QFileInfo info(path);
        auto *entry = new QListWidgetItem(icons.value(path), info.fileName(), this);
        entry->setData(Path, path);
        entry->setData(Star, stars.contains(path));
        entry->setToolTip(path);
        entry->setHidden(!entry->text().contains(query, Qt::CaseInsensitive));
        const auto type = info.suffix().toUpper();
        entry->setData(Details, type);
        entry->setData(Modified, info.isFile() ? info.lastModified().toString("dd.MM.yyyy   HH:mm") : QStringLiteral("Dosya bulunamadı"));
        if (!info.isFile()) continue;
        auto *watcher = new QFutureWatcher<Metadata>(this);
        const QPersistentModelIndex id(indexFromItem(entry));
        connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, id, type] {
            watcher->deleteLater();
            if (!id.isValid()) return;
            const auto result = watcher->result();
            auto *card = item(id.row());
            if (!result.size.isEmpty())
                card->setData(Details, QString("%1   ·   %2 × %3").arg(type).arg(result.size.width()).arg(result.size.height()));
            if (!result.preview.isNull()) card->setIcon(QIcon(QPixmap::fromImage(result.preview)));
        });
        watcher->setFuture(QtConcurrent::run(inspect, path, !icons.contains(path)));
    }
}
