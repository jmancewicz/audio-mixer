#include <juce_gui_extra/juce_gui_extra.h>

#include "AppSettings.h"
#include "MainComponent.h"

class AudioMixerWindow final : public juce::DocumentWindow
{
public:
    AudioMixerWindow()
        : DocumentWindow ("Audio Mixer",
                          juce::Desktop::getInstance().getDefaultLookAndFeel()
                              .findColour (ResizableWindow::backgroundColourId),
                          DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new MainComponent(), true);
        setResizable (true, true);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }

    void closeButtonPressed() override
    {
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
    }

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioMixerWindow)
};

class AudioMixerApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Audio Mixer"; }
    const juce::String getApplicationVersion() override
    {
        return juce::String (JUCE_APPLICATION_VERSION_STRING) + " (" + AUDIO_MIXER_BUILD_ID + ")";
    }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise (const juce::String&) override
    {
        AppSettings::initialise();
        mainWindow = std::make_unique<AudioMixerWindow>();

       #if JUCE_MAC
        if (auto* content = dynamic_cast<MainComponent*> (mainWindow->getContentComponent()))
            juce::MenuBarModel::setMacMainMenu (content);
       #endif
    }

    void shutdown() override
    {
       #if JUCE_MAC
        juce::MenuBarModel::setMacMainMenu (nullptr);
       #endif

        mainWindow.reset();
        AppSettings::shutdown();
    }

    void systemRequestedQuit() override
    {
        quit();
    }

private:
    std::unique_ptr<AudioMixerWindow> mainWindow;
};

START_JUCE_APPLICATION (AudioMixerApplication)
