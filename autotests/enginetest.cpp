// SPDX-License-Identifier: GPL-3.0-or-later
// Turns the real engine on and off. Started by itests/engine.sh, in a
// PipeWire of its own; the arguments are a work folder and the unit folder.
#include "audioengine.h"
#include "dsp.h"
#include "sofafile.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>

#include <cstdio>

using namespace Qt::StringLiterals;

namespace
{
bool waitFor(const std::function<bool()> &condition, int ms = 12000)
{
    QElapsedTimer t;
    t.start();
    while (!condition() && t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents, 50);
    }
    return condition();
}

QByteArray dump()
{
    QProcess p;
    p.start(u"pw-dump"_s, {u"--no-colors"_s});
    p.waitForFinished();
    return p.readAllStandardOutput();
}

int failures = 0;
void check(bool ok, const char *what)
{
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    failures += ok ? 0 : 1;
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(u"spatialsquid-enginetest"_s);
    QStandardPaths::setTestModeEnabled(true);
    const QStringList a = QCoreApplication::arguments();
    if (a.size() < 3) {
        return 1;
    }
    const bool changeDefault = !a.contains(u"--keep-default"_s);
    KSharedConfig::openConfig()->group(u"Audio"_s).writeEntry("MakeDefault", changeDefault);
    const QString config = a[1] + u"/filter-chain.conf"_s;
    const QByteArray sink = "spatialsquid_sink";

    AudioEngine engine(config, a[2], true);
    QObject::connect(&engine, &AudioEngine::failed, [](const QString &text) {
        std::printf("message: %s\n", qPrintable(text));
    });
    check(waitFor([&] {
              return !engine.outputs().isEmpty();
          }),
          "finds the output devices");
    check(engine.state() == AudioEngine::Off, "is off at first");
    const QString before = AudioEngine::parseDump(dump()).defaultSink;

    Setup setup = Setup::create(u"Engine test"_s, Layout::Stereo, u"/usr/share/libmysofa/MIT_KEMAR_normal_pinna.sofa"_s);
    engine.turnOn(setup);
    check(waitFor([&] {
              return engine.state() == AudioEngine::On;
          }),
          "turns on");
    if (engine.state() != AudioEngine::On) {
        std::printf("%s\n", qPrintable(engine.errorText()));
    }
    if (changeDefault) {
        check(waitFor([&] {
                  return AudioEngine::parseDump(dump()).defaultSink.toUtf8() == sink;
              }),
              "becomes the default device");
    } else {
        check(AudioEngine::parseDump(dump()).defaultSink == before, "leaves the default device alone");
    }

    // Some versions of PipeWire (1.6.2) report a changed value only while sound
    // is playing. Not in the user's own session: the noise would be heard.
    QProcess player;
    if (changeDefault) {
        const auto filters = SofaFilters::open(setup.profile);
        QFile noise(a[1] + u"/noise.wav"_s);
        check(filters && noise.open(QIODevice::WriteOnly) && noise.write(Dsp::renderNoise(*filters, {}, 20)) > 0, "makes a test sound");
        noise.close();
        player.start(u"pw-play"_s, {u"--target"_s, QString::fromUtf8(sink), noise.fileName()});
    }
    setup.moveSpeaker(0, 77, 0, true);
    engine.update(setup);
    check(waitFor([&] {
              return dump().contains("77.0");
          }),
          "moves a speaker while running");
    check(engine.state() == AudioEngine::On, "without a restart");
    player.kill();
    player.waitForFinished();
    waitFor(
        [] {
            return false;
        },
        700);
    QFile f(config);
    check(f.open(QIODevice::ReadOnly) && f.readAll().contains("\"Azimuth\" = 77.000000"), "remembers the move for the next login");

    const int id = AudioEngine::parseDump(dump()).sinkId;
    setup.setLayout(Layout::Surround51);
    engine.update(setup);
    check(waitFor([&] {
              const auto s = AudioEngine::parseDump(dump());
              return engine.state() == AudioEngine::On && s.sinkId >= 0 && s.sinkId != id;
          }),
          "restarts for another layout");

    engine.turnOff();
    check(waitFor([&] {
              return engine.state() == AudioEngine::Off && AudioEngine::parseDump(dump()).sinkId < 0;
          }),
          "turns off");
    check(waitFor([&] {
              return AudioEngine::parseDump(dump()).defaultSink == before;
          }),
          "gives the default device back");

    if (changeDefault) {
        QFile broken(a[1] + u"/broken"_s); // tells the stand-in for systemctl not to start
        check(broken.open(QIODevice::WriteOnly), "prepares a failing service");
        broken.close();
        engine.turnOn(setup);
        check(waitFor([&] {
                  return engine.state() == AudioEngine::Failed;
              }),
              "reports a service that does not start");
        std::printf("%s\n", qPrintable(engine.errorText()));
    }

    setup.profile = a[1] + u"/missing.sofa"_s;
    engine.turnOn(setup);
    check(waitFor(
              [&] {
                  return engine.state() == AudioEngine::Failed && engine.errorText().contains(u"missing.sofa"_s);
              },
              2000),
          "reports a profile that is gone");
    std::printf("%s\n", qPrintable(engine.errorText()));
    return failures ? 1 : 0;
}
