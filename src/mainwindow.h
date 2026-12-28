// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "audioengine.h"
#include "dsp.h"
#include "profilelibrary.h"
#include "setup.h"

#include <KXmlGuiWindow>

#include <memory>

class DirectionMap;
class KMessageWidget;
class KSqueezedTextLabel;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QTabWidget;
class QTableWidget;
class QTreeWidget;
class QTreeWidgetItem;
class ResponsePlot;
class RoomView;

class MainWindow : public KXmlGuiWindow
{
    Q_OBJECT
public:
    struct Options {
        QString dataFolder; // empty: the user's own
        QStringList systemFolders; // empty: those of the system
        bool live = true; // false: never touch the sound system, for tests
    };
    explicit MainWindow(const Options &options, QWidget *parent = nullptr);
    ~MainWindow() override;

    void importFiles(const QStringList &files);
    AudioEngine *engine() const
    {
        return m_engine;
    }
    const Setup &setup() const
    {
        return m_store.setups.at(m_store.current);
    }

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void setupActions();
    void setupHelpMenu();
    QWidget *createHeader();
    QWidget *createProfilesPage();
    QWidget *createSpeakersPage();
    QWidget *createPlaybackPage();

    // Every change goes through here: stores it and lets it be heard.
    void edit(const std::function<void(Setup &)> &change);
    void save();
    void selectSetup(int index);
    void newSetup();
    void duplicateSetup();
    void renameSetup();
    void deleteSetup();
    QString askName(const QString &title, const QString &name);
    void toggleSpatial();

    void showSetups();
    void showSetup();
    void showState();
    void showProfiles();
    void updateProfileItem(const QString &path);
    void showProfile();
    void showSpeakers();
    void rebuildSpeakerTable();
    void showOutputs();
    void showResponse();

    QString selectedProfile() const;
    void useProfile();
    void removeProfile();
    void chooseFiles();
    void profilesImported(const QStringList &paths, const QStringList &errors);
    void listen(const QString &profile, const std::vector<Dsp::Direction> &path, double seconds);
    void testSpeaker(int index);
    void changeLanguage(const QString &code);
    void showMessage(const QString &text, int type);

    SetupStore m_store;
    ProfileLibrary *m_library;
    AudioEngine *m_engine;
    std::shared_ptr<SofaFilters> m_filters;
    QString m_filtersPath;
    double m_azimuth = 30;
    double m_elevation = 0;
    int m_listenRequest = 0;
    bool m_updating = false;
    bool m_saveFailed = false;

    KMessageWidget *m_message = nullptr;
    QTabWidget *m_tabs = nullptr;
    QComboBox *m_setupCombo = nullptr;
    QLabel *m_stateIcon = nullptr;
    KSqueezedTextLabel *m_stateLabel = nullptr;
    QPushButton *m_toggle = nullptr;

    QTreeWidget *m_profiles = nullptr;
    KSqueezedTextLabel *m_profileTitle = nullptr;
    QLabel *m_profileDetails = nullptr;
    QLabel *m_directionLabel = nullptr;
    DirectionMap *m_map = nullptr;
    ResponsePlot *m_plot = nullptr;
    QPushButton *m_useButton = nullptr;
    QPushButton *m_listenButton = nullptr;

    RoomView *m_room = nullptr;
    QComboBox *m_layoutCombo = nullptr;
    QCheckBox *m_mirror = nullptr;
    QTableWidget *m_speakerTable = nullptr;

    QComboBox *m_outputCombo = nullptr;
    QDoubleSpinBox *m_gain = nullptr;
    QCheckBox *m_normalize = nullptr;
    QComboBox *m_blockSize = nullptr;
    QCheckBox *m_makeDefault = nullptr;
    QCheckBox *m_autostart = nullptr;
};
