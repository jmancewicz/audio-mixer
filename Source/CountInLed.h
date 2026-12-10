#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** Simple LED that flashes briefly for each count-in beat. */
class CountInLed final : public juce::Component,
                         private juce::Timer
{
public:
    CountInLed() = default;

    void flash()
    {
        lit = true;
        startTimer (90);
        repaint();
    }

    void clear()
    {
        stopTimer();
        lit = false;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat().reduced (1.5f);
        g.setColour (lit ? juce::Colour (0xffff3b3b) : juce::Colour (0xff2e333b));
        g.fillEllipse (bounds);
        g.setColour (juce::Colour (0xff101318));
        g.drawEllipse (bounds, 1.2f);

        if (lit)
        {
            g.setColour (juce::Colour (0x66ffffff));
            g.fillEllipse (bounds.reduced (bounds.getWidth() * 0.28f));
        }
    }

private:
    void timerCallback() override
    {
        lit = false;
        stopTimer();
        repaint();
    }

    bool lit = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CountInLed)
};
