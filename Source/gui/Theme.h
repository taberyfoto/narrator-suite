#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../Parameters.h"

namespace ns::theme
{
inline const juce::Colour bg       { 0xff111317 };
inline const juce::Colour panel    { 0xff1a1d23 };
inline const juce::Colour panel2   { 0xff22262e };
inline const juce::Colour outline  { 0xff2f343e };
inline const juce::Colour grid     { 0xff262a32 };
inline const juce::Colour text     { 0xffe7e9ee };
inline const juce::Colour textDim  { 0xff8c95a5 };
inline const juce::Colour accent   { 0xff53c6f5 };
inline const juce::Colour good     { 0xff6cc070 };
inline const juce::Colour warn     { 0xffffb347 };
inline const juce::Colour bad      { 0xffef5b5b };
inline const juce::Colour resonance { 0xffff8a50 };

inline juce::Colour bandColour (int band)
{
    static const juce::uint32 c[] = { 0xffff6b6b, 0xffffa94d, 0xffffd43b, 0xff8ce99a,
                                      0xff38d9a9, 0xff4dabf7, 0xff9775fa, 0xfff783ac };
    return juce::Colour (c[(size_t) juce::jlimit (0, 7, band)]);
}

inline juce::Font font (float h, bool bold = false)
{
    return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
}

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, bg);
        setColour (juce::Slider::textBoxTextColourId, text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxHighlightColourId, accent.withAlpha (0.4f));
        setColour (juce::Label::textColourId, text);
        setColour (juce::TextEditor::backgroundColourId, panel2);
        setColour (juce::TextEditor::textColourId, text);
        setColour (juce::TextEditor::outlineColourId, outline);
        setColour (juce::TextEditor::focusedOutlineColourId, accent);
        setColour (juce::ComboBox::backgroundColourId, panel2);
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::outlineColourId, outline);
        setColour (juce::ComboBox::arrowColourId, textDim);
        setColour (juce::PopupMenu::backgroundColourId, panel2);
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, accent.withAlpha (0.25f));
        setColour (juce::PopupMenu::highlightedTextColourId, text);
        setColour (juce::TextButton::buttonColourId, panel2);
        setColour (juce::TextButton::buttonOnColourId, accent.withAlpha (0.35f));
        setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::TextButton::textColourOnId, text);
        setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff2a2f38));
        setColour (juce::TooltipWindow::textColourId, text);
        setColour (juce::TooltipWindow::outlineColourId, outline);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
        const float size = juce::jmin (bounds.getWidth(), bounds.getHeight());
        auto r = bounds.withSizeKeepingCentre (size, size);
        const auto centre = r.getCentre();
        const float radius = size * 0.5f;
        const float lineW = juce::jmax (2.5f, radius * 0.14f);
        const float arcR = radius - lineW * 0.5f;
        const auto col = s.findColour (juce::Slider::rotarySliderFillColourId);

        juce::Path bgArc;
        bgArc.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (outline);
        g.strokePath (bgArc, juce::PathStrokeType (lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // bipolar parameters fill from the centre
        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0
                             && std::abs (s.getMinimum() + s.getMaximum()) < 1.0e-6;
        const float fromAngle = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
        const float toAngle = startAngle + pos * (endAngle - startAngle);
        juce::Path valArc;
        valArc.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f,
                              juce::jmin (fromAngle, toAngle), juce::jmax (fromAngle, toAngle), true);
        g.setColour (s.isEnabled() ? col : col.withSaturation (0.0f).withAlpha (0.4f));
        g.strokePath (valArc, juce::PathStrokeType (lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float knobR = arcR - lineW * 1.2f;
        g.setColour (panel2.brighter (0.08f));
        g.fillEllipse (centre.x - knobR, centre.y - knobR, knobR * 2.0f, knobR * 2.0f);
        g.setColour (outline.brighter (0.2f));
        g.drawEllipse (centre.x - knobR, centre.y - knobR, knobR * 2.0f, knobR * 2.0f, 1.0f);

        juce::Path pointer;
        const float pl = knobR * 0.75f;
        pointer.addRoundedRectangle (-1.5f, -knobR + 3.0f, 3.0f, pl * 0.55f, 1.5f);
        pointer.applyTransform (juce::AffineTransform::rotation (toAngle).translated (centre.x, centre.y));
        g.setColour (text);
        g.fillPath (pointer);
    }

    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        l->setFont (font (12.5f));
        l->setJustificationType (juce::Justification::centred);
        l->setColour (juce::Label::textColourId, text);
        l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
        l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        return l;
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool) override
    {
        auto r = b.getLocalBounds().toFloat();
        const bool on = b.getToggleState();
        const auto col = b.findColour (juce::ToggleButton::tickColourId);

        // small "power / LED" style switch followed by the text
        const float d = juce::jmin (16.0f, r.getHeight() - 4.0f);
        auto led = juce::Rectangle<float> (r.getX() + 2.0f, r.getCentreY() - d * 0.5f, d, d);
        g.setColour (on ? col : panel2.brighter (0.1f));
        g.fillRoundedRectangle (led, d * 0.3f);
        g.setColour (on ? col.brighter (0.4f) : outline.brighter (highlighted ? 0.5f : 0.2f));
        g.drawRoundedRectangle (led, d * 0.3f, 1.0f);
        if (on)
        {
            g.setColour (juce::Colours::black.withAlpha (0.65f));
            juce::Path tick;
            tick.startNewSubPath (led.getX() + d * 0.25f, led.getCentreY());
            tick.lineTo (led.getX() + d * 0.43f, led.getBottom() - d * 0.27f);
            tick.lineTo (led.getRight() - d * 0.22f, led.getY() + d * 0.27f);
            g.strokePath (tick, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        g.setColour (b.isEnabled() ? (on ? text : textDim.brighter (highlighted ? 0.3f : 0.0f)) : textDim.withAlpha (0.5f));
        g.setFont (font (13.0f));
        g.drawFittedText (b.getButtonText(), r.withTrimmedLeft (d + 8.0f).toNearestInt(), juce::Justification::centredLeft, 1);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bgc, bool hi, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        auto c = b.getToggleState() ? b.findColour (juce::TextButton::buttonOnColourId) : bgc;
        if (down) c = c.brighter (0.15f);
        else if (hi) c = c.brighter (0.07f);
        g.setColour (c);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (b.getToggleState() ? accent.withAlpha (0.8f) : outline);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return font (juce::jmin (14.0f, (float) h * 0.55f)); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (13.5f); }
    juce::Font getPopupMenuFont() override { return font (14.0f); }
    juce::Font getLabelFont (juce::Label& l) override { return l.getFont(); }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (box.hasKeyboardFocus (true) ? accent : outline);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        juce::Path arrow;
        const float ax = (float) w - 14.0f, ay = (float) h * 0.5f;
        arrow.startNewSubPath (ax - 4.0f, ay - 2.0f);
        arrow.lineTo (ax, ay + 2.5f);
        arrow.lineTo (ax + 4.0f, ay - 2.0f);
        g.setColour (textDim);
        g.strokePath (arrow, juce::PathStrokeType (1.6f));
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (6, 1, box.getWidth() - 26, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
    }
};
} // namespace ns::theme
