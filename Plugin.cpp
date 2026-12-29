#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

using APVTS = juce::AudioProcessorValueTreeState;
using Filter = juce::dsp::LinkwitzRileyFilter<float>;

// boosts in dB, saturation drive, max compression ratio, clip type: 0 soft, 1 hard, 2 fold
struct Mode { const char* name; float lo, mid, hi, drive, ratio; int clip; };
static const Mode modes[] = {
    { "Clean", 3, 2, 3, 2, 4, 0 },    { "Bass", 8, 1, 2, 2, 4, 0 },
    { "Bright", 2, 2, 8, 2, 4, 0 },   { "Fried", 7, 6, 7, 5, 4, 0 },
    { "Thick", 4, 6, 1, 3, 3, 0 },    { "Squashed", 4, 4, 4, 2, 12, 0 },
    { "808 Melt", 10, 3, 0, 6, 5, 0 },{ "Brick", 5, 3, 4, 4, 8, 1 },
    { "Razor", 2, 5, 8, 6, 3, 1 },    { "Warped", 5, 3, 2, 3, 4, 2 },
    { "Meltdown", 8, 8, 6, 8, 10, 2 },{ "Nuclear", 12, 9, 9, 12, 16, 1 },
    { "808 Stack", 9, 6, 3, 8, 4, 0 } };

static juce::StringArray modeNames()
{
    juce::StringArray s;
    for (auto& m : modes) s.add (m.name);
    return s;
}

struct Gooder : juce::AudioProcessor
{
    std::atomic<float> level { 0.0f };
    APVTS state { *this, nullptr, "state", layout() };
    Filter lowLP, restHP, midLP, highHP, lowAP;
    juce::dsp::Compressor<float> comp[3];
    juce::SmoothedValue<float> amount;

    Gooder() : AudioProcessor (BusesProperties()
        .withInput ("In", juce::AudioChannelSet::stereo())
        .withOutput ("Out", juce::AudioChannelSet::stereo())) {}

    static APVTS::ParameterLayout layout()
    {
        return {
            std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "amount", 1 }, "Amount", 0.0f, 1.0f, 0.35f),
            std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "mode", 1 }, "Mode",
                modeNames(), 0),
            std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "out", 1 }, "Output", -18.0f, 6.0f, 0.0f) };
    }

    void prepareToPlay (double rate, int block) override
    {
        juce::dsp::ProcessSpec spec { rate, (juce::uint32) block, 2 };
        for (auto* f : { &lowLP, &restHP, &midLP, &highHP, &lowAP }) f->prepare (spec);
        lowLP.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
        restHP.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
        midLP.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
        highHP.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
        lowAP.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
        lowLP.setCutoffFrequency (150.0f);  restHP.setCutoffFrequency (150.0f);
        midLP.setCutoffFrequency (3000.0f); highHP.setCutoffFrequency (3000.0f);
        lowAP.setCutoffFrequency (3000.0f);
        for (auto& c : comp) { c.prepare (spec); c.setAttack (8.0f); c.setRelease (90.0f); }
        amount.reset (rate, 0.03);
        amount.setCurrentAndTargetValue (*state.getRawParameterValue ("amount"));
    }
    void releaseResources() override {}

    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        auto out = l.getMainOutputChannelSet();
        return out == l.getMainInputChannelSet()
            && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const Mode& m = modes[(int) *state.getRawParameterValue ("mode")];
        const float boost[3] = { m.lo, m.mid, m.hi };
        const float out = juce::Decibels::decibelsToGain (state.getRawParameterValue ("out")->load());
        amount.setTargetValue (*state.getRawParameterValue ("amount"));

        const float a0 = amount.getCurrentValue();
        for (auto& c : comp) { c.setThreshold (-24.0f * a0); c.setRatio (1.0f + (m.ratio - 1.0f) * a0); }

        for (int i = 0; i < buf.getNumSamples(); ++i)
        {
            const float a = amount.getNextValue();
            const float drive = 1.0f + m.drive * a;
            float gain[3];
            for (int b = 0; b < 3; ++b) gain[b] = juce::Decibels::decibelsToGain (boost[b] * a);

            for (int ch = 0; ch < buf.getNumChannels(); ++ch)
            {
                const float x = buf.getSample (ch, i);
                const float low = lowAP.processSample (ch, lowLP.processSample (ch, x));
                const float rest = restHP.processSample (ch, x);
                const float band[3] = { low, midLP.processSample (ch, rest), highHP.processSample (ch, rest) };

                float y = 0.0f;
                for (int b = 0; b < 3; ++b) y += comp[b].processSample (ch, band[b]) * gain[b];

                const float d = y * drive;
                const float clipped = m.clip == 1 ? juce::jlimit (-1.0f, 1.0f, d)
                                    : m.clip == 2 ? std::sin (d)
                                    : std::tanh (d) / std::tanh (drive);
                y += a * (clipped - y);
                buf.setSample (ch, i, juce::jlimit (-1.0f, 1.0f, y) * out);
            }
        }
        level = buf.getMagnitude (0, buf.getNumSamples());
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Gooder"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& d) override
    {
        if (auto xml = state.copyState().createXml()) copyXmlToBinary (*xml, d);
    }
    void setStateInformation (const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary (data, size)) state.replaceState (juce::ValueTree::fromXml (*xml));
    }
};

struct Editor : juce::AudioProcessorEditor, juce::Timer
{
    Gooder& proc;
    float glow = 0.0f;
    void timerCallback() override
    {
        glow = juce::jmax (proc.level.load(), glow * 0.85f);
        repaint();
    }
    juce::Slider amount, out;
    juce::ComboBox mode;
    std::unique_ptr<APVTS::SliderAttachment> amountA, outA;
    std::unique_ptr<APVTS::ComboBoxAttachment> modeA;

    Editor (Gooder& p) : AudioProcessorEditor (p), proc (p)
    {
        amount.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        amount.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        amount.setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (0xffc6ff00));
        amount.setColour (juce::Slider::thumbColourId, juce::Colours::white);
        out.setSliderStyle (juce::Slider::LinearHorizontal);
        out.setTextValueSuffix (" dB");
        mode.addItemList (modeNames(), 1);
        for (juce::Component* c : { (juce::Component*) &amount, (juce::Component*) &out, (juce::Component*) &mode })
            addAndMakeVisible (c);
        amountA = std::make_unique<APVTS::SliderAttachment> (p.state, "amount", amount);
        outA = std::make_unique<APVTS::SliderAttachment> (p.state, "out", out);
        modeA = std::make_unique<APVTS::ComboBoxAttachment> (p.state, "mode", mode);
        setResizable (true, true);
        setResizeLimits (260, 330, 600, 760);
        setSize (300, 380);
        startTimerHz (30);
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff17121f));
        g.setColour (juce::Colour (0xffc6ff00));
        g.setFont (juce::FontOptions (40.0f, juce::Font::bold));
        g.drawText ("GOODER", 0, 14, getWidth(), 44, juce::Justification::centred);
        g.setColour (juce::Colour (0xffc6ff00).withAlpha (juce::jlimit (0.1f, 1.0f, glow)));
        g.fillRoundedRectangle (30.0f, 62.0f, getWidth() - 60.0f, 6.0f, 3.0f);
    }
    void resized() override
    {
        const int w = getWidth(), h = getHeight();
        amount.setBounds (40, 75, w - 80, h - 180);
        mode.setBounds (w / 2 - 75, h - 95, 150, 28);
        out.setBounds (30, h - 50, w - 60, 30);
    }
};

juce::AudioProcessorEditor* Gooder::createEditor() { return new Editor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Gooder(); }
