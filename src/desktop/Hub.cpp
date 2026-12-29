// SPDX-License-Identifier: GPL-3.0-only
#include "HubFiles.h"
#include "HubSizes.h"
#include <KisMainWindow.h>
#include <KisViewManager.h>
#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QFrame>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QPixmap>
#include <KisResourceModel.h>
#include <KisResourceTypes.h>
#include <QDialog>
#include <QSortFilterProxyModel>
#include <QPushButton>
#include <QResizeEvent>
#include <QShowEvent>
#include <QStackedWidget>
#include <QStyle>
#include <QStandardPaths>
#include <QToolBar>
#include <QVBoxLayout>

namespace {
class BrushFilter final : public QSortFilterProxyModel
{
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;
    QVariant data(const QModelIndex &index, int role) const override
    {
        if (role == Qt::DecorationRole && index.column() == KisResourceModel::Name)
            return QSortFilterProxyModel::data(index, Qt::UserRole + KisResourceModel::Thumbnail);
        return QSortFilterProxyModel::data(index, role);
    }
};

class Hub final : public QWidget
{
    KisMainWindow *window;
    HubFiles *files;
    QWidget *rail = new QFrame;
    QWidget *shortcuts = new QWidget;
    QLabel *hint = new QLabel;
    QLabel *title = new QLabel;
    QLabel *empty = new QLabel;
    QLineEdit *search = new QLineEdit;
    QStackedWidget *pages = new QStackedWidget;
    QButtonGroup *navigation = new QButtonGroup(this);
    QPushButton *resume;
    QPushButton *theme;
    QSettings settings { QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                             + "/hub.ini", QSettings::IniFormat };

    void paletteForHub(bool light)
    {
        settings.setValue("light", light);
        theme->setText(light ? "Koyu tema" : "Açık tema");
        const QString bg = light ? "#f2f4f8" : "#17181b";
        const QString side = light ? "#e7ebf2" : "#121316";
        const QString card = light ? "#ffffff" : "#222429";
        const QString ink = light ? "#172237" : "#f1f3f6";
        const QString muted = light ? "#475569" : "#acb4c2";
        const QString hover = light ? "#d9e4f7" : "#2d333f";
        const QString border = light ? "#cdd5e1" : "#383c44";
        const QString accent = light ? "#1857b4" : "#79b2ff";
        setStyleSheet(QString(R"(
            QWidget#rl_hub {background:%1;}
            #rl_hub QLabel, #rl_hub QPushButton, #rl_hub QLineEdit {color:%4; font-size:14px;}
            #rl_hub #rail {background:%2; border-radius:10px;}
            #rl_hub #brand {font-size:21px; font-weight:700;}
            #rl_hub #heading {font-size:25px; font-weight:700;}
            #rl_hub #hint {color:%5; font-size:13px;}
            #rl_hub QPushButton, #rl_hub QLineEdit {
                background:%3; border:1px solid %7; border-radius:8px; padding:10px 12px;}
            #rl_hub #rail QPushButton {text-align:left; border:1px solid transparent; background:transparent; padding:7px;}
            #rl_hub QPushButton:hover, #rl_hub #rail QPushButton:hover {background:%6;}
            #rl_hub #rail QPushButton:checked {background:%6; color:%8; font-weight:600;}
            #rl_hub QPushButton:focus, #rl_hub #rail QPushButton:focus, #rl_hub QLineEdit:focus {border:1px solid %8;}
            #rl_hub QPushButton:disabled {color:%5;}
            #rl_hub #rl_hub_new {background:#2469d2;color:white;border:none;font-weight:600;}
            #rl_hub #rl_hub_new:hover {background:#3379e5;}
            #rl_hub QListWidget {background:transparent;border:none;}
        )").arg(bg,side,card,ink,muted,hover,border,accent));
        QPalette p = files->palette();
        p.setColor(QPalette::Text, QColor(ink));
        p.setColor(QPalette::Base, QColor(card));
        p.setColor(QPalette::Mid, QColor(border));
        p.setColor(QPalette::Highlight, QColor(accent));
        p.setColor(QPalette::PlaceholderText, QColor(muted));
        files->setPalette(p);
    }

