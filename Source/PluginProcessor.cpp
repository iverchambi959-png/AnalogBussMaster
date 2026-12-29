#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr double pi = 3.14159265358979323846;
    constexpr double butterQ = 0.70710678118654752;

    float toDb (double power) noexcept { return (float) (10.0 * std::log10 (std::max (power, 1.0e-10))); }
    double toLufs (double energy) noexcept { return -0.691 + 10.0 * std::log10 (std::max (energy, 1.0e-12)); }

    void atomicMax (std::atomic<float>& target, float value) noexcept
    {
        float current = target.load();
        while (value > current && ! target.compare_exchange_weak (current, value)) {}
    }
}

//==============================================================================
void Biquad::set (double nb0, double nb1, double nb2, double na0, double na1, double na2) noexcept
{
    b0 = nb0 / na0; b1 = nb1 / na0; b2 = nb2 / na0; a1 = na1 / na0; a2 = na2 / na0;
}

void Biquad::lowPass (double fs, double f, double q) noexcept
{
    const double w = 2.0 * pi * std::min (f, fs * 0.45) / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q);
    set ((1.0 - c) * 0.5, 1.0 - c, (1.0 - c) * 0.5, 1.0 + al, -2.0 * c, 1.0 - al);
}

void Biquad::highPass (double fs, double f, double q) noexcept
{
    const double w = 2.0 * pi * std::min (f, fs * 0.45) / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q);
    set ((1.0 + c) * 0.5, -(1.0 + c), (1.0 + c) * 0.5, 1.0 + al, -2.0 * c, 1.0 - al);
}

void Biquad::peak (double fs, double f, double q, double gainDb) noexcept
{
    const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * pi * f / fs;
    const double c = std::cos (w), al = std::sin (w) / (2.0 * q);
    set (1.0 + al * A, -2.0 * c, 1.0 - al * A, 1.0 + al / A, -2.0 * c, 1.0 - al / A);
}

void Biquad::lowShelf (double fs, double f, double gainDb) noexcept
{
    const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * pi * f / fs, c = std::cos (w);
    const double k = 2.0 * std::sqrt (A) * std::sin (w) / (2.0 * butterQ);
    set (A * ((A + 1) - (A - 1) * c + k), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - k),
         (A + 1) + (A - 1) * c + k, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - k);
}

void Biquad::highShelf (double fs, double f, double gainDb) noexcept
{
    const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * pi * std::min (f, fs * 0.45) / fs, c = std::cos (w);
    const double k = 2.0 * std::sqrt (A) * std::sin (w) / (2.0 * butterQ);
    set (A * ((A + 1) + (A - 1) * c + k), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - k),
         (A + 1) - (A - 1) * c + k, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - k);
}

//==============================================================================
void PostAnalyzer::prepare (double sampleRate)
{
    fs = sampleRate;
    blockLength = std::max (1, (int) std::round (fs * 0.1));
    rmsCoeff = std::exp (-1.0 / (0.3 * fs));
    corrCoeff = std::exp (-1.0 / (0.3 * fs));

    for (int ch = 0; ch < 2; ++ch)
    {
        // Ponderación K de ITU-R BS.1770 para cualquier frecuencia de muestreo.
        {
            const double f0 = 1681.974450955533, g = 3.999843853973347, q = 0.7071752369554196;
            const double k = std::tan (pi * f0 / fs), vh = std::pow (10.0, g / 20.0), vb = std::pow (vh, 0.4996667741545416);
            kShelf[(size_t) ch].set (vh + vb * k / q + k * k, 2.0 * (k * k - vh), vh - vb * k / q + k * k,
                                     1.0 + k / q + k * k, 2.0 * (k * k - 1.0), 1.0 - k / q + k * k);
        }
        {
            const double f0 = 38.13547087602444, q = 0.5003270373238773, k = std::tan (pi * f0 / fs);
            const double a0 = 1.0 + k / q + k * k;
            kHigh[(size_t) ch].set (a0, -2.0 * a0, a0, a0, 2.0 * (k * k - 1.0), 1.0 - k / q + k * k);
        }

        auto& f = bandFilters[(size_t) ch];
        f[0].lowPass  (fs, 150.0, butterQ);  f[1].lowPass  (fs, 150.0, butterQ);   // Bass
        f[2].highPass (fs, 150.0, butterQ);  f[3].highPass (fs, 150.0, butterQ);   // Mids
        f[4].lowPass  (fs, 4000.0, butterQ); f[5].lowPass  (fs, 4000.0, butterQ);
        f[6].highPass (fs, 4000.0, butterQ); f[7].highPass (fs, 4000.0, butterQ);  // Highs
    }

    // FIR polifásico 4x (sinc con ventana Hann) para estimar el true peak.
    for (int p = 0; p < tpPhases; ++p)
    {
        float sum = 0.0f;
        for (int t = 0; t < tpTaps; ++t)
        {
            const double x = (double) t - (tpTaps / 2 - 1) - (double) p / tpPhases;
            const double sinc = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (pi * x) / (pi * x);
            const double window = 0.5 + 0.5 * std::cos (pi * x / (tpTaps / 2 + 0.5));
            tpCoeffs[(size_t) p][(size_t) t] = (float) (sinc * window);
            sum += tpCoeffs[(size_t) p][(size_t) t];
        }
        for (auto& c : tpCoeffs[(size_t) p])
            c /= sum;
    }

    reset();
}

