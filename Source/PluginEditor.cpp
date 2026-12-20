#include "PluginEditor.h"
#include "BinaryData.h"
#include <complex>

using APVTS = juce::AudioProcessorValueTreeState;
using namespace ui;
namespace Colours = juce::Colours;
using juce::Colour; using juce::Graphics; using juce::Rectangle; using juce::Path; using juce::ColourGradient;
using PointF = juce::Point<float>;

//==============================================================================
// Typography
//==============================================================================
namespace
{
juce::Typeface::Ptr face (W w)
{
    static juce::Typeface::Ptr faces[5] {
        juce::Typeface::createSystemTypefaceFor (BinaryData::InterLight_ttf,    (size_t) BinaryData::InterLight_ttfSize),
        juce::Typeface::createSystemTypefaceFor (BinaryData::InterRegular_ttf,  (size_t) BinaryData::InterRegular_ttfSize),
        juce::Typeface::createSystemTypefaceFor (BinaryData::InterMedium_ttf,   (size_t) BinaryData::InterMedium_ttfSize),
        juce::Typeface::createSystemTypefaceFor (BinaryData::InterSemiBold_ttf, (size_t) BinaryData::InterSemiBold_ttfSize),
        juce::Typeface::createSystemTypefaceFor (BinaryData::InterBold_ttf,     (size_t) BinaryData::InterBold_ttfSize) };
    return faces[(int) w];
}
}

juce::Font ui::font (float height, W weight, float kerning)
{
    return juce::Font (juce::FontOptions (face (weight)).withHeight (height)).withExtraKerningFactor (kerning);
}

//==============================================================================
// Drawing helpers
//==============================================================================
namespace
{
struct Textures
{
    Textures()
    {
        juce::Random r (20261219);
        grain = juce::Image (juce::Image::ARGB, 192, 192, true);
        for (int y = 0; y < 192; ++y)
            for (int x = 0; x < 192; ++x)
            {
                const bool light = r.nextBool();
                grain.setPixelAt (x, y, (light ? Colours::white : Colours::black).withAlpha ((juce::uint8) r.nextInt (light ? 30 : 60)));
            }
        brushed = juce::Image (juce::Image::ARGB, 384, 96, true);
        for (int y = 0; y < 96; ++y)
        {
            const int base = r.nextInt (40); const bool light = r.nextBool();
            for (int x = 0; x < 384; ++x)
                brushed.setPixelAt (x, y, (light ? Colours::white : Colours::black).withAlpha ((juce::uint8) juce::jlimit (0, 255, base + r.nextInt (12))));
        }
    }
    juce::Image grain, brushed;
};
const Textures& tex() { static const Textures t; return t; }

void texture (Graphics& g, const juce::Image& img, Rectangle<float> r, float radius, float opacity)
{
    Graphics::ScopedSaveState ss (g);
    Path p; p.addRoundedRectangle (r, radius);
    g.reduceClipRegion (p);
    g.setTiledImageFill (img, (int) r.getX(), (int) r.getY(), opacity);
    g.fillRect (r);
}

void shadow (Graphics& g, Rectangle<float> r, float radius, int blur, int dy, float alpha)
{
    Path p; p.addRoundedRectangle (r, radius);
    juce::DropShadow (Colours::black.withAlpha (alpha), blur, { 0, dy }).drawForPath (g, p);
}

ColourGradient chrome (Rectangle<float> r)
{
    ColourGradient c (Colour (0xfff4f6f9), r.getX(), r.getY(), Colour (0xffbcc1ca), r.getX(), r.getBottom(), false);
    c.addColour (0.42, Colour (0xff9da3ad)); c.addColour (0.5, Colour (0xff50555e)); c.addColour (0.62, Colour (0xff8d939d));
    return c;
}

void screw (Graphics& g, float cx, float cy, float r)
{
    g.setGradientFill (ColourGradient (Colour (0xffd7dae0), cx, cy - r, Colour (0xff50545c), cx, cy + r, false));
    g.fillEllipse (cx - r, cy - r, r * 2, r * 2);
    g.setColour (Colours::black.withAlpha (0.6f));
    g.drawLine (cx - r * 0.55f, cy - r * 0.55f, cx + r * 0.55f, cy + r * 0.55f, 1.0f);
}

void glow (Graphics& g, PointF c, float r, Colour col, float alpha = 0.55f)
{
    g.setGradientFill (ColourGradient (col.withAlpha (alpha), c.x, c.y, col.withAlpha (0.0f), c.x + r, c.y, true));
    g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
}

void led (Graphics& g, PointF c, float r, Colour col, bool on)
{
    if (on) glow (g, c, r * 3.8f, col, 0.5f);
    g.setColour (Colours::black.withAlpha (0.7f));
    g.fillEllipse (c.x - r - 1.2f, c.y - r - 1.2f, (r + 1.2f) * 2, (r + 1.2f) * 2);
    if (on) g.setGradientFill (ColourGradient (Colours::white, c.x - r * 0.3f, c.y - r * 0.4f, col, c.x + r, c.y + r, true));
    else    g.setGradientFill (ColourGradient (col.withMultipliedBrightness (0.3f).withMultipliedSaturation (0.5f), c.x, c.y - r, Colour (0xff17181b), c.x, c.y + r, false));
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
bool isOn (APVTS& s, const juce::String& id) { return s.getRawParameterValue (id)->load() > 0.5f; }
void toggle (APVTS& s, const juce::String& id) { setParam (s, id, isOn (s, id) ? 0.0f : 1.0f); }

/** Dark stage: back wall with tinted ambient light, a soft top spotlight, a glossy floor and vignette. */
juce::Image renderScene (int w, int h, int floorY, Colour tint)
{
    juce::Image img (juce::Image::RGB, w, h, true);
    Graphics g (img);
    const float W_ = (float) w, H_ = (float) h, fy = (float) floorY, cx = W_ * 0.5f;
    g.setGradientFill (ColourGradient (Colour (0xff15171c), 0.0f, 0.0f, Colour (0xff0c0d10), 0.0f, fy, false));
    g.fillRect (0.0f, 0.0f, W_, fy);
    g.setGradientFill (ColourGradient (tint.withAlpha (0.20f), cx, fy - 170.0f, tint.withAlpha (0.0f), cx + 560.0f, fy - 170.0f, true));
    g.fillRect (0.0f, 0.0f, W_, fy);
    {   // spotlight cone
        Path cone; cone.startNewSubPath (cx - 140.0f, 0.0f); cone.lineTo (cx + 140.0f, 0.0f); cone.lineTo (cx + 470.0f, fy); cone.lineTo (cx - 470.0f, fy); cone.closeSubPath();
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.045f), cx, 0.0f, Colours::white.withAlpha (0.0f), cx, fy, false));
        g.fillPath (cone);
    }
    // floor
    g.setGradientFill (ColourGradient (Colour (0xff181a20), 0.0f, fy, Colour (0xff08090b), 0.0f, H_, false));
    g.fillRect (0.0f, fy, W_, H_ - fy);
    g.setGradientFill (ColourGradient (tint.withAlpha (0.10f), cx, fy, tint.withAlpha (0.0f), cx + 520.0f, fy, true));
    g.fillRect (0.0f, fy, W_, H_ - fy);
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.12f), cx, fy, Colours::white.withAlpha (0.0f), cx + 500.0f, fy, true));
    g.fillRect (0.0f, fy, W_, 1.0f);
    // vignette + grain
    g.setGradientFill (ColourGradient (Colours::transparentBlack, cx, H_ * 0.45f, Colours::black.withAlpha (0.6f), 0.0f, H_ * 0.45f - cx, true));
    g.fillRect (0.0f, 0.0f, W_, H_);
    g.setTiledImageFill (tex().grain, 0, 0, 0.16f);
    g.fillRect (0.0f, 0.0f, W_, H_);
    return img;
}

/** Page heading: overline, title, description. */
void caption (Graphics& g, int x, int y, const juce::String& over, const juce::String& title, const juce::String& desc)
{
    g.setColour (accent); g.setFont (font (10.0f, W::SemiBold, 0.22f));
    g.drawText (over.toUpperCase(), x, y, 400, 14, juce::Justification::centredLeft);
    g.setColour (text); g.setFont (font (30.0f, W::Medium, -0.01f));
    g.drawText (title, x - 1, y + 16, 500, 38, juce::Justification::centredLeft);
    g.setColour (textDim); g.setFont (font (12.5f, W::Regular));
    g.drawFittedText (desc, x, y + 56, 360, 34, juce::Justification::topLeft, 2, 1.0f);
}

/** Soft mirror image of the bottom of a component, drawn on the floor beneath it. */
class Reflection final : public juce::Component
{
public:
    Reflection() { setInterceptsMouseClicks (false, false); }
    void setSource (juce::Component* c, int stripHeight) { source = c; strip = stripHeight; }
    void refresh()
    {
        if (source == nullptr || source->getWidth() <= 0 || getParentComponent() == nullptr || ! getParentComponent()->isVisible()) return;
        const auto area = source->getLocalBounds().removeFromBottom (strip);
        auto snap = source->createComponentSnapshot (area, true, 0.5f).convertedToFormat (juce::Image::ARGB);
        juce::Image out (juce::Image::ARGB, snap.getWidth(), snap.getHeight(), true);
        {
            Graphics g (out);
            g.drawImageTransformed (snap, juce::AffineTransform::verticalFlip ((float) snap.getHeight()));
        }
        juce::Image::BitmapData bd (out, juce::Image::BitmapData::readWrite);
        for (int y = 0; y < out.getHeight(); ++y)
        {
            const float t = (float) y / (float) juce::jmax (1, out.getHeight() - 1);
            const float a = 0.30f * std::pow (1.0f - t, 2.2f);
            for (int x = 0; x < out.getWidth(); ++x)
                reinterpret_cast<juce::PixelARGB*> (bd.getPixelPointer (x, y))->multiplyAlpha (a);
        }
        image = out;
        repaint();
    }
    void paint (Graphics& g) override
    {
        if (! image.isValid()) return;
        g.setImageResamplingQuality (Graphics::mediumResamplingQuality);
        g.drawImage (image, getLocalBounds().toFloat().withHeight ((float) strip));
    }
private:
    juce::Component* source = nullptr; int strip = 100; juce::Image image;
};
} // namespace

//==============================================================================
// Look and feel
//==============================================================================
Look::Look()
{
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::arrowColourId, accent);
    setColour (juce::PopupMenu::backgroundColourId, Colour (0xff1a1d23));
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
    setColour (juce::PopupMenu::highlightedTextColourId, Colours::black);
    setColour (juce::PopupMenu::headerTextColourId, textDim);
    setColour (juce::TextButton::textColourOffId, text.withAlpha (0.85f));
    setColour (juce::TextButton::textColourOnId, Colours::black);
    setColour (juce::Label::textColourId, text);
    setColour (juce::BubbleComponent::backgroundColourId, Colour (0xff1f2229));
    setColour (juce::TooltipWindow::textColourId, text);
}

juce::Typeface::Ptr Look::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return face (f.isBold() ? W::SemiBold : W::Regular);
    return LookAndFeel_V4::getTypefaceForFont (f);
}

