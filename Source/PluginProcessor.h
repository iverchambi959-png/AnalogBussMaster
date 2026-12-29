#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <vector>

// Biquad (TDF-II) sin reservas de memoria: se puede recalcular en el hilo de audio.
struct Biquad
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0, z1 = 0.0, z2 = 0.0;

    void reset() noexcept { z1 = z2 = 0.0; }

    double process (double x) noexcept
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void set (double nb0, double nb1, double nb2, double na0, double na1, double na2) noexcept;
    void lowPass   (double fs, double f, double q) noexcept;
    void highPass  (double fs, double f, double q) noexcept;
    void peak      (double fs, double f, double q, double gainDb) noexcept;
    void lowShelf  (double fs, double f, double gainDb) noexcept;
    void highShelf (double fs, double f, double gainDb) noexcept;
};

// Medidores post-proceso: peak, true peak, RMS, LUFS (BS.1770) y correlación por bandas.
class PostAnalyzer
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void process (const float* left, const float* right, int numSamples) noexcept;

    std::atomic<float> rmsDb { -100.0f }, momentary { -100.0f }, shortTerm { -100.0f },
                       integrated { -100.0f }, truePeak { 0.0f };
    std::array<std::atomic<float>, 3> correlation {};
    std::array<std::atomic<bool>, 3> correlationValid {};
    std::atomic<bool> resetRequest { false };

private:
    void finishBlock() noexcept;

    static constexpr int tpTaps = 12, tpPhases = 4, histBins = 800;

    double fs = 48000.0, rmsState = 0.0, rmsCoeff = 0.0, corrCoeff = 0.0, blockEnergy = 0.0;
    int blockLength = 4800, blockPos = 0, ringPos = 0, ringCount = 0, tpPos = 0;
    std::array<double, 30> ring {};
    std::array<int, histBins> histCount {};
    std::array<double, histBins> histEnergy {};
    std::array<Biquad, 2> kShelf, kHigh;
    std::array<std::array<Biquad, 8>, 2> bandFilters;
    std::array<double, 3> sumLR {}, sumLL {}, sumRR {};
    std::array<std::array<float, tpTaps>, 2> tpHistory {};
    std::array<std::array<float, tpTaps>, tpPhases> tpCoeffs {};
};

class AnalogBusMasterAudioProcessor : public juce::AudioProcessor
{
public:
    AnalogBusMasterAudioProcessor();
    ~AnalogBusMasterAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Analog Bus Master"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override;

    // Lectura desde la interfaz (un único consumidor).
    int readScope (float* left, float* right, int maxSamples) noexcept;

    juce::AudioProcessorValueTreeState apvts;
    PostAnalyzer analyzer;
    std::array<std::atomic<float>, 2> inPeak {}, outPeak {};
    std::atomic<float> gainReduction { 0.0f };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void processChunk (float* left, float* right, int numSamples) noexcept;
    void processOversampled (float* left, float* right, int numSamples) noexcept;
    void updateFilters() noexcept;
    float param (const char* id) const noexcept;

    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    juce::AudioBuffer<float> dryBuffer, delayBuffer;
    int delayPos = 0, latency = 0, maxBlock = 512;
    double baseRate = 48000.0, osRate = 192000.0;

    // Consola
    juce::SmoothedValue<float> driveGain, consoleMix, makeupGain, clipGain, trimGain, widthGain, bypassMix;
    std::array<double, 2> dcX {}, dcY {};
    double dcR = 0.999;
    // Compresor
    std::array<Biquad, 2> scFilter;
    float grFast = 0.0f, grSlow = 0.0f, grBlockMax = 0.0f;
    // EQ
    std::array<Biquad, 2> eqLow, eqMid, eqAir;
    // M/S
    std::array<Biquad, 2> midLow, midHigh, sideHigh;
    // Auto-gain
    double inEnergy = 0.0, outEnergy = 0.0;
    float autoGainValue = 1.0f;

    static constexpr int scopeSize = 1 << 15;
    juce::AbstractFifo scopeFifo { scopeSize };
    std::array<std::vector<float>, 2> scopeData;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AnalogBusMasterAudioProcessor)
};
