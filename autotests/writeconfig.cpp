// SPDX-License-Identifier: GPL-3.0-or-later
// Writes the configuration of a setup for the PipeWire test:
//   writeconfig LAYOUT PROFILE OUTPUT            the configuration
//   writeconfig LAYOUT PROFILE OUTPUT AZIMUTH    the parameters that move the first speaker there
#include "pipewireconfig.h"

#include <QCoreApplication>
#include <QFile>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QStringList a = QCoreApplication::arguments();
    if (a.size() < 4) {
        return 1;
    }
    Setup s = Setup::create(QStringLiteral("Test \"quoted\" é %1"), Layout::fromId(a[1]), a[2]);
    s.output = a[3];
    QFile out;
    if (!out.open(stdout, QIODevice::WriteOnly)) {
        return 1;
    }
    if (a.size() > 4) {
        s.moveSpeaker(0, a[4].toDouble(), 0, false);
        out.write(PipeWireConfig::controlsParam(PipeWireConfig::controls(s)).toUtf8());
    } else {
        out.write(PipeWireConfig::configuration(s));
    }
    return 0;
}
