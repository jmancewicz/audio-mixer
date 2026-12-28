#include "ScoreView.h"

namespace
{
    constexpr int pageGap = 8;
    constexpr int toolbarHeight = 32;
}

void ScorePagesComponent::setPages (const std::vector<ScorePage>* pagesToShow)
{
    pages = pagesToShow;
    auto width = 0;
    auto height = 0;

    if (pages != nullptr)
    {
        for (const auto& page : *pages)
        {
            width = juce::jmax (width, page.image.getWidth());
            height += page.image.getHeight() + pageGap;
        }
    }

    setSize (juce::jmax (1, width), juce::jmax (1, height));
    repaint();
}

void ScorePagesComponent::setHighlightedMeasure (int measureIndex)
{
    if (highlightedMeasure == measureIndex)
        return;

    highlightedMeasure = measureIndex;
    repaint();
}

void ScorePagesComponent::setLoopCoverage (LoopCoverage coverage)
{
    if (loopCoverage == coverage)
        return;

    loopCoverage = std::move (coverage);
    repaint();
}

juce::Rectangle<int> ScorePagesComponent::boundsOfMeasure (int measureIndex) const
{
    if (pages == nullptr)
        return {};

    auto y = 0;

    for (const auto& page : *pages)
    {
        for (const auto& measure : page.measures)
        {
            if (measure.index == measureIndex && ! measure.bounds.isEmpty())
                return measure.bounds.translated (0.0f, (float) y).getSmallestIntegerContainer();
        }

        y += page.image.getHeight() + pageGap;
    }

    return {};
}

int ScorePagesComponent::measureAt (juce::Point<float> position) const
{
    if (pages == nullptr)
        return -1;

    auto y = 0;
    auto nearest = -1;
    auto nearestDistance = std::numeric_limits<float>::max();

    for (const auto& page : *pages)
    {
        for (const auto& measure : page.measures)
        {
            if (measure.bounds.isEmpty())
                continue;

            const auto box = measure.bounds.translated (0.0f, (float) y);

            if (position.x < box.getX() || position.x >= box.getRight())
                continue;

            // Notes and stems reach above and below the staff lines.
            const auto distance = position.y < box.getY() ? box.getY() - position.y
                                : position.y > box.getBottom() ? position.y - box.getBottom()
                                : 0.0f;

            if (distance <= box.getHeight() && distance < nearestDistance)
            {
                nearest = measure.index;
                nearestDistance = distance;
            }
        }

        y += page.image.getHeight() + pageGap;
    }

    return nearest;
}

void ScorePagesComponent::mouseDown (const juce::MouseEvent& event)
{
    const auto& mods = event.mods;

    if (! mods.isLeftButtonDown() || mods.isCtrlDown() || mods.isCommandDown() || mods.isAltDown())
    {
        clickedMeasure = -1;
        return;
    }

    auto action = mods.isShiftDown() ? ScoreMeasureAction::extendLoop : ScoreMeasureAction::seek;

    if (action == ScoreMeasureAction::seek && event.getNumberOfClicks() > 1)
    {
        // The first click may have scrolled the score, so keep the measure it hit.
        action = ScoreMeasureAction::loop;
    }
    else
    {
        clickedMeasure = measureAt (event.position);
    }

    if (clickedMeasure >= 0 && onMeasureClicked != nullptr)
        onMeasureClicked (action, clickedMeasure);
}

void ScorePagesComponent::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xfff4f1ea));

    if (pages == nullptr)
        return;

    auto y = 0;

    for (const auto& page : *pages)
    {
        g.drawImageAt (page.image, 0, y);

        if (! loopCoverage.empty())
        {
            for (const auto& measure : page.measures)
            {
                const auto covered = loopCoverage.find (measure.index);

                if (covered == loopCoverage.end() || measure.bounds.isEmpty())
                    continue;

                const auto box = measure.bounds.translated (0.0f, (float) y);
                const auto region = box.withLeft (box.getX() + box.getWidth() * covered->second.getStart())
                                       .withRight (box.getX() + box.getWidth() * covered->second.getEnd());

                g.setColour (juce::Colour (0x553d8bfd));
                g.fillRect (region);
                g.setColour (juce::Colour (0xff3d8bfd));
                g.fillRect (region.withHeight (2.0f));
                g.fillRect (region.withTop (region.getBottom() - 2.0f));
            }
        }

        if (highlightedMeasure >= 0)
        {
            for (const auto& measure : page.measures)
            {
                if (measure.index != highlightedMeasure || measure.bounds.isEmpty())
                    continue;

                g.setColour (juce::Colour (0x55ff9f43));
                g.fillRect (measure.bounds.translated (0.0f, (float) y));
                g.setColour (juce::Colour (0xffff9f43));
                g.drawRect (measure.bounds.translated (0.0f, (float) y), 2.0f);
            }
        }

        y += page.image.getHeight() + pageGap;
    }
}