void PostAnalyzer::reset() noexcept
{
    rmsState = blockEnergy = 0.0;
    blockPos = ringPos = ringCount = tpPos = 0;
    ring.fill (0.0);
    histCount.fill (0);
    histEnergy.fill (0.0);
    sumLR.fill (0.0); sumLL.fill (0.0); sumRR.fill (0.0);
    for (int ch = 0; ch < 2; ++ch)
    {
        kShelf[(size_t) ch].reset();
        kHigh[(size_t) ch].reset();
        for (auto& f : bandFilters[(size_t) ch]) f.reset();
        tpHistory[(size_t) ch].fill (0.0f);
    }
    rmsDb = -100.0f; momentary = -100.0f; shortTerm = -100.0f; integrated = -100.0f; truePeak = 0.0f;
    for (size_t b = 0; b < 3; ++b) { correlation[b] = 0.0f; correlationValid[b] = false; }
}

void PostAnalyzer::process (const float* left, const float* right, int numSamples) noexcept
{
    if (resetRequest.exchange (false))
        reset();

    float tp = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        const std::array<double, 2> in { (double) left[i], (double) right[i] };
        std::array<std::array<double, 3>, 2> band {};

        for (size_t ch = 0; ch < 2; ++ch)
        {
            const double k = kHigh[ch].process (kShelf[ch].process (in[ch]));
            blockEnergy += k * k;

            auto& f = bandFilters[ch];
            band[ch][0] = f[1].process (f[0].process (in[ch]));
            band[ch][1] = f[5].process (f[4].process (f[3].process (f[2].process (in[ch]))));
            band[ch][2] = f[7].process (f[6].process (in[ch]));

            tpHistory[ch][(size_t) tpPos] = (float) in[ch];
            for (int p = 0; p < tpPhases; ++p)
            {
                float acc = 0.0f;
                for (int t = 0; t < tpTaps; ++t)
                    acc += tpCoeffs[(size_t) p][(size_t) t] * tpHistory[ch][(size_t) ((tpPos + 1 + t) % tpTaps)];
                tp = std::max (tp, std::abs (acc));
            }
            tp = std::max (tp, std::abs ((float) in[ch]));
        }
        tpPos = (tpPos + 1) % tpTaps;

        for (size_t b = 0; b < 3; ++b)
        {
            const double l = band[0][b], r = band[1][b];
            sumLR[b] = corrCoeff * sumLR[b] + (1.0 - corrCoeff) * l * r;
            sumLL[b] = corrCoeff * sumLL[b] + (1.0 - corrCoeff) * l * l;
            sumRR[b] = corrCoeff * sumRR[b] + (1.0 - corrCoeff) * r * r;
        }

        const double mono = 0.5 * (in[0] * in[0] + in[1] * in[1]);
        rmsState = rmsCoeff * rmsState + (1.0 - rmsCoeff) * mono;

        if (++blockPos >= blockLength)
            finishBlock();
    }

    atomicMax (truePeak, tp);
    rmsDb = toDb (rmsState);

    for (size_t b = 0; b < 3; ++b)
    {
        const bool valid = sumLL[b] + sumRR[b] > 1.0e-7;
        const double denom = std::sqrt (sumLL[b] * sumRR[b]);
        correlation[b] = (valid && denom > 1.0e-12) ? (float) std::max (-1.0, std::min (1.0, sumLR[b] / denom)) : 0.0f;
        correlationValid[b] = valid;
    }
}

