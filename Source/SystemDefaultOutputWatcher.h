#pragma once

#include <juce_events/juce_events.h>

#if JUCE_MAC
 #include <CoreAudio/CoreAudio.h>
#endif

#include <functional>

/**
    Notifies when the OS default audio output device changes.

    JUCE's AudioDeviceManager only listens for the device *list* changing, so
    speaker ↔ headphone default switches that keep the same device list need
    this separate CoreAudio hook.
*/
class SystemDefaultOutputWatcher
{
public:
    explicit SystemDefaultOutputWatcher (std::function<void()> onChanged)
        : callback (std::move (onChanged))
    {
       #if JUCE_MAC
        AudioObjectPropertyAddress address {
            kAudioHardwarePropertyDefaultOutputDevice,
            kAudioObjectPropertyScopeGlobal,
            kAudioObjectPropertyElementMain
        };

        AudioObjectAddPropertyListener (kAudioObjectSystemObject, &address, &listenerProc, this);
       #endif
    }

    ~SystemDefaultOutputWatcher()
    {
       #if JUCE_MAC
        AudioObjectPropertyAddress address {
            kAudioHardwarePropertyDefaultOutputDevice,
            kAudioObjectPropertyScopeGlobal,
            kAudioObjectPropertyElementMain
        };

        AudioObjectRemovePropertyListener (kAudioObjectSystemObject, &address, &listenerProc, this);
       #endif
    }

private:
   #if JUCE_MAC
    static OSStatus listenerProc (AudioObjectID,
                                  UInt32,
                                  const AudioObjectPropertyAddress*,
                                  void* clientData)
    {
        if (auto* self = static_cast<SystemDefaultOutputWatcher*> (clientData))
            if (self->callback)
                juce::MessageManager::callAsync (self->callback);

        return noErr;
    }
   #endif

    std::function<void()> callback;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SystemDefaultOutputWatcher)
};
