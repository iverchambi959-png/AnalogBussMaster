#include "PluginEditor.h"

namespace
{
    juce::Font font (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
    }

    void text (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, float size, juce::Colour c,
               juce::Justification j = juce::Justification::centred, bool bold = false)
    {
        g.setColour (c);
        g.setFont (font (size, bold));
        g.drawText (s, r, j, false);
    }

    void panel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title = {})
    {
        g.setColour (Theme::panel);
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (Theme::line);
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
        if (title.isNotEmpty())
            text (g, title, r.withHeight (28.0f).reduced (10.0f, 0.0f), 13.0f, Theme::amber,
                  juce::Justification::centredLeft, true);
    }

    juce::String db (float v, float floor = -90.0f)
    {
        return v <= floor ? juce::String ("--") : juce::String (v, 1);
    }

    void verticalMeter (juce::Graphics& g, juce::Rectangle<float> r, float valueDb, float lo, float hi)
    {
        g.setColour (Theme::inset);
        g.fillRect (r);
        const float norm = juce::jlimit (0.0f, 1.0f, (valueDb - lo) / (hi - lo));
        const int segments = (int) (r.getHeight() / 5.0f);
        for (int i = 0; i < segments; ++i)
        {
            const float t = (float) i / (float) segments;
            if (t >= norm)
                break;
            g.setColour (t > 0.92f ? Theme::red : (t > 0.7f ? Theme::amber : Theme::cyan));
            g.fillRect (r.getX() + 1.0f, r.getBottom() - (float) (i + 1) * 5.0f + 1.0f, r.getWidth() - 2.0f, 3.5f);
        }
    }

    void goniometer (juce::Graphics& g, juce::Rectangle<float> r, const AnalysisModel& m)
    {
        g.setColour (Theme::inset);
        g.fillRoundedRectangle (r, 6.0f);
        const auto c = r.getCentre();
        const float radius = 0.5f * std::min (r.getWidth(), r.getHeight()) - 8.0f;
        g.setColour (Theme::line);
        g.drawLine (c.x - radius * 0.7f, c.y - radius * 0.7f, c.x + radius * 0.7f, c.y + radius * 0.7f);
        g.drawLine (c.x + radius * 0.7f, c.y - radius * 0.7f, c.x - radius * 0.7f, c.y + radius * 0.7f);
        g.drawLine (c.x, c.y - radius, c.x, c.y + radius);
        g.setColour (Theme::cyan.withAlpha (0.65f));
        for (size_t i = 0; i < AnalysisModel::scopePoints; ++i)
        {
            const float l = m.scopeL[i], rr = m.scopeR[i];
            const float x = juce::jlimit (-1.0f, 1.0f, (rr - l) * 0.707f);
            const float y = juce::jlimit (-1.0f, 1.0f, (rr + l) * 0.707f);
            g.fillRect (c.x + x * radius, c.y - y * radius, 1.6f, 1.6f);
        }
        text (g, "L", { r.getX() + 6.0f, r.getY() + 4.0f, 14.0f, 14.0f }, 11.0f, Theme::dim);
        text (g, "R", { r.getRight() - 20.0f, r.getY() + 4.0f, 14.0f, 14.0f }, 11.0f, Theme::dim);
    }
}

//==============================================================================
BusLookAndFeel::BusLookAndFeel()
{
    setColour (juce::ComboBox::backgroundColourId, Theme::inset);
    setColour (juce::ComboBox::outlineColourId, Theme::line);
    setColour (juce::ComboBox::textColourId, Theme::text);
    setColour (juce::ComboBox::arrowColourId, Theme::amber);
    setColour (juce::PopupMenu::backgroundColourId, Theme::panel);
    setColour (juce::PopupMenu::textColourId, Theme::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Theme::amber);
    setColour (juce::PopupMenu::highlightedTextColourId, Theme::background);
    setColour (juce::Slider::textBoxTextColourId, Theme::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, Theme::dim);
}

void BusLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                       float startAngle, float endAngle, juce::Slider& slider)
{
    const auto area = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (3.0f);
    const float radius = 0.5f * std::min (area.getWidth(), area.getHeight());
    const auto c = area.getCentre();
    const float angle = startAngle + pos * (endAngle - startAngle);
    const bool bipolar = slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0;
    const float from = bipolar ? startAngle + (float) slider.valueToProportionOfLength (0.0) * (endAngle - startAngle)
                               : startAngle;

    juce::Path track, value;
    track.addCentredArc (c.x, c.y, radius, radius, 0.0f, startAngle, endAngle, true);
    value.addCentredArc (c.x, c.y, radius, radius, 0.0f, std::min (from, angle), std::max (from, angle), true);
    g.setColour (Theme::inset);
    g.strokePath (track, juce::PathStrokeType (3.5f));
    g.setColour (Theme::amber);
    g.strokePath (value, juce::PathStrokeType (3.5f));

    const float body = radius - 6.0f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4f59), c.x, c.y - body,
                                             juce::Colour (0xff1d1f24), c.x, c.y + body, false));
    g.fillEllipse (c.x - body, c.y - body, body * 2.0f, body * 2.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawEllipse (c.x - body, c.y - body, body * 2.0f, body * 2.0f, 1.0f);

    juce::Path pointer;
    pointer.addRoundedRectangle (-1.5f, -body + 2.0f, 3.0f, body * 0.55f, 1.5f);
    g.setColour (Theme::cyan);
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
}

void BusLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool)
{
    const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const auto accent = b.getName() == "bypass" ? Theme::red : Theme::cyan;
    g.setColour (b.getToggleState() ? accent.withAlpha (0.2f) : (over ? Theme::line : Theme::inset));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (b.getToggleState() ? accent : Theme::line);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
}

void BusLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    text (g, b.getButtonText(), b.getLocalBounds().toFloat(), 12.0f,
          b.getToggleState() ? Theme::text : Theme::dim, juce::Justification::centred, true);
}

//==============================================================================
AnalysisModel::AnalysisModel() : readL (1 << 15), readR (1 << 15)
{
    for (int i = 0; i < fftSize; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (fftSize - 1));
    spectrum.fill (-100.0f);
    hold.fill (-100.0f);
    bandDb.fill (-100.0f);
}

void AnalysisModel::update (AnalogBusMasterAudioProcessor& p)
{
    const int n = p.readScope (readL.data(), readR.data(), (int) readL.size());
    const double sr = p.getSampleRate() > 0.0 ? p.getSampleRate() : 48000.0;

    for (int i = 0; i < n; ++i)
    {
        std::copy (history.begin() + 1, history.end(), history.begin());
        history.back() = 0.5f * (readL[(size_t) i] + readR[(size_t) i]);
        if (++sinceFft >= fftSize / 2)
        {
            sinceFft = 0;
            runFft (sr);
        }
    }

    const int count = std::min (n, (int) scopePoints);
    if (count > 0)
    {
        std::copy (readL.begin() + (n - count), readL.begin() + n, scopeL.begin());
        std::copy (readR.begin() + (n - count), readR.begin() + n, scopeR.begin());
    }
    else
    {
        scopeL.fill (0.0f);
        scopeR.fill (0.0f);
        for (auto& v : spectrum)
            v = std::max (-100.0f, v - 1.5f);
        hasSignal = false;
    }

    for (size_t ch = 0; ch < 2; ++ch)
    {
        inLevel[ch] = std::max (inLevel[ch] - 1.2f, juce::Decibels::gainToDecibels (p.inPeak[ch].exchange (0.0f), -100.0f));
        outLevel[ch] = std::max (outLevel[ch] - 1.2f, juce::Decibels::gainToDecibels (p.outPeak[ch].exchange (0.0f), -100.0f));
    }
    const float newGr = p.gainReduction.exchange (0.0f);
    gr += (newGr - gr) * (newGr > gr ? 0.6f : 0.2f);
    const float vuTarget = juce::jlimit (-20.0f, 3.0f, (n > 0 ? p.analyzer.rmsDb.load() : -100.0f) + 12.0f);
    vuOut += (vuTarget - vuOut) * 0.25f;
    truePeakDb = juce::Decibels::gainToDecibels (p.analyzer.truePeak.load(), -100.0f);
}

