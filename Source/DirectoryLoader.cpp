#include "DirectoryLoader.h"

#include <cmath>

namespace
{
    constexpr int numChannelsPerTrack = 2;

    /** Tracks are held in RAM, so refuse to load a hopelessly large folder. */
    constexpr juce::int64 maxTotalSamples = 2LL * 1024 * 1024 * 1024 / (numChannelsPerTrack * 4);

    void buildPeaks (MixerTrack& track)
    {
        const auto length = track.audio.getNumSamples();
        const auto numBins = juce::jlimit (1, 16384, length / 64);

        track.peakMin.assign ((size_t) numBins, 0.0f);
        track.peakMax.assign ((size_t) numBins, 0.0f);

        if (length <= 0)
            return;

        for (int bin = 0; bin < numBins; ++bin)
        {
            const auto start = (int) ((juce::int64) bin * length / numBins);
            const auto end = juce::jmax (start + 1, (int) ((juce::int64) (bin + 1) * length / numBins));

            auto low = 0.0f;
            auto high = 0.0f;

            for (int channel = 0; channel < track.audio.getNumChannels(); ++channel)
            {
                const auto range = juce::FloatVectorOperations::findMinAndMax (track.audio.getReadPointer (channel, start),
                                                                              juce::jmin (end, length) - start);
                low = juce::jmin (low, range.getStart());
                high = juce::jmax (high, range.getEnd());
            }

            track.peakMin[(size_t) bin] = low;
            track.peakMax[(size_t) bin] = high;
        }
    }

    /** Resamples in place to the target rate, keeping the stereo layout. */
    void resample (juce::AudioBuffer<float>& buffer, double fromRate, double toRate)
    {
        const auto ratio = fromRate / toRate;
        const auto inputLength = buffer.getNumSamples();
        const auto outputLength = (int) std::ceil ((double) inputLength / ratio);

        if (outputLength <= 0)
        {
            buffer.setSize (buffer.getNumChannels(), 0);
            return;
        }

        juce::AudioBuffer<float> resampled (buffer.getNumChannels(), outputLength);
        juce::LagrangeInterpolator interpolator;

        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        {
            interpolator.reset();
            interpolator.process (ratio,
                                  buffer.getReadPointer (channel),
                                  resampled.getWritePointer (channel),
                                  outputLength,
                                  inputLength,
                                  0);
        }

        buffer = std::move (resampled);
    }

    /** Lower is better: AIFF, then OGG, then WAV, then anything else. */
    int extensionPreference (const juce::File& file)
    {
        if (file.hasFileExtension ("aif;aiff"))
            return 0;

        if (file.hasFileExtension ("ogg"))
            return 1;

        if (file.hasFileExtension ("wav"))
            return 2;

        return 3;
    }

    /** Keep one file per basename, preferring AIFF over OGG over WAV. */
    void deduplicateByBasename (juce::Array<juce::File>& files)
    {
        juce::Array<juce::File> unique;

        for (const auto& file : files)
        {
            const auto basename = file.getFileNameWithoutExtension();
            auto existingIndex = -1;

            for (int i = 0; i < unique.size(); ++i)
            {
                if (unique[i].getFileNameWithoutExtension().equalsIgnoreCase (basename))
                {
                    existingIndex = i;
                    break;
                }
            }

            if (existingIndex < 0)
            {
                unique.add (file);
                continue;
            }

            if (extensionPreference (file) < extensionPreference (unique.getReference (existingIndex)))
                unique.set (existingIndex, file);
        }

        files = std::move (unique);
    }
}

//==============================================================================
DirectoryLoader::DirectoryLoader (const juce::File& directoryToLoad,
                                  double targetSampleRate,
                                  juce::AudioFormatManager& formatManager)
    : juce::ThreadWithProgressWindow ("Loading " + directoryToLoad.getFileName(), true, true),
      directory (directoryToLoad),
      sampleRate (targetSampleRate),
      formats (formatManager)
{
    setStatusMessage ("Reading audio files...");
}

bool DirectoryLoader::isOpenableDirectory (const juce::File& directory,
                                           juce::AudioFormatManager& formatManager)
{
    if (! directory.isDirectory())
        return false;

    // Logic projects load AIFF and MP3 from Media/Audio Files (see findAudioFiles), so
    // require at least one of those; plain folders accept any readable audio format.
    const auto isLogic = isLogicxPackage (directory);
    const auto audioDirectory = resolveAudioDirectory (directory);

    if (! audioDirectory.isDirectory())
        return false;

    const juce::String wildcard = isLogic ? juce::String ("*.aif;*.aiff;*.mp3")
                                          : formatManager.getWildcardForAllFormats();

    for (const auto& entry : juce::RangedDirectoryIterator (audioDirectory, false, wildcard, juce::File::findFiles))
        if (! entry.isHidden())
            return true;

    return false;
}

bool DirectoryLoader::isLogicxPackage (const juce::File& directory)
{
    return directory.getFileName().endsWithIgnoreCase (".logicx");
}

juce::File DirectoryLoader::resolveAudioDirectory (const juce::File& directory)
{
    if (isLogicxPackage (directory))
        return directory.getChildFile ("Media").getChildFile ("Audio Files");

    return directory;
}

