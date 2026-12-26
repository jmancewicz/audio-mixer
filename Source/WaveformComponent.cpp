#include "WaveformComponent.h"

#include <algorithm>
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
    const auto playStartColour = juce::Colour (0xff6dff9a);
    const auto beatLineColour = juce::Colour (0x556dff9a);
    const auto playheadColour = juce::Colour (0xffff4d4d);
    const auto volumeLineColour = juce::Colour (0xddf2f2f2);
    const auto volumeKeyFillColour = juce::Colour (0xff15181d);
    const auto volumeKeySelectedColour = juce::Colour (0xffff9f43);

    constexpr float dragThresholdPixels = 3.0f;
    constexpr float volumeKeyRadius = 4.0f;
    constexpr float volumeKeyHitRadius = 7.0f;

    /** Ctrl, Option, Cmd, or a right/secondary click. */
    bool hasNonShiftModifier (const juce::ModifierKeys& mods)
    {
        return mods.isCtrlDown() || mods.isAltDown() || mods.isCommandDown() || mods.isPopupMenu();
    }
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

    if (viewLength <= 0 || viewStart + viewLength > timelineLength)
    {
        viewStart = 0;
        viewLength = juce::jmax<juce::int64> (1, timelineLength);
    }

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

void WaveformComponent::setViewRange (juce::int64 viewStartSample, juce::int64 viewLengthSamples)
{
    const auto start = juce::jmax<juce::int64> (0, viewStartSample);
    const auto length = juce::jmax<juce::int64> (1, viewLengthSamples);

    if (viewStart == start && viewLength == length)
        return;

    viewStart = start;
    viewLength = length;
    playheadX = sampleToX (playheadSample);
    playStartX = sampleToX (playStartSample);
    renderWaveformImage();
    repaint();
}

//==============================================================================
juce::int64 WaveformComponent::xToSample (float x) const
{
    if (getWidth() <= 0)
        return viewStart;

    const auto proportion = juce::jlimit (0.0, 1.0, (double) x / (double) getWidth());
    return viewStart + (juce::int64) std::llround (proportion * (double) viewLength);
}

float WaveformComponent::sampleToX (juce::int64 samplePosition) const
{
    if (viewLength <= 0)
        return 0.0f;

    const auto proportion = (double) (samplePosition - viewStart) / (double) viewLength;
    return (float) (proportion * (double) getWidth());
}

