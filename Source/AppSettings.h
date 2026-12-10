#pragma once

#include <juce_data_structures/juce_data_structures.h>

/** Application-wide preferences: last directory, recent directories, output device. */
namespace AppSettings
{
    /** Called once at startup, before any other function here. */
    void initialise();
    void shutdown();

    juce::PropertiesFile& getProperties();
    void saveIfNeeded();
}
