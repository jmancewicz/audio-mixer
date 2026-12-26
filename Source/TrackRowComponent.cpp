#include "TrackRowComponent.h"

TrackRowComponent::TrackRowComponent (MixerTrack& trackToControl, juce::int64 timelineLength)
    : track (trackToControl)
{
    nameLabel.setText (track.displayName.isNotEmpty() ? track.displayName : track.name,
                       juce::dontSendNotification);
    nameLabel.setJustificationType (juce::Justification::centredLeft);
    nameLabel.setColour (juce::Label::textColourId, juce::Colours::white);
    nameLabel.setTooltip (track.file.getFullPathName());
    addAndMakeVisible (nameLabel);

    muteButton.setClickingTogglesState (true);
    muteButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffc0392b));
    muteButton.setTooltip ("Mute");
    muteButton.addListener (this);
    addAndMakeVisible (muteButton);

    soloButton.setClickingTogglesState (true);
    soloButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xfff1c40f));
    soloButton.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
    soloButton.setTooltip ("Solo");
    soloButton.addListener (this);
    addAndMakeVisible (soloButton);

    volumeSlider.setRange (0.0, 1.0, 0.001);
    volumeSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    volumeSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 20);
    volumeSlider.setNumDecimalPlacesToDisplay (2);
    volumeSlider.setTooltip ("Volume");
    volumeSlider.addListener (this);
    addAndMakeVisible (volumeSlider);

    waveform.setTrack (&track, timelineLength);
    addAndMakeVisible (waveform);

    refreshControlsFromTrack();
}

TrackRowComponent::~TrackRowComponent()
{
    volumeSlider.removeListener (this);
    muteButton.removeListener (this);
    soloButton.removeListener (this);
}

void TrackRowComponent::refreshControlsFromTrack()
{
    muteButton.setToggleState (track.mute.load(), juce::dontSendNotification);
    soloButton.setToggleState (track.solo.load(), juce::dontSendNotification);
    volumeSlider.setValue ((double) track.volume.load(), juce::dontSendNotification);
}

void TrackRowComponent::updateAudibility (bool anySoloed)
{
    const auto audible = ! track.mute.load() && (! anySoloed || track.solo.load());
    waveform.setDimmed (! audible);
}

void TrackRowComponent::resized()
{
    auto bounds = getLocalBounds().reduced (6, 4);

    auto controls = bounds.removeFromLeft (280);
    nameLabel.setBounds (controls.removeFromTop (20));

    auto buttons = controls.removeFromTop (28);
    muteButton.setBounds (buttons.removeFromLeft (32).reduced (1));
    buttons.removeFromLeft (4);
    soloButton.setBounds (buttons.removeFromLeft (32).reduced (1));
    buttons.removeFromLeft (8);
    volumeSlider.setBounds (buttons);

    bounds.removeFromLeft (8);
    waveform.setBounds (bounds);
}

void TrackRowComponent::sliderValueChanged (juce::Slider* slider)
{
    if (slider != &volumeSlider)
        return;

    // A typed value arrives without a drag, so it is its own undo step.
    const auto typed = ! volumeEditOpen;

    if (typed && onEditStart != nullptr)
        onEditStart();

    track.volume.store ((float) volumeSlider.getValue());

    if (onSettingsChanged != nullptr)
        onSettingsChanged();

    if (typed && onEditEnd != nullptr)
        onEditEnd ("Volume");
}

void TrackRowComponent::sliderDragStarted (juce::Slider* slider)
{
    if (slider != &volumeSlider)
        return;

    volumeEditOpen = true;

    if (onEditStart != nullptr)
        onEditStart();
}

void TrackRowComponent::sliderDragEnded (juce::Slider* slider)
{
    if (slider != &volumeSlider || ! volumeEditOpen)
        return;

    volumeEditOpen = false;

    if (onEditEnd != nullptr)
        onEditEnd ("Volume");
}

void TrackRowComponent::buttonClicked (juce::Button* button)
{
    if (button != &muteButton && button != &soloButton)
        return;

    if (onEditStart != nullptr)
        onEditStart();

    if (button == &muteButton)
        track.mute.store (muteButton.getToggleState());
    else
        track.solo.store (soloButton.getToggleState());

    if (onSettingsChanged != nullptr)
        onSettingsChanged();

    if (onEditEnd != nullptr)
        onEditEnd (button == &muteButton ? "Mute" : "Solo");
}
