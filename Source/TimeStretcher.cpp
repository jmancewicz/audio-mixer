#include "TimeStretcher.h"

#include <cmath>
#include <complex>
#include <cstring>

float TimeStretcher::principalArgument (float phase) noexcept
{
    constexpr auto twoPi = juce::MathConstants<float>::twoPi;
    return phase - twoPi * std::round (phase / twoPi);
}

void TimeStretcher::prepare (int numChannels, double sampleRate)
{
    juce::ignoreUnused (sampleRate);

    channels = juce::jmax (1, numChannels);
    fftOrder = 11; // 2048
    fftSize = 1 << fftOrder;
    synthesisHop = fftSize / 4; // 75% overlap
    numBins = fftSize / 2 + 1;

    fft = std::make_unique<juce::dsp::FFT> (fftOrder);

    window.allocate ((size_t) fftSize, true);

    for (int i = 0; i < fftSize; ++i)
    {
        const auto phase = (float) i / (float) (fftSize - 1);
        window[i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * phase);
    }

    binCentreFrequency.resize ((size_t) numBins);

    for (int k = 0; k < numBins; ++k)
        binCentreFrequency[(size_t) k] = juce::MathConstants<float>::twoPi * (float) k / (float) fftSize;

    ensureChannelState (channels);
    reset (0.0);
}

void TimeStretcher::ensureChannelState (int numChannels)
{
    const auto requiredChannels = juce::jmax (1, numChannels);

    if (requiredChannels == channels
        && (int) channelStates.size() == requiredChannels
        && ola.getNumChannels() == requiredChannels
        && ola.getNumSamples() == fftSize
        && inputScratch.getNumChannels() == requiredChannels
        && outputFifo.getNumChannels() == requiredChannels)
    {
        return;
    }

    channels = requiredChannels;

    while ((int) channelStates.size() < channels)
        channelStates.push_back (std::make_unique<ChannelState>());

    channelStates.resize ((size_t) channels);

    for (auto& state : channelStates)
    {
        state->lastAnalysisPhase.assign ((size_t) numBins, 0.0f);
        state->synthesisPhase.assign ((size_t) numBins, 0.0f);
        state->fftIn.assign ((size_t) fftSize, {});
        state->fftSpectrum.assign ((size_t) fftSize, {});
        state->fftOut.assign ((size_t) fftSize, {});
    }

    ola.setSize (channels, fftSize, false, true, true);
    inputScratch.setSize (channels, fftSize, false, true, true);
    outputFifo.setSize (channels, fftSize * 4, false, true, true);
    fifoRead = 0;
    fifoWrite = 0;
    fifoCount = 0;
    firstFrame = true;
}

void TimeStretcher::reset (double sourcePositionSamples)
{
    sourcePosition = juce::jmax (0.0, sourcePositionSamples);
    firstFrame = true;
    ola.clear();
    outputFifo.clear();
    fifoRead = 0;
    fifoWrite = 0;
    fifoCount = 0;

    for (auto& state : channelStates)
    {
        std::fill (state->lastAnalysisPhase.begin(), state->lastAnalysisPhase.end(), 0.0f);
        std::fill (state->synthesisPhase.begin(), state->synthesisPhase.end(), 0.0f);
    }
}

void TimeStretcher::synthesiseGrain (const SourceReader& readSource, int numChannels, double speed)
{
    const auto analysisHop = juce::jmax (0.05, speed) * (double) synthesisHop;
    const auto start = (juce::int64) std::llround (sourcePosition);

    inputScratch.clear();
    readSource (inputScratch.getArrayOfWritePointers(), numChannels, start, fftSize);

    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto& state = *channelStates[(size_t) ch];
        const auto* src = inputScratch.getReadPointer (ch);

        for (int i = 0; i < fftSize; ++i)
            state.fftIn[(size_t) i] = { src[i] * window[i], 0.0f };

        fft->perform (state.fftIn.data(), state.fftSpectrum.data(), false);

        for (int k = 0; k < numBins; ++k)
        {
            const auto re = state.fftSpectrum[(size_t) k].real();
            const auto im = state.fftSpectrum[(size_t) k].imag();
            const auto mag = std::sqrt (re * re + im * im);
            const auto phase = std::atan2 (im, re);
            const auto omega = binCentreFrequency[(size_t) k];

            if (firstFrame)
            {
                state.lastAnalysisPhase[(size_t) k] = phase;
                state.synthesisPhase[(size_t) k] = phase;
            }
            else
            {
                auto delta = phase - state.lastAnalysisPhase[(size_t) k] - omega * (float) analysisHop;
                delta = principalArgument (delta);

                const auto trueFreq = omega + delta / (float) analysisHop;
                state.synthesisPhase[(size_t) k] += trueFreq * (float) synthesisHop;
                state.lastAnalysisPhase[(size_t) k] = phase;
            }

            const auto s = state.synthesisPhase[(size_t) k];
            state.fftSpectrum[(size_t) k] = { mag * std::cos (s), mag * std::sin (s) };
        }

        for (int k = numBins; k < fftSize; ++k)
            state.fftSpectrum[(size_t) k] = std::conj (state.fftSpectrum[(size_t) (fftSize - k)]);

        fft->perform (state.fftSpectrum.data(), state.fftOut.data(), true);

        auto* olaChannel = ola.getWritePointer (ch);

        // juce::dsp::FFT already applies 1/N on inverse transforms.
        for (int i = 0; i < fftSize; ++i)
            olaChannel[i] += state.fftOut[(size_t) i].real() * window[i];
    }

    firstFrame = false;

    const auto fifoCapacity = outputFifo.getNumSamples();
    // Hann @ 75% overlap sums to 1.5 across hops.
    constexpr float overlapGain = 1.5f;

    for (int i = 0; i < synthesisHop; ++i)
    {
        for (int ch = 0; ch < numChannels; ++ch)
            outputFifo.setSample (ch, fifoWrite, ola.getSample (ch, i) / overlapGain);

        fifoWrite = (fifoWrite + 1) % fifoCapacity;
    }

    fifoCount += synthesisHop;

    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* data = ola.getWritePointer (ch);
        std::memmove (data, data + synthesisHop, (size_t) (fftSize - synthesisHop) * sizeof (float));
        juce::FloatVectorOperations::clear (data + (fftSize - synthesisHop), synthesisHop);
    }

    sourcePosition += analysisHop;
}

void TimeStretcher::process (const SourceReader& readSource,
                             float* const* outputChannelData,
                             int numOutputChannels,
                             int numOutputSamples,
                             double speed)
{
    if (numOutputSamples <= 0 || fft == nullptr)
        return;

    const auto numChannels = juce::jmin (channels, numOutputChannels);
    ensureChannelState (juce::jmax (channels, numOutputChannels));

    const auto limitedSpeed = juce::jlimit (0.05, 1.0, speed);
    const auto fifoCapacity = outputFifo.getNumSamples();

    while (fifoCount < numOutputSamples)
        synthesiseGrain (readSource, numChannels, limitedSpeed);

    for (int i = 0; i < numOutputSamples; ++i)
    {
        for (int ch = 0; ch < numOutputChannels; ++ch)
        {
            if (outputChannelData[ch] == nullptr)
                continue;

            outputChannelData[ch][i] = (ch < numChannels) ? outputFifo.getSample (ch, fifoRead)
                                                          : 0.0f;
        }

        fifoRead = (fifoRead + 1) % fifoCapacity;
    }

    fifoCount -= numOutputSamples;
}
