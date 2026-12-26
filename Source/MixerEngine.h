#pragma once

#include "TimeStretcher.h"
#include "VolumeEnvelope.h"

#include <atomic>
#include <memory>
#include <vector>

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>

/**
    One audio file, fully decoded into memory at the project sample rate.

    Everything the audio thread touches while playing is either immutable after
    loading (the sample data) or an atomic (the mixer settings).
*/
struct MixerTrack
{
    juce::File file;
    /** File name, used as the key for saved track settings. */
    juce::String name;
    /** Text shown for the track in the UI. */
    juce::String displayName;

    /** Decoded samples, always 2 channels, always at the project sample rate. */
    juce::AudioBuffer<float> audio;

    std::atomic<float> volume { 1.0f };
    std::atomic<bool> mute { false };
    std::atomic<bool> solo { false };

    /** Volume automation, multiplied with `volume`. Empty means no automation. */
    VolumeKeys getVolumeKeys() const
    {
        const juce::SpinLock::ScopedLockType lock (volumeKeysLock);
        return volumeKeys;
    }

    void setVolumeKeys (VolumeKeys newKeys)
    {
        {
            const juce::SpinLock::ScopedLockType lock (volumeKeysLock);
            std::swap (volumeKeys, newKeys);
        }
        // The old keys are freed here, outside the lock.
    }

    /** Held by the audio thread while it mixes this track. */
    mutable juce::SpinLock volumeKeysLock;
    VolumeKeys volumeKeys;

    /** Min/max envelope used for drawing, covering this track's own length. */
    std::vector<float> peakMin, peakMax;

    double fileSampleRate = 0.0;
    juce::int64 fileLengthSamples = 0;

    MixerTrack() = default;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixerTrack)
};

using TrackList = std::vector<std::unique_ptr<MixerTrack>>;

/**
    Plays a set of in-memory tracks in perfect sync.

    Sync comes from the structure rather than from any correction mechanism:
    every track is decoded to the same sample rate up front, and a single
    playhead is used to index into all of them within one device callback. No
    track has its own clock, stream or buffer, so there is nothing to drift.

    Speed changes use WSOLA so tempo moves without pitch shift.
*/
class MixerEngine final : public juce::AudioIODeviceCallback
{
public:
    MixerEngine() = default;
    ~MixerEngine() override = default;

    //==============================================================================
    /** Replaces the loaded tracks. Safe to call while the device is running. */
    void setTracks (TrackList&& newTracks, double sampleRateOfTracks);
    void clearTracks();

    int getNumTracks() const;
    MixerTrack* getTrack (int index) const;

    /** Sample rate the loaded tracks were decoded at. */
    double getProjectSampleRate() const noexcept { return projectSampleRate; }

    /** Length of the longest track; the shared timeline all tracks live on. */
    juce::int64 getTotalLengthSamples() const noexcept { return totalLength.load(); }

    //==============================================================================
    void start();
    void stop();
    void togglePlayPause();
    bool isPlaying() const noexcept { return playing.load(); }
    bool isCountingIn() const noexcept { return countInActive.load(); }

    /**
        Starts a count-in of `counts` beats at `tempoBpm`, then begins playback
        from `songStartSample` on the following beat.
    */
    void startWithCountIn (int counts, int tempoBpm, juce::int64 songStartSample);

    /** Settings used when playback wraps at the end with no loop region. */
    void setCountInSettings (int counts, int tempoBpm);
    void setPlayStartSample (juce::int64 sample);

    /** Playhead in samples on the shared timeline. */
    juce::int64 getPositionSamples() const noexcept { return (juce::int64) playhead.load(); }
    void setPositionSamples (juce::int64 newPosition);

    //==============================================================================
    /** Sets the play/loop range. Positions are clamped and ordered. */
    void setRange (juce::int64 start, juce::int64 end);
    void clearRange();
    bool hasRange() const noexcept;

    /** In point, or 0 when no range is set. */
    juce::int64 getRangeStart() const noexcept;
    /** Out point, or the total length when no range is set. */
    juce::int64 getRangeEnd() const noexcept;

    //==============================================================================
    /** Playback speed as a fraction of normal, e.g. 0.5 for half speed.
        Pitch is preserved; only tempo changes.
    */
    void setSpeed (double newSpeed);
    double getSpeed() const noexcept { return speed.load(); }

    /** Extra gain applied to every track, used by normalize. 1 leaves levels unchanged. */
    void setNormalizeGain (float gain) { normalizeGain.store (gain); }
    float getNormalizeGain() const noexcept { return normalizeGain.load(); }

