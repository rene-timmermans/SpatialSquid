// SPDX-License-Identifier: GPL-3.0-or-later
#include "mainwindow.h"

#include "aboutdialog.h"
#include "language.h"
#include "profileplots.h"
#include "roomview.h"

#include <KActionCollection>
#include <KConfigGroup>
#include <KGuiItem>
#include <KLocalizedString>
#include <KMessageBox>
#include <KMessageWidget>
#include <KSelectAction>
#include <KSharedConfig>
#include <KSqueezedTextLabel>
#include <KStandardAction>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLocale>
#include <QMimeData>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTableWidget>
#include <QThreadPool>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{
constexpr int PathRole = Qt::UserRole;
constexpr double CircleSeconds = 8;
constexpr double SpeakerSeconds = 1.2;
const auto DatabaseUrl = u"https://www.sofaconventions.org/mediawiki/index.php/Files"_s;

enum ProfileColumn {
    NameColumn,
    DatabaseColumn,
    DirectionsColumn,
};
enum SpeakerColumn {
    ChannelColumn,
    AzimuthColumn,
    ElevationColumn,
    DistanceColumn,
    LevelColumn,
    TestColumn,
    SpeakerColumns,
};

QString dataFolder(const MainWindow::Options &options)
{
    return options.dataFolder.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/spatialsquid"_s : options.dataFolder;
}

QStringList systemFolders(const MainWindow::Options &options)
{
    if (!options.systemFolders.isEmpty()) {
        return options.systemFolders;
    }
    QStringList folders;
    for (const QString &base : {u"/usr/share"_s, u"/usr/local/share"_s}) {
        folders << base + u"/libmysofa"_s << base + u"/sofa"_s;
    }
    return folders;
}

QString degrees(double v)
{
    return QLocale().toString(v, 'f', v == std::round(v) ? 0 : 1) + u'°';
}

// Texts from files are shown as they are, never as rich text.
QString row(const QString &label, const QString &value)
{
    return value.isEmpty() ? QString() : u"<tr><td style='padding-right:12px'>%1</td><td>%2</td></tr>"_s.arg(label.toHtmlEscaped(), value.toHtmlEscaped());
}
}

MainWindow::MainWindow(const Options &options, QWidget *parent)
    : KXmlGuiWindow(parent)
    , m_store(dataFolder(options) + u"/setups.json"_s)
    , m_library(new ProfileLibrary(dataFolder(options) + u"/profiles"_s, systemFolders(options), this))
    , m_engine(new AudioEngine(dataFolder(options) + u"/filter-chain.conf"_s,
                               QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/systemd/user"_s,
                               options.live,
                               this))
{
    setAcceptDrops(true);
    const bool loaded = m_store.load();
    m_library->rescan();
    if (m_store.setups.isEmpty()) {
        const QString profile = m_library->defaultProfile();
        m_store.setups << Setup::create(i18nc("@item name of a setup", "Music"), Layout::Stereo, profile)
                       << Setup::create(i18nc("@item name of a setup", "Movies and games"), Layout::Surround71, profile);
    }

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    m_message = new KMessageWidget(central);
    m_message->setWordWrap(true);
    m_message->setTextFormat(Qt::PlainText);
    m_message->hide();
    m_tabs = new QTabWidget(central);
    m_tabs->setDocumentMode(true);
    layout->addWidget(m_message);
    layout->addWidget(createHeader());
    layout->addWidget(m_tabs, 1);
    m_tabs->addTab(createProfilesPage(), QIcon::fromTheme(u"audio-headphones"_s), i18nc("@title:tab", "Profiles"));
    m_tabs->addTab(createSpeakersPage(), QIcon::fromTheme(u"speaker"_s), i18nc("@title:tab", "Speakers"));
    m_tabs->addTab(createPlaybackPage(), QIcon::fromTheme(u"audio-volume-high"_s), i18nc("@title:tab", "Playback"));
    setCentralWidget(central);

    setupActions();
    setupGUI(QSize(1080, 760), ToolBar | Keys | Save | Create, u"spatialsquidui.rc"_s);
    setupHelpMenu();

    connect(m_library, &ProfileLibrary::changed, this, &MainWindow::showProfiles);
    connect(m_library, &ProfileLibrary::infoRead, this, [this](const QString &path) {
        updateProfileItem(path);
        if (path == selectedProfile()) {
            showProfile();
        }
        if (path == setup().profile) {
            showSpeakers();
        }
    });
    connect(m_library, &ProfileLibrary::imported, this, &MainWindow::profilesImported);
    connect(m_engine, &AudioEngine::stateChanged, this, &MainWindow::showState);
    connect(m_engine, &AudioEngine::outputsChanged, this, &MainWindow::showOutputs);
    connect(m_engine, &AudioEngine::autostartChanged, this, [this] {
        const QSignalBlocker blocker(m_autostart);
        m_autostart->setChecked(m_engine->autostart());
    });
    connect(m_engine, &AudioEngine::failed, this, [this](const QString &text) {
        showMessage(text, KMessageWidget::Error);
    });

    showSetups();
    showProfiles();
    showSetup();
    showState();
    if (!loaded) {
        showMessage(i18n("The saved setups could not be read and have been replaced. A copy was kept as setups.json.damaged."), KMessageWidget::Warning);
    }
    const QStringList missing = options.live ? AudioEngine::missingPrograms() : QStringList();
    if (!missing.isEmpty()) {
        showMessage(i18n("These programs are needed for spatial sound but are not installed: %1", missing.join(u", "_s)), KMessageWidget::Error);
        m_toggle->setEnabled(false);
    }
}

