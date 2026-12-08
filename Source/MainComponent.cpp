#include "MainComponent.h"

#include <cmath>

namespace
{
    const char* lastDirectoryKey = "lastDirectory";
    const char* recentDirectoriesKey = "recentDirectories";
    constexpr int transportBarHeight = 56;
    constexpr int trackRowHeight = 110;
    constexpr int uiTimerHz = 30;
}

MainComponent::MainComponent()
{
    formatManager.registerBasicFormats();

    recentDirectories.setMaxNumberOfItems (8);
    recentDirectories.restoreFromString (AppSettings::getProperties().getValue (recentDirectoriesKey));

    directoryLabel.setText ("No directory loaded", juce::dontSendNotification);
    directoryLabel.setJustificationType (juce::Justification::centredLeft);
    directoryLabel.setColour (juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible (directoryLabel);

    playButton.onClick = [this]
    {
        mixer.togglePlayPause();
        refreshTransportUI();
    };
    addAndMakeVisible (playButton);

    speedLabel.setJustificationType (juce::Justification::centredRight);
    speedLabel.setColour (juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible (speedLabel);

    speedSlider.setRange (0.1, 1.0, 0.01);
    speedSlider.setValue (1.0, juce::dontSendNotification);
    speedSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    speedSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 20);
    speedSlider.textFromValueFunction = [] (double value)
    {
        return juce::String ((int) std::lround (value * 100.0)) + "%";
    };
    speedSlider.valueFromTextFunction = [] (const juce::String& text)
    {
        return juce::jlimit (0.1, 1.0, text.getDoubleValue() / 100.0);
    };
    speedSlider.setTooltip ("Playback speed");
    speedSlider.addListener (this);
    addAndMakeVisible (speedSlider);

    statusLabel.setJustificationType (juce::Justification::centredRight);
    statusLabel.setColour (juce::Label::textColourId, juce::Colour (0xffaaaaaa));
    addAndMakeVisible (statusLabel);

    trackViewport.setViewedComponent (&trackList, false);
    trackViewport.setScrollBarsShown (true, false);
    addAndMakeVisible (trackViewport);

    setWantsKeyboardFocus (true);
    addKeyListener (this);

    setSize (1100, 700);

    juce::String error;
    deviceManager.initialiseWithDefaultDevices (0, 2);
    deviceManager.addAudioCallback (&mixer);

    mixer.onSampleRateMismatch = [this]
    {
        statusLabel.setText ("Device sample rate changed — reload the directory to stay in sync",
                             juce::dontSendNotification);
    };

    startTimerHz (uiTimerHz);
    restoreLastDirectory();
}

MainComponent::~MainComponent()
{
    stopTimer();
    saveConfig();
    AppSettings::saveIfNeeded();

    deviceManager.removeAudioCallback (&mixer);
    speedSlider.removeListener (this);
    removeKeyListener (this);

   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (nullptr);
   #endif
}

//==============================================================================
void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1b1e24));

    g.setColour (juce::Colour (0xff252930));
    g.fillRect (0, 0, getWidth(), transportBarHeight);
}

void MainComponent::resized()
{
    auto bounds = getLocalBounds();
    auto transport = bounds.removeFromTop (transportBarHeight).reduced (10, 10);

    playButton.setBounds (transport.removeFromLeft (80));
    transport.removeFromLeft (12);

    speedLabel.setBounds (transport.removeFromLeft (48));
    speedSlider.setBounds (transport.removeFromLeft (180));
    transport.removeFromLeft (12);

    statusLabel.setBounds (transport.removeFromRight (220));
    transport.removeFromRight (8);
    directoryLabel.setBounds (transport);

    trackViewport.setBounds (bounds);

    const auto contentWidth = juce::jmax (trackViewport.getWidth() - trackViewport.getScrollBarThickness(), 200);
    trackList.setSize (contentWidth, juce::jmax (bounds.getHeight(), (int) rows.size() * trackRowHeight));

    auto listBounds = trackList.getLocalBounds();

    for (auto& row : rows)
        row->setBounds (listBounds.removeFromTop (trackRowHeight));
}

