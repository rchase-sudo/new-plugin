#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;
using namespace ui;
using juce::Colour; using juce::Graphics; using juce::Rectangle; using juce::Path; using juce::ColourGradient;

//==============================================================================
// shared drawing helpers
//==============================================================================
Textures::Textures()
{
    juce::Random r (20261219);
    grain = juce::Image (juce::Image::ARGB, 160, 160, true);
    for (int y = 0; y < 160; ++y)
        for (int x = 0; x < 160; ++x)
        {
            const bool light = r.nextBool();
            grain.setPixelAt (x, y, (light ? juce::Colours::white : juce::Colours::black).withAlpha ((juce::uint8) r.nextInt (light ? 34 : 70)));
        }
    brushed = juce::Image (juce::Image::ARGB, 320, 96, true);
    for (int y = 0; y < 96; ++y)
    {
        const int base = r.nextInt (46);
        const bool light = r.nextBool();
        for (int x = 0; x < 320; ++x)
            brushed.setPixelAt (x, y, (light ? juce::Colours::white : juce::Colours::black).withAlpha ((juce::uint8) juce::jlimit (0, 255, base + r.nextInt (14))));
    }
}

namespace
{
const Textures& tex() { static const Textures t; return t; }

void texture (Graphics& g, const juce::Image& img, Rectangle<float> r, float radius, float opacity)
{
    Graphics::ScopedSaveState ss (g);
    Path p; p.addRoundedRectangle (r, radius);
    g.reduceClipRegion (p);
    g.setTiledImageFill (img, (int) r.getX(), (int) r.getY(), opacity);
    g.fillRect (r);
}

void softShadow (Graphics& g, Rectangle<float> r, float radius, int blur, int dy, float alpha = 0.65f)
{
    Path p; p.addRoundedRectangle (r, radius);
    juce::DropShadow (juce::Colours::black.withAlpha (alpha), blur, { 0, dy }).drawForPath (g, p);
}

ColourGradient chrome (Rectangle<float> r)
{
    ColourGradient c (Colour (0xfff2f4f7), r.getX(), r.getY(), Colour (0xffb9bec7), r.getX(), r.getBottom(), false);
    c.addColour (0.42, Colour (0xff9aa0aa)); c.addColour (0.5, Colour (0xff4d525b)); c.addColour (0.62, Colour (0xff8a909a));
    return c;
}

void screw (Graphics& g, float cx, float cy, float r = 4.0f)
{
    g.setGradientFill (ColourGradient (Colour (0xffd7dae0), cx, cy - r, Colour (0xff50545c), cx, cy + r, false));
    g.fillEllipse (cx - r, cy - r, r * 2, r * 2);
    g.setColour (juce::Colours::black.withAlpha (0.65f));
    g.drawLine (cx - r * 0.55f, cy - r * 0.55f, cx + r * 0.55f, cy + r * 0.55f, 1.1f);
    g.drawEllipse (cx - r, cy - r, r * 2, r * 2, 0.8f);
}

void glow (Graphics& g, juce::Point<float> c, float r, Colour col)
{
    g.setGradientFill (ColourGradient (col.withAlpha (0.55f), c.x, c.y, col.withAlpha (0.0f), c.x + r, c.y, true));
    g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
}

void led (Graphics& g, juce::Point<float> c, float r, Colour col, bool on)
{
    if (on) glow (g, c, r * 3.6f, col);
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.fillEllipse (c.x - r - 1.5f, c.y - r - 1.5f, (r + 1.5f) * 2, (r + 1.5f) * 2);
    if (on) g.setGradientFill (ColourGradient (juce::Colours::white, c.x - r * 0.3f, c.y - r * 0.4f, col, c.x + r, c.y + r, true));
    else    g.setGradientFill (ColourGradient (col.withMultipliedBrightness (0.35f).withMultipliedSaturation (0.6f), c.x, c.y - r, Colour (0xff1a1a1c), c.x, c.y + r, false));
    g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
}

void setParam (APVTS& s, const juce::String& id, float realValue)
{
    if (auto* prm = s.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (realValue));
        prm->endChangeGesture();
    }
}
bool isOn (APVTS& s, const char* id) { return s.getRawParameterValue (id)->load() > 0.5f; }
}

//==============================================================================
Look::Look()
{
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::arrowColourId, accent);
    setColour (juce::PopupMenu::backgroundColourId, Colour (0xff1b1e24));
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::black);
    setColour (juce::TextButton::textColourOffId, text.withAlpha (0.85f));
    setColour (juce::TextButton::textColourOnId, juce::Colours::black);
    setColour (juce::Label::textColourId, text);
}