void PostAnalyzer::finishBlock() noexcept
{
    ring[(size_t) ringPos] = blockEnergy / blockLength;
    ringPos = (ringPos + 1) % (int) ring.size();
    ringCount = std::min (ringCount + 1, (int) ring.size());
    blockEnergy = 0.0;
    blockPos = 0;

    auto average = [this] (int count)
    {
        double sum = 0.0;
        for (int i = 1; i <= count; ++i)
            sum += ring[(size_t) ((ringPos - i + (int) ring.size()) % (int) ring.size())];
        return sum / count;
    };

    const double m = average (std::min (4, ringCount));
    momentary = (float) std::max (-100.0, toLufs (m));
    shortTerm = (float) std::max (-100.0, toLufs (average (ringCount)));

    // Integrado con puerta absoluta (-70 LUFS) y relativa (-10 LU).
    if (ringCount >= 4 && toLufs (m) > -70.0)
    {
        const int bin = std::max (0, std::min (histBins - 1, (int) ((toLufs (m) + 70.0) * 10.0)));
        ++histCount[(size_t) bin];
        histEnergy[(size_t) bin] += m;
    }

    double total = 0.0;
    long long count = 0;
    for (size_t i = 0; i < histBins; ++i) { total += histEnergy[i]; count += histCount[i]; }
    if (count == 0)
        return;

    const double gate = toLufs (total / (double) count) - 10.0;
    double gated = 0.0;
    long long gatedCount = 0;
    for (size_t i = 0; i < histBins; ++i)
        if (-70.0 + 0.1 * ((double) i + 0.5) >= gate) { gated += histEnergy[i]; gatedCount += histCount[i]; }

    if (gatedCount > 0)
        integrated = (float) toLufs (gated / (double) gatedCount);
}

//==============================================================================
AnalogBusMasterAudioProcessor::AnalogBusMasterAudioProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (auto& d : scopeData)
        d.assign (scopeSize, 0.0f);
}

juce::AudioProcessorValueTreeState::ParameterLayout AnalogBusMasterAudioProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto addFloat = [&layout] (const char* id, const char* name, float lo, float hi, float def,
                               const char* unit, float skewCentre = 0.0f)
    {
        NormalisableRange<float> range (lo, hi, 0.01f);
        if (skewCentre > 0.0f)
            range.setSkewForCentre (skewCentre);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, range, def,
                        AudioParameterFloatAttributes().withLabel (unit)
                            .withStringFromValueFunction ([] (float v, int) { return String (v, 1); })));
    };
    auto addChoice = [&layout] (const char* id, const char* name, const StringArray& items, int def)
    {
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def));
    };
    auto addBool = [&layout] (const char* id, const char* name, bool def)
    {
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def));
    };

    addChoice ("console", "Console Type", { "Neve", "API", "SSL" }, 0);
    addFloat ("drive", "Console Drive", 0.0f, 18.0f, 3.0f, "dB");
    addFloat ("mix", "Console Mix", 0.0f, 100.0f, 100.0f, "%");

    addFloat ("thresh", "Comp Threshold", -40.0f, 0.0f, -12.0f, "dB");
    addChoice ("ratio", "Comp Ratio", { "2:1", "4:1", "10:1" }, 0);
    addFloat ("attack", "Comp Attack", 0.1f, 30.0f, 10.0f, "ms", 3.0f);
    addFloat ("release", "Comp Release", 50.0f, 1200.0f, 300.0f, "ms", 300.0f);
    addBool ("autorel", "Comp Auto Release", true);
    addFloat ("schpf", "Sidechain HPF", 20.0f, 150.0f, 90.0f, "Hz");
    addFloat ("makeup", "Comp Makeup", 0.0f, 18.0f, 0.0f, "dB");

    addFloat ("low", "Low Punch", -6.0f, 6.0f, 0.0f, "dB");
    addFloat ("mid", "Mid Sculpt", -6.0f, 6.0f, 0.0f, "dB");
    addFloat ("air", "Air Band", -6.0f, 6.0f, 0.0f, "dB");

    addBool ("mono", "Mono Maker", true);
    addFloat ("width", "Stereo Width", 0.0f, 200.0f, 100.0f, "%");

    addFloat ("clipdrive", "Clip Drive", 0.0f, 12.0f, 0.0f, "dB");
    addFloat ("ceiling", "Ceiling", -6.0f, -0.3f, -0.3f, "dB");
    addFloat ("trim", "Output Trim", -12.0f, 12.0f, 0.0f, "dB");

    addBool ("autogain", "Auto Gain", false);
    addBool ("bypass", "Bypass", false);
    addChoice ("genre", "Target Genre", { "Urban/Trap", "Pop", "Club" }, 0);

    return layout;
}

