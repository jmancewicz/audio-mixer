#include "MixerEngine.h"

#include <cmath>
#include <limits>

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

    constexpr double speedBypassEpsilon = 0.001;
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
        stretcher.prepare (2, sampleRateOfTracks > 0.0 ? sampleRateOfTracks : 48000.0);
    }

    totalLength.store (longest);
    playing.store (false);
    countInActive.store (false);
    countInBeepSamplesRemaining.store (0);
    playhead.store (0.0);
    rangeStart.store (-1);
    rangeEnd.store (-1);
    looping.store (false);
    stretcherNeedsReset.store (true);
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
    looping.store (true);

    const auto position = playhead.load();

    if (position < (double) from || position > (double) to)
    {
        playhead.store ((double) from);
        stretcherNeedsReset.store (true);
    }
}

void MixerEngine::clearRange()
{
    rangeStart.store (-1);
    rangeEnd.store (-1);
    looping.store (false);
}

//==============================================================================
void MixerEngine::start()
{
    if (totalLength.load() <= 0)
        return;

    countInActive.store (false);
    countInBeepSamplesRemaining.store (0);

    const auto from = (double) getRangeStart();
    const auto to = (double) getRangeEnd();
    const auto position = playhead.load();

    // Starting from the end of the range rewinds rather than playing nothing.
    if (position < from || position >= to - 1.0)
    {
        playhead.store (from);
        stretcherNeedsReset.store (true);
    }

    playing.store (true);
}

void MixerEngine::startWithCountIn (int counts, int tempoBpm, juce::int64 songStartSample)
{
    if (totalLength.load() <= 0)
        return;

    const auto clampedCounts = juce::jmax (0, counts);
    const auto clampedTempo = juce::jlimit (1, 720, tempoBpm);

    if (clampedCounts <= 0)
    {
        setPositionSamples (songStartSample);
        start();
        return;
    }

    const auto rate = deviceSampleRate.load() > 0.0 ? deviceSampleRate.load()
                     : (projectSampleRate > 0.0 ? projectSampleRate : 48000.0);

    countInActive.store (true);
    countInBeats.store (clampedCounts);
    countInNextBeat.store (0);
    countInSamplesPerBeat.store (rate * 60.0 / (double) clampedTempo);
    countInPosition.store (0.0);
    countInSongStart.store (clampToTimeline (songStartSample));
    countInBeepSamplesRemaining.store (0);
    countInBeepPhase.store (0.0);

    playhead.store ((double) countInSongStart.load());
    stretcherNeedsReset.store (true);
    playing.store (true);
}

void MixerEngine::stop()
{
    playing.store (false);
    countInActive.store (false);
    countInBeepSamplesRemaining.store (0);
}

void MixerEngine::togglePlayPause()
{
    if (isPlaying())
        stop();
    else
        start();
}

juce::int64 MixerEngine::findFirstAudioSample (float amplitudeThreshold) const
{
    const juce::SpinLock::ScopedLockType lock (trackLock);

    auto earliest = std::numeric_limits<juce::int64>::max();

    for (const auto& track : tracks)
    {
        if (track == nullptr)
            continue;

        const auto length = track->audio.getNumSamples();

        if (length <= 0)
            continue;

        auto foundInTrack = length;

        if (! track->peakMax.empty())
        {
            const auto numBins = (int) track->peakMax.size();

            for (int bin = 0; bin < numBins; ++bin)
            {
                if (track->peakMax[(size_t) bin] < amplitudeThreshold
                    && track->peakMin[(size_t) bin] > -amplitudeThreshold)
                {
                    continue;
                }

                const auto start = (int) ((juce::int64) bin * length / numBins);
                const auto end = juce::jmax (start + 1, (int) ((juce::int64) (bin + 1) * length / numBins));

                for (int i = start; i < end; ++i)
                {
                    for (int channel = 0; channel < track->audio.getNumChannels(); ++channel)
                    {
                        if (std::abs (track->audio.getSample (channel, i)) >= amplitudeThreshold)
                        {
                            foundInTrack = i;
                            goto nextTrack;
                        }
                    }
                }
            }
        }
        else
        {
            for (int i = 0; i < length; ++i)
            {
                for (int channel = 0; channel < track->audio.getNumChannels(); ++channel)
                {
                    if (std::abs (track->audio.getSample (channel, i)) >= amplitudeThreshold)
                    {
                        foundInTrack = i;
                        goto nextTrack;
                    }
                }
            }
        }

       nextTrack:
        if (foundInTrack < length)
            earliest = juce::jmin (earliest, (juce::int64) foundInTrack);
    }

    if (earliest == std::numeric_limits<juce::int64>::max())
        return 0;

    return earliest;
}

void MixerEngine::setPositionSamples (juce::int64 newPosition)
{
    const auto from = getRangeStart();
    const auto to = getRangeEnd();

    playhead.store ((double) juce::jlimit (from, juce::jmax (from, to), clampToTimeline (newPosition)));
    stretcherNeedsReset.store (true);
}