void AnalysisModel::runFft (double sampleRate)
{
    fftData.fill (0.0f);
    for (size_t i = 0; i < fftSize; ++i)
        fftData[i] = history[i] * window[i];
    fft.performFrequencyOnlyForwardTransform (fftData.data());

    std::array<double, 4> power {};
    double total = 0.0;

    for (size_t k = 0; k < bins; ++k)
    {
        const float amp = fftData[k] * 4.0f / (float) fftSize; // senoide a 0 dBFS = 0 dB
        const float value = juce::Decibels::gainToDecibels (amp, -100.0f);
        spectrum[k] = value > spectrum[k] ? value : spectrum[k] * 0.7f + value * 0.3f;

        if (value >= hold[k]) { hold[k] = value; holdTimer[k] = 40; }
        else if (holdTimer[k] > 0) --holdTimer[k];
        else hold[k] = std::max (-100.0f, hold[k] - 0.8f);

        const double f = (double) k * sampleRate / fftSize;
        if (f < 20.0 || f > 20000.0)
            continue;
        const size_t band = f < 150.0 ? 0 : (f < 800.0 ? 1 : (f < 4000.0 ? 2 : 3));
        const double e = (double) amp * amp;
        power[band] += e;
        total += e;
    }

    hasSignal = total > 1.0e-6;
    if (! hasSignal)
        return;

    // Promedio lento (~1 s) y nivel relativo al total: no depende del volumen.
    double smoothedTotal = 0.0;
    for (size_t b = 0; b < 4; ++b)
    {
        bandPower[b] = 0.95 * bandPower[b] + 0.05 * power[b];
        smoothedTotal += bandPower[b];
    }
    for (size_t b = 0; b < 4; ++b)
        bandDb[b] = (float) (10.0 * std::log10 (std::max (bandPower[b] / std::max (smoothedTotal, 1.0e-20), 1.0e-10)));
}

//==============================================================================
ConsolePage::ConsolePage (AnalogBusMasterAudioProcessor& p, AnalysisModel& m) : Page (p, m)
{
    addKnob ("drive", "DRIVE", " dB");          // 0
    addKnob ("mix", "DRY / WET", " %");         // 1
    addKnob ("thresh", "THRESHOLD", " dB");     // 2
    addKnob ("attack", "ATTACK", " ms");        // 3
    addKnob ("release", "RELEASE", " ms");      // 4
    addKnob ("schpf", "SC HPF", " Hz");         // 5
    addKnob ("makeup", "MAKEUP", " dB");        // 6
    addKnob ("low", "LOW PUNCH 60", " dB");     // 7
    addKnob ("mid", "MID SCULPT 1.2k", " dB");  // 8
    addKnob ("air", "AIR BAND 15k", " dB");     // 9
    addKnob ("width", "WIDTH", " %");           // 10
    addKnob ("clipdrive", "CLIP DRIVE", " dB"); // 11
    addKnob ("ceiling", "CEILING", " dB");      // 12
    addKnob ("trim", "OUTPUT TRIM", " dB");     // 13

    addChoice (consoleType, "console");
    addChoice (ratio, "ratio");
    addToggle (autoRelease, "autorel", "AUTO REL");
    addToggle (monoMaker, "mono", "MONO <100 Hz");
}

void ConsolePage::addKnob (const char* id, const char* title, const char* suffix)
{
    auto k = std::make_unique<Knob>();
    k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 16);
    k->label.setText (title, juce::dontSendNotification);
    k->label.setJustificationType (juce::Justification::centred);
    k->label.setFont (font (11.0f, true));
    addAndMakeVisible (k->slider);
    addAndMakeVisible (k->label);
    k->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, id, k->slider);
    const juce::String unit (suffix);
    k->slider.textFromValueFunction = [unit] (double v) { return juce::String (v, 1) + unit; };
    k->slider.updateText();
    k->slider.setDoubleClickReturnValue (true, k->slider.getValueFromText (
        processor.apvts.getParameter (id)->getText (processor.apvts.getParameter (id)->getDefaultValue(), 32)));
    knobs.push_back (std::move (k));
}

void ConsolePage::addChoice (Choice& c, const char* id)
{
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (processor.apvts.getParameter (id)))
        c.box.addItemList (p->choices, 1);
    addAndMakeVisible (c.box);
    c.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, id, c.box);
}

void ConsolePage::addToggle (Toggle& t, const char* id, const char* title)
{
    t.button.setButtonText (title);
    t.button.setClickingTogglesState (true);
    addAndMakeVisible (t.button);
    t.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, id, t.button);
}

void ConsolePage::placeKnob (int index, juce::Rectangle<int> r)
{
    auto& k = *knobs[(size_t) index];
    k.label.setBounds (r.removeFromTop (16));
    k.slider.setBounds (r);
}

