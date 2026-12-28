#include "MainComponent.h"

#include <cmath>

namespace
{
    const char* lastDirectoryKey = "lastDirectory";
    const char* recentDirectoriesKey = "recentDirectories";
    /** Empty value means follow the OS default output device. */
    const char* outputDeviceNameKey = "outputDeviceName";
    constexpr int transportBarHeight = 68;
    constexpr int trackRowHeight = 110;
    constexpr int uiTimerHz = 30;

    bool sameVolumeKeys (const VolumeKeys& a, const VolumeKeys& b)
    {
        if (a.size() != b.size())
            return false;

        for (size_t i = 0; i < a.size(); ++i)
            if (a[i].sample != b[i].sample || ! juce::exactlyEqual (a[i].value, b[i].value))
                return false;

        return true;
    }

    bool sameMix (const MainComponent::MixSnapshot& a, const MainComponent::MixSnapshot& b)
    {
        if (! juce::exactlyEqual (a.speed, b.speed)
            || a.countInEnabled != b.countInEnabled
            || a.countIn != b.countIn
            || a.tempo != b.tempo
            || a.loopStart != b.loopStart
            || a.loopEnd != b.loopEnd
            || a.playStart != b.playStart
            || a.normalize != b.normalize
            || ! juce::exactlyEqual (a.masterGain, b.masterGain)
            || a.tracks.size() != b.tracks.size())
            return false;

        for (const auto& entry : a.tracks)
        {
            const auto other = b.tracks.find (entry.first);

            if (other == b.tracks.end())
                return false;

            const auto& left = entry.second;
            const auto& right = other->second;

            if (! juce::exactlyEqual (left.volume, right.volume)
                || left.mute != right.mute
                || left.solo != right.solo
                || ! sameVolumeKeys (left.volumeKeys, right.volumeKeys))
                return false;
        }

        return true;
    }

    class MixUndoAction final : public juce::UndoableAction
    {
    public:
        MixUndoAction (MainComponent& ownerToUse,
                       MainComponent::MixSnapshot beforeToUse,
                       MainComponent::MixSnapshot afterToUse)
            : owner (ownerToUse), before (std::move (beforeToUse)), after (std::move (afterToUse))
        {
        }

        bool perform() override
        {
            owner.applyMix (after);
            return true;
        }

        bool undo() override
        {
            owner.applyMix (before);
            return true;
        }

    private:
        MainComponent& owner;
        MainComponent::MixSnapshot before, after;
    };
}

class MainComponent::ScoreSplitBar final : public juce::Component
{
public:
    explicit ScoreSplitBar (MainComponent& ownerToUse)
        : owner (ownerToUse)
    {
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff1b1e24));
        g.setColour (juce::Colour (0xff3a4150));
        g.fillRect (getLocalBounds().reduced (0, 2));

        const auto grip = juce::Rectangle<int> (36, 2).withCentre (getLocalBounds().getCentre());
        g.setColour (juce::Colour (0xff8b93a3));
        g.fillRoundedRectangle (grip.toFloat(), 1.0f);
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        dragStartRatio = owner.scorePaneRatio;
    }

    void mouseDrag (const juce::MouseEvent& event) override
    {
        const auto available = juce::jmax (1, owner.getHeight() - transportBarHeight);
        const auto delta = (double) event.getDistanceFromDragStartY() / (double) available;
        owner.setScorePaneRatio (dragStartRatio - delta, false);
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        owner.scheduleConfigSave();
    }

private:
    MainComponent& owner;
    double dragStartRatio = 0.5;
};

void MainComponent::setScorePaneRatio (double ratio, bool save)
{
    scorePaneRatio = juce::jlimit (0.15, 0.85, ratio);
    resized();

    if (save)
        scheduleConfigSave();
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

    goToStartButton.setTooltip ("Go to play-start marker (,)");
    goToStartButton.onClick = [this] { goToPlaybackStart(); };
    addAndMakeVisible (goToStartButton);

    playButton.setTooltip ("Play");
    playButton.onClick = [this] { togglePlayback(); };
    addAndMakeVisible (playButton);

    countInPanel.countSlider.addListener (this);
    countInPanel.tempoSlider.addListener (this);
    countInPanel.onEnabledChanged = [this]
    {
        beginMixEdit();
        syncCountInSettingsToEngine();
        applyBeatGridToRows();
        scheduleConfigSave();
        endMixEdit ("Count-in");
    };
    addAndMakeVisible (countInPanel);

    speedLabel.setJustificationType (juce::Justification::centredRight);
    speedLabel.setColour (juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible (speedLabel);

    speedSlider.setRange (0.1, 1.0, 0.05);
    speedSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    speedSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 20);
    speedSlider.textFromValueFunction = [] (double value)
    {
        return juce::String ((int) std::lround (value * 100.0)) + "%";
    };
    speedSlider.valueFromTextFunction = [] (const juce::String& text)
    {
        const auto raw = juce::jlimit (0.1, 1.0, text.getDoubleValue() / 100.0);
        return juce::jlimit (0.1, 1.0, std::round (raw / 0.05) * 0.05);
    };
    // Set the value after the formatter so the first paint shows "100%", not "1".
    speedSlider.setValue (1.0, juce::dontSendNotification);
    speedSlider.updateText();
    speedSlider.setTooltip ("Playback speed");
    speedSlider.addListener (this);
    addAndMakeVisible (speedSlider);

    normalizeButton.setColour (juce::ToggleButton::textColourId, juce::Colours::white);
    normalizeButton.setTooltip ("Scale every track so the loudest sample reaches full scale");
    normalizeButton.setWantsKeyboardFocus (false);
    normalizeButton.setMouseClickGrabsKeyboardFocus (false);
    normalizeButton.onClick = [this]
    {
        beginMixEdit();
        measureNormalizeGain();
        applyNormalize();
        logNormalizeValues();
        scheduleConfigSave();
        endMixEdit ("Normalize");
    };
    addAndMakeVisible (normalizeButton);

    masterGainLabel.setJustificationType (juce::Justification::centredRight);
    masterGainLabel.setColour (juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible (masterGainLabel);

    masterGainSlider.setRange (0.0, 2.0, 0.01);
    masterGainSlider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    masterGainSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 20);
    masterGainSlider.setNumDecimalPlacesToDisplay (2);
    masterGainSlider.setDoubleClickReturnValue (true, 1.0);
    masterGainSlider.setValue (1.0, juce::dontSendNotification);
    masterGainSlider.setTooltip ("Master gain, 0.00 to 2.00. Double-click to reset to 1.00.");
    masterGainSlider.addListener (this);
    addAndMakeVisible (masterGainSlider);

    statusLabel.setJustificationType (juce::Justification::centredRight);
    statusLabel.setColour (juce::Label::textColourId, juce::Colour (0xffaaaaaa));
    addAndMakeVisible (statusLabel);

    trackViewport.setViewedComponent (&trackList, false);
    trackViewport.setScrollBarsShown (true, false);
    addAndMakeVisible (trackViewport);

    scoreView.onSettingsChanged = [this]
    {
        updateScorePlayhead();
        scheduleConfigSave();
    };
    scoreView.onMeasureClicked = [this] (ScoreMeasureAction action, int measure)
    {
        handleScoreMeasureClick (action, measure);
    };
    addChildComponent (scoreView);

    scoreSplitBar = std::make_unique<ScoreSplitBar> (*this);
    addChildComponent (*scoreSplitBar);

    setWantsKeyboardFocus (true);
    addKeyListener (this);

    setSize (1100, 700);

    deviceManager.addChangeListener (this);
    deviceManager.initialiseWithDefaultDevices (0, 2);
    deviceManager.addAudioCallback (&mixer);
    reconcileAudioOutputDevice();

    defaultOutputWatcher = std::make_unique<SystemDefaultOutputWatcher> ([this]
    {
        scheduleAudioOutputReconcile();
    });

    mixer.onSampleRateMismatch = [this]
    {
        statusLabel.setText ("Device sample rate changed — reload the directory to stay in sync",
                             juce::dontSendNotification);
    };

    mixer.onCountInBeat = [safeThis = juce::Component::SafePointer<MainComponent> (this)] (int)
    {
        if (safeThis != nullptr)
            safeThis->countInPanel.led.flash();
    };

    syncCountInSettingsToEngine();
    mixer.setPlayStartSample (playStartSample);

    startTimerHz (uiTimerHz);
    restoreLastDirectory();
}

