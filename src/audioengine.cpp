// SPDX-License-Identifier: GPL-3.0-or-later
#include "audioengine.h"

#include "pipewireconfig.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryFile>

#include <cmath>

using namespace Qt::StringLiterals;

namespace
{
constexpr int IdlePollMs = 3000;
constexpr int StartPollMs = 250;
constexpr int StartTimeoutMs = 6000;
constexpr int ProcessTimeoutMs = 15000;
const auto Service = u"spatialsquid.service"_s;
const auto DefaultKey = u"default.configured.audio.sink"_s;

KConfigGroup settings()
{
    return KSharedConfig::openConfig()->group(u"Audio"_s);
}

bool writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit();
}
}

AudioEngine::AudioEngine(const QString &configFile, const QString &unitFolder, bool live, QObject *parent)
    : QObject(parent)
    , m_configFile(configFile)
    , m_unitFolder(unitFolder)
    , m_live(live)
{
    m_makeDefault = settings().readEntry("MakeDefault", true);
    QFile f(m_configFile);
    if (f.open(QIODevice::ReadOnly)) {
        m_runningSignature = PipeWireConfig::signatureOf(f.readAll());
    }
    connect(&m_poll, &QTimer::timeout, this, &AudioEngine::refresh);
    m_controlTimer.setSingleShot(true);
    m_controlTimer.setInterval(40);
    connect(&m_controlTimer, &QTimer::timeout, this, &AudioEngine::sendControls);
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(500);
    connect(&m_saveTimer, &QTimer::timeout, this, [this] {
        writeFiles(m_setup);
    });
    m_restartTimer.setSingleShot(true);
    m_restartTimer.setInterval(300);
    connect(&m_restartTimer, &QTimer::timeout, this, &AudioEngine::restart);
    if (m_live) {
        m_poll.start(IdlePollMs);
        refresh();
        run(u"systemctl"_s, {u"--user"_s, u"is-enabled"_s, Service}, [this](bool ok, const QByteArray &, const QByteArray &) {
            m_autostart = ok;
            Q_EMIT autostartChanged();
        });
    }
}

AudioEngine::~AudioEngine()
{
    // The next login starts from the file: do not lose the last change.
    if (m_saveTimer.isActive()) {
        writeFiles(m_setup);
    }
    const auto processes = findChildren<QProcess *>();
    for (QProcess *p : processes) {
        p->disconnect(this);
        if (p == m_player) {
            p->kill();
        }
        p->waitForFinished(2000);
    }
}

QStringList AudioEngine::missingPrograms()
{
    QStringList missing;
    for (const auto &name : {u"pipewire"_s, u"pw-dump"_s, u"pw-cli"_s, u"pw-metadata"_s, u"pw-play"_s, u"systemctl"_s}) {
        if (QStandardPaths::findExecutable(name).isEmpty()) {
            missing << name;
        }
    }
    return missing;
}

void AudioEngine::run(const QString &program, const QStringList &arguments, const Done &done)
{
    if (!m_live) {
        return;
    }
    auto *p = new QProcess(this);
    auto *timeout = new QTimer(p);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, p, &QProcess::kill);
    connect(p, &QProcess::finished, this, [p, done](int code, QProcess::ExitStatus status) {
        p->deleteLater();
        done(status == QProcess::NormalExit && code == 0, p->readAllStandardOutput(), p->readAllStandardError());
    });
    connect(p, &QProcess::errorOccurred, this, [p, done](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            p->deleteLater();
            done(false, {}, p->errorString().toUtf8());
        }
    });
    timeout->start(ProcessTimeoutMs);
    p->start(program, arguments);
}