float AnalogBusMasterAudioProcessor::param (const char* id) const noexcept
{
    return apvts.getRawParameterValue (id)->load();
}

juce::AudioProcessorParameter* AnalogBusMasterAudioProcessor::getBypassParameter() const
{
    return apvts.getParameter ("bypass");
}

bool AnalogBusMasterAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void AnalogBusMasterAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    baseRate = sampleRate;
    osRate = sampleRate * 4.0;
    maxBlock = std::max (1, samplesPerBlock);

    // factor = 2 etapas -> 4x; latencia entera para compensación exacta.
    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (
        (size_t) 2, (size_t) 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    oversampling->initProcessing ((size_t) maxBlock);
    latency = (int) std::round (oversampling->getLatencyInSamples());
    setLatencySamples (latency);

    dryBuffer.setSize (2, maxBlock);
    delayBuffer.setSize (2, latency + 1);

    for (auto* s : { &driveGain, &consoleMix, &makeupGain, &clipGain, &widthGain })
        s->reset (osRate, 0.02);
    trimGain.reset (baseRate, 0.02);
    bypassMix.reset (baseRate, 0.01);

    dcR = 1.0 - 2.0 * pi * 5.0 / osRate;
    analyzer.prepare (sampleRate);
    reset();
}

void AnalogBusMasterAudioProcessor::reset()
{
    if (oversampling != nullptr)
        oversampling->reset();
    delayBuffer.clear();
    delayPos = 0;
    dcX.fill (0.0); dcY.fill (0.0);
    grFast = grSlow = 0.0f;
    inEnergy = outEnergy = 0.0;
    autoGainValue = 1.0f;

    for (size_t ch = 0; ch < 2; ++ch)
        for (auto* f : { &scFilter[ch], &eqLow[ch], &eqMid[ch], &eqAir[ch], &midLow[ch], &midHigh[ch] })
            f->reset();
    for (auto& f : sideHigh) f.reset();

    driveGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (param ("drive")));
    consoleMix.setCurrentAndTargetValue (param ("mix") * 0.01f);
    makeupGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (param ("makeup")));
    clipGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (param ("clipdrive")));
    widthGain.setCurrentAndTargetValue (param ("width") * 0.01f);
    trimGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (param ("trim")));
    bypassMix.setCurrentAndTargetValue (param ("bypass") > 0.5f ? 1.0f : 0.0f);
}

void AnalogBusMasterAudioProcessor::updateFilters() noexcept
{
    for (size_t ch = 0; ch < 2; ++ch)
    {
        scFilter[ch].highPass (osRate, param ("schpf"), butterQ);
        eqLow[ch].lowShelf (osRate, 60.0, param ("low"));
        eqMid[ch].peak (osRate, 1200.0, 0.8, param ("mid"));
        eqAir[ch].highShelf (osRate, 15000.0, param ("air"));
        midLow[ch].lowPass (osRate, 100.0, butterQ);
        midHigh[ch].highPass (osRate, 100.0, butterQ);
        sideHigh[ch].highPass (osRate, 100.0, butterQ);
    }
}

void AnalogBusMasterAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples();
    for (int ch = 2; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, total);
    if (buffer.getNumChannels() < 2 || oversampling == nullptr)
        return;

    updateFilters();
    driveGain.setTargetValue (juce::Decibels::decibelsToGain (param ("drive")));
    consoleMix.setTargetValue (param ("mix") * 0.01f);
    makeupGain.setTargetValue (juce::Decibels::decibelsToGain (param ("makeup")));
    clipGain.setTargetValue (juce::Decibels::decibelsToGain (param ("clipdrive")));
    widthGain.setTargetValue (param ("width") * 0.01f);
    trimGain.setTargetValue (juce::Decibels::decibelsToGain (param ("trim")));
    bypassMix.setTargetValue (param ("bypass") > 0.5f ? 1.0f : 0.0f);
    grBlockMax = 0.0f;

    // Algunos hosts entregan bloques mayores que el anunciado: se trocean.
    for (int start = 0; start < total; start += maxBlock)
        processChunk (buffer.getWritePointer (0) + start, buffer.getWritePointer (1) + start,
                      std::min (maxBlock, total - start));

    atomicMax (gainReduction, grBlockMax);
}

