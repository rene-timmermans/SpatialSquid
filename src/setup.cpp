// SPDX-License-Identifier: GPL-3.0-or-later
#include "setup.h"

#include <KLazyLocalizedString>
#include <KLocalizedString>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QUuid>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace
{
double number(const QJsonObject &json, QLatin1StringView key, double fallback, double min, double max)
{
    const double v = json.value(key).toDouble(fallback);
    return std::isfinite(v) ? std::clamp(v, min, max) : fallback;
}

struct ChannelNames {
    const char *channel;
    const char *mirror;
    KLazyLocalizedString name;
};
const ChannelNames Channels[] = {
    {"FL", "FR", kli18nc("@item loudspeaker", "Front left")},
    {"FR", "FL", kli18nc("@item loudspeaker", "Front right")},
    {"FC", "", kli18nc("@item loudspeaker", "Center")},
    {"LFE", "", kli18nc("@item loudspeaker", "Subwoofer")},
    {"SL", "SR", kli18nc("@item loudspeaker", "Side left")},
    {"SR", "SL", kli18nc("@item loudspeaker", "Side right")},
    {"RL", "RR", kli18nc("@item loudspeaker", "Rear left")},
    {"RR", "RL", kli18nc("@item loudspeaker", "Rear right")},
    {"TFL", "TFR", kli18nc("@item loudspeaker", "Top front left")},
    {"TFR", "TFL", kli18nc("@item loudspeaker", "Top front right")},
    {"TRL", "TRR", kli18nc("@item loudspeaker", "Top rear left")},
    {"TRR", "TRL", kli18nc("@item loudspeaker", "Top rear right")},
};
}

double normalizedAzimuth(double degrees)
{
    const double a = std::fmod(std::fmod(degrees, 360.0) + 360.0, 360.0);
    return a > 359.95 ? 0.0 : a;
}

QList<Layout::Type> Layout::all()
{
    return {Stereo, Surround51, Surround71, Surround714};
}

QString Layout::name(Type type)
{
    switch (type) {
    case Stereo:
        return i18nc("@item speaker layout", "Stereo");
    case Surround51:
        return i18nc("@item speaker layout", "5.1 surround");
    case Surround71:
        return i18nc("@item speaker layout", "7.1 surround");
    case Surround714:
        return i18nc("@item speaker layout", "7.1.4 with height");
    }
    return {};
}

QString Layout::id(Type type)
{
    switch (type) {
    case Stereo:
        return u"stereo"_s;
    case Surround51:
        return u"5.1"_s;
    case Surround71:
        return u"7.1"_s;
    case Surround714:
        return u"7.1.4"_s;
    }
    return {};
}

Layout::Type Layout::fromId(const QString &id)
{
    for (const Type t : all()) {
        if (Layout::id(t) == id) {
            return t;
        }
    }
    return Stereo;
}

QList<Speaker> Layout::speakers(Type type)
{
    // Angles of ITU-R BS.775 and BS.2051.
    QList<Speaker> list{{u"FL"_s, 30}, {u"FR"_s, 330}};
    if (type == Stereo) {
        return list;
    }
    list << Speaker{u"FC"_s, 0} << Speaker{u"LFE"_s, 0};
    if (type == Surround51) {
        list << Speaker{u"RL"_s, 110} << Speaker{u"RR"_s, 250};
        return list;
    }
    list << Speaker{u"RL"_s, 135} << Speaker{u"RR"_s, 225} << Speaker{u"SL"_s, 90} << Speaker{u"SR"_s, 270};
    if (type == Surround714) {
        list << Speaker{u"TFL"_s, 45, 45} << Speaker{u"TFR"_s, 315, 45} << Speaker{u"TRL"_s, 135, 45} << Speaker{u"TRR"_s, 225, 45};
    }
    return list;
}

QString Layout::channelName(const QString &channel)
{
    for (const auto &c : Channels) {
        if (channel == QLatin1String(c.channel)) {
            return c.name.toString();
        }
    }
    return channel;
}

QString Layout::mirrored(const QString &channel)
{
    for (const auto &c : Channels) {
        if (channel == QLatin1String(c.channel)) {
            return QString::fromLatin1(c.mirror);
        }
    }
    return {};
}

void Setup::setLayout(Layout::Type type)
{
    layout = type;
    speakers = Layout::speakers(type);
}

