// SPDX-License-Identifier: GPL-3.0-or-later
#include "roomview.h"

#include <KLocalizedString>

#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

#include <algorithm>
#include <cmath>
#include <numbers>

using namespace Qt::StringLiterals;

namespace
{
constexpr double Pi = std::numbers::pi;
constexpr double SpeakerRadius = 19;
constexpr double LfeRadius = 0.42; // drawn halfway: a subwoofer has no direction
constexpr double LfeAngle = 20;
}

RoomView::RoomView(QWidget *parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAccessibleName(i18nc("@label accessible name", "Speaker positions"));
}

QSize RoomView::sizeHint() const
{
    return {460, 440};
}

QSize RoomView::minimumSizeHint() const
{
    return {280, 280};
}

void RoomView::setSpeakers(const QList<Speaker> &speakers)
{
    m_speakers = speakers;
    m_selected = std::clamp<int>(m_selected, 0, std::max<int>(0, int(speakers.size()) - 1));
    update();
}

void RoomView::setSelected(int index)
{
    if (index != m_selected && index >= 0 && index < m_speakers.size()) {
        m_selected = index;
        update();
        Q_EMIT selectionChanged(index);
    }
}

double RoomView::radius() const
{
    return std::max(40.0, std::min(width(), height()) / 2.0 - SpeakerRadius - 22);
}

QPointF RoomView::speakerPosition(int index) const
{
    const Speaker &s = m_speakers.at(index);
    const double angle = (s.isLfe() ? LfeAngle : s.azimuth) * Pi / 180;
    const double r = radius() * (s.isLfe() ? LfeRadius : std::cos(s.elevation * Pi / 180));
    return QRectF(rect()).center() + QPointF(-std::sin(angle) * r, -std::cos(angle) * r);
}

int RoomView::speakerAt(const QPointF &pos) const
{
    int best = -1;
    double distance = SpeakerRadius + 4;
    for (int i = 0; i < m_speakers.size(); ++i) {
        const QPointF d = speakerPosition(i) - pos;
        // The selected one is drawn on top, so it wins when speakers overlap.
        const double here = std::hypot(d.x(), d.y()) - (i == m_selected ? 6 : 0);
        if (here < distance) {
            distance = here;
            best = i;
        }
    }
    return best;
}

void RoomView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), palette().base());
    const QPointF c = QRectF(rect()).center();
    const double r = radius();
    QColor line = palette().color(QPalette::Text);
    line.setAlphaF(0.18F);
    p.setPen(QPen(line, 1));
    p.drawEllipse(c, r, r);
    p.setPen(QPen(line, 1, Qt::DashLine));
    p.drawEllipse(c, r * std::cos(Pi / 4), r * std::cos(Pi / 4));
    for (int a = 0; a < 360; a += 30) {
        const QPointF dir(std::sin(a * Pi / 180), -std::cos(a * Pi / 180));
        p.drawLine(c + dir * r * 0.94, c + dir * r);
    }
    p.setPen(palette().color(QPalette::PlaceholderText));
    const QFontMetricsF fm(font());
    const auto text = [&](const QPointF &at, const QString &t) {
        p.drawText(QRectF(at.x() - 70, at.y() - fm.height() / 2, 140, fm.height()), Qt::AlignCenter, t);
    };
    text({c.x(), c.y() - r * 0.58}, i18nc("@label direction in the room", "Front"));
    text({c.x(), c.y() + r * 0.58}, i18nc("@label direction in the room", "Rear"));

    // The head: nose to the front, headphones on.
    const double h = std::clamp(r * 0.17, 18.0, 40.0);
    QColor skin = palette().color(QPalette::Text);
    skin.setAlphaF(0.55F);
    p.setPen(Qt::NoPen);
    p.setBrush(skin);
    p.drawPolygon(QPolygonF{{c.x() - h * 0.28, c.y() - h * 0.85}, {c.x(), c.y() - h * 1.35}, {c.x() + h * 0.28, c.y() - h * 0.85}});
    p.drawEllipse(c, h * 0.86, h);
    p.setBrush(palette().highlight());
    p.drawRoundedRect(QRectF(c.x() - h * 1.2, c.y() - h * 0.5, h * 0.42, h), 5, 5);
    p.drawRoundedRect(QRectF(c.x() + h * 0.78, c.y() - h * 0.5, h * 0.42, h), 5, 5);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(palette().highlight(), h * 0.18));
    p.drawLine(QPointF(c.x() - h, c.y()), QPointF(c.x() + h, c.y()));

    const auto draw = [&](int i) {
        const QPointF at = speakerPosition(i);
        const bool active = i == m_selected;
        if (active && !m_speakers[i].isLfe()) {
            QColor ray = palette().color(QPalette::Highlight);
            ray.setAlphaF(0.5F);
            p.setPen(QPen(ray, 1.5));
            const QPointF d = at - c;
            const double length = std::hypot(d.x(), d.y());
            if (length > h * 1.5 + SpeakerRadius) {
                p.drawLine(c + d / length * h * 1.5, at);
            }
        }
        p.setPen(QPen(active ? palette().color(QPalette::Highlight) : palette().color(QPalette::Mid), active ? 2 : 1.2));
        p.setBrush(active ? palette().highlight() : palette().button());
        p.drawEllipse(at, SpeakerRadius, SpeakerRadius);
        if (active && hasFocus()) {
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(at, SpeakerRadius + 4, SpeakerRadius + 4);
        }
        p.setPen(active ? palette().color(QPalette::HighlightedText) : palette().color(QPalette::ButtonText));
        QFont f = font();
        f.setPointSizeF(f.pointSizeF() * (m_speakers[i].channel.size() > 2 ? 0.8 : 0.95));
        f.setBold(true);
        p.setFont(f);
        p.drawText(QRectF(at.x() - SpeakerRadius, at.y() - SpeakerRadius, 2 * SpeakerRadius, 2 * SpeakerRadius), Qt::AlignCenter, m_speakers[i].channel);
        p.setFont(font());
    };
    for (int i = 0; i < m_speakers.size(); ++i) {
        if (i != m_selected) {
            draw(i);
        }
    }
    if (m_selected < m_speakers.size()) {
        draw(m_selected);
    }
}