MainComponent::~MainComponent()
{
    stopTimer();
    saveConfig();
    AppSettings::saveIfNeeded();

    mixer.onCountInBeat = nullptr;
    defaultOutputWatcher.reset();
    deviceManager.removeChangeListener (this);
    deviceManager.removeAudioCallback (&mixer);
    countInPanel.countSlider.removeListener (this);
    countInPanel.tempoSlider.removeListener (this);
    speedSlider.removeListener (this);
    masterGainSlider.removeListener (this);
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

    goToStartButton.setBounds (transport.removeFromLeft (36));
    transport.removeFromLeft (6);
    playButton.setBounds (transport.removeFromLeft (36));
    transport.removeFromLeft (10);
    countInPanel.setBounds (transport.removeFromLeft (CountInPanel::preferredWidth));
    transport.removeFromLeft (10);

    speedLabel.setBounds (transport.removeFromLeft (48));
    speedSlider.setBounds (transport.removeFromLeft (160));
    transport.removeFromLeft (12);
    normalizeButton.setBounds (transport.removeFromLeft (108));
    transport.removeFromLeft (8);
    masterGainLabel.setBounds (transport.removeFromLeft (40));
    masterGainSlider.setBounds (transport.removeFromLeft (108));
    transport.removeFromLeft (8);

    statusLabel.setBounds (transport.removeFromRight (180));
    transport.removeFromRight (8);
    directoryLabel.setBounds (transport);

    if (scoreView.isVisible())
    {
        constexpr int splitBarHeight = 8;
        constexpr int minimumPaneHeight = 120;
        const auto available = bounds.getHeight();
        const auto maxScore = juce::jmax (minimumPaneHeight, available - minimumPaneHeight - splitBarHeight);
        const auto scoreHeight = juce::jlimit (minimumPaneHeight, maxScore,
                                               juce::roundToInt ((double) available * scorePaneRatio));

        scoreView.setBounds (bounds.removeFromBottom (scoreHeight));
        scoreSplitBar->setBounds (bounds.removeFromBottom (splitBarHeight));
        scoreSplitBar->setVisible (true);
    }
    else
    {
        scoreSplitBar->setVisible (false);
    }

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
    return { "File", "Edit", "View", "Audio", "Help" };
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

        menu.addSubMenu ("Browse Roots", buildBrowseRootsMenu());
        menu.addItem (rootFoldersCmd, "Root Folders...");
        menu.addSeparator();
        menu.addItem (exportMixCmd, "Export...", currentDirectory.isDirectory() && mixer.getNumTracks() > 0);
    }
    else if (topLevelMenuIndex == 1)
    {
        const auto undoName = undoManager.getUndoDescription();
        const auto redoName = undoManager.getRedoDescription();
        menu.addItem (undoCmd, undoName.isNotEmpty() ? "Undo " + undoName : "Undo", undoManager.canUndo());
        menu.addItem (redoCmd, redoName.isNotEmpty() ? "Redo " + redoName : "Redo", undoManager.canRedo());
    }
    else if (topLevelMenuIndex == 2)
    {
        menu.addItem (toggleFullscreenCmd, "Full Screen", true, fullscreen);
    }
    else if (topLevelMenuIndex == 3)
    {
        const auto preferred = getPreferredOutputDeviceName();
        menu.addItem (outputDeviceSystemDefaultCmd, "System Default", true, preferred.isEmpty());
        menu.addSeparator();

        outputDeviceMenuNames = getOutputDeviceNames();

        for (int i = 0; i < outputDeviceMenuNames.size() && outputDeviceBase + i <= outputDeviceEnd; ++i)
        {
            const auto& name = outputDeviceMenuNames.getReference (i);
            menu.addItem (outputDeviceBase + i,
                          name,
                          true,
                          preferred.isNotEmpty() && preferred == name);
        }
    }
    else if (topLevelMenuIndex == 4)
    {
        menu.addItem (showHelpCmd, "Audio Mixer Help");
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
    else if (menuItemID == rootFoldersCmd)
    {
        showRootFoldersDialog();
    }
    else if (menuItemID == clearRecentDirectoriesCmd)
    {
        recentDirectories.clear();
        AppSettings::getProperties().setValue (recentDirectoriesKey, recentDirectories.toString());
        AppSettings::saveIfNeeded();
        menuItemsChanged();
    }
    else if (menuItemID == undoCmd)
    {
        performUndo();
    }
    else if (menuItemID == redoCmd)
    {
        performRedo();
    }
    else if (menuItemID == toggleFullscreenCmd)
    {
        toggleFullscreen();
    }
    else if (menuItemID == showHelpCmd)
    {
        showHelp();
    }
    else if (menuItemID == outputDeviceSystemDefaultCmd
             || (menuItemID >= outputDeviceBase && menuItemID <= outputDeviceEnd))
    {
        selectOutputDeviceFromMenu (menuItemID);
    }
    else if (menuItemID >= rootEntryBase && menuItemID <= rootEntryEnd)
    {
        const auto index = menuItemID - rootEntryBase;

        if (browseRootsMenuEntries.size() > index)
        {
            const auto folder = browseRootsMenuEntries[index];

            if (folder.isDirectory())
                loadDirectory (folder);
        }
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

    if (audioReconcilePending)
    {
        audioReconcilePending = false;
        reconcileAudioOutputDevice();
    }

    if (configDirty && --configSaveCountdown <= 0)
    {
        configDirty = false;
        saveConfig();
    }
}

void MainComponent::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (source == &deviceManager)
        scheduleAudioOutputReconcile();
}

juce::StringArray MainComponent::getOutputDeviceNames() const
{
    if (auto* type = deviceManager.getCurrentDeviceTypeObject())
    {
        type->scanForDevices();
        return type->getDeviceNames (false);
    }

    return {};
}

juce::String MainComponent::getPreferredOutputDeviceName() const
{
    return AppSettings::getProperties().getValue (outputDeviceNameKey);
}