void Look::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    const auto area = Rectangle<int> (x, y, w, h).toFloat();
    const auto c = area.getCentre();
    const float R = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f;
    const float angle = a0 + pos * (a1 - a0);
    const juce::String style = s.getProperties().getWithDefault ("style", "pedal").toString();
    const Colour ink = s.findColour (juce::Slider::trackColourId);
    const bool amp = style.startsWith ("amp");

    float kr = R * 0.84f;
    if (amp)
    {
        kr = R * 0.70f;
        for (int i = 0; i <= 10; ++i)
        {
            const float a = a0 + (float) i / 10.0f * (a1 - a0);
            const bool major = (i % 5) == 0;
            const float r0 = R * 0.84f, r1 = R * (major ? 0.99f : 0.93f);
            g.setColour (ink.withAlpha (major ? 0.9f : 0.5f));
            g.drawLine (c.x + std::sin (a) * r0, c.y - std::cos (a) * r0, c.x + std::sin (a) * r1, c.y - std::cos (a) * r1, major ? 1.6f : 1.0f);
        }
    }
    else if (style == "ring")
    {
        kr = R * 0.68f;
        const float rr = R - 2.0f;
        Path track; track.addCentredArc (c.x, c.y, rr, rr, 0.0f, a0, a1, true);
        g.setColour (Colours::white.withAlpha (0.08f));
        g.strokePath (track, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const float from = bipolar ? a0 + (float) s.valueToProportionOfLength (0.0) * (a1 - a0) : a0;
        Path val; val.addCentredArc (c.x, c.y, rr, rr, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
        g.setColour (accent);
        g.strokePath (val, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const PointF tip (c.x + std::sin (angle) * rr, c.y - std::cos (angle) * rr);
        glow (g, tip, 7.0f, accent, 0.45f);
    }

    // contact shadow
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.55f), c.x, c.y + kr * 0.3f, Colours::transparentBlack, c.x, c.y + kr * 1.5f, true));
    g.fillEllipse (c.x - kr * 1.25f, c.y - kr * 0.9f, kr * 2.5f, kr * 2.5f);

    const Rectangle<float> kb (c.x - kr, c.y - kr, kr * 2, kr * 2);
    auto pointer = [&] (float inner, float outer, float width, Colour col)
    {
        Path ptr; ptr.addRoundedRectangle (-width * 0.5f, -kr * outer, width, kr * (outer - inner), width * 0.5f);
        g.setColour (col); g.fillPath (ptr, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
    };

    if (style == "amp1")            // cream pointer knob
    {
        g.setGradientFill (ColourGradient (Colour (0xff2c2d31), c.x, kb.getY(), Colour (0xff0d0d0f), c.x, kb.getBottom(), false));
        g.fillEllipse (kb.reduced (kr * 0.12f));
        Path head;
        head.startNewSubPath (-kr * 0.34f, kr * 0.62f); head.lineTo (kr * 0.34f, kr * 0.62f);
        head.lineTo (kr * 0.16f, -kr * 0.98f); head.lineTo (-kr * 0.16f, -kr * 0.98f); head.closeSubPath();
        head = head.createPathWithRoundedCorners (kr * 0.14f);
        const auto t = juce::AffineTransform::rotation (angle).translated (c.x, c.y);
        g.setColour (Colours::black.withAlpha (0.45f)); g.fillPath (head, t.translated (0.0f, 2.5f));
        g.setGradientFill (ColourGradient (Colour (0xfffbf3da), c.x - kr, c.y - kr, Colour (0xffc9bb93), c.x + kr, c.y + kr, false));
        g.fillPath (head, t);
        pointer (0.55f, 0.92f, 2.2f, Colour (0xff2a2418));
        return;
    }

    if (style == "amp0")       g.setGradientFill (chrome (kb));
    else if (style == "amp2")  g.setGradientFill (ColourGradient (Colour (0xff3a3b40), c.x, kb.getY(), Colour (0xff0a0a0b), c.x, kb.getBottom(), false));
    else if (style == "ring")  g.setGradientFill (ColourGradient (Colour (0xff4a4f59), c.x, kb.getY(), Colour (0xff1b1d22), c.x, kb.getBottom(), false));
    else                       g.setGradientFill (ColourGradient (Colour (0xff3a3e46), c.x, kb.getY(), Colour (0xff0e0f12), c.x, kb.getBottom(), false));
    g.fillEllipse (kb);
    g.setColour (Colours::black.withAlpha (0.8f)); g.drawEllipse (kb, 1.0f);

    if (style == "pedal")      // knurled skirt
    {
        for (int i = 0; i < 28; ++i)
        {
            const float a = (float) i * juce::MathConstants<float>::twoPi / 28.0f;
            g.setColour (Colours::white.withAlpha (i % 2 ? 0.05f : 0.10f));
            g.drawLine (c.x + std::sin (a) * kr * 0.82f, c.y - std::cos (a) * kr * 0.82f, c.x + std::sin (a) * kr * 0.98f, c.y - std::cos (a) * kr * 0.98f, 1.0f);
        }
    }

    const auto cap = kb.reduced (kr * (style == "amp2" ? 0.24f : (style == "pedal" ? 0.2f : 0.13f)));
    if (style == "amp2")
    {
        ColourGradient gold (Colour (0xfff6dc8e), c.x, cap.getY(), Colour (0xff8a6a1c), c.x, cap.getBottom(), false);
        gold.addColour (0.5, Colour (0xffd0a640));
        g.setGradientFill (gold); g.fillEllipse (cap);
        g.setColour (Colours::black.withAlpha (0.45f)); g.drawEllipse (cap, 0.8f);
        pointer (0.12f, 0.98f, 2.6f, Colour (0xff17120a));
    }
    else
    {
        g.setGradientFill (ColourGradient (Colour (0xff383c45), c.x, cap.getY(), Colour (0xff121316), c.x, cap.getBottom(), false));
        g.fillEllipse (cap);
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.18f), c.x, cap.getY(), Colours::transparentWhite, c.x, cap.getCentreY(), false));
        g.fillEllipse (cap.reduced (1.0f));
        pointer (style == "ring" ? 0.25f : 0.3f, 0.86f, juce::jmax (2.0f, kr * 0.11f), style == "ring" ? accent.brighter (0.3f) : Colours::white);
    }
}

void Look::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider&)
{
    const float cx = (float) x + (float) w * 0.5f, top = (float) y, hh = (float) h, mid = top + hh * 0.5f;
    g.setColour (Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (cx - 2.0f, top, 4.0f, hh, 2.0f);
    g.setColour (Colours::white.withAlpha (0.05f)); g.drawRoundedRectangle (cx - 2.0f, top, 4.0f, hh, 2.0f, 1.0f);
    if (std::abs (pos - mid) > 1.0f)
    {
        g.setColour (accent.withAlpha (0.22f)); g.fillRoundedRectangle (cx - 4.0f, juce::jmin (pos, mid), 8.0f, std::abs (pos - mid), 4.0f);
        g.setColour (accent); g.fillRoundedRectangle (cx - 1.5f, juce::jmin (pos, mid), 3.0f, std::abs (pos - mid), 1.5f);
    }
    const Rectangle<float> cap (cx - 15.0f, pos - 9.0f, 30.0f, 18.0f);
    shadow (g, cap, 5.0f, 8, 3, 0.7f);
    g.setGradientFill (ColourGradient (Colour (0xffe4e7ec), cx, cap.getY(), Colour (0xff8e949e), cx, cap.getBottom(), false));
    g.fillRoundedRectangle (cap, 5.0f);
    g.setColour (Colours::black.withAlpha (0.55f)); g.drawRoundedRectangle (cap, 5.0f, 0.8f);
    g.setColour (Colour (0xff23252b)); g.fillRoundedRectangle (cap.getX() + 6.0f, pos - 1.0f, cap.getWidth() - 12.0f, 2.0f, 1.0f);
}

void Look::drawToggleButton (Graphics& g, juce::ToggleButton& b, bool highlighted, bool down)
{
    const auto r = b.getLocalBounds().toFloat();
    const bool on = b.getToggleState();
    const Colour col = b.findColour (juce::ToggleButton::tickColourId);
    const juce::String style = b.getProperties().getWithDefault ("style", "switch").toString();
    const auto c = r.getCentre();

    if (style == "foot")
    {
        const float R = juce::jmin (r.getWidth(), r.getHeight()) * 0.36f;
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.55f), c.x, c.y + 3.0f, Colours::transparentBlack, c.x, c.y + R * 1.5f, true));
        g.fillEllipse (c.x - R * 1.3f, c.y - R, R * 2.6f, R * 2.6f);
        Path nut; nut.addPolygon (c, 6, R, juce::MathConstants<float>::pi / 6.0f);
        nut = nut.createPathWithRoundedCorners (3.0f);
        g.setGradientFill (ColourGradient (Colour (0xffd9dce2), c.x, c.y - R, Colour (0xff595e67), c.x, c.y + R, false));
        g.fillPath (nut);
        g.setColour (Colours::black.withAlpha (0.55f)); g.strokePath (nut, juce::PathStrokeType (0.9f));
        const float dr = R * 0.66f, off = down ? 1.5f : 0.0f;
        const Rectangle<float> dome (c.x - dr, c.y - dr + off, dr * 2, dr * 2);
        g.setColour (Colours::black.withAlpha (0.5f)); g.fillEllipse (dome.translated (0.0f, 2.0f - off));
        g.setGradientFill (chrome (dome)); g.fillEllipse (dome);
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (highlighted ? 0.75f : 0.5f), c.x - dr * 0.3f, dome.getY() + dr * 0.3f, Colours::transparentWhite, c.x + dr * 0.4f, c.y + dr * 0.3f, true));
        g.fillEllipse (dome.reduced (2.0f));
        g.setColour (Colours::black.withAlpha (0.55f)); g.drawEllipse (dome, 0.9f);
        return;
    }
    if (style == "jewel")
    {
        const float R = juce::jmin (r.getWidth(), r.getHeight()) * 0.22f;
        if (on) glow (g, c, R * 2.6f, col, 0.6f);
        const Rectangle<float> bezel (c.x - R, c.y - R, R * 2, R * 2);
        g.setGradientFill (chrome (bezel)); g.fillEllipse (bezel);
        g.setColour (Colours::black.withAlpha (0.7f)); g.drawEllipse (bezel, 1.0f);
        const auto lens = bezel.reduced (R * 0.24f);
        if (on) g.setGradientFill (ColourGradient (Colours::white, c.x - R * 0.2f, c.y - R * 0.25f, col, c.x + R * 0.7f, c.y + R * 0.7f, true));
        else    g.setGradientFill (ColourGradient (col.withMultipliedBrightness (0.4f), c.x, lens.getY(), col.withMultipliedBrightness (0.12f), c.x, lens.getBottom(), false));
        g.fillEllipse (lens);
        g.setColour (Colours::white.withAlpha (on ? 0.45f : 0.15f));
        for (int i = 0; i < 6; ++i)
        {
            const float a = (float) i * juce::MathConstants<float>::pi / 3.0f;
            g.drawLine (c.x, c.y, c.x + std::cos (a) * lens.getWidth() * 0.5f, c.y + std::sin (a) * lens.getWidth() * 0.5f, 0.6f);
        }
        return;
    }
    // modern switch: track + knob, optional label to the right
    const Rectangle<float> tr (r.getX() + 1.0f, c.y - 9.0f, 34.0f, 18.0f);
    g.setColour (on ? col : Colours::white.withAlpha (highlighted ? 0.14f : 0.10f));
    g.fillRoundedRectangle (tr, 9.0f);
    const float kx = on ? tr.getRight() - 16.0f : tr.getX() + 2.0f;
    shadow (g, { kx, tr.getY() + 2.0f, 14.0f, 14.0f }, 7.0f, 4, 1, 0.5f);
    g.setColour (on ? Colours::white : Colour (0xffc9cdd4)); g.fillEllipse (kx, tr.getY() + 2.0f, 14.0f, 14.0f);
    if (b.getButtonText().isNotEmpty())
    {
        g.setColour (b.findColour (juce::ToggleButton::textColourId).withAlpha (on ? 1.0f : 0.65f));
        g.setFont (font (10.5f, W::SemiBold, 0.12f));
        g.drawText (b.getButtonText(), r.withTrimmedLeft (44.0f), juce::Justification::centredLeft);
    }
}

