#pragma once

#include "AppSettings.h"
#include "CountInPanel.h"
#include "DirectoryLoader.h"
#include "HelpWindow.h"
#include "MixerConfig.h"
#include "MixerEngine.h"
#include "RootFoldersDialog.h"
#include "ScoreView.h"
#include "SystemDefaultOutputWatcher.h"
#include "TrackRowComponent.h"
#include "TransportIconButton.h"

#include <map>
#include <optional>

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_gui_extra/juce_gui_extra.h>

class MainComponent final : public juce::Component,
                            public juce::MenuBarModel,
                            private juce::Timer,
                            private juce::KeyListener,
                            private juce::Slider::Listener,
                            private juce::ChangeListener
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex (int topLevelMenuIndex, const juce::String& menuName) override;
    void menuItemSelected (int menuItemID, int topLevelMenuIndex) override;

    /** Everything an undo step restores. View, playhead and transport are left out. */
    struct MixSnapshot
    {
        struct TrackState
        {
            float volume = 1.0f;
            bool mute = false;
            bool solo = false;
            VolumeKeys volumeKeys;
        };

        double speed = 1.0;
        bool countInEnabled = false;
        int countIn = 0;
        int tempo = 120;
        juce::int64 loopStart = -1;
        juce::int64 loopEnd = -1;
        juce::int64 playStart = 0;
        bool normalize = false;
        double masterGain = 1.0;
        std::map<juce::String, TrackState> tracks;
    };

    void applyMix (const MixSnapshot&);

