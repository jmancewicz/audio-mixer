#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

/** Scrollable reference of every key, mouse and trackpad interaction. */
class HelpContent final : public juce::Component
{
public:
    HelpContent()
    {
        addSection ("Keyboard",
                    { { "Space", "Play / pause." },
                      { ",", "Go to the play-start marker. If audio is already playing and the count-in is on, "
                                  "the count-in plays with the track audio underneath, and the marker is reached "
                                  "when the count finishes." },
                      { "C", "Clear the loop in/out points." },
                      { "T", "Swap solo and mute: soloed tracks become muted and muted tracks become soloed. "
                             "Tracks with neither are left alone. Flip between hearing only one instrument and "
                             "hearing everything except it." },
                      { "F", "Toggle full screen." },
                      { "Delete", "Delete the selected volume key." },
                      { "Cmd + Z", "Undo the last mix edit: mute, solo, volume, volume keys, loop, "
                                   "play-start marker, speed, normalize, master gain or count-in. A drag or slider move is one step. "
                                   "While a number box is focused, this undoes the text being typed." },
                      { "Cmd + Shift + Z", "Redo. Cmd + Y also redoes." },
                      { "Option + Left / Right", "Nudge the loop in point earlier / later." },
                      { "Cmd or Ctrl + Left / Right", "Nudge the loop out point earlier / later." } },
                    "Nudges move by one pixel at the current zoom level, so zooming in gives finer control. "
                    "Plain arrow keys are left to a focused slider or number box.");

        addSection ("Mouse and trackpad (on any waveform)",
                    { { "Click", "Move the playhead to that point on all tracks." },
                      { "Drag", "Set the loop region from where you pressed to where you release." },
                      { "Shift + click", "Set the play-start marker (green line) at that point." },
                      { "Shift + drag", "Move the play-start marker as you drag." },
                      { "Ctrl + click", "Add a volume key to that track. The top of the waveform is full volume and "
                                        "the bottom is silence, in steps of 5%. Volume changes linearly between keys "
                                        "and holds the first / last key's level before / after them. The key level "
                                        "is multiplied by the track's volume box. Saved with the folder." },
                      { "Click a volume key", "Select it (orange). Press Delete to remove it." },
                      { "Drag a volume key", "Move it in time and level, between its neighbours." },
                      { "Two-finger scroll up / down", "Zoom the timeline in / out around the pointer." },
                      { "Two-finger scroll left / right", "Pan the timeline." },
                      { "Pinch", "Zoom in / out around the pointer." } });

        addSection ("Controls",
                    { { "|< button", "Go to the play-start marker (same as comma)." },
                      { "Normalize", "When checked, scales every track, muted or not, so the loudest sample "
                                     "reaches full scale. Unchecking restores the previous levels. Saved with the folder." },
                      { "Gain", "Master gain from 0.00 to 2.00, applied after track volume and normalize. "
                                "Double-click the knob to reset it to 1.00. Saved with the folder." },
                      { "Play / Pause button", "Same as Space." },
                      { "M / S buttons", "Mute / solo a track." },
                      { "Volume box", "Track volume. Type a value or drag." },
                      { "Count-in checkbox", "Turns the count-in (sound and LED) on or off. While it is off the LED, "
                                             "Count and Tempo are greyed out. Saved with the folder." },
                      { "Count", "Count-in beats, 0 to 32." },
                      { "Tempo", "Count-in tempo in beats per minute, 1 to 720." },
                      { "Speed", "Playback speed, 10% to 100% in steps of 5%, pitch preserved." },
                      { "Score", "Shown when the folder has a MusicXML file. Part chooses the instrument. "
                                 "Align measure is the measure that starts at the play-start marker. "
                                 "The current measure is highlighted and kept in view, following repeats and numbered endings. "
                                 "Click a measure to move the playhead there, double-click one to loop it, "
                                 "and shift-click another to extend the loop through it. "
                                 "Measures inside the loop are highlighted in the waveform's loop color. "
                                 "Drag the bar above the score to change how much of the window it uses." } });

        addSection ("Menus",
                    { { "File", "Open Directory..., Open Recent, Browse Roots, Root Folders..., Export... "
                                "(writes the current mix from start to end as a WAV file. With loop in and out "
                                "points it exports that range. Otherwise it starts at the play-start marker and "
                                "includes the count-in when that is on)." },
                      { "Edit", "Undo and Redo." },
                      { "View", "Full Screen." },
                      { "Audio", "Choose the output device. System Default follows whatever macOS is using." },
                      { "Help", "Shows this window." } });

        addSection ("Root folders and Browse Roots",
                    {                       { "File > Root Folders...", "Add the parent folders that hold your audio projects. Add... opens a "
                                                  "folder browser (directories only, several at once). Remove (or the "
                                                  "Delete key), Move Up and Move Down edit the list. Roots that no "
                                                  "longer exist show in red. Depth is how many folder levels below each "
                                                  "root to search (default 2, maximum 4; 0 is the root itself). "
                                                  "Changes are saved immediately." },
                      { "File > Browse Roots", "One submenu per saved root. The menu follows the folders underneath, so "
                                               "artists open into albums and albums into projects. A folder that can be "
                                               "opened and also holds more folders starts with Open this folder. "
                                               "The list is rebuilt each time the menu opens." },
                      { "Regular folders", "Listed if they hold at least one readable audio file." },
                      { "Logic Pro projects", "Listed without the .logicx suffix, and only if Media/Audio Files "
                                              "contains at least one AIFF (.aif or .aiff) or MP3. Projects without one are "
                                              "left out. Choosing one opens the full project. Each project shows, "
                                              "in parentheses, how many audio files would be loaded, leaving out "
                                              "files that loading skips." },
                      { "File > Open Directory...", "Starts in your first saved root when no folder is open." } },
                    "Folders with nothing eligible underneath are left out. Hidden folders are skipped, "
                    "and each root lists at most 300 entries.");

        addSection ("Count-in and the play-start marker",
                    {},
                    "The count-in plays only when playback begins with the playhead on the play-start marker, "
                    "or when you press comma during playback. The track plays during the count-in, starting "
                    "early enough that the marker lands on the beat after the last count, so a pickup before "
                    "the first beat is heard. The count-in stays before the marker. If it begins before the "
                    "start of the audio, that part is silent until the audio is reached. "
                    "Starting from anywhere else just plays. "
                    "When the song reaches the end and no loop is set, it restarts from the play-start marker, "
                    "including the count-in. With a loop set, playback loops as usual. "
                    "On startup the playhead is placed at the loop in point if a loop was saved, otherwise at "
                    "the play-start marker. Faded green lines to the left of the marker show the count-in beats.");

        addSection ("Saved settings",
                    {},
                    "Volume, mute, solo, speed, loop, play-start marker, zoom, count-in and tempo are saved in "
                    "audio-mixer.json inside the audio folder. Recent folders, root folders and the preferred output "
                    "device are saved app-wide.");
    }

