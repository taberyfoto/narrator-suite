#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Theme.h"

namespace ns
{
/** Rotary knob with a caption above and the value below.  Double-click resets to default. */
class Knob : public juce::Component
{
public:
    Knob (const juce::String& caption, juce::Colour colour = theme::accent)
    {
        label.setText (caption, juce::dontSendNotification);
        label.setFont (theme::font (12.5f));
        label.setColour (juce::Label::textColourId, theme::textDim);
        label.setJustificationType (juce::Justification::centred);
        label.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (label);

        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
        slider.setColour (juce::Slider::rotarySliderFillColourId, colour);
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        slider.setVelocityBasedMode (false);
        slider.setMouseDragSensitivity (220);
        addAndMakeVisible (slider);
    }

    void attach (juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId)
    {
        attachment.reset();
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, paramId, slider);
        if (auto* p = apvts.getParameter (paramId))
            slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        slider.updateText();
    }

    void setColour (juce::Colour c) { slider.setColour (juce::Slider::rotarySliderFillColourId, c); repaint(); }
    void setHelp (const juce::String& t) { slider.setTooltip (t); label.setTooltip (t); }

    void resized() override
    {
        auto r = getLocalBounds();
        label.setBounds (r.removeFromTop (16));
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, r.getWidth(), 18);
        slider.setBounds (r);
    }

    juce::Slider slider;
    juce::Label label;

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

/** Toggle (LED style) bound to a bool parameter. */
class Toggle : public juce::ToggleButton
{
public:
    explicit Toggle (const juce::String& buttonText, juce::Colour c = theme::accent) : juce::ToggleButton (buttonText)
    {
        setColour (juce::ToggleButton::tickColourId, c);
    }

    void attach (juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId)
    {
        attachment.reset();
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, paramId, *this);
    }

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
};

/** Combo box bound to a choice parameter. */
class Choice : public juce::ComboBox
{
public:
    void attach (juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId)
    {
        attachment.reset();
        clear (juce::dontSendNotification);
        if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (paramId)))
            addItemList (p->choices, 1);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, paramId, *this);
    }

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
};

/** Horizontal gain reduction bar (0 dB on the right, grows to the left). */
class GRBar : public juce::Component
{
public:
    void setValue (float reductionDb)
    {
        // fast attack, slow visual release
        if (reductionDb < shown) shown = reductionDb;
        else shown += (reductionDb - shown) * 0.25f;
        if (std::abs (shown) < 0.05f) shown = 0.0f;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (theme::panel2);
        g.fillRoundedRectangle (r, 2.0f);
        const float frac = juce::jlimit (0.0f, 1.0f, -shown / maxDb);
        auto fill = r.withLeft (r.getRight() - r.getWidth() * frac);
        g.setColour (theme::warn.withAlpha (0.85f));
        g.fillRoundedRectangle (fill, 2.0f);
        if (showText)
        {
            g.setColour (theme::text);
            g.setFont (theme::font (11.0f));
            g.drawText (shown < -0.05f ? juce::String (shown, 1) + " dB" : "0 dB", r.reduced (4, 0), juce::Justification::centredLeft);
        }
    }

    float maxDb = 24.0f;
    bool showText = true;

private:
    float shown = 0.0f;
};
} // namespace ns