void MainComponent::setPreferredOutputDeviceName (const juce::String& deviceName)
{
    AppSettings::getProperties().setValue (outputDeviceNameKey, deviceName);
    AppSettings::saveIfNeeded();
    menuItemsChanged();
}

void MainComponent::selectOutputDeviceFromMenu (int menuItemID)
{
    if (menuItemID == outputDeviceSystemDefaultCmd)
    {
        setPreferredOutputDeviceName ({});
        reconcileAudioOutputDevice();
        return;
    }

    const auto index = menuItemID - outputDeviceBase;

    if (! juce::isPositiveAndBelow (index, outputDeviceMenuNames.size()))
        outputDeviceMenuNames = getOutputDeviceNames();

    if (juce::isPositiveAndBelow (index, outputDeviceMenuNames.size()))
    {
        setPreferredOutputDeviceName (outputDeviceMenuNames[index]);
        reconcileAudioOutputDevice();
    }
}

void MainComponent::scheduleAudioOutputReconcile()
{
    audioReconcilePending = true;
}

void MainComponent::reconcileAudioOutputDevice()
{
    if (reconcilingAudioDevice)
        return;

    const juce::ScopedValueSetter<bool> scope (reconcilingAudioDevice, true);

    auto* type = deviceManager.getCurrentDeviceTypeObject();

    if (type == nullptr)
        return;

    type->scanForDevices();
    const auto names = type->getDeviceNames (false);

    if (names.isEmpty())
        return;

    const auto preferred = getPreferredOutputDeviceName();
    juce::String target;

    if (preferred.isNotEmpty() && names.contains (preferred))
    {
        target = preferred;
    }
    else
    {
        const auto defaultIndex = juce::jlimit (0, names.size() - 1, type->getDefaultDeviceIndex (false));
        target = names[defaultIndex];

        // Saved device missing/unavailable: adopt the system default and persist it.
        if (preferred.isNotEmpty() && preferred != target)
            setPreferredOutputDeviceName (target);
    }

    auto* current = deviceManager.getCurrentAudioDevice();
    const auto currentName = current != nullptr ? current->getName() : juce::String();
    const auto deviceHealthy = current != nullptr && current->isOpen() && current->isPlaying();

    if (currentName == target && deviceHealthy)
        return;

    if (currentName == target && ! deviceHealthy)
    {
        deviceManager.closeAudioDevice();
        deviceManager.restartLastAudioDevice();

        current = deviceManager.getCurrentAudioDevice();

        if (current != nullptr && current->isOpen() && current->isPlaying())
        {
            menuItemsChanged();
            return;
        }
    }

    auto setup = deviceManager.getAudioDeviceSetup();
    setup.outputDeviceName = target;
    setup.inputDeviceName.clear();
    setup.useDefaultOutputChannels = true;
    setup.useDefaultInputChannels = true;

    const auto error = deviceManager.setAudioDeviceSetup (setup, true);

    if (error.isNotEmpty())
        statusLabel.setText ("Audio device: " + error, juce::dontSendNotification);

    menuItemsChanged();
}

void MainComponent::sliderValueChanged (juce::Slider* slider)
{
    const auto edited = slider == &speedSlider
                     || slider == &masterGainSlider
                     || slider == &countInPanel.countSlider
                     || slider == &countInPanel.tempoSlider;

    if (! edited)
        return;

    const auto typed = ! sliderEditOpen && ! applyingMix;

    if (typed)
        beginMixEdit();

    if (slider == &speedSlider)
    {
        mixer.setSpeed (speedSlider.getValue());
        scheduleConfigSave();
    }
    else if (slider == &masterGainSlider)
    {
        mixer.setMasterGain ((float) masterGainSlider.getValue());
        scheduleConfigSave();
    }
    else
    {
        syncCountInSettingsToEngine();
        applyBeatGridToRows();
        scheduleConfigSave();
    }

    if (typed)
        endMixEdit (slider == &speedSlider ? "Speed"
                    : slider == &masterGainSlider ? "Master Gain"
                    : slider == &countInPanel.countSlider ? "Count" : "Tempo");
}

void MainComponent::sliderDragStarted (juce::Slider* slider)
{
    if (slider != &speedSlider && slider != &masterGainSlider
        && slider != &countInPanel.countSlider && slider != &countInPanel.tempoSlider)
        return;

    sliderEditOpen = true;
    beginMixEdit();
}

void MainComponent::sliderDragEnded (juce::Slider* slider)
{
    if (! sliderEditOpen)
        return;

    if (slider != &speedSlider && slider != &masterGainSlider
        && slider != &countInPanel.countSlider && slider != &countInPanel.tempoSlider)
        return;

    sliderEditOpen = false;
    endMixEdit (slider == &speedSlider ? "Speed"
                : slider == &masterGainSlider ? "Master Gain"
                : slider == &countInPanel.countSlider ? "Count" : "Tempo");
}