MainWindow::~MainWindow() = default;

void MainWindow::setupActions()
{
    KActionCollection *ac = actionCollection();
    const auto add = [&](const QString &name, const QString &icon, const QString &text, auto slot, const QKeySequence &key = {}) {
        QAction *a = ac->addAction(name);
        a->setIcon(QIcon::fromTheme(icon));
        a->setText(text);
        if (!key.isEmpty()) {
            ac->setDefaultShortcut(a, key);
        }
        connect(a, &QAction::triggered, this, slot);
        return a;
    };
    KStandardAction::quit(qApp, &QApplication::closeAllWindows, ac);
    add(u"import_profiles"_s, u"document-import"_s, i18nc("@action", "Import Profiles…"), &MainWindow::chooseFiles, QKeySequence(Qt::CTRL | Qt::Key_O));
    add(u"find_profiles"_s, u"internet-services"_s, i18nc("@action", "Find Profiles Online"), [] {
        QDesktopServices::openUrl(QUrl(DatabaseUrl));
    });
    add(u"use_profile"_s, u"dialog-ok-apply"_s, i18nc("@action", "Use This Profile"), &MainWindow::useProfile);
    add(u"remove_profile"_s, u"edit-delete"_s, i18nc("@action", "Remove Profile"), &MainWindow::removeProfile);
    add(u"toggle_spatial"_s,
        u"audio-headphones"_s,
        i18nc("@action", "Turn Spatial Sound On or Off"),
        &MainWindow::toggleSpatial,
        QKeySequence(Qt::CTRL | Qt::Key_T));
    add(u"setup_new"_s, u"list-add"_s, i18nc("@action", "New Setup…"), &MainWindow::newSetup, QKeySequence(Qt::CTRL | Qt::Key_N));
    add(u"setup_duplicate"_s, u"edit-copy"_s, i18nc("@action", "Duplicate Setup"), &MainWindow::duplicateSetup);
    add(u"setup_rename"_s, u"edit-rename"_s, i18nc("@action", "Rename Setup…"), &MainWindow::renameSetup);
    add(u"setup_delete"_s, u"edit-delete"_s, i18nc("@action", "Delete Setup"), &MainWindow::deleteSetup);
    add(u"reset_speakers"_s, u"edit-reset"_s, i18nc("@action", "Reset Speakers"), [this] {
        edit([](Setup &s) {
            s.setLayout(s.layout);
        });
        showSpeakers();
    });

    auto *language = new KSelectAction(QIcon::fromTheme(u"preferences-desktop-locale"_s), i18nc("@title:menu", "Language"), this);
    const auto choices = Language::choices();
    for (const auto &choice : choices) {
        QAction *item = language->addAction(choice.name);
        item->setData(choice.code);
        item->setChecked(choice.code == Language::current());
    }
    if (!language->currentAction()) {
        language->setCurrentItem(0);
    }
    ac->addAction(u"options_language"_s, language);
    connect(language, &KSelectAction::actionTriggered, this, [this](QAction *item) {
        changeLanguage(item->data().toString());
    });

    // The menu that belongs to the setup chooser.
    auto *setupButton = findChild<QToolButton *>(u"setupMenu"_s);
    for (const auto &name : {u"setup_new"_s, u"setup_duplicate"_s, u"setup_rename"_s, u"setup_delete"_s}) {
        setupButton->addAction(ac->action(name));
    }
    for (const auto &[button, name] : {std::pair{u"importButton"_s, u"import_profiles"_s},
                                       std::pair{u"removeButton"_s, u"remove_profile"_s},
                                       std::pair{u"findButton"_s, u"find_profiles"_s}}) {
        findChild<QToolButton *>(button)->setDefaultAction(ac->action(name));
    }
}

void MainWindow::setupHelpMenu()
{
    KActionCollection *ac = actionCollection();
    // Not part of this application, as in the sister applications.
    for (const auto name : {KStandardAction::ReportBug,
                            KStandardAction::Donate,
                            KStandardAction::WhatsThis,
                            KStandardAction::HelpContents,
                            KStandardAction::SwitchApplicationLanguage}) {
        if (QAction *action = ac->action(KStandardAction::name(name))) {
            action->setVisible(false);
            action->setEnabled(false);
        }
    }
    if (QAction *aboutApp = ac->action(KStandardAction::name(KStandardAction::AboutApp))) {
        disconnect(aboutApp, &QAction::triggered, nullptr, nullptr);
        connect(aboutApp, &QAction::triggered, this, [this] {
            auto *dialog = new AboutDialog(this);
            dialog->setAttribute(Qt::WA_DeleteOnClose);
            dialog->open();
        });
    }
}

QWidget *MainWindow::createHeader()
{
    auto *header = new QWidget(this);
    auto *layout = new QHBoxLayout(header);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *label = new QLabel(i18nc("@label:listbox", "&Setup:"), header);
    m_setupCombo = new QComboBox(header);
    m_setupCombo->setObjectName(u"setupCombo"_s);
    m_setupCombo->setMinimumContentsLength(18);
    m_setupCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    label->setBuddy(m_setupCombo);
    connect(m_setupCombo, &QComboBox::activated, this, &MainWindow::selectSetup);
    auto *menu = new QToolButton(header);
    menu->setObjectName(u"setupMenu"_s);
    menu->setIcon(QIcon::fromTheme(u"application-menu"_s));
    menu->setToolTip(i18nc("@info:tooltip", "Create, copy, rename or delete a setup"));
    menu->setAccessibleName(i18nc("@action:button", "Manage Setups"));
    menu->setPopupMode(QToolButton::InstantPopup);
    m_stateIcon = new QLabel(header);
    m_stateLabel = new KSqueezedTextLabel(header);
    m_stateLabel->setTextFormat(Qt::PlainText);
    m_stateLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_toggle = new QPushButton(header);
    m_toggle->setObjectName(u"toggleButton"_s);
    connect(m_toggle, &QPushButton::clicked, this, &MainWindow::toggleSpatial);
    layout->addWidget(label);
    layout->addWidget(m_setupCombo);
    layout->addWidget(menu);
    layout->addWidget(m_stateLabel, 1);
    layout->addWidget(m_stateIcon);
    layout->addWidget(m_toggle);
    return header;
}