//==============================================================================
juce::StringArray MainComponent::getMenuBarNames()
{
    return { "File", "View" };
}

juce::PopupMenu MainComponent::getMenuForIndex (int topLevelMenuIndex, const juce::String&)
{
    juce::PopupMenu menu;

    if (topLevelMenuIndex == 0)
    {
        menu.addItem (openDirectoryCmd, "Open Directory...");
        menu.addSeparator();

        juce::PopupMenu recentMenu;
        const auto count = recentDirectories.createPopupMenuItems (recentMenu,
                                                                   recentDirectoryBase,
                                                                   true,
                                                                   true);

        if (count > 0)
        {
            recentMenu.addSeparator();
            recentMenu.addItem (clearRecentDirectoriesCmd, "Clear Recent");
            menu.addSubMenu ("Open Recent", recentMenu);
        }
        else
        {
            menu.addItem (-1, "Open Recent", false);
        }

        menu.addSeparator();
        menu.addItem (exportMixCmd, "Export Mix...", currentDirectory.isDirectory() && mixer.getNumTracks() > 0);
    }
    else if (topLevelMenuIndex == 1)
    {
        menu.addItem (toggleFullscreenCmd, "Full Screen", true, fullscreen);
    }

    return menu;
}

void MainComponent::menuItemSelected (int menuItemID, int)
{
    if (menuItemID == openDirectoryCmd)
    {
        openDirectoryChooser();
    }
    else if (menuItemID == exportMixCmd)
    {
        exportMixFile();
    }
    else if (menuItemID == clearRecentDirectoriesCmd)
    {
        recentDirectories.clear();
        AppSettings::getProperties().setValue (recentDirectoriesKey, recentDirectories.toString());
        AppSettings::saveIfNeeded();
        menuItemsChanged();
    }
    else if (menuItemID == toggleFullscreenCmd)
    {
        toggleFullscreen();
    }
    else if (menuItemID >= recentDirectoryBase && menuItemID <= recentDirectoryEnd)
    {
        const auto index = menuItemID - recentDirectoryBase;
        const auto file = recentDirectories.getFile (index);

        if (file.isDirectory())
            loadDirectory (file);
    }
}

//==============================================================================
void MainComponent::timerCallback()
{
    refreshPlayheadDisplay();
    refreshTransportUI();

    if (configDirty && --configSaveCountdown <= 0)
    {
        configDirty = false;
        saveConfig();
    }
}

void MainComponent::sliderValueChanged (juce::Slider* slider)
{
    if (slider == &speedSlider)
    {
        mixer.setSpeed (speedSlider.getValue());
        scheduleConfigSave();
    }
}

bool MainComponent::keyPressed (const juce::KeyPress& key, juce::Component*)
{
    if (key == juce::KeyPress::spaceKey)
    {
        mixer.togglePlayPause();
        refreshTransportUI();
        return true;
    }

    if (key.getTextCharacter() == 'c' || key.getTextCharacter() == 'C')
    {
        clearInOutPoints();
        return true;
    }

    if (key.getTextCharacter() == 'f' || key.getTextCharacter() == 'F')
    {
        toggleFullscreen();
        return true;
    }

    const auto isLeft = key.isKeyCode (juce::KeyPress::leftKey);
    const auto isRight = key.isKeyCode (juce::KeyPress::rightKey);

    if (isLeft || isRight)
    {
        const auto step = loopNudgeStepSamples() * (isRight ? 1 : -1);
        const auto mods = key.getModifiers();

        // Option/Alt arrows nudge the in point; Ctrl/Cmd arrows nudge the out point.
        // Leave plain arrows alone so focused sliders keep their normal behavior.
        if (mods.isCommandDown() || mods.isCtrlDown())
        {
            nudgeLoopOutPoint (step);
            return true;
        }

        if (mods.isAltDown())
        {
            nudgeLoopInPoint (step);
            return true;
        }
    }

    return false;
}