void Look::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    const auto area = Rectangle<int> (x, y, w, h).toFloat();
    const auto c = area.getCentre();
    const float R = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f;
    const float angle = a0 + pos * (a1 - a0);
    const juce::String style = s.getProperties().getWithDefault ("style", "pedal").toString();
    const bool amp = style.startsWith ("amp");
    const Colour mark = s.findColour (juce::Slider::trackColourId);

    float kr = R * 0.86f;
    if (amp)
    {
        kr = R * 0.70f;
        for (int i = 0; i <= 10; ++i)                                   // 0-10 scale around the knob
        {
            const float a = a0 + (float) i / 10.0f * (a1 - a0);
            const bool major = (i % 5) == 0;
            const float r0 = R * 0.83f, r1 = R * (major ? 0.99f : 0.93f);
            g.setColour (mark.withAlpha (major ? 0.95f : 0.6f));
            g.drawLine (c.x + std::sin (a) * r0, c.y - std::cos (a) * r0, c.x + std::sin (a) * r1, c.y - std::cos (a) * r1, major ? 1.8f : 1.1f);
        }
    }
    else if (style == "bar")
    {
        kr = R * 0.72f;
        Path track; track.addCentredArc (c.x, c.y, R - 2.5f, R - 2.5f, 0.0f, a0, a1, true);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.strokePath (track, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        Path val; val.addCentredArc (c.x, c.y, R - 2.5f, R - 2.5f, 0.0f, a0, angle, true);
        g.setColour (accent);
        g.strokePath (val, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // contact shadow
    g.setGradientFill (ColourGradient (juce::Colours::black.withAlpha (0.6f), c.x, c.y + kr * 0.25f, juce::Colours::transparentBlack, c.x, c.y + kr * 1.45f, true));
    g.fillEllipse (c.x - kr * 1.25f, c.y - kr * 0.95f, kr * 2.5f, kr * 2.5f);

    const Rectangle<float> kb (c.x - kr, c.y - kr, kr * 2, kr * 2);
    auto pointer = [&] (float inner, float outer, float width, Colour col)
    {
        Path ptr; ptr.addRoundedRectangle (-width * 0.5f, -kr * outer, width, kr * (outer - inner), width * 0.5f);
        g.setColour (col); g.fillPath (ptr, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
    };

    if (style == "amp1")            // ivory pointer knob
    {
        g.setGradientFill (ColourGradient (Colour (0xff2c2d31), c.x, kb.getY(), Colour (0xff0d0d0f), c.x, kb.getBottom(), false));
        g.fillEllipse (kb.reduced (kr * 0.12f));
        Path head;
        head.startNewSubPath (-kr * 0.34f, kr * 0.62f); head.lineTo (kr * 0.34f, kr * 0.62f);
        head.lineTo (kr * 0.16f, -kr * 0.98f); head.lineTo (-kr * 0.16f, -kr * 0.98f); head.closeSubPath();
        head = head.createPathWithRoundedCorners (kr * 0.14f);
        const auto t = juce::AffineTransform::rotation (angle).translated (c.x, c.y);
        g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillPath (head, t.translated (0.0f, 2.5f));
        g.setGradientFill (ColourGradient (Colour (0xfffbf3da), c.x - kr, c.y - kr, Colour (0xffc9bb93), c.x + kr, c.y + kr, false));
        g.fillPath (head, t);
        g.setColour (Colour (0xff2a2418)); g.strokePath (head, juce::PathStrokeType (0.8f), t);
        pointer (0.55f, 0.92f, 2.2f, Colour (0xff2a2418));
        return;
    }

    // skirt
    if (style == "amp0")       g.setGradientFill (chrome (kb));
    else if (style == "amp2")  g.setGradientFill (ColourGradient (Colour (0xff3a3b40), c.x, kb.getY(), Colour (0xff0a0a0b), c.x, kb.getBottom(), false));
    else                       g.setGradientFill (ColourGradient (Colour (0xffc9cdd4), c.x, kb.getY(), Colour (0xff3f434b), c.x, kb.getBottom(), false));
    g.fillEllipse (kb);
    g.setColour (juce::Colours::black.withAlpha (0.75f)); g.drawEllipse (kb, 1.0f);

    // cap
    const auto cap = kb.reduced (kr * (style == "amp2" ? 0.24f : 0.13f));
    if (style == "amp2")
    {
        ColourGradient gold (Colour (0xfff6dc8e), c.x, cap.getY(), Colour (0xff8a6a1c), c.x, cap.getBottom(), false);
        gold.addColour (0.5, Colour (0xffd0a640));
        g.setGradientFill (gold); g.fillEllipse (cap);
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.drawEllipse (cap, 0.8f);
        pointer (0.12f, 0.98f, 2.6f, Colour (0xff17120a));
    }
    else
    {
        g.setGradientFill (ColourGradient (Colour (0xff3b3f48), c.x, cap.getY(), Colour (0xff101114), c.x, cap.getBottom(), false));
        g.fillEllipse (cap);
        g.setGradientFill (ColourGradient (juce::Colours::white.withAlpha (0.16f), c.x, cap.getY(), juce::Colours::transparentWhite, c.x, cap.getCentreY(), false));
        g.fillEllipse (cap.reduced (1.0f));
        pointer (0.28f, 0.84f, juce::jmax (2.0f, kr * 0.11f), juce::Colours::white);
    }
}

void Look::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider&)
{
    const float cx = (float) x + (float) w * 0.5f, top = (float) y, hh = (float) h;
    g.setColour (juce::Colours::black.withAlpha (0.85f)); g.fillRoundedRectangle (cx - 3.0f, top, 6.0f, hh, 3.0f);
    g.setColour (juce::Colours::white.withAlpha (0.06f)); g.drawRoundedRectangle (cx - 3.0f, top, 6.0f, hh, 3.0f, 1.0f);
    const float mid = top + hh * 0.5f;
    if (std::abs (pos - mid) > 1.0f)
    {
        g.setColour (accent.withAlpha (0.25f)); g.fillRoundedRectangle (cx - 5.0f, juce::jmin (pos, mid), 10.0f, std::abs (pos - mid), 4.0f);
        g.setColour (accent); g.fillRoundedRectangle (cx - 1.5f, juce::jmin (pos, mid), 3.0f, std::abs (pos - mid), 1.5f);
    }
    const Rectangle<float> cap (cx - 13.0f, pos - 17.0f, 26.0f, 34.0f);
    softShadow (g, cap, 4.0f, 8, 4, 0.7f);
    g.setGradientFill (chrome (cap)); g.fillRoundedRectangle (cap, 4.0f);
    g.setColour (juce::Colours::black.withAlpha (0.7f)); g.drawRoundedRectangle (cap, 4.0f, 1.0f);
    g.setColour (Colour (0xff15161a)); g.fillRect (cap.getX() + 3.0f, pos - 1.5f, cap.getWidth() - 6.0f, 3.0f);
}

void Look::drawToggleButton (Graphics& g, juce::ToggleButton& b, bool highlighted, bool down)
{
    const auto r = b.getLocalBounds().toFloat();
    const bool on = b.getToggleState();
    const Colour col = b.findColour (juce::ToggleButton::tickColourId);
    const juce::String style = b.getProperties().getWithDefault ("style", "pill").toString();
    const auto c = r.getCentre();

    if (style == "foot")
    {
        const float R = juce::jmin (r.getWidth(), r.getHeight()) * 0.36f;
        g.setGradientFill (ColourGradient (juce::Colours::black.withAlpha (0.55f), c.x, c.y + 3.0f, juce::Colours::transparentBlack, c.x, c.y + R * 1.5f, true));
        g.fillEllipse (c.x - R * 1.3f, c.y - R, R * 2.6f, R * 2.6f);
        Path nut; nut.addPolygon (c, 6, R, juce::MathConstants<float>::pi / 6.0f);
        g.setGradientFill (ColourGradient (Colour (0xffd9dce2), c.x, c.y - R, Colour (0xff595e67), c.x, c.y + R, false));
        g.fillPath (nut.createPathWithRoundedCorners (3.0f));
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.strokePath (nut.createPathWithRoundedCorners (3.0f), juce::PathStrokeType (0.9f));
        const float dr = R * 0.66f, off = down ? 1.5f : 0.0f;
        const Rectangle<float> dome (c.x - dr, c.y - dr + off, dr * 2, dr * 2);
        g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillEllipse (dome.translated (0.0f, 2.0f - off));
        g.setGradientFill (chrome (dome)); g.fillEllipse (dome);
        g.setGradientFill (ColourGradient (juce::Colours::white.withAlpha (highlighted ? 0.75f : 0.55f), c.x - dr * 0.3f, dome.getY() + dr * 0.3f, juce::Colours::transparentWhite, c.x + dr * 0.4f, c.y + dr * 0.3f, true));
        g.fillEllipse (dome.reduced (2.0f));
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawEllipse (dome, 0.9f);
        return;
    }
    if (style == "jewel")
    {
        const float R = juce::jmin (r.getWidth(), r.getHeight()) * 0.22f;
        if (on) glow (g, c, R * 2.3f, col);
        const Rectangle<float> bezel (c.x - R, c.y - R, R * 2, R * 2);
        g.setGradientFill (chrome (bezel)); g.fillEllipse (bezel);
        g.setColour (juce::Colours::black.withAlpha (0.7f)); g.drawEllipse (bezel, 1.0f);
        const auto lens = bezel.reduced (R * 0.24f);
        if (on) g.setGradientFill (ColourGradient (juce::Colours::white, c.x - R * 0.2f, c.y - R * 0.25f, col, c.x + R * 0.7f, c.y + R * 0.7f, true));
        else    g.setGradientFill (ColourGradient (col.withMultipliedBrightness (0.4f), c.x, lens.getY(), col.withMultipliedBrightness (0.12f), c.x, lens.getBottom(), false));
        g.fillEllipse (lens);
        g.setColour (juce::Colours::white.withAlpha (on ? 0.5f : 0.18f));
        for (int i = 0; i < 6; ++i)   // facets
        {
            const float a = (float) i * juce::MathConstants<float>::pi / 3.0f;
            g.drawLine (c.x, c.y, c.x + std::cos (a) * lens.getWidth() * 0.5f, c.y + std::sin (a) * lens.getWidth() * 0.5f, 0.6f);
        }
        return;
    }
    if (style == "switch")
    {
        const Rectangle<float> tr (r.getX() + 2.0f, c.y - 8.0f, 30.0f, 16.0f);
        g.setColour (on ? col.withAlpha (0.9f) : juce::Colours::black.withAlpha (0.55f)); g.fillRoundedRectangle (tr, 8.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawRoundedRectangle (tr, 8.0f, 1.0f);
        const float kx = on ? tr.getRight() - 15.0f : tr.getX() + 1.0f;
        g.setGradientFill (chrome ({ kx, tr.getY() + 1.0f, 14.0f, 14.0f })); g.fillEllipse (kx, tr.getY() + 1.0f, 14.0f, 14.0f);
        g.setColour (b.findColour (juce::ToggleButton::textColourId).withAlpha (on ? 1.0f : 0.7f)); g.setFont (font (10.0f, true, 0.08f));
        g.drawText (b.getButtonText(), r.withTrimmedLeft (38.0f), juce::Justification::centredLeft);
        return;
    }
    // pill
    g.setColour (on ? col.withAlpha (0.16f) : juce::Colours::white.withAlpha (highlighted ? 0.08f : 0.05f));
    g.fillRoundedRectangle (r.reduced (1.0f), r.getHeight() * 0.5f);
    g.setColour (on ? col.withAlpha (0.8f) : juce::Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (r.reduced (1.0f), r.getHeight() * 0.5f, 1.0f);
    led (g, { r.getX() + 14.0f, c.y }, 3.5f, col, on);
    g.setColour (on ? text : textDim); g.setFont (font (10.5f, true, 0.1f));
    g.drawText (b.getButtonText(), r.withTrimmedLeft (22.0f).withTrimmedRight (8.0f), juce::Justification::centred);
}

void Look::drawButtonBackground (Graphics& g, juce::Button& b, const Colour&, bool highlighted, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const float rad = juce::jmin (8.0f, r.getHeight() * 0.5f);
    if (b.getToggleState())
    {
        g.setGradientFill (ColourGradient (accent.brighter (0.25f), 0.0f, r.getY(), accent.darker (0.12f), 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, rad);
        return;
    }
    g.setColour (juce::Colours::white.withAlpha (down ? 0.16f : (highlighted ? 0.11f : 0.06f)));
    g.fillRoundedRectangle (r, rad);
    g.setColour (juce::Colours::white.withAlpha (0.10f)); g.drawRoundedRectangle (r, rad, 1.0f);
}

void Look::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto r = Rectangle<int> (0, 0, w, h).toFloat().reduced (1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (r, 7.0f);
    g.setColour (juce::Colours::white.withAlpha (box.isMouseOver (true) ? 0.2f : 0.1f)); g.drawRoundedRectangle (r, 7.0f, 1.0f);
    Path a; const float ax = (float) w - 16.0f, ay = (float) h * 0.5f;
    a.startNewSubPath (ax - 4.0f, ay - 2.0f); a.lineTo (ax, ay + 2.5f); a.lineTo (ax + 4.0f, ay - 2.0f);
    g.setColour (accent); g.strokePath (a, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

//==============================================================================
Knob::Knob (APVTS& s, const juce::String& id, const juce::String& cap, const juce::String& style) : caption (cap.toUpperCase())
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.addMouseListener (this, false);
    slider.onValueChange = [this] { refresh(); };
    slider.onDragEnd = [this] { refresh(); };
    addAndMakeVisible (slider);
    label.setJustificationType (juce::Justification::centred);
    label.setInterceptsMouseClicks (false, false);
    label.setMinimumHorizontalScale (0.7f);
    addAndMakeVisible (label);
    setStyle (style, text.withAlpha (0.9f));
    attach (s, id);
}
void Knob::setStyle (const juce::String& style, Colour captionColour)
{
    slider.getProperties().set ("style", style);
    slider.setColour (juce::Slider::trackColourId, captionColour);
    label.setColour (juce::Label::textColourId, captionColour);
    label.setFont (font (style.startsWith ("amp") ? 11.0f : 9.5f, true, 0.08f));
    repaint();
}
void Knob::attach (APVTS& s, const juce::String& id)
{
    attachment.reset();
    attachment = std::make_unique<APVTS::SliderAttachment> (s, id, slider);
    refresh();
}
void Knob::refresh()
{
    const bool live = hover || slider.isMouseButtonDown();
    label.setText (live ? slider.getTextFromValue (slider.getValue()) : caption, juce::dontSendNotification);
}
void Knob::resized()
{
    auto r = getLocalBounds();
    label.setBounds (r.removeFromBottom (15));
    slider.setBounds (r);
}

//==============================================================================
namespace
{
/** A stomp box standing on the stage floor. */
class Pedal : public juce::Component
{
public:
    Pedal (APVTS& s, const juce::String& name, const juce::String& sub, const char* onParam, Colour col,
           std::vector<std::pair<juce::String, juce::String>> ks, int knobsPerRow)
        : title (name.toUpperCase()), subtitle (sub.toUpperCase()), colour (col), perRow (knobsPerRow)
    {
        light = col.getPerceivedBrightness() > 0.62f;
        for (auto& k : ks)
        {
            auto* kn = knobs.add (new Knob (s, k.first, k.second, "pedal"));
            kn->setStyle ("pedal", light ? Colour (0xff17181b) : juce::Colours::white.withAlpha (0.92f));
            addAndMakeVisible (kn);
        }
        foot.getProperties().set ("style", "foot");
        foot.onStateChange = [this] { repaint(); };
        addAndMakeVisible (foot);
        footAttachment = std::make_unique<APVTS::ButtonAttachment> (s, onParam, foot);
    }

    void paint (Graphics& g) override
    {
        const auto b = body.toFloat();
        const bool on = foot.getToggleState();
        // floor contact + drop shadow
        g.setGradientFill (ColourGradient (juce::Colours::black.withAlpha (0.75f), b.getCentreX(), b.getBottom(), juce::Colours::transparentBlack, b.getCentreX(), b.getBottom() + 20.0f, false));
        g.fillEllipse (b.getX() - 6.0f, b.getBottom() - 12.0f, b.getWidth() + 12.0f, 26.0f);
        softShadow (g, b, 16.0f, 22, 10);

        // jacks
        g.setGradientFill (chrome ({ b.getX() - 7.0f, b.getY() + 70.0f, 10.0f, 26.0f }));
        g.fillRoundedRectangle (b.getX() - 7.0f, b.getY() + 70.0f, 10.0f, 26.0f, 2.0f);
        g.fillRoundedRectangle (b.getRight() - 3.0f, b.getY() + 70.0f, 10.0f, 26.0f, 2.0f);

        // enclosure
        ColourGradient paintJob (colour.brighter (0.32f), b.getX(), b.getY(), colour.darker (0.42f), b.getRight(), b.getBottom(), false);
        paintJob.addColour (0.5, colour);
        g.setGradientFill (paintJob); g.fillRoundedRectangle (b, 16.0f);
        texture (g, tex().grain, b, 16.0f, 0.35f);
        g.setGradientFill (ColourGradient (juce::Colours::white.withAlpha (0.28f), 0.0f, b.getY(), juce::Colours::transparentWhite, 0.0f, b.getY() + 70.0f, false));
        g.fillRoundedRectangle (b.withHeight (90.0f), 16.0f);
        g.setGradientFill (ColourGradient (juce::Colours::white.withAlpha (0.5f), 0.0f, b.getY(), juce::Colours::black.withAlpha (0.5f), 0.0f, b.getBottom(), false));
        g.drawRoundedRectangle (b.reduced (0.8f), 16.0f, 1.4f);
        for (auto pt : { b.getTopLeft().translated (13, 13), b.getTopRight().translated (-13, 13), b.getBottomLeft().translated (13, -13), b.getBottomRight().translated (-13, -13) })
            screw (g, pt.x, pt.y, 3.6f);

        // recessed control plate
        const auto kp = knobPlate.toFloat();
        g.setColour (juce::Colours::black.withAlpha (light ? 0.10f : 0.22f)); g.fillRoundedRectangle (kp, 10.0f);
        g.setColour (juce::Colours::black.withAlpha (0.25f)); g.drawRoundedRectangle (kp, 10.0f, 1.0f);

        // name
        const Colour ink = light ? Colour (0xff15161a) : juce::Colours::white;
        g.setColour (ink.withAlpha (0.95f)); g.setFont (font (title.length() > 10 ? 19.0f : 22.0f, true, 0.1f));
        g.drawText (title, nameArea, juce::Justification::centredBottom);
        g.setColour (ink.withAlpha (0.6f)); g.setFont (font (9.5f, true, 0.3f));
        g.drawText (subtitle, nameArea.translated (0, 16).withHeight (14).withY (nameArea.getBottom() + 3), juce::Justification::centred);

        led (g, ledPos, 4.5f, Colour (0xffff4a3c), on);
        if (! on) { g.setColour (juce::Colours::black.withAlpha (0.16f)); g.fillRoundedRectangle (b, 16.0f); }
    }

    void resized() override
    {
        body = getLocalBounds().reduced (10, 0).withTrimmedBottom (14).withTrimmedTop (4);
        auto r = body.reduced (16, 0);
        r.removeFromTop (26);
        const int rows = (knobs.size() + perRow - 1) / perRow;
        const int rowH = rows > 1 ? 78 : 92;
        knobPlate = r.removeFromTop (rows * rowH + 16);
        auto kr = knobPlate.reduced (6, 8);
        int i = 0;
        for (int row = 0; row < rows; ++row)
        {
            auto rr = kr.removeFromTop (rowH);
            const int inRow = juce::jmin (perRow, knobs.size() - i);
            const int cw = juce::jmin (rows > 1 ? 68 : 78, rr.getWidth() / inRow);
            rr = rr.withSizeKeepingCentre (cw * inRow, rr.getHeight());
            for (int k = 0; k < inRow; ++k, ++i) knobs[i]->setBounds (rr.removeFromLeft (cw).reduced (3, 1));
        }
        auto bottom = r.removeFromBottom (86);
        foot.setBounds (bottom.removeFromBottom (66).withSizeKeepingCentre (80, 80));
        ledPos = { (float) body.getCentreX(), (float) bottom.getY() + 6.0f };
        r.removeFromBottom (26);
        nameArea = r.removeFromBottom (30);
        extraArea = r.reduced (0, 4);
    }
    Rectangle<int> extraArea;

protected:
    juce::String title, subtitle; Colour colour; int perRow; bool light = false;
    juce::OwnedArray<Knob> knobs; juce::ToggleButton foot; std::unique_ptr<APVTS::ButtonAttachment> footAttachment;
    Rectangle<int> body, knobPlate, nameArea; juce::Point<float> ledPos;
};

class DelayPedal final : public Pedal
{
public:
    explicit DelayPedal (APVTS& s)
        : Pedal (s, "Echo", "Stereo Delay", "dly_on", Colour (0xff1d7fa6),
                 { { "dly_time", "Time" }, { "dly_fb", "Feedback" }, { "dly_mix", "Mix" }, { "dly_tone", "Tone" } }, 2), state (s)
    {
        ping.setButtonText ("PING PONG"); ping.getProperties().set ("style", "switch");
        ping.setColour (juce::ToggleButton::tickColourId, Colour (0xff7fe0ff)); ping.setColour (juce::ToggleButton::textColourId, juce::Colours::white);
        addAndMakeVisible (ping);
        pingAttachment = std::make_unique<APVTS::ButtonAttachment> (s, "dly_ping", ping);
        tap.setButtonText ("TAP");
        tap.onClick = [this]
        {
            const double now = juce::Time::getMillisecondCounterHiRes(), dt = now - lastTap; lastTap = now;
            if (dt > 60.0 && dt < 1500.0) setParam (state, "dly_time", (float) dt);
        };
        addAndMakeVisible (tap);
    }
    void resized() override
    {
        Pedal::resized();
        auto r = extraArea.withSizeKeepingCentre (juce::jmin (extraArea.getWidth(), 176), 24);
        ping.setBounds (r.removeFromLeft (118)); tap.setBounds (r.withTrimmedLeft (4));
    }
private:
    APVTS& state; juce::ToggleButton ping; std::unique_ptr<APVTS::ButtonAttachment> pingAttachment; juce::TextButton tap; double lastTap = 0.0;
};

struct PedalBoard final : public juce::Component
{
    juce::OwnedArray<Pedal> items; int pedalW = 226, gap = 18;
    void add (Pedal* p) { addAndMakeVisible (items.add (p)); }
    void resized() override
    {
        const int total = items.size() * pedalW + (items.size() - 1) * gap;
        int x = (getWidth() - total) / 2;
        for (auto* p : items) { p->setBounds (x, 62, pedalW, 432); x += pedalW + gap; }
    }
};

//==============================================================================
struct AmpSkin { const char* badge; const char* tag; Colour tolex, plateInk, lamp; const char* knob; };
const AmpSkin skins[3] {
    { "RECTO",    "DUAL STAGE HIGH GAIN",  Colour (0xff0e0e10), Colour (0xffe4e6ea), Colour (0xffff3b30), "amp0" },
    { "BLUES",    "ALL-TUBE 1x12 COMBO",   Colour (0xffb9a274), Colour (0xff17181b), Colour (0xffff5a36), "amp1" },
    { "BRIT 800", "MASTER VOLUME LEAD",    Colour (0xff0f0f11), Colour (0xff1c1508), Colour (0xffff3b30), "amp2" } };
const char* const ampPrefix[3] { "rect", "blues", "brit" };

class AmpPage final : public juce::Component
{
public:
    explicit AmpPage (APVTS& s) : state (s)
    {
        static const char* const names[3] { "RECTO", "BLUES", "BRIT 800" };
        for (int i = 0; i < 3; ++i)
        {
            auto* b = select.add (new juce::TextButton (names[i]));
            b->setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 2 ? juce::Button::ConnectedOnRight : 0));
            b->onClick = [this, i]
            {
                setParam (state, "amp_type", (float) i);
                if ((int) state.getRawParameterValue ("cab_type")->load() != ApolloAudioProcessor::kUserCabIndex)
                    setParam (state, "cab_type", (float) i);        // matched cabinet follows the amp
            };
            addAndMakeVisible (b);
        }
        static const char* const caps[6] { "Gain", "Bass", "Mid", "Treble", "Presence", "Master" };
        for (int k = 0; k < 6; ++k) addAndMakeVisible (knobs.add (new Knob (s, juce::String ("rect_") + suffix[k], caps[k], "amp0")));
        power.getProperties().set ("style", "jewel");
        power.onStateChange = [this] { repaint(); };
        addAndMakeVisible (power);
        powerAttachment = std::make_unique<APVTS::ButtonAttachment> (s, "amp_on", power);
        setAmp ((int) s.getRawParameterValue ("amp_type")->load());
    }

    void setAmp (int a)
    {
        a = juce::jlimit (0, 2, a);
        if (a == amp) return;
        amp = a;
        for (int k = 0; k < 6; ++k)
        {
            knobs[k]->attach (state, juce::String (ampPrefix[a]) + "_" + suffix[k]);
            knobs[k]->setStyle (skins[a].knob, skins[a].plateInk);
        }
        power.setColour (juce::ToggleButton::tickColourId, skins[a].lamp);
        for (int i = 0; i < 3; ++i) select[i]->setToggleState (i == a, juce::dontSendNotification);
        repaint();
    }
    int currentAmp() const noexcept { return amp; }

    void paint (Graphics& g) override
    {
        const int a = juce::jlimit (0, 2, amp);
        const auto& sk = skins[a];
        const auto b = body.toFloat();

        // selector tray
        g.setColour (juce::Colours::black.withAlpha (0.4f)); g.fillRoundedRectangle (tray.toFloat(), 10.0f);

        // floor shadow, feet, reflection
        g.setGradientFill (ColourGradient (juce::Colours::black.withAlpha (0.85f), b.getCentreX(), b.getBottom() + 6.0f, juce::Colours::transparentBlack, b.getCentreX(), b.getBottom() + 34.0f, false));
        g.fillEllipse (b.getX() - 30.0f, b.getBottom() - 14.0f, b.getWidth() + 60.0f, 46.0f);
        g.setColour (Colour (0xff050506));
        g.fillRoundedRectangle (b.getX() + 40.0f, b.getBottom() - 2.0f, 46.0f, 9.0f, 3.0f);
        g.fillRoundedRectangle (b.getRight() - 86.0f, b.getBottom() - 2.0f, 46.0f, 9.0f, 3.0f);
        softShadow (g, b, 20.0f, 34, 14, 0.8f);

        // tolex shell
        g.setGradientFill (ColourGradient (sk.tolex.brighter (a == 1 ? 0.12f : 0.22f), 0.0f, b.getY(), sk.tolex.darker (0.45f), 0.0f, b.getBottom(), false));
        g.fillRoundedRectangle (b, 20.0f);
        texture (g, tex().grain, b, 20.0f, a == 1 ? 0.55f : 0.9f);
        g.setGradientFill (ColourGradient (juce::Colours::white.withAlpha (0.22f), 0.0f, b.getY(), juce::Colours::transparentWhite, 0.0f, b.getY() + 16.0f, false));
        g.fillRoundedRectangle (b.withHeight (30.0f), 20.0f);
        g.setColour (juce::Colours::black.withAlpha (0.85f)); g.drawRoundedRectangle (b, 20.0f, 1.5f);
        // corner protectors
        for (int cx = 0; cx < 2; ++cx)
            for (int cy = 0; cy < 2; ++cy)
            {
                Graphics::ScopedSaveState ss (g);
                Path clip; clip.addRoundedRectangle (b, 20.0f); g.reduceClipRegion (clip);
                const juce::Point<float> corner (cx ? b.getRight() : b.getX(), cy ? b.getBottom() : b.getY());
                const Rectangle<float> cr (corner.x - 34.0f, corner.y - 34.0f, 68.0f, 68.0f);
                g.setGradientFill (ColourGradient (Colour (0xff3a3c42), cr.getX(), cr.getY(), Colour (0xff101113), cr.getRight(), cr.getBottom(), false));
                g.fillEllipse (cr);
                g.setColour (juce::Colours::white.withAlpha (0.12f)); g.drawEllipse (cr, 1.0f);
                screw (g, corner.x + (cx ? -14.0f : 14.0f), corner.y + (cy ? -14.0f : 14.0f), 3.2f);
            }

        // ---- front grille ----
        const auto f = front.toFloat();
        if (a == 2) { g.setColour (Colour (0xfff1efe6)); g.fillRoundedRectangle (f.expanded (5.0f), 9.0f);             // white piping
                      g.setColour (Colour (0xffc9a344)); g.fillRoundedRectangle (f.expanded (2.0f), 7.0f); }           // gold beading
        const Colour base = a == 0 ? Colour (0xff6c7078) : (a == 1 ? Colour (0xff6b3b30) : Colour (0xff17171a));
        g.setGradientFill (ColourGradient (base.brighter (0.25f), f.getX(), f.getY(), base.darker (0.5f), f.getRight(), f.getBottom(), false));
        g.fillRoundedRectangle (f, 6.0f);
        {
            Graphics::ScopedSaveState ss (g);
            Path clip; clip.addRoundedRectangle (f, 6.0f); g.reduceClipRegion (clip);
            if (a == 0)       // tread plate: offset diagonal bars
            {
                for (int row = 0; row * 13.0f < f.getHeight() + 13.0f; ++row)
                    for (int col = -1; col * 26.0f < f.getWidth() + 26.0f; ++col)
                    {
                        const float px = f.getX() + (float) col * 26.0f + ((row & 1) ? 13.0f : 0.0f), py = f.getY() + (float) row * 13.0f;
                        const bool flip = ((row + col) & 1) != 0;
                        const auto t = juce::AffineTransform::rotation (flip ? 0.785f : -0.785f).translated (px, py);
                        Path bar; bar.addRoundedRectangle (-7.0f, -1.6f, 14.0f, 3.2f, 1.6f);
                        g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillPath (bar, t.translated (0.6f, 1.2f));
                        g.setColour (juce::Colours::white.withAlpha (0.42f)); g.fillPath (bar, t);
                    }
                g.setTiledImageFill (tex().brushed, 0, 0, 0.35f); g.fillRect (f);
            }
            else              // woven cloth
            {
                const float step = a == 1 ? 5.0f : 4.0f;
                g.setColour (juce::Colours::black.withAlpha (a == 1 ? 0.28f : 0.5f));
                for (float yy = f.getY(); yy < f.getBottom(); yy += step) g.fillRect (f.getX(), yy, f.getWidth(), 1.2f);
                g.setColour ((a == 1 ? Colour (0xfff0d8a8) : juce::Colours::white).withAlpha (a == 1 ? 0.16f : 0.07f));
                for (float xx = f.getX(); xx < f.getRight(); xx += step) g.fillRect (xx, f.getY(), 1.2f, f.getHeight());
                if (a == 1)
                {
                    g.setColour (Colour (0xffe9cf9a).withAlpha (0.22f));
                    for (float yy = f.getY() + 14.0f; yy < f.getBottom(); yy += 28.0f) g.fillRect (f.getX(), yy, f.getWidth(), 2.0f);
                }
                g.setTiledImageFill (tex().grain, 0, 0, 0.6f); g.fillRect (f);
            }
            // light falloff and recess shadow
            g.setGradientFill (ColourGradient (juce::Colours::white.withAlpha (0.14f), f.getCentreX(), f.getY() - 40.0f, juce::Colours::black.withAlpha (0.45f), f.getX(), f.getBottom() + 40.0f, true));
            g.fillRect (f);
            g.setGradientFill (ColourGradient (juce::Colours::black.withAlpha (0.7f), 0.0f, f.getY(), juce::Colours::transparentBlack, 0.0f, f.getY() + 22.0f, false));
            g.fillRect (f.withHeight (22.0f));
        }
        g.setColour (juce::Colours::black.withAlpha (0.8f)); g.drawRoundedRectangle (f, 6.0f, 1.2f);

        // ---- badge ----
        if (a == 0)
        {
            const auto bd = f.withSizeKeepingCentre (300.0f, 64.0f);
            softShadow (g, bd, 4.0f, 10, 4, 0.7f);
            g.setGradientFill (chrome (bd)); g.fillRoundedRectangle (bd, 4.0f);
            g.setColour (Colour (0xff0c0c0e)); g.fillRoundedRectangle (bd.reduced (4.0f), 2.0f);
            g.setColour (Colour (0xffe9ebef)); g.setFont (font (30.0f, true, 0.22f));
            g.drawText (sk.badge, bd.withTrimmedBottom (14.0f), juce::Justification::centred);
            g.setColour (Colour (0xffff3b30)); g.setFont (font (8.5f, true, 0.35f));
            g.drawText (sk.tag, bd.withTrimmedTop (42.0f), juce::Justification::centred);
            screw (g, bd.getX() + 10.0f, bd.getCentreY(), 2.6f); screw (g, bd.getRight() - 10.0f, bd.getCentreY(), 2.6f);
        }
        else
        {
            const auto bd = a == 1 ? f.withSizeKeepingCentre (300.0f, 70.0f) : Rectangle<float> (f.getX() + 34.0f, f.getCentreY() - 34.0f, 320.0f, 68.0f);
            auto fnt = juce::Font (juce::FontOptions (a == 1 ? 46.0f : 44.0f, a == 1 ? (juce::Font::bold | juce::Font::italic) : juce::Font::bold)).withExtraKerningFactor (a == 1 ? 0.04f : 0.1f);
            g.setFont (fnt);
            g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawText (sk.badge, bd.translated (0.0f, 3.0f), a == 1 ? juce::Justification::centred : juce::Justification::centredLeft);
            g.setGradientFill (a == 1 ? chrome (bd.reduced (0.0f, 12.0f)) : ColourGradient (Colour (0xffffffff), 0.0f, bd.getY(), Colour (0xffd9d6cc), 0.0f, bd.getBottom(), false));
            g.drawText (sk.badge, bd, a == 1 ? juce::Justification::centred : juce::Justification::centredLeft);
            g.setColour ((a == 1 ? Colour (0xfff0d8a8) : Colour (0xffc9a344)).withAlpha (0.9f)); g.setFont (font (9.0f, true, 0.35f));
            g.drawText (sk.tag, bd.translated (a == 1 ? 0.0f : 3.0f, 40.0f), a == 1 ? juce::Justification::centred : juce::Justification::centredLeft);
        }

        // ---- control plate ----
        const auto p = plate.toFloat();
        softShadow (g, p, 5.0f, 8, 3, 0.6f);
        if (a == 0)      g.setGradientFill (ColourGradient (Colour (0xff1d1e22), 0.0f, p.getY(), Colour (0xff0b0b0d), 0.0f, p.getBottom(), false));
        else if (a == 1) g.setGradientFill (ColourGradient (Colour (0xffe6e8ec), 0.0f, p.getY(), Colour (0xff9da2ab), 0.0f, p.getBottom(), false));
        else           { ColourGradient gold (Colour (0xffeacb78), 0.0f, p.getY(), Colour (0xff9c7a26), 0.0f, p.getBottom(), false); gold.addColour (0.35, Colour (0xffd6b257)); g.setGradientFill (gold); }
        g.fillRoundedRectangle (p, 5.0f);
        texture (g, tex().brushed, p, 5.0f, a == 0 ? 0.5f : 0.4f);
        g.setGradientFill (ColourGradient (juce::Colours::white.withAlpha (0.35f), 0.0f, p.getY(), juce::Colours::black.withAlpha (0.45f), 0.0f, p.getBottom(), false));
        g.drawRoundedRectangle (p.reduced (0.6f), 5.0f, 1.2f);
        if (a == 0) { g.setColour (Colour (0xffb9bec7).withAlpha (0.55f)); g.drawRoundedRectangle (p.reduced (5.0f), 3.0f, 0.8f); }

        // input jack + power lamp legends
        const juce::Point<float> jack (p.getX() + 46.0f, p.getCentreY() - 6.0f);
        g.setGradientFill (chrome ({ jack.x - 13.0f, jack.y - 13.0f, 26.0f, 26.0f })); g.fillEllipse (jack.x - 13.0f, jack.y - 13.0f, 26.0f, 26.0f);
        Path nut; nut.addPolygon (jack, 6, 10.0f); g.setColour (Colour (0xff6b7079)); g.fillPath (nut);
        g.setColour (Colour (0xff050506)); g.fillEllipse (jack.x - 5.5f, jack.y - 5.5f, 11.0f, 11.0f);
        g.setColour (sk.plateInk.withAlpha (0.9f)); g.setFont (font (9.5f, true, 0.12f));
        g.drawText ("INPUT", Rectangle<float> (jack.x - 30.0f, p.getBottom() - 34.0f, 60.0f, 14.0f), juce::Justification::centred);
        g.drawText (power.getToggleState() ? "ON" : "STANDBY", Rectangle<float> ((float) power.getBounds().getCentreX() - 34.0f, p.getBottom() - 34.0f, 68.0f, 14.0f), juce::Justification::centred);
    }

    void resized() override
    {
        tray = Rectangle<int> (0, 14, 348, 34).withX ((getWidth() - 348) / 2);
        auto sel = tray.reduced (3);
        const int sw = sel.getWidth() / 3;
        for (int i = 0; i < 3; ++i) select[i]->setBounds (sel.removeFromLeft (sw));
        body = Rectangle<int> (0, 68, 840, 420).withX ((getWidth() - 840) / 2);
        auto in = body.reduced (26, 24);
        plate = in.removeFromBottom (140);
        in.removeFromBottom (18);
        front = in;
        auto kr = plate.withTrimmedLeft (96).withTrimmedRight (104).reduced (0, 10);
        const int kw = kr.getWidth() / 6;
        for (int k = 0; k < 6; ++k) knobs[k]->setBounds (kr.removeFromLeft (kw).withSizeKeepingCentre (juce::jmin (kw, 100), kr.getHeight()));
        power.setBounds (Rectangle<int> (0, 0, 100, 100).withCentre ({ plate.getRight() - 52, plate.getCentreY() - 6 }));
    }

private:
    static constexpr const char* suffix[6] { "gain", "bass", "mid", "treble", "presence", "master" };
    APVTS& state; int amp = -1;
    juce::OwnedArray<juce::TextButton> select; juce::OwnedArray<Knob> knobs;
    juce::ToggleButton power; std::unique_ptr<APVTS::ButtonAttachment> powerAttachment;
    Rectangle<int> body, front, plate, tray;
};

//==============================================================================
void glassPanel (Graphics& g, Rectangle<float> r)
{
    softShadow (g, r, 14.0f, 24, 10, 0.55f);
    g.setGradientFill (ColourGradient (Colour (0xf0242830), 0.0f, r.getY(), Colour (0xf015171c), 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle (r, 14.0f);
    g.setGradientFill (ColourGradient (juce::Colours::white.withAlpha (0.16f), 0.0f, r.getY(), juce::Colours::white.withAlpha (0.02f), 0.0f, r.getBottom(), false));
    g.drawRoundedRectangle (r.reduced (0.5f), 14.0f, 1.0f);
}

class CabPage final : public juce::Component
{
public:
    explicit CabPage (ApolloAudioProcessor& pr) : proc (pr),
        loCut (pr.apvts, "cab_locut", "Low Cut", "bar"), hiCut (pr.apvts, "cab_hicut", "High Cut", "bar"), level (pr.apvts, "cab_level", "Level", "bar")
    {
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (pr.apvts.getParameter ("cab_type"))) type.addItemList (c->choices, 1);
        addAndMakeVisible (type);
        typeAttachment = std::make_unique<APVTS::ComboBoxAttachment> (pr.apvts, "cab_type", type);
        load.setButtonText ("LOAD IR");
        load.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> ("Load an impulse response (WAV / AIFF)", juce::File(), "*.wav;*.aif;*.aiff");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc) { const auto f = fc.getResult(); if (f.existsAsFile()) { proc.loadUserIR (f); refresh(); } });
        };
        addAndMakeVisible (load);
        irName.setFont (font (12.0f)); irName.setColour (juce::Label::textColourId, textDim); irName.setMinimumHorizontalScale (0.7f);
        addAndMakeVisible (irName);
        power.setButtonText ("ACTIVE"); power.setColour (juce::ToggleButton::tickColourId, accent);
        power.onStateChange = [this] { repaint(); };
        addAndMakeVisible (power);
        powerAttachment = std::make_unique<APVTS::ButtonAttachment> (pr.apvts, "cab_on", power);
        for (auto* k : { &loCut, &hiCut, &level }) addAndMakeVisible (k);
        refresh();
    }
    void refresh() { irName.setText (proc.getUserIRName(), juce::dontSendNotification); repaint(); }

    void paint (Graphics& g) override
    {
        const int t = (int) proc.apvts.getRawParameterValue ("cab_type")->load();
        const auto c = cabArea.toFloat();
        const bool cream = t == 1;
        const Colour tolex = cream ? Colour (0xffb9a274) : Colour (0xff0e0e10);
        const Colour cloth = cream ? Colour (0xff6b3b30) : (t == 2 ? Colour (0xff3a3327) : Colour (0xff1a1b1e));

        g.setGradientFill (ColourGradient (juce::Colours::black.withAlpha (0.85f), c.getCentreX(), c.getBottom() + 6.0f, juce::Colours::transparentBlack, c.getCentreX(), c.getBottom() + 32.0f, false));
        g.fillEllipse (c.getX() - 24.0f, c.getBottom() - 14.0f, c.getWidth() + 48.0f, 44.0f);
        softShadow (g, c, 18.0f, 34, 14, 0.8f);
        g.setGradientFill (ColourGradient (tolex.brighter (cream ? 0.12f : 0.22f), 0.0f, c.getY(), tolex.darker (0.45f), 0.0f, c.getBottom(), false));
        g.fillRoundedRectangle (c, 18.0f);
        texture (g, tex().grain, c, 18.0f, cream ? 0.55f : 0.9f);
        g.setColour (juce::Colours::black.withAlpha (0.85f)); g.drawRoundedRectangle (c, 18.0f, 1.5f);

        const auto in = c.reduced (24.0f);
        if (t == 2 || t == 0) { g.setColour (t == 2 ? Colour (0xfff1efe6) : Colour (0xff3a3c42)); g.fillRoundedRectangle (in.expanded (4.0f), 10.0f); }
        g.setGradientFill (ColourGradient (cloth.brighter (0.2f), in.getX(), in.getY(), cloth.darker (0.5f), in.getRight(), in.getBottom(), false));
        g.fillRoundedRectangle (in, 7.0f);
        {
            Graphics::ScopedSaveState ss (g);
            Path clip; clip.addRoundedRectangle (in, 7.0f); g.reduceClipRegion (clip);
            // speakers glimpsed through the cloth
            const int n = (t == 1) ? 1 : (t == 3 ? 0 : 2);
            for (int row = 0; row < n; ++row)
                for (int col = 0; col < n; ++col)
                {
                    const float cw = in.getWidth() / (float) n, ch = in.getHeight() / (float) n;
                    const float d = juce::jmin (cw, ch) * (n == 1 ? 0.74f : 0.88f);
                    const juce::Point<float> ctr (in.getX() + cw * ((float) col + 0.5f), in.getY() + ch * ((float) row + 0.5f));
                    g.setGradientFill (ColourGradient (juce::Colours::black.withAlpha (0.2f), ctr.x, ctr.y, juce::Colours::black.withAlpha (0.62f), ctr.x + d * 0.5f, ctr.y, true));
                    g.fillEllipse (ctr.x - d / 2, ctr.y - d / 2, d, d);
                    g.setColour (juce::Colours::white.withAlpha (0.06f)); g.drawEllipse (ctr.x - d / 2, ctr.y - d / 2, d, d, 3.0f);
                    for (float k = 0.4f; k < 0.95f; k += 0.14f) { g.setColour (juce::Colours::black.withAlpha (0.16f)); g.drawEllipse (ctr.x - d * k / 2, ctr.y - d * k / 2, d * k, d * k, 1.2f); }
                    g.setGradientFill (ColourGradient (Colour (0xff3a3c40).withAlpha (0.8f), ctr.x - d * 0.05f, ctr.y - d * 0.06f, juce::Colours::black.withAlpha (0.85f), ctr.x + d * 0.17f, ctr.y + d * 0.17f, true));
                    g.fillEllipse (ctr.x - d * 0.17f, ctr.y - d * 0.17f, d * 0.34f, d * 0.34f);
                }
            const float step = cream ? 5.0f : 4.0f;
            g.setColour (juce::Colours::black.withAlpha (0.3f));
            for (float yy = in.getY(); yy < in.getBottom(); yy += step) g.fillRect (in.getX(), yy, in.getWidth(), 1.2f);
            g.setColour ((cream ? Colour (0xfff0d8a8) : juce::Colours::white).withAlpha (cream ? 0.14f : 0.06f));
            for (float xx = in.getX(); xx < in.getRight(); xx += step) g.fillRect (xx, in.getY(), 1.2f, in.getHeight());
            g.setTiledImageFill (tex().grain, 0, 0, 0.6f); g.fillRect (in);
            g.setGradientFill (ColourGradient (juce::Colours::white.withAlpha (0.10f), in.getCentreX(), in.getY() - 30.0f, juce::Colours::black.withAlpha (0.4f), in.getX(), in.getBottom() + 40.0f, true));
            g.fillRect (in);
            if (n == 0)
            {
                g.setColour (text.withAlpha (0.85f)); g.setFont (font (20.0f, true, 0.2f));
                g.drawText ("USER IR", in, juce::Justification::centred);
            }
        }
        g.setColour (juce::Colours::black.withAlpha (0.8f)); g.drawRoundedRectangle (in, 7.0f, 1.2f);
        const auto badge = Rectangle<float> (0.0f, 0.0f, 96.0f, 20.0f).withCentre ({ c.getCentreX(), in.getBottom() - 22.0f });
        g.setGradientFill (chrome (badge)); g.fillRoundedRectangle (badge, 3.0f);
        g.setColour (Colour (0xff0c0c0e)); g.setFont (font (11.0f, true, 0.3f)); g.drawText ("APOLLO", badge, juce::Justification::centred);
        if (! power.getToggleState()) { g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (c, 18.0f); }

        glassPanel (g, sideArea.toFloat());
        g.setColour (text); g.setFont (font (13.0f, true, 0.22f));
        g.drawText ("CABINET", sideArea.reduced (22, 16).removeFromTop (26), juce::Justification::centredLeft);
        g.setColour (textDim); g.setFont (font (9.5f, true, 0.2f));
        g.drawText ("MODEL", type.getX(), type.getY() - 18, 120, 14, juce::Justification::centredLeft);
        g.drawText ("IMPULSE RESPONSE", load.getX(), load.getY() - 18, 200, 14, juce::Justification::centredLeft);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawHorizontalLine (load.getBottom() + 20, (float) sideArea.getX() + 22.0f, (float) sideArea.getRight() - 22.0f);
    }
    void resized() override
    {
        cabArea = Rectangle<int> (150, 74, 414, 414);
        sideArea = Rectangle<int> (620, 104, 320, 352);
        auto s = sideArea.reduced (22, 16);
        auto head = s.removeFromTop (26); power.setBounds (head.removeFromRight (92));
        s.removeFromTop (34);
        type.setBounds (s.removeFromTop (32)); s.removeFromTop (32);
        auto row = s.removeFromTop (30); load.setBounds (row.removeFromLeft (92)); row.removeFromLeft (10); irName.setBounds (row);
        s.removeFromTop (36);
        auto kr = s.removeFromTop (92); const int kw = kr.getWidth() / 3;
        for (auto* k : { &loCut, &hiCut, &level }) k->setBounds (kr.removeFromLeft (kw).withSizeKeepingCentre (72, 88));
    }
private:
    ApolloAudioProcessor& proc;
    juce::ComboBox type; std::unique_ptr<APVTS::ComboBoxAttachment> typeAttachment;
    juce::TextButton load; juce::Label irName; juce::ToggleButton power; std::unique_ptr<APVTS::ButtonAttachment> powerAttachment;
    Knob loCut, hiCut, level; std::unique_ptr<juce::FileChooser> chooser;
    Rectangle<int> cabArea, sideArea;
};

//==============================================================================
class EqPage final : public juce::Component
{
public:
    explicit EqPage (APVTS& s)
    {
        for (int i = 0; i < apollo::GraphicEQ::numBands; ++i)
        {
            auto* sl = sliders.add (new juce::Slider (juce::Slider::LinearVertical, juce::Slider::NoTextBox));
            sl->setPopupDisplayEnabled (true, true, this);
            addAndMakeVisible (sl);
            atts.add (new APVTS::SliderAttachment (s, "eq_b" + juce::String (i), *sl));
        }
        power.setButtonText ("ACTIVE"); power.setColour (juce::ToggleButton::tickColourId, accent);
        power.onStateChange = [this] { repaint(); };
        addAndMakeVisible (power);
        powerAttachment = std::make_unique<APVTS::ButtonAttachment> (s, "eq_on", power);
        flat.setButtonText ("FLAT");
        flat.onClick = [&s] { for (int i = 0; i < apollo::GraphicEQ::numBands; ++i) setParam (s, "eq_b" + juce::String (i), 0.0f); };
        addAndMakeVisible (flat);
    }
    void paint (Graphics& g) override
    {
        const auto r = rack.toFloat();
        g.setGradientFill (ColourGradient (juce::Colours::black.withAlpha (0.8f), r.getCentreX(), r.getBottom() + 4.0f, juce::Colours::transparentBlack, r.getCentreX(), r.getBottom() + 30.0f, false));
        g.fillEllipse (r.getX() - 20.0f, r.getBottom() - 14.0f, r.getWidth() + 40.0f, 42.0f);
        softShadow (g, r, 8.0f, 30, 12, 0.8f);
        g.setGradientFill (ColourGradient (Colour (0xff383c45), 0.0f, r.getY(), Colour (0xff1a1c21), 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, 8.0f);
        texture (g, tex().brushed, r, 8.0f, 0.3f);
        g.setGradientFill (ColourGradient (juce::Colours::white.withAlpha (0.3f), 0.0f, r.getY(), juce::Colours::black.withAlpha (0.5f), 0.0f, r.getBottom(), false));
        g.drawRoundedRectangle (r.reduced (0.6f), 8.0f, 1.2f);
        for (float sy : { r.getY() + 26.0f, r.getBottom() - 26.0f }) { screw (g, r.getX() + 22.0f, sy, 5.0f); screw (g, r.getRight() - 22.0f, sy, 5.0f); }

        const auto face = well.toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (face, 8.0f);
        g.setGradientFill (ColourGradient (juce::Colours::black.withAlpha (0.6f), 0.0f, face.getY(), juce::Colours::transparentBlack, 0.0f, face.getY() + 14.0f, false));
        g.fillRoundedRectangle (face.withHeight (20.0f), 8.0f);
        g.setColour (juce::Colours::white.withAlpha (0.07f)); g.drawRoundedRectangle (face, 8.0f, 1.0f);

        g.setColour (text.withAlpha (0.92f)); g.setFont (font (13.0f, true, 0.24f));
        g.drawText ("GRAPHIC EQ", rack.getX() + 48, rack.getY() + 14, 200, 24, juce::Justification::centredLeft);
        g.setColour (textDim); g.setFont (font (9.5f, true, 0.2f));
        g.drawText ("9 BAND  /  12 dB", rack.getX() + 164, rack.getY() + 14, 200, 24, juce::Justification::centredLeft);

        if (sliders.isEmpty()) return;
        const auto sb = sliders[0]->getBounds();
        const float top = (float) sb.getY() + 17.0f, bot = (float) sb.getBottom() - 17.0f;      // thumb travel
        static const char* const marks[5] { "+12", "+6", "0", "-6", "-12" };
        for (int i = 0; i < 5; ++i)
        {
            const float yy = top + (bot - top) * (float) i / 4.0f;
            g.setColour (juce::Colours::white.withAlpha (i == 2 ? 0.16f : 0.06f));
            g.drawHorizontalLine ((int) yy, face.getX() + 46.0f, face.getRight() - 16.0f);
            g.setColour (textDim); g.setFont (font (9.0f, true));
            g.drawText (marks[i], (int) face.getX() + 8, (int) yy - 7, 32, 14, juce::Justification::centredRight);
        }
        static const char* const labels[9] { "62", "125", "250", "500", "1k", "2k", "4k", "8k", "16k" };
        g.setFont (font (10.5f, true, 0.08f)); g.setColour (power.getToggleState() ? text.withAlpha (0.9f) : textDim);
        for (int i = 0; i < sliders.size(); ++i)
            g.drawText (labels[i], sliders[i]->getX() - 10, sliders[i]->getBottom() + 4, sliders[i]->getWidth() + 20, 16, juce::Justification::centred);
    }
    void resized() override
    {
        rack = Rectangle<int> (80, 96, getWidth() - 160, 384);
        auto head = rack.reduced (48, 12).removeFromTop (28);
        power.setBounds (head.removeFromRight (92)); head.removeFromRight (10); flat.setBounds (head.removeFromRight (60));
        well = rack.reduced (48, 0).withTrimmedTop (52).withTrimmedBottom (22);
        auto r = well.reduced (0, 12).withTrimmedLeft (50).withTrimmedRight (14).withTrimmedBottom (22);
        const int w = r.getWidth() / sliders.size();
        for (auto* s : sliders) s->setBounds (r.removeFromLeft (w).withSizeKeepingCentre (40, r.getHeight()));
    }
private:
    juce::OwnedArray<juce::Slider> sliders; juce::OwnedArray<APVTS::SliderAttachment> atts;
    juce::ToggleButton power; std::unique_ptr<APVTS::ButtonAttachment> powerAttachment; juce::TextButton flat; Rectangle<int> rack, well;
};

//==============================================================================
/** Section icon in the top bar. */
class NavButton final : public juce::Button
{
public:
    NavButton (int iconIndex, const juce::String& caption) : juce::Button (caption), icon (iconIndex), label (caption) {}
    bool active = false;
    void paintButton (Graphics& g, bool over, bool) override
    {
        const auto r = getLocalBounds().toFloat();
        const bool sel = getToggleState();
        const Colour col = sel ? accent : (over ? ui::text : ui::textDim);
        if (sel)
        {
            g.setGradientFill (ColourGradient (accent.withAlpha (0.20f), r.getCentreX(), r.getBottom(), accent.withAlpha (0.0f), r.getCentreX(), r.getY() + 8.0f, false));
            g.fillRect (r);
            g.setColour (accent); g.fillRoundedRectangle (r.getCentreX() - 18.0f, r.getBottom() - 3.0f, 36.0f, 3.0f, 1.5f);
        }
        const auto ic = Rectangle<float> (0.0f, 0.0f, 26.0f, 22.0f).withCentre ({ r.getCentreX(), r.getY() + 24.0f });
        Path p; const juce::PathStrokeType stroke (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        g.setColour (col);
        switch (icon)
        {
            case 0: p.addRoundedRectangle (ic.withSizeKeepingCentre (15.0f, 22.0f), 3.0f); g.strokePath (p, stroke);
                    g.fillEllipse (ic.getCentreX() - 3.0f, ic.getY() + 4.0f, 6.0f, 6.0f); g.fillRoundedRectangle (ic.getCentreX() - 4.0f, ic.getBottom() - 7.0f, 8.0f, 3.0f, 1.5f); break;
            case 1: p.addRoundedRectangle (ic.reduced (0.0f, 2.0f), 3.0f); g.strokePath (p, stroke);
                    g.drawLine (ic.getX(), ic.getCentreY() + 2.0f, ic.getRight(), ic.getCentreY() + 2.0f, 1.4f);
                    for (int i = 0; i < 4; ++i) g.fillEllipse (ic.getX() + 4.0f + (float) i * 5.4f, ic.getBottom() - 7.5f, 2.6f, 2.6f); break;
            case 2: p.addRoundedRectangle (ic.withSizeKeepingCentre (20.0f, 22.0f), 3.0f); p.addEllipse (ic.getCentreX() - 6.5f, ic.getCentreY() - 6.5f, 13.0f, 13.0f); g.strokePath (p, stroke);
                    g.fillEllipse (ic.getCentreX() - 2.0f, ic.getCentreY() - 2.0f, 4.0f, 4.0f); break;
            case 3: for (int i = 0; i < 3; ++i)
                    {
                        const float xx = ic.getX() + 5.0f + (float) i * 8.0f, ky = ic.getY() + (i == 1 ? 13.0f : (i == 0 ? 6.0f : 9.0f));
                        g.drawLine (xx, ic.getY() + 1.0f, xx, ic.getBottom() - 1.0f, 1.5f);
                        g.fillRoundedRectangle (xx - 3.5f, ky - 2.5f, 7.0f, 5.0f, 1.5f);
                    } break;
            default: p.startNewSubPath (ic.getX(), ic.getCentreY());
                     for (float t = 0.0f; t <= 1.001f; t += 0.05f) p.lineTo (ic.getX() + t * ic.getWidth(), ic.getCentreY() - std::sin (t * 12.566f) * 7.0f * (1.0f - t * 0.55f));
                     g.strokePath (p, stroke); break;
        }
        g.setFont (font (9.0f, true, 0.16f)); g.setColour (col.withAlpha (sel ? 1.0f : 0.9f));
        g.drawText (label, r.withTrimmedTop (40.0f).withTrimmedBottom (6.0f), juce::Justification::centred);
        led (g, { r.getRight() - 14.0f, r.getY() + 13.0f }, 2.4f, Colour (0xff59e07a), active);
    }
private:
    int icon; juce::String label;
};
} // namespace

//==============================================================================
class ApolloAudioProcessorEditor::Content final : public juce::Component
{
public:
    static constexpr int topH = 66, botH = 60;

    explicit Content (ApolloAudioProcessor& pr)
        : proc (pr), amp (pr.apvts), cab (pr), eq (pr.apvts),
          inKnob (pr.apvts, "in_gain", "Input", "bar"), outKnob (pr.apvts, "out_gain", "Output", "bar"), gateKnob (pr.apvts, "gate_thresh", "Gate", "bar")
    {
        auto& s = pr.apvts;
        pre.add (new Pedal (s, "Voicer", "Harmony", "mv_on", Colour (0xff5b3f9e),
                            { { "mv_dry", "Dry" }, { "mv1_semi", "Voice 1" }, { "mv1_level", "Level 1" }, { "mv2_semi", "Voice 2" }, { "mv2_level", "Level 2" } }, 3));
        pre.add (new Pedal (s, "Squeeze", "Compressor", "comp_on", Colour (0xffd9dde3),
                            { { "comp_thresh", "Thresh" }, { "comp_ratio", "Ratio" }, { "comp_makeup", "Level" }, { "comp_attack", "Attack" }, { "comp_release", "Release" }, { "comp_mix", "Blend" } }, 3));
        pre.add (new Pedal (s, "Green", "Overdrive", "od1_on", Colour (0xff2f8f45), { { "od1_drive", "Drive" }, { "od1_tone", "Tone" }, { "od1_level", "Level" } }, 3));
        pre.add (new Pedal (s, "Gold", "Transparent Drive", "od2_on", Colour (0xffc89b2c), { { "od2_gain", "Gain" }, { "od2_treble", "Treble" }, { "od2_level", "Output" } }, 3));
        post.pedalW = 250; post.gap = 34;
        post.add (new Pedal (s, "Shimmer", "Stereo Chorus", "cho_on", Colour (0xff3554b8), { { "cho_rate", "Rate" }, { "cho_depth", "Depth" }, { "cho_mix", "Mix" } }, 3));
        post.add (new DelayPedal (s));
        post.add (new Pedal (s, "Hall", "Reverb", "rev_on", Colour (0xff9c3550), { { "rev_decay", "Decay" }, { "rev_tone", "Tone" }, { "rev_mix", "Mix" } }, 3));

        pages = { &pre, &amp, &cab, &eq, &post };
        static const char* const tabNames[5] { "PEDALS", "AMP", "CAB", "EQ", "FX" };
        for (int i = 0; i < 5; ++i)
        {
            addChildComponent (pages[(size_t) i]);
            auto* b = tabs.add (new NavButton (i, tabNames[i]));
            b->onClick = [this, i] { showPage (i); };
            addAndMakeVisible (b);
        }

        const auto& fp = ApolloAudioProcessor::getFactoryPresets();
        for (int i = 0; i < (int) fp.size(); ++i) presets.addItem (fp[(size_t) i].name, i + 1);
        presets.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
        presets.setJustificationType (juce::Justification::centred);
        presets.onChange = [this] { const int id = presets.getSelectedId(); if (id > 0) proc.setCurrentProgram (id - 1); };
        addAndMakeVisible (presets);
        prev.setButtonText ("<"); next.setButtonText (">");
        auto step = [this] (int d)
        {
            const int n = presets.getNumItems(); if (n == 0) return;
            const int cur = juce::jmax (0, presets.getSelectedId() - 1);
            presets.setSelectedId ((cur + d + n) % n + 1, juce::sendNotificationSync);
        };
        prev.onClick = [step] { step (-1); }; next.onClick = [step] { step (1); };
        save.setButtonText ("SAVE"); loadBtn.setButtonText ("LOAD");
        save.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> ("Save preset", presetDir().getChildFile ("My Preset.apollo"), "*.apollo");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                                  [this] (const juce::FileChooser& fc)
                                  {
                                      auto f = fc.getResult(); if (f == juce::File()) return;
                                      f = f.withFileExtension ("apollo");
                                      if (proc.savePresetToFile (f)) presets.setText (f.getFileNameWithoutExtension(), juce::dontSendNotification);
                                  });
        };
        loadBtn.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> ("Load preset", presetDir(), "*.apollo");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc)
                                  {
                                      const auto f = fc.getResult();
                                      if (f.existsAsFile() && proc.loadPresetFromFile (f)) { presets.setText (f.getFileNameWithoutExtension(), juce::dontSendNotification); cab.refresh(); }
                                  });
        };
        for (auto* b : { &prev, &next, &save, &loadBtn }) addAndMakeVisible (b);

        for (auto* k : { &inKnob, &outKnob, &gateKnob }) addAndMakeVisible (k);
        gateOn.setButtonText ("GATE"); gateOn.setColour (juce::ToggleButton::tickColourId, accent);
        addAndMakeVisible (gateOn);
        gateAttachment = std::make_unique<APVTS::ButtonAttachment> (s, "gate_on", gateOn);

        auto addChoice = [&s, this] (juce::ComboBox& box, const char* id, std::unique_ptr<APVTS::ComboBoxAttachment>& att)
        {
            if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (id))) box.addItemList (c->choices, 1);
            addAndMakeVisible (box);
            att = std::make_unique<APVTS::ComboBoxAttachment> (s, id, box);
        };
        addChoice (inChan, "in_chan", inChanAtt);
        addChoice (quality, "quality", qualityAtt);

        setSize (ApolloAudioProcessorEditor::baseW, ApolloAudioProcessorEditor::baseH);
        showPage (1, false);
    }

    void showPage (int i, bool animate = true)
    {
        if (i == page) return;
        auto& anim = juce::Desktop::getInstance().getAnimator();
        for (int k = 0; k < 5; ++k)
        {
            tabs[k]->setToggleState (k == i, juce::dontSendNotification);
            if (k != i) { anim.cancelAnimation (pages[(size_t) k], false); pages[(size_t) k]->setVisible (false); }
        }
        page = i;
        if (animate) { pages[(size_t) i]->setAlpha (0.0f); pages[(size_t) i]->setVisible (true); anim.fadeIn (pages[(size_t) i], 170); }
        else         { pages[(size_t) i]->setAlpha (1.0f); pages[(size_t) i]->setVisible (true); }
    }

    void tick()
    {
        auto& s = proc.apvts;
        const int a = (int) s.getRawParameterValue ("amp_type")->load();
        if (a != amp.currentAmp()) amp.setAmp (a);
        const int c = (int) s.getRawParameterValue ("cab_type")->load();
        if (c != lastCab) { lastCab = c; cab.refresh(); }
        const bool act[5] { isOn (s, "mv_on") || isOn (s, "comp_on") || isOn (s, "od1_on") || isOn (s, "od2_on"), isOn (s, "amp_on"), isOn (s, "cab_on"),
                            isOn (s, "eq_on"), isOn (s, "cho_on") || isOn (s, "dly_on") || isOn (s, "rev_on") };
        for (int i = 0; i < 5; ++i)
            if (auto* nb = dynamic_cast<NavButton*> (tabs[i])) if (nb->active != act[i]) { nb->active = act[i]; nb->repaint(); }
        auto decay = [] (float& v, float in) { v = in > v ? in : v * 0.88f; };
        decay (mIn, proc.meterIn.load()); decay (mOut, proc.meterOut.load());
        gateOpen = proc.gateGainMeter.load();
        repaint (0, getHeight() - botH, getWidth(), botH);
    }

    void paint (Graphics& g) override
    {
        if (! backdrop.isValid()) renderBackdrop();
        g.drawImageAt (backdrop, 0, 0);

        auto meter = [&g] (Rectangle<int> r, float v)
        {
            const int segs = 22; const float sw = (float) r.getWidth() / (float) segs;
            const float db = juce::jlimit (-54.0f, 0.0f, juce::Decibels::gainToDecibels (v, -54.0f));
            const int lit = (int) std::round ((db + 54.0f) / 54.0f * (float) segs);
            for (int i = 0; i < segs; ++i)
            {
                const Colour col = i >= segs - 2 ? Colour (0xffff4a3c) : (i >= segs - 7 ? accent : Colour (0xff59e07a));
                g.setColour (i < lit ? col : juce::Colours::white.withAlpha (0.07f));
                g.fillRoundedRectangle ((float) r.getX() + (float) i * sw, (float) r.getY(), sw - 2.0f, (float) r.getHeight(), 1.2f);
            }
        };
        meter (inMeter, mIn); meter (outMeter, mOut);
        led (g, gateLed, 3.0f, Colour (0xff59e07a), gateOpen > 0.5f);
    }

    void resized() override
    {
        int x = 196;
        for (auto* t : tabs) { t->setBounds (x, 0, 68, topH); x += 70; }
        prev.setBounds (640, 19, 28, 28); presets.setBounds (672, 19, 206, 28); next.setBounds (882, 19, 28, 28);
        save.setBounds (922, 19, 48, 28); loadBtn.setBounds (974, 19, 48, 28);

        const Rectangle<int> stage (0, topH, getWidth(), getHeight() - topH - botH);
        for (auto* p : pages) p->setBounds (stage);

        const int by = getHeight() - botH;
        inKnob.setBounds (16, by + 2, 60, 56);  inMeter = { 82, by + 26, 132, 7 };
        gateKnob.setBounds (236, by + 2, 60, 56); gateOn.setBounds (300, by + 17, 76, 26); gateLed = { 386.0f, (float) by + 30.0f };
        inChan.setBounds (466, by + 17, 118, 26); quality.setBounds (676, by + 17, 64, 26);
        outMeter = { 826, by + 26, 132, 7 }; outKnob.setBounds (964, by + 2, 60, 56);
        backdrop = {};
    }

