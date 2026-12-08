#include "MixerEngine.h"

#include <cmath>

namespace
{
    /** Catmull-Rom interpolation, reading zeroes outside the track. */
    inline float sampleAt (const float* data, juce::int64 length, double position)
    {
        const auto index = (juce::int64) std::floor (position);

        if (index < 0 || index >= length)
            return 0.0f;

        const auto at = [data, length] (juce::int64 i)
        {
            return (i < 0 || i >= length) ? 0.0f : data[(size_t) i];
        };

        const auto frac = (float) (position - (double) index);
        const auto y0 = at (index - 1);
        const auto y1 = data[(size_t) index];
        const auto y2 = at (index + 1);
        const auto y3 = at (index + 2);

        const auto a = -0.5f * y0 + 1.5f * y1 - 1.5f * y2 + 0.5f * y3;
        const auto b = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const auto c = -0.5f * y0 + 0.5f * y2;

        return ((a * frac + b) * frac + c) * frac + y1;
    }
}

//==============================================================================
void MixerEngine::setTracks (TrackList&& newTracks, double sampleRateOfTracks)
{
    juce::int64 longest = 0;

    for (auto& track : newTracks)
        longest = juce::jmax (longest, (juce::int64) track->audio.getNumSamples());

    {
        const juce::SpinLock::ScopedLockType lock (trackLock);
        tracks = std::move (newTracks);
        projectSampleRate = sampleRateOfTracks;
    }

    totalLength.store (longest);
    playing.store (false);
    playhead.store (0.0);
    rangeStart.store (-1);
    rangeEnd.store (-1);
}

void MixerEngine::clearTracks()
{
    setTracks ({}, projectSampleRate);
}

int MixerEngine::getNumTracks() const
{
    const juce::SpinLock::ScopedLockType lock (trackLock);
    return (int) tracks.size();
}

MixerTrack* MixerEngine::getTrack (int index) const
{
    const juce::SpinLock::ScopedLockType lock (trackLock);

    if (juce::isPositiveAndBelow (index, (int) tracks.size()))
        return tracks[(size_t) index].get();

    return nullptr;
}

//==============================================================================
juce::int64 MixerEngine::clampToTimeline (juce::int64 position) const
{
    return juce::jlimit<juce::int64> (0, totalLength.load(), position);
}

bool MixerEngine::hasRange() const noexcept
{
    const auto start = rangeStart.load();
    const auto end = rangeEnd.load();

    return start >= 0 && end > start;
}

juce::int64 MixerEngine::getRangeStart() const noexcept
{
    return hasRange() ? rangeStart.load() : 0;
}

juce::int64 MixerEngine::getRangeEnd() const noexcept
{
    return hasRange() ? juce::jmin (rangeEnd.load(), totalLength.load()) : totalLength.load();
}

void MixerEngine::setRange (juce::int64 start, juce::int64 end)
{
    auto from = clampToTimeline (juce::jmin (start, end));
    auto to = clampToTimeline (juce::jmax (start, end));

    // Too small a drag is a click, not a range.
    if (to - from < 2)
    {
        clearRange();
        return;
    }

    rangeStart.store (from);
    rangeEnd.store (to);

    const auto position = playhead.load();

    if (position < (double) from || position > (double) to)
        playhead.store ((double) from);
}

void MixerEngine::clearRange()
{
    rangeStart.store (-1);
    rangeEnd.store (-1);
}

//==============================================================================
void MixerEngine::start()
{
    if (totalLength.load() <= 0)
        return;

    const auto from = (double) getRangeStart();
    const auto to = (double) getRangeEnd();
    const auto position = playhead.load();

    // Starting from the end of the range rewinds rather than playing nothing.
    if (position < from || position >= to - 1.0)
        playhead.store (from);

    playing.store (true);
}

void MixerEngine::stop()
{
    playing.store (false);
}

void MixerEngine::togglePlayPause()
{
    if (isPlaying())
        stop();
    else
        start();
}

void MixerEngine::setPositionSamples (juce::int64 newPosition)
{
    const auto from = getRangeStart();
    const auto to = getRangeEnd();

    playhead.store ((double) juce::jlimit (from, juce::jmax (from, to), clampToTimeline (newPosition)));
}

void MixerEngine::setSpeed (double newSpeed)
{
    speed.store (juce::jlimit (0.1, 1.0, newSpeed));
}