//==============================================================================
void MainComponent::openDirectoryChooser()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Select an audio directory",
                                                       currentDirectory.isDirectory() ? currentDirectory
                                                                                      : juce::File::getSpecialLocation (juce::File::userHomeDirectory));

    constexpr auto flags = juce::FileBrowserComponent::openMode
                         | juce::FileBrowserComponent::canSelectDirectories;

    fileChooser->launchAsync (flags, [this] (const juce::FileChooser& chooser)
    {
        const auto result = chooser.getResult();

        if (result.isDirectory())
            loadDirectory (result);
    });
}

void MainComponent::loadDirectory (const juce::File& directory)
{
    if (! directory.isDirectory())
        return;

    mixer.stop();
    saveConfig();

    const auto sampleRate = [&]
    {
        if (auto* device = deviceManager.getCurrentAudioDevice())
            return device->getCurrentSampleRate();

        return 48000.0;
    }();

    activeLoader = std::make_unique<DirectoryLoader> (directory, sampleRate, formatManager);

    // Keep ownership while the modal thread runs, then finish on this thread.
    auto* loader = activeLoader.get();

    if (! loader->runThread())
    {
        activeLoader.reset();
        statusLabel.setText ("Load cancelled", juce::dontSendNotification);
        return;
    }

    currentDirectory = directory;
    finishLoading (std::move (activeLoader));
}

void MainComponent::finishLoading (std::unique_ptr<DirectoryLoader> loader)
{
    if (loader == nullptr)
        return;

    for (const auto& error : loader->getErrors())
        DBG (error);

    auto tracks = loader->takeTracks();
    const auto sampleRate = [&]
    {
        if (auto* device = deviceManager.getCurrentAudioDevice())
            return device->getCurrentSampleRate();

        return 48000.0;
    }();

    if (tracks.empty())
    {
        mixer.clearTracks();
        resetTimelineView();
        rebuildTrackUI();
        directoryLabel.setText (currentDirectory.getFullPathName(), juce::dontSendNotification);
        statusLabel.setText ("No audio files found", juce::dontSendNotification);
        return;
    }

    mixer.setTracks (std::move (tracks), sampleRate);

    const auto config = MixerConfig::load (currentDirectory);
    applyConfigToTracks (config);
    mixer.setSpeed (config.playbackSpeed);
    speedSlider.setValue (config.playbackSpeed, juce::dontSendNotification);

    const auto total = mixer.getTotalLengthSamples();
    resetTimelineView();

    if (config.viewLength > 0 && total > 0)
    {
        viewLength = juce::jlimit<juce::int64> (minimumVisibleSamples(), total, config.viewLength);
        viewStart = juce::jlimit<juce::int64> (0, total - viewLength, config.viewStart);
    }

    if (config.loopStart >= 0 && config.loopEnd > config.loopStart)
        mixer.setRange (config.loopStart, config.loopEnd);
    else
        mixer.clearRange();

    rebuildTrackUI();
    rememberDirectory (currentDirectory);

    directoryLabel.setText (currentDirectory.getFullPathName(), juce::dontSendNotification);
    statusLabel.setText (juce::String (mixer.getNumTracks()) + " tracks", juce::dontSendNotification);
    refreshTransportUI();
    grabKeyboardFocus();
}