void ConsolePage::resized()
{
    // Módulos: x = 8, 218, 568, 778, 988 (el compresor ocupa doble columna de perillas)
    consoleType.box.setBounds (28, 40, 160, 26);
    placeKnob (0, { 53, 76, 110, 118 });
    placeKnob (1, { 53, 204, 110, 118 });

    ratio.box.setBounds (238, 40, 140, 26);
    autoRelease.button.setBounds (408, 40, 140, 26);
    placeKnob (2, { 228, 76, 110, 118 });
    placeKnob (3, { 338, 76, 110, 118 });
    placeKnob (4, { 448, 76, 110, 118 });
    placeKnob (5, { 283, 204, 110, 118 });
    placeKnob (6, { 393, 204, 110, 118 });

    placeKnob (7, { 618, 40, 100, 96 });
    placeKnob (8, { 618, 136, 100, 96 });
    placeKnob (9, { 618, 232, 100, 96 });

    monoMaker.button.setBounds (798, 40, 160, 26);
    placeKnob (10, { 813, 110, 130, 150 });

    placeKnob (11, { 1032, 40, 100, 96 });
    placeKnob (12, { 1032, 136, 100, 96 });
    placeKnob (13, { 1032, 232, 100, 96 });
}

void ConsolePage::drawVu (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title, float value,
                          float lo, float hi, bool reverse) const
{
    g.setColour (juce::Colour (0xfff1e4c3));
    g.fillRoundedRectangle (r, 6.0f);
    const juce::Point<float> pivot (r.getCentreX(), r.getBottom() - 22.0f);
    const float length = std::min (r.getHeight() - 50.0f, r.getWidth() * 0.45f);
    const float sweep = 0.9f;
    const juce::Colour ink (0xff25211a);

    for (int i = 0; i <= 10; ++i)
    {
        const float t = (float) i / 10.0f, a = -sweep + 2.0f * sweep * t;
        const juce::Point<float> dir (std::sin (a), -std::cos (a));
        g.setColour (! reverse && t > 0.86f ? Theme::red : ink);
        g.drawLine ({ pivot + dir * length, pivot + dir * (length + 7.0f) }, 1.4f);
        if (i % 5 == 0)
        {
            const float v = reverse ? hi - t * (hi - lo) : lo + t * (hi - lo);
            const auto p = pivot + dir * (length + 17.0f);
            text (g, juce::String (juce::roundToInt (v)), { p.x - 16.0f, p.y - 7.0f, 32.0f, 14.0f }, 11.0f, ink);
        }
    }

    float t = juce::jlimit (0.0f, 1.0f, (value - lo) / (hi - lo));
    if (reverse)
        t = 1.0f - t; // la aguja de GR parte de la derecha
    const float a = -sweep + 2.0f * sweep * t;
    g.setColour (ink);
    g.drawLine ({ pivot, pivot + juce::Point<float> (std::sin (a), -std::cos (a)) * (length + 4.0f) }, 2.0f);
    g.fillEllipse (pivot.x - 5.0f, pivot.y - 5.0f, 10.0f, 10.0f);
    text (g, title, r.withTop (r.getBottom() - 18.0f), 11.0f, ink, juce::Justification::centred, true);
}

void ConsolePage::paint (juce::Graphics& g)
{
    panel (g, { 8, 8, 200, 324 }, "1  CONSOLE DRIVE");
    panel (g, { 218, 8, 340, 324 }, "2  VCA GLUE COMP");
    panel (g, { 568, 8, 200, 324 }, "3  BUS EQ");
    panel (g, { 778, 8, 200, 324 }, "4  M/S STEREO");
    panel (g, { 988, 8, 184, 324 }, "5  SOFT CLIP");

    drawVu (g, { 8, 342, 300, 192 }, "GAIN REDUCTION (dB)", model.gr, 0.0f, 20.0f, true);
    drawVu (g, { 318, 342, 300, 192 }, "OUTPUT VU (0 VU = -12 dBFS RMS)", model.vuOut, -20.0f, 3.0f, false);

    panel (g, { 628, 342, 320, 192 });
    goniometer (g, { 692, 346, 192, 184 }, model);
    text (g, "M/S SCOPE", { 634, 512, 70, 14 }, 10.0f, Theme::dim, juce::Justification::centredLeft);

    panel (g, { 958, 342, 214, 192 });
    const std::array<float, 4> levels { model.inLevel[0], model.inLevel[1], model.outLevel[0], model.outLevel[1] };
    const std::array<float, 4> xs { 978.0f, 1002.0f, 1062.0f, 1086.0f };
    for (size_t i = 0; i < 4; ++i)
        verticalMeter (g, { xs[i], 352, 18, 156 }, levels[i], -48.0f, 0.0f);
    text (g, "IN", { 978, 512, 42, 16 }, 11.0f, Theme::dim);
    text (g, "OUT", { 1062, 512, 42, 16 }, 11.0f, Theme::dim);
    for (int v : { 0, -12, -24, -36, -48 })
        text (g, juce::String (v), { 1112, 346.0f + 156.0f * (float) -v / 48.0f, 40, 12 }, 10.0f, Theme::dim);
}