    void create(int preset)
    {
        window->setProperty("rlHubSize", preset);
        window->slotFileNew();
        window->setProperty("rlHubSize", QVariant());
    }

    void updateHint()
    {
        const bool starred = navigation->checkedId() == 2;
        bool any = false;
        for (int i = 0; i < files->count(); ++i)
            any |= !files->item(i)->isHidden();
        empty->setVisible(!any);
        empty->setText(!search->text().trimmed().isEmpty() ? "Bu adla eşleşen çizim bulunamadı."
                      : starred ? "Bir çalışmayı buraya sabitlemek için karttaki yıldızı seç."
                                : "İlk çizimini oluştur veya bir dosyayı buraya sürükle.");
        const bool active = window->activeView() != nullptr;
        resume->setText(active ? "Tuvale dön" : "Devam et");
        resume->setEnabled(active || !files->latest().isEmpty());
    }

    void select(int id)
    {
        navigation->button(id)->setChecked(true);
        title->setText(navigation->button(id)->text());
        pages->setCurrentIndex(id == 3 ? 1 : 0);
        shortcuts->setVisible(id == 0);
        hint->setText(id == 2 ? "Yıldızı kaldırmak için karttaki yıldıza dokun."
                             : "Son çalışmalar    ·    Çift tıkla ve aç    ·    Sağ tıkla ve düzenle");
        search->setVisible(id == 1 || id == 2);
        search->clear();
        files->display(id == 2, {});
        updateHint();
    }

    void library()
    {
        QDialog dialog(window);
        dialog.setWindowTitle("Fırça kütüphanesi");
        dialog.resize(720,470);
        auto *layout = new QVBoxLayout(&dialog);
        auto *filter = new QLineEdit;
        filter->setPlaceholderText("Önayar ara");
        layout->addWidget(filter);
        auto *model = new KisResourceModel(ResourceType::PaintOpPresets, &dialog);
        auto *proxy = new BrushFilter(&dialog);
        proxy->setSourceModel(model);
        proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
        proxy->setFilterKeyColumn(KisResourceModel::Name);
        auto *list = new QListView;
        list->setModel(proxy);
        list->setModelColumn(KisResourceModel::Name);
        list->setViewMode(QListView::IconMode);
        list->setMovement(QListView::Static);
        list->setIconSize({64,64});
        list->setGridSize({150,100});
        list->setResizeMode(QListView::Adjust);
        layout->addWidget(list);
        connect(filter, &QLineEdit::textChanged, proxy, &QSortFilterProxyModel::setFilterFixedString);
        auto *importButton = new QPushButton("Fırçaları içe aktar…");
        layout->addWidget(importButton);
        connect(importButton, &QPushButton::clicked, &dialog, [this] { activate("rl_import_brushes"); });
        dialog.exec();
    }

