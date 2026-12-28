// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "sofafile.h"

#include <QWidget>

// The measured directions of a profile; click to choose one.
class DirectionMap : public QWidget
{
    Q_OBJECT
public:
    explicit DirectionMap(QWidget *parent = nullptr);
    void setPositions(const QList<QPointF> &positions);
    void setDirection(double azimuth, double elevation);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

Q_SIGNALS:
    void directionChosen(double azimuth, double elevation);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    QRectF area() const;
    QPointF toPoint(double azimuth, double elevation) const;
    void choose(const QPointF &pos);

    QList<QPointF> m_positions;
    double m_azimuth = 30;
    double m_elevation = 0;
};

// What each ear hears from a direction: level against frequency.
class ResponsePlot : public QWidget
{
    Q_OBJECT
public:
    explicit ResponsePlot(QWidget *parent = nullptr);
    void setResponse(const HrirPair &hrir, int sampleRate);
    void clear();
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    std::vector<double> m_left;
    std::vector<double> m_right;
    double m_binWidth = 0;
    double m_top = 0;
};
