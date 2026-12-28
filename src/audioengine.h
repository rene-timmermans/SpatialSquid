// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "setup.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <functional>

class QProcess;
class QTemporaryFile;

// Runs the filter chain as a systemd user service, so the sound keeps working
// when the window is closed, and changes it while it plays.
class AudioEngine : public QObject
{
    Q_OBJECT
public:
    enum State {
        Off,
        Starting,
        On,
        Failed,
    };
    struct Output {
        QString name;
        QString description;
    };
    // What pw-dump tells about the running PipeWire.
    struct Snapshot {
        bool valid = false;
        int sinkId = -1;
        QList<Output> outputs;
        QString defaultSink;
        QString configuredSink;
    };

    // Without live, no program is started at all: for tests.
    AudioEngine(const QString &configFile, const QString &unitFolder, bool live, QObject *parent = nullptr);
    ~AudioEngine() override;

    static Snapshot parseDump(const QByteArray &json);
    static QStringList missingPrograms();

    State state() const
    {
        return m_state;
    }
    QString errorText() const
    {
        return m_error;
    }
    QList<Output> outputs() const
    {
        return m_snapshot.outputs;
    }
    bool autostart() const
    {
        return m_autostart;
    }
    bool makeDefault() const
    {
        return m_makeDefault;
    }

    void turnOn(const Setup &setup);
    void turnOff();
    // Call after every change; restarts the filter only when it has to.
    void update(const Setup &setup);
    void setMakeDefault(bool on);
    void setAutostart(bool on, const Setup &setup);
    void refresh();

    // Plays a WAV file on the headphones, past the filter.
    void play(const QByteArray &wav, const QString &output);
    void stopPlaying();

Q_SIGNALS:
    void stateChanged();
    void outputsChanged();
    void autostartChanged();
    void playingChanged(bool playing);
    void failed(const QString &message);

private:
    using Done = std::function<void(bool ok, const QByteArray &out, const QByteArray &err)>;
    void run(const QString &program, const QStringList &arguments, const Done &done);
    void setState(State state, const QString &error = {});
    void restart();
    bool writeFiles(const Setup &setup);
    void sendControls();
    void takeDefault();
    void giveDefaultBack(const std::function<void()> &then);
    void applySnapshot(const Snapshot &snapshot);
    void startFailed();
    Setup resolved(Setup setup) const;
    QString previousSink() const;

    QString m_configFile;
    QString m_unitFolder;
    bool m_live;
    State m_state = Off;
    QString m_error;
    Snapshot m_snapshot;
    Setup m_setup;
    bool m_hasSetup = false;
    QByteArray m_runningSignature;
    QHash<QString, double> m_sent;
    bool m_sending = false;
    bool m_refreshing = false;
    int m_generation = 0; // results of an earlier start are ignored
    bool m_autostart = false;
    bool m_makeDefault = true;
    int m_waited = 0;
    QTimer m_poll;
    QTimer m_controlTimer;
    QTimer m_saveTimer;
    QTimer m_restartTimer;
    QPointer<QProcess> m_player;
};
