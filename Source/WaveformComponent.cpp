#include "WaveformComponent.h"

#include <cmath>

namespace
{
    const auto backgroundColour = juce::Colour (0xff15181d);
    const auto pastEndColour = juce::Colour (0xff0e1013);
    const auto centreLineColour = juce::Colour (0xff2a2f38);
    const auto waveColour = juce::Colour (0xff57c2f5);
    const auto waveDimmedColour = juce::Colour (0xff3c4a56);
    const auto selectionFillColour = juce::Colour (0x33ffd479);
    const auto selectionEdgeColour = juce::Colour (0xffffd479);
    const auto playheadColour = juce::Colour (0xffff4d4d);

    constexpr float dragThresholdPixels = 3.0f;
}

WaveformComponent::WaveformComponent()
{
    setWantsKeyboardFocus (false);
    setMouseCursor (juce::MouseCursor::IBeamCursor);
}

void WaveformComponent::setTrack (MixerTrack* trackToDraw, juce::int64 lengthOfTimeline)
{
    track = trackToDraw;
    timelineLength = lengthOfTimeline;
    renderWaveformImage();
    repaint();
}

void WaveformComponent::setDimmed (bool shouldBeDimmed)
{
    if (dimmed == shouldBeDimmed)
        return;

    dimmed = shouldBeDimmed;
    renderWaveformImage();
    repaint();
}

//==============================================================================
juce::int64 WaveformComponent::xToSample (float x) const
{
    if (getWidth() <= 0)
        return 0;

    const auto proportion = juce::jlimit (0.0, 1.0, (double) x / (double) getWidth());
    return (juce::int64) std::llround (proportion * (double) timelineLength);
}

float WaveformComponent::sampleToX (juce::int64 samplePosition) const
{
    if (timelineLength <= 0)
        return 0.0f;

    const auto proportion = (double) samplePosition / (double) timelineLength;
    return (float) (juce::jlimit (0.0, 1.0, proportion) * (double) getWidth());
}

void WaveformComponent::setPlayheadSample (juce::int64 samplePosition)
{
    if (playheadSample == samplePosition)
        return;

    const auto previousX = playheadX;
    playheadSample = samplePosition;
    playheadX = sampleToX (samplePosition);

    const auto from = (int) std::floor (juce::jmin (previousX, playheadX)) - 2;
    const auto to = (int) std::ceil (juce::jmax (previousX, playheadX)) + 2;

    repaint (from, 0, to - from, getHeight());
}

void WaveformComponent::setSelection (bool hasSelection, juce::int64 start, juce::int64 end)
{
    if (selectionActive == hasSelection && selectionStart == start && selectionEnd == end)
        return;

    selectionActive = hasSelection;
    selectionStart = start;
    selectionEnd = end;
    repaint();
}

//==============================================================================
void WaveformComponent::resized()
{
    playheadX = sampleToX (playheadSample);
    renderWaveformImage();
}

void WaveformComponent::renderWaveformImage()
{
    const auto width = getWidth();
    const auto height = getHeight();

    if (width <= 0 || height <= 0)
    {
        waveformImage = {};
        return;
    }

    waveformImage = juce::Image (juce::Image::ARGB, width, height, false);
    juce::Graphics g (waveformImage);

    g.setColour (backgroundColour);
    g.fillAll();

    if (track == nullptr || timelineLength <= 0)
        return;

    const auto trackLength = (juce::int64) track->audio.getNumSamples();
    const auto trackEndX = (int) std::ceil (sampleToX (trackLength));

    if (trackEndX < width)
    {
        g.setColour (pastEndColour);
        g.fillRect (trackEndX, 0, width - trackEndX, height);
    }

    const auto centreY = (float) height * 0.5f;
    g.setColour (centreLineColour);
    g.fillRect (0.0f, centreY, (float) width, 1.0f);

    const auto numBins = (juce::int64) track->peakMax.size();

    if (numBins <= 0 || trackLength <= 0)
        return;

    g.setColour (dimmed ? waveDimmedColour : waveColour);

    const auto halfHeight = centreY * 0.94f;

    for (int x = 0; x < juce::jmin (width, trackEndX); ++x)
    {
        const auto firstSample = xToSample ((float) x);
        const auto lastSample = xToSample ((float) (x + 1));

        auto firstBin = juce::jlimit<juce::int64> (0, numBins - 1, firstSample * numBins / trackLength);
        auto lastBin = juce::jlimit<juce::int64> (firstBin + 1, numBins, lastSample * numBins / trackLength + 1);

        auto low = 0.0f;
        auto high = 0.0f;

        for (auto bin = firstBin; bin < lastBin; ++bin)
        {
            low = juce::jmin (low, track->peakMin[(size_t) bin]);
            high = juce::jmax (high, track->peakMax[(size_t) bin]);
        }

        const auto top = centreY - high * halfHeight;
        const auto bottom = centreY - low * halfHeight;

        g.fillRect ((float) x, top, 1.0f, juce::jmax (1.0f, bottom - top));
    }
}

void WaveformComponent::paint (juce::Graphics& g)
{
    if (waveformImage.isValid())
        g.drawImageAt (waveformImage, 0, 0);
    else
        g.fillAll (backgroundColour);

    const auto height = (float) getHeight();

    if (selectionActive)
    {
        const auto from = sampleToX (selectionStart);
        const auto to = sampleToX (selectionEnd);

        g.setColour (selectionFillColour);
        g.fillRect (from, 0.0f, juce::jmax (1.0f, to - from), height);

        g.setColour (selectionEdgeColour);
        g.fillRect (from, 0.0f, 1.0f, height);
        g.fillRect (to - 1.0f, 0.0f, 1.0f, height);
    }

    g.setColour (playheadColour);
    g.fillRect (playheadX - 0.5f, 0.0f, 1.5f, height);
}

//==============================================================================
void WaveformComponent::mouseDown (const juce::MouseEvent& event)
{
    if (track == nullptr || timelineLength <= 0)
        return;

    dragAnchorX = (float) event.position.x;
    dragAnchorSample = xToSample (dragAnchorX);
    dragIsSelection = false;
}

void WaveformComponent::mouseDrag (const juce::MouseEvent& event)
{
    if (track == nullptr || timelineLength <= 0)
        return;

    if (! dragIsSelection && std::abs (event.position.x - dragAnchorX) < dragThresholdPixels)
        return;

    dragIsSelection = true;

    if (onRangeDragged != nullptr)
        onRangeDragged (dragAnchorSample, xToSample ((float) event.position.x));
}

void WaveformComponent::mouseUp (const juce::MouseEvent& event)
{
    if (track == nullptr || timelineLength <= 0)
        return;

    if (dragIsSelection)
    {
        if (onRangeDragged != nullptr)
            onRangeDragged (dragAnchorSample, xToSample ((float) event.position.x));
    }
    else if (onSeek != nullptr)
    {
        onSeek (xToSample ((float) event.position.x));
    }

    dragIsSelection = false;
}