AudioEngine::Snapshot AudioEngine::parseDump(const QByteArray &json)
{
    Snapshot s;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isArray()) {
        return s;
    }
    s.valid = true;
    const QJsonArray objects = doc.array();
    for (const QJsonValue &v : objects) {
        const QJsonObject o = v.toObject();
        const QString type = o.value("type"_L1).toString();
        if (type == "PipeWire:Interface:Node"_L1) {
            const QJsonObject props = o.value("info"_L1).toObject().value("props"_L1).toObject();
            const QString name = props.value("node.name"_L1).toString();
            if (props.value("media.class"_L1).toString() != "Audio/Sink"_L1 || name.isEmpty()) {
                continue;
            }
            if (name == QLatin1String(PipeWireConfig::SinkName)) {
                s.sinkId = o.value("id"_L1).toInt(-1);
            } else {
                const QString description = props.value("node.description"_L1).toString().simplified();
                s.outputs.append({name, description.isEmpty() ? name : description});
            }
        } else if (type == "PipeWire:Interface:Metadata"_L1 && o.value("props"_L1).toObject().value("metadata.name"_L1).toString() == "default"_L1) {
            const QJsonArray entries = o.value("metadata"_L1).toArray();
            for (const QJsonValue &e : entries) {
                const QString key = e.toObject().value("key"_L1).toString();
                const QString name = e.toObject().value("value"_L1).toObject().value("name"_L1).toString();
                if (key == "default.audio.sink"_L1) {
                    s.defaultSink = name;
                } else if (key == DefaultKey) {
                    s.configuredSink = name;
                }
            }
        }
    }
    return s;
}

void AudioEngine::refresh()
{
    if (m_refreshing) {
        return;
    }
    m_refreshing = m_live;
    run(u"pw-dump"_s, {u"--no-colors"_s}, [this, generation = m_generation](bool ok, const QByteArray &out, const QByteArray &) {
        m_refreshing = false;
        if (generation == m_generation) {
            applySnapshot(ok ? parseDump(out) : Snapshot());
        }
    });
}

void AudioEngine::applySnapshot(const Snapshot &snapshot)
{
    if (!snapshot.valid) {
        if (m_state != Starting) {
            m_snapshot = snapshot;
            setState(Failed, i18n("PipeWire does not answer. Is the sound of this session handled by PipeWire?"));
        }
        return;
    }
    const auto same = [](const Output &a, const Output &b) {
        return a.name == b.name && a.description == b.description;
    };
    const bool outputsDiffer = !std::equal(snapshot.outputs.begin(), snapshot.outputs.end(), m_snapshot.outputs.begin(), m_snapshot.outputs.end(), same);
    m_snapshot = snapshot;
    // Remember where the sound went before this filter, also when the user
    // picks another device in the volume applet.
    const QString other = snapshot.configuredSink.isEmpty() ? snapshot.defaultSink : snapshot.configuredSink;
    if (!other.isEmpty() && other != QLatin1String(PipeWireConfig::SinkName) && other != previousSink()) {
        settings().writeEntry("PreviousSink", other);
    }
    if (outputsDiffer) {
        Q_EMIT outputsChanged();
    }
    if (snapshot.sinkId >= 0) {
        const bool started = m_state == Starting;
        setState(On);
        if (started) {
            m_poll.start(IdlePollMs);
            m_sent.clear();
            m_controlTimer.start();
            if (m_makeDefault) {
                takeDefault();
            }
        }
    } else if (m_state == On) {
        setState(Off);
    } else if (m_state == Failed && m_error.isEmpty()) {
        setState(Off);
    } else if (m_state == Starting) {
        m_waited += StartPollMs;
        if (m_waited >= StartTimeoutMs) {
            startFailed();
        }
    }
}

void AudioEngine::startFailed()
{
    ++m_generation;
    m_refreshing = false;
    m_poll.start(IdlePollMs);
    run(u"journalctl"_s,
        {u"--user"_s, u"-u"_s, Service, u"-n"_s, u"6"_s, u"-o"_s, u"cat"_s, u"--no-pager"_s},
        [this](bool, const QByteArray &out, const QByteArray &) {
            // Do not keep a service around that keeps failing.
            run(u"systemctl"_s, {u"--user"_s, u"stop"_s, Service}, [](bool, const QByteArray &, const QByteArray &) { });
            setState(Failed, i18n("The spatial sound did not start. PipeWire says:\n%1", QString::fromUtf8(out).trimmed()));
        });
}

void AudioEngine::setState(State state, const QString &error)
{
    if (m_state == state && m_error == error) {
        return;
    }
    m_state = state;
    m_error = error;
    Q_EMIT stateChanged();
}

QString AudioEngine::previousSink() const
{
    return settings().readEntry("PreviousSink", QString());
}

Setup AudioEngine::resolved(Setup setup) const
{
    // The filter becomes the default device itself, so "automatic" has to be
    // a real device by the time PipeWire reads it.
    if (setup.output.isEmpty()) {
        setup.output = previousSink();
    }
    return setup;
}

