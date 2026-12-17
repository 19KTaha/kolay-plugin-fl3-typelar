// KolayMix - kolay vokal mix plugini (VST3). Tek dosya: islemci + ekran.
#include "dsp/VocalMixDSP.h"
#include "ui/KolayUI.h"

#include <atomic>

//==============================================================================
class KolayMixProcessor : public juce::AudioProcessor
{
public:
    KolayMixProcessor()
        : juce::AudioProcessor (BusesProperties()
                                    .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                    .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
          apvts (*this, nullptr, "KOLAYMIX", createLayout())
    {
        cleanP   = apvts.getRawParameterValue ("clean");
        clarityP = apvts.getRawParameterValue ("clarity");
        airP     = apvts.getRawParameterValue ("air");
        deessP   = apvts.getRawParameterValue ("deess");
        balanceP = apvts.getRawParameterValue ("balance");
        sitP     = apvts.getRawParameterValue ("sit");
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

        pct ("clean", "Clean", 0.0f);
        pct ("clarity", "Clarity", 0.0f);
        pct ("air", "Air", 0.0f);
        pct ("deess", "De-ess", 0.0f);
        pct ("balance", "Balance", 0.0f);

        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "sit", 1 }, "Sit",
            juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int)
                {
                    if (v < 0.05f) return kolay::tr ("Önde");
                    if (v > 0.95f) return kolay::tr ("Oturmuş");
                    return juce::String (juce::roundToInt (v * 100.0f)) + kolay::tr (" % oturmuş");
                })));

        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "out", 1 }, "Output",
            juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; })));

        return layout;
    }

    //--------------------------------------------------------------------------
    const juce::String getName() const override { return "KolayMix"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 1.0; }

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

        flp::MixParams mp;
        mp.clean   = cleanP->load();
        mp.clarity = clarityP->load();
        mp.air     = airP->load();
        mp.deess   = deessP->load();
        mp.balance = balanceP->load();
        mp.sit     = sitP->load();
        mp.outDb   = outP->load();
        dsp.setParams (mp);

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
    std::atomic<float>* cleanP = nullptr;
    std::atomic<float>* clarityP = nullptr;
    std::atomic<float>* airP = nullptr;
    std::atomic<float>* deessP = nullptr;
    std::atomic<float>* balanceP = nullptr;
    std::atomic<float>* sitP = nullptr;
    std::atomic<float>* outP = nullptr;

    flp::VocalMixDSP dsp;
    bool prepared = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KolayMixProcessor)
};

//==============================================================================
class KolayMixEditor : public juce::AudioProcessorEditor
{
public:
    explicit KolayMixEditor (KolayMixProcessor& p)
        : juce::AudioProcessorEditor (&p),
          proc (p),
          clean   (p.apvts, "clean",   kolay::tr ("Temizle")),
          clarity (p.apvts, "clarity", kolay::tr ("Netlik")),
          air     (p.apvts, "air",     kolay::tr ("Hava / Parlaklık")),
          deess   (p.apvts, "deess",   kolay::tr ("S Sesi Yumuşat")),
          balance (p.apvts, "balance", kolay::tr ("Dengele")),
          sit     (p.apvts, "sit",     kolay::tr ("Önde ↔ Oturt")),
          out     (p.apvts, "out",     kolay::tr ("Ses Seviyesi"))
    {
        setLookAndFeel (&laf);

        for (auto* k : { &clean, &clarity, &air, &deess, &balance, &sit, &out })
            addAndMakeVisible (*k);

        // Hazir ayarlar: { temizle, netlik, hava, s sesi, dengele, oturt, cikis dB }
        setupPreset (presetClean, kolay::tr ("Temiz Vokal"),   { 0.50f, 0.40f, 0.30f, 0.40f, 0.40f, 0.15f, 1.5f });
        setupPreset (presetSit,   kolay::tr ("Beat'e Oturt"),  { 0.60f, 0.30f, 0.15f, 0.50f, 0.55f, 0.70f, 1.5f });
        setupPreset (presetFront, kolay::tr ("Önde / Net"),    { 0.50f, 0.65f, 0.50f, 0.50f, 0.60f, 0.00f, 1.5f });
        setupPreset (presetReset, kolay::tr ("Sıfırla"),       { 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.0f });

        setSize (800, 580);
    }

    ~KolayMixEditor() override { setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        kolay::paintBackground (g, getLocalBounds());
        kolay::paintTitle (g, getLocalBounds(), "KolayMix",
                           kolay::tr ("Vokalin kanalına ekle (KolayTune ve KolayVibe'dan sonra). Hazır ayar seç, sonra knobları çevir."));
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (24);
        r.removeFromTop (66);

        auto presets = r.removeFromTop (38);
        const int pw = (presets.getWidth() - 30) / 4;
        for (auto* b : { &presetClean, &presetSit, &presetFront })
        {
            b->setBounds (presets.removeFromLeft (pw));
            presets.removeFromLeft (10);
        }
        presetReset.setBounds (presets);

        r.removeFromTop (12);
        auto row1 = r.removeFromTop (r.getHeight() / 2);
        auto row2 = r;

        const int w4 = row1.getWidth() / 4;
        for (auto* k : { &clean, &clarity, &air, &deess })
            k->setBounds (row1.removeFromLeft (w4));

        row2.reduce (w4 / 2, 0);
        const int w3 = row2.getWidth() / 3;
        for (auto* k : { &balance, &sit, &out })
            k->setBounds (row2.removeFromLeft (w3));
    }

private:
    struct Values { float clean, clarity, air, deess, balance, sit, outDb; };

    void setupPreset (juce::TextButton& b, const juce::String& name, Values v)
    {
        b.setButtonText (name);
        b.onClick = [this, v]
        {
            kolay::setParam (proc.apvts, "clean", v.clean);
            kolay::setParam (proc.apvts, "clarity", v.clarity);
            kolay::setParam (proc.apvts, "air", v.air);
            kolay::setParam (proc.apvts, "deess", v.deess);
            kolay::setParam (proc.apvts, "balance", v.balance);
            kolay::setParam (proc.apvts, "sit", v.sit);
            kolay::setParam (proc.apvts, "out", v.outDb);
        };
        addAndMakeVisible (b);
    }

    KolayMixProcessor& proc;
    kolay::KolayLookAndFeel laf;

    kolay::Knob clean, clarity, air, deess, balance, sit, out;
    juce::TextButton presetClean, presetSit, presetFront, presetReset;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KolayMixEditor)
};

juce::AudioProcessorEditor* KolayMixProcessor::createEditor() { return new KolayMixEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KolayMixProcessor(); }
