// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>

// One virtual loudspeaker around the listener.
struct Speaker {
    QString channel; // PipeWire channel name, such as FL
    double azimuth = 0; // degrees, counterclockwise: 0 is ahead, 90 is left
    double elevation = 0; // degrees, 90 is straight up
    double distance = 1; // metres
    double level = 0; // dB

    bool isLfe() const
    {
        return channel == QLatin1String("LFE");
    }
    bool operator==(const Speaker &) const = default;
};

namespace Layout
{
enum Type {
    Stereo,
    Surround51,
    Surround71,
    Surround714,
};
QList<Type> all();
QString name(Type type);
QString id(Type type);
Type fromId(const QString &id);
QList<Speaker> speakers(Type type);
QString channelName(const QString &channel);
// The channel on the other side, empty for the centre channels.
QString mirrored(const QString &channel);
}

// Everything that is needed to turn a surround signal into headphone sound.
struct Setup {
    QString id;
    QString name;
    QString profile; // path of the SOFA file
    QString output; // PipeWire node name; empty: automatic
    Layout::Type layout = Layout::Stereo;
    QList<Speaker> speakers = Layout::speakers(Layout::Stereo);
    double gain = -6; // dB
    bool normalize = true;
    int blockSize = 0; // 0: automatic

    void setLayout(Layout::Type type);
    // Moves a speaker, and its counterpart when mirror is set.
    void moveSpeaker(int index, double azimuth, double elevation, bool mirror);
    QJsonObject toJson() const;
    static Setup fromJson(const QJsonObject &json);
    static Setup create(const QString &name, Layout::Type layout, const QString &profile);
};

double normalizedAzimuth(double degrees);

class SetupStore
{
public:
    explicit SetupStore(const QString &file);

    // Returns false when there was a file that could not be used; it is kept as a copy.
    bool load();
    bool save() const;

    QList<Setup> setups;
    int current = 0;

private:
    QString m_file;
};