void MixerEngine::setSpeed (double newSpeed)
{
    const auto limited = juce::jlimit (0.1, 1.0, newSpeed);

    if (! juce::approximatelyEqual (limited, speed.load()))
    {
        speed.store (limited);
        stretcherNeedsReset.store (true);
    }
}

void MixerEngine::resetStretcherToPlayhead()
{
    stretcher.reset (playhead.load());
    stretcherNeedsReset.store (false);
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

void MixerEngine::readMixedSource (float* const* destination,
                                   int numChannels,
                                   juce::int64 startSample,
                                   int numSourceSamples) const
{
    for (int ch = 0; ch < numChannels; ++ch)
        if (destination[ch] != nullptr)
            juce::FloatVectorOperations::clear (destination[ch], numSourceSamples);

    if (numSourceSamples <= 0)
        return;

    // Source for the stretcher is always mixed at 1x; tempo comes from WSOLA.
    addTracksInto (destination, numChannels, 0, numSourceSamples, (double) startSample, 1.0);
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

    const auto outs = juce::jmax (2, device != nullptr ? device->getActiveOutputChannels().countNumberOfSetBits() : 2);
    const auto block = device != nullptr ? device->getCurrentBufferSizeSamples() : 2048;

    stretcher.prepare (outs, rate > 0.0 ? rate : (projectSampleRate > 0.0 ? projectSampleRate : 48000.0));
    stretchOutput.setSize (outs, juce::jmax (block, 2048));
    stretcherNeedsReset.store (true);

    if (! tracks.empty() && projectSampleRate > 0.0 && ! juce::exactlyEqual (projectSampleRate, rate))
        if (onSampleRateMismatch != nullptr)
            juce::MessageManager::callAsync (onSampleRateMismatch);
}

void MixerEngine::audioDeviceStopped()
{
    // Keep the transport playing flag so sleep/wake or device switches can
    // resume without forcing the user to press play again.
    stretcherNeedsReset.store (true);
}

void MixerEngine::emitCountInBeat (int beatIndex)
{
    if (onCountInBeat == nullptr)
        return;

    juce::MessageManager::callAsync ([callback = onCountInBeat, beatIndex]
    {
        if (callback != nullptr)
            callback (beatIndex);
    });
}

void MixerEngine::renderCountIn (float* const* outputChannelData, int numOutputChannels, int numSamples)
{
    constexpr double beepHz = 1000.0;
    constexpr double beepSeconds = 0.05;
    constexpr float beepGain = 0.35f;

    const auto rate = deviceSampleRate.load() > 0.0 ? deviceSampleRate.load()
                     : (projectSampleRate > 0.0 ? projectSampleRate : 48000.0);
    const auto samplesPerBeat = countInSamplesPerBeat.load();
    const auto totalBeats = countInBeats.load();
    const auto beepLength = juce::jmax (1, (int) std::lround (rate * beepSeconds));

    auto position = countInPosition.load();
    auto nextBeat = countInNextBeat.load();
    auto beepRemaining = countInBeepSamplesRemaining.load();
    auto beepPhase = countInBeepPhase.load();

    auto rendered = 0;

    while (rendered < numSamples)
    {
        const auto countInEnd = samplesPerBeat * (double) totalBeats;

        if (position + 0.0001 >= countInEnd)
        {
            countInPosition.store (countInEnd);
            countInNextBeat.store (totalBeats);
            countInBeepSamplesRemaining.store (0);
            finishCountInAndStartAudio (outputChannelData, numOutputChannels, rendered, numSamples - rendered);
            return;
        }

        if (nextBeat < totalBeats && position + 0.0001 >= samplesPerBeat * (double) nextBeat)
        {
            emitCountInBeat (nextBeat);
            beepRemaining = beepLength;
            beepPhase = 0.0;
            ++nextBeat;
        }

        const auto samplesUntilNextBeat = nextBeat < totalBeats
            ? juce::jmax (1, (int) std::ceil (samplesPerBeat * (double) nextBeat - position))
            : juce::jmax (1, (int) std::ceil (countInEnd - position));
        const auto chunk = juce::jmin (numSamples - rendered, samplesUntilNextBeat);

        for (int i = 0; i < chunk; ++i)
        {
            auto sample = 0.0f;

            if (beepRemaining > 0)
            {
                const auto envelope = (float) beepRemaining / (float) beepLength;
                sample = (float) std::sin (beepPhase * juce::MathConstants<double>::twoPi) * beepGain * envelope;
                beepPhase += beepHz / rate;

                if (beepPhase >= 1.0)
                    beepPhase -= 1.0;

                --beepRemaining;
            }

            for (int channel = 0; channel < numOutputChannels; ++channel)
                if (outputChannelData[channel] != nullptr)
                    outputChannelData[channel][rendered + i] = sample;
        }

        position += (double) chunk;
        rendered += chunk;
    }

    countInPosition.store (position);
    countInNextBeat.store (nextBeat);
    countInBeepSamplesRemaining.store (beepRemaining);
    countInBeepPhase.store (beepPhase);
}

void MixerEngine::finishCountInAndStartAudio (float* const* outputChannelData,
                                              int numOutputChannels,
                                              int destOffset,
                                              int numSamples)
{
    countInActive.store (false);
    countInBeepSamplesRemaining.store (0);

    playhead.store ((double) countInSongStart.load());
    stretcherNeedsReset.store (true);

    if (numSamples <= 0)
        return;

    // Render the first audio block into the remaining part of this callback.
    if (destOffset == 0)
    {
        renderPlayback (outputChannelData, numOutputChannels, numSamples);
        return;
    }

    float* offsetChannels[8] {};
    const auto channelsToWrite = juce::jmin (numOutputChannels, 8);

    for (int ch = 0; ch < channelsToWrite; ++ch)
        offsetChannels[ch] = outputChannelData[ch] != nullptr ? outputChannelData[ch] + destOffset : nullptr;

    renderPlayback (offsetChannels, channelsToWrite, numSamples);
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

    if (countInActive.load())
    {
        renderCountIn (outputChannelData, numOutputChannels, numSamples);
        return;
    }

    renderPlayback (outputChannelData, numOutputChannels, numSamples);
}

void MixerEngine::renderPlayback (float* const* outputChannelData, int numOutputChannels, int numSamples)
{
    const auto from = (double) getRangeStart();
    const auto to = (double) getRangeEnd();

    if (to <= from)
        return;

    const auto ratio = speed.load();
    auto position = playhead.load();

    if (position < from || position >= to)
    {
        position = from;
        playhead.store (position);
        stretcherNeedsReset.store (true);
    }

    if (stretcherNeedsReset.load())
        resetStretcherToPlayhead();

    const auto useStretcher = std::abs (ratio - 1.0) > speedBypassEpsilon;

    if (! useStretcher)
    {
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

            const auto chunk = juce::jmax (1, juce::jmin (numSamples - written, (int) std::ceil (sourceSamplesLeft)));

            addTracksInto (outputChannelData, numOutputChannels, written, chunk, position, 1.0);

            position += (double) chunk;
            written += chunk;
        }

        playhead.store (position);
        return;
    }

    // Pitch-preserving path: mix at 1x into the stretcher, advance playhead by
    // the source samples it consumes so every track stays on one shared clock.
    if (stretchOutput.getNumChannels() < numOutputChannels || stretchOutput.getNumSamples() < numSamples)
        stretchOutput.setSize (numOutputChannels, numSamples, false, false, true);

    stretchOutput.clear();

    const auto rangeStartSample = (juce::int64) from;
    const auto rangeEndSample = (juce::int64) to;
    const auto rangeLength = juce::jmax<juce::int64> (1, rangeEndSample - rangeStartSample);
    const auto shouldLoop = looping.load();

    stretcher.process (
        [this, rangeStartSample, rangeEndSample, rangeLength, shouldLoop] (float* const* destination,
                                                                          int numChannels,
                                                                          juce::int64 startSample,
                                                                          int numSourceSamples)
        {
            for (int ch = 0; ch < numChannels; ++ch)
                if (destination[ch] != nullptr)
                    juce::FloatVectorOperations::clear (destination[ch], numSourceSamples);

            auto remaining = numSourceSamples;
            auto destOffset = 0;
            auto cursor = startSample;

            float* channelPointers[8] {};

            while (remaining > 0)
            {
                if (cursor >= rangeEndSample || cursor < rangeStartSample)
                {
                    if (! shouldLoop)
                        break;

                    const auto wrapped = (cursor - rangeStartSample) % rangeLength;
                    cursor = rangeStartSample + (wrapped < 0 ? wrapped + rangeLength : wrapped);
                }

                const auto available = (int) juce::jmin ((juce::int64) remaining, rangeEndSample - cursor);

                if (available <= 0)
                    break;

                const auto channelsToWrite = juce::jmin (numChannels, 8);

                for (int ch = 0; ch < channelsToWrite; ++ch)
                    channelPointers[ch] = destination[ch] + destOffset;

                readMixedSource (channelPointers, channelsToWrite, cursor, available);

                cursor += available;
                destOffset += available;
                remaining -= available;
            }
        },
        stretchOutput.getArrayOfWritePointers(),
        numOutputChannels,
        numSamples,
        ratio);

    for (int ch = 0; ch < numOutputChannels; ++ch)
        if (outputChannelData[ch] != nullptr)
            juce::FloatVectorOperations::copy (outputChannelData[ch],
                                               stretchOutput.getReadPointer (ch),
                                               numSamples);

    position = stretcher.getSourcePosition();

    if (position >= to)
    {
        if (looping.load())
        {
            // Keep looping: wrap and refresh stretcher state at the in point.
            const auto overshoot = position - to;
            position = from + std::fmod (overshoot, to - from);
            playhead.store (position);
            stretcher.reset (position);
        }
        else
        {
            playing.store (false);
            playhead.store (to);
            stretcherNeedsReset.store (true);
        }
    }
    else
    {
        playhead.store (position);
    }
}
