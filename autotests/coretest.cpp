// SPDX-License-Identifier: GPL-3.0-or-later
#include "dsp.h"
#include "pipewireconfig.h"
#include "profilelibrary.h"
#include "setup.h"
#include "sofafile.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>

#include <cmath>
#include <numbers>

using namespace Qt::StringLiterals;

namespace
{
const auto Kemar = u"/usr/share/libmysofa/MIT_KEMAR_normal_pinna.sofa"_s;

double energy(const std::vector<float> &v)
{
    double e = 0;
    for (const float x : v) {
        e += double(x) * x;
    }
    return e;
}

size_t onset(const std::vector<float> &v)
{
    float peak = 0;
    for (const float x : v) {
        peak = std::max(peak, std::abs(x));
    }
    for (size_t i = 0; i < v.size(); ++i) {
        if (std::abs(v[i]) > peak * 0.2F) {
            return i;
        }
    }
    return v.size();
}

std::pair<double, double> wavLevels(const QByteArray &wav)
{
    double l = 0;
    double r = 0;
    for (qsizetype i = 44; i + 3 < wav.size(); i += 4) {
        const double a = qFromLittleEndian<qint16>(wav.constData() + i);
        const double b = qFromLittleEndian<qint16>(wav.constData() + i + 2);
        l += a * a;
        r += b * b;
    }
    return {std::sqrt(l), std::sqrt(r)};
}
}

class CoreTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void fftFindsATone()
    {
        std::vector<std::complex<double>> data(256);
        for (size_t i = 0; i < data.size(); ++i) {
            data[i] = std::cos(2 * std::numbers::pi * 10 * double(i) / 256);
        }
        const auto original = data;
        Dsp::fft(data);
        QVERIFY(std::abs(data[10].real() - 128) < 1e-9);
        QVERIFY(std::abs(data[11]) < 1e-9);
        Dsp::fft(data, true);
        for (size_t i = 0; i < data.size(); ++i) {
            QVERIFY(std::abs(data[i] - original[i]) < 1e-12);
        }
    }

    void magnitudeOfAnImpulseIsFlat()
    {
        const auto db = Dsp::magnitudeDb({0, 0.5F, 0}, 64);
        QCOMPARE(db.size(), size_t(33));
        for (const double v : db) {
            QVERIFY(std::abs(v + 6.0206) < 0.001);
        }
    }

    void readsTheReferenceProfile()
    {
        if (!QFile::exists(Kemar)) {
            QSKIP("libmysofa's profiles are not installed");
        }
        const SofaInfo info = Sofa::readInfo(Kemar);
        QVERIFY2(info.isValid(), qPrintable(info.error));
        QCOMPARE(info.directions, 710);
        QCOMPARE(info.positions.size(), 710);
        QCOMPARE(info.conventions, u"SimpleFreeFieldHRIR"_s);
        QVERIFY(!info.hasDistances());
        for (const QPointF &p : info.positions) {
            QVERIFY(p.x() >= 0 && p.x() < 360 && p.y() >= -90 && p.y() <= 90);
        }
    }

    void leftIsLeft()
    {
        if (!QFile::exists(Kemar)) {
            QSKIP("libmysofa's profiles are not installed");
        }
        const auto filters = SofaFilters::open(Kemar);
        QVERIFY(filters);
        const HrirPair left = filters->response(90, 0);
        QVERIFY(energy(left.left) > 4 * energy(left.right));
        QVERIFY(onset(left.left) < onset(left.right));
        const HrirPair right = filters->response(270, 0);
        QVERIFY(energy(right.right) > 4 * energy(right.left));

        const auto [l, r] = wavLevels(Dsp::renderNoise(*filters, {{90, 0, 1}}, 0.3));
        QVERIFY(l > 1.5 * r);
        // Without a path the sound comes from the front.
        QCOMPARE(Dsp::renderNoise(*filters, {}, 0.3), Dsp::renderNoise(*filters, {{0, 0, 1}}, 0.3));
        const QByteArray circle = Dsp::renderNoise(*filters, Dsp::circle(), 1);
        QVERIFY(circle.startsWith("RIFF"));
        QCOMPARE(qFromLittleEndian<quint32>(circle.constData() + 40), quint32(circle.size() - 44));
        QVERIFY(circle.size() > 48000 * 4);
    }

    void refusesOtherFiles_data()
    {
        QTest::addColumn<QByteArray>("contents");
        QTest::newRow("empty") << QByteArray();
        QTest::newRow("text") << QByteArray("this is not a SOFA file");
        QTest::newRow("only the HDF5 signature") << QByteArray("\x89HDF\r\n\x1a\n", 8) + QByteArray(200, '\0');
        QFile f(Kemar);
        if (f.open(QIODevice::ReadOnly)) {
            const QByteArray all = f.readAll();
            QTest::newRow("cut in half") << all.left(all.size() / 2);
        }
    }

    void refusesOtherFiles()
    {
        QFETCH(QByteArray, contents);
        QTemporaryDir dir;
        const QString path = dir.filePath(u"x.sofa"_s);
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(contents);
        f.close();
        QVERIFY(!Sofa::readInfo(path).isValid());
        QVERIFY(!SofaFilters::open(path));
        const auto result = ProfileLibrary::importFile(path, dir.filePath(u"library"_s));
        QVERIFY(!result.error.isEmpty());
        QVERIFY(!QFile::exists(dir.filePath(u"library"_s)));
    }

    void libraryImports()
    {
        if (!QFile::exists(Kemar)) {
            QSKIP("libmysofa's profiles are not installed");
        }
        QTemporaryDir dir;
        const QString folder = dir.filePath(u"profiles"_s);
        ProfileLibrary library(folder, {u"/usr/share/libmysofa"_s});
        QSignalSpy imported(&library, &ProfileLibrary::imported);
        QSignalSpy read(&library, &ProfileLibrary::infoRead);
        library.importFiles({Kemar, Kemar, u"/nonexistent.sofa"_s});
        QVERIFY(imported.wait(20000));
        // The same file twice is one profile.
        QCOMPARE(QDir(folder).entryList(QDir::Files).size(), 1);
        QCOMPARE(imported[0][1].toStringList().size(), 1);
        const QString own = folder + u"/MIT_KEMAR_normal_pinna.sofa"_s;
        QVERIFY(library.paths().contains(own));
        QTRY_VERIFY_WITH_TIMEOUT(library.info(own), 20000);
        QVERIFY(library.isOwn(own));
        QVERIFY(!library.isOwn(Kemar));
        QString error;
        QVERIFY(!library.remove(Kemar, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(QFile::exists(Kemar));
    }

    void sameNameOtherContents()
    {
        if (!QFile::exists(Kemar)) {
            QSKIP("libmysofa's profiles are not installed");
        }
        QTemporaryDir dir;
        QFile existing(dir.filePath(u"MIT_KEMAR_normal_pinna.sofa"_s));
        QVERIFY(existing.open(QIODevice::WriteOnly));
        existing.write("mine");
        existing.close();
        const auto result = ProfileLibrary::importFile(Kemar, dir.path());
        QVERIFY(result.path.endsWith(u" (2).sofa"_s));
        QCOMPARE(existing.size(), 4);
    }

    void mirrorsSpeakers()
    {
        Setup s = Setup::create(u"x"_s, Layout::Surround714, {});
        QCOMPARE(s.speakers.size(), 12);
        s.moveSpeaker(0, 45, 10, true);
        QCOMPARE(s.speakers[0].azimuth, 45.0);
        QCOMPARE(s.speakers[1].azimuth, 315.0);
        QCOMPARE(s.speakers[1].elevation, 10.0);
        s.moveSpeaker(0, 20, 0, false);
        QCOMPARE(s.speakers[1].azimuth, 315.0);
        s.moveSpeaker(3, 20, 0, true); // the subwoofer stays
        QCOMPARE(s.speakers[3].azimuth, 0.0);
        s.moveSpeaker(99, 20, 0, true);
        QCOMPARE(normalizedAzimuth(-30), 330.0);
        QCOMPARE(normalizedAzimuth(720), 0.0);
    }

    void storesSetups()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(u"sub/setups.json"_s);
        SetupStore store(file);
        QVERIFY(store.load());
        QVERIFY(store.setups.isEmpty());
        Setup s = Setup::create(u"Filmavond é"_s, Layout::Surround51, u"/a b.sofa"_s);
        s.moveSpeaker(0, 40, 5, true);
        s.speakers[2].level = -3;
        s.gain = 2;
        s.normalize = false;
        s.blockSize = 128;
        s.output = u"alsa"_s;
        store.setups << Setup::create(u"First"_s, Layout::Stereo, {}) << s;
        store.current = 1;
        QVERIFY(store.save());
        SetupStore again(file);
        QVERIFY(again.load());
        QCOMPARE(again.current, 1);
        QCOMPARE(again.setups[1].toJson(), s.toJson());
    }

    void survivesDamagedSetups()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(u"setups.json"_s);
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{ broken");
        f.close();
        SetupStore store(file);
        QVERIFY(!store.load());
        QVERIFY(QFile::exists(file + u".damaged"_s));

        const Setup s =
            Setup::fromJson(QJsonObject{{u"layout"_s, u"9.9"_s},
                                        {u"gain"_s, 1e9},
                                        {u"blockSize"_s, 7},
                                        {u"speakers"_s, QJsonArray{QJsonObject{{u"channel"_s, u"FL"_s}, {u"azimuth"_s, u"x"_s}, {u"level"_s, 500}}, 3}}});
        QCOMPARE(s.layout, Layout::Stereo);
        QCOMPARE(s.gain, 12.0);
        QCOMPARE(s.blockSize, 0);
        QCOMPARE(s.speakers[0].azimuth, 30.0);
        QCOMPARE(s.speakers[0].level, 12.0);
        QVERIFY(!s.id.isEmpty() && !s.name.isEmpty());
    }

    void onlyStructuralChangesRestart()
    {
        Setup s = Setup::create(u"x"_s, Layout::Surround71, u"/a.sofa"_s);
        const QByteArray before = PipeWireConfig::signature(s);
        QCOMPARE(PipeWireConfig::signatureOf(PipeWireConfig::configuration(s)), before);
        s.moveSpeaker(0, 50, 20, true);
        s.gain = 3;
        s.speakers[4].level = -5;
        QCOMPARE(PipeWireConfig::signature(s), before);
        Setup other = s;
        other.profile = u"/b.sofa"_s;
        QVERIFY(PipeWireConfig::signature(other) != before);
        other = s;
        other.output = u"x"_s;
        QVERIFY(PipeWireConfig::signature(other) != before);
        other = s;
        other.setLayout(Layout::Surround51);
        QVERIFY(PipeWireConfig::signature(other) != before);
    }

    void quotesNames()
    {
        const Setup s = Setup::create(u"a\" } evil = { %2 \\"_s, Layout::Stereo, u"/x \"y\" %1.sofa"_s);
        const QByteArray c = PipeWireConfig::configuration(s);
        const QByteArray expected1 = "\"SpatialSquid: a\\\" } evil = { %2 \\\\\"";
        QVERIFY(c.contains(expected1));
        const QByteArray expected2 = "filename = \"/x \\\"y\\\" %1.sofa\"";
        QVERIFY(c.contains(expected2));
        const QByteArray unit = PipeWireConfig::serviceUnit(u"/usr/bin/pipewire"_s, u"/home/a b/50%$x.conf"_s);
        const QByteArray expected3 = "ExecStart=\"/usr/bin/pipewire\" -c \"/home/a b/50%%$$x.conf\"";
        QVERIFY(unit.contains(expected3));
    }
};

QTEST_GUILESS_MAIN(CoreTest)
#include "coretest.moc"