void Look::drawButtonBackground (Graphics& g, juce::Button& b, const Colour&, bool highlighted, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const float rad = r.getHeight() * 0.5f;
    if (b.getToggleState())
    {
        g.setGradientFill (ColourGradient (accent.brighter (0.2f), 0.0f, r.getY(), accent.darker (0.1f), 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, rad);
        return;
    }
    g.setColour (Colours::white.withAlpha (down ? 0.14f : (highlighted ? 0.10f : 0.055f)));
    g.fillRoundedRectangle (r, rad);
    g.setColour (Colours::white.withAlpha (highlighted ? 0.16f : 0.08f)); g.drawRoundedRectangle (r, rad, 1.0f);
}

void Look::drawButtonText (Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont (font (10.5f, W::SemiBold, 0.14f));
    g.setColour (b.getToggleState() ? Colours::black : text.withAlpha (b.isEnabled() ? 0.9f : 0.4f));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
}

void Look::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto r = Rectangle<int> (0, 0, w, h).toFloat().reduced (0.5f);
    g.setColour (Colours::white.withAlpha (box.isMouseOver (true) ? 0.09f : 0.055f)); g.fillRoundedRectangle (r, 8.0f);
    g.setColour (Colours::white.withAlpha (0.08f)); g.drawRoundedRectangle (r, 8.0f, 1.0f);
    Path a; const float ax = (float) w - 15.0f, ay = (float) h * 0.5f;
    a.startNewSubPath (ax - 3.5f, ay - 1.8f); a.lineTo (ax, ay + 2.0f); a.lineTo (ax + 3.5f, ay - 1.8f);
    g.setColour (textDim); g.strokePath (a, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void Look::positionComboBoxText (juce::ComboBox& box, juce::Label& l)
{
    l.setBounds (10, 0, box.getWidth() - 34, box.getHeight());
    l.setFont (getComboBoxFont (box));
}

void Look::drawPopupMenuBackground (Graphics& g, int w, int h)
{
    g.fillAll (Colour (0xff1a1d23));
    g.setColour (Colours::white.withAlpha (0.08f)); g.drawRect (0, 0, w, h);
}

void Look::drawCallOutBoxBackground (juce::CallOutBox&, Graphics& g, const Path& path, juce::Image&)
{
    juce::DropShadow (Colours::black.withAlpha (0.6f), 24, { 0, 8 }).drawForPath (g, path);
    g.setColour (Colour (0xfa1b1e24)); g.fillPath (path);
    g.setColour (Colours::white.withAlpha (0.10f)); g.strokePath (path, juce::PathStrokeType (1.0f));
}

void Look::drawBubble (Graphics& g, juce::BubbleComponent&, const PointF&, const Rectangle<float>& body)
{
    g.setColour (Colour (0xff23262e)); g.fillRoundedRectangle (body, 6.0f);
    g.setColour (accent.withAlpha (0.5f)); g.drawRoundedRectangle (body, 6.0f, 1.0f);
}

//==============================================================================
Knob::Knob (APVTS& s, const juce::String& id, const juce::String& cap, const juce::String& style) : caption (cap.toUpperCase())
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setMouseDragSensitivity (220);
    slider.setVelocityBasedMode (false);
    slider.addMouseListener (this, false);
    slider.onValueChange = [this] { refresh(); };
    slider.onDragEnd = [this] { refresh(); };
    addAndMakeVisible (slider);
    label.setJustificationType (juce::Justification::centred);
    label.setInterceptsMouseClicks (false, false);
    label.setMinimumHorizontalScale (0.7f);
    addAndMakeVisible (label);
    label.setVisible (caption.isNotEmpty());
    if (caption.isEmpty()) slider.setPopupDisplayEnabled (true, true, nullptr);
    setStyle (style, text.withAlpha (0.9f));
    attach (s, id);
}
void Knob::setStyle (const juce::String& style, Colour ink)
{
    slider.getProperties().set ("style", style);
    slider.setColour (juce::Slider::trackColourId, ink);
    label.setColour (juce::Label::textColourId, ink);
    label.setFont (font (style.startsWith ("amp") ? 10.5f : 9.5f, W::SemiBold, 0.12f));
    repaint();
}
void Knob::attach (APVTS& s, const juce::String& id)
{
    attachment.reset();
    attachment = std::make_unique<APVTS::SliderAttachment> (s, id, slider);
    if (auto* prm = s.getParameter (id))
        slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    refresh();
}
void Knob::refresh()
{
    if (caption.isEmpty()) return;
    const bool live = hover || slider.isMouseButtonDown();
    label.setText (live ? slider.getTextFromValue (slider.getValue()) : caption, juce::dontSendNotification);
}
void Knob::resized()
{
    auto r = getLocalBounds();
    if (caption.isNotEmpty()) label.setBounds (r.removeFromBottom (16));
    slider.setBounds (r);
}

//==============================================================================
// Pedals
//==============================================================================
namespace
{
class Pedal : public juce::Component
{
public:
    Pedal (APVTS& s, const juce::String& name, const juce::String& sub, const juce::String& model, const char* onParam, Colour col,
           std::vector<std::pair<juce::String, juce::String>> ks, int knobsPerRow, int motifId)
        : title (name.toUpperCase()), subtitle (sub.toUpperCase()), modelNo (model), colour (col), perRow (knobsPerRow), motif (motifId)
    {
        light = col.getPerceivedBrightness() > 0.62f;
        ink = light ? Colour (0xff16171a) : Colours::white;
        for (auto& k : ks)
        {
            auto* kn = knobs.add (new Knob (s, k.first, k.second, "pedal"));
            kn->setStyle ("pedal", ink.withAlpha (0.88f));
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
        // contact shadow
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.8f), b.getCentreX(), b.getBottom(), Colours::transparentBlack, b.getCentreX() + b.getWidth() * 0.6f, b.getBottom(), true));
        g.fillEllipse (b.getX() - 10.0f, b.getBottom() - 8.0f, b.getWidth() + 20.0f, 16.0f);
        shadow (g, b, 14.0f, 18, 8, 0.55f);
        // jacks
        for (float jx : { b.getX() - 6.0f, b.getRight() - 3.0f })
        {
            const Rectangle<float> j (jx, b.getY() + 64.0f, 9.0f, 24.0f);
            g.setGradientFill (chrome (j)); g.fillRoundedRectangle (j, 2.0f);
        }
        // enclosure: satin paint, top light, bevel
        ColourGradient paintJob (colour.brighter (0.28f), b.getX(), b.getY(), colour.darker (0.45f), b.getRight(), b.getBottom(), false);
        paintJob.addColour (0.45, colour);
        g.setGradientFill (paintJob); g.fillRoundedRectangle (b, 14.0f);
        texture (g, tex().grain, b, 14.0f, 0.28f);
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.22f), b.getCentreX(), b.getY() - 30.0f, Colours::transparentWhite, b.getCentreX(), b.getY() + 150.0f, false));
        g.fillRoundedRectangle (b, 14.0f);
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.55f), 0.0f, b.getY(), Colours::black.withAlpha (0.55f), 0.0f, b.getBottom(), false));
        g.drawRoundedRectangle (b.reduced (0.7f), 14.0f, 1.3f);
        // silkscreen frame
        g.setColour (ink.withAlpha (light ? 0.18f : 0.16f));
        g.drawRoundedRectangle (b.reduced (9.0f), 8.0f, 0.8f);

        // motif in the open area
        if (! motifArea.isEmpty()) drawMotif (g, motifArea.toFloat());

        // name block
        g.setColour (ink.withAlpha (0.96f)); g.setFont (font (title.length() > 7 ? 21.0f : 24.0f, W::Bold, 0.14f));
        g.drawText (title, nameArea.withHeight (28), juce::Justification::centred);
        const auto subR = nameArea.withTrimmedTop (30).withHeight (14);
        g.setColour (ink.withAlpha (0.6f)); g.setFont (font (8.5f, W::SemiBold, 0.34f));
        g.drawText (subtitle, subR, juce::Justification::centred);
        const float sw = juce::GlyphArrangement::getStringWidth (font (8.5f, W::SemiBold, 0.34f), subtitle);
        g.setColour (ink.withAlpha (0.25f));
        g.fillRect ((float) subR.getCentreX() - sw * 0.5f - 22.0f, (float) subR.getCentreY(), 14.0f, 0.8f);
        g.fillRect ((float) subR.getCentreX() + sw * 0.5f + 8.0f, (float) subR.getCentreY(), 14.0f, 0.8f);

        led (g, ledPos, 4.2f, Colour (0xffff4a3c), on);
        g.setColour (ink.withAlpha (0.4f)); g.setFont (font (7.5f, W::SemiBold, 0.2f));
        g.drawText (modelNo, Rectangle<float> (b.getRight() - 64.0f, b.getBottom() - 24.0f, 50.0f, 12.0f), juce::Justification::centredRight);
        g.drawText ("APOLLO", Rectangle<float> (b.getX() + 14.0f, b.getBottom() - 24.0f, 60.0f, 12.0f), juce::Justification::centredLeft);
        if (! on) { g.setColour (Colours::black.withAlpha (0.2f)); g.fillRoundedRectangle (b, 14.0f); }
    }

    void resized() override
    {
        body = getLocalBounds().reduced (8, 0).withTrimmedTop (2).withTrimmedBottom (10);
        auto r = body.reduced (14, 0);
        r.removeFromTop (22);
        const int rows = (knobs.size() + perRow - 1) / perRow;
        const int rowH = rows > 1 ? 74 : 84;
        auto kr = r.removeFromTop (rows * rowH);
        int i = 0;
        for (int row = 0; row < rows; ++row)
        {
            auto rr = kr.removeFromTop (rowH);
            const int inRow = juce::jmin (perRow, knobs.size() - i);
            const int cw = juce::jmin (rows > 1 ? 64 : 70, rr.getWidth() / inRow);
            rr = rr.withSizeKeepingCentre (cw * inRow, rr.getHeight());
            for (int k = 0; k < inRow; ++k, ++i) knobs[i]->setBounds (rr.removeFromLeft (cw).reduced (2, 1));
        }
        auto bottom = body.reduced (14, 0);
        bottom.removeFromBottom (26);
        foot.setBounds (bottom.removeFromBottom (70).withSizeKeepingCentre (84, 84));
        bottom.removeFromBottom (4);
        ledPos = { (float) body.getCentreX(), (float) bottom.removeFromBottom (12).getCentreY() };
        bottom.removeFromBottom (14);
        nameArea = bottom.removeFromBottom (46);
        extraArea = Rectangle<int> (r.getX(), r.getY(), r.getWidth(), nameArea.getY() - r.getY()).reduced (0, 4);
        motifArea = extraArea.getHeight() > 70 ? extraArea.reduced (18, 6) : Rectangle<int>();
    }
    Rectangle<int> extraArea;

