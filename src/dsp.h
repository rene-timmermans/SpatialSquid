// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "sofafile.h"

#include <QByteArray>

#include <complex>
#include <vector>

namespace Dsp
{
// In-place radix-2 transform; the size has to be a power of two.
void fft(std::vector<std::complex<double>> &data, bool inverse = false);
// Level in dB per bin, for bins 0..size/2.
std::vector<double> magnitudeDb(const std::vector<float> &impulse, int size);

struct Direction {
    double azimuth = 0;
    double elevation = 0;
    double distance = 1;
};
// A 16-bit stereo WAV file with noise that moves along the path.
QByteArray renderNoise(const SofaFilters &filters, const std::vector<Direction> &path, double seconds);
// Once around the head, counterclockwise from the front.
std::vector<Direction> circle();
}
