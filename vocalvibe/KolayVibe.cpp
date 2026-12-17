// KolayVibe - uzgun sarki / rage icin kolay vokal efekti (VST3). Tek dosya: islemci + ekran.
#include "dsp/VocalVibeDSP.h"
#include "ui/KolayUI.h"

#include <atomic>

//==============================================================================
class KolayVibeProcessor : public juce::AudioProcessor
{
public:
    KolayVibeProcessor()
        : juce::AudioProcessor (BusesProperties()
                                    .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                    .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
          apvts (*this, nullptr, "KOLAYVIBE", createLayout())
    {
        toneP    = apvts.getRawParameterValue ("tone");
        gritP    = apvts.getRawParameterValue ("grit");
        lofiP    = apvts.getRawParameterValue ("lofi");
        squeezeP = apvts.getRawParameterValue ("squeeze");
        widthP   = apvts.getRawParameterValue ("width");
        echoP    = apvts.getRawParameterValue ("echo");
        spaceP   = apvts.getRawParameterValue ("space");
        echoTimeP = apvts.getRawParameterValue ("echotime");
        outP     = apvts.getRawParameterValue ("out");
    }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;

        auto pct = [&layout] (const char* id, const char* name, float def)
        {
            layout.add (std::make_unique<juce::AudioParameterFloat> (
                juce::ParameterID { id, 1 }, name,
                juce::NormalisableRange<float> (0.0f, 1.0f), def, kolay::percentAttributes()));
        };

        // Ton: 0 = karanlik, %50 = normal, %100 = parlak
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "tone", 1 }, "Tone",
            juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int)
                {
                    if (v < 0.47f) return kolay::tr ("Karanlık ") + juce::String (juce::roundToInt ((0.5f - v) * 200.0f)) + " %";
                    if (v > 0.53f) return kolay::tr ("Parlak ") + juce::String (juce::roundToInt ((v - 0.5f) * 200.0f)) + " %";
                    return kolay::tr ("Normal");
                })));

        pct ("grit", "Grit", 0.0f);
        pct ("lofi", "LoFi", 0.0f);
        pct ("squeeze", "Squeeze", 0.0f);
        pct ("width", "Width", 0.0f);
        pct ("echo", "Echo", 0.0f);
        pct ("space", "Space", 0.0f);

        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "echotime", 1 }, "Echo Time",
            juce::NormalisableRange<float> (0.10f, 0.80f), 0.375f,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 1000.0f)) + " ms"; })));

        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "out", 1 }, "Output",
            juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; })));

        return layout;
    }

    //--------------------------------------------------------------------------
    const juce::String getName() const override { return "KolayVibe"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override
    {
        return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
            && layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo();
    }

    void prepareToPlay (double sampleRate, int) override
    {
        dsp.prepare (sampleRate);
        prepared = true;
    }

    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();

        for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
            buffer.clear (c, 0, n);

        if (! prepared || buffer.getNumChannels() < 2)
            return;

        flp::VibeParams vp;
        vp.tone        = toneP->load();
        vp.grit        = gritP->load();
        vp.lofi        = lofiP->load();
        vp.squeeze     = squeezeP->load();
        vp.width       = widthP->load();
        vp.echo        = echoP->load();
        vp.space       = spaceP->load();
        vp.echoSeconds = echoTimeP->load();
        vp.outDb       = outP->load();
        dsp.setParams (vp);

        dsp.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n);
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

private:
    std::atomic<float>* toneP = nullptr;
    std::atomic<float>* gritP = nullptr;
    std::atomic<float>* lofiP = nullptr;
    std::atomic<float>* squeezeP = nullptr;
    std::atomic<float>* widthP = nullptr;
    std::atomic<float>* echoP = nullptr;
    std::atomic<float>* spaceP = nullptr;
    std::atomic<float>* echoTimeP = nullptr;
    std::atomic<float>* outP = nullptr;

    flp::VocalVibeDSP dsp;
    bool prepared = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KolayVibeProcessor)
};

