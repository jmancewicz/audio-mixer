#include "ScoreDocument.h"

namespace
{
    bool isScoreRoot (const juce::XmlElement& xml)
    {
        return xml.hasTagName ("score-partwise") || xml.hasTagName ("score-timewise");
    }

    std::unique_ptr<juce::XmlElement> parseXmlText (const juce::String& text)
    {
        auto xml = juce::parseXML (text);

        if (xml != nullptr && isScoreRoot (*xml))
            return xml;

        return {};
    }

    std::unique_ptr<juce::XmlElement> loadScoreXml (const juce::File& file)
    {
        if (file.hasFileExtension ("mxl"))
        {
            juce::ZipFile zip (file);
            juce::String rootPath;

            if (auto* container = zip.getEntry ("META-INF/container.xml"))
            {
                std::unique_ptr<juce::InputStream> stream (zip.createStreamForEntry (*container));

                if (stream != nullptr)
                {
                    if (auto xml = juce::parseXML (stream->readEntireStreamAsString()))
                    {
                        if (auto* rootfile = xml->getChildByName ("rootfiles") != nullptr
                                                 ? xml->getChildByName ("rootfiles")->getChildByName ("rootfile")
                                                 : nullptr)
                            rootPath = rootfile->getStringAttribute ("full-path");
                    }
                }
            }

            if (rootPath.isEmpty())
            {
                for (int i = 0; i < zip.getNumEntries(); ++i)
                {
                    const auto name = zip.getEntry (i)->filename;

                    if (name.endsWithIgnoreCase (".xml") && ! name.startsWithIgnoreCase ("META-INF"))
                    {
                        rootPath = name;
                        break;
                    }
                }
            }

            if (rootPath.isEmpty())
                return {};

            if (auto* entry = zip.getEntry (rootPath))
            {
                std::unique_ptr<juce::InputStream> stream (zip.createStreamForEntry (*entry));

                if (stream != nullptr)
                    return parseXmlText (stream->readEntireStreamAsString());
            }

            return {};
        }

        return parseXmlText (file.loadFileAsString());
    }

    bool looksLikeScoreFile (const juce::File& file)
    {
        if (file.hasFileExtension ("musicxml;mxl"))
            return true;

        if (! file.hasFileExtension ("xml"))
            return false;

        // Plain .xml is accepted only when the root element is a MusicXML score.
        return loadScoreXml (file) != nullptr;
    }

    void collectScores (const juce::File& directory, bool recursive, juce::Array<juce::File>& found)
    {
        if (! directory.isDirectory())
            return;

        const auto flags = juce::File::findFiles | (recursive ? juce::File::ignoreHiddenFiles : juce::File::ignoreHiddenFiles);

        for (const auto& entry : juce::RangedDirectoryIterator (directory, recursive, "*", flags))
        {
            const auto file = entry.getFile();

            if (looksLikeScoreFile (file))
                found.addIfNotAlreadyThere (file);
        }
    }

    double metronomeQuarterTempo (const juce::XmlElement& metronome)
    {
        const auto beatUnit = metronome.getChildElementAllSubText ("beat-unit", "quarter").trim();
        auto perMinute = metronome.getChildElementAllSubText ("per-minute", "0").getDoubleValue();

        if (perMinute <= 0.0)
            return 0.0;

        double quarters = 1.0;

        if (beatUnit == "whole") quarters = 4.0;
        else if (beatUnit == "half") quarters = 2.0;
        else if (beatUnit == "quarter") quarters = 1.0;
        else if (beatUnit == "eighth") quarters = 0.5;
        else if (beatUnit == "16th") quarters = 0.25;
        else if (beatUnit == "32nd") quarters = 0.125;

        if (metronome.getChildByName ("beat-unit-dot") != nullptr)
            quarters *= 1.5;

        return perMinute * quarters;
    }

    double tempoFromElement (const juce::XmlElement& element)
    {
        if (element.hasAttribute ("tempo"))
        {
            const auto tempo = element.getDoubleAttribute ("tempo");

            if (tempo > 0.0)
                return tempo;
        }

        for (auto* child : element.getChildIterator())
        {
            if (child->hasTagName ("metronome"))
            {
                const auto tempo = metronomeQuarterTempo (*child);

                if (tempo > 0.0)
                    return tempo;
            }

            const auto nested = tempoFromElement (*child);

            if (nested > 0.0)
                return nested;
        }

        return 0.0;
    }
}

juce::Array<juce::File> ScoreDocument::findScores (const juce::File& directory)
{
    juce::Array<juce::File> found;
    collectScores (directory, true, found);

    if (directory.getFileName().endsWithIgnoreCase (".logicx"))
        collectScores (directory.getParentDirectory(), false, found);

    return found;
}

bool ScoreDocument::load (const juce::File& file)
{
    clear();

    auto xml = loadScoreXml (file);

    if (xml == nullptr || ! xml->hasTagName ("score-partwise"))
        return false;

    if (! parsePartwise (*xml))
        return false;

    sourceFile = file;
    document = std::move (xml);
    loaded = true;
    return true;
}

void ScoreDocument::clear()
{
    sourceFile = juce::File();
    document.reset();
    parts.clear();
    measures.clear();
    loaded = false;
}

