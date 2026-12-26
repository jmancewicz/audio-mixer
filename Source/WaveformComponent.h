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

    /** Visible window on the shared timeline, shared by every waveform. */
    void setViewRange (juce::int64 viewStartSample, juce::int64 viewLengthSamples);

    void setPlayheadSample (juce::int64 samplePosition);
    void setSelection (bool hasSelection, juce::int64 start, juce::int64 end);
    void setPlayStartSample (juce::int64 samplePosition);

    /** Count-in beats drawn to the left of the play-start marker. Tempo is in BPM.
        A beat count of 0 draws nothing. */
    void setBeatGrid (int countInBeats, int tempoBpm, double sampleRate);

    /** Called for a click with no drag (no shift). */
    std::function<void (juce::int64)> onSeek;
    /** Shift-click/drag: set the normal-play start point. */
    std::function<void (juce::int64)> onPlayStartSet;
    /** Called continuously while dragging out a range (no shift). */
    std::function<void (juce::int64, juce::int64)> onRangeDragged;
    /** Pinch/scroll zoom around an anchor sample. Factor > 1 zooms in. */
    std::function<void (juce::int64, double)> onZoom;
    /** Pan the shared view by a signed sample delta. */
    std::function<void (juce::int64)> onPan;
    /** Fired around mouse/gesture edits so playback follow can pause. */
    std::function<void()> onInteractionStart;
    std::function<void()> onInteractionEnd;
    /** A volume key on this track was selected. */
    std::function<void()> onVolumeKeySelected;
    /** The track's volume keys were added, moved or deleted. */
    std::function<void()> onVolumeKeysChanged;
    /** Fired around a volume-key gesture, for undo. */
    std::function<void()> onVolumeKeyEditStart;
    std::function<void()> onVolumeKeyEditEnd;

    bool hasSelectedVolumeKey() const noexcept { return selectedKey >= 0; }
    void clearVolumeKeySelection();
    /** Returns false when no key is selected. */
    bool deleteSelectedVolumeKey();

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float scaleFactor) override;

private:
    juce::int64 xToSample (float x) const;
    float sampleToX (juce::int64 samplePosition) const;
    void renderWaveformImage();
    void zoomByFactor (float x, double factor);

    float volumeToY (float value) const;
    float yToVolume (float y) const;
    int findVolumeKeyAt (juce::Point<float> position) const;
    void selectVolumeKey (int index);
    void moveDraggedVolumeKey (juce::Point<float> position);
    void paintVolumeKeys (juce::Graphics&) const;

    int selectedKey = -1;
    int draggedKey = -1;
    bool draggedKeyMoved = false;

    MixerTrack* track = nullptr;
    juce::int64 timelineLength = 0;
    juce::int64 viewStart = 0;
    juce::int64 viewLength = 1;
    bool dimmed = false;

    juce::Image waveformImage;

    juce::int64 playheadSample = 0;
    float playheadX = 0.0f;

    juce::int64 playStartSample = 0;
    float playStartX = 0.0f;

    int beatCount = 0;
    int beatTempo = 120;
    double beatSampleRate = 48000.0;

    bool selectionActive = false;
    juce::int64 selectionStart = 0, selectionEnd = 0;

    juce::int64 dragAnchorSample = 0;
    float dragAnchorX = 0.0f;
    bool dragIsSelection = false;
    /** Only a click with no modifier keys may seek or set the loop range. */
    bool gestureStartedUnmodified = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaveformComponent)
};
