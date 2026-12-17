// KolayKarakter - sesi bozmadan incelt / kalinlastir (formant kaydirma) (VST3).
// Perde (nota) degismez, sadece ses rengi kayar. Zincirin ILK plugini olarak tasarlandi.
#include "dsp/FormantDSP.h"
#include "ui/KolayUI.h"

#include <atomic>

//==============================================================================
class KolayKarakterProcessor : public juce::AudioProcessor
{
public:
    KolayKarakterProcessor()
        : juce::AudioProcessor (BusesProperties()
                                    .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                    .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
          apvts (*this, nullptr, "KOLAYKARAKTER", createLayout())
    {
        characterP = apvts.getRawParameterValue ("character");
        bodyP      = apvts.getRawParameterValue ("body");
        brightP    = apvts.getRawParameterValue ("bright");
        mixP       = apvts.getRawParameterValue ("mix");
    }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;

        auto pct = [&layout] (const char* id, const char* name, float def)
        {
            layout.add (std::make_unique<juce::AudioParameterFloat> (
                juce::ParameterID { id, 1 }, name,
                juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), def,
                juce::AudioParameterFloatAttributes()
                    .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; })
                    .withValueFromStringFunction ([] (const juce::String& s) { return s.getFloatValue(); })));
        };

        // Karakter: -100 (cok ince) ... 0 (orijinal) ... +100 (cok kalin)
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "character", 1 }, "Character",
            juce::NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int)
                {
                    const int i = juce::roundToInt (v);
                    if (i == 0) return kolay::tr ("Orijinal");
                    return (i > 0 ? juce::String ("+") : juce::String()) + juce::String (i);
                })
                .withValueFromStringFunction ([] (const juce::String& s) { return s.getFloatValue(); })));

        pct ("body", "Body", 0.0f);
        pct ("bright", "Brightness", 0.0f);
        pct ("mix", "Mix", 100.0f);

        return layout;
    }

    //--------------------------------------------------------------------------
    const juce::String getName() const override { return "KolayKarakter"; }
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
        setLatencySamples (dsp.latencySamples());     // FL gecikmeyi otomatik telafi eder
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

        flp::FormantParams fp;
        fp.character = characterP->load() / 100.0f;
        fp.body      = bodyP->load() / 100.0f;
        fp.bright    = brightP->load() / 100.0f;
        fp.mix       = mixP->load() / 100.0f;
        dsp.setParams (fp);

        float* l = buffer.getWritePointer (0);
        float* r = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
        dsp.process (l, r, n);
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
    std::atomic<float>* characterP = nullptr;
    std::atomic<float>* bodyP = nullptr;
    std::atomic<float>* brightP = nullptr;
    std::atomic<float>* mixP = nullptr;

    flp::FormantDSP dsp;
    bool prepared = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KolayKarakterProcessor)
};

//==============================================================================
class KolayKarakterEditor : public juce::AudioProcessorEditor
{
public:
    explicit KolayKarakterEditor (KolayKarakterProcessor& p)
        : juce::AudioProcessorEditor (&p),
          proc (p),
          character (p.apvts, "character", "KARAKTER"),
          body      (p.apvts, "body",      kolay::tr ("Gövde")),
          bright    (p.apvts, "bright",    kolay::tr ("Parlaklık")),
          mix       (p.apvts, "mix",       kolay::tr ("Karışım"))
    {
        setLookAndFeel (&laf);

        for (auto* k : { &character, &body, &bright, &mix })
            addAndMakeVisible (*k);

        hint.setText (kolay::tr ("◄ İNCE          ORİJİNAL          KALIN ►"), juce::dontSendNotification);
        hint.setJustificationType (juce::Justification::centred);
        hint.setFont (kolay::plainFont (14.0f));
        hint.setColour (juce::Label::textColourId, kolay::col::dim);
        addAndMakeVisible (hint);

        // Hazir ayarlar: { karakter, govde, parlaklik, karisim }
        setupPreset (presetTai,    "Tai",                      { -45.0f,  0.0f, 40.0f, 100.0f });
        setupPreset (presetCeg,    kolay::tr ("Çeğ"),          {  40.0f, 45.0f, 15.0f, 100.0f });
        setupPreset (presetAnil,   kolay::tr ("Anıl Piyancı"), {  55.0f, 55.0f, 10.0f, 100.0f });
        setupPreset (presetMassaka, "Massaka",                 {  65.0f, 40.0f, 30.0f, 100.0f });
        setupPreset (presetOrig,   kolay::tr ("Orijinal"),     {   0.0f,  0.0f,  0.0f, 100.0f });

        setSize (760, 610);
    }

    ~KolayKarakterEditor() override { setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        kolay::paintBackground (g, getLocalBounds());
        kolay::paintTitle (g, getLocalBounds(), "KolayKarakter",
                           kolay::tr ("Notayı bozmadan sesi inceltir ya da kalınlaştırır. Vokal zincirinin EN BAŞINA koy."));
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (24);
        r.removeFromTop (66);

        auto presets = r.removeFromTop (38);
        const int pw = (presets.getWidth() - 40) / 5;
        for (auto* b : { &presetTai, &presetCeg, &presetAnil, &presetMassaka })
        {
            b->setBounds (presets.removeFromLeft (pw));
            presets.removeFromLeft (10);
        }
        presetOrig.setBounds (presets);

        r.removeFromTop (12);
        auto big = r.removeFromTop (250);
        character.setBounds (big.withSizeKeepingCentre (320, 250));
        hint.setBounds (r.removeFromTop (24));
        r.removeFromTop (10);

        const int w3 = r.getWidth() / 3;
        for (auto* k : { &body, &bright, &mix })
            k->setBounds (r.removeFromLeft (w3));
    }

private:
    struct Values { float character, body, bright, mix; };

    void setupPreset (juce::TextButton& b, const juce::String& name, Values v)
    {
        b.setButtonText (name);
        b.onClick = [this, v]
        {
            kolay::setParam (proc.apvts, "character", v.character);
            kolay::setParam (proc.apvts, "body", v.body);
            kolay::setParam (proc.apvts, "bright", v.bright);
            kolay::setParam (proc.apvts, "mix", v.mix);
        };
        addAndMakeVisible (b);
    }

    KolayKarakterProcessor& proc;
    kolay::KolayLookAndFeel laf;

    kolay::Knob character, body, bright, mix;
    juce::Label hint;
    juce::TextButton presetTai, presetCeg, presetAnil, presetMassaka, presetOrig;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KolayKarakterEditor)
};

juce::AudioProcessorEditor* KolayKarakterProcessor::createEditor() { return new KolayKarakterEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KolayKarakterProcessor(); }
