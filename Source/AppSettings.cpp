#include "AppSettings.h"

namespace AppSettings
{
    static std::unique_ptr<juce::ApplicationProperties> properties;

    void initialise()
    {
        juce::PropertiesFile::Options options;
        options.applicationName = "Audio Mixer";
        options.filenameSuffix = ".settings";
        options.folderName = "Audio Mixer";
        options.osxLibrarySubFolder = "Application Support";

        properties = std::make_unique<juce::ApplicationProperties>();
        properties->setStorageParameters (options);
    }

    void shutdown()
    {
        if (properties != nullptr)
        {
            properties->saveIfNeeded();
            properties.reset();
        }
    }

    juce::PropertiesFile& getProperties()
    {
        jassert (properties != nullptr);
        return *properties->getUserSettings();
    }

    void saveIfNeeded()
    {
        if (properties != nullptr)
            properties->saveIfNeeded();
    }
}