void MainComponent::rebuildTrackUI()
{
    rows.clear();
    trackList.removeAllChildren();

    const auto timeline = mixer.getTotalLengthSamples();
    const auto numTracks = mixer.getNumTracks();

    for (int i = 0; i < numTracks; ++i)
    {
        auto* track = mixer.getTrack (i);

        if (track == nullptr)
            continue;

        auto row = std::make_unique<TrackRowComponent> (*track, timeline);

        row->onSettingsChanged = [this]
        {
            updateAudibility();
            scheduleConfigSave();
        };

        row->getWaveform().onSeek = [this] (juce::int64 sample)
        {
            seekAll (sample);
        };

        row->getWaveform().onLoopToPlayhead = [this] (juce::int64 sample)
        {
            setLoopFromPlayhead (sample);
        };

        row->getWaveform().onRangeDragged = [this] (juce::int64 start, juce::int64 end)
        {
            setRangeFromWaveform (start, end);
        };

        row->getWaveform().onZoom = [this] (juce::int64 anchor, double factor)
        {
            zoomTimeline (anchor, factor);
        };

        row->getWaveform().onPan = [this] (juce::int64 delta)
        {
            panTimeline (delta);
        };

        row->getWaveform().setViewRange (viewStart, viewLength);

        trackList.addAndMakeVisible (*row);
        rows.push_back (std::move (row));
    }

    updateAudibility();
    resized();
    refreshPlayheadDisplay();
}

void MainComponent::applyConfigToTracks (const MixerConfig& config)
{
    const auto numTracks = mixer.getNumTracks();

    for (int i = 0; i < numTracks; ++i)
    {
        if (auto* track = mixer.getTrack (i))
        {
            const auto it = config.tracks.find (track->name);

            if (it != config.tracks.end())
            {
                track->volume.store (it->second.volume);
                track->mute.store (it->second.mute);
                track->solo.store (it->second.solo);
            }
        }
    }
}

void MainComponent::saveConfig()
{
    if (! currentDirectory.isDirectory())
        return;

    MixerConfig config;
    config.playbackSpeed = mixer.getSpeed();
    config.viewStart = viewStart;
    config.viewLength = viewLength;

    if (mixer.hasRange())
    {
        config.loopStart = mixer.getRangeStart();
        config.loopEnd = mixer.getRangeEnd();
    }
    else
    {
        config.loopStart = -1;
        config.loopEnd = -1;
    }

    const auto numTracks = mixer.getNumTracks();

    for (int i = 0; i < numTracks; ++i)
    {
        if (auto* track = mixer.getTrack (i))
        {
            TrackSettings settings;
            settings.volume = track->volume.load();
            settings.mute = track->mute.load();
            settings.solo = track->solo.load();
            config.tracks[track->name] = settings;
        }
    }

    config.save (currentDirectory);
}

void MainComponent::scheduleConfigSave()
{
    configDirty = true;
    configSaveCountdown = uiTimerHz / 2; // ~0.5 s debounce
}

void MainComponent::updateAudibility()
{
    auto anySoloed = false;

    for (auto& row : rows)
    {
        if (row->getTrack().solo.load())
        {
            anySoloed = true;
            break;
        }
    }

    for (auto& row : rows)
        row->updateAudibility (anySoloed);
}

void MainComponent::refreshTransportUI()
{
    playButton.setButtonText (mixer.isPlaying() ? "Pause" : "Play");
}

void MainComponent::refreshPlayheadDisplay()
{
    const auto position = mixer.getPositionSamples();

    if (position == lastDisplayedPlayhead)
        return;

    lastDisplayedPlayhead = position;

    // Follow the playhead smoothly when zoomed in (locked at the 1/4 mark).
    ensurePlayheadVisibleInView (position);

    for (auto& row : rows)
        row->getWaveform().setPlayheadSample (position);

    const auto hasSelection = mixer.hasRange();
    const auto start = mixer.getRangeStart();
    const auto end = mixer.getRangeEnd();

    for (auto& row : rows)
        row->getWaveform().setSelection (hasSelection, start, end);
}

void MainComponent::clearInOutPoints()
{
    mixer.clearRange();

    for (auto& row : rows)
        row->getWaveform().setSelection (false, 0, 0);

    scheduleConfigSave();
}

