// KolayUI.h - iki plugin icin ortak gorunum: koyu mor tema, yuvarlak knoblar.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace kolay
{

namespace col
{
    inline const juce::Colour bgTop    { 0xff15111f };
    inline const juce::Colour bgBottom { 0xff2a1d45 };
    inline const juce::Colour accent   { 0xffb98cff };
    inline const juce::Colour accent2  { 0xffff6b9a };
    inline const juce::Colour text     { 0xffece8f7 };
    inline const juce::Colour dim      { 0xff9a90b5 };
    inline const juce::Colour panel    { 0xff2c2346 };
}

// UTF-8 Turkce metin (ü, ö, ş, ı, ğ, ç) icin
inline juce::String tr (const char* utf8) { return juce::String::fromUTF8 (utf8); }

inline juce::Font boldFont (float h)    { return juce::Font (juce::FontOptions (h, juce::Font::bold)); }
inline juce::Font plainFont (float h)   { return juce::Font (juce::FontOptions (h)); }

// Parametreyi gercek degeriyle ayarlar (host'a da haber verir)
inline void setParam (juce::AudioProcessorValueTreeState& apvts, const juce::String& id, float realValue)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (realValue));
}

inline void paintBackground (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setGradientFill (juce::ColourGradient (col::bgTop, 0.0f, 0.0f,
                                             col::bgBottom, 0.0f, (float) area.getHeight(), false));
    g.fillAll();
}

inline void paintTitle (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& title, const juce::String& subtitle)
{
    auto r = area.reduced (24, 12);
    g.setColour (col::text);
    g.setFont (boldFont (30.0f));
    g.drawText (title, r.removeFromTop (38), juce::Justification::centredLeft);
    g.setColour (col::dim);
    g.setFont (plainFont (14.0f));
    g.drawText (subtitle, r.removeFromTop (22), juce::Justification::centredLeft);
}

//==============================================================================
class KolayLookAndFeel : public juce::LookAndFeel_V4
{
public:
    KolayLookAndFeel()
    {
        setColour (juce::Slider::textBoxTextColourId, col::text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Label::textColourId, col::text);
        setColour (juce::TextButton::buttonColourId, col::panel);
        setColour (juce::TextButton::textColourOffId, col::text);
        setColour (juce::ComboBox::backgroundColourId, col::panel);
        setColour (juce::ComboBox::textColourId, col::text);
        setColour (juce::ComboBox::outlineColourId, col::accent.withAlpha (0.4f));
        setColour (juce::ComboBox::arrowColourId, col::accent);
        setColour (juce::PopupMenu::backgroundColourId, col::panel);
        setColour (juce::PopupMenu::textColourId, col::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, col::accent.withAlpha (0.5f));
        setColour (juce::PopupMenu::highlightedTextColourId, col::text);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                           float rotaryStartAngle, float rotaryEndAngle, juce::Slider& slider) override
    {
        auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (8.0f);
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) / 2.0f;
        const auto centre = bounds.getCentre();
        const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
        const float arcR = radius - 3.0f;

        juce::Path track;
        track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour (col::panel.brighter (0.2f));
        g.strokePath (track, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // eksi/arti araligi olan knoblarda dolgu ortadan (0) baslar
        float fromAngle = rotaryStartAngle;
        if (slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0)
            fromAngle = rotaryStartAngle + (float) slider.valueToProportionOfLength (0.0) * (rotaryEndAngle - rotaryStartAngle);

        juce::Path value;
        value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f,
                             juce::jmin (fromAngle, angle), juce::jmax (fromAngle, angle), true);
        g.setGradientFill (juce::ColourGradient (col::accent, centre.x - arcR, centre.y,
                                                 col::accent2, centre.x + arcR, centre.y, false));
        g.strokePath (value, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float bodyR = radius - 14.0f;
        g.setColour (col::panel);
        g.fillEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);

        juce::Path pointer;
        pointer.addRoundedRectangle (-1.5f, -bodyR + 3.0f, 3.0f, bodyR * 0.45f, 1.5f);
        g.setColour (col::text);
        g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (centre.x, centre.y));
    }
};

//==============================================================================
// Baslik + knob + deger kutusu; parametreye baglidir
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramID, const juce::String& title)
        : attachment (state, paramID, slider)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 100, 20);
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f,
                                    juce::MathConstants<float>::pi * 2.8f, true);
        addAndMakeVisible (slider);

        label.setText (title, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setFont (boldFont (16.0f));
        label.setColour (juce::Label::textColourId, col::text);
        addAndMakeVisible (label);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        label.setBounds (r.removeFromTop (24));
        slider.setBounds (r);
    }

private:
    juce::Slider slider;
    juce::Label label;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
};

// "% gosteren" parametre ozelligi: 0..1 -> "37 %"
inline juce::AudioParameterFloatAttributes percentAttributes()
{
    return juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; })
        .withValueFromStringFunction ([] (const juce::String& s) { return s.getFloatValue() / 100.0f; });
}

} // namespace kolay