//==============================================================================
class KolayVibeEditor : public juce::AudioProcessorEditor
{
public:
    explicit KolayVibeEditor (KolayVibeProcessor& p)
        : juce::AudioProcessorEditor (&p),
          proc (p),
          tone    (p.apvts, "tone",     kolay::tr ("Ton")),
          grit    (p.apvts, "grit",     kolay::tr ("Kirli (Grit)")),
          lofi    (p.apvts, "lofi",     "Lo-Fi"),
          squeeze (p.apvts, "squeeze",  kolay::tr ("Sıkıştır")),
          width   (p.apvts, "width",    kolay::tr ("Genişlik")),
          echo    (p.apvts, "echo",     kolay::tr ("Yankı (Echo)")),
          space   (p.apvts, "space",    "Uzay (Reverb)"),
          echoTime(p.apvts, "echotime", kolay::tr ("Yankı Hızı")),
          out     (p.apvts, "out",      kolay::tr ("Ses Seviyesi"))
    {
        setLookAndFeel (&laf);

        for (auto* k : { &tone, &grit, &lofi, &squeeze, &width, &echo, &space, &echoTime, &out })
            addAndMakeVisible (*k);

        // Hazir ayarlar: { ton, grit, lofi, squeeze, width, echo, space, echoSure, cikis dB }
        setupPreset (presetSad,   kolay::tr ("Üzgün"),            { 0.35f, 0.10f, 0.30f, 0.35f, 0.55f, 0.30f, 0.55f, 0.375f, -2.0f });
        setupPreset (presetRage,  "Rage",                         { 0.78f, 0.70f, 0.10f, 0.75f, 0.35f, 0.20f, 0.15f, 0.375f, -3.0f });
        setupPreset (presetClean, kolay::tr ("Sıfırla (temiz)"),  { 0.50f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.375f,  0.0f });

        setSize (800, 580);
    }

    ~KolayVibeEditor() override { setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        kolay::paintBackground (g, getLocalBounds());
        kolay::paintTitle (g, getLocalBounds(), "KolayVibe",
                           kolay::tr ("Önce bir hazır ayar seç, sonra knobları kendi zevkine göre çevir."));
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (24);
        r.removeFromTop (66);

        auto presets = r.removeFromTop (38);
        const int pw = (presets.getWidth() - 20) / 3;
        presetSad.setBounds   (presets.removeFromLeft (pw)); presets.removeFromLeft (10);
        presetRage.setBounds  (presets.removeFromLeft (pw)); presets.removeFromLeft (10);
        presetClean.setBounds (presets);

        r.removeFromTop (12);
        auto row1 = r.removeFromTop (r.getHeight() / 2);
        auto row2 = r;

        const int w5 = row1.getWidth() / 5;
        for (auto* k : { &tone, &grit, &lofi, &squeeze, &width })
            k->setBounds (row1.removeFromLeft (w5));

        row2.reduce (w5 / 2, 0);
        const int w4 = row2.getWidth() / 4;
        for (auto* k : { &echo, &space, &echoTime, &out })
            k->setBounds (row2.removeFromLeft (w4));
    }

private:
    struct Values { float tone, grit, lofi, squeeze, width, echo, space, echoTime, outDb; };

    void setupPreset (juce::TextButton& b, const juce::String& name, Values v)
    {
        b.setButtonText (name);
        b.onClick = [this, v]
        {
            kolay::setParam (proc.apvts, "tone", v.tone);
            kolay::setParam (proc.apvts, "grit", v.grit);
            kolay::setParam (proc.apvts, "lofi", v.lofi);
            kolay::setParam (proc.apvts, "squeeze", v.squeeze);
            kolay::setParam (proc.apvts, "width", v.width);
            kolay::setParam (proc.apvts, "echo", v.echo);
            kolay::setParam (proc.apvts, "space", v.space);
            kolay::setParam (proc.apvts, "echotime", v.echoTime);
            kolay::setParam (proc.apvts, "out", v.outDb);
        };
        addAndMakeVisible (b);
    }

    KolayVibeProcessor& proc;
    kolay::KolayLookAndFeel laf;

    kolay::Knob tone, grit, lofi, squeeze, width, echo, space, echoTime, out;
    juce::TextButton presetSad, presetRage, presetClean;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KolayVibeEditor)
};

juce::AudioProcessorEditor* KolayVibeProcessor::createEditor() { return new KolayVibeEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KolayVibeProcessor(); }