//==============================================================================
juce::Rectangle<float> MeterPage::plotArea() const { return { 50.0f, 40.0f, 840.0f, 466.0f }; }

void MeterPage::mouseMove (const juce::MouseEvent& e)
{
    hoverX = plotArea().contains (e.position) ? e.position.x : -1.0f;
    repaint();
}

void MeterPage::mouseExit (const juce::MouseEvent&) { hoverX = -1.0f; repaint(); }

void MeterPage::mouseDown (const juce::MouseEvent& e)
{
    if (e.position.x > 915.0f) // clic en el panel de loudness: reinicia integrado y true peak
        processor.analyzer.resetRequest = true;
}

void MeterPage::paint (juce::Graphics& g)
{
    panel (g, { 8, 8, 900, 526 }, "FFT SPECTRUM  (2048)");
    const auto plot = plotArea();
    g.setColour (Theme::inset);
    g.fillRect (plot);

    const float minDb = -90.0f, maxDb = 0.0f;
    const double sr = processor.getSampleRate() > 0.0 ? processor.getSampleRate() : 48000.0;
    auto xForFreq = [&] (double f) { return plot.getX() + plot.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0)); };
    auto freqForX = [&] (float x) { return 20.0 * std::pow (1000.0, (double) ((x - plot.getX()) / plot.getWidth())); };
    auto yForDb = [&] (float v) { return juce::jmap (juce::jlimit (minDb, maxDb, v), minDb, maxDb, plot.getBottom(), plot.getY()); };

    for (double f : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
    {
        const float x = xForFreq (f);
        g.setColour (Theme::line);
        g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        text (g, f < 1000.0 ? juce::String ((int) f) : juce::String ((int) (f / 1000.0)) + "k",
              { x - 20.0f, plot.getBottom() + 4.0f, 40.0f, 14.0f }, 11.0f, Theme::dim);
    }
    for (int v = 0; v >= -90; v -= 10)
    {
        const float y = yForDb ((float) v);
        g.setColour (Theme::line);
        g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
        text (g, juce::String (v), { 12.0f, y - 7.0f, 32.0f, 14.0f }, 11.0f, Theme::dim, juce::Justification::centredRight);
    }

    // Valor por píxel: interpola en graves y toma el máximo de los bins en agudos.
    auto valueAt = [&] (const std::array<float, AnalysisModel::bins>& data, float x)
    {
        const double a = freqForX (x - 1.0f) * AnalysisModel::fftSize / sr;
        const double b = freqForX (x + 1.0f) * AnalysisModel::fftSize / sr;
        const int last = AnalysisModel::bins - 1;
        if (b - a < 1.0)
        {
            const double pos = juce::jlimit (0.0, (double) last - 1.0, 0.5 * (a + b));
            const int i = (int) pos;
            const float t = (float) (pos - i);
            return data[(size_t) i] * (1.0f - t) + data[(size_t) i + 1] * t;
        }
        float m = -100.0f;
        for (int i = juce::jlimit (0, last, (int) a); i <= juce::jlimit (0, last, (int) b); ++i)
            m = std::max (m, data[(size_t) i]);
        return m;
    };

    juce::Path curve, holdCurve;
    for (float x = plot.getX(); x <= plot.getRight(); x += 2.0f)
    {
        const float y = yForDb (valueAt (model.spectrum, x)), h = yForDb (valueAt (model.hold, x));
        if (x <= plot.getX()) { curve.startNewSubPath (x, y); holdCurve.startNewSubPath (x, h); }
        else                  { curve.lineTo (x, y); holdCurve.lineTo (x, h); }
    }
    curve = curve.createPathWithRoundedCorners (6.0f);
    juce::Path fill (curve);
    fill.lineTo (plot.getRight(), plot.getBottom());
    fill.lineTo (plot.getX(), plot.getBottom());
    fill.closeSubPath();

    g.setGradientFill (juce::ColourGradient (Theme::cyan.withAlpha (0.45f), 0.0f, plot.getY(),
                                             Theme::cyan.withAlpha (0.04f), 0.0f, plot.getBottom(), false));
    g.fillPath (fill);
    g.setColour (Theme::amber.withAlpha (0.85f));
    g.strokePath (holdCurve.createPathWithRoundedCorners (6.0f), juce::PathStrokeType (1.2f));
    g.setColour (Theme::cyan);
    g.strokePath (curve, juce::PathStrokeType (1.8f));

    if (hoverX >= 0.0f)
    {
        const double f = freqForX (hoverX);
        const float v = valueAt (model.spectrum, hoverX);
        const int midi = juce::roundToInt (69.0 + 12.0 * std::log2 (f / 440.0));
        const auto label = (f < 1000.0 ? juce::String (f, 0) + " Hz" : juce::String (f / 1000.0, 2) + " kHz")
                           + " (" + juce::MidiMessage::getMidiNoteName (midi, true, true, 4) + ")   " + db (v) + " dB";
        g.setColour (Theme::cyan.withAlpha (0.7f));
        g.drawVerticalLine ((int) hoverX, plot.getY(), plot.getBottom());
        g.fillEllipse (hoverX - 4.0f, yForDb (v) - 4.0f, 8.0f, 8.0f);
        const float bx = hoverX + 190.0f < plot.getRight() ? hoverX + 8.0f : hoverX - 188.0f;
        g.setColour (Theme::panel);
        g.fillRoundedRectangle (bx, plot.getY() + 10.0f, 180.0f, 24.0f, 4.0f);
        text (g, label, { bx, plot.getY() + 10.0f, 180.0f, 24.0f }, 12.0f, Theme::text);
    }

    panel (g, { 918, 8, 254, 526 }, "LOUDNESS");
    const auto& a = processor.analyzer;
    const std::array<float, 4> values { a.momentary.load(), a.shortTerm.load(), a.integrated.load(), model.truePeakDb };
    const std::array<const char*, 4> names { "MOM", "S-T", "INT", "TP" };
    for (size_t i = 0; i < 4; ++i)
    {
        const float x = 934.0f + 58.0f * (float) i;
        const bool tp = i == 3;
        text (g, names[i], { x - 8.0f, 40.0f, 52.0f, 14.0f }, 11.0f, Theme::dim);
        text (g, db (values[i]), { x - 8.0f, 56.0f, 52.0f, 18.0f }, 14.0f,
              tp && values[i] > -0.3f ? Theme::red : Theme::amber, juce::Justification::centred, true);
        verticalMeter (g, { x + 6.0f, 84.0f, 24.0f, 390.0f }, values[i], tp ? -36.0f : -36.0f, tp ? 3.0f : 0.0f);
        text (g, tp ? "dBTP" : "LUFS", { x - 8.0f, 478.0f, 52.0f, 14.0f }, 10.0f, Theme::dim);
    }
    text (g, "RMS " + db (a.rmsDb.load()) + " dBFS", { 930, 496, 230, 16 }, 12.0f, Theme::text);
    text (g, "Clic en este panel: reinicia INT / TP", { 930, 514, 230, 14 }, 10.0f, Theme::dim);
}

