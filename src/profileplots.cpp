// SPDX-License-Identifier: GPL-3.0-or-later
#include "profileplots.h"

#include "dsp.h"
#include "setup.h"

#include <KLocalizedString>

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace
{
constexpr double MinHz = 100;
constexpr double MaxHz = 20000;
constexpr double RangeDb = 50;
constexpr int TransformSize = 4096;
// Readable on light and dark backgrounds.
const QColor LeftColor(0x1d, 0x8f, 0xd1);
const QColor RightColor(0xe0, 0x6c, 0x00);

QColor faint(const QPalette &palette, float alpha)
{
    QColor c = palette.color(QPalette::Text);
    c.setAlphaF(alpha);
    return c;
}
}

DirectionMap::DirectionMap(QWidget *parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName(i18nc("@label accessible name", "Measured directions"));
    setToolTip(i18nc("@info:tooltip", "Every dot is a measured direction. Click to choose the direction for the graph below."));
}

QSize DirectionMap::sizeHint() const
{
    return {420, 190};
}

QSize DirectionMap::minimumSizeHint() const
{
    return {260, 130};
}

void DirectionMap::setPositions(const QList<QPointF> &positions)
{
    m_positions = positions;
    update();
}

void DirectionMap::setDirection(double azimuth, double elevation)
{
    m_azimuth = azimuth;
    m_elevation = elevation;
    update();
}

QRectF DirectionMap::area() const
{
    const QFontMetricsF fm(font());
    const double left = fm.horizontalAdvance(u"−90°"_s) + 8;
    return QRectF(rect()).adjusted(left, 8, -10, -fm.height() - 6);
}

QPointF DirectionMap::toPoint(double azimuth, double elevation) const
{
    const QRectF a = area();
    const double signedAzimuth = azimuth > 180 ? azimuth - 360 : azimuth; // left is positive
    return {a.center().x() - signedAzimuth / 360 * a.width(), a.center().y() - elevation / 180 * a.height()};
}

void DirectionMap::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), palette().base());
    const QRectF a = area();
    const QFontMetricsF fm(font());
    p.setPen(faint(palette(), 0.15F));
    p.drawRect(a);
    for (const int az : {-90, 0, 90}) {
        p.drawLine(QPointF(toPoint(az < 0 ? az + 360 : az, 0).x(), a.top()), QPointF(toPoint(az < 0 ? az + 360 : az, 0).x(), a.bottom()));
    }
    p.drawLine(QPointF(a.left(), a.center().y()), QPointF(a.right(), a.center().y()));

    p.setPen(palette().color(QPalette::PlaceholderText));
    const auto below = [&](double x, const QString &text) {
        const double w = fm.horizontalAdvance(text);
        p.drawText(QPointF(std::clamp(x - w / 2, 0.0, width() - w - 4), a.bottom() + fm.ascent() + 3), text);
    };
    below(a.left(), i18nc("@label direction", "Rear"));
    below(toPoint(90, 0).x(), i18nc("@label direction", "Left"));
    below(a.center().x(), i18nc("@label direction", "Front"));
    below(toPoint(270, 0).x(), i18nc("@label direction", "Right"));
    below(a.right(), i18nc("@label direction", "Rear"));
    for (const auto &[elevation, text] : {std::pair{90, u"90°"_s}, std::pair{0, u"0°"_s}, std::pair{-90, u"−90°"_s}}) {
        const double y = toPoint(0, elevation).y();
        p.drawText(QRectF(0, std::clamp(y - fm.height() / 2, 0.0, height() - fm.height()), a.left() - 4, fm.height()), Qt::AlignRight | Qt::AlignVCenter, text);
    }

    p.setPen(Qt::NoPen);
    p.setBrush(faint(palette(), m_positions.size() > 3000 ? 0.2F : 0.4F));
    const double dot = m_positions.size() > 3000 ? 0.9 : 1.6;
    for (const QPointF &pos : m_positions) {
        p.drawEllipse(toPoint(pos.x(), pos.y()), dot, dot);
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(palette().color(QPalette::Highlight), hasFocus() ? 3.5 : 2.5));
    p.drawEllipse(toPoint(m_azimuth, m_elevation), 7, 7);
}

void DirectionMap::choose(const QPointF &pos)
{
    const QRectF a = area();
    const double az = std::round(std::clamp((a.center().x() - pos.x()) / a.width() * 360, -180.0, 180.0));
    const double el = std::round(std::clamp((a.center().y() - pos.y()) / a.height() * 180, -90.0, 90.0));
    Q_EMIT directionChosen(normalizedAzimuth(az), el);
}

void DirectionMap::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        choose(event->position());
    }
}

void DirectionMap::mouseMoveEvent(QMouseEvent *event)
{
    if (event->buttons() & Qt::LeftButton) {
        choose(event->position());
    }
}

