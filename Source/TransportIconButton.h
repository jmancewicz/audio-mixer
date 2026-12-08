#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** Compact transport control that draws a vector play/pause/go-to-start icon. */
class TransportIconButton final : public juce::Button
{
public:
    enum class Icon
    {
        play,
        pause,
        goToStart
    };

    explicit TransportIconButton (Icon initialIcon)
        : juce::Button ({}),
          icon (initialIcon)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void setIcon (Icon newIcon)
    {
        if (icon == newIcon)
            return;

        icon = newIcon;
        repaint();
    }

    Icon getIcon() const noexcept { return icon; }

    void paintButton (juce::Graphics& g, bool isHighlighted, bool isDown) override
    {
        auto bounds = getLocalBounds().toFloat().reduced (1.0f);
        const auto background = isDown ? juce::Colour (0xff3a414c)
                              : isHighlighted ? juce::Colour (0xff323843)
                                              : juce::Colour (0xff2a3038);

        g.setColour (background);
        g.fillRoundedRectangle (bounds, 6.0f);

        g.setColour (juce::Colour (0xff4a5260));
        g.drawRoundedRectangle (bounds, 6.0f, 1.0f);

        auto iconArea = bounds.reduced (bounds.getWidth() * 0.28f, bounds.getHeight() * 0.28f);
        g.setColour (juce::Colours::white);

        switch (icon)
        {
            case Icon::play:
            {
                juce::Path play;
                play.startNewSubPath (iconArea.getX(), iconArea.getY());
                play.lineTo (iconArea.getRight(), iconArea.getCentreY());
                play.lineTo (iconArea.getX(), iconArea.getBottom());
                play.closeSubPath();
                g.fillPath (play);
                break;
            }

            case Icon::pause:
            {
                const auto gap = iconArea.getWidth() * 0.28f;
                const auto barWidth = (iconArea.getWidth() - gap) * 0.5f;
                g.fillRoundedRectangle (iconArea.getX(), iconArea.getY(), barWidth, iconArea.getHeight(), 1.5f);
                g.fillRoundedRectangle (iconArea.getRight() - barWidth, iconArea.getY(), barWidth, iconArea.getHeight(), 1.5f);
                break;
            }

            case Icon::goToStart:
            {
                const auto barWidth = juce::jmax (2.0f, iconArea.getWidth() * 0.18f);
                g.fillRoundedRectangle (iconArea.getX(), iconArea.getY(), barWidth, iconArea.getHeight(), 1.0f);

                juce::Path triangle;
                triangle.startNewSubPath (iconArea.getRight(), iconArea.getY());
                triangle.lineTo (iconArea.getX() + barWidth + 1.0f, iconArea.getCentreY());
                triangle.lineTo (iconArea.getRight(), iconArea.getBottom());
                triangle.closeSubPath();
                g.fillPath (triangle);
                break;
            }
        }
    }

private:
    Icon icon;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TransportIconButton)
};
