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

    static const char* rootDirectoriesKey = "rootDirectories";

    juce::StringArray getRootDirectories()
    {
        juce::StringArray result;
        const auto parsed = juce::JSON::parse (getProperties().getValue (rootDirectoriesKey));

        if (auto* array = parsed.getArray())
            for (const auto& item : *array)
                if (item.toString().isNotEmpty())
                    result.addIfNotAlreadyThere (item.toString());

        return result;
    }

    void setRootDirectories (const juce::StringArray& paths)
    {
        juce::Array<juce::var> items;

        for (const auto& path : paths)
            items.add (path);

        getProperties().setValue (rootDirectoriesKey, juce::JSON::toString (juce::var (items), true));
        saveIfNeeded();
    }

    static const char* rootBrowseDepthKey = "rootBrowseDepth";
    constexpr int defaultRootBrowseDepth = 2;
    constexpr int maxRootBrowseDepth = 4;

    int getRootBrowseDepth()
    {
        const auto stored = getProperties().getValue (rootBrowseDepthKey, juce::String (defaultRootBrowseDepth));
        return juce::jlimit (0, maxRootBrowseDepth, stored.getIntValue());
    }

    void setRootBrowseDepth (int depth)
    {
        getProperties().setValue (rootBrowseDepthKey, juce::jlimit (0, maxRootBrowseDepth, depth));
        saveIfNeeded();
    }
}