protected:
    void drawMotif (Graphics& g, Rectangle<float> a)
    {
        const auto c = a.getCentre();
        g.setColour (ink.withAlpha (light ? 0.16f : 0.13f));
        const juce::PathStrokeType st (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        switch (motif)
        {
            case 1:   // waveforms
                for (int k = 0; k < 3; ++k)
                {
                    Path p; const float amp = a.getHeight() * (0.32f - 0.08f * (float) k);
                    for (float t = 0.0f; t <= 1.0001f; t += 0.02f)
                    {
                        const float xx = a.getX() + t * a.getWidth(), yy = c.y - std::sin (t * 12.566f + (float) k) * amp * std::sin (t * 3.1416f);
                        if (t == 0.0f) p.startNewSubPath (xx, yy); else p.lineTo (xx, yy);
                    }
                    g.strokePath (p, st);
                }
                break;
            case 2:   // sunburst
                for (int k = 0; k < 24; ++k)
                {
                    const float ang = (float) k * juce::MathConstants<float>::twoPi / 24.0f;
                    const float r0 = 14.0f, r1 = juce::jmin (a.getWidth(), a.getHeight()) * (k % 2 ? 0.36f : 0.48f);
                    g.drawLine (c.x + std::cos (ang) * r0, c.y + std::sin (ang) * r0, c.x + std::cos (ang) * r1, c.y + std::sin (ang) * r1, 1.1f);
                }
                g.drawEllipse (c.x - 9.0f, c.y - 9.0f, 18.0f, 18.0f, 1.2f);
                break;
            case 3:   // phase-shifted sines
                for (int k = 0; k < 2; ++k)
                {
                    Path p;
                    for (float t = 0.0f; t <= 1.0001f; t += 0.02f)
                    {
                        const float xx = a.getX() + t * a.getWidth(), yy = c.y + std::sin (t * 9.42f + (float) k * 1.6f) * a.getHeight() * 0.3f;
                        if (t == 0.0f) p.startNewSubPath (xx, yy); else p.lineTo (xx, yy);
                    }
                    g.strokePath (p, st);
                }
                break;
            case 4:   // arches
                for (int k = 1; k <= 5; ++k)
                {
                    const float rw = a.getWidth() * 0.09f * (float) k, rh = a.getHeight() * 0.17f * (float) k;
                    Path p; p.addCentredArc (c.x, a.getBottom(), rw, rh, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
                    g.strokePath (p, st);
                }
                break;
            default: break;
        }
    }

    juce::String title, subtitle, modelNo; Colour colour, ink; int perRow, motif; bool light = false;
    juce::OwnedArray<Knob> knobs; juce::ToggleButton foot; std::unique_ptr<APVTS::ButtonAttachment> footAttachment;
    Rectangle<int> body, nameArea, motifArea; PointF ledPos;
};

class DelayPedal final : public Pedal
{
public:
    explicit DelayPedal (APVTS& s)
        : Pedal (s, "Echo", "Stereo Delay", "AP-06", "dly_on", Colour (0xff17708f),
                 { { "dly_time", "Time" }, { "dly_fb", "Repeats" }, { "dly_mix", "Mix" }, { "dly_tone", "Tone" } }, 2, 0), state (s)
    {
        ping.setButtonText ("PING PONG");
        ping.setColour (juce::ToggleButton::tickColourId, Colour (0xff7fe0ff)); ping.setColour (juce::ToggleButton::textColourId, Colours::white);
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
        auto r = extraArea.withSizeKeepingCentre (juce::jmin (extraArea.getWidth(), 180), 24);
        ping.setBounds (r.removeFromLeft (124)); tap.setBounds (r.withTrimmedLeft (6));
    }
private:
    APVTS& state; juce::ToggleButton ping; std::unique_ptr<APVTS::ButtonAttachment> pingAttachment; juce::TextButton tap; double lastTap = 0.0;
};

struct PedalBoard final : public juce::Component
{
    juce::OwnedArray<Pedal> items; int pedalW = 222, gap = 20;
    void add (Pedal* p) { addAndMakeVisible (items.add (p)); }
    void resized() override
    {
        const int total = items.size() * pedalW + (items.size() - 1) * gap;
        int x = (getWidth() - total) / 2;
        for (auto* p : items) { p->setBounds (x, 0, pedalW, getHeight()); x += pedalW + gap; }
    }
};

/** A page of pedals on the stage floor. */
class PedalPage final : public juce::Component
{
public:
    PedalPage (juce::String o, juce::String t, juce::String d, Colour tintColour) : over (o), title (t), desc (d), tint (tintColour)
    {
        addAndMakeVisible (board); addAndMakeVisible (refl);
        refl.setSource (&board, 120);
    }
    void paint (Graphics& g) override
    {
        if (! scene.isValid() || scene.getWidth() != getWidth()) scene = renderScene (getWidth(), getHeight(), board.getBottom() - 10, tint);
        g.drawImageAt (scene, 0, 0);
        caption (g, 40, 26, over, title, desc);
    }
    void resized() override
    {
        board.setBounds (0, 120, getWidth(), 386);
        refl.setBounds (0, board.getBottom() - 10, getWidth(), 120);
        scene = {};
    }
    PedalBoard board; Reflection refl;
private:
    juce::String over, title, desc; Colour tint; juce::Image scene;
};

//==============================================================================
// Amp
//==============================================================================
struct AmpSkin { const char* name; const char* badge; const char* tag; const char* desc; Colour tolex, plateInk, lamp, tint; const char* knob; };
const AmpSkin skins[3] {
    { "Recto", "RECTO", "DUAL STAGE HIGH GAIN", "American high gain. Four cascaded triode stages into a 6L6 power section with no negative feedback.",
      Colour (0xff0e0e10), Colour (0xffe4e6ea), Colour (0xffff3b30), Colour (0xffff4a3c), "amp0" },
    { "Blues", "BLUES", "ALL-TUBE 1x12 COMBO", "Small-box American combo. Glassy cleans that break up as you dig in, with EL84 sag.",
      Colour (0xffb9a274), Colour (0xff17181b), Colour (0xffff5a36), Colour (0xffffb35a), "amp1" },
    { "Brit 800", "BRIT 800", "MASTER VOLUME LEAD", "British master-volume lead. A cold-clipped preamp into EL34s, tight and forward.",
      Colour (0xff0f0f11), Colour (0xff1c1508), Colour (0xffff3b30), Colour (0xffe8b04a), "amp2" } };
const char* const ampPrefix[3] { "rect", "blues", "brit" };

class AmpUnit final : public juce::Component
{
public:
    explicit AmpUnit (APVTS& s) : state (s)
    {
        static const char* const caps[6] { "Gain", "Bass", "Mid", "Treble", "Presence", "Master" };
        for (int k = 0; k < 6; ++k) addAndMakeVisible (knobs.add (new Knob (s, juce::String ("rect_") + suffix[k], caps[k], "amp0")));
        power.getProperties().set ("style", "jewel");
        power.onStateChange = [this] { repaint(); };
        addAndMakeVisible (power);
        powerAttachment = std::make_unique<APVTS::ButtonAttachment> (s, "amp_on", power);
    }
    void setAmp (int a)
    {
        amp = juce::jlimit (0, 2, a);
        for (int k = 0; k < 6; ++k)
        {
            knobs[k]->attach (state, juce::String (ampPrefix[amp]) + "_" + suffix[k]);
            knobs[k]->setStyle (skins[amp].knob, skins[amp].plateInk);
        }
        power.setColour (juce::ToggleButton::tickColourId, skins[amp].lamp);
        repaint();
    }

    void paint (Graphics& g) override
    {
        const auto& sk = skins[amp];
        const auto b = getLocalBounds().toFloat();
        // shell
        g.setGradientFill (ColourGradient (sk.tolex.brighter (amp == 1 ? 0.12f : 0.22f), 0.0f, 0.0f, sk.tolex.darker (0.45f), 0.0f, b.getBottom(), false));
        g.fillRoundedRectangle (b, 18.0f);
        texture (g, tex().grain, b, 18.0f, amp == 1 ? 0.55f : 0.9f);
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.24f), 0.0f, 0.0f, Colours::transparentWhite, 0.0f, 18.0f, false));
        g.fillRoundedRectangle (b.withHeight (30.0f), 18.0f);
        g.setColour (Colours::black.withAlpha (0.85f)); g.drawRoundedRectangle (b.reduced (0.5f), 18.0f, 1.2f);
        for (int cx = 0; cx < 2; ++cx)
            for (int cy = 0; cy < 2; ++cy)
            {
                Graphics::ScopedSaveState ss (g);
                Path clip; clip.addRoundedRectangle (b, 18.0f); g.reduceClipRegion (clip);
                const PointF corner (cx ? b.getRight() : 0.0f, cy ? b.getBottom() : 0.0f);
                const Rectangle<float> cr (corner.x - 30.0f, corner.y - 30.0f, 60.0f, 60.0f);
                g.setGradientFill (ColourGradient (Colour (0xff3d3f46), cr.getX(), cr.getY(), Colour (0xff101113), cr.getRight(), cr.getBottom(), false));
                g.fillEllipse (cr);
                g.setColour (Colours::white.withAlpha (0.12f)); g.drawEllipse (cr, 1.0f);
                screw (g, corner.x + (cx ? -12.0f : 12.0f), corner.y + (cy ? -12.0f : 12.0f), 3.0f);
            }

        // front
        const auto f = front.toFloat();
        if (amp == 2) { g.setColour (Colour (0xfff1efe6)); g.fillRoundedRectangle (f.expanded (5.0f), 9.0f);
                        g.setColour (Colour (0xffc9a344)); g.fillRoundedRectangle (f.expanded (2.0f), 7.0f); }
        const Colour base = amp == 0 ? Colour (0xff6c7078) : (amp == 1 ? Colour (0xff6b3b30) : Colour (0xff17171a));
        g.setGradientFill (ColourGradient (base.brighter (0.25f), f.getX(), f.getY(), base.darker (0.5f), f.getRight(), f.getBottom(), false));
        g.fillRoundedRectangle (f, 6.0f);
        {
            Graphics::ScopedSaveState ss (g);
            Path clip; clip.addRoundedRectangle (f, 6.0f); g.reduceClipRegion (clip);
            if (amp == 0)
            {
                for (int row = 0; (float) row * 13.0f < f.getHeight() + 13.0f; ++row)
                    for (int col = -1; (float) col * 26.0f < f.getWidth() + 26.0f; ++col)
                    {
                        const float px = f.getX() + (float) col * 26.0f + ((row & 1) ? 13.0f : 0.0f), py = f.getY() + (float) row * 13.0f;
                        const auto t = juce::AffineTransform::rotation (((row + col) & 1) ? 0.785f : -0.785f).translated (px, py);
                        Path bar; bar.addRoundedRectangle (-7.0f, -1.6f, 14.0f, 3.2f, 1.6f);
                        g.setColour (Colours::black.withAlpha (0.35f)); g.fillPath (bar, t.translated (0.6f, 1.2f));
                        g.setColour (Colours::white.withAlpha (0.4f)); g.fillPath (bar, t);
                    }
                g.setTiledImageFill (tex().brushed, 0, 0, 0.35f); g.fillRect (f);
            }
            else
            {
                const float step = amp == 1 ? 5.0f : 4.0f;
                g.setColour (Colours::black.withAlpha (amp == 1 ? 0.28f : 0.5f));
                for (float yy = f.getY(); yy < f.getBottom(); yy += step) g.fillRect (f.getX(), yy, f.getWidth(), 1.2f);
                g.setColour ((amp == 1 ? Colour (0xfff0d8a8) : Colours::white).withAlpha (amp == 1 ? 0.16f : 0.07f));
                for (float xx = f.getX(); xx < f.getRight(); xx += step) g.fillRect (xx, f.getY(), 1.2f, f.getHeight());
                if (amp == 1) { g.setColour (Colour (0xffe9cf9a).withAlpha (0.2f)); for (float yy = f.getY() + 14.0f; yy < f.getBottom(); yy += 28.0f) g.fillRect (f.getX(), yy, f.getWidth(), 2.0f); }
                g.setTiledImageFill (tex().grain, 0, 0, 0.6f); g.fillRect (f);
            }
            g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.14f), f.getCentreX(), f.getY() - 40.0f, Colours::black.withAlpha (0.45f), f.getX(), f.getBottom() + 40.0f, true));
            g.fillRect (f);
            g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.7f), 0.0f, f.getY(), Colours::transparentBlack, 0.0f, f.getY() + 20.0f, false));
            g.fillRect (f.withHeight (20.0f));
        }
        g.setColour (Colours::black.withAlpha (0.8f)); g.drawRoundedRectangle (f, 6.0f, 1.2f);

        // badge
        if (amp == 0)
        {
            const auto bd = f.withSizeKeepingCentre (290.0f, 62.0f);
            shadow (g, bd, 4.0f, 10, 4, 0.7f);
            g.setGradientFill (chrome (bd)); g.fillRoundedRectangle (bd, 4.0f);
            g.setColour (Colour (0xff0c0c0e)); g.fillRoundedRectangle (bd.reduced (4.0f), 2.0f);
            g.setColour (Colour (0xffeceef2)); g.setFont (font (30.0f, W::Bold, 0.24f));
            g.drawText (sk.badge, bd.withTrimmedBottom (14.0f), juce::Justification::centred);
            g.setColour (Colour (0xffff3b30)); g.setFont (font (8.0f, W::SemiBold, 0.4f));
            g.drawText (sk.tag, bd.withTrimmedTop (40.0f).withTrimmedBottom (6.0f), juce::Justification::centred);
            screw (g, bd.getX() + 10.0f, bd.getCentreY(), 2.6f); screw (g, bd.getRight() - 10.0f, bd.getCentreY(), 2.6f);
        }
        else
        {
            const bool blues = amp == 1;
            const auto bd = blues ? f.withSizeKeepingCentre (320.0f, 70.0f) : Rectangle<float> (f.getX() + 36.0f, f.getCentreY() - 34.0f, 360.0f, 68.0f);
            const auto just = blues ? juce::Justification::centred : juce::Justification::centredLeft;
            g.setFont (font (blues ? 48.0f : 46.0f, blues ? W::Bold : W::SemiBold, blues ? 0.02f : 0.12f));
            g.setColour (Colours::black.withAlpha (0.6f)); g.drawText (sk.badge, bd.translated (0.0f, 3.0f), just);
            g.setGradientFill (blues ? chrome (bd.reduced (0.0f, 12.0f)) : ColourGradient (Colours::white, 0.0f, bd.getY(), Colour (0xffd9d6cc), 0.0f, bd.getBottom(), false));
            g.drawText (sk.badge, bd, just);
            g.setColour ((blues ? Colour (0xfff0d8a8) : Colour (0xffc9a344)).withAlpha (0.9f)); g.setFont (font (8.5f, W::SemiBold, 0.4f));
            g.drawText (sk.tag, bd.translated (blues ? 0.0f : 3.0f, 40.0f), just);
        }

        // control plate
        const auto p = plate.toFloat();
        shadow (g, p, 5.0f, 8, 3, 0.6f);
        if (amp == 0)      g.setGradientFill (ColourGradient (Colour (0xff1d1e22), 0.0f, p.getY(), Colour (0xff0b0b0d), 0.0f, p.getBottom(), false));
        else if (amp == 1) g.setGradientFill (ColourGradient (Colour (0xffe6e8ec), 0.0f, p.getY(), Colour (0xff9da2ab), 0.0f, p.getBottom(), false));
        else             { ColourGradient gold (Colour (0xffeacb78), 0.0f, p.getY(), Colour (0xff9c7a26), 0.0f, p.getBottom(), false); gold.addColour (0.35, Colour (0xffd6b257)); g.setGradientFill (gold); }
        g.fillRoundedRectangle (p, 5.0f);
        texture (g, tex().brushed, p, 5.0f, amp == 0 ? 0.5f : 0.4f);
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.35f), 0.0f, p.getY(), Colours::black.withAlpha (0.45f), 0.0f, p.getBottom(), false));
        g.drawRoundedRectangle (p.reduced (0.6f), 5.0f, 1.2f);

        const PointF jack (p.getX() + 44.0f, p.getCentreY() - 7.0f);
        g.setGradientFill (chrome ({ jack.x - 12.0f, jack.y - 12.0f, 24.0f, 24.0f })); g.fillEllipse (jack.x - 12.0f, jack.y - 12.0f, 24.0f, 24.0f);
        Path nut; nut.addPolygon (jack, 6, 9.5f); g.setColour (Colour (0xff6b7079)); g.fillPath (nut);
        g.setColour (Colour (0xff050506)); g.fillEllipse (jack.x - 5.0f, jack.y - 5.0f, 10.0f, 10.0f);
        g.setColour (sk.plateInk.withAlpha (0.9f)); g.setFont (font (9.0f, W::SemiBold, 0.16f));
        g.drawText ("INPUT", Rectangle<float> (jack.x - 30.0f, p.getBottom() - 32.0f, 60.0f, 14.0f), juce::Justification::centred);
        g.drawText (power.getToggleState() ? "ON" : "STANDBY", Rectangle<float> ((float) power.getBounds().getCentreX() - 34.0f, p.getBottom() - 32.0f, 68.0f, 14.0f), juce::Justification::centred);
    }

    void resized() override
    {
        auto in = getLocalBounds().reduced (24, 22);
        plate = in.removeFromBottom (132);
        in.removeFromBottom (16);
        front = in;
        auto kr = plate.withTrimmedLeft (92).withTrimmedRight (100).reduced (0, 8);
        const int kw = kr.getWidth() / 6;
        for (int k = 0; k < 6; ++k) knobs[k]->setBounds (kr.removeFromLeft (kw).withSizeKeepingCentre (juce::jmin (kw, 96), kr.getHeight()));
        power.setBounds (Rectangle<int> (0, 0, 100, 100).withCentre ({ plate.getRight() - 50, plate.getCentreY() - 7 }));
    }

