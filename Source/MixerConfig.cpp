#include "MixerConfig.h"

#include <algorithm>

namespace
{
    const char* configFileName = "audio-mixer.json";
}

juce::File MixerConfig::getFileFor (const juce::File& directory)
{
    return directory.getChildFile (configFileName);
}

MixerConfig MixerConfig::load (const juce::File& directory)
{
    MixerConfig config;

    const auto file = getFileFor (directory);

    if (! file.existsAsFile())
        return config;

    const auto parsed = juce::JSON::parse (file.loadFileAsString());
    auto* root = parsed.getDynamicObject();

    if (root == nullptr)
        return config;

    if (root->hasProperty ("playbackSpeed"))
        config.playbackSpeed = juce::jlimit (0.1, 1.0, (double) root->getProperty ("playbackSpeed"));

    if (root->hasProperty ("loopStart"))
        config.loopStart = (juce::int64) (double) root->getProperty ("loopStart");

    if (root->hasProperty ("loopEnd"))
        config.loopEnd = (juce::int64) (double) root->getProperty ("loopEnd");

    if (root->hasProperty ("viewStart"))
        config.viewStart = juce::jmax<juce::int64> (0, (juce::int64) (double) root->getProperty ("viewStart"));

    if (root->hasProperty ("viewLength"))
        config.viewLength = juce::jmax<juce::int64> (0, (juce::int64) (double) root->getProperty ("viewLength"));

    if (root->hasProperty ("fullscreen"))
        config.fullscreen = (bool) root->getProperty ("fullscreen");

    if (root->hasProperty ("countIn"))
        config.countIn = juce::jmax (0, (int) (double) root->getProperty ("countIn"));

    // Configs saved before the checkbox existed: a non-zero count meant "on".
    config.countInEnabled = root->hasProperty ("countInEnabled")
                                ? (bool) root->getProperty ("countInEnabled")
                                : config.countIn > 0;

    if (root->hasProperty ("tempo"))
        config.tempo = juce::jlimit (1, 720, (int) (double) root->getProperty ("tempo"));

    if (root->hasProperty ("playStart"))
        config.playStart = juce::jmax<juce::int64> (0, (juce::int64) (double) root->getProperty ("playStart"));

    if (root->hasProperty ("normalize"))
        config.normalize = (bool) root->getProperty ("normalize");

    if (root->hasProperty ("masterGain"))
        config.masterGain = juce::jlimit (0.0, 2.0, (double) root->getProperty ("masterGain"));

    if (root->hasProperty ("scorePart"))
        config.scorePart = root->getProperty ("scorePart").toString();

    if (root->hasProperty ("scoreAlignMeasure"))
        config.scoreAlignMeasure = root->getProperty ("scoreAlignMeasure").toString();

    if (root->hasProperty ("scorePaneRatio"))
        config.scorePaneRatio = juce::jlimit (0.15, 0.85, (double) root->getProperty ("scorePaneRatio"));

    if (auto* trackObjects = root->getProperty ("tracks").getDynamicObject())
    {
        for (const auto& entry : trackObjects->getProperties())
        {
            auto* values = entry.value.getDynamicObject();

            if (values == nullptr)
                continue;

            TrackSettings settings;

            if (values->hasProperty ("volume"))
                settings.volume = juce::jlimit (0.0f, 1.0f, (float) (double) values->getProperty ("volume"));

            settings.mute = values->getProperty ("mute");
            settings.solo = values->getProperty ("solo");

            if (auto* keys = values->getProperty ("volumeKeys").getArray())
            {
                for (const auto& key : *keys)
                {
                    if (auto* pair = key.getArray(); pair != nullptr && pair->size() == 2)
                    {
                        settings.volumeKeys.push_back ({ juce::jmax<juce::int64> (0, (juce::int64) (double) (*pair)[0]),
                                                         quantiseVolumeKeyValue ((float) (double) (*pair)[1]) });
                    }
                }

                std::stable_sort (settings.volumeKeys.begin(), settings.volumeKeys.end(),
                                  [] (const VolumeKey& a, const VolumeKey& b) { return a.sample < b.sample; });
            }

            config.tracks[entry.name.toString()] = settings;
        }
    }

    return config;
}

bool MixerConfig::save (const juce::File& directory) const
{
    if (! directory.isDirectory())
        return false;

    auto* trackObjects = new juce::DynamicObject();

    for (const auto& track : tracks)
    {
        auto* values = new juce::DynamicObject();
        values->setProperty ("volume", (double) track.second.volume);
        values->setProperty ("mute", track.second.mute);
        values->setProperty ("solo", track.second.solo);

        if (! track.second.volumeKeys.empty())
        {
            juce::Array<juce::var> keys;

            for (const auto& key : track.second.volumeKeys)
                keys.add (juce::Array<juce::var> { (double) key.sample, (double) key.value });

            values->setProperty ("volumeKeys", keys);
        }

        trackObjects->setProperty (track.first, juce::var (values));
    }

    auto* root = new juce::DynamicObject();
    root->setProperty ("version", 2);
    root->setProperty ("playbackSpeed", playbackSpeed);
    root->setProperty ("loopStart", (double) loopStart);
    root->setProperty ("loopEnd", (double) loopEnd);
    root->setProperty ("viewStart", (double) viewStart);
    root->setProperty ("viewLength", (double) viewLength);
    root->setProperty ("fullscreen", fullscreen);
    root->setProperty ("countInEnabled", countInEnabled);
    root->setProperty ("countIn", countIn);
    root->setProperty ("tempo", tempo);
    root->setProperty ("playStart", (double) playStart);
    root->setProperty ("normalize", normalize);
    root->setProperty ("masterGain", masterGain);
    root->setProperty ("scorePart", scorePart);
    root->setProperty ("scoreAlignMeasure", scoreAlignMeasure);
    root->setProperty ("scorePaneRatio", scorePaneRatio);
    root->setProperty ("tracks", juce::var (trackObjects));

    return getFileFor (directory).replaceWithText (juce::JSON::toString (juce::var (root)));
}