void MainComponent::toggleFullscreen()
{
    if (auto* window = findParentComponentOfClass<juce::DocumentWindow>())
    {
        fullscreen = ! fullscreen;

        if (fullscreen)
            juce::Desktop::getInstance().setKioskModeComponent (window);
        else
            juce::Desktop::getInstance().setKioskModeComponent (nullptr);

        menuItemsChanged();
        grabKeyboardFocus();
    }
}

void MainComponent::exportMixFile()
{
    if (mixer.getNumTracks() <= 0 || ! currentDirectory.isDirectory())
        return;

    const auto start = mixer.getRangeStart();
    const auto end = mixer.getRangeEnd();
    const auto length = end - start;

    if (length <= 0)
        return;

    fileChooser = std::make_unique<juce::FileChooser> ("Export mix",
                                                       currentDirectory.getChildFile ("mix.wav"),
                                                       "*.wav");

    constexpr auto flags = juce::FileBrowserComponent::saveMode
                         | juce::FileBrowserComponent::canSelectFiles
                         | juce::FileBrowserComponent::warnAboutOverwriting;

    fileChooser->launchAsync (flags, [this, start, length] (const juce::FileChooser& chooser)
    {
        auto file = chooser.getResult();

        if (file == juce::File())
            return;

        if (! file.hasFileExtension (".wav"))
            file = file.withFileExtension (".wav");

        const auto wasPlaying = mixer.isPlaying();
        mixer.stop();

        juce::AudioBuffer<float> mix (2, (int) length);
        mixer.renderRangeOffline (mix, start, length);

        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream (file.createOutputStream());

        if (stream == nullptr)
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                    "Export failed",
                                                    "Could not write " + file.getFullPathName());
            return;
        }

        const auto sampleRate = mixer.getProjectSampleRate() > 0.0 ? mixer.getProjectSampleRate()
                                                                   : 48000.0;

        const auto options = juce::AudioFormatWriterOptions()
                                 .withSampleRate (sampleRate)
                                 .withNumChannels (mix.getNumChannels())
                                 .withBitsPerSample (24);

        auto writer = wav.createWriterFor (stream, options);

        if (writer == nullptr)
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                    "Export failed",
                                                    "Could not create WAV writer");
            return;
        }

        writer->writeFromAudioSampleBuffer (mix, 0, mix.getNumSamples());
        writer.reset();

        statusLabel.setText ("Exported " + file.getFileName(), juce::dontSendNotification);

        if (wasPlaying)
            mixer.start();
    });
}

void MainComponent::rememberDirectory (const juce::File& directory)
{
    recentDirectories.addFile (directory);
    AppSettings::getProperties().setValue (recentDirectoriesKey, recentDirectories.toString());
    AppSettings::getProperties().setValue (lastDirectoryKey, directory.getFullPathName());
    AppSettings::saveIfNeeded();
    menuItemsChanged();
}

void MainComponent::restoreLastDirectory()
{
    const auto path = AppSettings::getProperties().getValue (lastDirectoryKey);
    const juce::File directory (path);

    if (directory.isDirectory())
        loadDirectory (directory);
}

void MainComponent::seekAll (juce::int64 sample)
{
    mixer.setPositionSamples (sample);
    lastDisplayedPlayhead = -1;
    refreshPlayheadDisplay();
}

void MainComponent::setRangeFromWaveform (juce::int64 start, juce::int64 end)
{
    mixer.setRange (start, end);

    const auto hasSelection = mixer.hasRange();
    const auto rangeStartSample = mixer.getRangeStart();
    const auto rangeEndSample = mixer.getRangeEnd();

    for (auto& row : rows)
        row->getWaveform().setSelection (hasSelection, rangeStartSample, rangeEndSample);

    lastDisplayedPlayhead = -1;
    refreshPlayheadDisplay();
    scheduleConfigSave();
}

void MainComponent::setLoopFromPlayhead (juce::int64 sample)
{
    setRangeFromWaveform (mixer.getPositionSamples(), sample);
}