//==============================================================================
ScoreView::ScoreView()
{
    partLabel.setColour (juce::Label::textColourId, juce::Colours::white);
    measureLabel.setColour (juce::Label::textColourId, juce::Colours::white);
    statusLabel.setColour (juce::Label::textColourId, juce::Colour (0xffcccccc));
    addAndMakeVisible (partLabel);
    addAndMakeVisible (measureLabel);
    addAndMakeVisible (statusLabel);
    addAndMakeVisible (fileBox);
    addAndMakeVisible (partBox);
    addAndMakeVisible (measureBox);

    fileBox.onChange = [this]
    {
        const auto index = fileBox.getSelectedItemIndex();

        if (index >= 0 && index < scoreFiles.size() && document.load (scoreFiles[index]))
        {
            selectedPartId = document.getParts().front().id;
            alignmentMeasure = 0;
            rebuildPartList();
            rebuildMeasureList();
            renderSelectedPart();

            if (onSettingsChanged != nullptr)
                onSettingsChanged();
        }
    };

    partBox.onChange = [this]
    {
        const auto index = partBox.getSelectedItemIndex();

        if (index >= 0 && index < (int) document.getParts().size())
        {
            selectedPartId = document.getParts()[(size_t) index].id;
            renderSelectedPart();

            if (onSettingsChanged != nullptr)
                onSettingsChanged();
        }
    };

    measureBox.onChange = [this]
    {
        const auto index = measureBox.getSelectedItemIndex();

        if (index >= 0 && index != alignmentMeasure)
        {
            alignmentMeasure = index;

            if (onSettingsChanged != nullptr)
                onSettingsChanged();
        }
    };

    pageList.setMouseClickGrabsKeyboardFocus (false);
    pageList.onMeasureClicked = [this] (ScoreMeasureAction action, int measure)
    {
        if (onMeasureClicked != nullptr)
            onMeasureClicked (action, measure);
    };
    viewport.setMouseClickGrabsKeyboardFocus (false);
    viewport.setViewedComponent (&pageList, false);
    viewport.setScrollBarsShown (true, true);
    addAndMakeVisible (viewport);
}

bool ScoreView::loadFromDirectory (const juce::File& directory)
{
    clearScore();
    scoreFiles = ScoreDocument::findScores (directory);

    for (const auto& file : scoreFiles)
    {
        if (! document.load (file))
            continue;

        fileBox.clear (juce::dontSendNotification);

        for (int i = 0; i < scoreFiles.size(); ++i)
            fileBox.addItem (scoreFiles[i].getFileName(), i + 1);

        fileBox.setSelectedItemIndex (scoreFiles.indexOf (file), juce::dontSendNotification);
        fileBox.setVisible (scoreFiles.size() > 1);

        selectedPartId = document.getParts().front().id;
        alignmentMeasure = 0;
        rebuildPartList();
        rebuildMeasureList();
        renderSelectedPart();
        setVisible (true);
        return true;
    }

    setVisible (false);
    return false;
}

void ScoreView::clearScore()
{
    document.clear();
    pages.clear();
    selectedPartId.clear();
    alignmentMeasure = 0;
    highlightedMeasure = -1;
    havePlayhead = false;
    loopRange = {};
    pageList.setLoopCoverage ({});
    scoreFiles.clear();
    fileBox.clear (juce::dontSendNotification);
    partBox.clear (juce::dontSendNotification);
    measureBox.clear (juce::dontSendNotification);
    pageList.setPages (nullptr);
    setVisible (false);
}

juce::String ScoreView::getAlignmentMeasureNumber() const
{
    if (alignmentMeasure < 0 || alignmentMeasure >= (int) document.getMeasures().size())
        return {};

    return document.getMeasures()[(size_t) alignmentMeasure].number;
}

void ScoreView::setAlignmentMeasure (int measureIndex)
{
    if (document.getMeasures().empty())
        return;

    alignmentMeasure = juce::jlimit (0, (int) document.getMeasures().size() - 1, measureIndex);
    measureBox.setSelectedItemIndex (alignmentMeasure, juce::dontSendNotification);
}