void AnalogBusMasterAudioProcessor::processChunk (float* left, float* right, int numSamples) noexcept
{
    float* io[2] = { left, right };
    const int delaySize = delayBuffer.getNumSamples();

    // Señal seca retrasada la misma latencia que la procesada (bypass y auto-gain).
    int pos = delayPos;
    for (int i = 0; i < numSamples; ++i)
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            delayBuffer.setSample (ch, pos, io[ch][i]);
            dryBuffer.setSample (ch, i, delayBuffer.getSample (ch, (pos + delaySize - latency) % delaySize));
            atomicMax (inPeak[(size_t) ch], std::abs (io[ch][i]));
        }
        pos = (pos + 1) % delaySize;
    }
    delayPos = pos;

    juce::dsp::AudioBlock<float> block (io, (size_t) 2, (size_t) numSamples);
    auto up = oversampling->processSamplesUp (block);
    processOversampled (up.getChannelPointer (0), up.getChannelPointer (1), (int) up.getNumSamples());
    oversampling->processSamplesDown (block);

    const float ceiling = juce::Decibels::decibelsToGain (param ("ceiling"));
    const bool autoGain = param ("autogain") > 0.5f;
    const double smooth = std::exp (-1.0 / (0.4 * baseRate));
    const float gainSmooth = (float) std::exp (-1.0 / (0.1 * baseRate));

    for (int i = 0; i < numSamples; ++i)
    {
        // El filtro de bajada puede sobrepasar el techo: se recorta a nivel de muestra.
        float l = juce::jlimit (-ceiling, ceiling, left[i]);
        float r = juce::jlimit (-ceiling, ceiling, right[i]);
        const float dl = dryBuffer.getSample (0, i), dr = dryBuffer.getSample (1, i);

        const double ie = 0.5 * ((double) dl * dl + (double) dr * dr);
        const double oe = 0.5 * ((double) l * l + (double) r * r);
        if (ie > 1.0e-6) // congela la medida en silencio (-60 dB)
        {
            inEnergy  = smooth * inEnergy  + (1.0 - smooth) * ie;
            outEnergy = smooth * outEnergy + (1.0 - smooth) * oe;
        }
        float target = 1.0f;
        if (autoGain && inEnergy > 1.0e-7 && outEnergy > 1.0e-7)
            target = juce::jlimit (0.25f, 4.0f, (float) std::sqrt (inEnergy / outEnergy));
        autoGainValue = gainSmooth * autoGainValue + (1.0f - gainSmooth) * target;

        l = juce::jlimit (-ceiling, ceiling, l * autoGainValue);
        r = juce::jlimit (-ceiling, ceiling, r * autoGainValue);

        const float trim = trimGain.getNextValue(), by = bypassMix.getNextValue();
        left[i]  = l * trim * (1.0f - by) + dl * by;
        right[i] = r * trim * (1.0f - by) + dr * by;

        atomicMax (outPeak[0], std::abs (left[i]));
        atomicMax (outPeak[1], std::abs (right[i]));
    }

    analyzer.process (left, right, numSamples);

    int s1, n1, s2, n2;
    scopeFifo.prepareToWrite (numSamples, s1, n1, s2, n2);
    for (int ch = 0; ch < 2; ++ch)
    {
        std::copy (io[ch], io[ch] + n1, scopeData[(size_t) ch].begin() + s1);
        std::copy (io[ch] + n1, io[ch] + n1 + n2, scopeData[(size_t) ch].begin() + s2);
    }
    scopeFifo.finishedWrite (n1 + n2);
}

