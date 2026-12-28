// SPDX-License-Identifier: GPL-3.0-or-later
#include "pipewireconfig.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStringList>

#include <cmath>

using namespace Qt::StringLiterals;

namespace
{
constexpr int MixerInputs = 8; // of PipeWire's builtin mixer
constexpr double LfeCutoffHz = 120;
constexpr auto SignaturePrefix = "# signature: ";

QString quoted(const QString &s)
{
    // A JSON array with one string, without its brackets.
    const QByteArray json = QJsonDocument(QJsonArray{s}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(json.mid(1, json.size() - 2));
}

QString num(double v)
{
    return QString::number(v, 'f', 6);
}

double linear(double db)
{
    return std::pow(10.0, db / 20.0);
}

QString mixerNode(int index, QChar ear)
{
    return u"mix%1%2"_s.arg(index / MixerInputs).arg(ear);
}

QString controlBlock(const QList<QPair<QString, double>> &controls, const QString &node)
{
    QString out;
    const QString prefix = node + u':';
    for (const auto &[key, value] : controls) {
        if (key.startsWith(prefix)) {
            out += u" %1 = %2"_s.arg(quoted(key.mid(prefix.size())), num(value));
        }
    }
    return out;
}

QString chainArguments(const Setup &setup, bool withControls)
{
    const auto values = withControls ? PipeWireConfig::controls(setup) : QList<QPair<QString, double>>();
    QStringList nodes;
    QStringList links;
    QStringList inputs;
    QStringList positions;
    const int count = int(setup.speakers.size());
    const auto link = [&links](const QString &from, const QString &to) {
        links << u"{ output = %1 input = %2 }"_s.arg(quoted(from), quoted(to));
    };

    for (int i = 0; i < count; ++i) {
        const Speaker &s = setup.speakers[i];
        const QString node = u"sp"_s + s.channel;
        positions << s.channel;
        inputs << quoted(node + u":In"_s);
        const QString slot = u":In "_s + QString::number(i % MixerInputs + 1);
        if (s.isLfe()) {
            // Low frequencies have no direction: the same for both ears.
            nodes << u"{ type = builtin label = bq_lowpass name = %1 control = { \"Freq\" = %2 \"Q\" = 0.707 } }"_s.arg(quoted(node), num(LfeCutoffHz));
            link(node + u":Out"_s, mixerNode(i, u'L') + slot);
            link(node + u":Out"_s, mixerNode(i, u'R') + slot);
            continue;
        }
        QString config = u"filename = %1 normalize = %2"_s.arg(quoted(setup.profile), setup.normalize ? u"true"_s : u"false"_s);
        if (setup.blockSize > 0) {
            config += u" blocksize = %1"_s.arg(setup.blockSize);
        }
        nodes << u"{ type = sofa label = spatializer name = %1 config = { %2 } control = {%3 } }"_s.arg(quoted(node), config, controlBlock(values, node));
        link(node + u":Out L"_s, mixerNode(i, u'L') + slot);
        link(node + u":Out R"_s, mixerNode(i, u'R') + slot);
    }

    const int mixers = (count + MixerInputs - 1) / MixerInputs;
    QStringList outputs;
    for (const QChar ear : {u'L', u'R'}) {
        for (int m = 0; m < mixers; ++m) {
            const QString node = mixerNode(m * MixerInputs, ear);
            nodes << u"{ type = builtin label = mixer name = %1 control = {%2 } }"_s.arg(quoted(node), controlBlock(values, node));
            if (mixers > 1) {
                link(node + u":Out"_s, u"sum%1:In %2"_s.arg(ear).arg(m + 1));
            }
        }
        if (mixers > 1) {
            nodes << u"{ type = builtin label = mixer name = \"sum%1\" }"_s.arg(ear);
        }
        outputs << quoted((mixers > 1 ? u"sum%1"_s.arg(ear) : mixerNode(0, ear)) + u":Out"_s);
    }

    const QString description = quoted(u"SpatialSquid: "_s + setup.name);
    const QString separator = u"\n          "_s;
    return uR"(      node.description = %1
      media.name = %1
      filter.graph = {
        nodes = [
          %2
        ]
        links = [
          %3
        ]
        inputs = [ %4 ]
        outputs = [ %5 ]
      }
      capture.props = {
        node.name = "%6"
        media.class = Audio/Sink
        audio.channels = %7
        audio.position = [ %8 ]
      }
      playback.props = {
        node.name = "%9"
        node.passive = true
        audio.channels = 2
        audio.position = [ FL FR ]
)"_s.arg(description,
           nodes.join(separator),
           links.join(separator),
           inputs.join(u' '),
           outputs.join(u' '),
           QString::fromLatin1(PipeWireConfig::SinkName),
           QString::number(count),
           positions.join(u' '),
           QString::fromLatin1(PipeWireConfig::OutputName))
        + (setup.output.isEmpty() ? QString() : u"        target.object = %1\n"_s.arg(quoted(setup.output))) + u"      }\n"_s;
}
}