void ScoreView::setAlignmentMeasureNumber (const juce::String& number)
{
    for (int i = 0; i < (int) document.getMeasures().size(); ++i)
    {
        if (document.getMeasures()[(size_t) i].number == number)
        {
            setAlignmentMeasure (i);
            return;
        }
    }
}

void ScoreView::setSelectedPartId (const juce::String& partId)
{
    for (int i = 0; i < (int) document.getParts().size(); ++i)
    {
        if (document.getParts()[(size_t) i].id == partId)
        {
            selectedPartId = partId;
            partBox.setSelectedItemIndex (i, juce::dontSendNotification);
            renderSelectedPart();
            return;
        }
    }
}

void ScoreView::setPlayhead (juce::int64 sample, juce::int64 alignmentSample, double sampleRate)
{
    if (! document.isLoaded() || sampleRate <= 0.0)
        return;

    lastSample = sample;
    lastAlignmentSample = alignmentSample;
    lastSampleRate = sampleRate;
    havePlayhead = true;

    const auto scoreTime = document.secondsAtMeasure (alignmentMeasure)
                         + (double) (sample - alignmentSample) / sampleRate;
    followMeasure (document.measureIndexAt (scoreTime));
}

void ScoreView::setLoop (juce::Range<juce::int64> loop)
{
    loopRange = loop;
    updateLoopCoverage();
}

void ScoreView::updateLoopCoverage()
{
    ScorePagesComponent::LoopCoverage coverage;

    if (! document.isLoaded() || ! havePlayhead || loopRange.isEmpty() || pages.empty())
    {
        pageList.setLoopCoverage ({});
        return;
    }

    std::vector<int> shown;

    for (const auto& page : pages)
        for (const auto& box : page.measures)
            shown.push_back (box.index);

    std::sort (shown.begin(), shown.end());

    if (shown.empty())
    {
        pageList.setLoopCoverage ({});
        return;
    }

    const auto ownerOf = [&] (int measure)
    {
        const auto next = std::upper_bound (shown.begin(), shown.end(), measure);
        return next == shown.begin() ? measure : *std::prev (next);
    };

    const auto& playback = document.getPlayback();

    for (size_t i = 0; i < playback.size();)
    {
        const auto owner = ownerOf (playback[i].measure);
        auto last = i;

        while (last + 1 < playback.size()
               && playback[last + 1].measure == playback[last].measure + 1
               && ownerOf (playback[last + 1].measure) == owner)
            ++last;

        const juce::Range<juce::int64> span (sampleAt (playback[i].startSeconds),
                                             sampleAt (playback[last].endSeconds));
        const auto overlap = span.getIntersectionWith (loopRange);

        if (! overlap.isEmpty())
        {
            const auto length = (double) span.getLength();
            const juce::Range<float> fraction ((float) ((double) (overlap.getStart() - span.getStart()) / length),
                                               (float) ((double) (overlap.getEnd() - span.getStart()) / length));
            const auto existing = coverage.find (owner);

            if (existing == coverage.end())
                coverage.emplace (owner, fraction);
            else
                existing->second = existing->second.getUnionWith (fraction);
        }

        i = last + 1;
    }

    pageList.setLoopCoverage (std::move (coverage));
}

void ScoreView::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff252930));
}

void ScoreView::resized()
{
    auto bounds = getLocalBounds().reduced (8, 4);
    auto toolbar = bounds.removeFromTop (toolbarHeight);

    if (fileBox.isVisible())
    {
        fileBox.setBounds (toolbar.removeFromLeft (160));
        toolbar.removeFromLeft (8);
    }

    partLabel.setBounds (toolbar.removeFromLeft (36));
    partBox.setBounds (toolbar.removeFromLeft (180));
    toolbar.removeFromLeft (12);
    measureLabel.setBounds (toolbar.removeFromLeft (96));
    measureBox.setBounds (toolbar.removeFromLeft (80));
    toolbar.removeFromLeft (12);
    statusLabel.setBounds (toolbar);

    bounds.removeFromTop (4);
    viewport.setBounds (bounds);

    // SVG pixel width is pageWidth * scale / 100, so this matches the viewport.
    const auto width = juce::jmax (800, viewport.getWidth() * 100 / ScoreRenderer::notationScale);

    if (document.isLoaded() && std::abs (width - pageWidth) > 40)
    {
        pageWidth = width;
        renderSelectedPart();
    }
}

void ScoreView::rebuildPartList()
{
    partBox.clear (juce::dontSendNotification);

    for (int i = 0; i < (int) document.getParts().size(); ++i)
        partBox.addItem (document.getParts()[(size_t) i].name, i + 1);

    partBox.setSelectedItemIndex (0, juce::dontSendNotification);
}