QWidget *MainWindow::createProfilesPage()
{
    auto *splitter = new QSplitter(this);
    splitter->setChildrenCollapsible(false);

    auto *left = new QWidget(splitter);
    auto *leftLayout = new QVBoxLayout(left);
    m_profiles = new QTreeWidget(left);
    m_profiles->setObjectName(u"profileList"_s);
    m_profiles->setRootIsDecorated(false);
    m_profiles->setUniformRowHeights(true);
    m_profiles->setAlternatingRowColors(true);
    m_profiles->setHeaderLabels({i18nc("@title:column", "Profile"), i18nc("@title:column", "Database"), i18nc("@title:column", "Directions")});
    m_profiles->header()->setSectionResizeMode(NameColumn, QHeaderView::Stretch);
    m_profiles->header()->setSectionResizeMode(DatabaseColumn, QHeaderView::ResizeToContents);
    m_profiles->header()->setSectionResizeMode(DirectionsColumn, QHeaderView::ResizeToContents);
    m_profiles->header()->setStretchLastSection(false);
    connect(m_profiles, &QTreeWidget::currentItemChanged, this, &MainWindow::showProfile);
    connect(m_profiles, &QTreeWidget::itemActivated, this, &MainWindow::useProfile);
    leftLayout->addWidget(m_profiles, 1);
    auto *buttons = new QHBoxLayout;
    for (const auto &name : {u"importButton"_s, u"removeButton"_s, u"findButton"_s}) {
        auto *b = new QToolButton(left);
        b->setObjectName(name);
        b->setToolButtonStyle(name == "importButton"_L1 ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
        buttons->addWidget(b);
    }
    buttons->addStretch();
    leftLayout->addLayout(buttons);

    auto *right = new QWidget(splitter);
    auto *layout = new QVBoxLayout(right);
    m_profileTitle = new KSqueezedTextLabel(right);
    m_profileTitle->setTextFormat(Qt::PlainText);
    QFont f = m_profileTitle->font();
    f.setPointSizeF(f.pointSizeF() * 1.35);
    m_profileTitle->setFont(f);
    m_profileDetails = new QLabel(right);
    m_profileDetails->setTextFormat(Qt::RichText);
    m_profileDetails->setWordWrap(true);
    m_profileDetails->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_directionLabel = new QLabel(right);
    m_map = new DirectionMap(right);
    m_plot = new ResponsePlot(right);
    connect(m_map, &DirectionMap::directionChosen, this, [this](double azimuth, double elevation) {
        m_azimuth = azimuth;
        m_elevation = elevation;
        showResponse();
    });
    m_useButton = new QPushButton(QIcon::fromTheme(u"dialog-ok-apply"_s), i18nc("@action:button", "Use This Profile"), right);
    m_useButton->setObjectName(u"useButton"_s);
    connect(m_useButton, &QPushButton::clicked, this, &MainWindow::useProfile);
    m_listenButton = new QPushButton(QIcon::fromTheme(u"media-playback-start"_s), i18nc("@action:button", "Listen"), right);
    m_listenButton->setObjectName(u"listenButton"_s);
    m_listenButton->setToolTip(i18nc("@info:tooltip", "Plays noise that circles once around your head: front, left, rear, right"));
    connect(m_listenButton, &QPushButton::clicked, this, [this] {
        listen(selectedProfile(), Dsp::circle(), CircleSeconds);
    });
    auto *stop = new QPushButton(QIcon::fromTheme(u"media-playback-stop"_s), i18nc("@action:button", "Stop"), right);
    stop->setEnabled(false);
    connect(stop, &QPushButton::clicked, this, [this] {
        ++m_listenRequest;
        m_engine->stopPlaying();
    });
    connect(m_engine, &AudioEngine::playingChanged, stop, &QWidget::setEnabled);
    auto *actions = new QHBoxLayout;
    actions->addWidget(m_useButton);
    actions->addWidget(m_listenButton);
    actions->addWidget(stop);
    actions->addStretch();
    layout->addWidget(m_profileTitle);
    layout->addWidget(m_profileDetails);
    layout->addLayout(actions);
    layout->addWidget(m_directionLabel);
    layout->addWidget(m_map, 2);
    layout->addWidget(m_plot, 3);

    splitter->addWidget(left);
    splitter->addWidget(right);
    splitter->setStretchFactor(0, 2);
    splitter->setStretchFactor(1, 3);
    splitter->setSizes({430, 630});
    return splitter;
}

QWidget *MainWindow::createSpeakersPage()
{
    auto *splitter = new QSplitter(this);
    splitter->setChildrenCollapsible(false);
    m_room = new RoomView(splitter);
    m_room->setObjectName(u"roomView"_s);
    connect(m_room, &RoomView::moved, this, [this](int index, double azimuth, double elevation) {
        edit([&](Setup &s) {
            s.moveSpeaker(index, azimuth, elevation, m_mirror->isChecked());
        });
        showSpeakers();
    });
    connect(m_room, &RoomView::activated, this, &MainWindow::testSpeaker);

    auto *right = new QWidget(splitter);
    auto *layout = new QVBoxLayout(right);
    auto *top = new QHBoxLayout;
    auto *label = new QLabel(i18nc("@label:listbox", "&Layout:"), right);
    m_layoutCombo = new QComboBox(right);
    m_layoutCombo->setObjectName(u"layoutCombo"_s);
    label->setBuddy(m_layoutCombo);
    const auto layouts = Layout::all();
    for (const auto type : layouts) {
        m_layoutCombo->addItem(Layout::name(type), type);
    }
    connect(m_layoutCombo, &QComboBox::activated, this, [this](int index) {
        const auto type = Layout::Type(m_layoutCombo->itemData(index).toInt());
        if (type != setup().layout) {
            edit([type](Setup &s) {
                s.setLayout(type);
            });
            rebuildSpeakerTable();
            showSpeakers();
        }
    });
    auto *reset = new QPushButton(QIcon::fromTheme(u"edit-reset"_s), i18nc("@action:button", "Reset"), right);
    reset->setToolTip(i18nc("@info:tooltip", "Puts every speaker back in its standard position, at its standard level"));
    connect(reset, &QPushButton::clicked, this, [this] {
        actionCollection()->action(u"reset_speakers"_s)->trigger();
    });
    top->addWidget(label);
    top->addWidget(m_layoutCombo, 1);
    top->addWidget(reset);
    m_mirror = new QCheckBox(i18nc("@option:check", "Move left and right together"), right);
    m_mirror->setChecked(true);
    m_speakerTable = new QTableWidget(right);
    m_speakerTable->setObjectName(u"speakerTable"_s);
    m_speakerTable->setColumnCount(SpeakerColumns);
    m_speakerTable->setHorizontalHeaderLabels({i18nc("@title:column", "Speaker"),
                                               i18nc("@title:column", "Angle"),
                                               i18nc("@title:column", "Height"),
                                               i18nc("@title:column", "Distance"),
                                               i18nc("@title:column", "Level"),
                                               QString()});
    m_speakerTable->verticalHeader()->hide();
    m_speakerTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_speakerTable->horizontalHeader()->setSectionResizeMode(ChannelColumn, QHeaderView::Stretch);
    m_speakerTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_speakerTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_speakerTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_speakerTable->setShowGrid(false);
    connect(m_speakerTable, &QTableWidget::currentCellChanged, this, [this](int current) {
        if (!m_updating && current >= 0) {
            m_room->setSelected(current);
        }
    });
    connect(m_room, &RoomView::selectionChanged, this, [this](int index) {
        const QSignalBlocker blocker(m_speakerTable);
        m_speakerTable->setCurrentCell(index, ChannelColumn);
    });
    auto *hint = new QLabel(i18n("Angles run counterclockwise: 0° is ahead, 90° is left. Drag a speaker, or select it and use the arrow keys; "
                                 "double-click to hear it."),
                            right);
    hint->setWordWrap(true);
    layout->addLayout(top);
    layout->addWidget(m_mirror);
    layout->addWidget(m_speakerTable, 1);
    layout->addWidget(hint);
    splitter->addWidget(m_room);
    splitter->addWidget(right);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    return splitter;
}

QWidget *MainWindow::createPlaybackPage()
{
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *page = new QWidget(scroll);
    auto *form = new QFormLayout(page);
    form->setFormAlignment(Qt::AlignHCenter | Qt::AlignTop);
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);

    m_outputCombo = new QComboBox(page);
    m_outputCombo->setObjectName(u"outputCombo"_s);
    m_outputCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    connect(m_outputCombo, &QComboBox::activated, this, [this](int index) {
        const QString name = m_outputCombo->itemData(index).toString();
        edit([&name](Setup &s) {
            s.output = name;
        });
    });
    form->addRow(i18nc("@label:listbox", "&Headphones:"), m_outputCombo);

    m_gain = new QDoubleSpinBox(page);
    m_gain->setObjectName(u"gain"_s);
    m_gain->setRange(-30, 12);
    m_gain->setSingleStep(0.5);
    m_gain->setDecimals(1);
    m_gain->setSuffix(i18nc("@item:valuesuffix decibel", " dB"));
    m_gain->setToolTip(i18nc("@info:tooltip", "Several speakers add up in each ear. Lower this when loud parts sound distorted."));
    connect(m_gain, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        edit([value](Setup &s) {
            s.gain = value;
        });
    });
    form->addRow(i18nc("@label:spinbox", "&Volume:"), m_gain);

    m_normalize = new QCheckBox(i18nc("@option:check", "Play all profiles equally loud"), page);
    connect(m_normalize, &QCheckBox::toggled, this, [this](bool on) {
        edit([on](Setup &s) {
            s.normalize = on;
        });
    });
    form->addRow(QString(), m_normalize);

    m_blockSize = new QComboBox(page);
    m_blockSize->addItem(i18nc("@item:inlistbox block size", "Automatic"), 0);
    for (const int size : {64, 128, 256}) {
        m_blockSize->addItem(i18ncp("@item:inlistbox block size", "%1 sample", "%1 samples", size), size);
    }
    m_blockSize->setToolTip(i18nc("@info:tooltip", "Small blocks take more processor time, large blocks less"));
    connect(m_blockSize, &QComboBox::activated, this, [this](int index) {
        const int size = m_blockSize->itemData(index).toInt();
        edit([size](Setup &s) {
            s.blockSize = size;
        });
    });
    form->addRow(i18nc("@label:listbox", "&Block size:"), m_blockSize);

    auto *all = new QLabel(i18n("These settings are the same for all setups."), page);
    form->addItem(new QSpacerItem(0, all->sizeHint().height()));
    form->addRow(QString(), all);
    m_makeDefault = new QCheckBox(i18nc("@option:check", "Send the sound of all programs through SpatialSquid"), page);
    m_makeDefault->setObjectName(u"makeDefault"_s);
    m_makeDefault->setChecked(m_engine->makeDefault());
    m_makeDefault->setToolTip(i18nc("@info:tooltip", "Otherwise you choose SpatialSquid per program in the volume settings of Plasma"));
    connect(m_makeDefault, &QCheckBox::toggled, m_engine, &AudioEngine::setMakeDefault);
    form->addRow(QString(), m_makeDefault);
    m_autostart = new QCheckBox(i18nc("@option:check", "Turn on at login"), page);
    m_autostart->setObjectName(u"autostart"_s);
    connect(m_autostart, &QCheckBox::toggled, this, [this](bool on) {
        m_engine->setAutostart(on, setup());
    });
    form->addRow(QString(), m_autostart);
    scroll->setWidget(page);
    return scroll;
}