private:
    static constexpr const char* suffix[6] { "gain", "bass", "mid", "treble", "presence", "master" };
    APVTS& state; int amp = 0;
    juce::OwnedArray<Knob> knobs; juce::ToggleButton power; std::unique_ptr<APVTS::ButtonAttachment> powerAttachment;
    Rectangle<int> front, plate;
};

class AmpPage final : public juce::Component
{
public:
    explicit AmpPage (APVTS& s) : state (s), unit (s)
    {
        static const char* const names[3] { "RECTO", "BLUES", "BRIT 800" };
        for (int i = 0; i < 3; ++i)
        {
            auto* b = select.add (new juce::TextButton (names[i]));
            b->onClick = [this, i]
            {
                setParam (state, "amp_type", (float) i);
                if ((int) state.getRawParameterValue ("cab_type")->load() != ApolloAudioProcessor::kUserCabIndex)
                    setParam (state, "cab_type", (float) i);        // matched cabinet follows the amp
            };
            addAndMakeVisible (b);
        }
        addAndMakeVisible (unit); addAndMakeVisible (refl);
        refl.setSource (&unit, 120);
        setAmp ((int) s.getRawParameterValue ("amp_type")->load());
    }
    void setAmp (int a)
    {
        a = juce::jlimit (0, 2, a);
        if (a == amp) return;
        amp = a; unit.setAmp (a);
        for (int i = 0; i < 3; ++i) select[i]->setToggleState (i == a, juce::dontSendNotification);
        scene = {};
        repaint();
    }
    int currentAmp() const noexcept { return amp; }
    void paint (Graphics& g) override
    {
        if (! scene.isValid() || scene.getWidth() != getWidth()) scene = renderScene (getWidth(), getHeight(), unit.getBottom(), skins[amp].tint);
        g.drawImageAt (scene, 0, 0);
        caption (g, 40, 26, "02  /  Amplifier", skins[amp].name, skins[amp].desc);
        const auto b = unit.getBounds().toFloat();
        g.setColour (Colour (0xff040405));
        g.fillRoundedRectangle (b.getX() + 46.0f, b.getBottom() - 4.0f, 46.0f, 9.0f, 3.0f);
        g.fillRoundedRectangle (b.getRight() - 92.0f, b.getBottom() - 4.0f, 46.0f, 9.0f, 3.0f);
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.8f), b.getCentreX(), b.getBottom(), Colours::transparentBlack, b.getCentreX() + b.getWidth() * 0.55f, b.getBottom(), true));
        g.fillEllipse (b.getX() - 20.0f, b.getBottom() - 8.0f, b.getWidth() + 40.0f, 18.0f);
        g.setColour (Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (tray.toFloat(), (float) tray.getHeight() * 0.5f);
        g.setColour (Colours::white.withAlpha (0.07f)); g.drawRoundedRectangle (tray.toFloat(), (float) tray.getHeight() * 0.5f, 1.0f);
    }
    void resized() override
    {
        tray = Rectangle<int> (getWidth() - 40 - 330, 34, 330, 36);
        auto sel = tray.reduced (3);
        const int sw = sel.getWidth() / 3;
        for (int i = 0; i < 3; ++i) select[i]->setBounds (sel.removeFromLeft (sw));
        unit.setBounds (Rectangle<int> (0, 112, 840, 372).withX ((getWidth() - 840) / 2));
        refl.setBounds (unit.getX(), unit.getBottom() + 4, unit.getWidth(), 120);
        scene = {};
    }
    Reflection refl;
private:
    APVTS& state; AmpUnit unit; int amp = -1;
    juce::OwnedArray<juce::TextButton> select; Rectangle<int> tray; juce::Image scene;
};

//==============================================================================
// Cabinet
//==============================================================================
void glassPanel (Graphics& g, Rectangle<float> r)
{
    shadow (g, r, 16.0f, 28, 12, 0.5f);
    g.setGradientFill (ColourGradient (Colour (0xee22252c), 0.0f, r.getY(), Colour (0xee14161b), 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle (r, 16.0f);
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.14f), 0.0f, r.getY(), Colours::white.withAlpha (0.03f), 0.0f, r.getBottom(), false));
    g.drawRoundedRectangle (r.reduced (0.5f), 16.0f, 1.0f);
}

void sectionLabel (Graphics& g, const juce::String& s, Rectangle<int> r)
{
    g.setColour (textFaint); g.setFont (font (9.5f, W::SemiBold, 0.22f));
    g.drawText (s.toUpperCase(), r, juce::Justification::centredLeft);
}

class CabUnit final : public juce::Component
{
public:
    explicit CabUnit (ApolloAudioProcessor& p) : proc (p) {}
    void paint (Graphics& g) override
    {
        const int t = (int) proc.apvts.getRawParameterValue ("cab_type")->load();
        const auto c = getLocalBounds().toFloat();
        const bool cream = t == 1;
        const Colour tolex = cream ? Colour (0xffb9a274) : Colour (0xff0e0e10);
        const Colour cloth = cream ? Colour (0xff6b3b30) : (t == 2 ? Colour (0xff3a3327) : Colour (0xff1a1b1e));
        g.setGradientFill (ColourGradient (tolex.brighter (cream ? 0.12f : 0.22f), 0.0f, 0.0f, tolex.darker (0.45f), 0.0f, c.getBottom(), false));
        g.fillRoundedRectangle (c, 18.0f);
        texture (g, tex().grain, c, 18.0f, cream ? 0.55f : 0.9f);
        g.setColour (Colours::black.withAlpha (0.85f)); g.drawRoundedRectangle (c.reduced (0.5f), 18.0f, 1.2f);

        const auto in = c.reduced (24.0f);
        if (t == 2 || t == 0) { g.setColour (t == 2 ? Colour (0xfff1efe6) : Colour (0xff3a3c42)); g.fillRoundedRectangle (in.expanded (4.0f), 10.0f); }
        g.setGradientFill (ColourGradient (cloth.brighter (0.2f), in.getX(), in.getY(), cloth.darker (0.5f), in.getRight(), in.getBottom(), false));
        g.fillRoundedRectangle (in, 7.0f);
        {
            Graphics::ScopedSaveState ss (g);
            Path clip; clip.addRoundedRectangle (in, 7.0f); g.reduceClipRegion (clip);
            const int n = (t == 1) ? 1 : (t == 3 ? 0 : 2);
            for (int row = 0; row < n; ++row)
                for (int col = 0; col < n; ++col)
                {
                    const float cw = in.getWidth() / (float) n, ch = in.getHeight() / (float) n;
                    const float d = juce::jmin (cw, ch) * (n == 1 ? 0.74f : 0.88f);
                    const PointF ctr (in.getX() + cw * ((float) col + 0.5f), in.getY() + ch * ((float) row + 0.5f));
                    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.2f), ctr.x, ctr.y, Colours::black.withAlpha (0.62f), ctr.x + d * 0.5f, ctr.y, true));
                    g.fillEllipse (ctr.x - d / 2, ctr.y - d / 2, d, d);
                    g.setColour (Colours::white.withAlpha (0.06f)); g.drawEllipse (ctr.x - d / 2, ctr.y - d / 2, d, d, 3.0f);
                    for (float k = 0.4f; k < 0.95f; k += 0.14f) { g.setColour (Colours::black.withAlpha (0.16f)); g.drawEllipse (ctr.x - d * k / 2, ctr.y - d * k / 2, d * k, d * k, 1.2f); }
                    g.setGradientFill (ColourGradient (Colour (0xff3a3c40).withAlpha (0.8f), ctr.x - d * 0.05f, ctr.y - d * 0.06f, Colours::black.withAlpha (0.85f), ctr.x + d * 0.17f, ctr.y + d * 0.17f, true));
                    g.fillEllipse (ctr.x - d * 0.17f, ctr.y - d * 0.17f, d * 0.34f, d * 0.34f);
                }
            const float step = cream ? 5.0f : 4.0f;
            g.setColour (Colours::black.withAlpha (0.3f));
            for (float yy = in.getY(); yy < in.getBottom(); yy += step) g.fillRect (in.getX(), yy, in.getWidth(), 1.2f);
            g.setColour ((cream ? Colour (0xfff0d8a8) : Colours::white).withAlpha (cream ? 0.14f : 0.06f));
            for (float xx = in.getX(); xx < in.getRight(); xx += step) g.fillRect (xx, in.getY(), 1.2f, in.getHeight());
            g.setTiledImageFill (tex().grain, 0, 0, 0.6f); g.fillRect (in);
            g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.10f), in.getCentreX(), in.getY() - 30.0f, Colours::black.withAlpha (0.4f), in.getX(), in.getBottom() + 40.0f, true));
            g.fillRect (in);
            if (n == 0) { g.setColour (text.withAlpha (0.85f)); g.setFont (font (18.0f, W::SemiBold, 0.24f)); g.drawText ("USER IR", in, juce::Justification::centred); }
        }
        g.setColour (Colours::black.withAlpha (0.8f)); g.drawRoundedRectangle (in, 7.0f, 1.2f);
        const auto badge = Rectangle<float> (0.0f, 0.0f, 92.0f, 20.0f).withCentre ({ c.getCentreX(), in.getBottom() - 22.0f });
        g.setGradientFill (chrome (badge)); g.fillRoundedRectangle (badge, 3.0f);
        g.setColour (Colour (0xff0c0c0e)); g.setFont (font (10.5f, W::Bold, 0.32f)); g.drawText ("APOLLO", badge, juce::Justification::centred);
        if (! isOn (proc.apvts, "cab_on")) { g.setColour (Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (c, 18.0f); }
    }
private:
    ApolloAudioProcessor& proc;
};

