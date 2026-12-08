#include "TimeStretcher.h"

#include <cmath>
#include <iostream>
#include <vector>

namespace
{
    double estimateFrequency (const std::vector<float>& signal, double sampleRate)
    {
        const auto start = signal.size() / 4;
        const auto end = signal.size() * 3 / 4;
        const auto length = end - start;

        if (length < 8)
            return 0.0;

        const int minLag = (int) std::floor (sampleRate / 900.0);
        const int maxLag = (int) std::ceil (sampleRate / 120.0);

        double best = -1.0;
        int bestLag = minLag;

        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            if ((size_t) (start + lag) >= end)
                break;

            double corr = 0.0;

            for (size_t i = start; i + (size_t) lag < end; ++i)
                corr += (double) signal[i] * (double) signal[i + (size_t) lag];

            if (corr > best)
            {
                best = corr;
                bestLag = lag;
            }
        }

        return sampleRate / (double) bestLag;
    }
}

int main()
{
    constexpr double sampleRate = 48000.0;
    constexpr double frequency = 440.0;
    constexpr int outputSamples = (int) sampleRate;
    constexpr int sourceSamples = (int) sampleRate * 6;
    constexpr int channels = 2;
    constexpr double speed = 0.5;

    std::vector<float> source ((size_t) sourceSamples);

    for (int i = 0; i < sourceSamples; ++i)
        source[(size_t) i] = std::sin (juce::MathConstants<double>::twoPi * frequency * (double) i / sampleRate);

    TimeStretcher stretcher;
    stretcher.prepare (channels, sampleRate);
    stretcher.reset (0.0);

    juce::AudioBuffer<float> output (channels, outputSamples);
    output.clear();

    auto reader = [&] (float* const* destination, int numChannels, juce::int64 startSample, int numToRead)
    {
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* dst = destination[ch];

            for (int i = 0; i < numToRead; ++i)
            {
                const auto sourceIndex = startSample + (juce::int64) i;
                dst[i] = (sourceIndex >= 0 && sourceIndex < sourceSamples) ? source[(size_t) sourceIndex] : 0.0f;
            }
        }
    };

    stretcher.process (reader, output.getArrayOfWritePointers(), channels, outputSamples, speed);

    std::vector<float> mono ((size_t) outputSamples);
    float peak = 0.0f;

    for (int i = 0; i < outputSamples; ++i)
    {
        mono[(size_t) i] = 0.5f * (output.getSample (0, i) + output.getSample (1, i));
        peak = juce::jmax (peak, std::abs (mono[(size_t) i]));
    }

    const auto estimated = estimateFrequency (mono, sampleRate);
    const auto error = std::abs (estimated - frequency);

    std::cout << "Peak amplitude: " << peak << '\n';
    std::cout << "Estimated frequency: " << estimated << " Hz, error: " << error << " Hz\n";

    if (peak < 0.05f)
    {
        std::cerr << "FAIL: output is effectively silent\n";
        return 1;
    }

    if (error > 3.0)
    {
        std::cerr << "FAIL: pitch shifted too much\n";
        return 1;
    }

    std::cout << "PASS: pitch preserved at speed " << speed << '\n';
    return 0;
}