void MainWindow::edit(const std::function<void(Setup &)> &change)
{
    if (m_updating) {
        return;
    }
    change(m_store.setups[m_store.current]);
    save();
    m_engine->update(setup());
}

void MainWindow::save()
{
    const bool ok = m_store.save();
    if (!ok && !m_saveFailed) {
        showMessage(i18n("The setups cannot be saved. Is the disk full?"), KMessageWidget::Error);
    }
    m_saveFailed = !ok;
}

void MainWindow::selectSetup(int index)
{
    if (index < 0 || index >= m_store.setups.size()) {
        return;
    }
    m_store.current = index;
    save();
    showSetups();
    showSetup();
    m_engine->update(setup());
}

QString MainWindow::askName(const QString &title, const QString &name)
{
    bool ok = false;
    const QString answer = QInputDialog::getText(this, title, i18nc("@label:textbox", "Name:"), QLineEdit::Normal, name, &ok).simplified().left(100);
    return ok ? answer : QString();
}

void MainWindow::newSetup()
{
    const QString name = askName(i18nc("@title:window", "New Setup"), {});
    if (!name.isEmpty()) {
        Setup s = Setup::create(name, setup().layout, setup().profile);
        s.output = setup().output;
        m_store.setups << s;
        selectSetup(int(m_store.setups.size()) - 1);
    }
}