//==============================================================================
void MixerEngine::addTracksInto (float* const* outputChannelData,
                                 int numOutputChannels,
                                 int destOffset,
                                 int numSamples,
                                 double startPosition,
                                 double speedRatio) const
{
    if (numSamples <= 0)
        return;

    auto anySoloed = false;

    for (auto& track : tracks)
    {
        if (track->solo.load())
        {
            anySoloed = true;
            break;
        }
    }

    // At normal speed from a whole sample the reads are plain integer indexes,
    // so every track is sample-aligned with no interpolation error at all.
    const auto wholeSampleStep = juce::exactlyEqual (speedRatio, 1.0)
                                 && juce::exactlyEqual (startPosition, std::floor (startPosition));

    for (auto& track : tracks)
    {
        const auto gain = track->volume.load();
        const auto audible = ! track->mute.load() && (! anySoloed || track->solo.load());

        if (! audible || gain <= 0.0f)
            continue;

        const auto length = (juce::int64) track->audio.getNumSamples();

        if (length <= 0)
            continue;

        const auto numSourceChannels = track->audio.getNumChannels();

        for (int channel = 0; channel < numOutputChannels; ++channel)
        {
            auto* destination = outputChannelData[channel];

            if (destination == nullptr)
                continue;

            destination += destOffset;

            const auto* source = track->audio.getReadPointer (juce::jmin (channel, numSourceChannels - 1));

            if (wholeSampleStep)
            {
                const auto start = (juce::int64) startPosition;

                if (start >= length)
                    continue;

                const auto count = (int) juce::jmin ((juce::int64) numSamples, length - start);
                juce::FloatVectorOperations::addWithMultiply (destination, source + start, gain, count);
            }
            else
            {
                for (int i = 0; i < numSamples; ++i)
                    destination[i] += gain * sampleAt (source, length, startPosition + (double) i * speedRatio);
            }
        }
    }
}

void MixerEngine::renderRangeOffline (juce::AudioBuffer<float>& destination,
                                      juce::int64 startSample,
                                      juce::int64 numSamples) const
{
    destination.clear();

    addTracksInto (destination.getArrayOfWritePointers(),
                   destination.getNumChannels(),
                   0,
                   (int) juce::jmin (numSamples, (juce::int64) destination.getNumSamples()),
                   (double) startSample,
                   1.0);
}

//==============================================================================
void MixerEngine::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    const auto rate = device != nullptr ? device->getCurrentSampleRate() : 0.0;
    deviceSampleRate.store (rate);

    const juce::SpinLock::ScopedLockType lock (trackLock);

    if (! tracks.empty() && projectSampleRate > 0.0 && ! juce::exactlyEqual (projectSampleRate, rate))
        if (onSampleRateMismatch != nullptr)
            juce::MessageManager::callAsync (onSampleRateMismatch);
}

void MixerEngine::audioDeviceStopped()
{
    playing.store (false);
}

void MixerEngine::audioDeviceIOCallbackWithContext (const float* const*,
                                                    int,
                                                    float* const* outputChannelData,
                                                    int numOutputChannels,
                                                    int numSamples,
                                                    const juce::AudioIODeviceCallbackContext&)
{
    for (int channel = 0; channel < numOutputChannels; ++channel)
        if (outputChannelData[channel] != nullptr)
            juce::FloatVectorOperations::clear (outputChannelData[channel], numSamples);

    const juce::SpinLock::ScopedTryLockType lock (trackLock);

    if (! lock.isLocked() || tracks.empty() || ! playing.load())
        return;

    const auto from = (double) getRangeStart();
    const auto to = (double) getRangeEnd();

    if (to <= from)
        return;

    const auto ratio = speed.load();
    auto position = playhead.load();

    if (position < from || position >= to)
        position = from;

    auto written = 0;

    while (written < numSamples)
    {
        const auto sourceSamplesLeft = to - position;

        if (sourceSamplesLeft <= 0.0)
        {
            if (! looping.load())
            {
                playing.store (false);
                position = to;
                break;
            }

            position = from;
            continue;
        }

        const auto outputSamplesLeftInRange = (int) std::ceil (sourceSamplesLeft / ratio);
        const auto chunk = juce::jmax (1, juce::jmin (numSamples - written, outputSamplesLeftInRange));

        // One call, one playhead, all tracks: this is what keeps them in sync.
        addTracksInto (outputChannelData, numOutputChannels, written, chunk, position, ratio);

        position += (double) chunk * ratio;
        written += chunk;
    }

    playhead.store (position);
}