    /** Output gain applied to every track after volume and normalize. Range 0 to 2. */
    void setMasterGain (float gain) { masterGain.store (juce::jlimit (0.0f, 2.0f, gain)); }
    float getMasterGain() const noexcept { return masterGain.load(); }

    void setLooping (bool shouldLoop) { looping.store (shouldLoop); }
    bool isLooping() const noexcept { return looping.load(); }

    //==============================================================================
    /** Renders the active range to a buffer at normal speed, applying the
        current volume, mute and solo settings. Call with playback stopped and
        with no chance of the track list changing underneath it.
    */
    void renderRangeOffline (juce::AudioBuffer<float>& destination,
                             juce::int64 startSample,
                             juce::int64 numSamples) const;

    /** Renders what playback produces from the start of the current state to the end.
        With loop in/out points, that is the range between them.
        Otherwise it runs from the play-start marker to the end, preceded by the
        count-in (including pickup audio) when count-in is enabled.
        Playback speed, mute, solo and volume are applied.
        Call with playback stopped. Returns the sample rate of the rendered audio.
    */
    double renderExportOffline (juce::AudioBuffer<float>& destination,
                                int countInBeats,
                                int tempoBpm);

    //==============================================================================
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override;
    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                          int numInputChannels,
                                          float* const* outputChannelData,
                                          int numOutputChannels,
                                          int numSamples,
                                          const juce::AudioIODeviceCallbackContext& context) override;

    /** Set when the device opens at a rate the tracks were not decoded for. */
    std::function<void()> onSampleRateMismatch;

    /** Fired on the message thread for each count-in beat (0-based index). */
    std::function<void (int beatIndex)> onCountInBeat;

private:
    void addTracksInto (float* const* outputChannelData,
                        int numOutputChannels,
                        int destOffset,
                        int numSamples,
                        double startPosition,
                        double speedRatio) const;

    void readMixedSource (float* const* destination,
                          int numChannels,
                          juce::int64 startSample,
                          int numSourceSamples) const;

    juce::int64 clampToTimeline (juce::int64 position) const;
    void resetStretcherToPlayhead();
    void renderCountIn (float* const* outputChannelData, int numOutputChannels, int numSamples);
    void renderCountInLeadIn (float* const* outputChannelData, int numOutputChannels, int numSamples);
    void finishCountInAndStartAudio (float* const* outputChannelData,
                                     int numOutputChannels,
                                     int destOffset,
                                     int numSamples);
    void renderPlayback (float* const* outputChannelData, int numOutputChannels, int numSamples);
    void emitCountInBeat (int beatIndex);
    void restartFromPlayStartWithCountIn();

    /** Guards the track list. The audio thread only ever tries the lock. */
    mutable juce::SpinLock trackLock;
    TrackList tracks;

    double projectSampleRate = 0.0;
    std::atomic<juce::int64> totalLength { 0 };

    std::atomic<double> playhead { 0.0 };
    std::atomic<bool> playing { false };
    std::atomic<double> speed { 1.0 };
    std::atomic<float> normalizeGain { 1.0f };
    std::atomic<float> masterGain { 1.0f };
    std::atomic<bool> looping { false };

    std::atomic<juce::int64> rangeStart { -1 };
    std::atomic<juce::int64> rangeEnd { -1 };

    std::atomic<double> deviceSampleRate { 0.0 };

    TimeStretcher stretcher;
    juce::AudioBuffer<float> stretchOutput;
    std::atomic<bool> stretcherNeedsReset { true };

    std::atomic<bool> countInActive { false };
    std::atomic<int> countInBeats { 0 };
    std::atomic<int> countInNextBeat { 0 };
    std::atomic<double> countInSamplesPerBeat { 0.0 };
    std::atomic<double> countInPosition { 0.0 };
    std::atomic<juce::int64> countInSongStart { 0 };
    /** Song samples covered by the whole count-in, at the project sample rate. */
    std::atomic<double> countInLeadInSamples { 0.0 };
    std::atomic<int> countInBeepSamplesRemaining { 0 };
    std::atomic<double> countInBeepPhase { 0.0 };

    /** While exporting, reaching the end must not loop or start another count-in. */
    std::atomic<bool> exporting { false };

    std::atomic<int> configuredCountIn { 0 };
    std::atomic<int> configuredTempo { 120 };
    std::atomic<juce::int64> playStartSample { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixerEngine)
};