void MainWindow::duplicateSetup()
{
    Setup s = setup();
    s.id = Setup::create({}, s.layout, {}).id;
    s.name = i18nc("@item name of a copied setup", "%1 (copy)", s.name);
    m_store.setups.insert(m_store.current + 1, s);
    selectSetup(m_store.current + 1);
}

void MainWindow::renameSetup()
{
    const QString name = askName(i18nc("@title:window", "Rename Setup"), setup().name);
    if (!name.isEmpty() && name != setup().name) {
        edit([&name](Setup &s) {
            s.name = name;
        });
        showSetups();
    }
}

void MainWindow::deleteSetup()
{
    if (m_store.setups.size() < 2) {
        return;
    }
    const auto answer = KMessageBox::warningContinueCancel(this,
                                                           Qt::convertFromPlainText(i18n("Delete the setup “%1”? This cannot be undone.", setup().name)),
                                                           i18nc("@title:window", "Delete Setup"),
                                                           KStandardGuiItem::del());
    if (answer == KMessageBox::Continue) {
        m_store.setups.removeAt(m_store.current);
        selectSetup(std::min<int>(m_store.current, int(m_store.setups.size()) - 1));
    }
}

void MainWindow::toggleSpatial()
{
    if (m_engine->state() == AudioEngine::On || m_engine->state() == AudioEngine::Starting) {
        m_engine->turnOff();
        return;
    }
    const SofaInfo *info = m_library->info(setup().profile);
    if (!m_library->paths().contains(setup().profile) || (info && !info->isValid())) {
        showMessage(i18n("This setup has no usable profile. Choose one on the Profiles page first."), KMessageWidget::Warning);
        m_tabs->setCurrentIndex(0);
        return;
    }
    m_message->animatedHide();
    m_engine->turnOn(setup());
}

void MainWindow::showSetups()
{
    const QSignalBlocker blocker(m_setupCombo);
    m_setupCombo->clear();
    for (const Setup &s : std::as_const(m_store.setups)) {
        m_setupCombo->addItem(s.name);
    }
    m_setupCombo->setCurrentIndex(m_store.current);
    if (QAction *a = actionCollection()->action(u"setup_delete"_s)) {
        a->setEnabled(m_store.setups.size() > 1);
    }
}

void MainWindow::showSetup()
{
    {
        const QScopedValueRollback guard(m_updating, true);
        m_layoutCombo->setCurrentIndex(m_layoutCombo->findData(setup().layout));
        m_gain->setValue(setup().gain);
        m_normalize->setChecked(setup().normalize);
        m_blockSize->setCurrentIndex(m_blockSize->findData(setup().blockSize));
    }
    for (const QString &path : m_library->paths()) {
        updateProfileItem(path);
        if (path == setup().profile) {
            for (int i = 0; i < m_profiles->topLevelItemCount(); ++i) {
                if (m_profiles->topLevelItem(i)->data(NameColumn, PathRole).toString() == path) {
                    m_profiles->setCurrentItem(m_profiles->topLevelItem(i));
                }
            }
        }
    }
    rebuildSpeakerTable();
    showSpeakers();
    showOutputs();
    showProfile();
}

