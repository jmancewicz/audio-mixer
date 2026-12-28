#pragma once

#include "VolumeEnvelope.h"

#include <map>

#include <juce_core/juce_core.h>

/** Mixer state for a single audio file. */
struct TrackSettings
{
    float volume = 1.0f;
    bool mute = false;
    bool solo = false;
    VolumeKeys volumeKeys;
};

/**
    The settings file that lives in the audio directory itself, so a folder of
    audio carries its own mix, loop and view.
*/
struct MixerConfig
{
    double playbackSpeed = 1.0;

    /** Loop region in samples; both -1 means no loop. */
    juce::int64 loopStart = -1;
    juce::int64 loopEnd = -1;

    /** Timeline view window; viewLength <= 0 means "show everything". */
    juce::int64 viewStart = 0;
    juce::int64 viewLength = 0;

    bool fullscreen = false;

    /** Whether the count-in is switched on (the panel's checkbox). */
    bool countInEnabled = false;

    /** Count-in beats before playback. */
    int countIn = 0;

    /** Count-in tempo in beats per minute. */
    int tempo = 120;

    /** User-chosen play-start sample; go-to-start and count-in use this. */
    juce::int64 playStart = 0;

    /** Scale every track so the loudest sample reaches full scale. */
    bool normalize = false;

    /** Output gain, 0 to 2. */
    double masterGain = 1.0;

    /** MusicXML part id shown under the waveforms. */
    juce::String scorePart;

    /** Measure number aligned with the play-start marker. */
    juce::String scoreAlignMeasure;

    /** Share of the area under the transport bar given to the score pane. */
    double scorePaneRatio = 0.5;

    /** Keyed on file name, so files can be added to the folder later. */
    std::map<juce::String, TrackSettings> tracks;

    static juce::File getFileFor (const juce::File& directory);
    static MixerConfig load (const juce::File& directory);

    bool save (const juce::File& directory) const;
};
