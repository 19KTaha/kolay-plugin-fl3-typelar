// KolayTune - kolay autotune (VST3). Tum plugin tek dosyada: islemci + ekran.
#include "dsp/AutoTuneDSP.h"
#include "ui/KolayUI.h"

#include <atomic>

//==============================================================================
class KolayTuneProcessor : public juce::AudioProcessor
{
public:
    KolayTuneProcessor()
        : juce::AudioProcessor (BusesProperties()
                                    .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                    .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
          apvts (*this, nullptr, "KOLAYTUNE", createLayout())
    {
        keyP    = apvts.getRawParameterValue ("key");
        scaleP  = apvts.getRawParameterValue ("scale");
        speedP  = apvts.getRawParameterValue ("speed");
        amountP = apvts.getRawParameterValue ("amount");
        mixP    = apvts.getRawParameterValue ("mix");
    }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;

        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "key", 1 }, "Key",
            juce::StringArray { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));

        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "scale", 1 }, "Scale",
            juce::StringArray { kolay::tr ("Kromatik (her nota)"), kolay::tr ("Majör"), kolay::tr ("Minör"),
                                kolay::tr ("Majör Pentatonik"), kolay::tr ("Minör Pentatonik") }, 0));

        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "speed", 1 }, "Speed",
            juce::NormalisableRange<float> (0.0f, 1.0f), 0.8f, kolay::percentAttributes()));

        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "amount", 1 }, "Amount",
            juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f, kolay::percentAttributes()));

        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "mix", 1 }, "Mix",
            juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f, kolay::percentAttributes()));

        return layout;
    }

    //--------------------------------------------------------------------------
    const juce::String getName() const override { return "KolayTune"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override
    {
        const auto& out = layouts.getMainOutputChannelSet();
        if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
            return false;
        return out == layouts.getMainInputChannelSet();
    }

    void prepareToPlay (double sampleRate, int) override
    {
        dsp.prepare (sampleRate);
        setLatencySamples (dsp.latencySamples());
        prepared = true;
    }

    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();

        for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
            buffer.clear (c, 0, n);

        if (! prepared || buffer.getNumChannels() < 1)
            return;

        dsp.setKey ((int) keyP->load());
        dsp.setScale ((int) scaleP->load());
        const float sp = juce::jlimit (0.0f, 1.0f, speedP->load());
        dsp.setSpeedMs (300.0f * (1.0f - sp) * (1.0f - sp));   // sag uc = anlik (robot), sol uc = yavas (dogal)
        dsp.setAmount (amountP->load());
        dsp.setMix (mixP->load());

        float* l = buffer.getWritePointer (0);
        float* r = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
        dsp.process (l, r, n);

        correction.store (dsp.currentCorrectionSemitones());
    }

    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;

    void getStateInformation (juce::MemoryBlock& destData) override
    {
        if (auto xml = apvts.copyState().createXml())
            copyXmlToBinary (*xml, destData);
    }

    void setStateInformation (const void* data, int sizeInBytes) override
    {
        if (auto xml = getXmlFromBinary (data, sizeInBytes))
            if (xml->hasTagName (apvts.state.getType()))
                apvts.replaceState (juce::ValueTree::fromXml (*xml));
    }

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> correction { 0.0f };

private:
    std::atomic<float>* keyP = nullptr;
    std::atomic<float>* scaleP = nullptr;
    std::atomic<float>* speedP = nullptr;
    std::atomic<float>* amountP = nullptr;
    std::atomic<float>* mixP = nullptr;

    flp::AutoTuneDSP dsp;
    bool prepared = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KolayTuneProcessor)
};