bool MainComponent::keyPressed (const juce::KeyPress& key, juce::Component*)
{
    const auto mods = key.getModifiers();

    if (mods.isCommandDown() && ! mods.isAltDown()
        && (key.getKeyCode() == 'z' || key.getKeyCode() == 'Z'))
    {
        // A focused text box keeps its own typing undo.
        if (dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr)
            return false;

        if (mods.isShiftDown())
            performRedo();
        else
            performUndo();

        return true;
    }

    if (mods.isCommandDown() && (key.getKeyCode() == 'y' || key.getKeyCode() == 'Y'))
    {
        if (dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr)
            return false;

        performRedo();
        return true;
    }

    if (key == juce::KeyPress::spaceKey)
    {
        togglePlayback();
        return true;
    }

    if (key.getTextCharacter() == ',')
    {
        if (dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr)
            return false;

        goToPlaybackStart();
        return true;
    }

    if (key.isKeyCode (juce::KeyPress::backspaceKey) || key.isKeyCode (juce::KeyPress::deleteKey))
    {
        for (auto& row : rows)
        {
            if (! row->getWaveform().hasSelectedVolumeKey())
                continue;

            beginMixEdit();
            const auto deleted = row->getWaveform().deleteSelectedVolumeKey();
            endMixEdit ("Delete Volume Key");
            return deleted;
        }
    }

    if (key.getTextCharacter() == 't' || key.getTextCharacter() == 'T')
    {
        swapSoloAndMute();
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
    // On macOS, .logicx projects are file packages. JUCE only enables packages that
    // match the filter, and canSelectFiles is required to choose them.
    fileChooser = std::make_unique<juce::FileChooser> (
        "Select an audio directory or Logic project",
        currentDirectory.isDirectory() ? currentDirectory : defaultChooserLocation(),
        "*.logicx");

    constexpr auto flags = juce::FileBrowserComponent::openMode
                         | juce::FileBrowserComponent::canSelectDirectories
                         | juce::FileBrowserComponent::canSelectFiles;

    fileChooser->launchAsync (flags, [this] (const juce::FileChooser& chooser)
    {
        const auto result = chooser.getResult();

        if (result.isDirectory() || DirectoryLoader::isLogicxPackage (result))
            loadDirectory (result);
    });
}

void MainComponent::loadDirectory (const juce::File& directory)
{
    if (! directory.isDirectory() && ! DirectoryLoader::isLogicxPackage (directory))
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
        resetPlaybackSettingsToDefaults();
        measureNormalizeGain();
        applyNormalize();
        scoreView.clearScore();
        rebuildTrackUI();
        clearUndoHistory();
        directoryLabel.setText (currentDirectory.getFullPathName(), juce::dontSendNotification);
        statusLabel.setText ("No audio files found", juce::dontSendNotification);
        return;
    }

    mixer.setTracks (std::move (tracks), sampleRate);

    const auto hasConfigFile = MixerConfig::getFileFor (currentDirectory).existsAsFile();
    auto wantFullscreen = false;

    if (hasConfigFile)
    {
        const auto config = MixerConfig::load (currentDirectory);
        applyConfigToTracks (config);
        speedSlider.setValue (config.playbackSpeed, juce::dontSendNotification);
        mixer.setSpeed (speedSlider.getValue());
        countInPanel.setCountInEnabled (config.countInEnabled);
        countInPanel.countSlider.setValue ((double) config.countIn, juce::dontSendNotification);
        countInPanel.tempoSlider.setValue ((double) config.tempo, juce::dontSendNotification);

        const auto total = mixer.getTotalLengthSamples();
        playStartSample = juce::jlimit<juce::int64> (0, juce::jmax<juce::int64> (0, total), config.playStart);
        syncCountInSettingsToEngine();
        mixer.setPlayStartSample (playStartSample);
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

        wantFullscreen = config.fullscreen;
        setNormalizeEnabled (config.normalize);
        masterGainSlider.setValue (config.masterGain, juce::dontSendNotification);
        mixer.setMasterGain ((float) masterGainSlider.getValue());
    }
    else
    {
        // No saved mix for this folder: start from a clean default state.
        resetPlaybackSettingsToDefaults();
    }

    measureNormalizeGain();
    applyNormalize();

    syncCountInSettingsToEngine();
    mixer.setPlayStartSample (playStartSample);

    // After loop/play-start are known: prefer the loop in-point when a range exists.
    seekToInitialPlayhead();

    if (hasConfigFile)
    {
        const auto scoreConfig = MixerConfig::load (currentDirectory);
        scorePaneRatio = scoreConfig.scorePaneRatio;
        loadScoreForCurrentDirectory (&scoreConfig);
    }
    else
    {
        scorePaneRatio = 0.5;
        loadScoreForCurrentDirectory (nullptr);
    }
    rebuildTrackUI();
    clearUndoHistory();
    rememberDirectory (currentDirectory);
    updateScorePlayhead();
    resized();

    directoryLabel.setText (currentDirectory.getFullPathName(), juce::dontSendNotification);
    statusLabel.setText (juce::String (mixer.getNumTracks()) + " tracks", juce::dontSendNotification);
    refreshTransportUI();
    refreshPlayheadDisplay (false);

    // Window parenting may not be ready yet during first load from the constructor.
    juce::MessageManager::callAsync ([safeThis = juce::Component::SafePointer<MainComponent> (this), wantFullscreen]
    {
        if (safeThis == nullptr)
            return;

        safeThis->setFullscreenEnabled (wantFullscreen);

        if (safeThis->isShowing())
            safeThis->grabKeyboardFocus();
    });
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

        row->onEditStart = [this] { beginMixEdit(); };
        row->onEditEnd = [this] (const juce::String& name) { endMixEdit (name); };

        row->getWaveform().onInteractionStart = [this]
        {
            clearVolumeKeySelections (nullptr);
            beginWaveformInteraction();
            beginMixEdit();
        };

        row->getWaveform().onVolumeKeySelected = [this, waveform = &row->getWaveform()]
        {
            clearVolumeKeySelections (waveform);
        };

        row->getWaveform().onVolumeKeysChanged = [this]
        {
            scheduleConfigSave();
        };

        row->getWaveform().onVolumeKeyEditStart = [this] { beginMixEdit(); };
        row->getWaveform().onVolumeKeyEditEnd = [this] { endMixEdit ("Volume Key"); };

        row->getWaveform().onInteractionEnd = [this]
        {
            endWaveformInteraction();
            endMixEdit ("Waveform");
        };

        row->getWaveform().onSeek = [this] (juce::int64 sample)
        {
            seekAll (sample);
        };

        row->getWaveform().onPlayStartSet = [this] (juce::int64 sample)
        {
            setPlayStartFromWaveform (sample);
        };

        row->getWaveform().onRangeDragged = [this] (juce::int64 start, juce::int64 end)
        {
            setRangeFromWaveform (start, end);
        };

        row->getWaveform().onZoom = [this] (juce::int64 anchor, double factor)
        {
            zoomTimeline (anchor, factor);

            if (playbackFollowActive)
                recapturePlaybackFollowAnchor();
        };

        row->getWaveform().onPan = [this] (juce::int64 delta)
        {
            panTimeline (delta);

            if (playbackFollowActive)
                recapturePlaybackFollowAnchor();
        };

        row->getWaveform().setViewRange (viewStart, viewLength);
        row->getWaveform().setPlayStartSample (playStartSample);
        row->getWaveform().setBeatGrid (effectiveCountInBeats(),
                                        juce::jlimit (1, 720, (int) std::lround (countInPanel.tempoSlider.getValue())),
                                        mixer.getProjectSampleRate());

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
                track->setVolumeKeys (it->second.volumeKeys);
            }
        }
    }
}

