// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QPointF>
#include <QString>

#include <memory>
#include <mutex>
#include <vector>

struct MYSOFA_EASY;

// What an AES69 (SOFA) file says about itself.
struct SofaInfo {
    QString path;
    QString error; // empty when the file can be used
    QString title;
    QString conventions;
    QString databaseName;
    QString listener;
    QString organization;
    QString author;
    QString license;
    QString created;
    double sampleRate = 0;
    int directions = 0;
    int samples = 0;
    double minDistance = 0;
    double maxDistance = 0;
    QList<QPointF> positions; // azimuth 0..360 (counterclockwise, 90 is left), elevation -90..90

    bool isValid() const
    {
        return error.isEmpty();
    }
    // Without measurements at several distances the distance has no effect.
    bool hasDistances() const
    {
        return maxDistance - minDistance > 0.01;
    }
    QString displayName() const;
};

struct HrirPair {
    std::vector<float> left;
    std::vector<float> right;
};

// The filters of a file, resampled to the rate the audio runs at.
class SofaFilters
{
public:
    static std::shared_ptr<SofaFilters> open(const QString &path, int sampleRate = 48000);
    ~SofaFilters();
    SofaFilters(const SofaFilters &) = delete;
    SofaFilters &operator=(const SofaFilters &) = delete;

    // Impulse responses for a direction, interpolated, arrival delays included.
    HrirPair response(double azimuth, double elevation, double distance = 1.0) const;
    int sampleRate() const
    {
        return m_rate;
    }

private:
    SofaFilters() = default;
    MYSOFA_EASY *m_easy = nullptr;
    int m_length = 0;
    int m_rate = 0;
    mutable std::mutex m_mutex; // the lookup uses a scratch buffer
};

namespace Sofa
{
// Reads and checks a file; reads it completely, so call it off the GUI thread.
SofaInfo readInfo(const QString &path);
}