    void activate(const QString &name)
    {
        if (auto *action = window->findChild<QAction *>(name))
            action->trigger();
    }
public:
    Hub(KisMainWindow *w, QAbstractItemModel *source)
        : window(w), files(new HubFiles(w, source))
    {
        setObjectName("rl_hub");
        setAttribute(Qt::WA_StyledBackground);
        auto f = font();
        f.setFamilies({"Inter", f.family()});
        setFont(f);
        auto *root = new QHBoxLayout(this);
        root->setContentsMargins(0,0,0,0);
        root->setSpacing(0);
        rail->setObjectName("rail");
        root->addWidget(rail);
        auto *left = new QVBoxLayout(rail);
        left->setContentsMargins(12,18,12,12);
        left->setSpacing(4);
        auto *brand = new QHBoxLayout;
        auto *logo = new QLabel;
        logo->setPixmap(qApp->windowIcon().pixmap(32,32));
        brand->addWidget(logo);
        auto *name = new QLabel("RL Draw");
        name->setObjectName("brand");
        brand->addWidget(name, 1);
        left->addLayout(brand);
        left->addSpacing(16);
        auto side = [left](const char *id, const char *text, const char *icon) {
            auto *b = new QPushButton(QIcon::fromTheme(icon), QString::fromUtf8(text));
            b->setObjectName(id);
            left->addWidget(b);
            return b;
        };
        auto nav = [this,side](int id, const char *key, const char *label, const char *icon) {
            auto *b = side(key,label,icon);
            b->setCheckable(true);
            navigation->addButton(b,id);
            connect(b,&QPushButton::clicked,this,[this,id] { select(id); });
        };
        nav(0,"rl_home","Ana sayfa","go-home");
        nav(1,"rl_recent","Son çalışmalar","document-open-recent");
        nav(2,"rl_favorites","Favoriler","starred");
        nav(3,"rl_templates","Şablonlar","view-grid");
        connect(side("rl_hub_gallery","Galerim","folder-pictures"), &QPushButton::clicked, this,
                [this] { activate("rl_gallery"); });
        connect(side("rl_hub_brushes","Fırça içe aktar","document-import"), &QPushButton::clicked, this,
                [this] { activate("rl_import_brushes"); });
        connect(side("rl_hub_library","Fırça kütüphanesi","applications-graphics"), &QPushButton::clicked, this,
                [this] { library(); });
        left->addStretch();
        theme = side("rl_theme","","preferences-desktop-theme");
        connect(theme,&QPushButton::clicked,this,[this] { paletteForHub(!settings.value("light",false).toBool()); });
        connect(side("rl_settings","Ayarlar","preferences-system"), &QPushButton::clicked, w, &KisMainWindow::slotPreferences);
        connect(side("rl_about","Hakkında","help-about"), &QPushButton::clicked, w,
                [w] { QMetaObject::invokeMethod(w, "showAboutApplication"); });

        auto *main = new QVBoxLayout;
        main->setContentsMargins(24,18,20,14);
        main->setSpacing(15);
        root->addLayout(main,1);
        auto *header = new QHBoxLayout;
        title->setObjectName("heading");
        header->addWidget(title,1);
        search->setClearButtonEnabled(true);
        search->setPlaceholderText("Dosya adıyla ara");
        search->setMaximumWidth(230);
        header->addWidget(search);
        main->addLayout(header);
        auto *actions = new QHBoxLayout;
        auto button = [actions](const char *id, const char *label, const char *icon) {
            auto *b = new QPushButton(QIcon::fromTheme(icon), QString::fromUtf8(label));
            b->setObjectName(id);
            b->setMinimumHeight(46);
            actions->addWidget(b,1);
            return b;
        };
        connect(button("rl_hub_new","Yeni çizim","document-new"),&QPushButton::clicked,this,[this]{ create(-1); });
        connect(button("rl_hub_open","Dosya aç","document-open"),&QPushButton::clicked,w,[w]{ w->slotFileOpen(); });
        resume = button("rl_hub_resume","Devam et","go-next");
        connect(resume,&QPushButton::clicked,this,[this] {
            if (window->activeView()) {
                window->showWelcomeScreen(false);
                if (auto *canvas = window->viewManager()->canvas()) canvas->setFocus();
            } else if (const auto path = files->latest(); !path.isEmpty()) files->openPath(path);
        });
        main->addLayout(actions);
        auto *documents = new QWidget;
        auto *list = new QVBoxLayout(documents);
        list->setContentsMargins(0,0,0,0);
        auto *quick = new QHBoxLayout(shortcuts);
        quick->setContentsMargins(0,0,0,8);
        for (int i : {4, 5, 7, 8}) {
            const auto &size = RL::hubSizes[i];
            auto *preset = new QPushButton(QString("%1\n%2 × %3").arg(QString::fromUtf8(size.title))
                                               .arg(size.width).arg(size.height));
            quick->addWidget(preset,1);
            connect(preset, &QPushButton::clicked, this, [this,i] { create(i); });
        }
        list->addWidget(shortcuts);
        hint->setObjectName("hint");
        list->addWidget(hint);
        empty->setAlignment(Qt::AlignCenter);
        empty->setWordWrap(true);
        list->addWidget(empty,1);
        list->addWidget(files,2);
        pages->addWidget(documents);
        auto *templates = new QWidget;
        auto *grid = new QGridLayout(templates);
        grid->setContentsMargins(0,0,0,0);
        grid->setSpacing(10);
        for (int i = 0; i < int(RL::hubSizes.size()); ++i) {
            const auto &s = RL::hubSizes[i];
            auto *tile = new QPushButton(QString("%1\n%2 × %3\n%4 dpi").arg(QString::fromUtf8(s.title))
                                          .arg(s.width).arg(s.height).arg(s.dpi));
            tile->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
            tile->setObjectName(QString("rl_size_%1").arg(i));
            grid->addWidget(tile,i/3,i%3);
            connect(tile,&QPushButton::clicked,this,[this,i] { create(i); });
        }
        pages->addWidget(templates);
        main->addWidget(pages,1);
        connect(search,&QLineEdit::textChanged,this,[this](const QString &query) {
            files->display(navigation->checkedId()==2,query);
            updateHint();
        });
        auto *refresh = new QTimer(this);
        refresh->setSingleShot(true);
        connect(refresh,&QTimer::timeout,this,[this] { updateHint(); });
        auto changed = [refresh] { refresh->start(0); };
        connect(files->model(),&QAbstractItemModel::modelReset,this,changed);
        connect(files->model(),&QAbstractItemModel::rowsInserted,this,changed);
        connect(w,&KisMainWindow::activeViewChanged,this,changed);
        paletteForHub(settings.value("light",false).toBool());
        select(0);
    }
    void resizeEvent(QResizeEvent *e) override
    {
        rail->setFixedWidth(e->size().width() < 950 ? 174 : 208);
        QWidget::resizeEvent(e);
    }
    void showEvent(QShowEvent *e) override
    {
        QWidget::showEvent(e);
        files->reload();
        updateHint();
    }
};
}