    /** Lays out for the given width and returns the height needed. */
    int layoutForWidth (int width)
    {
        layoutWidth = width;
        const auto margin = 24;
        const auto keyColumn = juce::jlimit (150, 240, width / 3);
        const auto descWidth = (float) juce::jmax (100, width - 2 * margin - keyColumn);
        auto y = margin;

        for (auto& section : sections)
        {
            section.titleY = y;
            y += 28;

            for (auto& row : section.rows)
            {
                row.key = makeLayout (row.keyText, true, (float) keyColumn - 12.0f);
                row.desc = makeLayout (row.descText, false, descWidth);
                row.y = y;
                y += juce::jmax ((int) std::ceil (row.key.getHeight()), (int) std::ceil (row.desc.getHeight())) + 8;
            }

            if (section.noteText.isNotEmpty())
            {
                section.note = makeLayout (section.noteText, false, (float) (width - 2 * margin));
                section.noteY = y;
                y += (int) std::ceil (section.note.getHeight()) + 8;
            }

            y += 14;
        }

        return y + margin - 14;
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff1b1e24));

        const auto margin = 24;
        const auto keyColumn = juce::jlimit (150, 240, layoutWidth / 3);

        for (auto& section : sections)
        {
            g.setColour (juce::Colour (0xff6dbbe8));
            g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
            g.drawText (section.title, margin, section.titleY, layoutWidth - 2 * margin, 22,
                        juce::Justification::centredLeft);

            g.setColour (juce::Colour (0xff3a3f48));
            g.fillRect (margin, section.titleY + 24, layoutWidth - 2 * margin, 1);

            for (auto& row : section.rows)
            {
                row.key.draw (g, juce::Rectangle<float> ((float) margin, (float) row.y,
                                                         (float) keyColumn - 12.0f, row.key.getHeight()));
                row.desc.draw (g, juce::Rectangle<float> ((float) (margin + keyColumn), (float) row.y,
                                                          (float) (layoutWidth - 2 * margin - keyColumn),
                                                          row.desc.getHeight()));
            }

            if (section.noteText.isNotEmpty())
                section.note.draw (g, juce::Rectangle<float> ((float) margin, (float) section.noteY,
                                                              (float) (layoutWidth - 2 * margin),
                                                              section.note.getHeight()));
        }
    }

private:
    struct Row
    {
        juce::String keyText, descText;
        juce::TextLayout key, desc;
        int y = 0;
    };

    struct Section
    {
        juce::String title;
        std::vector<Row> rows;
        juce::String noteText;
        juce::TextLayout note;
        int titleY = 0;
        int noteY = 0;
    };

    struct Entry
    {
        const char* key;
        const char* description;
    };

    void addSection (const juce::String& title, std::initializer_list<Entry> entries,
                     const juce::String& note = {})
    {
        Section section;
        section.title = title;
        section.noteText = note;

        for (const auto& entry : entries)
        {
            Row row;
            row.keyText = entry.key;
            row.descText = entry.description;
            section.rows.push_back (std::move (row));
        }

        sections.push_back (std::move (section));
    }

    static juce::TextLayout makeLayout (const juce::String& text, bool isKey, float width)
    {
        juce::AttributedString s;
        s.setJustification (juce::Justification::topLeft);
        s.append (text,
                  juce::FontOptions (13.5f, isKey ? juce::Font::bold : juce::Font::plain),
                  isKey ? juce::Colours::white : juce::Colour (0xffc8ccd2));

        juce::TextLayout layout;
        layout.createLayout (s, width);
        return layout;
    }

    std::vector<Section> sections;
    int layoutWidth = 600;
};

/** A scrolling container that re-flows the help text to its width. */
class HelpViewport final : public juce::Viewport
{
public:
    HelpViewport()
    {
        setViewedComponent (&content, false);
        setScrollBarsShown (true, false);
    }

    void resized() override
    {
        juce::Viewport::resized();
        const auto width = getMaximumVisibleWidth();
        content.setBounds (0, 0, width, content.layoutForWidth (width));
    }

private:
    HelpContent content;
};

class HelpWindow final : public juce::DocumentWindow
{
public:
    HelpWindow()
        : DocumentWindow ("Audio Mixer Help",
                          juce::Colour (0xff1b1e24),
                          DocumentWindow::closeButton | DocumentWindow::minimiseButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new HelpViewport(), false);
        setResizable (true, false);
        setResizeLimits (420, 300, 1000, 1600);
        centreWithSize (680, 620);
    }

    void closeButtonPressed() override { setVisible (false); }

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HelpWindow)
};