void Setup::moveSpeaker(int index, double azimuth, double elevation, bool mirror)
{
    if (index < 0 || index >= speakers.size() || speakers[index].isLfe()) {
        return;
    }
    speakers[index].azimuth = normalizedAzimuth(azimuth);
    speakers[index].elevation = std::clamp(elevation, -90.0, 90.0);
    const QString other = mirror ? Layout::mirrored(speakers[index].channel) : QString();
    for (Speaker &s : speakers) {
        if (!other.isEmpty() && s.channel == other) {
            s.azimuth = normalizedAzimuth(-azimuth);
            s.elevation = std::clamp(elevation, -90.0, 90.0);
        }
    }
}

QJsonObject Setup::toJson() const
{
    QJsonArray list;
    for (const Speaker &s : speakers) {
        list.append(QJsonObject{{u"channel"_s, s.channel},
                                {u"azimuth"_s, s.azimuth},
                                {u"elevation"_s, s.elevation},
                                {u"distance"_s, s.distance},
                                {u"level"_s, s.level}});
    }
    return {{u"id"_s, id},
            {u"name"_s, name},
            {u"profile"_s, profile},
            {u"output"_s, output},
            {u"layout"_s, Layout::id(layout)},
            {u"speakers"_s, list},
            {u"gain"_s, gain},
            {u"normalize"_s, normalize},
            {u"blockSize"_s, blockSize}};
}

Setup Setup::fromJson(const QJsonObject &json)
{
    Setup s;
    s.id = json.value("id"_L1).toString();
    if (s.id.isEmpty()) {
        s.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    s.name = json.value("name"_L1).toString().simplified().left(100);
    if (s.name.isEmpty()) {
        s.name = i18nc("@item name of a setup without a name", "Untitled");
    }
    s.profile = json.value("profile"_L1).toString();
    s.output = json.value("output"_L1).toString();
    s.setLayout(Layout::fromId(json.value("layout"_L1).toString()));
    s.gain = number(json, "gain"_L1, s.gain, -30, 12);
    s.normalize = json.value("normalize"_L1).toBool(true);
    const int block = json.value("blockSize"_L1).toInt();
    s.blockSize = (block == 64 || block == 128 || block == 256) ? block : 0;
    // The layout decides which speakers exist; the file only places them.
    const QJsonArray list = json.value("speakers"_L1).toArray();
    for (const QJsonValue &v : list) {
        const QJsonObject o = v.toObject();
        for (Speaker &speaker : s.speakers) {
            if (speaker.channel == o.value("channel"_L1).toString()) {
                speaker.azimuth = normalizedAzimuth(number(o, "azimuth"_L1, speaker.azimuth, -360, 360));
                speaker.elevation = number(o, "elevation"_L1, speaker.elevation, -90, 90);
                speaker.distance = number(o, "distance"_L1, speaker.distance, 0.1, 10);
                speaker.level = number(o, "level"_L1, speaker.level, -40, 12);
            }
        }
    }
    return s;
}

Setup Setup::create(const QString &name, Layout::Type layout, const QString &profile)
{
    Setup s;
    s.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    s.name = name;
    s.profile = profile;
    s.setLayout(layout);
    return s;
}

SetupStore::SetupStore(const QString &file)
    : m_file(file)
{
}

bool SetupStore::load()
{
    setups.clear();
    current = 0;
    QFile f(m_file);
    if (!f.exists()) {
        return true;
    }
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
        const QJsonArray list = root.value("setups"_L1).toArray();
        for (const QJsonValue &v : list) {
            if (v.isObject()) {
                setups.append(Setup::fromJson(v.toObject()));
                if (setups.constLast().id == root.value("current"_L1).toString()) {
                    current = int(setups.size()) - 1;
                }
            }
        }
    }
    if (setups.isEmpty()) {
        const QString copy = m_file + u".damaged"_s;
        QFile::remove(copy);
        QFile::copy(m_file, copy);
        return false;
    }
    return true;
}

bool SetupStore::save() const
{
    QJsonArray list;
    for (const Setup &s : setups) {
        list.append(s.toJson());
    }
    const QJsonObject root{{u"version"_s, 1}, {u"current"_s, setups.isEmpty() ? QString() : setups.value(current).id}, {u"setups"_s, list}};
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile f(m_file);
    const QByteArray data = QJsonDocument(root).toJson();
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit();
}