juce::int64 MainComponent::loopNudgeStepSamples() const
{
    // One pixel in the current zoom, or 1 ms if the waveform width isn't ready.
    if (! rows.empty())
    {
        const auto width = rows.front()->getWaveform().getWidth();

        if (width > 0 && viewLength > 0)
            return juce::jmax<juce::int64> (1, viewLength / width);
    }

    const auto rate = mixer.getProjectSampleRate() > 0.0 ? mixer.getProjectSampleRate() : 48000.0;
    return juce::jmax<juce::int64> (1, (juce::int64) std::llround (rate * 0.001));
}

void MainComponent::nudgeLoopInPoint (juce::int64 deltaSamples)
{
    if (! mixer.hasRange())
        return;

    const auto outPoint = mixer.getRangeEnd();
    const auto nudgedIn = juce::jlimit<juce::int64> (0, outPoint - 2, mixer.getRangeStart() + deltaSamples);
    setRangeFromWaveform (nudgedIn, outPoint);
}

void MainComponent::nudgeLoopOutPoint (juce::int64 deltaSamples)
{
    if (! mixer.hasRange())
        return;

    const auto inPoint = mixer.getRangeStart();
    const auto total = mixer.getTotalLengthSamples();
    const auto nudgedOut = juce::jlimit<juce::int64> (inPoint + 2, total, mixer.getRangeEnd() + deltaSamples);
    setRangeFromWaveform (inPoint, nudgedOut);
}

void MainComponent::resetTimelineView()
{
    viewStart = 0;
    viewLength = juce::jmax<juce::int64> (1, mixer.getTotalLengthSamples());
}

void MainComponent::applyTimelineViewToRows()
{
    for (auto& row : rows)
        row->getWaveform().setViewRange (viewStart, viewLength);
}

juce::int64 MainComponent::minimumVisibleSamples() const
{
    const auto rate = mixer.getProjectSampleRate() > 0.0 ? mixer.getProjectSampleRate() : 48000.0;
    return juce::jmax<juce::int64> (64, (juce::int64) std::llround (rate * 0.05));
}

void MainComponent::zoomTimeline (juce::int64 anchorSample, double factor)
{
    const auto total = mixer.getTotalLengthSamples();

    if (total <= 0 || factor <= 0.0)
        return;

    const auto oldLength = (double) juce::jmax<juce::int64> (1, viewLength);
    const auto proportion = juce::jlimit (0.0, 1.0, (double) (anchorSample - viewStart) / oldLength);

    auto newLength = oldLength / factor;
    newLength = juce::jlimit ((double) minimumVisibleSamples(), (double) total, newLength);

    auto newStart = (double) anchorSample - proportion * newLength;
    newStart = juce::jlimit (0.0, (double) total - newLength, newStart);

    viewStart = (juce::int64) std::llround (newStart);
    viewLength = (juce::int64) std::llround (newLength);
    applyTimelineViewToRows();
    scheduleConfigSave();
}

void MainComponent::panTimeline (juce::int64 deltaSamples)
{
    const auto total = mixer.getTotalLengthSamples();

    if (total <= 0 || viewLength >= total)
        return;

    viewStart = juce::jlimit<juce::int64> (0, total - viewLength, viewStart + deltaSamples);
    applyTimelineViewToRows();
    scheduleConfigSave();
}

void MainComponent::ensurePlayheadVisibleInView (juce::int64 playheadSample)
{
    const auto total = mixer.getTotalLengthSamples();

    if (total <= 0 || viewLength >= total)
        return;

    // Keep the playhead locked at the 1/4 mark while there is room to scroll.
    // At the start it travels from the left until that mark; at the end the view
    // pins and the playhead continues toward the right edge.
    const auto maxStart = total - viewLength;
    const auto targetStart = juce::jlimit<juce::int64> (0, maxStart, playheadSample - viewLength / 4);

    if (targetStart == viewStart)
        return;

    viewStart = targetStart;
    applyTimelineViewToRows();
}