void MainWindow::showState()
{
    QString text;
    QString icon;
    bool on = false;
    switch (m_engine->state()) {
    case AudioEngine::Off:
        text = i18nc("@info:status", "Spatial sound is off");
        icon = u"audio-volume-muted"_s;
        break;
    case AudioEngine::Starting:
        text = i18nc("@info:status", "Starting…");
        icon = u"view-refresh"_s;
        on = true;
        break;
    case AudioEngine::On:
        text = i18nc("@info:status", "Spatial sound is on");
        icon = u"data-success"_s;
        on = true;
        break;
    case AudioEngine::Failed:
        text = i18nc("@info:status", "Spatial sound does not work");
        icon = u"data-error"_s;
        showMessage(m_engine->errorText(), KMessageWidget::Error);
        break;
    }
    m_stateLabel->setText(text);
    m_stateIcon->setPixmap(QIcon::fromTheme(icon).pixmap(22, 22));
    m_toggle->setText(on ? i18nc("@action:button", "Turn Off") : i18nc("@action:button", "Turn On"));
    m_toggle->setIcon(QIcon::fromTheme(on ? u"media-playback-stop"_s : u"media-playback-start"_s));
}

void MainWindow::showProfiles()
{
    const QString selected = selectedProfile().isEmpty() ? setup().profile : selectedProfile();
    {
        const QSignalBlocker blocker(m_profiles);
        m_profiles->clear();
        for (const QString &path : m_library->paths()) {
            auto *item = new QTreeWidgetItem(m_profiles);
            item->setData(NameColumn, PathRole, path);
            item->setToolTip(NameColumn, Qt::convertFromPlainText(path));
            updateProfileItem(path);
            if (path == selected) {
                m_profiles->setCurrentItem(item);
            }
        }
        if (!m_profiles->currentItem()) {
            m_profiles->setCurrentItem(m_profiles->topLevelItem(0));
        }
    }
    showProfile();
}

void MainWindow::updateProfileItem(const QString &path)
{
    for (int i = 0; i < m_profiles->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = m_profiles->topLevelItem(i);
        if (item->data(NameColumn, PathRole).toString() != path) {
            continue;
        }
        const SofaInfo *info = m_library->info(path);
        const bool used = path == setup().profile;
        SofaInfo name;
        name.path = path;
        item->setText(NameColumn, name.displayName());
        QFont f = m_profiles->font();
        f.setBold(used);
        item->setFont(NameColumn, f);
        const bool broken = info && !info->isValid();
        item->setIcon(NameColumn, QIcon::fromTheme(broken ? u"data-error"_s : used ? u"data-success"_s : u"audio-headphones"_s));
        if (info && info->isValid()) {
            item->setText(DatabaseColumn, info->databaseName.left(40));
            item->setText(DirectionsColumn, QLocale().toString(info->directions));
            item->setTextAlignment(DirectionsColumn, Qt::AlignRight | Qt::AlignVCenter);
        }
    }
}

QString MainWindow::selectedProfile() const
{
    const QTreeWidgetItem *item = m_profiles->currentItem();
    return item ? item->data(NameColumn, PathRole).toString() : QString();
}

void MainWindow::showProfile()
{
    const QString path = selectedProfile();
    const SofaInfo *info = m_library->info(path);
    const bool usable = info && info->isValid();
    m_useButton->setEnabled(usable && path != setup().profile);
    m_listenButton->setEnabled(usable);
    if (QAction *a = actionCollection()->action(u"use_profile"_s)) {
        a->setEnabled(m_useButton->isEnabled());
        actionCollection()->action(u"remove_profile"_s)->setEnabled(m_library->isOwn(path));
    }
    SofaInfo name;
    name.path = path;
    m_profileTitle->setText(path.isEmpty() ? i18n("No profiles yet") : name.displayName());
    if (!usable) {
        m_filters.reset();
        m_filtersPath.clear();
        m_map->setPositions({});
        QString text;
        if (path.isEmpty()) {
            text = i18n("Import a SOFA file, or drop one on this window. Many universities share measured profiles for free.");
        } else {
            text = info ? info->error : i18n("Reading the profile…");
        }
        m_profileDetails->setText(text.toHtmlEscaped());
        showResponse();
        return;
    }
    const QLocale locale;
    const QString distance = info->hasDistances()
        ? i18nc("@item distance range", "%1 to %2 m", locale.toString(info->minDistance, 'f', 2), locale.toString(info->maxDistance, 'f', 2))
        : i18nc("@item distance", "%1 m", locale.toString(info->maxDistance, 'f', 2));
    m_profileDetails->setText(u"<table>"_s + row(i18nc("@label", "Title:"), info->title) + row(i18nc("@label", "Measured on:"), info->listener)
                              + row(i18nc("@label", "Made by:"), info->organization) + row(i18nc("@label", "License:"), info->license)
                              + row(i18nc("@label", "Filters:"),
                                    i18n("%1 directions, %2 samples at %3 Hz",
                                         locale.toString(info->directions),
                                         locale.toString(info->samples),
                                         locale.toString(info->sampleRate, 'f', 0)))
                              + row(i18nc("@label", "Distance:"), distance) + u"</table>"_s);
    m_map->setPositions(info->positions);
    if (m_filtersPath != path) {
        m_filtersPath = path;
        m_filters.reset();
        // Large profiles take seconds to prepare.
        QThreadPool::globalInstance()->start([this, path, guard = QPointer(this)] {
            auto filters = SofaFilters::open(path);
            QMetaObject::invokeMethod(qApp, [guard, path, filters] {
                if (guard && guard->m_filtersPath == path) {
                    guard->m_filters = filters;
                    guard->showResponse();
                }
            });
        });
    }
    showResponse();
}