//==============================================================================
void BalancePage::paint (juce::Graphics& g)
{
    struct Target { float low, lowMid, highMid, air; };
    // Referencias orientativas (dB de cada banda respecto a la energía total), tolerancia +/- 3 dB.
    static const std::array<Target, 3> targets {{ { -2.0f, -7.0f, -11.0f, -16.0f },    // Urban/Trap
                                                  { -5.0f, -5.0f,  -8.0f, -14.0f },    // Pop
                                                  { -2.0f, -8.0f, -10.0f, -15.0f } }}; // Club
    static const std::array<const char*, 3> genreNames { "URBAN / TRAP", "POP", "CLUB" };
    const auto genre = (size_t) juce::jlimit (0, 2, (int) processor.apvts.getRawParameterValue ("genre")->load());
    const std::array<float, 4> target { targets[genre].low, targets[genre].lowMid, targets[genre].highMid, targets[genre].air };
    const float tolerance = 3.0f;

    panel (g, { 8, 8, 1164, 312 }, juce::String ("TONAL BALANCE TARGET  -  ") + genreNames[genre]);
    const std::array<const char*, 4> names { "LOW / SUB", "LOW-MID", "HIGH-MID", "AIR / HIGHS" };
    const std::array<const char*, 4> ranges { "20 - 150 Hz", "150 - 800 Hz", "800 Hz - 4 kHz", "4 - 20 kHz" };
    auto yFor = [] (float v) { return juce::jmap (juce::jlimit (-30.0f, 0.0f, v), -30.0f, 0.0f, 270.0f, 82.0f); };

    for (size_t i = 0; i < 4; ++i)
    {
        const float x = 18.0f + 287.0f * (float) i, cx = x + 140.0f;
        text (g, names[i], { x, 36.0f, 280.0f, 16.0f }, 13.0f, Theme::text, juce::Justification::centred, true);
        text (g, ranges[i], { x, 53.0f, 280.0f, 14.0f }, 11.0f, Theme::dim);
        g.setColour (Theme::inset);
        g.fillRoundedRectangle (cx - 14.0f, 76.0f, 28.0f, 200.0f, 5.0f);

        const float value = model.bandDb[i], diff = value - target[i];
        const bool live = model.hasSignal && value > -99.0f;
        const bool ok = std::abs (diff) <= tolerance;
        const auto colour = ! live ? Theme::dim : (ok ? Theme::green : Theme::amber);

        if (live)
        {
            const float y = yFor (value);
            g.setGradientFill (juce::ColourGradient (Theme::amber, 0.0f, y, Theme::cyan, 0.0f, 270.0f, false));
            g.fillRect (cx - 7.0f, y, 14.0f, std::max (1.0f, 270.0f - y));
        }

        const juce::Rectangle<float> box (cx - 60.0f, yFor (target[i] + tolerance), 120.0f,
                                          yFor (target[i] - tolerance) - yFor (target[i] + tolerance));
        g.setColour (colour.withAlpha (0.14f));
        g.fillRect (box);
        g.setColour (colour);
        g.drawRect (box, 1.5f);

        juce::String status = "SIN AUDIO";
        if (live)
            status = ok ? "OPTIMAL" : (diff > 0.0f ? "HIGH  +" : "LOW  ") + juce::String (diff, 1) + " dB";
        text (g, status, { x, 284.0f, 280.0f, 22.0f }, 13.0f, colour, juce::Justification::centred, true);
    }

    panel (g, { 8, 328, 934, 206 }, "MULTI-BAND PHASE CORRELATION");
    const std::array<const char*, 3> bandNames { "BASS", "MIDS", "HIGHS" };
    const std::array<const char*, 3> bandRanges { "< 150 Hz", "150 Hz - 4 kHz", "> 4 kHz" };
    const float left = 140.0f, width = 560.0f, mid = left + width * 0.5f;
    text (g, "-1", { left - 10, 350, 20, 14 }, 11.0f, Theme::dim);
    text (g, "0", { mid - 10, 350, 20, 14 }, 11.0f, Theme::dim);
    text (g, "+1", { left + width - 10, 350, 20, 14 }, 11.0f, Theme::dim);

    for (size_t i = 0; i < 3; ++i)
    {
        const float y = 368.0f + 55.0f * (float) i;
        const float corr = processor.analyzer.correlation[i].load();
        const bool valid = model.hasSignal && processor.analyzer.correlationValid[i].load();
        const bool risk = valid && corr < 0.0f;

        text (g, bandNames[i], { 22, y, 100, 18 }, 13.0f, Theme::text, juce::Justification::centredLeft, true);
        text (g, bandRanges[i], { 22, y + 18, 110, 14 }, 11.0f, Theme::dim, juce::Justification::centredLeft);
        g.setColour (Theme::inset);
        g.fillRoundedRectangle (left, y + 4, width, 22.0f, 4.0f);

        if (valid)
        {
            const float end = mid + corr * width * 0.5f;
            g.setColour (risk ? Theme::red : Theme::green);
            g.fillRect (std::min (mid, end), y + 8, std::abs (end - mid), 14.0f);
        }
        g.setColour (Theme::text.withAlpha (0.6f));
        g.drawVerticalLine ((int) mid, y + 2, y + 28);

        const juce::Rectangle<float> badge (718.0f, y + 2, 210.0f, 26.0f);
        const auto colour = ! valid ? Theme::dim : (risk ? Theme::red : Theme::green);
        g.setColour (colour.withAlpha (risk ? 0.25f : 0.12f));
        g.fillRoundedRectangle (badge, 4.0f);
        juce::String status = "--";
        if (valid)
            status = (corr >= 0.0f ? "+" : "") + juce::String (corr, 2)
                     + (risk ? "  PHASE CANCEL RISK" : (i == 0 && corr > 0.8f ? "  MONO SAFE" : "  OK"));
        text (g, status, badge, 12.0f, colour, juce::Justification::centred, true);
    }

    panel (g, { 952, 328, 220, 206 });
    goniometer (g, { 962, 336, 200, 190 }, model);
}

