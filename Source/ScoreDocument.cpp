#include "ScoreDocument.h"

#include <algorithm>
#include <map>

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

    double writtenQuarters (const juce::XmlElement& note)
    {
        const auto type = note.getChildElementAllSubText ("type", {}).trim();
        double quarters = 0.0;

        if (type == "whole") quarters = 4.0;
        else if (type == "half") quarters = 2.0;
        else if (type == "quarter") quarters = 1.0;
        else if (type == "eighth") quarters = 0.5;
        else if (type == "16th") quarters = 0.25;
        else if (type == "32nd") quarters = 0.125;
        else if (type == "64th") quarters = 0.0625;
        else return 0.0;

        auto dot = quarters * 0.5;

        for (auto* child : note.getChildWithTagNameIterator ("dot"))
        {
            juce::ignoreUnused (child);
            quarters += dot;
            dot *= 0.5;
        }

        if (auto* modification = note.getChildByName ("time-modification"))
        {
            const auto actual = modification->getChildElementAllSubText ("actual-notes", "1").getDoubleValue();
            const auto normal = modification->getChildElementAllSubText ("normal-notes", "1").getDoubleValue();

            if (actual > 0.0 && normal > 0.0)
                quarters *= normal / actual;
        }

        return quarters;
    }

    // Guitar Pro takes the time for a grace note out of the neighbouring note's
    // duration, which leaves the measure's summed durations short of the meter.
    // Returns the largest amount of time, in quarters, taken from any one voice.
    double quartersTakenByGraceNotes (const juce::XmlElement& measure, double divisions)
    {
        std::vector<const juce::XmlElement*> notes;

        for (auto* note : measure.getChildWithTagNameIterator ("note"))
            if (note->getChildByName ("chord") == nullptr)
                notes.push_back (note);

        const auto isGrace = [&] (int index)
        {
            return index >= 0 && index < (int) notes.size()
                && notes[(size_t) index]->getChildByName ("grace") != nullptr;
        };

        std::map<juce::String, double> taken;

        for (int i = 0; i < (int) notes.size(); ++i)
        {
            if (isGrace (i) || ! (isGrace (i - 1) || isGrace (i + 1)))
                continue;

            const auto& note = *notes[(size_t) i];
            const auto written = writtenQuarters (note);
            const auto played = note.getChildElementAllSubText ("duration", "0").getDoubleValue() / divisions;

            if (written > played)
                taken[note.getChildElementAllSubText ("voice", "1").trim()] += written - played;
        }

        auto most = 0.0;

        for (const auto& [voice, quarters] : taken)
            most = juce::jmax (most, quarters);

        return most;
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
        if (auto* sound = element.getChildByName ("sound"))
        {
            const auto tempo = sound->getDoubleAttribute ("tempo", 0.0);

            if (tempo > 0.0)
                return tempo;
        }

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

    struct BarMarks
    {
        bool forwardRepeat = false;
        bool backwardRepeat = false;
        int repeatTimes = 0;
        bool endingStart = false;
        bool endingStop = false;
        std::vector<int> endingPasses;
    };

    struct Ending
    {
        int first = 0;
        int last = 0;
        std::vector<int> passes;

        bool includes (int pass) const
        {
            return std::find (passes.begin(), passes.end(), pass) != passes.end();
        }

        int lowest() const { return *std::min_element (passes.begin(), passes.end()); }
        int highest() const { return *std::max_element (passes.begin(), passes.end()); }
    };

    std::vector<int> parseEndingPasses (const juce::String& text)
    {
        std::vector<int> passes;
        auto tokens = juce::StringArray::fromTokens (text, ",;+&/ ", {});
        tokens.removeEmptyStrings();

        for (const auto& token : tokens)
        {
            const auto low = token.getIntValue();

            if (low <= 0)
                continue;

            auto high = low;

            if (token.containsChar ('-'))
                high = juce::jmax (low, token.fromFirstOccurrenceOf ("-", false, false).getIntValue());

            for (int pass = low; pass <= juce::jmin (high, 64); ++pass)
                passes.push_back (pass);
        }

        return passes;
    }

    void readBarMarks (const juce::XmlElement& measure, BarMarks& marks)
    {
        for (auto* barline : measure.getChildWithTagNameIterator ("barline"))
        {
            if (auto* repeat = barline->getChildByName ("repeat"))
            {
                const auto direction = repeat->getStringAttribute ("direction");

                if (direction == "forward")
                {
                    marks.forwardRepeat = true;
                }
                else if (direction == "backward")
                {
                    marks.backwardRepeat = true;
                    marks.repeatTimes = juce::jmax (marks.repeatTimes, repeat->getIntAttribute ("times", 0));
                }
            }

            for (auto* ending : barline->getChildWithTagNameIterator ("ending"))
            {
                const auto type = ending->getStringAttribute ("type");

                if (type == "start")
                {
                    marks.endingStart = true;

                    if (marks.endingPasses.empty())
                        marks.endingPasses = parseEndingPasses (ending->getStringAttribute ("number"));

                    if (marks.endingPasses.empty())
                        marks.endingPasses = parseEndingPasses (ending->getAllSubText());
                }
                else if (type == "stop" || type == "discontinue")
                {
                    marks.endingStop = true;
                }
            }
        }
    }

    bool hasBackwardRepeat (const std::vector<BarMarks>& marks, const Ending& ending)
    {
        for (int m = ending.first; m <= ending.last; ++m)
            if (marks[(size_t) m].backwardRepeat)
                return true;

        return false;
    }

    /** Whether next continues the same set of endings as previous. */
    bool sameEndingSet (const std::vector<BarMarks>& marks, const Ending& previous, const Ending& next)
    {
        if (next.first != previous.last + 1 || marks[(size_t) next.first].forwardRepeat)
            return false;

        if (next.lowest() <= previous.lowest() && ! hasBackwardRepeat (marks, previous))
            return false;

        return next.highest() > previous.highest() || next.lowest() > previous.lowest();
    }

    std::vector<Ending> collectEndings (const std::vector<BarMarks>& marks)
    {
        std::vector<Ending> endings;
        const auto count = (int) marks.size();
        auto nextPass = 1;

        for (int i = 0; i < count; ++i)
        {
            const auto& mark = marks[(size_t) i];

            if (! mark.endingStart)
                continue;

            if (endings.empty() || endings.back().last != i - 1)
                nextPass = 1;

            Ending ending;
            ending.first = i;
            ending.last = i;
            ending.passes = mark.endingPasses;

            if (ending.passes.empty())
                ending.passes.push_back (nextPass);

            nextPass = ending.highest() + 1;

            auto repeatAt = -1;

            for (int j = i; j < count; ++j)
            {
                const auto& later = marks[(size_t) j];

                if (j > i && (later.endingStart || later.forwardRepeat))
                {
                    if (repeatAt < 0 && later.endingStart && ! later.forwardRepeat)
                        ending.last = j - 1;

                    break;
                }

                if (later.endingStop)
                {
                    ending.last = j;
                    break;
                }

                if (later.backwardRepeat)
                {
                    repeatAt = j;
                    ending.last = j;
                    break;
                }
            }

            // A repeated start for the same ending continues that ending.
            if (! endings.empty() && endings.back().last + 1 == ending.first
                && endings.back().passes == ending.passes && ! hasBackwardRepeat (marks, endings.back()))
            {
                endings.back().last = ending.last;
            }
            else
            {
                endings.push_back (ending);
            }

            i = ending.last;
        }

        // An ending bracket that stops short of its repeat still covers up to that repeat.
        for (size_t e = 0; e + 1 < endings.size(); ++e)
        {
            auto& ending = endings[e];
            const auto& next = endings[e + 1];

            if (next.first <= ending.last + 1 || hasBackwardRepeat (marks, ending) || next.lowest() <= ending.lowest())
                continue;

            auto repeatAt = -1;

            for (int m = ending.last + 1; m < next.first; ++m)
            {
                if (marks[(size_t) m].forwardRepeat)
                {
                    repeatAt = -1;
                    break;
                }

                if (marks[(size_t) m].backwardRepeat)
                {
                    repeatAt = m;
                    break;
                }
            }

            if (repeatAt >= 0 && repeatAt == next.first - 1)
                ending.last = repeatAt;
        }

        return endings;
    }

    struct RepeatSection
    {
        int start = 0;
        int limit = 0;
        int pass = 1;
        int passes = 2;
        int firstEnding = -1;
        int lastEnding = -1;

        bool owns (int ending) const { return firstEnding >= 0 && ending >= firstEnding && ending <= lastEnding; }
    };

    /** Finds the repeat section that begins at start. Returns false when nothing closes it. */
    bool findRepeatSection (int start, const std::vector<BarMarks>& marks, const std::vector<Ending>& endings,
                            const std::vector<int>& endingAt, RepeatSection& section)
    {
        const auto count = (int) marks.size();

        for (int i = start; i < count; ++i)
        {
            const auto& mark = marks[(size_t) i];

            if (i > start && mark.forwardRepeat)
            {
                RepeatSection inner;

                if (findRepeatSection (i, marks, endings, endingAt, inner))
                {
                    i = inner.limit;
                    continue;
                }
            }

            if (! mark.backwardRepeat)
                continue;

            section = {};
            section.start = start;
            section.limit = i;
            section.passes = mark.repeatTimes > 0 ? mark.repeatTimes : 2;

            const auto endingIndex = endingAt[(size_t) i];

            if (endingIndex >= 0)
            {
                auto firstEnding = endingIndex;

                while (firstEnding > 0 && endings[(size_t) firstEnding - 1].first >= start
                       && sameEndingSet (marks, endings[(size_t) firstEnding - 1], endings[(size_t) firstEnding]))
                    --firstEnding;

                auto lastEnding = endingIndex;

                while (lastEnding + 1 < (int) endings.size()
                       && sameEndingSet (marks, endings[(size_t) lastEnding], endings[(size_t) lastEnding + 1]))
                    ++lastEnding;

                section.firstEnding = firstEnding;
                section.lastEnding = lastEnding;
                section.limit = endings[(size_t) lastEnding].last;

                auto highestEnding = 0;

                for (int e = firstEnding; e <= lastEnding; ++e)
                    highestEnding = juce::jmax (highestEnding, endings[(size_t) e].highest());

                section.passes = highestEnding > 1 ? highestEnding : juce::jmax (2, mark.repeatTimes);
            }

            section.passes = juce::jlimit (1, 64, section.passes);
            return true;
        }

        return false;
    }

    bool playsEnding (const RepeatSection& section, const std::vector<Ending>& endings, int endingIndex)
    {
        for (int e = section.firstEnding; e <= section.lastEnding; ++e)
            if (endings[(size_t) e].includes (section.pass))
                return endings[(size_t) endingIndex].includes (section.pass);

        // No ending names this pass. A lone first ending is only played once.
        if (section.firstEnding == section.lastEnding && endings[(size_t) endingIndex].includes (1))
            return false;

        const auto offset = juce::jmin (section.pass - 1, section.lastEnding - section.firstEnding);
        return endingIndex == section.firstEnding + offset;
    }

    std::vector<int> performanceOrder (const std::vector<BarMarks>& marks)
    {
        const auto count = (int) marks.size();
        const auto endings = collectEndings (marks);
        std::vector<int> endingAt ((size_t) count, -1);

        for (int e = 0; e < (int) endings.size(); ++e)
            for (int m = endings[(size_t) e].first; m <= endings[(size_t) e].last; ++m)
                endingAt[(size_t) m] = e;

        std::vector<int> order;
        std::vector<RepeatSection> stack;
        auto implicitStart = 0;
        auto i = 0;
        auto jumpedBack = false;
        const auto maxSteps = (size_t) count * 64 + 64;

        auto openSection = [&] (int start)
        {
            RepeatSection section;

            if (! findRepeatSection (start, marks, endings, endingAt, section))
                return false;

            stack.push_back (section);
            return true;
        };

        auto closeSection = [&]
        {
            implicitStart = stack.back().limit + 1;
            stack.pop_back();
        };

        while (i < count && order.size() < maxSteps)
        {
            while (! stack.empty() && i > stack.back().limit)
                closeSection();

            const auto& mark = marks[(size_t) i];

            if (! jumpedBack)
            {
                // Entering a section's first bar from the bar before it always starts on the first pass.
                while (! stack.empty() && stack.back().start >= i)
                    stack.pop_back();

                if (mark.forwardRepeat)
                    openSection (i);
            }

            jumpedBack = false;
            const auto endingIndex = endingAt[(size_t) i];

            if (endingIndex >= 0)
            {
                const auto& ending = endings[(size_t) endingIndex];

                if (stack.empty() && ending.first == i)
                {
                    RepeatSection section;

                    if (findRepeatSection (implicitStart, marks, endings, endingAt, section)
                        && section.owns (endingIndex))
                        stack.push_back (section);
                }

                if (! stack.empty() && stack.back().owns (endingIndex)
                    && ! playsEnding (stack.back(), endings, endingIndex))
                {
                    i = ending.last + 1;
                    continue;
                }
            }

            order.push_back (i);

            if (mark.backwardRepeat)
            {
                if (stack.empty())
                    openSection (implicitStart);

                if (! stack.empty())
                {
                    auto& section = stack.back();

                    if (section.pass < section.passes)
                    {
                        ++section.pass;
                        i = section.start;
                        jumpedBack = true;
                        continue;
                    }

                    if (i >= section.limit)
                        closeSection();
                }
            }

            ++i;
        }

        return order;
    }

    bool isPercussionPart (const juce::XmlElement* scorePart, const juce::XmlElement& part)
    {
        if (scorePart != nullptr)
        {
            for (auto* midi : scorePart->getChildWithTagNameIterator ("midi-instrument"))
            {
                if (midi->getChildByName ("midi-unpitched") != nullptr
                    || midi->getChildElementAllSubText ("midi-channel", {}).trim() == "10")
                    return true;
            }

            auto names = scorePart->getChildElementAllSubText ("part-name", {});

            for (auto* instrument : scorePart->getChildWithTagNameIterator ("score-instrument"))
            {
                const auto sound = instrument->getChildElementAllSubText ("instrument-sound", {}).trim();

                if (sound.startsWith ("drum.") || sound.startsWith ("metal.") || sound.startsWith ("wood."))
                    return true;

                names << " " << instrument->getChildElementAllSubText ("instrument-name", {});
            }

            for (const auto* word : { "drum", "percussion", "snare" })
                if (names.containsIgnoreCase (word))
                    return true;
        }

        for (auto* measure : part.getChildWithTagNameIterator ("measure"))
        {
            for (auto* child : measure->getChildIterator())
            {
                if (child->hasTagName ("note") && child->getChildByName ("unpitched") != nullptr)
                    return true;

                if (child->hasTagName ("attributes"))
                    for (auto* clef : child->getChildWithTagNameIterator ("clef"))
                        if (clef->getChildElementAllSubText ("sign", {}).trim() == "percussion")
                            return true;
            }
        }

        return false;
    }

    void removeChildren (juce::XmlElement& parent, const char* tag)
    {
        while (auto* child = parent.getChildByName (tag))
            parent.removeChildElement (child, true);
    }

    void setChildText (juce::XmlElement& parent, const char* tag, const char* text)
    {
        auto* child = parent.getChildByName (tag);

        if (child == nullptr)
            child = parent.createNewChildElement (tag);

        child->deleteAllTextElements();
        child->addTextElement (text);
    }

    bool hasSlur (const juce::XmlElement& note, const char* type)
    {
        if (auto* notations = note.getChildByName ("notations"))
            for (auto* slur : notations->getChildWithTagNameIterator ("slur"))
                if (slur->getStringAttribute ("type") == type)
                    return true;

        return false;
    }

    void addSlur (juce::XmlElement& note, const char* type)
    {
        auto* notations = note.getChildByName ("notations");

        if (notations == nullptr)
            notations = note.createNewChildElement ("notations");

        auto* slur = new juce::XmlElement ("slur");
        slur->setAttribute ("type", type);
        slur->setAttribute ("number", 16);
        notations->prependChildElement (slur);
    }

    // Each event is one grace note or grace chord; the first element leads it.
    using GraceGroup = std::vector<std::vector<juce::XmlElement*>>;

    void engraveDrumOrnament (const GraceGroup& group, juce::XmlElement* principal)
    {
        const auto isFlam = group.size() == 1;

        for (size_t i = 0; i < group.size(); ++i)
        {
            for (auto* note : group[i])
            {
                note->getChildByName ("grace")->setAttribute ("slash", isFlam ? "yes" : "no");
                setChildText (*note, "type", isFlam ? "eighth" : "16th");
                removeChildren (*note, "dot");
                removeChildren (*note, "time-modification");
                removeChildren (*note, "beam");

                if (auto* notations = note->getChildByName ("notations"))
                    removeChildren (*notations, "tuplet");
            }

            if (isFlam)
                continue;

            const auto* value = i == 0 ? "begin" : (i + 1 == group.size() ? "end" : "continue");
            auto* lead = group[i].front();

            for (int number = 1; number <= 2; ++number)
            {
                auto* beam = lead->createNewChildElement ("beam");
                beam->setAttribute ("number", number);
                beam->addTextElement (value);
            }
        }

        auto* first = group.front().front();

        if (principal == nullptr || principal->getChildByName ("rest") != nullptr)
            return;

        for (const auto& event : group)
            for (auto* note : event)
                if (hasSlur (*note, "start"))
                    return;

        addSlur (*first, "start");
        addSlur (*principal, "stop");
    }

    // Guitar Pro and others export drum flams and ruffs as 32nd grace notes.
    // Draw them conventionally: a slashed eighth for a flam and beamed
    // sixteenths for a ruff, slurred into the note they ornament.
    void engraveDrumOrnaments (juce::XmlElement& part)
    {
        for (auto* measure : part.getChildWithTagNameIterator ("measure"))
        {
            GraceGroup group;
            juce::String voice;

            for (auto* child : measure->getChildIterator())
            {
                if (child->hasTagName ("backup") || child->hasTagName ("forward"))
                {
                    if (! group.empty())
                        engraveDrumOrnament (group, nullptr);

                    group.clear();
                    continue;
                }

                if (! child->hasTagName ("note"))
                    continue;

                const auto noteVoice = child->getChildElementAllSubText ("voice", "1").trim();

                if (! group.empty() && noteVoice != voice)
                {
                    engraveDrumOrnament (group, nullptr);
                    group.clear();
                }

                if (child->getChildByName ("grace") != nullptr)
                {
                    if (! group.empty() && child->getChildByName ("chord") != nullptr)
                        group.back().push_back (child);
                    else
                        group.push_back ({ child });

                    voice = noteVoice;
                }
                else if (! group.empty())
                {
                    engraveDrumOrnament (group, child);
                    group.clear();
                }
            }

            if (! group.empty())
                engraveDrumOrnament (group, nullptr);
        }
    }

    void removeKeySignatures (juce::XmlElement& part)
    {
        for (auto* measure : part.getChildWithTagNameIterator ("measure"))
            for (auto* attributes : measure->getChildWithTagNameIterator ("attributes"))
                removeChildren (*attributes, "key");
    }

    juce::String annotationText (const juce::XmlElement& directionType)
    {
        juce::String text;

        for (auto* child : directionType.getChildIterator())
        {
            if (child->isTextElement())
                continue;

            if (! child->hasTagName ("words") && ! child->hasTagName ("rehearsal"))
                return {};

            text << child->getAllSubText();
        }

        return text.trim();
    }

    // Guitar Pro can write the same annotation once for each voice or staff.
    void removeRepeatedAnnotations (juce::XmlElement& part)
    {
        for (auto* measure : part.getChildWithTagNameIterator ("measure"))
        {
            std::vector<std::pair<double, juce::String>> seen;
            std::vector<juce::XmlElement*> emptied;
            double cursor = 0.0;

            for (auto* child : measure->getChildIterator())
            {
                if (child->hasTagName ("note"))
                {
                    if (child->getChildByName ("chord") == nullptr && child->getChildByName ("grace") == nullptr)
                        cursor += child->getChildElementAllSubText ("duration", "0").getDoubleValue();
                }
                else if (child->hasTagName ("backup"))
                {
                    cursor -= child->getChildElementAllSubText ("duration", "0").getDoubleValue();
                }
                else if (child->hasTagName ("forward"))
                {
                    cursor += child->getChildElementAllSubText ("duration", "0").getDoubleValue();
                }
                else if (child->hasTagName ("direction"))
                {
                    const auto position = cursor + child->getChildElementAllSubText ("offset", "0").getDoubleValue();
                    auto removed = false;

                    for (int i = child->getNumChildElements(); --i >= 0;)
                    {
                        auto* type = child->getChildElement (i);

                        if (! type->hasTagName ("direction-type"))
                            continue;

                        const auto text = annotationText (*type);

                        if (text.isEmpty())
                            continue;

                        const std::pair<double, juce::String> key { position, text };

                        if (std::find (seen.begin(), seen.end(), key) != seen.end())
                        {
                            child->removeChildElement (type, true);
                            removed = true;
                        }
                        else
                        {
                            seen.push_back (key);
                        }
                    }

                    if (removed && child->getChildByName ("direction-type") == nullptr)
                        emptied.push_back (child);
                }
            }

            for (auto* direction : emptied)
            {
                if (auto* sound = direction->getChildByName ("sound"))
                {
                    direction->removeChildElement (sound, false);
                    measure->replaceChildElement (direction, sound);
                }
                else
                {
                    measure->removeChildElement (direction, true);
                }
            }
        }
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
    playback.clear();
    loaded = false;
}

juce::String ScoreDocument::musicXmlForPart (const juce::String& partId) const
{
    if (document == nullptr)
        return {};

    auto copy = std::make_unique<juce::XmlElement> (*document);

    for (auto* candidate : copy->getChildWithTagNameIterator ("part"))
    {
        if (candidate->getStringAttribute ("id") != partId)
            continue;

        auto* partList = copy->getChildByName ("part-list");
        auto* scorePart = partList != nullptr ? partList->getChildByAttribute ("id", partId) : nullptr;

        if (isPercussionPart (scorePart, *candidate))
        {
            engraveDrumOrnaments (*candidate);
            removeKeySignatures (*candidate);
        }

        removeRepeatedAnnotations (*candidate);

        break;
    }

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

    auto* part = copy->getChildByName ("part");

    if (part == nullptr)
        return {};

    // Tag each measure so the engraved boxes map back to written measures.
    auto index = 0;

    for (auto* measure : part->getChildWithTagNameIterator ("measure"))
        measure->setAttribute ("id", "am-measure-" + juce::String (index++));

    return copy->toString();
}

int ScoreDocument::measureIndexAt (double secondsFromScoreStart) const
{
    if (playback.empty())
        return -1;

    if (secondsFromScoreStart < 0.0)
        return -1;

    const auto step = std::upper_bound (playback.begin(), playback.end(), secondsFromScoreStart,
                                        [] (double time, const PlaybackStep& candidate)
                                        {
                                            return time < candidate.endSeconds;
                                        });

    return step != playback.end() ? step->measure : playback.back().measure;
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

    rebuildTiming (score, *firstPart);
    return ! measures.empty();
}

void ScoreDocument::rebuildTiming (juce::XmlElement& score, juce::XmlElement& part)
{
    measures.clear();
    playback.clear();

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
        const auto meterQuarters = (double) beats * 4.0 / (double) beatType;

        if (quarters <= 0.0)
            quarters = meterQuarters;
        else if (quarters < meterQuarters)
            quarters = juce::jmin (meterQuarters, quarters + quartersTakenByGraceNotes (*measureXml, divisions));

        if (quarters > consumedQuarters)
            advance (quarters - consumedQuarters);

        ScoreMeasure measure;
        measure.number = measureXml->getStringAttribute ("number", juce::String ((int) measures.size() + 1));
        measure.startSeconds = seconds;
        measure.durationSeconds = juce::jmax (0.001, measureSeconds);
        measures.push_back (measure);
        seconds += measure.durationSeconds;
    }

    std::vector<BarMarks> marks (measures.size());

    for (auto* anyPart : score.getChildWithTagNameIterator ("part"))
    {
        size_t index = 0;

        for (auto* measureXml : anyPart->getChildWithTagNameIterator ("measure"))
        {
            if (index >= marks.size())
                break;

            readBarMarks (*measureXml, marks[index++]);
        }
    }

    std::vector<bool> seen (measures.size(), false);
    seconds = 0.0;

    for (auto index : performanceOrder (marks))
    {
        auto& measure = measures[(size_t) index];
        PlaybackStep step;
        step.measure = index;
        step.startSeconds = seconds;
        step.endSeconds = seconds + measure.durationSeconds;
        playback.push_back (step);

        if (! seen[(size_t) index])
        {
            measure.startSeconds = seconds;
            seen[(size_t) index] = true;
        }

        seconds = step.endSeconds;
    }

    // A measure that is never played aligns with the next measure that is.
    auto following = seconds;

    for (auto index = (int) measures.size(); --index >= 0;)
    {
        auto& measure = measures[(size_t) index];

        if (seen[(size_t) index])
            following = measure.startSeconds;
        else
            measure.startSeconds = following;
    }
}
