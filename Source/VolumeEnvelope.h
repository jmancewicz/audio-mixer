#pragma once

#include <cmath>
#include <vector>

#include <juce_core/juce_core.h>

/** One volume automation point on the shared timeline. */
struct VolumeKey
{
    juce::int64 sample = 0;
    /** 0 = silent, 1 = full volume, in steps of volumeKeyStep. */
    float value = 1.0f;
};

/** Volume keys sorted by sample. */
using VolumeKeys = std::vector<VolumeKey>;

constexpr float volumeKeyStep = 0.05f;

inline float quantiseVolumeKeyValue (float value)
{
    return juce::jlimit (0.0f, 1.0f, std::round (value / volumeKeyStep) * volumeKeyStep);
}

/**
    Envelope value at a position: constant before the first key and after the
    last, linear between keys. `segmentHint` is the index of the first key after
    the previous position; reuse it across calls with increasing positions.
*/
inline float volumeEnvelopeAt (const VolumeKeys& keys, double position, size_t& segmentHint)
{
    const auto numKeys = keys.size();

    if (segmentHint > numKeys || (segmentHint > 0 && (double) keys[segmentHint - 1].sample > position))
        segmentHint = 0;

    while (segmentHint < numKeys && (double) keys[segmentHint].sample <= position)
        ++segmentHint;

    if (segmentHint == 0)
        return keys.front().value;

    if (segmentHint == numKeys)
        return keys.back().value;

    const auto& before = keys[segmentHint - 1];
    const auto& after = keys[segmentHint];
    const auto span = (double) (after.sample - before.sample);
    const auto proportion = span > 0.0 ? (position - (double) before.sample) / span : 1.0;

    return before.value + (float) proportion * (after.value - before.value);
}