class CabPage final : public juce::Component
{
public:
    explicit CabPage (ApolloAudioProcessor& pr) : proc (pr), unit (pr),
        loCut (pr.apvts, "cab_locut", "Low Cut", "ring"), hiCut (pr.apvts, "cab_hicut", "High Cut", "ring"), level (pr.apvts, "cab_level", "Level", "ring")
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
        irName.setFont (font (12.0f, W::Regular)); irName.setColour (juce::Label::textColourId, textDim); irName.setMinimumHorizontalScale (0.7f);
        addAndMakeVisible (irName);
        power.setColour (juce::ToggleButton::tickColourId, accent);
        power.onStateChange = [this] { unit.repaint(); };
        addAndMakeVisible (power);
        powerAttachment = std::make_unique<APVTS::ButtonAttachment> (pr.apvts, "cab_on", power);
        for (auto* k : { &loCut, &hiCut, &level }) addAndMakeVisible (k);
        addAndMakeVisible (unit); addAndMakeVisible (refl);
        refl.setSource (&unit, 110);
        refresh();
    }
    void refresh() { irName.setText (proc.getUserIRName(), juce::dontSendNotification); unit.repaint(); repaint(); }

    void paint (Graphics& g) override
    {
        if (! scene.isValid() || scene.getWidth() != getWidth()) scene = renderScene (getWidth(), getHeight(), unit.getBottom(), Colour (0xff8aa4c8));
        g.drawImageAt (scene, 0, 0);
        caption (g, 40, 26, "03  /  Cabinet", "Cabinet", "Matched speaker cabinets, or load your own impulse response.");
        const auto b = unit.getBounds().toFloat();
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.8f), b.getCentreX(), b.getBottom(), Colours::transparentBlack, b.getCentreX() + b.getWidth() * 0.6f, b.getBottom(), true));
        g.fillEllipse (b.getX() - 16.0f, b.getBottom() - 8.0f, b.getWidth() + 32.0f, 18.0f);
        glassPanel (g, side.toFloat());
        auto s = side.reduced (24, 20);
        g.setColour (text); g.setFont (font (15.0f, W::SemiBold));
        g.drawText ("Speaker", s.removeFromTop (28), juce::Justification::centredLeft);
        sectionLabel (g, "Model", type.getBounds().translated (0, -20).withHeight (16));
        sectionLabel (g, "Impulse response", load.getBounds().translated (0, -20).withHeight (16).withWidth (200));
        sectionLabel (g, "Tone", Rectangle<int> (side.getX() + 24, loCut.getY() - 24, 200, 16));
        g.setColour (Colours::white.withAlpha (0.06f));
        g.drawHorizontalLine (loCut.getY() - 34, (float) side.getX() + 24.0f, (float) side.getRight() - 24.0f);
    }
    void resized() override
    {
        unit.setBounds (180, 118, 380, 380);
        refl.setBounds (unit.getX(), unit.getBottom() + 4, unit.getWidth(), 110);
        side = Rectangle<int> (620, 130, 340, 356);
        auto s = side.reduced (24, 20);
        auto head = s.removeFromTop (28); power.setBounds (head.removeFromRight (40));
        s.removeFromTop (30);
        type.setBounds (s.removeFromTop (34)); s.removeFromTop (34);
        auto row = s.removeFromTop (32); load.setBounds (row.removeFromLeft (96)); row.removeFromLeft (12); irName.setBounds (row);
        s.removeFromTop (54);
        auto kr = s.removeFromTop (96); const int kw = kr.getWidth() / 3;
        for (auto* k : { &loCut, &hiCut, &level }) k->setBounds (kr.removeFromLeft (kw).withSizeKeepingCentre (76, 92));
        scene = {};
    }
    Reflection refl;
private:
    ApolloAudioProcessor& proc; CabUnit unit;
    juce::ComboBox type; std::unique_ptr<APVTS::ComboBoxAttachment> typeAttachment;
    juce::TextButton load; juce::Label irName; juce::ToggleButton power; std::unique_ptr<APVTS::ButtonAttachment> powerAttachment;
    Knob loCut, hiCut, level; std::unique_ptr<juce::FileChooser> chooser;
    Rectangle<int> side; juce::Image scene;
};

//==============================================================================
// EQ
//==============================================================================
class EqCurve final : public juce::Component
{
public:
    explicit EqCurve (APVTS& s) : state (s) { setRepaintsOnMouseActivity (true); }
    static float xForFreq (float f, float w) { return w * (std::log10 (f / 20.0f) / 3.0f); }
    float yForDb (float db) const { return (float) getHeight() * 0.5f - db / 15.0f * ((float) getHeight() * 0.5f - 10.0f); }
    float dbForY (float y) const { return ((float) getHeight() * 0.5f - y) * 15.0f / ((float) getHeight() * 0.5f - 10.0f); }

