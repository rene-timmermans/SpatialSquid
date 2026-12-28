// SPDX-License-Identifier: GPL-3.0-or-later
#include "mainwindow.h"
#include "roomview.h"

#include <KActionCollection>
#include <KLocalizedString>

#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QMenuBar>
#include <QPushButton>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTreeWidget>

using namespace Qt::StringLiterals;

class GuiTest : public QObject
{
    Q_OBJECT
private:
    QTemporaryDir m_dir;
    MainWindow::Options options() const
    {
        return {m_dir.path(), {u"/usr/share/libmysofa"_s}, false};
    }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        KLocalizedString::setApplicationDomain("spatialsquid");
        KLocalizedString::addDomainLocaleDir("spatialsquid", QStringLiteral(BUILD_LOCALE_DIR));
        QCoreApplication::setApplicationName(u"spatialsquid"_s); // finds the menus
        if (!QFile::exists(u"/usr/share/libmysofa/MIT_KEMAR_normal_pinna.sofa"_s)) {
            QSKIP("libmysofa's profiles are not installed");
        }
    }

    void walksThePages()
    {
        MainWindow window(options());
        window.resize(1100, 780);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.menuBar()->actions().size() >= 5);
        auto *setups = window.findChild<QComboBox *>(u"setupCombo"_s);
        QCOMPARE(setups->count(), 2);
        setups->setCurrentIndex(1);
        Q_EMIT setups->activated(1);
        QCOMPARE(window.setup().layout, Layout::Surround71);
        auto *table = window.findChild<QTableWidget *>(u"speakerTable"_s);
        QCOMPARE(table->rowCount(), 8);
        QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QPushButton *>(u"listenButton"_s)->isEnabled(), 20000);
        QTest::qWait(1500);

        auto *tabs = window.findChild<QTabWidget *>();
        const QString shots = qEnvironmentVariable("SPATIALSQUID_SCREENSHOT_DIR");
        for (int i = 0; i < tabs->count(); ++i) {
            tabs->setCurrentIndex(i);
            QTest::qWait(150);
            if (!shots.isEmpty()) {
                QVERIFY(window.grab().save(shots + u"/page%1.png"_s.arg(i)));
            }
        }
    }

    void editsAndRemembers()
    {
        {
            MainWindow window(options());
            window.show();
            QCOMPARE(window.setup().layout, Layout::Surround71); // chosen in the test before
            window.findChild<QTabWidget *>()->setCurrentIndex(1);
            QTest::qWait(50);
            auto *room = window.findChild<RoomView *>();
            const QPoint from = room->speakerPosition(0).toPoint();
            const QPoint to(room->width() / 2 - 100, room->height() / 2 - 100); // 45 degrees left
            QTest::mousePress(room, Qt::LeftButton, {}, from);
            QTest::mouseMove(room, to);
            QTest::mouseRelease(room, Qt::LeftButton, {}, to);
            QVERIFY(std::abs(window.setup().speakers[0].azimuth - 45) <= 1);
            QVERIFY(std::abs(window.setup().speakers[1].azimuth - 315) <= 1);
            auto *table = window.findChild<QTableWidget *>(u"speakerTable"_s);
            QCOMPARE(qobject_cast<QDoubleSpinBox *>(table->cellWidget(0, 1))->value(), window.setup().speakers[0].azimuth);
            qobject_cast<QDoubleSpinBox *>(table->cellWidget(0, 4))->setValue(-4);
            QCOMPARE(window.setup().speakers[0].level, -4.0);
            window.findChild<QDoubleSpinBox *>(u"gain"_s)->setValue(-9);
            window.actionCollection()->action(u"setup_duplicate"_s)->trigger();
            QCOMPARE(window.findChild<QComboBox *>(u"setupCombo"_s)->count(), 3);
            window.actionCollection()->action(u"reset_speakers"_s)->trigger();
            QCOMPARE(window.setup().speakers[0].azimuth, 30.0);
            QCOMPARE(window.setup().gain, -9.0);
        }
        MainWindow window(options());
        QCOMPARE(window.findChild<QComboBox *>(u"setupCombo"_s)->count(), 3);
        QCOMPARE(window.setup().gain, -9.0);
        // Nothing may have touched the sound service.
        QVERIFY(!QFile::exists(m_dir.filePath(u"filter-chain.conf"_s)));
    }

    void importsADroppedFile()
    {
        MainWindow window(options());
        window.show();
        auto *list = window.findChild<QTreeWidget *>(u"profileList"_s);
        const int before = list->topLevelItemCount();
        window.importFiles({u"/usr/share/libmysofa/MIT_KEMAR_normal_pinna.sofa"_s});
        QTRY_COMPARE_WITH_TIMEOUT(list->topLevelItemCount(), before + 1, 20000);
        auto *use = window.findChild<QPushButton *>(u"useButton"_s);
        QTRY_VERIFY_WITH_TIMEOUT(use->isEnabled(), 20000);
        use->click();
        QVERIFY(window.setup().profile.startsWith(m_dir.path()));
        QVERIFY(!use->isEnabled());
    }

    void readsPipeWire()
    {
        const auto s = AudioEngine::parseDump(R"([
            {"id": 40, "type": "PipeWire:Interface:Node", "info": {"props": {"node.name": "alsa_a", "node.description": "Headset", "media.class": "Audio/Sink"}}},
            {"id": 41, "type": "PipeWire:Interface:Node", "info": {"props": {"node.name": "mic", "media.class": "Audio/Source"}}},
            {"id": 42, "type": "PipeWire:Interface:Node", "info": {"props": {"node.name": "spatialsquid_sink", "media.class": "Audio/Sink"}}},
            {"id": 43, "type": "PipeWire:Interface:Node", "info": null},
            {"id": 44, "type": "PipeWire:Interface:Metadata", "props": {"metadata.name": "default"}, "metadata": [
                {"subject": 0, "key": "default.audio.sink", "type": "Spa:String:JSON", "value": {"name": "alsa_a"}},
                {"subject": 0, "key": "default.configured.audio.sink", "type": "Spa:String:JSON", "value": {"name": "spatialsquid_sink"}}]}
        ])");
        QVERIFY(s.valid);
        QCOMPARE(s.sinkId, 42);
        QCOMPARE(s.outputs.size(), 1);
        QCOMPARE(s.outputs[0].description, u"Headset"_s);
        QCOMPARE(s.defaultSink, u"alsa_a"_s);
        QCOMPARE(s.configuredSink, u"spatialsquid_sink"_s);
        QVERIFY(!AudioEngine::parseDump("not json").valid);
    }
};

QTEST_MAIN(GuiTest)
#include "guitest.moc"
