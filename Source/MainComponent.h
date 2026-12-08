#pragma once

#include "AppSettings.h"
#include "DirectoryLoader.h"
#include "MixerConfig.h"
#include "MixerEngine.h"
#include "TrackRowComponent.h"

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_extra/juce_gui_extra.h>

class MainComponent final : public juce::Component,
                            public juce::MenuBarModel,
                            private juce::Timer,
                            private juce::KeyListener,
                            private juce::Slider::Listener
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex (int topLevelMenuIndex, const juce::String& menuName) override;
    void menuItemSelected (int menuItemID, int topLevelMenuIndex) override;

private:
    enum CommandIDs
    {
        openDirectoryCmd = 1,
        exportMixCmd,
        recentDirectoryBase = 100,
        recentDirectoryEnd = 199,
        clearRecentDirectoriesCmd,
        toggleFullscreenCmd = 200
    };

    void timerCallback() override;
    void sliderValueChanged (juce::Slider*) override;
    using Component::keyPressed;
    bool keyPressed (const juce::KeyPress& key, juce::Component* originatingComponent) override;

    void openDirectoryChooser();
    void loadDirectory (const juce::File& directory);
    void finishLoading (std::unique_ptr<DirectoryLoader> loader);
    void rebuildTrackUI();
    void applyConfigToTracks (const MixerConfig& config);
    void saveConfig();
    void scheduleConfigSave();
    void updateAudibility();
    void refreshTransportUI();
    void refreshPlayheadDisplay();
    void clearInOutPoints();
    void toggleFullscreen();
    void exportMixFile();
    void rememberDirectory (const juce::File& directory);
    void restoreLastDirectory();
    void seekAll (juce::int64 sample);
    void setRangeFromWaveform (juce::int64 start, juce::int64 end);
    void setLoopFromPlayhead (juce::int64 sample);
    void nudgeLoopInPoint (juce::int64 deltaSamples);
    void nudgeLoopOutPoint (juce::int64 deltaSamples);
    juce::int64 loopNudgeStepSamples() const;
    void resetTimelineView();
    void applyTimelineViewToRows();
    void zoomTimeline (juce::int64 anchorSample, double factor);
    void panTimeline (juce::int64 deltaSamples);
    void ensurePlayheadVisibleInView (juce::int64 playheadSample);
    juce::int64 minimumVisibleSamples() const;

    juce::AudioDeviceManager deviceManager;
    juce::AudioFormatManager formatManager;
    MixerEngine mixer;

    juce::Label directoryLabel;
    juce::TextButton playButton { "Play" };
    juce::Label speedLabel { {}, "Speed" };
    juce::Slider speedSlider;
    juce::Label statusLabel;

    juce::Viewport trackViewport;
    juce::Component trackList;

    std::vector<std::unique_ptr<TrackRowComponent>> rows;

    juce::File currentDirectory;
    juce::RecentlyOpenedFilesList recentDirectories;
    bool fullscreen = false;

    std::unique_ptr<juce::FileChooser> fileChooser;
    std::unique_ptr<DirectoryLoader> activeLoader;

    juce::int64 lastDisplayedPlayhead = -1;
    bool configDirty = false;
    int configSaveCountdown = 0;

    juce::int64 viewStart = 0;
    juce::int64 viewLength = 1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
