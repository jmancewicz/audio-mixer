#pragma once

#include "CountInLed.h"

#include <juce_gui_basics/juce_gui_basics.h>

/**
    The count-in controls grouped in one box: an enable checkbox, the beat LED,
    the number of beats and the tempo. Unchecking the box greys out the rest.
*/
class CountInPanel final : public juce::Component
{
public:
    static constexpr int preferredWidth = 400;

    juce::ToggleButton enableToggle { "Count-in" };
    CountInLed led;
    juce::Label countLabel { {}, "Count" };
    juce::Slider countSlider;
    juce::Label tempoLabel { {}, "Tempo" };
    juce::Slider tempoSlider;

    /** Called after the user ticks or unticks the checkbox. */
    std::function<void()> onEnabledChanged;

    CountInPanel()
    {
        enableToggle.setColour (juce::ToggleButton::textColourId, juce::Colours::white);
        enableToggle.setTooltip ("Play a count-in before playback starts from the play-start marker");
        enableToggle.setWantsKeyboardFocus (false);
        enableToggle.setMouseClickGrabsKeyboardFocus (false);
        enableToggle.onClick = [this]
        {
            applyEnabledAppearance();

            if (onEnabledChanged != nullptr)
                onEnabledChanged();
        };
        addAndMakeVisible (enableToggle);

        addAndMakeVisible (led);

        for (auto* label : { &countLabel, &tempoLabel })
        {
            label->setJustificationType (juce::Justification::centredRight);
            label->setColour (juce::Label::textColourId, juce::Colours::white);
            addAndMakeVisible (label);
        }

        countSlider.setRange (0.0, 32.0, 1.0);
        countSlider.setValue (0.0, juce::dontSendNotification);
        countSlider.setSliderStyle (juce::Slider::IncDecButtons);
        countSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 36, 20);
        countSlider.setTooltip ("Count-in beats");
        addAndMakeVisible (countSlider);

        tempoSlider.setRange (1.0, 720.0, 1.0);
        tempoSlider.setValue (120.0, juce::dontSendNotification);
        tempoSlider.setSliderStyle (juce::Slider::IncDecButtons);
        tempoSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 44, 20);
        tempoSlider.setTooltip ("Count-in tempo (BPM)");
        addAndMakeVisible (tempoSlider);

        applyEnabledAppearance();
    }

    bool isCountInEnabled() const { return enableToggle.getToggleState(); }

    void setCountInEnabled (bool shouldBeEnabled)
    {
        enableToggle.setToggleState (shouldBeEnabled, juce::dontSendNotification);
        applyEnabledAppearance();
    }

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (juce::Colour (0xff2b3038));
        g.fillRoundedRectangle (bounds, 6.0f);
        g.setColour (juce::Colour (0xff3a3f48));
        g.drawRoundedRectangle (bounds, 6.0f, 1.0f);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (8, 2);

        enableToggle.setBounds (area.removeFromLeft (84));
        area.removeFromLeft (4);
        led.setBounds (area.removeFromLeft (18).withSizeKeepingCentre (16, 16));
        area.removeFromLeft (8);

        countLabel.setBounds (area.removeFromLeft (44));
        countSlider.setBounds (area.removeFromLeft (78));
        area.removeFromLeft (8);

        tempoLabel.setBounds (area.removeFromLeft (48));
        tempoSlider.setBounds (area.removeFromLeft (90));
    }

private:
    void applyEnabledAppearance()
    {
        const auto on = isCountInEnabled();

        for (juce::Component* c : std::initializer_list<juce::Component*> { &led, &countLabel, &countSlider,
                                                                            &tempoLabel, &tempoSlider })
        {
            c->setEnabled (on);
            c->setAlpha (on ? 1.0f : 0.35f);
        }

        if (! on)
            led.clear();
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CountInPanel)
};