    void paint (Graphics& g) override
    {
        const float w = (float) getWidth(), h = (float) getHeight();
        const bool on = isOn (state, "eq_on");
        g.setColour (Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
        for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
        {
            g.setColour (Colours::white.withAlpha (0.045f)); g.fillRect (xForFreq (f, w), 0.0f, 1.0f, h);
        }
        for (int db : { -12, -6, 0, 6, 12 })
        {
            g.setColour (Colours::white.withAlpha (db == 0 ? 0.12f : 0.045f)); g.fillRect (0.0f, yForDb ((float) db), w, 1.0f);
            g.setColour (textFaint); g.setFont (font (9.0f, W::Medium));
            g.drawText ((db > 0 ? "+" : "") + juce::String (db), 8, (int) yForDb ((float) db) - 12, 30, 11, juce::Justification::centredLeft);
        }
        // response
        std::array<apollo::Biquad, apollo::GraphicEQ::numBands> bq;
        for (int i = 0; i < apollo::GraphicEQ::numBands; ++i)
            bq[(size_t) i].setPeak (apollo::GraphicEQ::freqs[(size_t) i], 1.25, gain (i), 48000.0);
        Path curve; const int n = juce::jmax (2, getWidth() / 2);
        for (int k = 0; k <= n; ++k)
        {
            const float x = w * (float) k / (float) n;
            const double f = 20.0 * std::pow (1000.0, (double) x / (double) w);
            const double om = 2.0 * apollo::kPi * f / 48000.0;
            const std::complex<double> z1 = std::polar (1.0, -om), z2 = z1 * z1;
            double mag = 1.0;
            for (auto& b : bq) mag *= std::abs ((b.b0 + b.b1 * z1 + b.b2 * z2) / (1.0 + b.a1 * z1 + b.a2 * z2));
            const float y = yForDb ((float) (20.0 * std::log10 (mag)));
            if (k == 0) curve.startNewSubPath (x, y); else curve.lineTo (x, y);
        }
        Path fill (curve); fill.lineTo (w, yForDb (0.0f)); fill.lineTo (0.0f, yForDb (0.0f)); fill.closeSubPath();
        const Colour c = on ? accent : textDim;
        g.setGradientFill (ColourGradient (c.withAlpha (0.28f), 0.0f, 0.0f, c.withAlpha (0.02f), 0.0f, yForDb (0.0f), false));
        g.fillPath (fill);
        g.setColour (c.withAlpha (0.35f)); g.strokePath (curve, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (c); g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        for (int i = 0; i < apollo::GraphicEQ::numBands; ++i)
        {
            const PointF p (xForFreq (apollo::GraphicEQ::freqs[(size_t) i], w), yForDb (gain (i)));
            const bool hot = i == dragBand || (isMouseOver() && i == nearest (getMouseXYRelative().toFloat().x));
            if (hot) glow (g, p, 16.0f, c, 0.45f);
            g.setColour (Colour (0xff15171c)); g.fillEllipse (p.x - 6.0f, p.y - 6.0f, 12.0f, 12.0f);
            g.setColour (c); g.drawEllipse (p.x - 6.0f, p.y - 6.0f, 12.0f, 12.0f, 2.0f);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        dragBand = nearest (e.position.x);
        if (auto* prm = state.getParameter (id (dragBand))) prm->beginChangeGesture();
        mouseDrag (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragBand < 0) return;
        if (auto* prm = state.getParameter (id (dragBand))) prm->setValueNotifyingHost (prm->convertTo0to1 (juce::jlimit (-12.0f, 12.0f, dbForY (e.position.y))));
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (auto* prm = state.getParameter (id (dragBand))) prm->endChangeGesture();
        dragBand = -1;
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override { setParam (state, id (nearest (e.position.x)), 0.0f); }
private:
    static juce::String id (int i) { return "eq_b" + juce::String (juce::jmax (0, i)); }
    float gain (int i) const { return state.getRawParameterValue (id (i))->load(); }
    int nearest (float x) const
    {
        int best = 0; float bd = 1.0e9f;
        for (int i = 0; i < apollo::GraphicEQ::numBands; ++i)
        {
            const float d = std::abs (xForFreq (apollo::GraphicEQ::freqs[(size_t) i], (float) getWidth()) - x);
            if (d < bd) { bd = d; best = i; }
        }
        return best;
    }
    APVTS& state; int dragBand = -1;
};

class EqPage final : public juce::Component
{
public:
    explicit EqPage (APVTS& s) : state (s), curve (s)
    {
        for (int i = 0; i < apollo::GraphicEQ::numBands; ++i)
        {
            auto* sl = sliders.add (new juce::Slider (juce::Slider::LinearVertical, juce::Slider::NoTextBox));
            sl->setPopupDisplayEnabled (true, true, nullptr);
            sl->setDoubleClickReturnValue (true, 0.0);
            sl->onValueChange = [this] { curve.repaint(); };
            addAndMakeVisible (sl);
            atts.add (new APVTS::SliderAttachment (s, "eq_b" + juce::String (i), *sl));
        }
        power.setColour (juce::ToggleButton::tickColourId, accent);
        power.onStateChange = [this] { curve.repaint(); repaint(); };
        addAndMakeVisible (power);
        powerAttachment = std::make_unique<APVTS::ButtonAttachment> (s, "eq_on", power);
        flat.setButtonText ("FLAT");
        flat.onClick = [&s, this] { for (int i = 0; i < apollo::GraphicEQ::numBands; ++i) setParam (s, "eq_b" + juce::String (i), 0.0f); curve.repaint(); };
        addAndMakeVisible (flat);
        addAndMakeVisible (curve);
    }
    void paint (Graphics& g) override
    {
        if (! scene.isValid() || scene.getWidth() != getWidth()) scene = renderScene (getWidth(), getHeight(), panel.getBottom() + 20, Colour (0xffe8b04a));
        g.drawImageAt (scene, 0, 0);
        caption (g, 40, 26, "04  /  Equaliser", "Graphic EQ", "Nine bands of 12 dB after the cabinet. Drag the curve or the faders.");
        glassPanel (g, panel.toFloat());
        g.setColour (text); g.setFont (font (15.0f, W::SemiBold));
        g.drawText ("Response", panel.getX() + 26, panel.getY() + 20, 200, 26, juce::Justification::centredLeft);
        static const char* const labels[9] { "62", "125", "250", "500", "1k", "2k", "4k", "8k", "16k" };
        g.setFont (font (10.0f, W::SemiBold, 0.06f)); g.setColour (isOn (state, "eq_on") ? text.withAlpha (0.85f) : textDim);
        for (int i = 0; i < sliders.size(); ++i)
            g.drawText (labels[i], sliders[i]->getX() - 10, sliders[i]->getBottom() + 6, sliders[i]->getWidth() + 20, 14, juce::Justification::centred);
    }
    void resized() override
    {
        panel = Rectangle<int> (90, 116, getWidth() - 180, 410);
        auto r = panel.reduced (26, 20);
        auto head = r.removeFromTop (26);
        power.setBounds (head.removeFromRight (40)); head.removeFromRight (12); flat.setBounds (head.removeFromRight (64).reduced (0, 1));
        r.removeFromTop (14);
        curve.setBounds (r.removeFromTop (170));
        r.removeFromTop (16);
        r.removeFromBottom (24);
        const int w = r.getWidth() / sliders.size();
        for (auto* s : sliders) s->setBounds (r.removeFromLeft (w).withSizeKeepingCentre (40, r.getHeight()));
        scene = {};
    }
private:
    APVTS& state;
    EqCurve curve;
    juce::OwnedArray<juce::Slider> sliders; juce::OwnedArray<APVTS::SliderAttachment> atts;
    juce::ToggleButton power; std::unique_ptr<APVTS::ButtonAttachment> powerAttachment; juce::TextButton flat;
    Rectangle<int> panel; juce::Image scene;
};

//==============================================================================
// Header widgets
//==============================================================================
class IconButton final : public juce::Button
{
public:
    enum Icon { prev, next, save, folder, gear };
    IconButton (Icon i) : juce::Button ({}), icon (i) {}
    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (Colours::white.withAlpha (down ? 0.14f : (over ? 0.09f : 0.0f)));
        g.fillRoundedRectangle (r.reduced (1.0f), 8.0f);
        const auto c = r.getCentre();
        g.setColour (over ? ui::text : ui::textDim);
        const juce::PathStrokeType st (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        Path p;
        switch (icon)
        {
            case prev: p.startNewSubPath (c.x + 2.5f, c.y - 5.0f); p.lineTo (c.x - 2.5f, c.y); p.lineTo (c.x + 2.5f, c.y + 5.0f); break;
            case next: p.startNewSubPath (c.x - 2.5f, c.y - 5.0f); p.lineTo (c.x + 2.5f, c.y); p.lineTo (c.x - 2.5f, c.y + 5.0f); break;
            case save: p.startNewSubPath (c.x - 5.0f, c.y - 7.0f); p.lineTo (c.x + 5.0f, c.y - 7.0f); p.lineTo (c.x + 5.0f, c.y + 7.0f);
                       p.lineTo (c.x, c.y + 3.0f); p.lineTo (c.x - 5.0f, c.y + 7.0f); p.closeSubPath(); break;
            case folder: p.startNewSubPath (c.x - 7.0f, c.y - 5.0f); p.lineTo (c.x - 2.0f, c.y - 5.0f); p.lineTo (c.x, c.y - 3.0f); p.lineTo (c.x + 7.0f, c.y - 3.0f);
                         p.lineTo (c.x + 7.0f, c.y + 6.0f); p.lineTo (c.x - 7.0f, c.y + 6.0f); p.closeSubPath(); break;
            case gear:
                for (int k = 0; k < 8; ++k)
                {
                    const float a = (float) k * juce::MathConstants<float>::twoPi / 8.0f;
                    g.drawLine (c.x + std::cos (a) * 5.5f, c.y + std::sin (a) * 5.5f, c.x + std::cos (a) * 8.0f, c.y + std::sin (a) * 8.0f, 2.2f);
                }
                p.addEllipse (c.x - 5.5f, c.y - 5.5f, 11.0f, 11.0f); p.addEllipse (c.x - 2.2f, c.y - 2.2f, 4.4f, 4.4f);
                break;
        }
        g.strokePath (p, st);
    }
private:
    Icon icon;
};

class SettingsPanel final : public juce::Component
{
public:
    explicit SettingsPanel (APVTS& s) : gateKnob (s, "gate_thresh", "Threshold", "ring")
    {
        auto addChoice = [&s, this] (juce::ComboBox& box, const char* id, std::unique_ptr<APVTS::ComboBoxAttachment>& att)
        {
            if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (id))) box.addItemList (c->choices, 1);
            addAndMakeVisible (box);
            att = std::make_unique<APVTS::ComboBoxAttachment> (s, id, box);
        };
        addChoice (source, "in_chan", sourceAtt);
        addChoice (quality, "quality", qualityAtt);
        gate.setButtonText ("NOISE GATE"); gate.setColour (juce::ToggleButton::tickColourId, accent); gate.setColour (juce::ToggleButton::textColourId, text);
        addAndMakeVisible (gate);
        gateAtt = std::make_unique<APVTS::ButtonAttachment> (s, "gate_on", gate);
        addAndMakeVisible (gateKnob);
        setSize (300, 236);
    }
    void paint (Graphics& g) override
    {
        g.setColour (text); g.setFont (font (14.0f, W::SemiBold)); g.drawText ("Settings", 0, 0, 200, 22, juce::Justification::centredLeft);
        sectionLabel (g, "Guitar input", { 0, 34, 140, 14 });
        sectionLabel (g, "Oversampling", { 160, 34, 140, 14 });
        g.setColour (Colours::white.withAlpha (0.07f)); g.fillRect (0, 96, getWidth(), 1);
    }
    void resized() override
    {
        source.setBounds (0, 52, 146, 32); quality.setBounds (160, 52, 140, 32);
        gate.setBounds (0, 132, 150, 28);
        gateKnob.setBounds (190, 108, 84, 100);
    }
private:
    juce::ComboBox source, quality; std::unique_ptr<APVTS::ComboBoxAttachment> sourceAtt, qualityAtt;
    juce::ToggleButton gate; std::unique_ptr<APVTS::ButtonAttachment> gateAtt; Knob gateKnob;
};

//==============================================================================
// Signal chain bar (bottom): every block, click to open its page, click the light to bypass
//==============================================================================
class ChainBar final : public juce::Component
{
public:
    struct Block { juce::String label, param; Colour colour; int page; Rectangle<float> r; };
    ChainBar (APVTS& s) : state (s)
    {
        blocks = { { "GATE", "gate_on", Colour (0xff59e07a), -1, {} },
                   { "VOICER", "mv_on", Colour (0xffa07cf0), 0, {} }, { "SQUEEZE", "comp_on", Colour (0xffd9dde3), 0, {} },
                   { "GREEN", "od1_on", Colour (0xff4fd06a), 0, {} }, { "GOLD", "od2_on", Colour (0xffe8b04a), 0, {} },
                   { "AMP", "amp_on", Colour (0xffff4a3c), 1, {} }, { "CAB", "cab_on", Colour (0xff8aa4c8), 2, {} }, { "EQ", "eq_on", accent, 3, {} },
                   { "SHIMMER", "cho_on", Colour (0xff6f8df5), 4, {} }, { "ECHO", "dly_on", Colour (0xff4fc6e8), 4, {} }, { "HALL", "rev_on", Colour (0xfff07c9c), 4, {} } };
    }
    std::function<void (int)> onNavigate;
    std::function<void()> onGate;
    int activePage = 1;
    juce::String ampName { "RECTO" };

    void paint (Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setGradientFill (ColourGradient (Colour (0xff17191e), 0.0f, 0.0f, Colour (0xff0f1013), 0.0f, r.getBottom(), false));
        g.fillRect (r);
        g.setColour (Colours::black); g.fillRect (0.0f, 0.0f, r.getWidth(), 1.0f);
        g.setColour (Colours::white.withAlpha (0.05f)); g.fillRect (0.0f, 1.0f, r.getWidth(), 1.0f);
        g.setColour (textFaint); g.setFont (font (9.0f, W::SemiBold, 0.24f));
        g.drawText ("SIGNAL CHAIN", 24, 0, 120, getHeight(), juce::Justification::centredLeft);

        for (size_t i = 0; i < blocks.size(); ++i)
        {
            auto& b = blocks[i];
            const bool on = isOn (state, b.param), active = b.page == activePage, hot = (int) i == hover;
            if (i > 0)
            {
                const float ax = b.r.getX() - 8.0f, ay = b.r.getCentreY();
                g.setColour (Colours::white.withAlpha (0.18f));
                g.drawLine (blocks[i - 1].r.getRight() + 2.0f, ay, ax + 3.0f, ay, 1.0f);
            }
            g.setColour (active ? Colours::white.withAlpha (0.10f) : Colours::white.withAlpha (hot ? 0.075f : 0.04f));
            g.fillRoundedRectangle (b.r, b.r.getHeight() * 0.5f);
            g.setColour (active ? accent.withAlpha (0.75f) : Colours::white.withAlpha (0.07f));
            g.drawRoundedRectangle (b.r.reduced (0.5f), b.r.getHeight() * 0.5f, 1.0f);
            led (g, { b.r.getX() + 14.0f, b.r.getCentreY() }, 3.2f, b.colour, on);
            g.setColour (on ? text : textDim); g.setFont (font (9.5f, W::SemiBold, 0.12f));
            g.drawText (b.page == 1 ? ampName : b.label, b.r.withTrimmedLeft (24.0f).withTrimmedRight (8.0f), juce::Justification::centred);
        }
    }
    void resized() override
    {
        const float h = 28.0f, gap = 14.0f, y = ((float) getHeight() - h) * 0.5f;
        juce::Array<float> widths;
        float total = 0.0f;
        for (auto& b : blocks) { const float w = juce::jmax (64.0f, juce::GlyphArrangement::getStringWidth (font (9.5f, W::SemiBold, 0.12f), b.page == 1 ? juce::String ("BRIT 800") : b.label) + 40.0f); widths.add (w); total += w; }
        total += gap * (float) (blocks.size() - 1);
        float x = juce::jmax (150.0f, ((float) getWidth() - total) * 0.5f + 50.0f);
        for (size_t i = 0; i < blocks.size(); ++i) { blocks[i].r = { x, y, widths[(int) i], h }; x += widths[(int) i] + gap; }
    }
    void mouseMove (const juce::MouseEvent& e) override { const int h = hit (e.position); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const int i = hit (e.position);
        if (i < 0 || e.mouseWasDraggedSinceMouseDown()) return;
        auto& b = blocks[(size_t) i];
        if (e.position.x < b.r.getX() + 26.0f || e.mods.isPopupMenu()) toggle (state, b.param);   // the light toggles
        else if (b.page < 0) { if (onGate) onGate(); }
        else if (onNavigate) onNavigate (b.page);
        repaint();
    }
private:
    int hit (PointF p) const { for (size_t i = 0; i < blocks.size(); ++i) if (blocks[i].r.expanded (2.0f).contains (p)) return (int) i; return -1; }
    APVTS& state; std::vector<Block> blocks; int hover = -1;
};
} // namespace

//==============================================================================
class ApolloAudioProcessorEditor::Content final : public juce::Component
{
public:
    static constexpr int topH = 64, botH = 60;

    explicit Content (ApolloAudioProcessor& pr)
        : proc (pr),
          pedals ("01  /  Pre", "Pedals", "Harmony, compression and two overdrives in front of the amp.", Colour (0xff9f7cf0)),
          amp (pr.apvts), cab (pr), eq (pr.apvts),
          fx ("05  /  Post", "Effects", "Stereo chorus, delay and reverb after the cabinet.", Colour (0xff4fc6e8)),
          chain (pr.apvts),
          inKnob (pr.apvts, "in_gain", "", "ring"), outKnob (pr.apvts, "out_gain", "", "ring"),
          prev (IconButton::prev), next (IconButton::next), save (IconButton::save), load (IconButton::folder), settings (IconButton::gear)
    {
        auto& s = pr.apvts;
        pedals.board.add (new Pedal (s, "Voicer", "Harmony", "AP-01", "mv_on", Colour (0xff4f3790),
                                     { { "mv_dry", "Dry" }, { "mv1_semi", "Voice 1" }, { "mv1_level", "Level 1" }, { "mv2_semi", "Voice 2" }, { "mv2_level", "Level 2" } }, 3, 0));
        pedals.board.add (new Pedal (s, "Squeeze", "Compressor", "AP-02", "comp_on", Colour (0xffd2d6dd),
                                     { { "comp_thresh", "Thresh" }, { "comp_ratio", "Ratio" }, { "comp_makeup", "Level" }, { "comp_attack", "Attack" }, { "comp_release", "Release" }, { "comp_mix", "Blend" } }, 3, 0));
        pedals.board.add (new Pedal (s, "Green", "Overdrive", "AP-03", "od1_on", Colour (0xff2a8641), { { "od1_drive", "Drive" }, { "od1_tone", "Tone" }, { "od1_level", "Level" } }, 3, 1));
        pedals.board.add (new Pedal (s, "Gold", "Transparent Drive", "AP-04", "od2_on", Colour (0xffc39629), { { "od2_gain", "Gain" }, { "od2_treble", "Treble" }, { "od2_level", "Output" } }, 3, 2));
        fx.board.pedalW = 236; fx.board.gap = 40;
        fx.board.add (new Pedal (s, "Shimmer", "Stereo Chorus", "AP-05", "cho_on", Colour (0xff2f4ca8), { { "cho_rate", "Rate" }, { "cho_depth", "Depth" }, { "cho_mix", "Mix" } }, 3, 3));
        fx.board.add (new DelayPedal (s));
        fx.board.add (new Pedal (s, "Hall", "Reverb", "AP-07", "rev_on", Colour (0xff8f2f49), { { "rev_decay", "Decay" }, { "rev_tone", "Tone" }, { "rev_mix", "Mix" } }, 3, 4));

        pages = { &pedals, &amp, &cab, &eq, &fx };
        for (auto* p : pages) addChildComponent (p);
        reflections = { &pedals.refl, &amp.refl, &cab.refl, nullptr, &fx.refl };

        chain.onNavigate = [this] (int i) { showPage (i, true); };
        chain.onGate = [this] { openSettings(); };
        addAndMakeVisible (chain);

        presetName = ApolloAudioProcessor::getFactoryPresets()[(size_t) juce::jlimit (0, (int) ApolloAudioProcessor::getFactoryPresets().size() - 1, proc.getCurrentProgram())].name;
        prev.onClick = [this] { stepPreset (-1); }; next.onClick = [this] { stepPreset (1); };
        save.onClick = [this] { savePreset(); }; load.onClick = [this] { loadPreset(); };
        settings.onClick = [this] { openSettings(); };
        for (auto* b : { &prev, &next, &save, &load, &settings }) addAndMakeVisible (b);
        save.setTooltip ("Save preset"); load.setTooltip ("Load preset"); settings.setTooltip ("Settings");
        for (auto* k : { &inKnob, &outKnob }) addAndMakeVisible (k);

        setSize (ApolloAudioProcessorEditor::baseW, ApolloAudioProcessorEditor::baseH);
        showPage (1, false);
    }