private:
    void renderBackdrop()
    {
        backdrop = juce::Image (juce::Image::RGB, getWidth(), getHeight(), true);
        Graphics g (backdrop);
        const float w = (float) getWidth(), h = (float) getHeight();
        const float floorY = (float) topH + 492.0f, botY = h - (float) botH;
        g.fillAll (bg);
        // back wall with a soft spotlight, then the stage floor
        g.setGradientFill (ColourGradient (Colour (0xff23262e), w * 0.5f, (float) topH + 150.0f, Colour (0xff0a0b0d), w * 0.5f - 640.0f, (float) topH + 150.0f, true));
        g.fillRect (0.0f, (float) topH, w, floorY - (float) topH);
        g.setGradientFill (ColourGradient (Colour (0xff1b1d23), 0.0f, floorY, Colour (0xff08090a), 0.0f, botY, false));
        g.fillRect (0.0f, floorY, w, botY - floorY);
        g.setGradientFill (ColourGradient (juce::Colours::white.withAlpha (0.10f), w * 0.5f, floorY, juce::Colours::transparentWhite, w * 0.5f - 460.0f, floorY, true));
        g.fillRect (0.0f, floorY, w, 1.5f);
        g.setGradientFill (ColourGradient (accent.withAlpha (0.05f), w * 0.5f, floorY, accent.withAlpha (0.0f), w * 0.5f, floorY + 46.0f, false));
        g.fillRect (0.0f, floorY, w, 46.0f);
        g.setTiledImageFill (tex().grain, 0, 0, 0.22f); g.fillRect (0.0f, (float) topH, w, botY - (float) topH);

        // top bar
        g.setGradientFill (ColourGradient (Colour (0xff1c1f25), 0.0f, 0.0f, Colour (0xff121418), 0.0f, (float) topH, false));
        g.fillRect (0.0f, 0.0f, w, (float) topH);
        g.setColour (juce::Colours::black); g.fillRect (0.0f, (float) topH - 1.0f, w, 1.0f);
        g.setGradientFill (ColourGradient (juce::Colours::black.withAlpha (0.5f), 0.0f, (float) topH, juce::Colours::transparentBlack, 0.0f, (float) topH + 16.0f, false));
        g.fillRect (0.0f, (float) topH, w, 16.0f);
        g.setGradientFill (ColourGradient (accent.brighter (0.3f), 22.0f, 16.0f, accent.darker (0.1f), 22.0f, 42.0f, false));
        g.setFont (font (23.0f, true, 0.2f)); g.drawText ("APOLLO", 22, 13, 160, 28, juce::Justification::centredLeft);
        g.setColour (text.withAlpha (0.7f)); g.setFont (font (9.5f, true, 0.62f)); g.drawText ("TRINITY", 23, 40, 160, 14, juce::Justification::centredLeft);
        g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRect (176.0f, 16.0f, 1.0f, (float) topH - 32.0f); g.fillRect (620.0f, 16.0f, 1.0f, (float) topH - 32.0f);

        // bottom bar
        g.setGradientFill (ColourGradient (Colour (0xff1a1c22), 0.0f, botY, Colour (0xff101114), 0.0f, h, false));
        g.fillRect (0.0f, botY, w, (float) botH);
        g.setColour (juce::Colours::black); g.fillRect (0.0f, botY, w, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.05f)); g.fillRect (0.0f, botY + 1.0f, w, 1.0f);
        g.setColour (textDim); g.setFont (font (9.0f, true, 0.2f));
        g.drawText ("IN", 82, (int) botY + 10, 60, 12, juce::Justification::centredLeft);
        g.drawText ("OUT", 898, (int) botY + 10, 60, 12, juce::Justification::centredRight);
        g.drawText ("SOURCE", 406, (int) botY + 17, 54, 26, juce::Justification::centredRight);
        g.drawText ("QUALITY", 610, (int) botY + 17, 60, 26, juce::Justification::centredRight);
        g.setFont (font (9.0f, false, 0.06f));
        g.drawText (juce::CharPointer_UTF8 ("\xc2\xa9 Apollo Development LLC"), 0, (int) h - 13, (int) w, 11, juce::Justification::centred);
    }

    static juce::File presetDir()
    {
        auto d = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Apollo Trinity Presets");
        d.createDirectory(); return d;
    }
    ApolloAudioProcessor& proc;
    PedalBoard pre, post; AmpPage amp; CabPage cab; EqPage eq;
    std::array<juce::Component*, 5> pages {};
    juce::OwnedArray<juce::Button> tabs;
    juce::ComboBox presets, inChan, quality; juce::TextButton save, loadBtn, prev, next;
    std::unique_ptr<APVTS::ComboBoxAttachment> inChanAtt, qualityAtt;
    Knob inKnob, outKnob, gateKnob; juce::ToggleButton gateOn; std::unique_ptr<APVTS::ButtonAttachment> gateAttachment;
    std::unique_ptr<juce::FileChooser> chooser;
    Rectangle<int> inMeter, outMeter; juce::Point<float> gateLed;
    juce::Image backdrop;
    float mIn = 0.0f, mOut = 0.0f, gateOpen = 1.0f; int page = -1, lastCab = -1;
};

//==============================================================================
ApolloAudioProcessorEditor::ApolloAudioProcessorEditor (ApolloAudioProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&look);
    content = std::make_unique<Content> (p);
    addAndMakeVisible (*content);
    sendLookAndFeelChange();
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setResizeLimits (baseW * 3 / 4, baseH * 3 / 4, baseW * 2, baseH * 2);
    setSize (baseW, baseH);
    startTimerHz (30);
}

ApolloAudioProcessorEditor::~ApolloAudioProcessorEditor()
{
    stopTimer();
    content.reset();
    setLookAndFeel (nullptr);
}

void ApolloAudioProcessorEditor::resized()
{
    if (content == nullptr) return;
    const float scale = (float) getWidth() / (float) baseW;
    content->setTransform (juce::AffineTransform::scale (scale));
    content->setBounds (0, 0, baseW, baseH);
}

void ApolloAudioProcessorEditor::timerCallback() { if (content != nullptr) content->tick(); }
void ApolloAudioProcessorEditor::showPage (int index) { if (content != nullptr) content->showPage (juce::jlimit (0, 4, index), false); }
