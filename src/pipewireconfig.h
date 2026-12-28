// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "setup.h"

#include <QByteArray>
#include <QList>
#include <QPair>

// Translates a setup to a PipeWire filter chain.
namespace PipeWireConfig
{
inline constexpr auto SinkName = "spatialsquid_sink";
inline constexpr auto OutputName = "spatialsquid_output";

// The parameters that can change while the sound plays, as "node:control".
QList<QPair<QString, double>> controls(const Setup &setup);
// Argument for "pw-cli set-param <id> Props".
QString controlsParam(const QList<QPair<QString, double>> &controls);
// Changes when a restart is needed; the controls above are left out.
QByteArray signature(const Setup &setup);
QByteArray configuration(const Setup &setup);
QByteArray signatureOf(const QByteArray &configuration);
QByteArray serviceUnit(const QString &pipewire, const QString &configFile);
}
