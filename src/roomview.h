// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "setup.h"

#include <QWidget>

// The listener seen from above, with the speakers around. Drag a speaker, or
// use the arrow keys, to move it. Raised speakers are drawn closer to the head.
class RoomView : public QWidget
{
    Q_OBJECT
public:
    explicit RoomView(QWidget *parent = nullptr);

    void setSpeakers(const QList<Speaker> &speakers);
    void setSelected(int index);
    int selected() const
    {
        return m_selected;
    }
    QPointF speakerPosition(int index) const;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

Q_SIGNALS:
    void selectionChanged(int index);
    void moved(int index, double azimuth, double elevation);
    void activated(int index);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    bool event(QEvent *event) override;

private:
    double radius() const;
    int speakerAt(const QPointF &pos) const;

    QList<Speaker> m_speakers;
    int m_selected = 0;
    bool m_dragging = false;
};
