#pragma once

#include "MixerEngine.h"

#include <juce_gui_basics/juce_gui_basics.h>

/**
    Decodes every audio file in a directory into memory, resampling each one to
    a single common sample rate so that the mixer can play them from one shared
    playhead.
*/
class DirectoryLoader final : public juce::ThreadWithProgressWindow
{
public:
    DirectoryLoader (const juce::File& directoryToLoad,
                     double targetSampleRate,
                     juce::AudioFormatManager& formatManager);

    void run() override;

    TrackList takeTracks() noexcept { return std::move (loadedTracks); }
    const juce::StringArray& getErrors() const noexcept { return errors; }

    /** Audio files for a directory, sorted by name. Not recursive.
        Logic Pro packages (*.logicx) use Media/Audio Files, AIFF and MP3 only.
        Same basename with different extensions keeps one file (AIFF > OGG > WAV).
    */
    static juce::Array<juce::File> findAudioFiles (const juce::File& directory,
                                                   juce::AudioFormatManager& formatManager);

    /** Cheap check: true if the folder can be opened, i.e. it holds at least one audio file.
        For Logic projects that means an AIFF or MP3 inside Media/Audio Files. */
    static bool isOpenableDirectory (const juce::File& directory,
                                     juce::AudioFormatManager& formatManager);

    /** True when the path is a Logic Pro project package. */
    static bool isLogicxPackage (const juce::File& directory);

    /** Folder that actually contains the audio files for this selection. */
    static juce::File resolveAudioDirectory (const juce::File& directory);

private:
    std::unique_ptr<MixerTrack> loadFile (const juce::File& file, juce::String& error);

    const juce::File directory;
    const double sampleRate;
    juce::AudioFormatManager& formats;

    TrackList loadedTracks;
    juce::StringArray errors;
    juce::int64 totalSamplesLoaded = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DirectoryLoader)
};
