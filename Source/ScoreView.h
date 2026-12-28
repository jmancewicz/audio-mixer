#pragma once

#include "ScoreDocument.h"
#include "ScoreRenderer.h"

#include <map>
#include <optional>

#include <juce_gui_basics/juce_gui_basics.h>

enum class ScoreMeasureAction
{
    seek,
    loop,
    extendLoop
};

/**
    Shows one MusicXML part under the waveforms. The measure that matches the
    playhead is highlighted and kept in view.
*/
/** Draws the engraved pages and the highlight for the current measure. */
class ScorePagesComponent final : public juce::Component
{
public:
    void setPages (const std::vector<ScorePage>* pagesToShow);
    void setHighlightedMeasure (int measureIndex);

    /** The part of each engraved measure inside the loop, as fractions of its width. */
    using LoopCoverage = std::map<int, juce::Range<float>>;
    void setLoopCoverage (LoopCoverage coverage);
    juce::Rectangle<int> boundsOfMeasure (int measureIndex) const;
    int measureAt (juce::Point<float> position) const;

    std::function<void (ScoreMeasureAction, int)> onMeasureClicked;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    const std::vector<ScorePage>* pages = nullptr;
    int highlightedMeasure = -1;
    int clickedMeasure = -1;
    LoopCoverage loopCoverage;
};

class ScoreView final : public juce::Component
{
public:
    ScoreView();

    /** Loads the first usable score in the folder. Returns false when none is found. */
    bool loadFromDirectory (const juce::File& directory);
    void clearScore();
    bool hasScore() const noexcept { return document.isLoaded(); }

    void setAlignmentMeasure (int measureIndex);
    void setAlignmentMeasureNumber (const juce::String& number);
    int getAlignmentMeasure() const noexcept { return alignmentMeasure; }
    juce::String getAlignmentMeasureNumber() const;
    juce::String getSelectedPartId() const { return selectedPartId; }
    void setSelectedPartId (const juce::String& partId);

    /** sampleRate converts the playhead into score time. alignment is the play-start sample. */
    void setPlayhead (juce::int64 sample, juce::int64 alignmentSample, double sampleRate);

    /** Highlights the measures inside this audio loop. An empty range clears it. */
    void setLoop (juce::Range<juce::int64> loop);

    /** Audio samples covered by a measure. A repeated measure resolves to the
        performance nearest the given sample range. */
    std::optional<juce::Range<juce::int64>> samplesOfMeasure (int measureIndex,
                                                             juce::Range<juce::int64> near) const;

    /** Audio samples covered by the measure playing at this sample. */
    std::optional<juce::Range<juce::int64>> samplesOfMeasureAt (juce::int64 sample) const;

    std::function<void()> onSettingsChanged;
    std::function<void (ScoreMeasureAction, int)> onMeasureClicked;

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    void rebuildPartList();
    void rebuildMeasureList();
    void renderSelectedPart();
    void followMeasure (int measureIndex);
    void updateLoopCoverage();
    int shownMeasure (int measureIndex) const;
    juce::int64 sampleAt (double scoreSeconds) const;

    ScoreDocument document;
    ScoreRenderer renderer;
    juce::Array<juce::File> scoreFiles;

    juce::ComboBox fileBox;
    juce::ComboBox partBox;
    juce::ComboBox measureBox;
    juce::Label partLabel { {}, "Part" };
    juce::Label measureLabel { {}, "Align measure" };
    juce::Label statusLabel;

    juce::Viewport viewport;
    ScorePagesComponent pageList;

    std::vector<ScorePage> pages;
    juce::String selectedPartId;
    int alignmentMeasure = 0;
    int highlightedMeasure = -1;
    int pageWidth = 1600;
    juce::int64 lastSample = 0;
    juce::int64 lastAlignmentSample = 0;
    double lastSampleRate = 0.0;
    bool havePlayhead = false;
    juce::Range<juce::int64> loopRange;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScoreView)
};