void WaveformComponent::setPlayheadSample (juce::int64 samplePosition)
{
    if (playheadSample == samplePosition)
        return;

    const auto previousX = playheadX;
    playheadSample = samplePosition;
    playheadX = sampleToX (samplePosition);

    // Skip the cheap strip repaint when the playhead is off-screen.
    if ((previousX < 0.0f && playheadX < 0.0f) || (previousX > (float) getWidth() && playheadX > (float) getWidth()))
        return;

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

void WaveformComponent::setPlayStartSample (juce::int64 samplePosition)
{
    if (playStartSample == samplePosition)
        return;

    playStartSample = samplePosition;
    playStartX = sampleToX (samplePosition);
    // The beat grid is anchored to the marker, so the whole waveform needs a redraw.
    repaint();
}

void WaveformComponent::setBeatGrid (int countInBeats, int tempoBpm, double sampleRate)
{
    const auto beats = juce::jmax (0, countInBeats);
    const auto tempo = juce::jlimit (1, 720, tempoBpm);
    const auto rate = sampleRate > 0.0 ? sampleRate : 48000.0;

    if (beatCount == beats && beatTempo == tempo && juce::exactlyEqual (beatSampleRate, rate))
        return;

    beatCount = beats;
    beatTempo = tempo;
    beatSampleRate = rate;
    repaint();
}

//==============================================================================
void WaveformComponent::resized()
{
    playheadX = sampleToX (playheadSample);
    playStartX = sampleToX (playStartSample);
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

    if (track == nullptr || timelineLength <= 0 || viewLength <= 0)
        return;

    const auto trackLength = (juce::int64) track->audio.getNumSamples();
    const auto trackEndX = sampleToX (trackLength);

    if (trackEndX < (float) width)
    {
        g.setColour (pastEndColour);
        g.fillRect (trackEndX, 0.0f, (float) width - trackEndX, (float) height);
    }

    const auto centreY = (float) height * 0.5f;
    g.setColour (centreLineColour);
    g.fillRect (0.0f, centreY, (float) width, 1.0f);

    const auto numBins = (juce::int64) track->peakMax.size();

    if (numBins <= 0 || trackLength <= 0)
        return;

    g.setColour (dimmed ? waveDimmedColour : waveColour);

    const auto halfHeight = centreY * 0.94f;
    const auto drawUntil = juce::jmin (width, (int) std::ceil (trackEndX));

    for (int x = 0; x < drawUntil; ++x)
    {
        const auto firstSample = xToSample ((float) x);
        const auto lastSample = xToSample ((float) (x + 1));

        if (firstSample >= trackLength)
            break;

        auto firstBin = juce::jlimit<juce::int64> (0, numBins - 1, firstSample * numBins / trackLength);
        auto lastBin = juce::jlimit<juce::int64> (firstBin + 1, numBins,
                                                  juce::jmin (trackLength, lastSample) * numBins / trackLength + 1);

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
    const auto width = (float) getWidth();

    // Faded lines for the count-in beats only, to the left of the start marker.
    const auto samplesPerBeat = beatSampleRate * 60.0 / (double) juce::jmax (1, beatTempo);

    if (beatCount > 0 && samplesPerBeat > 0.0 && viewLength > 0)
    {
        g.setColour (beatLineColour);

        for (int beat = 1; beat <= beatCount; ++beat)
        {
            const auto sample = (juce::int64) std::llround ((double) playStartSample - (double) beat * samplesPerBeat);

            if (sample < 0 || sample >= playStartSample)
                continue;

            const auto x = sampleToX (sample);

            if (x >= 0.0f && x <= width)
                g.fillRect (x, 0.0f, 1.0f, height);
        }
    }

    if (selectionActive)
    {
        const auto from = juce::jlimit (0.0f, width, sampleToX (selectionStart));
        const auto to = juce::jlimit (0.0f, width, sampleToX (selectionEnd));

        if (to > from)
        {
            g.setColour (selectionFillColour);
            g.fillRect (from, 0.0f, to - from, height);

            g.setColour (selectionEdgeColour);

            if (sampleToX (selectionStart) >= 0.0f && sampleToX (selectionStart) <= width)
                g.fillRect (from, 0.0f, 1.0f, height);

            if (sampleToX (selectionEnd) >= 0.0f && sampleToX (selectionEnd) <= width)
                g.fillRect (to - 1.0f, 0.0f, 1.0f, height);
        }
    }

    paintVolumeKeys (g);

    if (playStartX >= 0.0f && playStartX <= width)
    {
        g.setColour (playStartColour);
        g.fillRect (playStartX - 0.5f, 0.0f, 1.5f, height);
    }

    if (playheadX >= 0.0f && playheadX <= width)
    {
        g.setColour (playheadColour);
        g.fillRect (playheadX - 0.5f, 0.0f, 1.5f, height);
    }
}

//==============================================================================
float WaveformComponent::volumeToY (float value) const
{
    const auto usable = juce::jmax (1.0f, (float) getHeight() - 2.0f * volumeKeyRadius);
    return volumeKeyRadius + (1.0f - value) * usable;
}

float WaveformComponent::yToVolume (float y) const
{
    const auto usable = juce::jmax (1.0f, (float) getHeight() - 2.0f * volumeKeyRadius);
    return quantiseVolumeKeyValue (1.0f - (y - volumeKeyRadius) / usable);
}

int WaveformComponent::findVolumeKeyAt (juce::Point<float> position) const
{
    if (track == nullptr)
        return -1;

    const auto keys = track->getVolumeKeys();
    auto best = -1;
    auto bestDistance = volumeKeyHitRadius;

    for (size_t i = 0; i < keys.size(); ++i)
    {
        const auto centre = juce::Point<float> (sampleToX (keys[i].sample), volumeToY (keys[i].value));
        const auto distance = centre.getDistanceFrom (position);

        if (distance <= bestDistance)
        {
            best = (int) i;
            bestDistance = distance;
        }
    }

    return best;
}

void WaveformComponent::selectVolumeKey (int index)
{
    selectedKey = index;
    repaint();

    if (index >= 0 && onVolumeKeySelected != nullptr)
        onVolumeKeySelected();
}

void WaveformComponent::clearVolumeKeySelection()
{
    if (selectedKey < 0)
        return;

    selectedKey = -1;
    repaint();
}

bool WaveformComponent::deleteSelectedVolumeKey()
{
    if (track == nullptr || selectedKey < 0)
        return false;

    auto keys = track->getVolumeKeys();

    if (selectedKey < (int) keys.size())
        keys.erase (keys.begin() + selectedKey);

    track->setVolumeKeys (std::move (keys));
    selectedKey = -1;
    draggedKey = -1;
    repaint();

    if (onVolumeKeysChanged != nullptr)
        onVolumeKeysChanged();

    return true;
}

void WaveformComponent::moveDraggedVolumeKey (juce::Point<float> position)
{
    auto keys = track->getVolumeKeys();

    if (draggedKey < 0 || draggedKey >= (int) keys.size())
        return;

    // Keys keep their order, so a key can't be dragged past its neighbours.
    const auto index = (size_t) draggedKey;
    const auto lowest = index > 0 ? keys[index - 1].sample : (juce::int64) 0;
    const auto highest = index + 1 < keys.size() ? keys[index + 1].sample : timelineLength;

    auto& key = keys[index];
    const auto sample = juce::jlimit (lowest, juce::jmax (lowest, highest), xToSample (position.x));
    const auto value = yToVolume (position.y);

    if (key.sample == sample && juce::exactlyEqual (key.value, value))
        return;

    key.sample = sample;
    key.value = value;
    track->setVolumeKeys (std::move (keys));
    draggedKeyMoved = true;
    repaint();
}

void WaveformComponent::paintVolumeKeys (juce::Graphics& g) const
{
    if (track == nullptr || viewLength <= 0)
        return;

    const auto keys = track->getVolumeKeys();

    if (keys.empty())
        return;

    const auto width = (float) getWidth();

    juce::Path curve;
    curve.startNewSubPath (juce::jmin (0.0f, sampleToX (keys.front().sample)), volumeToY (keys.front().value));

    for (const auto& key : keys)
        curve.lineTo (sampleToX (key.sample), volumeToY (key.value));

    curve.lineTo (juce::jmax (width, sampleToX (keys.back().sample)), volumeToY (keys.back().value));

    g.setColour (volumeLineColour);
    g.strokePath (curve, juce::PathStrokeType (1.5f));

    for (size_t i = 0; i < keys.size(); ++i)
    {
        const auto x = sampleToX (keys[i].sample);

        if (x < -volumeKeyRadius || x > width + volumeKeyRadius)
            continue;

        const auto circle = juce::Rectangle<float> (volumeKeyRadius * 2.0f, volumeKeyRadius * 2.0f)
                                .withCentre ({ x, volumeToY (keys[i].value) });
        const auto selected = (int) i == selectedKey;

        g.setColour (selected ? volumeKeySelectedColour : volumeKeyFillColour);
        g.fillEllipse (circle);
        g.setColour (selected ? volumeKeySelectedColour : volumeLineColour);
        g.drawEllipse (circle, 1.5f);
    }
}

//==============================================================================
void WaveformComponent::zoomByFactor (float x, double factor)
{
    if (onZoom == nullptr || timelineLength <= 0)
        return;

    // magnify scaleFactor > 1 means enlarge; convert to zoom-in factor.
    onZoom (xToSample (x), factor);
}

void WaveformComponent::mouseDown (const juce::MouseEvent& event)
{
    if (track == nullptr || timelineLength <= 0)
        return;

    draggedKey = -1;
    draggedKeyMoved = false;

    if (const auto hit = findVolumeKeyAt (event.position); hit >= 0)
    {
        if (onVolumeKeyEditStart != nullptr)
            onVolumeKeyEditStart();

        draggedKey = hit;
        selectVolumeKey (hit);
        return;
    }

    if (event.mods.isCtrlDown())
    {
        if (onVolumeKeyEditStart != nullptr)
            onVolumeKeyEditStart();

        auto keys = track->getVolumeKeys();
        const VolumeKey key { juce::jlimit<juce::int64> (0, timelineLength, xToSample (event.position.x)),
                              yToVolume (event.position.y) };
        const auto insertAt = std::upper_bound (keys.begin(), keys.end(), key,
                                                [] (const VolumeKey& a, const VolumeKey& b) { return a.sample < b.sample; });
        const auto index = (int) std::distance (keys.begin(), keys.insert (insertAt, key));

        track->setVolumeKeys (std::move (keys));
        draggedKey = index;
        selectVolumeKey (index);

        if (onVolumeKeysChanged != nullptr)
            onVolumeKeysChanged();

        return;
    }

    if (onInteractionStart != nullptr)
        onInteractionStart();

    clearVolumeKeySelection();

    dragAnchorX = (float) event.position.x;
    dragAnchorSample = xToSample (dragAnchorX);
    dragIsSelection = false;
    gestureStartedUnmodified = ! hasNonShiftModifier (event.mods) && ! event.mods.isShiftDown();
}

void WaveformComponent::mouseDrag (const juce::MouseEvent& event)
{
    if (track == nullptr || timelineLength <= 0)
        return;

    if (draggedKey >= 0)
    {
        if (draggedKeyMoved || event.getDistanceFromDragStart() >= (int) dragThresholdPixels)
            moveDraggedVolumeKey (event.position);

        return;
    }

    // Shift-drag moves the play-start marker.
    if (event.mods.isShiftDown())
    {
        if (onPlayStartSet != nullptr)
            onPlayStartSet (xToSample ((float) event.position.x));

        return;
    }

    if (! gestureStartedUnmodified || hasNonShiftModifier (event.mods))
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

    if (draggedKey >= 0)
    {
        if (draggedKeyMoved && onVolumeKeysChanged != nullptr)
            onVolumeKeysChanged();

        draggedKey = -1;
        draggedKeyMoved = false;

        if (onVolumeKeyEditEnd != nullptr)
            onVolumeKeyEditEnd();

        return;
    }

    const auto sample = xToSample ((float) event.position.x);

    const auto unmodified = gestureStartedUnmodified && ! hasNonShiftModifier (event.mods);

    if (event.mods.isShiftDown())
    {
        if (onPlayStartSet != nullptr)
            onPlayStartSet (sample);
    }
    else if (unmodified)
    {
        if (dragIsSelection)
        {
            if (onRangeDragged != nullptr)
                onRangeDragged (dragAnchorSample, sample);
        }
        else if (onSeek != nullptr)
        {
            onSeek (sample);
        }
    }

    dragIsSelection = false;
    gestureStartedUnmodified = false;

    if (onInteractionEnd != nullptr)
        onInteractionEnd();
}

void WaveformComponent::mouseWheelMove (const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
    // Two-finger vertical scroll zooms time; horizontal scroll pans.
    if (std::abs (wheel.deltaY) >= std::abs (wheel.deltaX) && std::abs (wheel.deltaY) > 0.0f)
    {
        const auto factor = wheel.deltaY > 0.0f ? (1.0 + (double) wheel.deltaY)
                                                : (1.0 / (1.0 - (double) wheel.deltaY));
        zoomByFactor ((float) event.position.x, juce::jlimit (0.5, 2.0, factor));
        return;
    }

    if (onPan != nullptr && std::abs (wheel.deltaX) > 0.0f)
    {
        const auto deltaSamples = (juce::int64) std::llround (-(double) wheel.deltaX * (double) viewLength);
        onPan (deltaSamples);
        return;
    }

    Component::mouseWheelMove (event, wheel);
}

void WaveformComponent::mouseMagnify (const juce::MouseEvent& event, float scaleFactor)
{
    if (scaleFactor > 0.0f && ! juce::approximatelyEqual (scaleFactor, 1.0f))
        zoomByFactor ((float) event.position.x, (double) scaleFactor);
}