void RoomView::mousePressEvent(QMouseEvent *event)
{
    const int i = event->button() == Qt::LeftButton ? speakerAt(event->position()) : -1;
    if (i >= 0) {
        setSelected(i);
        m_dragging = !m_speakers[i].isLfe();
    }
}

void RoomView::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging) {
        const QPointF d = event->position() - QRectF(rect()).center();
        if (std::hypot(d.x(), d.y()) > 4) {
            const double azimuth = std::round(std::atan2(-d.x(), -d.y()) * 180 / Pi);
            Q_EMIT moved(m_selected, normalizedAzimuth(azimuth), m_speakers[m_selected].elevation);
        }
        return;
    }
    const int i = speakerAt(event->position());
    setCursor(i >= 0 && !m_speakers[i].isLfe() ? Qt::SizeAllCursor : Qt::ArrowCursor);
}

void RoomView::mouseReleaseEvent(QMouseEvent *)
{
    m_dragging = false;
}

void RoomView::mouseDoubleClickEvent(QMouseEvent *event)
{
    const int i = speakerAt(event->position());
    if (i >= 0) {
        m_dragging = false;
        Q_EMIT activated(i);
    }
}

void RoomView::keyPressEvent(QKeyEvent *event)
{
    if (m_speakers.isEmpty()) {
        return QWidget::keyPressEvent(event);
    }
    const Speaker &s = m_speakers[m_selected];
    const double step = event->modifiers() & Qt::ShiftModifier ? 10 : 1;
    double azimuth = s.azimuth;
    double elevation = s.elevation;
    switch (event->key()) {
    case Qt::Key_Left:
        azimuth += step;
        break;
    case Qt::Key_Right:
        azimuth -= step;
        break;
    case Qt::Key_Up:
        elevation += step;
        break;
    case Qt::Key_Down:
        elevation -= step;
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        Q_EMIT activated(m_selected);
        return;
    case Qt::Key_PageDown:
        setSelected((m_selected + 1) % int(m_speakers.size()));
        return;
    case Qt::Key_PageUp:
        setSelected((m_selected + int(m_speakers.size()) - 1) % int(m_speakers.size()));
        return;
    default:
        return QWidget::keyPressEvent(event);
    }
    if (!s.isLfe()) {
        Q_EMIT moved(m_selected, normalizedAzimuth(azimuth), std::clamp(elevation, -90.0, 90.0));
    }
}

bool RoomView::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {
        const auto *help = static_cast<QHelpEvent *>(event);
        const int i = speakerAt(help->pos());
        QToolTip::showText(help->globalPos(), i >= 0 ? Layout::channelName(m_speakers[i].channel) : QString(), this);
        return true;
    }
    return QWidget::event(event);
}
