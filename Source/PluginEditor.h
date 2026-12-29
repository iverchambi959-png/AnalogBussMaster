#pragma once

#include "PluginProcessor.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

namespace Theme
{
    const juce::Colour background { 0xff1a1c20 }, panel { 0xff23262c }, inset { 0xff15171a },
                       line { 0xff3a3e46 }, text { 0xffe4e6ea }, dim { 0xff8b919c },
                       amber { 0xfff5a623 }, cyan { 0xff00c8ff }, green { 0xff3ddc84 }, red { 0xffff4d3d };
}

class BusLookAndFeel : public juce::LookAndFeel_V4
{
public:
    BusLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
};

// Datos de análisis calculados en el hilo de la interfaz a partir del FIFO.
struct AnalysisModel
{
    static constexpr int fftOrder = 11, fftSize = 1 << fftOrder, bins = fftSize / 2, scopePoints = 512;

    AnalysisModel();
    void update (AnalogBusMasterAudioProcessor&);
    void runFft (double sampleRate);

    juce::dsp::FFT fft { fftOrder };
    std::array<float, fftSize> history {}, window {};
    std::array<float, fftSize * 2> fftData {};
    std::array<float, bins> spectrum {}, hold {};
    std::array<int, bins> holdTimer {};
    std::array<double, 4> bandPower {};
    std::array<float, 4> bandDb {};
    bool hasSignal = false;
    std::array<float, scopePoints> scopeL {}, scopeR {};
    std::vector<float> readL, readR;
    int sinceFft = 0;

    // Balística de medidores
    std::array<float, 2> inLevel { -100.0f, -100.0f }, outLevel { -100.0f, -100.0f };
    float gr = 0.0f, vuOut = -40.0f, truePeakDb = -100.0f;
};

class Page : public juce::Component
{
public:
    Page (AnalogBusMasterAudioProcessor& p, AnalysisModel& m) : processor (p), model (m) {}
protected:
    AnalogBusMasterAudioProcessor& processor;
    AnalysisModel& model;
};

class ConsolePage : public Page
{
public:
    ConsolePage (AnalogBusMasterAudioProcessor&, AnalysisModel&);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };
    struct Choice
    {
        juce::ComboBox box;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
    };
    struct Toggle
    {
        juce::TextButton button;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
    };

    void addKnob (const char* id, const char* title, const char* suffix);
    void addChoice (Choice&, const char* id);
    void addToggle (Toggle&, const char* id, const char* title);
    void placeKnob (int index, juce::Rectangle<int>);
    void drawVu (juce::Graphics&, juce::Rectangle<float>, const juce::String& title, float value,
                 float lo, float hi, bool reverse) const;

    std::vector<std::unique_ptr<Knob>> knobs;
    Choice consoleType, ratio;
    Toggle autoRelease, monoMaker;
};

class MeterPage : public Page
{
public:
    using Page::Page;
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> plotArea() const;
    float hoverX = -1.0f;
};

class BalancePage : public Page
{
public:
    using Page::Page;
    void paint (juce::Graphics&) override;
};

class AnalogBusMasterAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit AnalogBusMasterAudioProcessorEditor (AnalogBusMasterAudioProcessor&);
    ~AnalogBusMasterAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void showPage (int index);

private:
    void timerCallback() override;

    AnalogBusMasterAudioProcessor& processor;
    BusLookAndFeel lookAndFeel;
    AnalysisModel model;
    ConsolePage consolePage;
    MeterPage meterPage;
    BalancePage balancePage;

    std::array<juce::TextButton, 3> tabs;
    juce::ComboBox genre;
    juce::TextButton autoGain { "AUTO-GAIN" }, bypass { "BYPASS" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> genreAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoGainAttachment, bypassAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AnalogBusMasterAudioProcessorEditor)
};
