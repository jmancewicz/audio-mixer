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

void ScorePagesComponent::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xfff4f1ea));

    if (pages == nullptr)
        return;

    auto y = 0;

    for (const auto& page : *pages)
    {
        g.drawImageAt (page.image, 0, y);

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
}

void ScoreView::followMeasure (int measureIndex)
{
    if (measureIndex < 0)
        return;

    // Measures folded into a multi-measure rest share that rest's box.
    auto shown = -1;

    for (const auto& page : pages)
        for (const auto& box : page.measures)
            if (box.index <= measureIndex && box.index > shown)
                shown = box.index;

    if (shown >= 0)
        measureIndex = shown;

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
