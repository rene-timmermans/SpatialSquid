// SPDX-License-Identifier: GPL-3.0-or-later
#include "dsp.h"

#include <QtEndian>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <random>

namespace
{
constexpr double Pi = std::numbers::pi;
constexpr size_t Window = 2048;
constexpr double PeakLevel = 0.35; // about -9 dBFS, comfortable next to music
constexpr double FloorDb = -120;

size_t powerOfTwo(size_t n)
{
    size_t p = 1;
    while (p < n) {
        p *= 2;
    }
    return p;
}

template<typename T>
void append(QByteArray &out, T value)
{
    const T le = qToLittleEndian(value);
    out.append(reinterpret_cast<const char *>(&le), sizeof(T));
}
}

void Dsp::fft(std::vector<std::complex<double>> &data, bool inverse)
{
    const size_t n = data.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            std::swap(data[i], data[j]);
        }
    }
    std::vector<std::complex<double>> twiddle(n / 2);
    for (size_t k = 0; k < twiddle.size(); ++k) {
        twiddle[k] = std::polar(1.0, (inverse ? 2 : -2) * Pi * double(k) / double(n));
    }
    for (size_t len = 2; len <= n; len *= 2) {
        const size_t stride = n / len;
        for (size_t i = 0; i < n; i += len) {
            for (size_t k = 0; k < len / 2; ++k) {
                const auto u = data[i + k];
                const auto v = data[i + k + len / 2] * twiddle[k * stride];
                data[i + k] = u + v;
                data[i + k + len / 2] = u - v;
            }
        }
    }
    if (inverse) {
        for (auto &v : data) {
            v /= double(n);
        }
    }
}

std::vector<double> Dsp::magnitudeDb(const std::vector<float> &impulse, int size)
{
    std::vector<std::complex<double>> data(powerOfTwo(std::max<size_t>(impulse.size(), size_t(size))));
    std::copy(impulse.begin(), impulse.end(), data.begin());
    fft(data);
    std::vector<double> out(data.size() / 2 + 1);
    for (size_t i = 0; i < out.size(); ++i) {
        out[i] = std::max(FloorDb, 20 * std::log10(std::abs(data[i]) + 1e-12));
    }
    return out;
}

std::vector<Dsp::Direction> Dsp::circle()
{
    std::vector<Direction> path;
    for (int a = 0; a <= 360; a += 3) {
        path.push_back({double(a % 360), 0, 1});
    }
    return path;
}

QByteArray Dsp::renderNoise(const SofaFilters &filters, const std::vector<Direction> &path, double seconds)
{
    const int rate = filters.sampleRate();
    const auto total = size_t(std::max(0.1, seconds) * rate);
    // Pink noise: closer to music than white noise. Always the same noise, so
    // profiles can be compared.
    std::vector<double> input(total);
    std::minstd_rand random(1);
    std::uniform_real_distribution<double> uniform(-1, 1);
    double b0 = 0;
    double b1 = 0;
    double b2 = 0;
    const size_t fade = std::min<size_t>(total / 4, size_t(rate / 50));
    for (size_t i = 0; i < total; ++i) {
        const double white = uniform(random);
        b0 = 0.99765 * b0 + white * 0.0990460;
        b1 = 0.96300 * b1 + white * 0.2965164;
        b2 = 0.57000 * b2 + white * 1.0526913;
        const double edge = std::min({1.0, double(i) / double(fade), double(total - i) / double(fade)});
        input[i] = (b0 + b1 + b2 + white * 0.1848) * edge;
    }

    // Overlapping windows, each with the filter of its own direction.
    std::vector<double> left;
    std::vector<double> right;
    HrirPair hrir;
    size_t loaded = SIZE_MAX; // no direction yet
    std::vector<std::complex<double>> filter;
    constexpr size_t Hop = Window / 2;
    for (size_t start = 0; start < total + Hop; start += Hop) {
        const size_t index = path.size() < 2 ? 0 : std::min(path.size() - 1, start * path.size() / total);
        if (index != loaded) {
            const Direction d = path.empty() ? Direction{} : path[index];
            hrir = filters.response(d.azimuth, d.elevation, d.distance);
            // Both ears in one transform: left is the real part, right the imaginary part.
            filter.assign(powerOfTwo(Window + hrir.left.size()), {});
            for (size_t i = 0; i < hrir.left.size(); ++i) {
                filter[i] = {hrir.left[i], hrir.right[i]};
            }
            fft(filter);
            loaded = index;
        }
        std::vector<std::complex<double>> block(filter.size());
        for (size_t i = 0; i < Window; ++i) {
            const size_t at = start + i;
            if (at >= Hop && at - Hop < total) {
                block[i] = input[at - Hop] * (0.5 - 0.5 * std::cos(2 * Pi * double(i) / double(Window)));
            }
        }
        fft(block);
        for (size_t i = 0; i < block.size(); ++i) {
            block[i] *= filter[i];
        }
        fft(block, true);
        const size_t end = start + block.size();
        if (left.size() < end) {
            left.resize(end);
            right.resize(end);
        }
        for (size_t i = 0; i < block.size(); ++i) {
            left[start + i] += block[i].real();
            right[start + i] += block[i].imag();
        }
    }

    double peak = 1e-9;
    for (size_t i = 0; i < left.size(); ++i) {
        peak = std::max({peak, std::abs(left[i]), std::abs(right[i])});
    }
    const double scale = PeakLevel * 32767 / peak;
    const auto bytes = quint32(left.size() * 4);
    QByteArray wav;
    wav.reserve(qsizetype(bytes) + 44);
    wav.append("RIFF");
    append<quint32>(wav, 36 + bytes);
    wav.append("WAVEfmt ");
    append<quint32>(wav, 16);
    append<quint16>(wav, 1);
    append<quint16>(wav, 2);
    append<quint32>(wav, quint32(rate));
    append<quint32>(wav, quint32(rate) * 4);
    append<quint16>(wav, 4);
    append<quint16>(wav, 16);
    wav.append("data");
    append<quint32>(wav, bytes);
    for (size_t i = 0; i < left.size(); ++i) {
        append<qint16>(wav, qint16(std::lround(left[i] * scale)));
        append<qint16>(wav, qint16(std::lround(right[i] * scale)));
    }
    return wav;
}