juce::Array<juce::File> DirectoryLoader::findAudioFiles (const juce::File& directory,
                                                         juce::AudioFormatManager& formatManager)
{
    const auto audioDirectory = resolveAudioDirectory (directory);
    juce::Array<juce::File> files;

    if (! audioDirectory.isDirectory())
        return files;

    if (isLogicxPackage (directory))
    {
        // Logic bounce/region audio lives here as AIFF or MP3; skip WAV companions.
        for (const auto& file : audioDirectory.findChildFiles (juce::File::findFiles, false, "*"))
            if (file.hasFileExtension ("aif;aiff;mp3"))
                files.add (file);
    }
    else
    {
        files = audioDirectory.findChildFiles (juce::File::findFiles, false, formatManager.getWildcardForAllFormats());
    }

    deduplicateByBasename (files);

    struct ByName
    {
        static int compareElements (const juce::File& a, const juce::File& b)
        {
            return a.getFileName().compareNatural (b.getFileName());
        }
    };

    ByName comparator;
    files.sort (comparator);

    // If the shortest filename's basename prefixes every other name, that file is
    // the full-track bounce and should be skipped (e.g. "Song.aiff" vs "Song#1.aiff").
    if (files.size() >= 2)
    {
        auto shortestIndex = 0;

        for (int i = 1; i < files.size(); ++i)
            if (files[i].getFileName().length() < files[shortestIndex].getFileName().length())
                shortestIndex = i;

        const auto basename = files[shortestIndex].getFileNameWithoutExtension();
        auto allSharePrefix = basename.isNotEmpty();

        for (int i = 0; i < files.size() && allSharePrefix; ++i)
        {
            if (i == shortestIndex)
                continue;

            if (! files[i].getFileName().startsWith (basename))
                allSharePrefix = false;
        }

        if (allSharePrefix)
            files.remove (shortestIndex);
    }

    return files;
}

void DirectoryLoader::run()
{
    const auto files = findAudioFiles (directory, formats);

    for (int i = 0; i < files.size(); ++i)
    {
        if (threadShouldExit())
            return;

        setProgress ((double) i / (double) files.size());
        setStatusMessage (files[i].getFileName());

        juce::String error;

        if (auto track = loadFile (files[i], error))
            loadedTracks.push_back (std::move (track));
        else if (error.isNotEmpty())
            errors.add (error);
    }

    // Logic projects often name stems "<song>_<part>.<ext>". When every loaded
    // file shares that prefix and extension, show only the part after the prefix.
    if (isLogicxPackage (directory) && loadedTracks.size() > 1)
    {
        const auto prefixOf = [] (const juce::String& fileName)
        {
            const auto stem = fileName.upToLastOccurrenceOf (".", false, false);
            const auto underscore = stem.lastIndexOfChar ('_');
            return underscore >= 0 ? stem.substring (0, underscore + 1) : juce::String();
        };

        const auto suffixOf = [] (const juce::String& fileName)
        {
            const auto dot = fileName.lastIndexOfChar ('.');
            return dot >= 0 ? fileName.substring (dot) : juce::String();
        };

        const auto prefix = prefixOf (loadedTracks.front()->name);
        const auto suffix = suffixOf (loadedTracks.front()->name);
        auto allMatch = prefix.isNotEmpty() && suffix.isNotEmpty();

        for (const auto& track : loadedTracks)
        {
            if (! allMatch)
                break;

            const auto remaining = track->name.substring (prefix.length(),
                                                          track->name.length() - suffix.length());

            if (! prefixOf (track->name).equalsIgnoreCase (prefix)
                || ! suffixOf (track->name).equalsIgnoreCase (suffix)
                || remaining.isEmpty())
                allMatch = false;
        }

        if (allMatch)
            for (auto& track : loadedTracks)
                track->displayName = track->name.substring (prefix.length(),
                                                            track->name.length() - suffix.length());
    }

    setProgress (1.0);
}

std::unique_ptr<MixerTrack> DirectoryLoader::loadFile (const juce::File& file, juce::String& error)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    if (reader == nullptr)
    {
        error = file.getFileName() + ": unsupported or unreadable";
        return {};
    }

    if (reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
    {
        error = file.getFileName() + ": no audio";
        return {};
    }

    const auto lengthAtTargetRate = (juce::int64) std::ceil ((double) reader->lengthInSamples
                                                             * sampleRate / reader->sampleRate);

    if (totalSamplesLoaded + lengthAtTargetRate > maxTotalSamples)
    {
        error = file.getFileName() + ": skipped, folder exceeds the memory limit";
        return {};
    }

    if (reader->lengthInSamples > std::numeric_limits<int>::max())
    {
        error = file.getFileName() + ": too long";
        return {};
    }

    auto track = std::make_unique<MixerTrack>();
    track->file = file;
    track->name = file.getFileName();
    track->displayName = track->name;
    track->fileSampleRate = reader->sampleRate;
    track->fileLengthSamples = reader->lengthInSamples;

    track->audio.setSize (numChannelsPerTrack, (int) reader->lengthInSamples);
    reader->read (&track->audio, 0, (int) reader->lengthInSamples, 0, true, true);

    // A mono file read as stereo leaves the right channel empty.
    if (reader->numChannels == 1)
        track->audio.copyFrom (1, 0, track->audio, 0, 0, track->audio.getNumSamples());

    if (! juce::exactlyEqual (reader->sampleRate, sampleRate))
        resample (track->audio, reader->sampleRate, sampleRate);

    buildPeaks (*track);
    totalSamplesLoaded += track->audio.getNumSamples();

    return track;
}