bool AudioEngine::writeFiles(const Setup &setup)
{
    m_saveTimer.stop();
    if (!m_live) {
        return true;
    }
    const QString pipewire = QStandardPaths::findExecutable(u"pipewire"_s);
    return !pipewire.isEmpty() && writeFile(m_configFile, PipeWireConfig::configuration(resolved(setup)))
        && writeFile(m_unitFolder + u'/' + Service, PipeWireConfig::serviceUnit(pipewire, m_configFile));
}

void AudioEngine::turnOn(const Setup &setup)
{
    m_setup = setup;
    m_hasSetup = true;
    restart();
}

void AudioEngine::restart()
{
    m_restartTimer.stop();
    // PipeWire creates the device even without the profile, and then stays silent.
    if (!QFileInfo(m_setup.profile).isReadable()) {
        setState(Failed, i18n("The profile %1 cannot be read.", m_setup.profile));
        return;
    }
    if (!writeFiles(m_setup)) {
        setState(Failed, i18n("The configuration cannot be written to %1.", m_configFile));
        return;
    }
    m_runningSignature = PipeWireConfig::signature(resolved(m_setup));
    m_waited = 0;
    const int generation = ++m_generation;
    m_refreshing = false;
    m_poll.stop();
    setState(Starting);
    run(u"systemctl"_s, {u"--user"_s, u"daemon-reload"_s}, [this, generation](bool, const QByteArray &, const QByteArray &) {
        if (generation != m_generation) {
            return;
        }
        // An earlier failure must not count for this start.
        run(u"systemctl"_s, {u"--user"_s, u"reset-failed"_s, Service}, [this, generation](bool, const QByteArray &, const QByteArray &) {
            if (generation != m_generation) {
                return;
            }
            run(u"systemctl"_s, {u"--user"_s, u"restart"_s, Service}, [this, generation](bool ok, const QByteArray &, const QByteArray &err) {
                if (generation != m_generation) {
                    return;
                }
                if (!ok) {
                    m_poll.start(IdlePollMs);
                    setState(Failed, i18n("The service cannot be started: %1", QString::fromUtf8(err).trimmed()));
                    return;
                }
                m_poll.start(StartPollMs);
            });
        });
    });
}

void AudioEngine::turnOff()
{
    m_restartTimer.stop();
    m_controlTimer.stop();
    const int generation = ++m_generation;
    m_refreshing = false;
    m_poll.stop();
    giveDefaultBack([this, generation] {
        run(u"systemctl"_s, {u"--user"_s, u"stop"_s, Service}, [this, generation](bool ok, const QByteArray &, const QByteArray &err) {
            if (generation != m_generation) {
                return;
            }
            m_poll.start(IdlePollMs);
            setState(ok ? Off : Failed, ok ? QString() : QString::fromUtf8(err).trimmed());
            refresh();
        });
    });
}

void AudioEngine::update(const Setup &setup)
{
    m_setup = setup;
    m_hasSetup = true;
    if (m_state != On && m_state != Starting) {
        if (m_autostart) {
            m_saveTimer.start();
        }
        return;
    }
    if (PipeWireConfig::signature(resolved(setup)) != m_runningSignature) {
        m_restartTimer.start();
        return;
    }
    m_restartTimer.stop();
    m_saveTimer.start();
    if (!m_controlTimer.isActive()) {
        m_controlTimer.start();
    }
}

void AudioEngine::sendControls()
{
    if (m_state != On || !m_hasSetup || m_restartTimer.isActive()) {
        return;
    }
    if (m_sending) {
        m_controlTimer.start();
        return;
    }
    QList<QPair<QString, double>> changed;
    const auto controls = PipeWireConfig::controls(m_setup);
    for (const auto &c : controls) {
        const auto it = m_sent.constFind(c.first);
        if (it == m_sent.constEnd() || std::abs(*it - c.second) > 1e-6) {
            changed.append(c);
            m_sent.insert(c.first, c.second);
        }
    }
    if (changed.isEmpty()) {
        return;
    }
    m_sending = m_live;
    run(u"pw-cli"_s,
        {u"set-param"_s, QString::number(m_snapshot.sinkId), u"Props"_s, PipeWireConfig::controlsParam(changed)},
        [this](bool ok, const QByteArray &, const QByteArray &) {
            m_sending = false;
            if (!ok) {
                m_sent.clear(); // send everything next time
            }
        });
}