//==============================================================================
AnalogBusMasterAudioProcessorEditor::AnalogBusMasterAudioProcessorEditor (AnalogBusMasterAudioProcessor& p)
    : AudioProcessorEditor (p), processor (p),
      consolePage (p, model), meterPage (p, model), balancePage (p, model)
{
    setLookAndFeel (&lookAndFeel);

    const std::array<const char*, 3> names { "1: CONSOLE", "2: LOGIC METER", "3: BALANCE & PHASE" };
    for (size_t i = 0; i < 3; ++i)
    {
        tabs[i].setButtonText (names[i]);
        tabs[i].setClickingTogglesState (true);
        tabs[i].setRadioGroupId (1001);
        tabs[i].onClick = [this, i] { if (tabs[i].getToggleState()) showPage ((int) i); };
        addAndMakeVisible (tabs[i]);
    }

    addChildComponent (consolePage);
    addChildComponent (meterPage);
    addChildComponent (balancePage);

    genre.addItemList ({ "Urban/Trap", "Pop", "Club" }, 1);
    addAndMakeVisible (genre);
    autoGain.setClickingTogglesState (true);
    bypass.setClickingTogglesState (true);
    bypass.setName ("bypass");
    addAndMakeVisible (autoGain);
    addAndMakeVisible (bypass);

    genreAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "genre", genre);
    autoGainAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "autogain", autoGain);
    bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "bypass", bypass);

    // Descarta audio antiguo acumulado mientras la ventana estaba cerrada.
    p.readScope (model.readL.data(), model.readR.data(), (int) model.readL.size());

    setSize (1180, 640);
    showPage ((int) p.apvts.state.getProperty ("page", 0));
    startTimerHz (30);
}

