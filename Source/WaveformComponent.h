#pragma once

#include "MixerEngine.h"

#include <juce_gui_basics/juce_gui_basics.h>

/**
    Draws one track's waveform on the shared timeline, along with the playhead
    and the in/out range. The time axis is the same in every waveform, so a
    given x position means the same moment in every track.
*/
class WaveformComponent final : public juce::Component
{
public:
    WaveformComponent();

    /** The track must outlive this component. */
    void setTrack (MixerTrack* trackToDraw, juce::int64 lengthOfTimeline);
    void setDimmed (bool shouldBeDimmed);

    void setPlayheadSample (juce::int64 samplePosition);
    void setSelection (bool hasSelection, juce::int64 start, juce::int64 end);

    /** Called for a click with no drag. */
    std::function<void (juce::int64)> onSeek;
    /** Called continuously while dragging out a range. */
    std::function<void (juce::int64, juce::int64)> onRangeDragged;

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::int64 xToSample (float x) const;
    float sampleToX (juce::int64 samplePosition) const;
    void renderWaveformImage();

    MixerTrack* track = nullptr;
    juce::int64 timelineLength = 0;
    bool dimmed = false;

    juce::Image waveformImage;

    juce::int64 playheadSample = 0;
    float playheadX = 0.0f;

    bool selectionActive = false;
    juce::int64 selectionStart = 0, selectionEnd = 0;

    juce::int64 dragAnchorSample = 0;
    float dragAnchorX = 0.0f;
    bool dragIsSelection = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaveformComponent)
};