void installHub(KisMainWindow *window)
{
    auto *page = window->findChild<QWidget *>("KisWelcomePage");
    auto *frame = page ? page->findChild<QFrame *>("dropFrameBorder") : nullptr;
    auto *history = page ? page->findChild<QListView *>("recentDocumentsListView") : nullptr;
    if (!frame || !frame->layout() || !history || !history->model()) {
        qWarning("RL Draw: keeping the original welcome page, missing layout or model");
        return;
    }
    // Keep the native welcome page, its drag target, recent model and the MDI stack.
    for (auto *column : frame->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly))
        column->hide();
    page->layout()->setContentsMargins(0,0,0,0);
    page->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    frame->layout()->setContentsMargins(0,0,0,0);
    auto *hub = new Hub(window,history->model());
    frame->layout()->addWidget(hub);
    hub->show();
    auto *home = new QAction(QIcon::fromTheme("go-home",window->windowIcon()),"Ana sayfa",window);
    home->setObjectName("rl_show_hub");
    home->setShortcut(QKeySequence("Ctrl+Alt+Home"));
    home->setAutoRepeat(false);
    window->addAction(home);
    if (auto *bar = window->findChild<QToolBar *>("mainToolBar"))
        bar->insertAction(bar->actions().value(0),home);
    QObject::connect(home,&QAction::triggered,hub,[window,hub] {
        window->showWelcomeScreen(true);
        if (auto *button = hub->findChild<QPushButton *>("rl_home")) button->click();
    });
    qInfo("RL Draw: Hub installed");
}