AnalogBusMasterAudioProcessorEditor::~AnalogBusMasterAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void AnalogBusMasterAudioProcessorEditor::showPage (int index)
{
    index = juce::jlimit (0, 2, index);
    tabs[(size_t) index].setToggleState (true, juce::dontSendNotification);
    consolePage.setVisible (index == 0);
    meterPage.setVisible (index == 1);
    balancePage.setVisible (index == 2);
    processor.apvts.state.setProperty ("page", index, nullptr);
}

void AnalogBusMasterAudioProcessorEditor::timerCallback()
{
    model.update (processor);
    for (juce::Component* page : { (juce::Component*) &consolePage, (juce::Component*) &meterPage, (juce::Component*) &balancePage })
        if (page->isVisible())
            page->repaint();
}

void AnalogBusMasterAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (Theme::background);
    g.setColour (Theme::panel);
    g.fillRect (0, 0, getWidth(), 66);
    g.setColour (Theme::line);
    g.drawHorizontalLine (66, 0.0f, (float) getWidth());

    text (g, "ANALOG", { 18, 9, 170, 26 }, 24.0f, Theme::text, juce::Justification::centredLeft, true);
    text (g, "BUS MASTER", { 18, 35, 170, 20 }, 17.0f, Theme::amber, juce::Justification::centredLeft, true);

    const juce::Rectangle<float> badge (164, 22, 134, 22);
    g.setColour (Theme::cyan.withAlpha (0.15f));
    g.fillRoundedRectangle (badge, 4.0f);
    g.setColour (Theme::cyan);
    g.drawRoundedRectangle (badge, 4.0f, 1.0f);
    text (g, "4X OVERSAMPLING", badge, 11.0f, Theme::cyan, juce::Justification::centred, true);

    text (g, "ANALOG BUS MASTER   |   VST3   |   4x Oversampling   |   Latency: "
             + juce::String (processor.getLatencySamples()) + " spls",
          { 14, 616, 700, 20 }, 11.0f, Theme::dim, juce::Justification::centredLeft);
}

void AnalogBusMasterAudioProcessorEditor::resized()
{
    tabs[0].setBounds (314, 18, 108, 30);
    tabs[1].setBounds (426, 18, 130, 30);
    tabs[2].setBounds (560, 18, 172, 30);
    genre.setBounds (850, 18, 120, 30);
    autoGain.setBounds (978, 18, 100, 30);
    bypass.setBounds (1086, 18, 80, 30);

    const juce::Rectangle<int> content (0, 70, 1180, 542);
    consolePage.setBounds (content);
    meterPage.setBounds (content);
    balancePage.setBounds (content);
}
