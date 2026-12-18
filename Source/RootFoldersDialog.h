#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

/**
    Editor for the list of root directories that contain audio folders.
    Browse (directories only), add several, remove, and reorder.
*/
class RootFoldersComponent final : public juce::Component,
                                   private juce::ListBoxModel
{
public:
    /** Called after every change with the new ordered list. */
    std::function<void (const juce::StringArray&)> onChanged;
    /** Called when the search depth changes. 0 means the root itself only. */
    std::function<void (int)> onDepthChanged;

    RootFoldersComponent (const juce::StringArray& initialPaths, int initialDepth)
        : paths (initialPaths)
    {
        introLabel.setText ("Root folders that contain your audio directories. "
                            "Add as many as you like; use Up and Down to reorder. "
                            "Depth is how many folder levels below each root to search.",
                            juce::dontSendNotification);
        introLabel.setColour (juce::Label::textColourId, juce::Colour (0xffc8ccd2));
        introLabel.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (introLabel);

        list.setModel (this);
        list.setRowHeight (26);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff23272e));
        list.setColour (juce::ListBox::outlineColourId, juce::Colour (0xff3a3f48));
        list.setOutlineThickness (1);
        addAndMakeVisible (list);

        addButton.onClick = [this] { browseForFolder(); };
        removeButton.onClick = [this] { removeSelected(); };
        upButton.onClick = [this] { moveSelected (-1); };
        downButton.onClick = [this] { moveSelected (1); };
        doneButton.onClick = [this]
        {
            if (auto* dialog = findParentComponentOfClass<juce::DialogWindow>())
                dialog->exitModalState (0);
        };

        for (auto* b : { &addButton, &removeButton, &upButton, &downButton, &doneButton })
            addAndMakeVisible (b);

        depthLabel.setText ("Depth", juce::dontSendNotification);
        depthLabel.setColour (juce::Label::textColourId, juce::Colours::white);
        depthLabel.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (depthLabel);

        depthSlider.setRange (0.0, 4.0, 1.0);
        depthSlider.setValue ((double) juce::jlimit (0, 4, initialDepth), juce::dontSendNotification);
        depthSlider.setSliderStyle (juce::Slider::IncDecButtons);
        depthSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 36, 22);
        depthSlider.setTooltip ("Folder levels below each root (0 = the root folder only)");
        depthSlider.onValueChange = [this]
        {
            if (onDepthChanged != nullptr)
                onDepthChanged ((int) std::lround (depthSlider.getValue()));
        };
        addAndMakeVisible (depthSlider);

        setSize (560, 400);
        updateButtons();
    }

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff1b1e24)); }

    void resized() override
    {
        auto area = getLocalBounds().reduced (16);
        introLabel.setBounds (area.removeFromTop (52));
        area.removeFromTop (6);

        auto depthRow = area.removeFromTop (26);
        depthLabel.setBounds (depthRow.removeFromLeft (52));
        depthSlider.setBounds (depthRow.removeFromLeft (110));
        area.removeFromTop (8);

        auto bottom = area.removeFromBottom (30);
        area.removeFromBottom (10);

        doneButton.setBounds (bottom.removeFromRight (90));

        auto side = area.removeFromRight (110);
        area.removeFromRight (10);
        list.setBounds (area);

        for (auto* b : { &addButton, &removeButton, &upButton, &downButton })
        {
            b->setBounds (side.removeFromTop (28));
            side.removeFromTop (8);
        }
    }

private:
    int getNumRows() override { return paths.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        if (! juce::isPositiveAndBelow (row, paths.size()))
            return;

        if (selected)
            g.fillAll (juce::Colour (0xff2f5d86));

        const auto exists = juce::File (paths[row]).isDirectory();
        g.setColour (exists ? juce::Colours::white : juce::Colour (0xffe07a6e));
        g.setFont (juce::FontOptions (13.5f));
        g.drawText (paths[row] + (exists ? "" : "   (not found)"), 8, 0, width - 16, height,
                    juce::Justification::centredLeft, true);
    }

    void selectedRowsChanged (int) override { updateButtons(); }
    void deleteKeyPressed (int) override { removeSelected(); }

    void browseForFolder()
    {
        const auto last = paths.isEmpty() ? juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                                          : juce::File (paths[paths.size() - 1]);

        chooser = std::make_unique<juce::FileChooser> ("Choose a root folder", last, "*");

        // Directories only; allow picking several at once where the OS supports it.
        constexpr auto flags = juce::FileBrowserComponent::openMode
                             | juce::FileBrowserComponent::canSelectDirectories
                             | juce::FileBrowserComponent::canSelectMultipleItems;

        chooser->launchAsync (flags, [safeThis = SafePointer<RootFoldersComponent> (this)]
                                     (const juce::FileChooser& fc)
        {
            if (safeThis == nullptr)
                return;

            auto added = false;

            for (const auto& file : fc.getResults())
            {
                if (file.isDirectory() && ! safeThis->paths.contains (file.getFullPathName()))
                {
                    safeThis->paths.add (file.getFullPathName());
                    added = true;
                }
            }

            if (added)
            {
                safeThis->list.updateContent();
                safeThis->list.selectRow (safeThis->paths.size() - 1);
                safeThis->list.repaint();
                safeThis->notifyChanged();
            }
        });
    }

    void removeSelected()
    {
        const auto row = list.getSelectedRow();

        if (! juce::isPositiveAndBelow (row, paths.size()))
            return;

        paths.remove (row);
        list.updateContent();
        list.selectRow (juce::jmin (row, paths.size() - 1));
        list.repaint();
        updateButtons();
        notifyChanged();
    }

    void moveSelected (int delta)
    {
        const auto row = list.getSelectedRow();
        const auto target = row + delta;

        if (! juce::isPositiveAndBelow (row, paths.size()) || ! juce::isPositiveAndBelow (target, paths.size()))
            return;

        paths.move (row, target);
        list.selectRow (target);
        list.repaint();
        updateButtons();
        notifyChanged();
    }

    void updateButtons()
    {
        const auto row = list.getSelectedRow();
        const auto hasSelection = juce::isPositiveAndBelow (row, paths.size());

        removeButton.setEnabled (hasSelection);
        upButton.setEnabled (hasSelection && row > 0);
        downButton.setEnabled (hasSelection && row < paths.size() - 1);
    }

    void notifyChanged()
    {
        if (onChanged != nullptr)
            onChanged (paths);
    }

    juce::StringArray paths;
    juce::Label introLabel;
    juce::ListBox list;
    juce::TextButton addButton { "Add..." };
    juce::TextButton removeButton { "Remove" };
    juce::TextButton upButton { "Move Up" };
    juce::TextButton downButton { "Move Down" };
    juce::TextButton doneButton { "Done" };
    juce::Label depthLabel;
    juce::Slider depthSlider;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RootFoldersComponent)
};
