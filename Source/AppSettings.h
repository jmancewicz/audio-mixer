#pragma once

#include <juce_data_structures/juce_data_structures.h>

/** Application-wide preferences: last directory, recent directories, output device, root directories. */
namespace AppSettings
{
    /** Called once at startup, before any other function here. */
    void initialise();
    void shutdown();

    juce::PropertiesFile& getProperties();
    void saveIfNeeded();

    /** User-chosen root folders that contain audio directories (ordered, no duplicates). */
    juce::StringArray getRootDirectories();
    void setRootDirectories (const juce::StringArray& paths);

    /** How many folder levels below each root Browse Roots searches.
        0 lists only the root itself; the default is 2 and the maximum is 4. */
    int getRootBrowseDepth();
    void setRootBrowseDepth (int depth);
}
