#pragma once

#include "MixerEngine.h"
#include "WaveformComponent.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** One track: name, mute/solo, volume slider, and a shared-timeline waveform. */
class TrackRowComponent final : public juce::Component,
                                private juce::Slider::Listener,
                                private juce::Button::Listener
{
public:
    TrackRowComponent (MixerTrack& trackToControl, juce::int64 timelineLength);
    ~TrackRowComponent() override;

    MixerTrack& getTrack() noexcept { return track; }
    WaveformComponent& getWaveform() noexcept { return waveform; }

    void refreshControlsFromTrack();
    void updateAudibility (bool anySoloed);

    std::function<void()> onSettingsChanged;
    /** Fired around a mute, solo or volume edit, for undo. */
    std::function<void()> onEditStart;
    std::function<void (const juce::String& name)> onEditEnd;
    bool volumeEditOpen = false;

    void resized() override;

private:
    void sliderValueChanged (juce::Slider*) override;
    void sliderDragStarted (juce::Slider*) override;
    void sliderDragEnded (juce::Slider*) override;
    void buttonClicked (juce::Button*) override;

    MixerTrack& track;

    juce::Label nameLabel;
    juce::TextButton muteButton { "M" };
    juce::TextButton soloButton { "S" };
    juce::Slider volumeSlider;
    WaveformComponent waveform;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackRowComponent)
};