void ScoreView::rebuildMeasureList()
{
    measureBox.clear (juce::dontSendNotification);

    for (int i = 0; i < (int) document.getMeasures().size(); ++i)
        measureBox.addItem (document.getMeasures()[(size_t) i].number, i + 1);

    measureBox.setSelectedItemIndex (alignmentMeasure, juce::dontSendNotification);
}

void ScoreView::renderSelectedPart()
{
    pages.clear();
    highlightedMeasure = -1;

    if (! document.isLoaded() || selectedPartId.isEmpty())
    {
        pageList.setPages (nullptr);
        return;
    }

    if (! renderer.isReady())
    {
        statusLabel.setText ("Score fonts not found", juce::dontSendNotification);
        pageList.setPages (nullptr);
        return;
    }

    pages = renderer.render (document.musicXmlForPart (selectedPartId), pageWidth);
    pageList.setPages (&pages);
    pageList.setHighlightedMeasure (-1);
    statusLabel.setText (pages.empty() ? "Could not engrave this part" : juce::String(),
                         juce::dontSendNotification);

    if (havePlayhead)
        setPlayhead (lastSample, lastAlignmentSample, lastSampleRate);

    updateLoopCoverage();
}

int ScoreView::shownMeasure (int measureIndex) const
{
    // Measures folded into a multi-measure rest share that rest's box.
    auto shown = -1;

    for (const auto& page : pages)
        for (const auto& box : page.measures)
            if (box.index <= measureIndex && box.index > shown)
                shown = box.index;

    return shown >= 0 ? shown : measureIndex;
}

juce::int64 ScoreView::sampleAt (double scoreSeconds) const
{
    const auto offset = (scoreSeconds - document.secondsAtMeasure (alignmentMeasure)) * lastSampleRate;

    // Round up so the start of a measure is never read back as the one before it.
    return lastAlignmentSample + (juce::int64) std::ceil (offset - 1.0e-6);
}

std::optional<juce::Range<juce::int64>> ScoreView::samplesOfMeasure (int measureIndex,
                                                                    juce::Range<juce::int64> near) const
{
    if (! document.isLoaded() || ! havePlayhead || measureIndex < 0)
        return {};

    auto nextShown = pages.empty() ? measureIndex + 1 : (int) document.getMeasures().size();

    for (const auto& page : pages)
        for (const auto& box : page.measures)
            if (box.index > measureIndex && box.index < nextShown)
                nextShown = box.index;

    const auto& playback = document.getPlayback();
    std::optional<juce::Range<juce::int64>> best;
    auto bestDistance = std::numeric_limits<juce::int64>::max();

    for (size_t i = 0; i < playback.size(); ++i)
    {
        if (playback[i].measure != measureIndex)
            continue;

        auto last = i;

        while (last + 1 < playback.size()
               && playback[last + 1].measure == playback[last].measure + 1
               && playback[last + 1].measure < nextShown)
            ++last;

        const juce::Range<juce::int64> span (sampleAt (playback[i].startSeconds),
                                             sampleAt (playback[last].endSeconds));
        auto distance = juce::jmax<juce::int64> (0, span.getStart() - near.getEnd(),
                                                 near.getStart() - span.getEnd());

        if (span.getEnd() == near.getStart())
            distance = 1;

        if (distance < bestDistance)
        {
            best = span;
            bestDistance = distance;
        }
    }

    return best;
}

std::optional<juce::Range<juce::int64>> ScoreView::samplesOfMeasureAt (juce::int64 sample) const
{
    if (! document.isLoaded() || ! havePlayhead)
        return {};

    const auto scoreTime = document.secondsAtMeasure (alignmentMeasure)
                         + (double) (sample - lastAlignmentSample) / lastSampleRate;
    const auto measure = document.measureIndexAt (scoreTime);

    if (measure < 0)
        return {};

    return samplesOfMeasure (shownMeasure (measure), { sample, sample });
}

void ScoreView::followMeasure (int measureIndex)
{
    if (measureIndex < 0)
        return;

    measureIndex = shownMeasure (measureIndex);

    if (measureIndex != highlightedMeasure)
    {
        highlightedMeasure = measureIndex;
        pageList.setHighlightedMeasure (measureIndex);
    }

    const auto bounds = pageList.boundsOfMeasure (measureIndex);

    if (bounds.isEmpty())
        return;

    const auto view = viewport.getViewArea();

    if (! view.contains (bounds))
        viewport.setViewPosition (bounds.getX(), juce::jmax (0, bounds.getCentreY() - view.getHeight() / 2));
}