void DirectionMap::keyPressEvent(QKeyEvent *event)
{
    const double step = event->modifiers() & Qt::ShiftModifier ? 10 : 1;
    double az = m_azimuth;
    double el = m_elevation;
    switch (event->key()) {
    case Qt::Key_Left:
        az += step;
        break;
    case Qt::Key_Right:
        az -= step;
        break;
    case Qt::Key_Up:
        el += step;
        break;
    case Qt::Key_Down:
        el -= step;
        break;
    default:
        return QWidget::keyPressEvent(event);
    }
    Q_EMIT directionChosen(normalizedAzimuth(az), std::clamp(el, -90.0, 90.0));
}

ResponsePlot::ResponsePlot(QWidget *parent)
    : QWidget(parent)
{
    setAccessibleName(i18nc("@label accessible name", "Level per frequency for both ears"));
}

QSize ResponsePlot::sizeHint() const
{
    return {420, 210};
}

QSize ResponsePlot::minimumSizeHint() const
{
    return {260, 130};
}

void ResponsePlot::setResponse(const HrirPair &hrir, int sampleRate)
{
    m_left = Dsp::magnitudeDb(hrir.left, TransformSize);
    m_right = Dsp::magnitudeDb(hrir.right, TransformSize);
    m_binWidth = double(sampleRate) / 2 / double(m_left.size() - 1);
    double top = -200;
    for (size_t i = size_t(MinHz / m_binWidth); i < m_left.size(); ++i) {
        top = std::max({top, m_left[i], m_right[i]});
    }
    m_top = std::ceil((top + 1) / 10) * 10;
    update();
}

void ResponsePlot::clear()
{
    m_left.clear();
    m_right.clear();
    update();
}

void ResponsePlot::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), palette().base());
    const QFontMetricsF fm(font());
    const QString unit = i18nc("@label unit", "dB");
    const QRectF a = QRectF(rect()).adjusted(fm.horizontalAdvance(u"−50"_s) + 10, fm.height() + 8, -12, -fm.height() - 6);
    const auto x = [&](double hz) {
        return a.left() + std::log(hz / MinHz) / std::log(MaxHz / MinHz) * a.width();
    };
    const auto y = [&](double db) {
        return a.top() + (m_top - db) / RangeDb * a.height();
    };
    for (int i = 0; i <= int(RangeDb / 10); ++i) {
        const double at = a.top() + i * a.height() * 10 / RangeDb;
        p.setPen(faint(palette(), 0.12F));
        p.drawLine(QPointF(a.left(), at), QPointF(a.right(), at));
        if (!m_left.empty()) {
            p.setPen(palette().color(QPalette::PlaceholderText));
            p.drawText(QRectF(0, at - fm.height() / 2, a.left() - 5, fm.height()), Qt::AlignRight | Qt::AlignVCenter, QString::number(int(m_top) - 10 * i));
        }
    }
    p.setPen(palette().color(QPalette::PlaceholderText));
    p.drawText(QPointF(4, fm.ascent() + 2), unit);
    for (const auto &[hz, text] : {std::pair{100.0, u"100"_s},
                                   std::pair{300.0, u"300"_s},
                                   std::pair{1000.0, u"1k"_s},
                                   std::pair{3000.0, u"3k"_s},
                                   std::pair{10000.0, u"10k"_s},
                                   std::pair{20000.0, u"20k Hz"_s}}) {
        p.setPen(faint(palette(), 0.12F));
        p.drawLine(QPointF(x(hz), a.top()), QPointF(x(hz), a.bottom()));
        p.setPen(palette().color(QPalette::PlaceholderText));
        const double w = fm.horizontalAdvance(text);
        p.drawText(QPointF(std::min(x(hz) - w / 2, width() - w - 2), a.bottom() + fm.ascent() + 3), text);
    }
    if (m_left.empty()) {
        return;
    }
    const auto curve = [&](const std::vector<double> &data, const QColor &color) {
        QPainterPath path;
        for (size_t i = size_t(std::ceil(MinHz / m_binWidth)); i < data.size() && double(i) * m_binWidth <= MaxHz; ++i) {
            const QPointF point(x(double(i) * m_binWidth), y(data[i]));
            path.elementCount() == 0 ? path.moveTo(point) : path.lineTo(point);
        }
        p.setPen(QPen(color, 2));
        p.drawPath(path);
    };
    p.setClipRect(a);
    curve(m_left, LeftColor);
    curve(m_right, RightColor);
    p.setClipping(false);

    double at = a.right();
    for (const auto &[text, color] : {std::pair{i18nc("@label ear", "Right ear"), RightColor}, std::pair{i18nc("@label ear", "Left ear"), LeftColor}}) {
        at -= fm.horizontalAdvance(text);
        p.setPen(palette().color(QPalette::Text));
        p.drawText(QPointF(at, fm.ascent() + 2), text);
        p.setPen(QPen(color, 3));
        p.drawLine(QPointF(at - 22, fm.height() / 2 + 2), QPointF(at - 6, fm.height() / 2 + 2));
        at -= 38;
    }
}