//==============================================================================
class KolayTuneEditor : public juce::AudioProcessorEditor,
                        private juce::Timer
{
public:
    explicit KolayTuneEditor (KolayTuneProcessor& p)
        : juce::AudioProcessorEditor (&p),
          proc (p),
          speedKnob  (p.apvts, "speed",  kolay::tr ("Hız")),
          amountKnob (p.apvts, "amount", kolay::tr ("Güç")),
          mixKnob    (p.apvts, "mix",    kolay::tr ("Karışım"))
    {
        setLookAndFeel (&laf);

        // once secenekleri ekle, sonra parametreye bagla (secili deger dogru gelsin)
        if (auto* kp = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter ("key")))
            keyBox.addItemList (kp->choices, 1);
        if (auto* sp = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter ("scale")))
            scaleBox.addItemList (sp->choices, 1);
        keyAttach   = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "key", keyBox);
        scaleAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "scale", scaleBox);

        addAndMakeVisible (keyBox);
        addAndMakeVisible (scaleBox);

        keyLabel.setText (kolay::tr ("Şarkının tonu"), juce::dontSendNotification);
        scaleLabel.setText (kolay::tr ("Gam"), juce::dontSendNotification);
        for (auto* l : { &keyLabel, &scaleLabel })
        {
            l->setFont (kolay::plainFont (14.0f));
            l->setColour (juce::Label::textColourId, kolay::col::dim);
            addAndMakeVisible (*l);
        }

        addAndMakeVisible (speedKnob);
        addAndMakeVisible (amountKnob);
        addAndMakeVisible (mixKnob);

        setupPreset (presetNatural, kolay::tr ("Doğal"),         0.45f, 0.85f);
        setupPreset (presetModern,  kolay::tr ("Modern / Trap"), 0.85f, 1.00f);
        setupPreset (presetRobot,   kolay::tr ("Robot (T-Pain)"), 1.00f, 1.00f);

        infoLabel.setFont (kolay::plainFont (14.0f));
        infoLabel.setColour (juce::Label::textColourId, kolay::col::dim);
        infoLabel.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (infoLabel);

        setSize (640, 470);
        startTimerHz (20);
    }

    ~KolayTuneEditor() override
    {
        stopTimer();
        setLookAndFeel (nullptr);
    }

    void paint (juce::Graphics& g) override
    {
        kolay::paintBackground (g, getLocalBounds());
        kolay::paintTitle (g, getLocalBounds(), "KolayTune",
                           kolay::tr ("Sesi en yakın notaya kilitler. Tonu bilmiyorsan Kromatik bırak."));
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (24);
        r.removeFromTop (66);

        auto presets = r.removeFromTop (38);
        const int pw = (presets.getWidth() - 20) / 3;
        presetNatural.setBounds (presets.removeFromLeft (pw)); presets.removeFromLeft (10);
        presetModern.setBounds  (presets.removeFromLeft (pw)); presets.removeFromLeft (10);
        presetRobot.setBounds   (presets);

        r.removeFromTop (18);
        auto sel = r.removeFromTop (54);
        auto left = sel.removeFromLeft (sel.getWidth() / 2 - 8);
        sel.removeFromLeft (16);
        keyLabel.setBounds (left.removeFromTop (20));
        keyBox.setBounds (left.removeFromTop (32));
        scaleLabel.setBounds (sel.removeFromTop (20));
        scaleBox.setBounds (sel.removeFromTop (32));

        r.removeFromTop (14);
        infoLabel.setBounds (r.removeFromBottom (24));

        const int kw = r.getWidth() / 3;
        speedKnob.setBounds  (r.removeFromLeft (kw));
        amountKnob.setBounds (r.removeFromLeft (kw));
        mixKnob.setBounds    (r);
    }

private:
    void setupPreset (juce::TextButton& b, const juce::String& name, float speed, float amount)
    {
        b.setButtonText (name);
        b.onClick = [this, speed, amount]
        {
            kolay::setParam (proc.apvts, "speed", speed);
            kolay::setParam (proc.apvts, "amount", amount);
            kolay::setParam (proc.apvts, "mix", 1.0f);
        };
        addAndMakeVisible (b);
    }

    void timerCallback() override
    {
        const float c = proc.correction.load();
        if (std::fabs (c) < 0.02f)
            infoLabel.setText (kolay::tr ("Düzeltme: yok"), juce::dontSendNotification);
        else
            infoLabel.setText (kolay::tr ("Düzeltme: ") + juce::String (c, 2) + kolay::tr (" yarım ton"),
                               juce::dontSendNotification);
    }

    KolayTuneProcessor& proc;
    kolay::KolayLookAndFeel laf;

    kolay::Knob speedKnob, amountKnob, mixKnob;
    juce::ComboBox keyBox, scaleBox;
    juce::Label keyLabel, scaleLabel, infoLabel;
    juce::TextButton presetNatural, presetModern, presetRobot;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> keyAttach, scaleAttach;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KolayTuneEditor)
};

juce::AudioProcessorEditor* KolayTuneProcessor::createEditor() { return new KolayTuneEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KolayTuneProcessor(); }