void MainComponent::resetPlaybackSettingsToDefaults()
{
    endPlaybackFollow();
    countInPanel.led.clear();

    mixer.clearRange();
    mixer.setSpeed (1.0);
    mixer.setPositionSamples (0);

    speedSlider.setValue (1.0, juce::dontSendNotification);
    countInPanel.setCountInEnabled (false);
    countInPanel.countSlider.setValue (0.0, juce::dontSendNotification);
    countInPanel.tempoSlider.setValue (120.0, juce::dontSendNotification);
    playStartSample = 0;
    setNormalizeEnabled (false);
    masterGainSlider.setValue (1.0, juce::dontSendNotification);
    mixer.setMasterGain (1.0f);
    syncCountInSettingsToEngine();
    mixer.setPlayStartSample (playStartSample);
    resetTimelineView();
    lastDisplayedPlayhead = -1;

    const auto numTracks = mixer.getNumTracks();

    for (int i = 0; i < numTracks; ++i)
    {
        if (auto* track = mixer.getTrack (i))
        {
            track->volume.store (1.0f);
            track->mute.store (false);
            track->solo.store (false);
            track->setVolumeKeys ({});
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
    config.fullscreen = fullscreen;
    config.countInEnabled = countInPanel.isCountInEnabled();
    config.countIn = juce::jmax (0, (int) std::lround (countInPanel.countSlider.getValue()));
    config.tempo = juce::jlimit (1, 720, (int) std::lround (countInPanel.tempoSlider.getValue()));
    config.playStart = playStartSample;
    config.normalize = normalizeButton.getToggleState();
    config.masterGain = masterGainSlider.getValue();
    config.scorePart = scoreView.getSelectedPartId();

    if (scoreView.hasScore())
        config.scoreAlignMeasure = scoreView.getAlignmentMeasureNumber();

    config.scorePaneRatio = scorePaneRatio;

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
            settings.volumeKeys = track->getVolumeKeys();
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

MainComponent::MixSnapshot MainComponent::captureMix() const
{
    MixSnapshot snapshot;
    snapshot.speed = mixer.getSpeed();
    snapshot.countInEnabled = countInPanel.isCountInEnabled();
    snapshot.countIn = juce::jmax (0, (int) std::lround (countInPanel.countSlider.getValue()));
    snapshot.tempo = juce::jlimit (1, 720, (int) std::lround (countInPanel.tempoSlider.getValue()));
    snapshot.playStart = playStartSample;
    snapshot.normalize = normalizeButton.getToggleState();
    snapshot.masterGain = masterGainSlider.getValue();

    if (mixer.hasRange())
    {
        snapshot.loopStart = mixer.getRangeStart();
        snapshot.loopEnd = mixer.getRangeEnd();
    }

    const auto numTracks = mixer.getNumTracks();

    for (int i = 0; i < numTracks; ++i)
    {
        if (auto* track = mixer.getTrack (i))
        {
            MixSnapshot::TrackState state;
            state.volume = track->volume.load();
            state.mute = track->mute.load();
            state.solo = track->solo.load();
            state.volumeKeys = track->getVolumeKeys();
            snapshot.tracks[track->name] = std::move (state);
        }
    }

    return snapshot;
}

void MainComponent::applyMix (const MixSnapshot& snapshot)
{
    applyingMix = true;

    speedSlider.setValue (snapshot.speed, juce::dontSendNotification);
    mixer.setSpeed (speedSlider.getValue());
    countInPanel.setCountInEnabled (snapshot.countInEnabled);
    countInPanel.countSlider.setValue ((double) snapshot.countIn, juce::dontSendNotification);
    countInPanel.tempoSlider.setValue ((double) snapshot.tempo, juce::dontSendNotification);
    setNormalizeEnabled (snapshot.normalize);
    applyNormalize();
    masterGainSlider.setValue (snapshot.masterGain, juce::dontSendNotification);
    mixer.setMasterGain ((float) masterGainSlider.getValue());

    const auto total = mixer.getTotalLengthSamples();
    playStartSample = juce::jlimit<juce::int64> (0, juce::jmax<juce::int64> (0, total), snapshot.playStart);
    mixer.setPlayStartSample (playStartSample);
    syncCountInSettingsToEngine();
    applyPlayStartToRows();
    applyBeatGridToRows();

    if (snapshot.loopStart >= 0 && snapshot.loopEnd > snapshot.loopStart)
        mixer.setRange (snapshot.loopStart, snapshot.loopEnd);
    else
        mixer.clearRange();

    const auto hasSelection = mixer.hasRange();
    const auto rangeStartSample = mixer.getRangeStart();
    const auto rangeEndSample = mixer.getRangeEnd();

    const auto numTracks = mixer.getNumTracks();

    for (int i = 0; i < numTracks; ++i)
    {
        if (auto* track = mixer.getTrack (i))
        {
            const auto it = snapshot.tracks.find (track->name);

            if (it == snapshot.tracks.end())
                continue;

            track->volume.store (it->second.volume);
            track->mute.store (it->second.mute);
            track->solo.store (it->second.solo);
            track->setVolumeKeys (it->second.volumeKeys);
        }
    }

    for (auto& row : rows)
    {
        row->refreshControlsFromTrack();
        row->getWaveform().clearVolumeKeySelection();
        row->getWaveform().setSelection (hasSelection, rangeStartSample, rangeEndSample);
        row->getWaveform().repaint();
    }

    updateScorePlayhead();
    updateAudibility();
    applyingMix = false;
    scheduleConfigSave();
    menuItemsChanged();
}

void MainComponent::beginMixEdit()
{
    if (applyingMix || mixBeforeEdit.has_value())
        return;

    mixBeforeEdit = captureMix();
}

void MainComponent::endMixEdit (const juce::String& name)
{
    if (applyingMix || ! mixBeforeEdit.has_value())
        return;

    auto before = std::move (*mixBeforeEdit);
    mixBeforeEdit.reset();
    auto after = captureMix();

    if (sameMix (before, after))
        return;

    auto undoName = name;

    if (name == "Waveform")
    {
        if (before.loopStart != after.loopStart || before.loopEnd != after.loopEnd)
            undoName = "Loop";
        else if (before.playStart != after.playStart)
            undoName = "Play Start";
    }

    undoManager.beginNewTransaction (undoName);
    undoManager.perform (new MixUndoAction (*this, std::move (before), std::move (after)), undoName);
    menuItemsChanged();
}

void MainComponent::performUndo()
{
    if (mixBeforeEdit.has_value())
        endMixEdit ("Edit");

    undoManager.undo();
    menuItemsChanged();
}

void MainComponent::performRedo()
{
    undoManager.redo();
    menuItemsChanged();
}

void MainComponent::clearUndoHistory()
{
    mixBeforeEdit.reset();
    sliderEditOpen = false;
    undoManager.clearUndoHistory();
    menuItemsChanged();
}

void MainComponent::clearVolumeKeySelections (WaveformComponent* keep)
{
    for (auto& row : rows)
        if (&row->getWaveform() != keep)
            row->getWaveform().clearVolumeKeySelection();
}

void MainComponent::swapSoloAndMute()
{
    // Soloed tracks become muted and muted tracks become soloed, flipping between
    // "hear only these" and "hear everything but these". Tracks with neither are left alone.
    beginMixEdit();
    auto changed = false;

    for (auto& row : rows)
    {
        auto& track = row->getTrack();

        if (track.solo.load())
        {
            track.solo.store (false);
            track.mute.store (true);
            changed = true;
        }
        else if (track.mute.load())
        {
            track.mute.store (false);
            track.solo.store (true);
            changed = true;
        }
    }

    if (! changed)
    {
        endMixEdit ("Swap Solo and Mute");
        return;
    }

    for (auto& row : rows)
        row->refreshControlsFromTrack();

    updateAudibility();
    scheduleConfigSave();
    endMixEdit ("Swap Solo and Mute");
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
    if (mixer.isPlaying())
    {
        playButton.setIcon (TransportIconButton::Icon::pause);
        playButton.setTooltip ("Pause");
    }
    else
    {
        playButton.setIcon (TransportIconButton::Icon::play);
        playButton.setTooltip ("Play");
    }
}

void MainComponent::refreshPlayheadDisplay (bool allowPlaybackFollow)
{
    const auto position = mixer.getPositionSamples();

    if (position == lastDisplayedPlayhead)
        return;

    lastDisplayedPlayhead = position;

    if (allowPlaybackFollow
        && mixer.isPlaying()
        && playbackFollowActive
        && ! waveformInteractionActive)
    {
        followPlayheadDuringPlayback (position);
    }

    for (auto& row : rows)
        row->getWaveform().setPlayheadSample (position);

    const auto hasSelection = mixer.hasRange();
    const auto start = mixer.getRangeStart();
    const auto end = mixer.getRangeEnd();

    for (auto& row : rows)
        row->getWaveform().setSelection (hasSelection, start, end);

    updateScorePlayhead();
}

void MainComponent::loadScoreForCurrentDirectory (const MixerConfig* config)
{
    if (! scoreView.loadFromDirectory (currentDirectory))
        return;

    if (config != nullptr)
    {
        if (config->scorePart.isNotEmpty())
            scoreView.setSelectedPartId (config->scorePart);

        if (config->scoreAlignMeasure.isNotEmpty())
            scoreView.setAlignmentMeasureNumber (config->scoreAlignMeasure);
    }
}

void MainComponent::updateScorePlayhead()
{
    if (! scoreView.hasScore())
        return;

    const auto rate = mixer.getProjectSampleRate() > 0.0 ? mixer.getProjectSampleRate() : 48000.0;
    scoreView.setPlayhead (mixer.getPositionSamples(), playStartSample, rate);
    scoreView.setLoop (mixer.hasRange() ? juce::Range<juce::int64> (mixer.getRangeStart(), mixer.getRangeEnd())
                                        : juce::Range<juce::int64>());
}

void MainComponent::handleScoreMeasureClick (ScoreMeasureAction action, int measure)
{
    const auto total = mixer.getTotalLengthSamples();

    if (total <= 0)
        return;

    updateScorePlayhead();
    const auto position = mixer.getPositionSamples();
    juce::Range<juce::int64> reference (position, position);

    if (action == ScoreMeasureAction::extendLoop)
    {
        if (mixer.hasRange())
            reference = { mixer.getRangeStart(), mixer.getRangeEnd() };
        else if (const auto current = scoreView.samplesOfMeasureAt (position))
            reference = *current;
    }

    const auto span = scoreView.samplesOfMeasure (measure, reference);

    if (! span.has_value())
        return;

    if (action == ScoreMeasureAction::seek)
    {
        if (span->getStart() < 0 || span->getStart() >= total)
            return;

        seekAll (span->getStart());
        scrollToShowSample (mixer.getPositionSamples());

        if (playbackFollowActive)
            recapturePlaybackFollowAnchor();

        return;
    }

    const auto wanted = action == ScoreMeasureAction::extendLoop ? span->getUnionWith (reference) : *span;
    const auto loop = wanted.getIntersectionWith ({ 0, total });

    if (loop.getLength() < 2)
        return;

    beginMixEdit();
    setRangeFromWaveform (loop.getStart(), loop.getEnd());
    endMixEdit ("Loop");

    if (action == ScoreMeasureAction::loop)
        seekAll (mixer.getRangeStart());

    scrollToShowSample (mixer.getPositionSamples());

    if (playbackFollowActive)
        recapturePlaybackFollowAnchor();
}

void MainComponent::togglePlayback()
{
    if (mixer.isPlaying())
    {
        mixer.stop();
        countInPanel.led.clear();
        endPlaybackFollow();
        refreshTransportUI();
        return;
    }

    const auto counts = effectiveCountInBeats();
    const auto tempo = juce::jlimit (1, 720, (int) std::lround (countInPanel.tempoSlider.getValue()));

    if (counts > 0 && isPlayheadAtPlayStart())
        mixer.startWithCountIn (counts, tempo, playStartSample);
    else
        mixer.start();

    if (mixer.isPlaying())
        beginPlaybackFollow();

    refreshTransportUI();
}

void MainComponent::measureNormalizeGain()
{
    auto lowest = 0.0f;
    auto highest = 0.0f;
    auto anySample = false;
    auto loudestPeak = -1.0f;
    normalizeLoudestTrack.clear();
    const auto numTracks = mixer.getNumTracks();

    for (int i = 0; i < numTracks; ++i)
    {
        auto* track = mixer.getTrack (i);

        if (track == nullptr)
            continue;

        // Muted tracks count too, so the scale does not change when mute changes.
        auto trackLowest = 0.0f;
        auto trackHighest = 0.0f;
        auto trackHasSample = false;

        for (int channel = 0; channel < track->audio.getNumChannels(); ++channel)
        {
            if (track->audio.getNumSamples() <= 0)
                continue;

            const auto range = track->audio.findMinMax (channel, 0, track->audio.getNumSamples());

            if (! trackHasSample)
            {
                trackLowest = range.getStart();
                trackHighest = range.getEnd();
                trackHasSample = true;
            }
            else
            {
                trackLowest = juce::jmin (trackLowest, range.getStart());
                trackHighest = juce::jmax (trackHighest, range.getEnd());
            }
        }

        if (! trackHasSample)
            continue;

        if (! anySample)
        {
            lowest = trackLowest;
            highest = trackHighest;
            anySample = true;
        }
        else
        {
            lowest = juce::jmin (lowest, trackLowest);
            highest = juce::jmax (highest, trackHighest);
        }

        const auto trackPeak = juce::jmax (-trackLowest, trackHighest);

        if (trackPeak > loudestPeak)
        {
            loudestPeak = trackPeak;
            normalizeLoudestTrack = track->displayName.isNotEmpty() ? track->displayName : track->name;
        }
    }

    // Decoded samples are floats whose full-scale magnitude is 1.
    constexpr auto fullScale = 1.0f;
    normalizeMin = lowest;
    normalizeMax = highest;
    const auto peak = juce::jmax (-lowest, highest);
    normalizeGain = peak > 0.0f ? fullScale / peak : 1.0f;
}

void MainComponent::logNormalizeValues()
{
    // Float samples use 1 as the maximum of the sample type.
    constexpr auto typeMax = 1.0f;
    // On macOS, userApplicationDataDirectory is ~/Library, not Application Support.
    const auto folder = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                            .getChildFile ("Application Support")
                            .getChildFile ("Audio Mixer");
    folder.createDirectory();
    const auto line = juce::Time::getCurrentTime().toString (true, true, true, true)
                    + "  normalize " + (normalizeButton.getToggleState() ? "on" : "off")
                    + "  current min " + juce::String (normalizeMin, 6)
                    + "  current max " + juce::String (normalizeMax, 6)
                    + "  type max " + juce::String (typeMax, 6)
                    + "  gain " + juce::String (mixer.getNormalizeGain(), 6)
                    + "  loudest track " + (normalizeLoudestTrack.isNotEmpty() ? normalizeLoudestTrack : "(none)")
                    + "\n";
    folder.getChildFile ("Audio Mixer.log").appendText (line);
}

void MainComponent::applyNormalize()
{
    mixer.setNormalizeGain (normalizeButton.getToggleState() ? normalizeGain : 1.0f);
}

void MainComponent::setNormalizeEnabled (bool shouldNormalize)
{
    normalizeButton.setToggleState (shouldNormalize, juce::dontSendNotification);
    applyNormalize();
}

void MainComponent::goToPlaybackStart()
{
    const auto counts = effectiveCountInBeats();
    const auto tempo = juce::jlimit (1, 720, (int) std::lround (countInPanel.tempoSlider.getValue()));

    // Already playing: restart from the start point, preceded by the count-in.
    if (mixer.isPlaying() && counts > 0)
        mixer.startWithCountIn (counts, tempo, playStartSample);
    else
        mixer.setPositionSamples (playStartSample);

    lastDisplayedPlayhead = -1;
    scrollToShowSample (juce::jmin (playStartSample, mixer.getPositionSamples()));

    if (playbackFollowActive)
        recapturePlaybackFollowAnchor();

    refreshPlayheadDisplay (false);
}

void MainComponent::clearInOutPoints()
{
    beginMixEdit();
    mixer.clearRange();

    for (auto& row : rows)
        row->getWaveform().setSelection (false, 0, 0);

    updateScorePlayhead();
    scheduleConfigSave();
    endMixEdit ("Clear Loop");
}

void MainComponent::toggleFullscreen()
{
    setFullscreenEnabled (! fullscreen);
}

void MainComponent::setFullscreenEnabled (bool shouldBeFullscreen)
{
    if (auto* window = findParentComponentOfClass<juce::DocumentWindow>())
    {
        if (fullscreen == shouldBeFullscreen
            && ((shouldBeFullscreen && juce::Desktop::getInstance().getKioskModeComponent() == window)
                || (! shouldBeFullscreen && juce::Desktop::getInstance().getKioskModeComponent() == nullptr)))
        {
            return;
        }

        fullscreen = shouldBeFullscreen;

        if (fullscreen)
            juce::Desktop::getInstance().setKioskModeComponent (window);
        else
            juce::Desktop::getInstance().setKioskModeComponent (nullptr);

        menuItemsChanged();
        scheduleConfigSave();

        if (isShowing())
            grabKeyboardFocus();
    }
}

juce::File MainComponent::defaultChooserLocation() const
{
    for (const auto& path : AppSettings::getRootDirectories())
        if (juce::File (path).isDirectory())
            return juce::File (path);

    return juce::File::getSpecialLocation (juce::File::userHomeDirectory);
}

juce::PopupMenu MainComponent::buildBrowseRootsMenu()
{
    // One submenu per saved root. Eligible folders are found at the root itself and
    // up to the saved search depth below it, nested so the menu follows the folders.
    // Rebuilt each time the File menu opens.
    juce::PopupMenu menu;
    browseRootsMenuEntries.clear();

    const auto roots = AppSettings::getRootDirectories();

    if (roots.isEmpty())
    {
        menu.addItem (-1, "No root folders (add some with Root Folders...)", false);
        return menu;
    }

    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName();
    const auto maxDepth = AppSettings::getRootBrowseDepth();

    for (const auto& rootPath : roots)
    {
        const juce::File root (rootPath);
        auto title = rootPath;

        if (title.startsWith (home))
            title = "~" + title.substring (home.length());

        juce::PopupMenu rootMenu;

        if (! root.isDirectory())
        {
            rootMenu.addItem (-1, "Folder not found", false);
        }
        else
        {
            auto count = 0;

            if (DirectoryLoader::isOpenableDirectory (root, formatManager)
                && browseRootsMenuEntries.size() <= rootEntryEnd - rootEntryBase)
            {
                const auto fileCount = DirectoryLoader::findAudioFiles (root, formatManager).size();

                rootMenu.addItem (rootEntryBase + browseRootsMenuEntries.size(),
                                  "Open this folder (" + juce::String (fileCount) + ")",
                                  true,
                                  root == currentDirectory);
                browseRootsMenuEntries.add (root);
            }

            const auto found = addBrowseRootItems (rootMenu, root, 0, maxDepth, count);

            if (! found && rootMenu.getNumItems() == 0)
                rootMenu.addItem (-1, "No openable folders found", false);
        }

        menu.addSubMenu (title, rootMenu);
    }

    return menu;
}

bool MainComponent::addBrowseRootItems (juce::PopupMenu& menu, const juce::File& folder,
                                        int depth, int maxDepth, int& entryCount)
{
    constexpr int maxEntriesPerRoot = 300;

    if (depth >= maxDepth || entryCount >= maxEntriesPerRoot)
        return false;

    // Logic projects are leaves: their contents are the audio, not more projects.
    if (DirectoryLoader::isLogicxPackage (folder))
        return false;

    auto children = folder.findChildFiles (juce::File::findDirectories | juce::File::ignoreHiddenFiles, false);

    struct ByName
    {
        static int compareElements (const juce::File& a, const juce::File& b)
        {
            return a.getFileName().compareNatural (b.getFileName());
        }
    };

    ByName comparator;
    children.sort (comparator);

    auto addedAny = false;

    for (const auto& child : children)
    {
        if (entryCount >= maxEntriesPerRoot
            || browseRootsMenuEntries.size() > rootEntryEnd - rootEntryBase)
            break;

        const auto openable = DirectoryLoader::isOpenableDirectory (child, formatManager);
        const auto displayName = DirectoryLoader::isLogicxPackage (child)
                                     ? child.getFileNameWithoutExtension()
                                     : child.getFileName();

        juce::PopupMenu childMenu;
        auto childCount = entryCount;
        const auto hasNested = addBrowseRootItems (childMenu, child, depth + 1, maxDepth, childCount);

        if (hasNested)
        {
            if (openable && browseRootsMenuEntries.size() <= rootEntryEnd - rootEntryBase)
            {
                // The folder itself can be opened, and it also contains more folders.
                juce::PopupMenu ordered;
                const auto fileCount = DirectoryLoader::findAudioFiles (child, formatManager).size();

                ordered.addItem (rootEntryBase + browseRootsMenuEntries.size(),
                                 "Open this folder (" + juce::String (fileCount) + ")",
                                 true, child == currentDirectory);
                browseRootsMenuEntries.add (child);
                ++childCount;

                for (juce::PopupMenu::MenuItemIterator it (childMenu); it.next();)
                    ordered.addItem (it.getItem());

                menu.addSubMenu (displayName, ordered);
            }
            else
            {
                menu.addSubMenu (displayName, childMenu);
            }

            entryCount = childCount;
            addedAny = true;
        }
        else if (openable)
        {
            const auto fileCount = DirectoryLoader::findAudioFiles (child, formatManager).size();

            menu.addItem (rootEntryBase + browseRootsMenuEntries.size(),
                          displayName + " (" + juce::String (fileCount) + ")",
                          true,
                          child == currentDirectory);
            browseRootsMenuEntries.add (child);
            ++entryCount;
            addedAny = true;
        }
    }

    return addedAny;
}

void MainComponent::showRootFoldersDialog()
{
    auto* content = new RootFoldersComponent (AppSettings::getRootDirectories(),
                                               AppSettings::getRootBrowseDepth());

    content->onChanged = [] (const juce::StringArray& paths)
    {
        AppSettings::setRootDirectories (paths);
    };

    content->onDepthChanged = [] (int depth)
    {
        AppSettings::setRootBrowseDepth (depth);
    };

    juce::DialogWindow::LaunchOptions options;
    options.dialogTitle = "Root Folders";
    options.content.setOwned (content);
    options.dialogBackgroundColour = juce::Colour (0xff1b1e24);
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = true;
    options.componentToCentreAround = this;
    options.launchAsync();
}

void MainComponent::showHelp()
{
    if (helpWindow == nullptr)
        helpWindow = std::make_unique<HelpWindow>();

    helpWindow->setVisible (true);
    helpWindow->toFront (true);
}

void MainComponent::exportMixFile()
{
    if (mixer.getNumTracks() <= 0 || ! currentDirectory.isDirectory())
        return;

    if (mixer.getTotalLengthSamples() <= 0)
        return;

    const auto countInBeats = effectiveCountInBeats();
    const auto tempo = juce::jlimit (1, 720, (int) std::lround (countInPanel.tempoSlider.getValue()));

    fileChooser = std::make_unique<juce::FileChooser> ("Export",
                                                       currentDirectory.getChildFile ("mix.wav"),
                                                       "*.wav");

    constexpr auto flags = juce::FileBrowserComponent::saveMode
                         | juce::FileBrowserComponent::canSelectFiles
                         | juce::FileBrowserComponent::warnAboutOverwriting;

    fileChooser->launchAsync (flags, [this, countInBeats, tempo] (const juce::FileChooser& chooser)
    {
        auto file = chooser.getResult();

        if (file == juce::File())
            return;

        if (! file.hasFileExtension (".wav"))
            file = file.withFileExtension (".wav");

        const auto wasPlaying = mixer.isPlaying();
        mixer.stop();
        endPlaybackFollow();

        juce::AudioBuffer<float> mix;
        const auto sampleRate = mixer.renderExportOffline (mix, countInBeats, tempo);

        if (mix.getNumSamples() <= 0)
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                    "Export failed",
                                                    "There is no audio to export.");
            return;
        }

        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream (file.createOutputStream());

        if (stream == nullptr)
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                    "Export failed",
                                                    "Could not write " + file.getFullPathName());
            return;
        }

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
        {
            mixer.start();
            beginPlaybackFollow();
            refreshTransportUI();
        }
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

    // User playhead interaction: update markers without scrolling the view.
    if (playbackFollowActive)
        recapturePlaybackFollowAnchor();

    refreshPlayheadDisplay (false);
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

    if (playbackFollowActive)
        recapturePlaybackFollowAnchor();

    refreshPlayheadDisplay (false);
    scheduleConfigSave();
}

void MainComponent::setPlayStartFromWaveform (juce::int64 sample)
{
    const auto total = mixer.getTotalLengthSamples();
    playStartSample = juce::jlimit<juce::int64> (0, juce::jmax<juce::int64> (0, total), sample);
    mixer.setPlayStartSample (playStartSample);
    applyPlayStartToRows();
    updateScorePlayhead();
    scheduleConfigSave();
}

int MainComponent::effectiveCountInBeats() const
{
    if (! countInPanel.isCountInEnabled())
        return 0;

    return juce::jmax (0, (int) std::lround (countInPanel.countSlider.getValue()));
}

void MainComponent::syncCountInSettingsToEngine()
{
    mixer.setCountInSettings (effectiveCountInBeats(),
                              juce::jlimit (1, 720, (int) std::lround (countInPanel.tempoSlider.getValue())));
}

void MainComponent::applyPlayStartToRows()
{
    for (auto& row : rows)
        row->getWaveform().setPlayStartSample (playStartSample);
}

void MainComponent::applyBeatGridToRows()
{
    const auto beats = effectiveCountInBeats();
    const auto tempo = juce::jlimit (1, 720, (int) std::lround (countInPanel.tempoSlider.getValue()));
    const auto rate = mixer.getProjectSampleRate();

    for (auto& row : rows)
        row->getWaveform().setBeatGrid (beats, tempo, rate);
}

bool MainComponent::isPlayheadAtPlayStart() const
{
    const auto rate = mixer.getProjectSampleRate() > 0.0 ? mixer.getProjectSampleRate() : 48000.0;
    const auto tolerance = juce::jmax<juce::int64> (1, (juce::int64) std::llround (rate * 0.005));
    return std::abs (mixer.getPositionSamples() - playStartSample) <= tolerance;
}

void MainComponent::seekToInitialPlayhead()
{
    if (mixer.hasRange())
        mixer.setPositionSamples (mixer.getRangeStart());
    else
        mixer.setPositionSamples (playStartSample);

    lastDisplayedPlayhead = -1;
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
    beginMixEdit();
    setRangeFromWaveform (nudgedIn, outPoint);
    endMixEdit ("Loop");
}

void MainComponent::nudgeLoopOutPoint (juce::int64 deltaSamples)
{
    if (! mixer.hasRange())
        return;

    const auto inPoint = mixer.getRangeStart();
    const auto total = mixer.getTotalLengthSamples();
    const auto nudgedOut = juce::jlimit<juce::int64> (inPoint + 2, total, mixer.getRangeEnd() + deltaSamples);
    beginMixEdit();
    setRangeFromWaveform (inPoint, nudgedOut);
    endMixEdit ("Loop");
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

void MainComponent::scrollToShowSample (juce::int64 sample)
{
    const auto total = mixer.getTotalLengthSamples();

    if (total <= 0 || viewLength <= 0 || viewLength >= total)
        return;

    if (sample >= viewStart && sample < viewStart + viewLength)
        return;

    viewStart = juce::jlimit<juce::int64> (0, total - viewLength, sample - viewLength / 4);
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

void MainComponent::beginPlaybackFollow()
{
    const auto total = mixer.getTotalLengthSamples();
    const auto playheadSample = mixer.getPositionSamples();

    playbackFollowActive = true;
    playbackFollowFraction = 0.25;

    if (total <= 0 || viewLength <= 0)
        return;

    const auto viewEnd = viewStart + viewLength;
    const auto onScreen = playheadSample >= viewStart && playheadSample < viewEnd;

    if (onScreen)
    {
        // Keep the playhead where it already sits in the view and scroll under it.
        playbackFollowFraction = juce::jlimit (0.0, 1.0,
                                               (double) (playheadSample - viewStart) / (double) viewLength);
        return;
    }

    if (viewLength >= total)
        return;

    // Off-screen at play start: jump once to the 1/4 mark, then follow from there.
    playbackFollowFraction = 0.25;
    const auto maxStart = total - viewLength;
    viewStart = juce::jlimit<juce::int64> (0, maxStart, playheadSample - viewLength / 4);
    applyTimelineViewToRows();
}

void MainComponent::endPlaybackFollow()
{
    playbackFollowActive = false;
    waveformInteractionActive = false;
}

void MainComponent::beginWaveformInteraction()
{
    waveformInteractionActive = true;
}

void MainComponent::endWaveformInteraction()
{
    if (! waveformInteractionActive)
        return;

    waveformInteractionActive = false;

    // Resume follow from wherever the user left the playhead in the view.
    if (playbackFollowActive && mixer.isPlaying())
        recapturePlaybackFollowAnchor();
}

void MainComponent::recapturePlaybackFollowAnchor()
{
    if (! playbackFollowActive || viewLength <= 0)
        return;

    const auto playheadSample = mixer.getPositionSamples();
    const auto viewEnd = viewStart + viewLength;

    if (playheadSample >= viewStart && playheadSample < viewEnd)
        playbackFollowFraction = juce::jlimit (0.0, 1.0,
                                               (double) (playheadSample - viewStart) / (double) viewLength);
    else
        playbackFollowFraction = 0.25;
}

void MainComponent::followPlayheadDuringPlayback (juce::int64 playheadSample)
{
    const auto total = mixer.getTotalLengthSamples();

    if (total <= 0 || viewLength >= total)
        return;

    const auto maxStart = total - viewLength;
    const auto targetStart = juce::jlimit<juce::int64> (
        0,
        maxStart,
        playheadSample - (juce::int64) std::llround (playbackFollowFraction * (double) viewLength));

    if (targetStart == viewStart)
        return;

    viewStart = targetStart;
    applyTimelineViewToRows();
}