void MainWindow::showResponse()
{
    m_map->setDirection(m_azimuth, m_elevation);
    m_directionLabel->setText(i18n("What each ear hears from angle %1, height %2:", degrees(m_azimuth), degrees(m_elevation)));
    if (m_filters) {
        m_plot->setResponse(m_filters->response(m_azimuth, m_elevation), m_filters->sampleRate());
    } else {
        m_plot->clear();
    }
}

void MainWindow::rebuildSpeakerTable()
{
    const QScopedValueRollback guard(m_updating, true);
    m_speakerTable->setRowCount(0);
    m_speakerTable->setRowCount(int(setup().speakers.size()));
    const auto spin = [this](int row, int column, double min, double max, double step, int decimals, const QString &suffix, const QString &name, auto apply) {
        auto *box = new QDoubleSpinBox(m_speakerTable);
        box->setRange(min, max);
        box->setSingleStep(step);
        box->setDecimals(decimals);
        box->setSuffix(suffix);
        box->setFrame(false);
        box->setAccessibleName(name);
        connect(box, &QDoubleSpinBox::valueChanged, this, [this, row, apply](double value) {
            if (!m_updating) {
                m_room->setSelected(row);
                edit([&](Setup &s) {
                    apply(s, value);
                });
                showSpeakers();
            }
        });
        m_speakerTable->setCellWidget(row, column, box);
        return box;
    };
    const QString degree = u"°"_s;
    for (int i = 0; i < setup().speakers.size(); ++i) {
        const Speaker &s = setup().speakers[i];
        const QString name = Layout::channelName(s.channel);
        m_speakerTable->setItem(i, ChannelColumn, new QTableWidgetItem(name));
        if (!s.isLfe()) {
            auto *azimuth = spin(i, AzimuthColumn, 0, 359.9, 1, 0, degree, i18nc("@label accessible name", "Angle of %1", name), [this, i](Setup &x, double v) {
                x.moveSpeaker(i, v, x.speakers[i].elevation, m_mirror->isChecked());
            });
            azimuth->setRange(0, 359);
            azimuth->setWrapping(true);
            spin(i, ElevationColumn, -90, 90, 1, 0, degree, i18nc("@label accessible name", "Height of %1", name), [this, i](Setup &x, double v) {
                x.moveSpeaker(i, x.speakers[i].azimuth, v, m_mirror->isChecked());
            });
            spin(i,
                 DistanceColumn,
                 0.1,
                 10,
                 0.1,
                 1,
                 i18nc("@item:valuesuffix metre", " m"),
                 i18nc("@label accessible name", "Distance of %1", name),
                 [i](Setup &x, double v) {
                     x.speakers[i].distance = v;
                 });
        }
        spin(i,
             LevelColumn,
             -40,
             12,
             0.5,
             1,
             i18nc("@item:valuesuffix decibel", " dB"),
             i18nc("@label accessible name", "Level of %1", name),
             [i](Setup &x, double v) {
                 x.speakers[i].level = v;
             });
        if (!s.isLfe()) {
            auto *test = new QToolButton(m_speakerTable);
            test->setIcon(QIcon::fromTheme(u"media-playback-start"_s));
            test->setAutoRaise(true);
            test->setToolTip(i18nc("@info:tooltip", "Hear this speaker"));
            test->setAccessibleName(i18nc("@label accessible name", "Hear %1", name));
            connect(test, &QToolButton::clicked, this, [this, i] {
                m_room->setSelected(i);
                testSpeaker(i);
            });
            m_speakerTable->setCellWidget(i, TestColumn, test);
        }
    }
    m_speakerTable->resizeRowsToContents();
}

void MainWindow::showSpeakers()
{
    const QScopedValueRollback guard(m_updating, true);
    m_room->setSpeakers(setup().speakers);
    for (int i = 0; i < setup().speakers.size() && i < m_speakerTable->rowCount(); ++i) {
        const Speaker &s = setup().speakers[i];
        const auto set = [&](int column, double value) {
            if (auto *box = qobject_cast<QDoubleSpinBox *>(m_speakerTable->cellWidget(i, column))) {
                box->setValue(value);
            }
        };
        set(AzimuthColumn, s.azimuth);
        set(ElevationColumn, s.elevation);
        set(DistanceColumn, s.distance);
        set(LevelColumn, s.level);
    }
    m_speakerTable->setCurrentCell(m_room->selected(), ChannelColumn);
    // Most profiles are measured at one distance; then it changes nothing.
    const SofaInfo *info = m_library->info(setup().profile);
    m_speakerTable->setColumnHidden(DistanceColumn, !info || !info->hasDistances());
}

void MainWindow::showOutputs()
{
    const QSignalBlocker blocker(m_outputCombo);
    m_outputCombo->clear();
    m_outputCombo->addItem(i18nc("@item:inlistbox output device", "The device that was in use before"), QString());
    const auto outputs = m_engine->outputs();
    for (const auto &o : outputs) {
        m_outputCombo->addItem(o.description, o.name);
    }
    int index = m_outputCombo->findData(setup().output);
    if (index < 0) {
        m_outputCombo->addItem(i18nc("@item:inlistbox output device", "%1 (not connected)", setup().output), setup().output);
        index = m_outputCombo->count() - 1;
    }
    m_outputCombo->setCurrentIndex(index);
}

