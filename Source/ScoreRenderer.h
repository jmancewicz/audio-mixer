#pragma once

#include <vector>

#include <juce_graphics/juce_graphics.h>

/** One engraved page and the measure boxes on it, in page pixels. */
struct ScorePage
{
    juce::Image image;
    struct MeasureBox
    {
        int index = 0;
        juce::Rectangle<float> bounds;
    };
    std::vector<MeasureBox> measures;
};

/**
    Engraves one MusicXML part with Verovio and returns page images plus the
    box of each measure, in score order.
*/
class ScoreRenderer
{
public:
    ScoreRenderer();
    ~ScoreRenderer();

    bool isReady() const noexcept { return ready; }

    /** Verovio scale. SVG pixels are pageWidth * scale / 100. */
    static constexpr int notationScale = 60;

    /** pageWidth is in Verovio units. Returns an empty list if engraving fails. */
    std::vector<ScorePage> render (const juce::String& musicXml, int pageWidth);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    bool ready = false;
};