void AnalogBusMasterAudioProcessor::processOversampled (float* left, float* right, int numSamples) noexcept
{
    const int model = (int) param ("console");
    // Neve: más asimetría (armónicos pares). API: rodilla más dura. SSL: la más limpia.
    const float bias  = model == 0 ? 0.22f : (model == 1 ? 0.12f : 0.05f);
    const float scale = model == 0 ? 0.90f : (model == 1 ? 1.20f : 0.60f);
    const float tanhBias = std::tanh (bias);

    const float thresh = param ("thresh");
    const int ratioIndex = (int) param ("ratio");
    const float ratio = ratioIndex == 0 ? 2.0f : (ratioIndex == 1 ? 4.0f : 10.0f);
    const float slope = 1.0f - 1.0f / ratio;
    const float knee = 6.0f;
    const bool autoRel = param ("autorel") > 0.5f;

    auto coeff = [this] (double seconds) { return (float) std::exp (-1.0 / (seconds * osRate)); };
    const float attack = coeff (param ("attack") * 0.001);
    const float release = coeff (autoRel ? 0.1 : param ("release") * 0.001);
    const float slowAttack = coeff (0.2), slowRelease = coeff (1.2);

    const bool mono = param ("mono") > 0.5f;
    const float ceiling = juce::Decibels::decibelsToGain (param ("ceiling"));
    const float clipKnee = ceiling * 0.8f;
    float* io[2] = { left, right };

    for (int i = 0; i < numSamples; ++i)
    {
        // a) Console drive
        const float k = driveGain.getNextValue() * scale;
        const float mix = consoleMix.getNextValue();
        const float ref = 0.25f; // a -12 dBFS el nivel se mantiene al subir Drive
        const float norm = 2.0f * ref / (std::tanh (k * ref + bias) - std::tanh (-k * ref + bias));

        for (size_t ch = 0; ch < 2; ++ch)
        {
            const float x = io[ch][i];
            const double sat = (std::tanh (k * x + bias) - tanhBias) * norm;
            const double y = sat - dcX[ch] + dcR * dcY[ch];
            dcX[ch] = sat;
            dcY[ch] = y;
            io[ch][i] = x + mix * ((float) y - x);
        }

        // b) VCA glue compressor (detección enlazada en estéreo)
        float detector = 0.0f;
        for (size_t ch = 0; ch < 2; ++ch)
            detector = std::max (detector, (float) std::abs (scFilter[ch].process (io[ch][i])));

        const float over = juce::Decibels::gainToDecibels (detector, -120.0f) - thresh;
        float target = 0.0f;
        if (over >= knee * 0.5f)
            target = slope * over;
        else if (over > -knee * 0.5f)
            target = slope * (over + knee * 0.5f) * (over + knee * 0.5f) / (2.0f * knee);

        const float cf = target > grFast ? attack : release;
        grFast = cf * grFast + (1.0f - cf) * target;
        float gr = grFast;
        if (autoRel)
        {
            const float cs = target > grSlow ? slowAttack : slowRelease;
            grSlow = cs * grSlow + (1.0f - cs) * target;
            gr = std::max (grFast, grSlow);
        }
        else
            grSlow = 0.0f;
        grBlockMax = std::max (grBlockMax, gr);

        const float compGain = juce::Decibels::decibelsToGain (-gr, -120.0f) * makeupGain.getNextValue();

        // c) Musical bus EQ
        for (size_t ch = 0; ch < 2; ++ch)
        {
            const double v = io[ch][i] * compGain;
            io[ch][i] = (float) eqAir[ch].process (eqMid[ch].process (eqLow[ch].process (v)));
        }

        // d) M/S stereo sculptor (cruce LR4: Mid queda alineado en fase con Side)
        double m = 0.5 * ((double) left[i] + right[i]);
        double s = 0.5 * ((double) left[i] - right[i]);
        const double low  = midLow[1].process (midLow[0].process (m));
        const double high = midHigh[1].process (midHigh[0].process (m));
        const double sideHp = sideHigh[1].process (sideHigh[0].process (s));
        if (mono)
        {
            m = low + high;
            s = sideHp;
        }
        s *= widthGain.getNextValue();
        left[i]  = (float) (m + s);
        right[i] = (float) (m - s);

        // e) Soft clipper
        const float drive = clipGain.getNextValue();
        for (size_t ch = 0; ch < 2; ++ch)
        {
            const float x = io[ch][i] * drive;
            const float a = std::abs (x);
            io[ch][i] = a <= clipKnee ? x
                                      : std::copysign (clipKnee + (ceiling - clipKnee)
                                                       * std::tanh ((a - clipKnee) / (ceiling - clipKnee)), x);
        }
    }
}

int AnalogBusMasterAudioProcessor::readScope (float* left, float* right, int maxSamples) noexcept
{
    int s1, n1, s2, n2;
    scopeFifo.prepareToRead (std::min (maxSamples, scopeFifo.getNumReady()), s1, n1, s2, n2);
    float* out[2] = { left, right };
    for (size_t ch = 0; ch < 2; ++ch)
    {
        std::copy (scopeData[ch].begin() + s1, scopeData[ch].begin() + s1 + n1, out[ch]);
        std::copy (scopeData[ch].begin() + s2, scopeData[ch].begin() + s2 + n2, out[ch] + n1);
    }
    scopeFifo.finishedRead (n1 + n2);
    return n1 + n2;
}

void AnalogBusMasterAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void AnalogBusMasterAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* AnalogBusMasterAudioProcessor::createEditor()
{
    return new AnalogBusMasterAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AnalogBusMasterAudioProcessor();
}