void MainWindow::useProfile()
{
    const QString path = selectedProfile();
    const SofaInfo *info = m_library->info(path);
    if (!info || !info->isValid() || path == setup().profile) {
        return;
    }
    edit([&path](Setup &s) {
        s.profile = path;
    });
    for (const QString &p : m_library->paths()) {
        updateProfileItem(p);
    }
    showProfile();
    showSpeakers();
}

void MainWindow::removeProfile()
{
    const QString path = selectedProfile();
    if (!m_library->isOwn(path)) {
        return;
    }
    QStringList users;
    for (const Setup &s : std::as_const(m_store.setups)) {
        if (s.profile == path) {
            users << s.name;
        }
    }
    if (!users.isEmpty()) {
        showMessage(i18n("This profile is used by: %1. Choose another profile there first.", users.join(u", "_s)), KMessageWidget::Warning);
        return;
    }
    SofaInfo name;
    name.path = path;
    const auto answer = KMessageBox::warningContinueCancel(this,
                                                           Qt::convertFromPlainText(i18n("Move the profile “%1” to the trash?", name.displayName())),
                                                           i18nc("@title:window", "Remove Profile"),
                                                           KGuiItem(i18nc("@action:button", "Move to Trash"), u"edit-delete"_s));
    QString error;
    if (answer == KMessageBox::Continue && !m_library->remove(path, &error)) {
        showMessage(error, KMessageWidget::Error);
    }
}

void MainWindow::chooseFiles()
{
    importFiles(QFileDialog::getOpenFileNames(this, i18nc("@title:window", "Import Profiles"), {}, i18n("SOFA profiles (*.sofa);;All files (*)")));
}

void MainWindow::importFiles(const QStringList &files)
{
    if (!files.isEmpty()) {
        showMessage(i18np("Importing a profile…", "Importing %1 profiles…", int(files.size())), KMessageWidget::Information);
        m_library->importFiles(files);
    }
}

void MainWindow::profilesImported(const QStringList &paths, const QStringList &errors)
{
    if (!paths.isEmpty()) {
        for (int i = 0; i < m_profiles->topLevelItemCount(); ++i) {
            if (m_profiles->topLevelItem(i)->data(NameColumn, PathRole).toString() == paths.constLast()) {
                m_profiles->setCurrentItem(m_profiles->topLevelItem(i));
            }
        }
        m_tabs->setCurrentIndex(0);
    }
    if (errors.isEmpty()) {
        showMessage(i18np("The profile has been imported.", "%1 profiles have been imported.", int(paths.size())), KMessageWidget::Positive);
    } else {
        showMessage(i18n("Not everything could be imported.") + u'\n' + errors.join(u'\n'), KMessageWidget::Error);
    }
}

void MainWindow::listen(const QString &profile, const std::vector<Dsp::Direction> &path, double seconds)
{
    if (profile.isEmpty()) {
        return;
    }
    const int request = ++m_listenRequest;
    const auto ready = profile == m_filtersPath ? m_filters : nullptr;
    QThreadPool::globalInstance()->start([guard = QPointer(this), request, profile, path, seconds, ready] {
        const auto filters = ready ? ready : SofaFilters::open(profile);
        const QByteArray wav = filters ? Dsp::renderNoise(*filters, path, seconds) : QByteArray();
        QMetaObject::invokeMethod(qApp, [guard, request, wav] {
            // Only the last request counts when several are clicked.
            if (guard && guard->m_listenRequest == request) {
                if (wav.isEmpty()) {
                    guard->showMessage(i18n("The profile cannot be used for a test sound."), KMessageWidget::Error);
                } else {
                    guard->m_engine->play(wav, guard->setup().output);
                }
            }
        });
    });
}

void MainWindow::testSpeaker(int index)
{
    if (index >= 0 && index < setup().speakers.size() && !setup().speakers[index].isLfe()) {
        const Speaker &s = setup().speakers[index];
        listen(setup().profile, {{s.azimuth, s.elevation, s.distance}}, SpeakerSeconds);
    }
}

void MainWindow::changeLanguage(const QString &code)
{
    if (code == Language::current()) {
        return;
    }
    Language::setCurrent(code);
    const auto answer = KMessageBox::questionTwoActions(this,
                                                        i18n("SpatialSquid restarts to show every part of the window in the new language. Restart now?"),
                                                        i18nc("@title:window", "Change Language"),
                                                        KGuiItem(i18nc("@action:button", "Restart Now"), u"view-refresh"_s),
                                                        KGuiItem(i18nc("@action:button", "Later"), u"chronometer"_s));
    if (answer != KMessageBox::PrimaryAction) {
        return;
    }
    QProcess process;
    process.setProgram(QCoreApplication::applicationFilePath());
    process.setProcessEnvironment(Language::originalEnvironment());
    if (process.startDetached()) {
        close();
    } else {
        showMessage(i18n("Could not restart SpatialSquid. The new language is used the next time it starts."), KMessageWidget::Warning);
    }
}

void MainWindow::showMessage(const QString &text, int type)
{
    m_message->setMessageType(KMessageWidget::MessageType(type));
    m_message->setText(text);
    m_message->animatedShow();
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    const auto urls = event->mimeData()->urls();
    if (std::any_of(urls.begin(), urls.end(), [](const QUrl &u) {
            return u.isLocalFile();
        })) {
        event->acceptProposedAction();
    }
}

void MainWindow::dropEvent(QDropEvent *event)
{
    QStringList files;
    const auto urls = event->mimeData()->urls();
    for (const QUrl &u : urls) {
        if (u.isLocalFile()) {
            files << u.toLocalFile();
        }
    }
    event->acceptProposedAction();
    importFiles(files);
}