private:
    enum CommandIDs
    {
        openDirectoryCmd = 1,
        exportMixCmd,
        rootFoldersCmd,
        clearRecentDirectoriesCmd,
        recentDirectoryBase = 100,
        recentDirectoryEnd = 199,
        rootEntryBase = 1000,
        rootEntryEnd = 1999,
        toggleFullscreenCmd = 200,
        outputDeviceSystemDefaultCmd = 300,
        outputDeviceBase = 301,
        outputDeviceEnd = 399,
        showHelpCmd = 400,
        undoCmd = 500,
        redoCmd
    };

    void timerCallback() override;
    void sliderValueChanged (juce::Slider*) override;
    void sliderDragStarted (juce::Slider*) override;
    void sliderDragEnded (juce::Slider*) override;
    using Component::keyPressed;
    bool keyPressed (const juce::KeyPress& key, juce::Component* originatingComponent) override;
    void changeListenerCallback (juce::ChangeBroadcaster* source) override;

    void openDirectoryChooser();
    void loadDirectory (const juce::File& directory);
    void finishLoading (std::unique_ptr<DirectoryLoader> loader);
    void rebuildTrackUI();
    void applyConfigToTracks (const MixerConfig& config);
    void resetPlaybackSettingsToDefaults();
    void saveConfig();
    void scheduleConfigSave();
    void beginMixEdit();
    void endMixEdit (const juce::String& name);
    void performUndo();
    void performRedo();
    void clearUndoHistory();
    void updateAudibility();
    void swapSoloAndMute();
    /** Deselects volume keys in every waveform except `keep` (may be null). */
    void clearVolumeKeySelections (WaveformComponent* keep);
    void refreshTransportUI();
    void refreshPlayheadDisplay (bool allowPlaybackFollow = true);
    void clearInOutPoints();
    void toggleFullscreen();
    void setFullscreenEnabled (bool shouldBeFullscreen);
    void exportMixFile();
    void showHelp();
    void showRootFoldersDialog();
    juce::PopupMenu buildBrowseRootsMenu();
    bool addBrowseRootItems (juce::PopupMenu& menu, const juce::File& folder, int depth, int maxDepth, int& entryCount);
    juce::File defaultChooserLocation() const;
    void rememberDirectory (const juce::File& directory);
    void restoreLastDirectory();
    void seekAll (juce::int64 sample);
    void setRangeFromWaveform (juce::int64 start, juce::int64 end);
    void setPlayStartFromWaveform (juce::int64 sample);
    void applyPlayStartToRows();
    void applyBeatGridToRows();
    bool isPlayheadAtPlayStart() const;
    void seekToInitialPlayhead();
    void syncCountInSettingsToEngine();
    int effectiveCountInBeats() const;
    void nudgeLoopInPoint (juce::int64 deltaSamples);
    void nudgeLoopOutPoint (juce::int64 deltaSamples);
    juce::int64 loopNudgeStepSamples() const;
    void resetTimelineView();
    void applyTimelineViewToRows();
    void zoomTimeline (juce::int64 anchorSample, double factor);
    void panTimeline (juce::int64 deltaSamples);
    /** Scrolls so an off-screen sample sits a quarter of the way into the view. */
    void scrollToShowSample (juce::int64 sample);
    void beginPlaybackFollow();
    void endPlaybackFollow();
    void beginWaveformInteraction();
    void endWaveformInteraction();
    void recapturePlaybackFollowAnchor();
    void followPlayheadDuringPlayback (juce::int64 playheadSample);
    void togglePlayback();
    void goToPlaybackStart();
    void loadScoreForCurrentDirectory (const MixerConfig* config);
    void updateScorePlayhead();
    void handleScoreMeasureClick (ScoreMeasureAction action, int measure);
    void measureNormalizeGain();
    void applyNormalize();
    void setNormalizeEnabled (bool shouldNormalize);
    void logNormalizeValues();
    juce::int64 minimumVisibleSamples() const;

    juce::StringArray getOutputDeviceNames() const;
    juce::String getPreferredOutputDeviceName() const;
    void setPreferredOutputDeviceName (const juce::String& deviceName);
    void selectOutputDeviceFromMenu (int menuItemID);
    void scheduleAudioOutputReconcile();
    void reconcileAudioOutputDevice();

    MixSnapshot captureMix() const;

    juce::UndoManager undoManager;
    std::optional<MixSnapshot> mixBeforeEdit;
    bool applyingMix = false;
    bool sliderEditOpen = false;

    juce::AudioDeviceManager deviceManager;
    juce::AudioFormatManager formatManager;
    MixerEngine mixer;

    juce::Label directoryLabel;
    TransportIconButton goToStartButton { TransportIconButton::Icon::goToStart };
    TransportIconButton playButton { TransportIconButton::Icon::play };
    CountInPanel countInPanel;
    juce::Label speedLabel { {}, "Speed" };
    juce::Slider speedSlider;
    juce::ToggleButton normalizeButton { "Normalize" };
    juce::Label masterGainLabel { {}, "Gain" };
    juce::Slider masterGainSlider;
    juce::Label statusLabel;

    /** Gain that brings the loudest sample on any track to full scale. */
    float normalizeGain = 1.0f;
    float normalizeMin = 0.0f;
    float normalizeMax = 0.0f;
    /** Track whose sample is farthest from zero. */
    juce::String normalizeLoudestTrack;

    juce::Viewport trackViewport;
    juce::Component trackList;
    ScoreView scoreView;
    class ScoreSplitBar;
    std::unique_ptr<ScoreSplitBar> scoreSplitBar;
    double scorePaneRatio = 0.5;
    void setScorePaneRatio (double ratio, bool save);

    std::vector<std::unique_ptr<TrackRowComponent>> rows;

    juce::File currentDirectory;
    juce::RecentlyOpenedFilesList recentDirectories;
    bool fullscreen = false;

    std::unique_ptr<juce::FileChooser> fileChooser;
    std::unique_ptr<HelpWindow> helpWindow;
    std::unique_ptr<DirectoryLoader> activeLoader;
    std::unique_ptr<SystemDefaultOutputWatcher> defaultOutputWatcher;

    juce::StringArray outputDeviceMenuNames;
    juce::Array<juce::File> browseRootsMenuEntries;
    bool reconcilingAudioDevice = false;
    bool audioReconcilePending = false;

    juce::int64 lastDisplayedPlayhead = -1;
    bool configDirty = false;
    int configSaveCountdown = 0;

    juce::int64 viewStart = 0;
    juce::int64 viewLength = 1;
    juce::int64 playStartSample = 0;

    bool playbackFollowActive = false;
    bool waveformInteractionActive = false;
    double playbackFollowFraction = 0.25;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