void AudioEngine::takeDefault()
{
    const QString value = u"{ \"name\": \"%1\" }"_s.arg(QLatin1String(PipeWireConfig::SinkName));
    run(u"pw-metadata"_s, {u"0"_s, DefaultKey, value, u"Spa:String:JSON"_s}, [this](bool ok, const QByteArray &, const QByteArray &err) {
        if (!ok) {
            Q_EMIT failed(i18n("The default device cannot be changed: %1", QString::fromUtf8(err).trimmed()));
        }
        refresh();
    });
}

void AudioEngine::giveDefaultBack(const std::function<void()> &then)
{
    if (m_snapshot.configuredSink != QLatin1String(PipeWireConfig::SinkName)) {
        then();
        return;
    }
    QStringList arguments{u"0"_s, DefaultKey};
    if (previousSink().isEmpty()) {
        arguments.prepend(u"-d"_s);
    } else {
        arguments << QString::fromUtf8(QJsonDocument(QJsonObject{{u"name"_s, previousSink()}}).toJson(QJsonDocument::Compact)) << u"Spa:String:JSON"_s;
    }
    run(u"pw-metadata"_s, arguments, [then](bool, const QByteArray &, const QByteArray &) {
        then();
    });
}

void AudioEngine::setMakeDefault(bool on)
{
    m_makeDefault = on;
    settings().writeEntry("MakeDefault", on);
    if (m_state == On) {
        if (on) {
            takeDefault();
        } else {
            giveDefaultBack([this] {
                refresh();
            });
        }
    }
}

void AudioEngine::setAutostart(bool on, const Setup &setup)
{
    if (on && m_state != On && m_state != Starting && !writeFiles(setup)) {
        Q_EMIT failed(i18n("The configuration cannot be written to %1.", m_configFile));
        Q_EMIT autostartChanged();
        return;
    }
    run(u"systemctl"_s, {u"--user"_s, on ? u"enable"_s : u"disable"_s, Service}, [this, on](bool ok, const QByteArray &, const QByteArray &err) {
        if (ok) {
            m_autostart = on;
        } else {
            Q_EMIT failed(i18n("Starting at login cannot be changed: %1", QString::fromUtf8(err).trimmed()));
        }
        Q_EMIT autostartChanged();
    });
}

void AudioEngine::play(const QByteArray &wav, const QString &output)
{
    stopPlaying();
    if (!m_live) {
        return;
    }
    auto *p = new QProcess(this);
    auto *file = new QTemporaryFile(QDir::tempPath() + u"/spatialsquid-XXXXXX.wav"_s, p);
    if (!file->open() || file->write(wav) != wav.size() || !file->flush()) {
        Q_EMIT failed(i18n("The test sound cannot be written: %1", file->errorString()));
        delete p;
        return;
    }
    m_player = p;
    // Never through the filter itself: that would process the sound twice.
    const QString target = output.isEmpty() ? previousSink() : output;
    QStringList arguments;
    if (!target.isEmpty()) {
        arguments << u"--target"_s << target;
    }
    arguments << file->fileName();
    const auto finish = [this, p] {
        p->deleteLater();
        if (m_player == p) {
            m_player = nullptr;
            Q_EMIT playingChanged(false);
        }
    };
    connect(p, &QProcess::finished, this, [this, p, finish](int code, QProcess::ExitStatus status) {
        if (status == QProcess::NormalExit && code != 0) {
            Q_EMIT failed(i18n("The test sound cannot be played: %1", QString::fromUtf8(p->readAllStandardError()).trimmed()));
        }
        finish();
    });
    connect(p, &QProcess::errorOccurred, this, [this, p, finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            Q_EMIT failed(i18n("The test sound cannot be played: %1", p->errorString()));
            finish();
        }
    });
    p->start(u"pw-play"_s, arguments);
    Q_EMIT playingChanged(true);
}

void AudioEngine::stopPlaying()
{
    if (m_player) {
        QProcess *p = m_player;
        m_player = nullptr;
        p->disconnect(this);
        connect(p, &QProcess::finished, p, &QObject::deleteLater);
        p->terminate();
        Q_EMIT playingChanged(false);
    }
}