    void showPage (int i, bool animate)
    {
        if (i == page) return;
        auto& anim = juce::Desktop::getInstance().getAnimator();
        const int dir = i > page ? 1 : -1;
        for (int k = 0; k < 5; ++k)
            if (k != i && pages[(size_t) k]->isVisible())
            {
                if (animate) anim.animateComponent (pages[(size_t) k], stage.translated (-dir * 30, 0), 0.0f, 180, true, 1.0, 1.0);
                pages[(size_t) k]->setVisible (false);
            }
        page = i;
        chain.activePage = i; chain.repaint();
        auto* p = pages[(size_t) i];
        anim.cancelAnimation (p, false);
        if (animate)
        {
            p->setBounds (stage.translated (dir * 30, 0)); p->setAlpha (0.0f); p->setVisible (true);
            anim.animateComponent (p, stage, 1.0f, 260, false, 2.0, 0.0);
        }
        else { p->setBounds (stage); p->setAlpha (1.0f); p->setVisible (true); }
        reflDirty = true;
        repaint (navArea);
    }

    void tick()
    {
        auto& s = proc.apvts;
        const int a = (int) s.getRawParameterValue ("amp_type")->load();
        if (a != amp.currentAmp()) { amp.setAmp (a); chain.ampName = juce::String (skins[juce::jlimit (0, 2, a)].badge); chain.repaint(); reflDirty = true; }
        const int c = (int) s.getRawParameterValue ("cab_type")->load();
        if (c != lastCab) { lastCab = c; cab.refresh(); reflDirty = true; }

        double h = 0.0; int n = 0;
        for (auto* prm : proc.getParameters()) h += (double) prm->getValue() * (double) (++n * 7919 % 1009);
        if (h != lastHash) { lastHash = h; reflDirty = true; chain.repaint(); eqDirty = true; }
        if (eqDirty && page == 3) { eq.repaint(); eqDirty = false; }

        if (reflDirty && ++reflCounter >= 3)
        {
            reflCounter = 0; reflDirty = false;
            if (auto* r = reflections[(size_t) page]) r->refresh();
        }
        auto decay = [] (float& v, float in) { v = in > v ? in : v * 0.86f; };
        decay (mIn, proc.meterIn.load()); decay (mOut, proc.meterOut.load());
        repaint (inMeter.expanded (2)); repaint (outMeter.expanded (2));
    }

    void paint (Graphics& g) override
    {
        if (! header.isValid()) renderHeader();
        g.drawImageAt (header, 0, 0);
        // preset name
        g.setColour (text); g.setFont (font (15.0f, W::Medium));
        g.drawText (presetName, presetArea.reduced (36, 0), juce::Justification::centred);
        g.setColour (textFaint); g.setFont (font (8.5f, W::SemiBold, 0.26f));
        g.drawText ("PRESET", presetArea.withHeight (12).translated (0, -13), juce::Justification::centred);
        auto meter = [&g] (Rectangle<int> r, float v)
        {
            const auto rf = r.toFloat();
            g.setColour (Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (rf, 2.0f);
            const float db = juce::jlimit (-60.0f, 0.0f, juce::Decibels::gainToDecibels (v, -60.0f));
            const float hh = rf.getHeight() * (db + 60.0f) / 60.0f;
            ColourGradient grad (Colour (0xffff4a3c), 0.0f, rf.getY(), Colour (0xff4fd06a), 0.0f, rf.getBottom(), false);
            grad.addColour (0.12, accent); grad.addColour (0.3, Colour (0xff4fd06a));
            g.setGradientFill (grad);
            g.fillRoundedRectangle (rf.getX(), rf.getBottom() - hh, rf.getWidth(), hh, 2.0f);
        };
        meter (inMeter, mIn); meter (outMeter, mOut);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (presetArea.reduced (36, 0).contains (e.getPosition())) showPresetMenu();
    }

    void resized() override
    {
        stage = { 0, topH, getWidth(), getHeight() - topH - botH };
        for (int k = 0; k < 5; ++k) pages[(size_t) k]->setBounds (stage);
        chain.setBounds (0, getHeight() - botH, getWidth(), botH);
        const int cx = getWidth() / 2;
        presetArea = { cx - 190, 22, 380, 34 };
        prev.setBounds (presetArea.getX() + 2, presetArea.getY() + 2, 30, 30);
        next.setBounds (presetArea.getRight() - 32, presetArea.getY() + 2, 30, 30);
        save.setBounds (presetArea.getRight() + 10, presetArea.getY() + 1, 32, 32);
        load.setBounds (presetArea.getRight() + 44, presetArea.getY() + 1, 32, 32);
        inKnob.setBounds (234, 10, 44, 44);  inMeter = { 284, 14, 5, 36 };
        outKnob.setBounds (getWidth() - 64, 10, 44, 44); outMeter = { getWidth() - 76, 14, 5, 36 };
        settings.setBounds (getWidth() - 160, 16, 32, 32);
        navArea = { 0, 0, getWidth(), topH };
        header = {};
    }

private:
    void renderHeader()
    {
        header = juce::Image (juce::Image::RGB, getWidth(), topH, true);
        Graphics g (header);
        const float w = (float) getWidth(), h = (float) topH;
        g.setGradientFill (ColourGradient (Colour (0xff1a1c21), 0.0f, 0.0f, Colour (0xff111216), 0.0f, h, false));
        g.fillRect (0.0f, 0.0f, w, h);
        g.setColour (Colours::black); g.fillRect (0.0f, h - 1.0f, w, 1.0f);
        g.setColour (Colours::white.withAlpha (0.04f)); g.fillRect (0.0f, 0.0f, w, 1.0f);
        // logo mark: an "A" built from a triangle and a gold bar
        const float lx = 26.0f, ly = 18.0f;
        Path mark; mark.startNewSubPath (lx, ly + 28.0f); mark.lineTo (lx + 14.0f, ly); mark.lineTo (lx + 28.0f, ly + 28.0f);
        g.setColour (text); g.strokePath (mark, juce::PathStrokeType (2.6f, juce::PathStrokeType::mitered, juce::PathStrokeType::square));
        g.setColour (accent); g.fillRoundedRectangle (lx + 6.0f, ly + 18.0f, 16.0f, 3.0f, 1.5f);
        g.setColour (text); g.setFont (font (15.0f, W::SemiBold, 0.34f));
        g.drawText ("APOLLO", 66, 16, 140, 18, juce::Justification::centredLeft);
        g.setColour (textDim); g.setFont (font (9.0f, W::Medium, 0.52f));
        g.drawText ("TRINITY", 67, 35, 140, 12, juce::Justification::centredLeft);
        g.setColour (Colours::white.withAlpha (0.07f)); g.fillRect (210.0f, 16.0f, 1.0f, h - 32.0f);
        g.setColour (textFaint); g.setFont (font (8.5f, W::SemiBold, 0.26f));
        g.drawText ("IN", 296, 14, 30, 36, juce::Justification::centredLeft);
        g.drawText ("OUT", getWidth() - 112, 14, 30, 36, juce::Justification::centredRight);
        // preset pill
        const auto pa = presetArea.toFloat();
        g.setColour (Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (pa, pa.getHeight() * 0.5f);
        g.setColour (Colours::white.withAlpha (0.08f)); g.drawRoundedRectangle (pa.reduced (0.5f), pa.getHeight() * 0.5f, 1.0f);
    }

    void stepPreset (int d)
    {
        const int n = (int) ApolloAudioProcessor::getFactoryPresets().size();
        const int i = ((proc.getCurrentProgram() + d) % n + n) % n;
        choosePreset (i);
    }
    void choosePreset (int i)
    {
        proc.setCurrentProgram (i);
        presetName = ApolloAudioProcessor::getFactoryPresets()[(size_t) i].name;
        cab.refresh(); repaint (presetArea);
    }
    void showPresetMenu()
    {
        juce::PopupMenu m;
        m.addSectionHeader ("FACTORY");
        const auto& fp = ApolloAudioProcessor::getFactoryPresets();
        for (int i = 0; i < (int) fp.size(); ++i) m.addItem (i + 1, fp[(size_t) i].name, true, i == proc.getCurrentProgram() && presetName == fp[(size_t) i].name);
        auto files = presetDir().findChildFiles (juce::File::findFiles, false, "*.apollo");
        if (! files.isEmpty())
        {
            m.addSectionHeader ("USER");
            for (int i = 0; i < files.size(); ++i) m.addItem (1000 + i, files[i].getFileNameWithoutExtension());
        }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (presetArea)).withMinimumWidth (presetArea.getWidth()),
                         [this, files] (int r)
                         {
                             if (r >= 1000 && r - 1000 < files.size()) { if (proc.loadPresetFromFile (files[r - 1000])) { presetName = files[r - 1000].getFileNameWithoutExtension(); cab.refresh(); repaint (presetArea); } }
                             else if (r > 0) choosePreset (r - 1);
                         });
    }
    void savePreset()
    {
        chooser = std::make_unique<juce::FileChooser> ("Save preset", presetDir().getChildFile (presetName + ".apollo"), "*.apollo");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc)
                              {
                                  auto f = fc.getResult(); if (f == juce::File()) return;
                                  f = f.withFileExtension ("apollo");
                                  if (proc.savePresetToFile (f)) { presetName = f.getFileNameWithoutExtension(); repaint (presetArea); }
                              });
    }
    void loadPreset()
    {
        chooser = std::make_unique<juce::FileChooser> ("Load preset", presetDir(), "*.apollo");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (f.existsAsFile() && proc.loadPresetFromFile (f)) { presetName = f.getFileNameWithoutExtension(); cab.refresh(); repaint (presetArea); }
                              });
    }
    void openSettings()
    {
        auto* top = getTopLevelComponent();
        juce::CallOutBox::launchAsynchronously (std::make_unique<SettingsPanel> (proc.apvts), top->getLocalArea (&settings, settings.getLocalBounds()), top);
    }
    static juce::File presetDir()
    {
        auto d = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Apollo Trinity Presets");
        d.createDirectory(); return d;
    }

    ApolloAudioProcessor& proc;
    PedalPage pedals; AmpPage amp; CabPage cab; EqPage eq; PedalPage fx;
    std::array<juce::Component*, 5> pages {}; std::array<Reflection*, 5> reflections {};
    ChainBar chain;
    Knob inKnob, outKnob;
    IconButton prev, next, save, load, settings;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tooltips { this, 600 };
    Rectangle<int> stage, presetArea, inMeter, outMeter, navArea;
    juce::Image header; juce::String presetName;
    float mIn = 0.0f, mOut = 0.0f; double lastHash = -1.0;
    int page = -1, lastCab = -1, reflCounter = 0; bool reflDirty = true, eqDirty = false;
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
    setResizeLimits (baseW * 2 / 3, baseH * 2 / 3, baseW * 2, baseH * 2);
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
    content->setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));
    content->setBounds (0, 0, baseW, baseH);
}

void ApolloAudioProcessorEditor::timerCallback() { if (content != nullptr) content->tick(); }
void ApolloAudioProcessorEditor::showPage (int index) { if (content != nullptr) content->showPage (juce::jlimit (0, 4, index), false); }
