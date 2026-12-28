#pragma once

#include <vector>

#include <juce_core/juce_core.h>

/** One instrument part in a MusicXML score. */
struct ScorePart
{
    juce::String id;
    juce::String name;
};

/** One written measure. startSeconds is the first time it is played. */
struct ScoreMeasure
{
    juce::String number;
    double startSeconds = 0.0;
    double durationSeconds = 0.0;
};

/**
    A MusicXML score found beside the audio. Timing uses the tempi written in
    the file, so the measure under the playhead can be computed from the audio
    position. Repeats and numbered endings are played out in performance order.
*/
class ScoreDocument
{
public:
    /** Score files in the opened folder. Logic projects are also searched in the folder that contains the package. */
    static juce::Array<juce::File> findScores (const juce::File& directory);

    bool load (const juce::File& file);
    void clear();

    bool isLoaded() const noexcept { return loaded; }
    const juce::File& getFile() const noexcept { return sourceFile; }
    const std::vector<ScorePart>& getParts() const noexcept { return parts; }
    const std::vector<ScoreMeasure>& getMeasures() const noexcept { return measures; }

    /** MusicXML containing only this part, for the engraver. The part name is
        omitted so Verovio does not label the staff. Drum grace notes are drawn
        as flams and ruffs. Empty if the part is unknown. */
    juce::String musicXmlForPart (const juce::String& partId) const;

    /** Measure index at a score time, or -1 when the time is outside the score. */
    int measureIndexAt (double secondsFromScoreStart) const;

    /** Seconds from the start of the score to the first time a measure is played. */
    double secondsAtMeasure (int index) const;

    struct PlaybackStep
    {
        int measure = 0;
        double startSeconds = 0.0;
        double endSeconds = 0.0;
    };

    /** Every measure in the order it is performed, with repeats played out. */
    const std::vector<PlaybackStep>& getPlayback() const noexcept { return playback; }

private:
    bool parsePartwise (juce::XmlElement& score);
    void rebuildTiming (juce::XmlElement& score, juce::XmlElement& part);

    juce::File sourceFile;
    std::unique_ptr<juce::XmlElement> document;
    std::vector<ScorePart> parts;
    std::vector<ScoreMeasure> measures;
    std::vector<PlaybackStep> playback;
    bool loaded = false;
};
