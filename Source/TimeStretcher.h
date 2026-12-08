#pragma once

#include <memory>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

/**
    Phase-vocoder time stretcher: changes tempo without changing pitch.

    Analysis hop scales with speed; synthesis hop stays fixed. Bin phases are
    advanced using measured instantaneous frequency so pitch stays put.
*/
class TimeStretcher
{
public:
    TimeStretcher() = default;

    void prepare (int numChannels, double sampleRate);
    void reset (double sourcePositionSamples);

    double getSourcePosition() const noexcept { return sourcePosition; }

    using SourceReader = std::function<void (float* const* destination,
                                             int numChannels,
                                             juce::int64 startSample,
                                             int numSourceSamples)>;

    void process (const SourceReader& readSource,
                  float* const* outputChannelData,
                  int numOutputChannels,
                  int numOutputSamples,
                  double speed);

private:
    void ensureChannelState (int numChannels);
    void synthesiseGrain (const SourceReader& readSource, int numChannels, double speed);
    static float principalArgument (float phase) noexcept;

    struct ChannelState
    {
        std::vector<float> lastAnalysisPhase;
        std::vector<float> synthesisPhase;
    std::vector<juce::dsp::Complex<float>> fftIn;
    std::vector<juce::dsp::Complex<float>> fftSpectrum;
    std::vector<juce::dsp::Complex<float>> fftOut;
    };

    int channels = 0;
    int fftOrder = 11;
    int fftSize = 2048;
    int synthesisHop = 512;
    int numBins = 0;

    std::unique_ptr<juce::dsp::FFT> fft;
    juce::HeapBlock<float> window;
    std::vector<float> binCentreFrequency; // omega per bin

    std::vector<std::unique_ptr<ChannelState>> channelStates;
    juce::AudioBuffer<float> ola;
    juce::AudioBuffer<float> outputFifo;
    juce::AudioBuffer<float> inputScratch;

    double sourcePosition = 0.0;
    bool firstFrame = true;
    int fifoRead = 0;
    int fifoWrite = 0;
    int fifoCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TimeStretcher)
};
