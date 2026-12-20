// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 Dirty Octopus

#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace scrr::dsp {
// Independent of the (possibly modulated) split count. All indices are
// zero-based here. Only the active prefix is part of the saved pattern.
struct ChannelSequence
{
    static constexpr int maxLength = 64;
    int length { 4 };
    std::array<int, maxLength> channels = []
    {
        std::array<int, maxLength> order {};
        for (int i = 0; i < maxLength; ++i) order[(size_t) i] = i % 4;
        return order;
    }();

    int channelForSlice (int slice) const noexcept
    {
        const auto step = std::max (0, slice) % std::clamp (length, 1, maxLength);
        return std::clamp (channels[(size_t) step], 0, 3);
    }

    bool usesChannel (int channel, int sliceCount) const noexcept
    {
        const int steps = std::min (sliceCount, std::clamp (length, 1, maxLength));
        for (int i = 0; i < steps; ++i)
            if (channelForSlice (i) == channel) return true;
        return false;
    }

    bool operator== (const ChannelSequence& other) const noexcept
    {
        return length == other.length
            && std::equal (channels.begin(), channels.begin() + std::clamp (length, 1, maxLength), other.channels.begin());
    }
    bool operator!= (const ChannelSequence& other) const noexcept { return ! (*this == other); }
    bool isDefault() const noexcept { return *this == ChannelSequence {}; }
};

// Shared by the audio routing and its spectrum overlay. The GUI samples the
// same FFT bins as the spectrogram, including DC/Nyquist and crossfades.
class FrequencySplit
{
public:
    struct SliceWeights
    {
        int first {}, second { -1 };
        float firstWeight { 1.0f }, secondWeight {};
    };

    FrequencySplit (double hostRate, int count, float crossfade, const ChannelSequence& order = {})
        : sequence (order), slices (std::clamp (count, 1, ChannelSequence::maxLength)),
          cfRange (std::clamp (crossfade, 0.0f, 100.0f) / 100.0f * .5f),
          logMin (std::log (20.0f)),
          invLogRange (1.0f / std::max (1.0e-6f, std::log (std::max (40.0f, (float) (hostRate * .5))) - logMin)) {}

    // Keep slice identity until a caller explicitly folds slices into four racks.
    SliceWeights sliceWeightsForBin (int bin, int bins, double fftRate) const noexcept
    {
        if (bin <= 0 || bin >= bins - 1) return {};
        const float frequency = (float) bin * ((float) (fftRate * .5) / (float) (bins - 1));
        const float logPos = (std::log (std::max (20.0f, frequency)) - logMin) * invLogRange;
        const float pos = std::clamp (logPos * (float) slices, 0.0f, (float) (slices - 1) + .999f);
        const int slice = std::clamp ((int) pos, 0, slices - 1);
        const float frac = pos - (float) slice;
        float weight = 1.0f;
        if (cfRange > 0)
        {
            const float distance = std::min (frac, 1 - frac);
            if (distance < cfRange) weight = distance / cfRange;
        }
        SliceWeights result { slice, -1, weight, 0.0f };
        if (cfRange > 0 && weight < 1)
        {
            if (frac < .5f && slice > 0) result.second = slice - 1;
            else if (frac >= .5f && slice < slices - 1) result.second = slice + 1;
            if (result.second >= 0) result.secondWeight = 1 - weight;
        }
        const float sum = result.firstWeight + result.secondWeight;
        if (sum > 1.0e-6f) { result.firstWeight /= sum; result.secondWeight /= sum; }
        else result = {};
        return result;
    }

    std::array<float, 4> weightsForBin (int bin, int bins, double fftRate) const noexcept
    {
        const auto slicesForBin = sliceWeightsForBin (bin, bins, fftRate);
        std::array<float, 4> weights {};
        weights[(size_t) sequence.channelForSlice (slicesForBin.first)] = slicesForBin.firstWeight;
        if (slicesForBin.second >= 0)
            weights[(size_t) sequence.channelForSlice (slicesForBin.second)] += slicesForBin.secondWeight;
        return weights;
    }
private:
    ChannelSequence sequence;
    int slices;
    float cfRange, logMin, invLogRange;
};
} // namespace scrr::dsp