QList<QPair<QString, double>> PipeWireConfig::controls(const Setup &setup)
{
    QList<QPair<QString, double>> list;
    for (int i = 0; i < setup.speakers.size(); ++i) {
        const Speaker &s = setup.speakers[i];
        if (!s.isLfe()) {
            const QString node = u"sp"_s + s.channel;
            list.append({node + u":Azimuth"_s, s.azimuth});
            list.append({node + u":Elevation"_s, s.elevation});
            list.append({node + u":Radius"_s, s.distance});
        }
        const QString gain = u":Gain "_s + QString::number(i % MixerInputs + 1);
        const double value = linear(s.level + setup.gain);
        list.append({mixerNode(i, u'L') + gain, value});
        list.append({mixerNode(i, u'R') + gain, value});
    }
    return list;
}

QString PipeWireConfig::controlsParam(const QList<QPair<QString, double>> &controls)
{
    QString out = u"{ params = ["_s;
    for (const auto &[key, value] : controls) {
        out += u" %1 %2"_s.arg(quoted(key), num(value));
    }
    return out + u" ] }"_s;
}

QByteArray PipeWireConfig::signature(const Setup &setup)
{
    return QCryptographicHash::hash(chainArguments(setup, false).toUtf8(), QCryptographicHash::Sha256).toHex();
}

QByteArray PipeWireConfig::configuration(const Setup &setup)
{
    return "# Written by SpatialSquid. Changes are overwritten.\n" + QByteArray(SignaturePrefix) + signature(setup) + R"(
context.properties = {
  log.level = 2
}
context.spa-libs = {
  audio.convert.* = audioconvert/libspa-audioconvert
  support.* = support/libspa-support
}
context.modules = [
  { name = libpipewire-module-rt flags = [ ifexists nofail ] }
  { name = libpipewire-module-protocol-native }
  { name = libpipewire-module-client-node }
  { name = libpipewire-module-adapter }
  { name = libpipewire-module-filter-chain
    args = {
)" + chainArguments(setup, true).toUtf8()
        + R"(    }
  }
]
)";
}

QByteArray PipeWireConfig::signatureOf(const QByteArray &configuration)
{
    const auto lines = configuration.split('\n');
    for (const QByteArray &line : lines) {
        if (line.startsWith(SignaturePrefix)) {
            return line.mid(qstrlen(SignaturePrefix)).trimmed();
        }
    }
    return {};
}

QByteArray PipeWireConfig::serviceUnit(const QString &pipewire, const QString &configFile)
{
    const auto escaped = [](QString s) {
        // Quotes for spaces, %% and $$ because systemd expands both.
        s.replace(u'\\', u"\\\\"_s).replace(u'"', u"\\\""_s).replace(u'%', u"%%"_s).replace(u'$', u"$$"_s);
        return (u'"' + s + u'"').toUtf8();
    };
    return R"([Unit]
Description=SpatialSquid headphone spatial audio
After=pipewire.service pipewire-session-manager.service
BindsTo=pipewire.service
StartLimitIntervalSec=30
StartLimitBurst=3

[Service]
Type=simple
ExecStart=)"
        + escaped(pipewire) + " -c " + escaped(configFile) + R"(
Restart=on-failure
RestartSec=1
Slice=session.slice
NoNewPrivileges=yes
LockPersonality=yes
MemoryDenyWriteExecute=yes
RestrictNamespaces=yes
SystemCallArchitectures=native
SystemCallFilter=@system-service

[Install]
WantedBy=pipewire.service
)";
}
