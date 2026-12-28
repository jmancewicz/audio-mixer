#pragma once

#include "ScoreDocument.h"
#include "ScoreRenderer.h"

#include <juce_gui_basics/juce_gui_basics.h>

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
    juce::Rectangle<int> boundsOfMeasure (int measureIndex) const;

    void paint (juce::Graphics&) override;

private:
    const std::vector<ScorePage>* pages = nullptr;
    int highlightedMeasure = -1;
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

    std::function<void()> onSettingsChanged;

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    void rebuildPartList();
    void rebuildMeasureList();
    void renderSelectedPart();
    void followMeasure (int measureIndex);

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

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScoreView)
};