juce::String ScoreDocument::musicXmlForPart (const juce::String& partId) const
{
    if (document == nullptr)
        return {};

    auto copy = std::make_unique<juce::XmlElement> (*document);

    if (auto* partList = copy->getChildByName ("part-list"))
    {
        for (int i = partList->getNumChildElements(); --i >= 0;)
        {
            auto* child = partList->getChildElement (i);

            if (child->hasTagName ("score-part") && child->getStringAttribute ("id") != partId)
                partList->removeChildElement (child, true);
        }

        // Verovio draws the part name to the left of the first staff. The Part
        // dropdown already shows that name, so omit it from the engraved copy.
        if (auto* scorePart = partList->getChildByName ("score-part"))
        {
            if (auto* partName = scorePart->getChildByName ("part-name"))
            {
                partName->deleteAllTextElements();
                partName->setAttribute ("print-object", "no");
            }

            for (const auto* tag : { "part-abbreviation", "part-name-display", "part-abbreviation-display" })
            {
                while (auto* extra = scorePart->getChildByName (tag))
                    scorePart->removeChildElement (extra, true);
            }
        }
    }

    for (int i = copy->getNumChildElements(); --i >= 0;)
    {
        auto* child = copy->getChildElement (i);

        if (child->hasTagName ("part") && child->getStringAttribute ("id") != partId)
            copy->removeChildElement (child, true);
    }

    if (copy->getChildByName ("part") == nullptr)
        return {};

    return copy->toString();
}

int ScoreDocument::measureIndexAt (double secondsFromScoreStart) const
{
    if (measures.empty())
        return -1;

    if (secondsFromScoreStart < 0.0)
        return -1;

    for (int i = 0; i < (int) measures.size(); ++i)
    {
        const auto& measure = measures[(size_t) i];

        if (secondsFromScoreStart < measure.startSeconds + measure.durationSeconds)
            return i;
    }

    return (int) measures.size() - 1;
}

double ScoreDocument::secondsAtMeasure (int index) const
{
    if (index < 0 || index >= (int) measures.size())
        return 0.0;

    return measures[(size_t) index].startSeconds;
}

bool ScoreDocument::parsePartwise (juce::XmlElement& score)
{
    if (auto* partList = score.getChildByName ("part-list"))
    {
        for (auto* child : partList->getChildIterator())
        {
            if (! child->hasTagName ("score-part"))
                continue;

            ScorePart part;
            part.id = child->getStringAttribute ("id");
            part.name = child->getChildElementAllSubText ("part-name", part.id).trim();

            if (part.name.isEmpty())
                part.name = part.id;

            if (part.id.isNotEmpty())
                parts.push_back (std::move (part));
        }
    }

    auto* firstPart = score.getChildByName ("part");

    if (parts.empty() || firstPart == nullptr)
        return false;

    rebuildTiming (*firstPart);
    return ! measures.empty();
}

void ScoreDocument::rebuildTiming (juce::XmlElement& part)
{
    measures.clear();

    double divisions = 1.0;
    double tempo = 120.0;
    double seconds = 0.0;
    int beats = 4;
    int beatType = 4;

    for (auto* measureXml : part.getChildIterator())
    {
        if (! measureXml->hasTagName ("measure"))
            continue;

        double cursor = 0.0;
        double furthest = 0.0;
        double consumedQuarters = 0.0;
        double measureSeconds = 0.0;

        auto advance = [&] (double quarters)
        {
            if (quarters <= 0.0)
                return;

            measureSeconds += quarters * 60.0 / tempo;
            consumedQuarters += quarters;
        };

        for (auto* child : measureXml->getChildIterator())
        {
            if (child->hasTagName ("attributes"))
            {
                if (child->getChildByName ("divisions") != nullptr)
                    divisions = juce::jmax (1.0, child->getChildElementAllSubText ("divisions", "1").getDoubleValue());

                if (auto* time = child->getChildByName ("time"))
                {
                    beats = juce::jmax (1, time->getChildElementAllSubText ("beats", "4").getIntValue());
                    beatType = juce::jmax (1, time->getChildElementAllSubText ("beat-type", "4").getIntValue());
                }
            }
            else if (child->hasTagName ("direction") || child->hasTagName ("sound"))
            {
                const auto found = tempoFromElement (*child);

                if (found > 0.0)
                {
                    // Time already passed in this measure stays at the previous tempo.
                    const auto quartersHere = cursor / divisions;

                    if (quartersHere > consumedQuarters)
                        advance (quartersHere - consumedQuarters);

                    tempo = found;
                }
            }
            else if (child->hasTagName ("note"))
            {
                if (child->getChildByName ("chord") != nullptr || child->getChildByName ("grace") != nullptr)
                    continue;

                const auto duration = child->getChildElementAllSubText ("duration", "0").getDoubleValue();
                cursor += duration;
                furthest = juce::jmax (furthest, cursor);
            }
            else if (child->hasTagName ("backup"))
            {
                cursor -= child->getChildElementAllSubText ("duration", "0").getDoubleValue();
            }
            else if (child->hasTagName ("forward"))
            {
                cursor += child->getChildElementAllSubText ("duration", "0").getDoubleValue();
                furthest = juce::jmax (furthest, cursor);
            }
        }

        auto quarters = furthest / divisions;

        if (quarters <= 0.0)
            quarters = (double) beats * 4.0 / (double) beatType;

        if (quarters > consumedQuarters)
            advance (quarters - consumedQuarters);

        ScoreMeasure measure;
        measure.number = measureXml->getStringAttribute ("number", juce::String ((int) measures.size() + 1));
        measure.startSeconds = seconds;
        measure.durationSeconds = juce::jmax (0.001, measureSeconds);
        measures.push_back (measure);
        seconds += measure.durationSeconds;
    }
}
