// SPDX-License-Identifier: GPL-3.0-or-later
#include "sofafile.h"

#include <KLocalizedString>

#include <QFile>
#include <QFileInfo>

#include <mysofa.h>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace
{
constexpr int MaxFilterLength = 1 << 16;
constexpr float MaxDelaySeconds = 0.05F;

QString attribute(const MYSOFA_HRTF *hrtf, const char *name)
{
    for (const MYSOFA_ATTRIBUTE *a = hrtf->attributes; a; a = a->next) {
        if (a->name && a->value && qstrcmp(a->name, name) == 0) {
            return QString::fromUtf8(a->value).simplified().left(500);
        }
    }
    return {};
}

QString errorText(int code)
{
    switch (code) {
    case MYSOFA_READ_ERROR:
        return i18n("The file cannot be read.");
    case MYSOFA_INVALID_FORMAT:
        return i18n("This is not a SOFA file, or it is damaged.");
    case MYSOFA_NO_MEMORY:
        return i18n("There is not enough memory to read the file.");
    case MYSOFA_UNSUPPORTED_FORMAT:
        return i18n("The file uses a SOFA feature that is not supported.");
    case MYSOFA_INVALID_ATTRIBUTES:
    case MYSOFA_INVALID_DIMENSIONS:
    case MYSOFA_INVALID_DIMENSION_LIST:
    case MYSOFA_INVALID_COORDINATE_TYPE:
        return i18n("The file does not contain headphone filters (convention SimpleFreeFieldHRIR).");
    default:
        return i18n("The measurements in the file are laid out in a way that is not supported (error %1).", code);
    }
}
}

QString SofaInfo::displayName() const
{
    return QFileInfo(path).completeBaseName();
}

SofaInfo Sofa::readInfo(const QString &path)
{
    SofaInfo info;
    info.path = path;
    int err = MYSOFA_OK;
    std::unique_ptr<MYSOFA_HRTF, decltype(&mysofa_free)> hrtf(mysofa_load(QFile::encodeName(path).constData(), &err), mysofa_free);
    if (!hrtf) {
        info.error = errorText(err == MYSOFA_OK ? int(MYSOFA_INVALID_FORMAT) : err);
        return info;
    }
    info.title = attribute(hrtf.get(), "Title");
    info.conventions = attribute(hrtf.get(), "SOFAConventions");
    info.databaseName = attribute(hrtf.get(), "DatabaseName");
    info.listener = attribute(hrtf.get(), "ListenerShortName");
    info.organization = attribute(hrtf.get(), "Organization");
    info.author = attribute(hrtf.get(), "AuthorContact");
    info.license = attribute(hrtf.get(), "License");
    info.created = attribute(hrtf.get(), "DateCreated");
    // The same check PipeWire does before it accepts a file.
    err = mysofa_check(hrtf.get());
    if (err != MYSOFA_OK) {
        info.error = errorText(err);
        return info;
    }
    if (hrtf->DataSamplingRate.elements < 1 || hrtf->R != 2 || hrtf->M < 1 || hrtf->N < 1 || hrtf->N > MaxFilterLength
        || hrtf->SourcePosition.elements < hrtf->M * 3) {
        info.error = errorText(MYSOFA_INVALID_DIMENSIONS);
        return info;
    }
    info.sampleRate = hrtf->DataSamplingRate.values[0];
    info.directions = int(hrtf->M);
    info.samples = int(hrtf->N);
    mysofa_tospherical(hrtf.get());
    info.positions.reserve(info.directions);
    info.minDistance = info.maxDistance = hrtf->SourcePosition.values[2];
    for (unsigned i = 0; i < hrtf->M; ++i) {
        const float *p = hrtf->SourcePosition.values + size_t(i) * 3;
        info.positions.append({std::fmod(p[0] + 360.0, 360.0), p[1]});
        info.minDistance = std::min(info.minDistance, double(p[2]));
        info.maxDistance = std::max(info.maxDistance, double(p[2]));
    }
    return info;
}

std::shared_ptr<SofaFilters> SofaFilters::open(const QString &path, int sampleRate)
{
    std::shared_ptr<SofaFilters> f(new SofaFilters);
    int err = MYSOFA_OK;
    f->m_easy = mysofa_open(QFile::encodeName(path).constData(), float(sampleRate), &f->m_length, &err);
    f->m_rate = sampleRate;
    if (!f->m_easy || f->m_length < 1 || f->m_length > 8 * MaxFilterLength) {
        return nullptr;
    }
    return f;
}

SofaFilters::~SofaFilters()
{
    if (m_easy) {
        mysofa_close(m_easy);
    }
}

HrirPair SofaFilters::response(double azimuth, double elevation, double distance) const
{
    float position[3] = {float(azimuth), float(elevation), float(std::max(distance, 0.01))};
    mysofa_s2c(position);
    std::vector<float> left(m_length);
    std::vector<float> right(m_length);
    float delayLeft = 0;
    float delayRight = 0;
    {
        const std::lock_guard lock(m_mutex);
        mysofa_getfilter_float(m_easy, position[0], position[1], position[2], left.data(), right.data(), &delayLeft, &delayRight);
    }
    const auto shift = [this](std::vector<float> &ir, float seconds) {
        const float safe = std::isfinite(seconds) ? std::clamp(seconds, 0.0F, MaxDelaySeconds) : 0.0F;
        ir.insert(ir.begin(), size_t(std::lround(safe * float(m_rate))), 0.0F);
        for (float &v : ir) {
            v = std::isfinite(v) ? v : 0.0F;
        }
    };
    shift(left, delayLeft);
    shift(right, delayRight);
    const size_t n = std::max(left.size(), right.size());
    left.resize(n);
    right.resize(n);
    return {std::move(left), std::move(right)};
}
