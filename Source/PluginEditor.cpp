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
juce::Typeface::Ptr displayFace (bool bold)
{
    static juce::Typeface::Ptr regular = juce::Typeface::createSystemTypefaceFor (BinaryData::CinzelRegular_ttf, (size_t) BinaryData::CinzelRegular_ttfSize);
    static juce::Typeface::Ptr heavy   = juce::Typeface::createSystemTypefaceFor (BinaryData::CinzelBold_ttf,    (size_t) BinaryData::CinzelBold_ttfSize);
    return bold ? heavy : regular;
}
}

juce::Font ui::display (float height, bool bold, float kerning)
{
    return juce::Font (juce::FontOptions (displayFace (bold)).withHeight (height)).withExtraKerningFactor (kerning);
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

ColourGradient goldGrad (Rectangle<float> r)
{
    ColourGradient c (Colour (0xfff8e6a6), 0.0f, r.getY(), Colour (0xffe6c26e), 0.0f, r.getBottom(), false);
    c.addColour (0.45, Colour (0xffcf9f45)); c.addColour (0.55, Colour (0xff8c6522)); c.addColour (0.8, Colour (0xffd9b25e));
    return c;
}
const Colour goldMid (0xffd4aa55);

/** Procedural engraved scrollwork. */
void filigree (Graphics& g, Rectangle<float> area, Colour col, int seed, float alpha, float scale = 1.0f)
{
    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (area.toNearestInt());
    juce::Random r (seed);
    const int n = juce::jmax (6, (int) (area.getWidth() * area.getHeight() / (2600.0f * scale * scale)));
    for (int i = 0; i < n; ++i)
    {
        const PointF c (area.getX() + r.nextFloat() * area.getWidth(), area.getY() + r.nextFloat() * area.getHeight());
        const float R0 = (6.0f + r.nextFloat() * 16.0f) * scale, a0 = r.nextFloat() * 6.283f, turns = 1.1f + r.nextFloat() * 0.9f;
        const float dir = r.nextBool() ? 1.0f : -1.0f;
        Path spiral;
        for (int k = 0; k <= 40; ++k)
        {
            const float t = (float) k / 40.0f, ang = a0 + dir * t * turns * 6.283f, rad = R0 * (1.0f - 0.85f * t);
            const PointF p (c.x + std::cos (ang) * rad, c.y + std::sin (ang) * rad);
            if (k == 0) spiral.startNewSubPath (p); else spiral.lineTo (p);
        }
        // stem curling away from the outer end
        const PointF s0 (c.x + std::cos (a0) * R0, c.y + std::sin (a0) * R0);
        const float len = (26.0f + r.nextFloat() * 50.0f) * scale, sa = a0 + dir * 1.57f + (r.nextFloat() - 0.5f);
        const PointF s3 (s0.x + std::cos (sa) * len, s0.y + std::sin (sa) * len);
        const PointF s1 (s0.x + std::cos (a0 + dir * 1.57f) * len * 0.5f, s0.y + std::sin (a0 + dir * 1.57f) * len * 0.5f);
        const PointF s2 (s3.x - std::cos (sa - dir * 0.8f) * len * 0.4f, s3.y - std::sin (sa - dir * 0.8f) * len * 0.4f);
        Path stem; stem.startNewSubPath (s0); stem.cubicTo (s1, s2, s3);
        const float a = alpha * (0.45f + 0.55f * r.nextFloat());
        g.setColour (col.withAlpha (a));
        g.strokePath (spiral, juce::PathStrokeType (1.1f * scale, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.strokePath (stem, juce::PathStrokeType (1.1f * scale, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        for (int l = 0; l < 2; ++l)       // leaves along the stem
        {
            const float t = 0.35f + 0.35f * (float) l;
            const PointF lp = stem.getPointAlongPath (stem.getLength() * t);
            Path leaf; leaf.addEllipse (-5.0f * scale, -1.6f * scale, 10.0f * scale, 3.2f * scale);
            g.setColour (col.withAlpha (a * 0.8f));
            g.fillPath (leaf, juce::AffineTransform::rotation (sa + (l ? 0.9f : -0.9f) * dir).translated (lp));
        }
    }
}

/** Dark marble panel with a double gold border and corner ornaments. */
void ornatePanel (Graphics& g, Rectangle<float> r, float radius, int seed)
{
    shadow (g, r, radius, 18, 6, 0.6f);
    g.setGradientFill (ColourGradient (Colour (0xff1a1b20), r.getX(), r.getY(), Colour (0xff0a0a0c), r.getRight(), r.getBottom(), false));
    g.fillRoundedRectangle (r, radius);
    {
        Graphics::ScopedSaveState ss (g);
        Path clip; clip.addRoundedRectangle (r, radius); g.reduceClipRegion (clip);
        juce::Random rnd (seed);
        for (int i = 0; i < 7; ++i)        // marble veins
        {
            Path v; PointF p (r.getX() + rnd.nextFloat() * r.getWidth(), r.getY());
            v.startNewSubPath (p);
            for (int k = 0; k < 4; ++k)
            {
                const PointF q (p.x + (rnd.nextFloat() - 0.4f) * 120.0f, p.y + r.getHeight() * 0.3f);
                v.quadraticTo ({ (p.x + q.x) * 0.5f + (rnd.nextFloat() - 0.5f) * 60.0f, (p.y + q.y) * 0.5f }, q); p = q;
            }
            g.setColour (Colours::white.withAlpha (0.025f + rnd.nextFloat() * 0.03f));
            g.strokePath (v, juce::PathStrokeType (0.6f + rnd.nextFloat() * 1.2f));
        }
        g.setTiledImageFill (tex().grain, 0, 0, 0.35f); g.fillRect (r);
    }
    g.setGradientFill (goldGrad (r)); g.drawRoundedRectangle (r.reduced (1.0f), radius, 1.6f);
    g.setColour (goldMid.withAlpha (0.35f)); g.drawRoundedRectangle (r.reduced (5.0f), juce::jmax (2.0f, radius - 4.0f), 0.8f);
    for (int cx = 0; cx < 2; ++cx)
        for (int cy = 0; cy < 2; ++cy)
        {
            const PointF c (cx ? r.getRight() - 12.0f : r.getX() + 12.0f, cy ? r.getBottom() - 12.0f : r.getY() + 12.0f);
            Path d; d.addPolygon (c, 4, 3.2f, 0.0f);
            g.setGradientFill (goldGrad ({ c.x - 4.0f, c.y - 4.0f, 8.0f, 8.0f })); g.fillPath (d);
        }
}

/** Engraved, colour-tinted metal used for every pedal. */
void etched (Graphics& g, Rectangle<float> b, float radius, Colour hue, int seed, float scale = 1.0f)
{
    const Colour base = hue.withSaturation (hue.getSaturation() * 0.8f).withBrightness (0.24f);
    g.setGradientFill (ColourGradient (base.brighter (0.35f), b.getX(), b.getY(), base.darker (0.6f), b.getRight(), b.getBottom(), false));
    g.fillRoundedRectangle (b, radius);
    texture (g, tex().grain, b, radius, 0.35f);
    filigree (g, b.reduced (5.0f), hue.brighter (0.6f), seed, 0.85f, scale);
    g.setGradientFill (ColourGradient (Colours::transparentBlack, b.getCentreX(), b.getCentreY(), Colours::black.withAlpha (0.5f), b.getX(), b.getY(), true));
    g.fillRoundedRectangle (b, radius);
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.14f), 0.0f, b.getY(), Colours::transparentWhite, 0.0f, b.getY() + b.getHeight() * 0.4f, false));
    g.fillRoundedRectangle (b, radius);
    g.setGradientFill (chrome (b)); g.drawRoundedRectangle (b.reduced (1.2f), radius, 2.4f);
    g.setColour (Colours::black.withAlpha (0.8f)); g.drawRoundedRectangle (b.reduced (3.0f), juce::jmax (1.0f, radius - 2.0f), 0.8f);
}

/** Text with a soft coloured glow behind it. */
void glowText (Graphics& g, const juce::String& s, Rectangle<float> r, juce::Justification j, Colour glowCol, float spread)
{
    g.setColour (glowCol.withAlpha (0.16f));
    for (float dx = -spread; dx <= spread; dx += spread * 0.5f)
        for (float dy = -spread; dy <= spread; dy += spread * 0.5f)
            g.drawText (s, r.translated (dx, dy), j);
}

/** The shared backdrop: night-blue temple with lit columns, light beams and bokeh. */
juce::Image renderBackdrop (int w, int h)
{
    juce::Image img (juce::Image::RGB, w, h, true);
    Graphics g (img);
    const float W_ = (float) w, H_ = (float) h;
    g.setGradientFill (ColourGradient (Colour (0xff0c1220), 0.0f, 0.0f, Colour (0xff05060a), 0.0f, H_, false));
    g.fillAll();
    g.setGradientFill (ColourGradient (Colour (0xff1b2a4a).withAlpha (0.55f), W_ * 0.5f, H_ * 0.18f, Colours::transparentBlack, W_ * 0.5f + W_ * 0.55f, H_ * 0.18f, true));
    g.fillRect (0.0f, 0.0f, W_, H_);
    // columns
    auto column = [&] (float x, float cw)
    {
        const Rectangle<float> shaft (x, 70.0f, cw, H_ - 70.0f);
        g.setGradientFill (ColourGradient (Colour (0xff1c2638), x, 0.0f, Colour (0xff0b0f17), x + cw, 0.0f, false));
        g.fillRect (shaft);
        for (float fx = x + 6.0f; fx < x + cw - 4.0f; fx += 9.0f)
        {
            g.setColour (Colours::black.withAlpha (0.35f)); g.fillRect (fx, shaft.getY(), 2.0f, shaft.getHeight());
            g.setColour (Colour (0xff6f9bff).withAlpha (0.06f)); g.fillRect (fx + 2.0f, shaft.getY(), 1.0f, shaft.getHeight());
        }
        g.setColour (Colour (0xff1f2a40)); g.fillRect (x - 12.0f, 50.0f, cw + 24.0f, 22.0f);
        g.setColour (Colour (0xff151c2b)); g.fillRect (x - 18.0f, 38.0f, cw + 36.0f, 12.0f);
        g.setColour (Colour (0xff6f9bff).withAlpha (0.12f)); g.fillRect (x - 18.0f, 38.0f, cw + 36.0f, 1.0f);
        for (float vx : { x - 6.0f, x + cw + 6.0f }) { g.setColour (Colour (0xff26324c)); g.drawEllipse (vx - 7.0f, 54.0f, 14.0f, 14.0f, 2.0f); }
        g.setGradientFill (ColourGradient (Colours::transparentBlack, 0.0f, H_ * 0.5f, Colours::black.withAlpha (0.75f), 0.0f, H_, false));
        g.fillRect (x - 20.0f, 0.0f, cw + 40.0f, H_);
    };
    column (34.0f, 56.0f); column (150.0f, 48.0f); column (W_ - 90.0f, 56.0f); column (W_ - 198.0f, 48.0f);
    // light beams
    for (int side = 0; side < 2; ++side)
    {
        const float sx = side ? W_ * 0.80f : W_ * 0.20f, tx = side ? W_ * 0.58f : W_ * 0.42f;
        Path beam; beam.startNewSubPath (sx - 18.0f, -10.0f); beam.lineTo (sx + 18.0f, -10.0f); beam.lineTo (tx + 160.0f, H_ * 0.8f); beam.lineTo (tx - 160.0f, H_ * 0.8f); beam.closeSubPath();
        g.setGradientFill (ColourGradient (Colour (0xff7fb0ff).withAlpha (0.13f), sx, 0.0f, Colour (0xff7fb0ff).withAlpha (0.0f), tx, H_ * 0.75f, false));
        g.fillPath (beam);
        glow (g, { sx, 0.0f }, 70.0f, Colour (0xffbcd6ff), 0.35f);
    }
    // bokeh
    juce::Random r (7);
    for (int i = 0; i < 70; ++i)
    {
        const float x = r.nextFloat() * W_, y = H_ * (0.25f + r.nextFloat() * 0.5f), rad = 2.0f + r.nextFloat() * 8.0f;
        glow (g, { x, y }, rad * 2.2f, r.nextBool() ? Colour (0xffffc46a) : Colour (0xff7fb0ff), 0.05f + r.nextFloat() * 0.09f);
    }
    g.setGradientFill (ColourGradient (Colours::transparentBlack, W_ * 0.5f, H_ * 0.45f, Colours::black.withAlpha (0.65f), 0.0f, H_ * 0.45f - W_ * 0.5f, true));
    g.fillRect (0.0f, 0.0f, W_, H_);
    g.setTiledImageFill (tex().grain, 0, 0, 0.14f);
    g.fillRect (0.0f, 0.0f, W_, H_);
    return img;
}

/** A reflective floor from floorY down, drawn over the shared backdrop. */
void drawFloor (Graphics& g, Rectangle<int> page, int floorY, Colour tint)
{
    const float fy = (float) floorY, W_ = (float) page.getWidth(), H_ = (float) page.getHeight(), cx = W_ * 0.5f;
    g.setGradientFill (ColourGradient (Colour (0xe0121520), 0.0f, fy, Colour (0xf005060a), 0.0f, H_, false));
    g.fillRect (0.0f, fy, W_, H_ - fy);
    g.setGradientFill (ColourGradient (tint.withAlpha (0.10f), cx, fy, tint.withAlpha (0.0f), cx + 520.0f, fy, true));
    g.fillRect (0.0f, fy, W_, H_ - fy);
    g.setGradientFill (ColourGradient (goldMid.withAlpha (0.35f), cx, fy, goldMid.withAlpha (0.0f), cx + 540.0f, fy, true));
    g.fillRect (0.0f, fy, W_, 1.0f);
}

/** Page heading: overline, title, description. */
void caption (Graphics& g, int x, int y, const juce::String& over, const juce::String& title, const juce::String& desc)
{
    g.setColour (accent); g.setFont (font (10.0f, W::SemiBold, 0.26f));
    g.drawText (over.toUpperCase(), x, y, 400, 14, juce::Justification::centredLeft);
    g.setGradientFill (goldGrad ({ 0.0f, (float) y + 18.0f, 10.0f, 36.0f }));
    g.setFont (display (32.0f, true, 0.04f));
    g.drawText (title.toUpperCase(), x - 1, y + 16, 520, 40, juce::Justification::centredLeft);
    g.setColour (textDim); g.setFont (font (12.5f, W::Regular));
    g.drawFittedText (desc, x, y + 58, 380, 34, juce::Justification::topLeft, 2, 1.0f);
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

//==============================================================================
// Amp heads
//==============================================================================
namespace
{
struct AmpSkin { const char* name; const char* tag; const char* desc; Colour accent, lamp, plateInk; const char* knob; };
const AmpSkin skins[3] {
    { "PYTHON", "TRIPLE STAGE HIGH GAIN", "Modern high gain. Four cascaded triode stages into a 6L6 power section with no negative feedback.",
      Colour (0xff38d27a), Colour (0xff3dff8a), Colour (0xffe6e8ec), "amp0" },
    { "LYRE", "CLASS A COMBO", "Small-box American voice. Glassy cleans that break up as you dig in, with EL84 sag.",
      Colour (0xffffb35a), Colour (0xffffa53d), Colour (0xff1c1508), "amp1" },
    { "HELIOS", "MASTER VOLUME LEAD", "British-style lead. A cold-clipped preamp into EL34s, tight and forward.",
      Colour (0xffff7a45), Colour (0xffff3b30), Colour (0xfff2d589), "amp2" } };
const char* const ampPrefix[3] { "rect", "blues", "brit" };

void selectAmp (APVTS& s, int i)
{
    setParam (s, "amp_type", (float) i);
    if ((int) s.getRawParameterValue ("cab_type")->load() != ApolloAudioProcessor::kUserCabIndex)
        setParam (s, "cab_type", (float) i);            // matched cabinet follows the amp
}

class AmpHead final : public juce::Component
{
public:
    AmpHead (APVTS& s, int index) : state (s), amp (index)
    {
        static const char* const caps[6] { "Gain", "Bass", "Middle", "Treble", "Presence", "Master" };
        for (int k = 0; k < 6; ++k)
        {
            auto* kn = knobs.add (new Knob (s, juce::String (ampPrefix[amp]) + "_" + suffix[k], caps[k], skins[amp].knob));
            kn->setStyle (skins[amp].knob, skins[amp].plateInk);
            addAndMakeVisible (kn);
        }
        power.getProperties().set ("style", "jewel");
        power.setColour (juce::ToggleButton::tickColourId, skins[amp].lamp);
        power.onStateChange = [this] { repaint(); };
        addChildComponent (power);
        powerAttachment = std::make_unique<APVTS::ButtonAttachment> (s, "amp_on", power);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    void setAmp (int index)        // used by the single-amp page
    {
        amp = index;
        for (int k = 0; k < 6; ++k) { knobs[k]->attach (state, juce::String (ampPrefix[amp]) + "_" + suffix[k]); knobs[k]->setStyle (skins[amp].knob, skins[amp].plateInk); }
        power.setColour (juce::ToggleButton::tickColourId, skins[amp].lamp);
        repaint();
    }
    void setSelected (bool s) { if (s != selected) { selected = s; power.setVisible (s); repaint(); } }
    bool clickToSelect = true;

    void paint (Graphics& g) override
    {
        const float k = (float) getWidth() / 396.0f;
        const auto& sk = skins[amp];
        const auto all = getLocalBounds().toFloat();
        // handle
        const Rectangle<float> hd (all.getCentreX() - 72.0f * k, 0.0f, 144.0f * k, 20.0f * k);
        g.setGradientFill (ColourGradient (Colour (0xff2a2622), 0.0f, hd.getY(), Colour (0xff0d0c0b), 0.0f, hd.getBottom(), false));
        g.fillRoundedRectangle (hd.reduced (12.0f * k, 0.0f), 6.0f * k);
        g.setColour (Colours::white.withAlpha (0.08f)); g.drawRoundedRectangle (hd.reduced (12.0f * k, 0.0f), 6.0f * k, 1.0f);
        for (float ex : { hd.getX(), hd.getRight() - 18.0f * k })
        {
            const Rectangle<float> cap (ex, hd.getY() + 6.0f * k, 18.0f * k, 14.0f * k);
            g.setGradientFill (goldGrad (cap)); g.fillRoundedRectangle (cap, 3.0f * k);
        }
        // shell
        const auto b = all.withTrimmedTop (14.0f * k);
        const float rad = 9.0f * k;
        shadow (g, b, rad, (int) (16 * k), (int) (6 * k), 0.7f);
        if (amp == 0)
        {
            g.setGradientFill (ColourGradient (Colour (0xff222327), 0.0f, b.getY(), Colour (0xff0a0a0b), 0.0f, b.getBottom(), false));
            g.fillRoundedRectangle (b, rad);
            Graphics::ScopedSaveState ss (g);
            Path clip; clip.addRoundedRectangle (b, rad); g.reduceClipRegion (clip);
            const float sx = 12.0f * k, sy = 7.0f * k;       // serpent scales
            for (int row = 0; (float) row * sy < b.getHeight() + sy; ++row)
                for (int col = -1; (float) col * sx < b.getWidth() + sx; ++col)
                {
                    const float px = b.getX() + (float) col * sx + ((row & 1) ? sx * 0.5f : 0.0f), py = b.getY() + (float) row * sy;
                    Path p; p.addCentredArc (px, py, sx * 0.55f, sy * 0.9f, 0.0f, juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi * 3.0f, true);
                    g.setColour (Colours::white.withAlpha (0.05f)); g.strokePath (p, juce::PathStrokeType (0.8f));
                }
            g.setTiledImageFill (tex().grain, 0, 0, 0.6f); g.fillRect (b);
        }
        else if (amp == 1)
        {
            g.setGradientFill (ColourGradient (Colour (0xffece2c8), 0.0f, b.getY(), Colour (0xffb5a37c), 0.0f, b.getBottom(), false));
            g.fillRoundedRectangle (b, rad);
            texture (g, tex().grain, b, rad, 0.6f);
        }
        else
        {
            g.setGradientFill (ColourGradient (Colour (0xff18181b), 0.0f, b.getY(), Colour (0xff050506), 0.0f, b.getBottom(), false));
            g.fillRoundedRectangle (b, rad);
            texture (g, tex().grain, b, rad, 0.8f);
            filigree (g, b.reduced (4.0f * k), goldMid, 300 + amp, 0.28f, k);
        }
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.2f), 0.0f, b.getY(), Colours::transparentWhite, 0.0f, b.getY() + 14.0f * k, false));
        g.fillRoundedRectangle (b.withHeight (24.0f * k), rad);
        g.setColour (Colours::black.withAlpha (0.85f)); g.drawRoundedRectangle (b.reduced (0.5f), rad, 1.2f);
        g.setGradientFill (goldGrad (b)); g.drawRoundedRectangle (b.reduced (4.0f * k), rad * 0.7f, 1.4f * k);

        // front panel
        const auto f = front.toFloat();
        if (amp == 0)
        {
            g.setColour (Colour (0xff0c0d0f)); g.fillRoundedRectangle (f, 4.0f * k);
            Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (f.toNearestInt());
            g.setColour (Colours::white.withAlpha (0.05f));
            for (float x = f.getX() - f.getHeight(); x < f.getRight(); x += 4.0f * k) { g.drawLine (x, f.getBottom(), x + f.getHeight(), f.getY(), 0.8f); g.drawLine (x, f.getY(), x + f.getHeight(), f.getBottom(), 0.8f); }
            glow (g, f.getCentre(), f.getWidth() * 0.45f, sk.accent, 0.14f);
        }
        else if (amp == 1)
        {
            g.setGradientFill (ColourGradient (Colour (0xff6e2722), f.getX(), f.getY(), Colour (0xff3a1210), f.getRight(), f.getBottom(), false));
            g.fillRoundedRectangle (f, 4.0f * k);
            Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (f.toNearestInt());
            g.setColour (Colours::black.withAlpha (0.25f)); for (float y = f.getY(); y < f.getBottom(); y += 3.5f * k) g.fillRect (f.getX(), y, f.getWidth(), 1.0f);
            g.setColour (goldMid.withAlpha (0.14f)); for (float x = f.getX(); x < f.getRight(); x += 3.5f * k) g.fillRect (x, f.getY(), 1.0f, f.getHeight());
            g.setColour (goldMid.withAlpha (0.25f)); for (float y = f.getY() + 9.0f * k; y < f.getBottom(); y += 18.0f * k) g.fillRect (f.getX(), y, f.getWidth(), 1.4f * k);
        }
        else
        {
            g.setColour (Colour (0xff101012)); g.fillRoundedRectangle (f, 4.0f * k);
            Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (f.toNearestInt());
            const auto c = f.getCentre();
            for (int i = 0; i < 48; ++i)
            {
                const float a = (float) i * juce::MathConstants<float>::twoPi / 48.0f;
                g.setColour (goldMid.withAlpha (i % 2 ? 0.05f : 0.10f));
                g.drawLine (c.x + std::cos (a) * 26.0f * k, c.y + std::sin (a) * 26.0f * k, c.x + std::cos (a) * f.getWidth(), c.y + std::sin (a) * f.getWidth(), 1.0f);
            }
            glow (g, c, f.getWidth() * 0.4f, sk.accent, 0.12f);
        }
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.65f), 0.0f, f.getY(), Colours::transparentBlack, 0.0f, f.getY() + 12.0f * k, false));
        g.fillRect (f.withHeight (12.0f * k));
        g.setColour (Colours::black.withAlpha (0.8f)); g.drawRoundedRectangle (f, 4.0f * k, 1.0f);

        // emblem + name
        const auto c = f.getCentre();
        if (amp == 0)       // coiled serpent
        {
            Path sp; sp.startNewSubPath (c.x - 120.0f * k, c.y + 6.0f * k);
            sp.cubicTo (c.x - 80.0f * k, c.y - 22.0f * k, c.x - 40.0f * k, c.y + 26.0f * k, c.x, c.y);
            sp.cubicTo (c.x + 40.0f * k, c.y - 26.0f * k, c.x + 80.0f * k, c.y + 22.0f * k, c.x + 120.0f * k, c.y - 6.0f * k);
            g.setColour (sk.accent.withAlpha (0.35f)); g.strokePath (sp, juce::PathStrokeType (5.0f * k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (sk.accent.withAlpha (0.8f)); g.strokePath (sp, juce::PathStrokeType (1.4f * k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        else if (amp == 1)  // lyre
        {
            const float lw = 20.0f * k, lh = 26.0f * k, top = f.getY() + 8.0f * k;
            Path ly; ly.startNewSubPath (c.x - lw, top); ly.cubicTo (c.x - lw * 1.4f, top + lh * 0.6f, c.x - lw * 0.4f, top + lh, c.x, top + lh);
            ly.cubicTo (c.x + lw * 0.4f, top + lh, c.x + lw * 1.4f, top + lh * 0.6f, c.x + lw, top);
            g.setColour (goldMid); g.strokePath (ly, juce::PathStrokeType (1.6f * k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.drawLine (c.x - lw * 0.9f, top + 4.0f * k, c.x + lw * 0.9f, top + 4.0f * k, 1.4f * k);
            for (int s = -2; s <= 2; ++s) g.drawLine (c.x + (float) s * 3.5f * k, top + 4.0f * k, c.x + (float) s * 2.0f * k, top + lh - 2.0f * k, 0.7f * k);
        }
        else                // sun disc
        {
            g.setGradientFill (goldGrad ({ c.x - 30.0f * k, c.y - 30.0f * k, 60.0f * k, 60.0f * k }));
            g.drawEllipse (c.x - 26.0f * k, c.y - 26.0f * k, 52.0f * k, 52.0f * k, 1.4f * k);
        }
        const auto nameR = Rectangle<float> (f.getX(), c.y - 22.0f * k + (amp == 1 ? 10.0f * k : 0.0f), f.getWidth(), 40.0f * k);
        g.setFont (display ((amp == 1 ? 34.0f : 32.0f) * k, true, 0.12f));
        glowText (g, sk.name, nameR, juce::Justification::centred, sk.accent, 2.0f * k);
        g.setColour (Colours::black.withAlpha (0.7f)); g.drawText (sk.name, nameR.translated (0.0f, 2.0f * k), juce::Justification::centred);
        g.setGradientFill (amp == 0 ? chrome (nameR.reduced (0.0f, 8.0f * k)) : goldGrad (nameR.reduced (0.0f, 8.0f * k)));
        g.drawText (sk.name, nameR, juce::Justification::centred);
        g.setColour (sk.accent.withAlpha (0.85f)); g.setFont (font (6.8f * k, W::SemiBold, 0.42f));
        g.drawText (sk.tag, Rectangle<float> (f.getX(), nameR.getBottom() - 2.0f * k, f.getWidth(), 10.0f * k), juce::Justification::centred);

        // control plate
        const auto p = plate.toFloat();
        if (amp == 0)      g.setGradientFill (ColourGradient (Colour (0xff3b3e45), 0.0f, p.getY(), Colour (0xff17181b), 0.0f, p.getBottom(), false));
        else if (amp == 1) { ColourGradient gg (Colour (0xffeed392), 0.0f, p.getY(), Colour (0xffa07c2c), 0.0f, p.getBottom(), false); gg.addColour (0.4, Colour (0xffd7b25c)); g.setGradientFill (gg); }
        else               g.setGradientFill (ColourGradient (Colour (0xff1e1e21), 0.0f, p.getY(), Colour (0xff09090a), 0.0f, p.getBottom(), false));
        g.fillRoundedRectangle (p, 3.0f * k);
        texture (g, tex().brushed, p, 3.0f * k, 0.45f);
        if (amp == 2) { g.setGradientFill (goldGrad (p)); g.drawRoundedRectangle (p.reduced (2.5f * k), 2.0f * k, 0.9f); }
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.3f), 0.0f, p.getY(), Colours::black.withAlpha (0.5f), 0.0f, p.getBottom(), false));
        g.drawRoundedRectangle (p.reduced (0.5f), 3.0f * k, 1.0f);
        if (! selected)     // unlit lamp
        {
            const auto lc = lampCentre.toFloat();
            const float lr = 6.0f * k;
            g.setGradientFill (chrome ({ lc.x - lr, lc.y - lr, lr * 2, lr * 2 })); g.fillEllipse (lc.x - lr, lc.y - lr, lr * 2, lr * 2);
            g.setColour (sk.lamp.withMultipliedBrightness (0.25f)); g.fillEllipse (lc.x - lr * 0.7f, lc.y - lr * 0.7f, lr * 1.4f, lr * 1.4f);
        }
        // brass corners
        for (int cx = 0; cx < 2; ++cx)
            for (int cy = 0; cy < 2; ++cy)
            {
                const float x0 = cx ? b.getRight() - 16.0f * k : b.getX(), y0 = cy ? b.getBottom() - 16.0f * k : b.getY();
                Path cp; cp.addRoundedRectangle (x0, y0, 16.0f * k, 16.0f * k, 4.0f * k, 4.0f * k, ! cx && ! cy, cx && ! cy, ! cx && cy, cx && cy);
                g.setGradientFill (goldGrad ({ x0, y0, 16.0f * k, 16.0f * k })); g.fillPath (cp);
                g.setColour (Colours::black.withAlpha (0.5f)); g.strokePath (cp, juce::PathStrokeType (0.6f));
            }
    }
    void paintOverChildren (Graphics& g) override
    {
        if (! selected && clickToSelect)
        {
            g.setColour (Colours::black.withAlpha (0.42f));
            g.fillRoundedRectangle (getLocalBounds().toFloat().withTrimmedTop (14.0f * (float) getWidth() / 396.0f), 9.0f * (float) getWidth() / 396.0f);
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (clickToSelect && ! e.mouseWasDraggedSinceMouseDown()) selectAmp (state, amp);
    }
    void resized() override
    {
        const float k = (float) getWidth() / 396.0f;
        auto b = getLocalBounds().withTrimmedTop (juce::roundToInt (14.0f * k));
        auto in = b.reduced (juce::roundToInt (12.0f * k));
        plate = in.removeFromBottom (juce::roundToInt ((float) in.getHeight() * 0.44f));
        in.removeFromBottom (juce::roundToInt (6.0f * k));
        front = in;
        auto kr = plate.reduced (juce::roundToInt (4.0f * k), juce::roundToInt (2.0f * k));
        auto lampArea = kr.removeFromLeft (juce::roundToInt (40.0f * k));
        lampCentre = lampArea.getCentre().withY (lampArea.getY() + juce::roundToInt ((float) lampArea.getHeight() * 0.42f));
        power.setBounds (Rectangle<int> (0, 0, juce::roundToInt (60.0f * k), juce::roundToInt (60.0f * k)).withCentre (lampCentre));
        const int kw = kr.getWidth() / 6;
        for (int i = 0; i < 6; ++i) knobs[i]->setBounds (kr.removeFromLeft (kw));
    }
private:
    static constexpr const char* suffix[6] { "gain", "bass", "mid", "treble", "presence", "master" };
    APVTS& state; int amp; bool selected = false;
    juce::OwnedArray<Knob> knobs; juce::ToggleButton power; std::unique_ptr<APVTS::ButtonAttachment> powerAttachment;
    Rectangle<int> front, plate; juce::Point<int> lampCentre;
};

//==============================================================================
// Pedals
//==============================================================================
/** Compact etched pedal for the rig screen: click the plate to stomp. */
class PedalPlate final : public juce::Component
{
public:
    PedalPlate (APVTS& s, const juce::String& name, const char* onParam, Colour hue_, std::vector<std::pair<juce::String, juce::String>> ks, int seed_)
        : state (s), title (name.toUpperCase()), param (onParam), hue (hue_), seed (seed_)
    {
        for (auto& k : ks)
        {
            auto* kn = knobs.add (new Knob (s, k.first, k.second, "pedal"));
            kn->setStyle ("pedal", Colours::white.withAlpha (0.85f));
            addAndMakeVisible (kn);
        }
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    void paint (Graphics& g) override
    {
        if (! art.isValid() || art.getWidth() != getWidth())
        {
            art = juce::Image (juce::Image::ARGB, getWidth(), getHeight(), true);
            Graphics ag (art);
            const auto b = getLocalBounds().toFloat().reduced (3.0f);
            shadow (ag, b, 9.0f, 12, 5, 0.65f);
            etched (ag, b, 9.0f, hue, seed, 0.9f);
            for (auto pt : { b.getTopLeft().translated (9, 9), b.getTopRight().translated (-9, 9), b.getBottomLeft().translated (9, -9), b.getBottomRight().translated (-9, -9) })
                screw (ag, pt.x, pt.y, 3.0f);
            const auto nameR = Rectangle<float> (b.getX(), b.getBottom() - 42.0f, b.getWidth(), 28.0f);
            ag.setFont (display (16.0f, true, 0.1f));
            glowText (ag, title, nameR, juce::Justification::centred, hue, 1.6f);
            ag.setColour (Colours::white.withAlpha (0.95f)); ag.drawText (title, nameR, juce::Justification::centred);
        }
        g.drawImageAt (art, 0, 0);
        led (g, { 22.0f, 24.0f }, 4.0f, hue.brighter (0.4f), isOn (state, param));
    }
    void paintOverChildren (Graphics& g) override
    {
        if (! isOn (state, param)) { g.setColour (Colours::black.withAlpha (0.22f)); g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (3.0f), 9.0f); }
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 0);
        r.removeFromTop (30);
        auto kr = r.removeFromTop (78);
        const int kw = kr.getWidth() / juce::jmax (1, knobs.size());
        for (auto* k : knobs) k->setBounds (kr.removeFromLeft (kw).reduced (1, 0));
        art = {};
    }
    void mouseUp (const juce::MouseEvent& e) override { if (! e.mouseWasDraggedSinceMouseDown()) { toggle (state, param); repaint(); } }
private:
    APVTS& state; juce::String title, param; Colour hue; int seed; juce::OwnedArray<Knob> knobs; juce::Image art;
};

/** Full-size etched stomp box for the pedal pages. */
class Pedal : public juce::Component
{
public:
    Pedal (APVTS& s, const juce::String& name, const juce::String& sub, const juce::String& model, const char* onParam, Colour col,
           std::vector<std::pair<juce::String, juce::String>> ks, int knobsPerRow, int seed_)
        : title (name.toUpperCase()), subtitle (sub.toUpperCase()), modelNo (model), colour (col), perRow (knobsPerRow), seed (seed_)
    {
        for (auto& k : ks)
        {
            auto* kn = knobs.add (new Knob (s, k.first, k.second, "pedal"));
            kn->setStyle ("pedal", Colours::white.withAlpha (0.88f));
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
        if (! art.isValid() || art.getWidth() != getWidth())
        {
            art = juce::Image (juce::Image::ARGB, getWidth(), getHeight(), true);
            Graphics ag (art);
            ag.setGradientFill (ColourGradient (Colours::black.withAlpha (0.8f), b.getCentreX(), b.getBottom(), Colours::transparentBlack, b.getCentreX() + b.getWidth() * 0.6f, b.getBottom(), true));
            ag.fillEllipse (b.getX() - 10.0f, b.getBottom() - 8.0f, b.getWidth() + 20.0f, 16.0f);
            shadow (ag, b, 14.0f, 18, 8, 0.6f);
            for (float jx : { b.getX() - 6.0f, b.getRight() - 3.0f })
            {
                const Rectangle<float> j (jx, b.getY() + 60.0f, 9.0f, 24.0f);
                ag.setGradientFill (chrome (j)); ag.fillRoundedRectangle (j, 2.0f);
            }
            etched (ag, b, 14.0f, colour, seed, 1.1f);
            for (auto pt : { b.getTopLeft().translated (12, 12), b.getTopRight().translated (-12, 12), b.getBottomLeft().translated (12, -12), b.getBottomRight().translated (-12, -12) })
                screw (ag, pt.x, pt.y, 3.4f);
            ag.setFont (display (title.length() > 7 ? 22.0f : 25.0f, true, 0.1f));
            glowText (ag, title, nameArea.withHeight (30).toFloat(), juce::Justification::centred, colour, 2.0f);
            ag.setColour (Colours::white); ag.drawText (title, nameArea.withHeight (30), juce::Justification::centred);
            const auto subR = nameArea.withTrimmedTop (31).withHeight (13);
            ag.setColour (Colours::white.withAlpha (0.6f)); ag.setFont (font (8.0f, W::SemiBold, 0.36f));
            ag.drawText (subtitle, subR, juce::Justification::centred);
            ag.setColour (Colours::white.withAlpha (0.38f)); ag.setFont (font (7.5f, W::SemiBold, 0.2f));
            ag.drawText (modelNo, Rectangle<float> (b.getRight() - 70.0f, b.getBottom() - 26.0f, 50.0f, 12.0f), juce::Justification::centredRight);
            ag.drawText ("APOLLO", Rectangle<float> (b.getX() + 20.0f, b.getBottom() - 26.0f, 60.0f, 12.0f), juce::Justification::centredLeft);
        }
        g.drawImageAt (art, 0, 0);
        led (g, ledPos, 4.2f, colour.brighter (0.4f), on);
    }
    void paintOverChildren (Graphics& g) override
    {
        if (! foot.getToggleState()) { g.setColour (Colours::black.withAlpha (0.25f)); g.fillRoundedRectangle (body.toFloat(), 14.0f); }
    }
    void resized() override
    {
        body = getLocalBounds().reduced (8, 0).withTrimmedTop (2).withTrimmedBottom (10);
        auto r = body.reduced (14, 0);
        r.removeFromTop (22);
        const int rows = (knobs.size() + perRow - 1) / perRow;
        const int rowH = rows > 1 ? 70 : 82;
        auto kr = r.removeFromTop (rows * rowH);
        int i = 0;
        for (int row = 0; row < rows; ++row)
        {
            auto rr = kr.removeFromTop (rowH);
            const int inRow = juce::jmin (perRow, knobs.size() - i);
            const int cw = juce::jmin (rows > 1 ? 62 : 68, rr.getWidth() / inRow);
            rr = rr.withSizeKeepingCentre (cw * inRow, rr.getHeight());
            for (int k = 0; k < inRow; ++k, ++i) knobs[i]->setBounds (rr.removeFromLeft (cw).reduced (2, 1));
        }
        auto bottom = body.reduced (14, 0);
        bottom.removeFromBottom (26);
        foot.setBounds (bottom.removeFromBottom (64).withSizeKeepingCentre (80, 80));
        bottom.removeFromBottom (2);
        ledPos = { (float) body.getCentreX(), (float) bottom.removeFromBottom (12).getCentreY() };
        bottom.removeFromBottom (10);
        nameArea = bottom.removeFromBottom (44);
        extraArea = Rectangle<int> (r.getX(), r.getY(), r.getWidth(), nameArea.getY() - r.getY()).reduced (0, 2);
        art = {};
    }
    Rectangle<int> extraArea;
protected:
    juce::String title, subtitle, modelNo; Colour colour; int perRow, seed;
    juce::OwnedArray<Knob> knobs; juce::ToggleButton foot; std::unique_ptr<APVTS::ButtonAttachment> footAttachment;
    Rectangle<int> body, nameArea; PointF ledPos; juce::Image art;
};

class DelayPedal final : public Pedal
{
public:
    explicit DelayPedal (APVTS& s)
        : Pedal (s, "Echo", "Stereo Delay", "AP-06", "dly_on", Colour (0xff35cdbb),
                 { { "dly_time", "Time" }, { "dly_fb", "Repeats" }, { "dly_mix", "Mix" }, { "dly_tone", "Tone" } }, 2, 506), state (s)
    {
        ping.setButtonText ("PING PONG");
        ping.setColour (juce::ToggleButton::tickColourId, Colour (0xff35cdbb)); ping.setColour (juce::ToggleButton::textColourId, Colours::white);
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
    juce::OwnedArray<Pedal> items; int pedalW = 222, gap = 22;
    void add (Pedal* p) { addAndMakeVisible (items.add (p)); }
    void resized() override
    {
        const int total = items.size() * pedalW + (items.size() - 1) * gap;
        int x = (getWidth() - total) / 2;
        for (auto* p : items) { p->setBounds (x, 0, pedalW, getHeight()); x += pedalW + gap; }
    }
};

class PedalPage final : public juce::Component
{
public:
    PedalPage (juce::String o, juce::String t, juce::String d, Colour tintColour) : over (o), title (t), desc (d), tint (tintColour)
    {
        addAndMakeVisible (board); addAndMakeVisible (refl);
        refl.setSource (&board, 100);
    }
    void paint (Graphics& g) override
    {
        drawFloor (g, getLocalBounds(), board.getBottom() - 10, tint);
        caption (g, 40, 18, over, title, desc);
    }
    void resized() override
    {
        board.setBounds (0, 112, getWidth(), 362);
        refl.setBounds (0, board.getBottom() - 10, getWidth(), 100);
    }
    PedalBoard board; Reflection refl;
private:
    juce::String over, title, desc; Colour tint;
};

//==============================================================================
// Shared panels
//==============================================================================
void sectionLabel (Graphics& g, const juce::String& s, Rectangle<int> r, Colour c = goldMid)
{
    g.setColour (c); g.setFont (font (9.5f, W::SemiBold, 0.24f));
    g.drawText (s.toUpperCase(), r, juce::Justification::centredLeft);
}

class EqCurve final : public juce::Component
{
public:
    explicit EqCurve (APVTS& s) : state (s) { setRepaintsOnMouseActivity (true); }
    static float xForFreq (float f, float w) { return w * (std::log10 (f / 20.0f) / 3.0f); }
    float yForDb (float db) const { return (float) getHeight() * 0.5f - db / 15.0f * ((float) getHeight() * 0.5f - 8.0f); }
    float dbForY (float y) const { return ((float) getHeight() * 0.5f - y) * 15.0f / ((float) getHeight() * 0.5f - 8.0f); }
    bool showLabels = true;

    void paint (Graphics& g) override
    {
        const float w = (float) getWidth(), h = (float) getHeight();
        const bool on = isOn (state, "eq_on");
        g.setColour (Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
        for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
        { g.setColour (Colours::white.withAlpha (0.045f)); g.fillRect (xForFreq (f, w), 0.0f, 1.0f, h); }
        for (int db : { -12, -6, 0, 6, 12 })
        {
            g.setColour (Colours::white.withAlpha (db == 0 ? 0.12f : 0.045f)); g.fillRect (0.0f, yForDb ((float) db), w, 1.0f);
            if (showLabels) { g.setColour (textFaint); g.setFont (font (9.0f, W::Medium)); g.drawText ((db > 0 ? "+" : "") + juce::String (db), 8, (int) yForDb ((float) db) - 12, 30, 11, juce::Justification::centredLeft); }
        }
        std::array<apollo::Biquad, apollo::GraphicEQ::numBands> bq;
        for (int i = 0; i < apollo::GraphicEQ::numBands; ++i) bq[(size_t) i].setPeak (apollo::GraphicEQ::freqs[(size_t) i], 1.25, gain (i), 48000.0);
        Path curve; const int n = juce::jmax (2, getWidth() / 2);
        for (int k = 0; k <= n; ++k)
        {
            const float x = w * (float) k / (float) n;
            const double f = 20.0 * std::pow (1000.0, (double) x / (double) w), om = 2.0 * apollo::kPi * f / 48000.0;
            const std::complex<double> z1 = std::polar (1.0, -om), z2 = z1 * z1;
            double mag = 1.0;
            for (auto& b : bq) mag *= std::abs ((b.b0 + b.b1 * z1 + b.b2 * z2) / (1.0 + b.a1 * z1 + b.a2 * z2));
            const float y = yForDb ((float) (20.0 * std::log10 (mag)));
            if (k == 0) curve.startNewSubPath (x, y); else curve.lineTo (x, y);
        }
        Path fill (curve); fill.lineTo (w, yForDb (0.0f)); fill.lineTo (0.0f, yForDb (0.0f)); fill.closeSubPath();
        const Colour c = on ? accent : textDim;
        g.setGradientFill (ColourGradient (c.withAlpha (0.3f), 0.0f, 0.0f, c.withAlpha (0.02f), 0.0f, yForDb (0.0f), false)); g.fillPath (fill);
        g.setColour (c.withAlpha (0.35f)); g.strokePath (curve, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (c); g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const float nr = showLabels ? 6.0f : 4.0f;
        for (int i = 0; i < apollo::GraphicEQ::numBands; ++i)
        {
            const PointF p (xForFreq (apollo::GraphicEQ::freqs[(size_t) i], w), yForDb (gain (i)));
            const bool hot = i == dragBand || (isMouseOver() && i == nearest (getMouseXYRelative().toFloat().x));
            if (hot) glow (g, p, 16.0f, c, 0.45f);
            g.setColour (Colour (0xff15171c)); g.fillEllipse (p.x - nr, p.y - nr, nr * 2, nr * 2);
            g.setColour (c); g.drawEllipse (p.x - nr, p.y - nr, nr * 2, nr * 2, 1.8f);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override { dragBand = nearest (e.position.x); if (auto* prm = state.getParameter (id (dragBand))) prm->beginChangeGesture(); mouseDrag (e); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragBand < 0) return;
        if (auto* prm = state.getParameter (id (dragBand))) prm->setValueNotifyingHost (prm->convertTo0to1 (juce::jlimit (-12.0f, 12.0f, dbForY (e.position.y))));
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override { if (auto* prm = state.getParameter (id (dragBand))) prm->endChangeGesture(); dragBand = -1; }
    void mouseDoubleClick (const juce::MouseEvent& e) override { setParam (state, id (nearest (e.position.x)), 0.0f); }
private:
    static juce::String id (int i) { return "eq_b" + juce::String (juce::jmax (0, i)); }
    float gain (int i) const { return state.getRawParameterValue (id (i))->load(); }
    int nearest (float x) const
    {
        int best = 0; float bd = 1.0e9f;
        for (int i = 0; i < apollo::GraphicEQ::numBands; ++i)
        { const float d = std::abs (xForFreq (apollo::GraphicEQ::freqs[(size_t) i], (float) getWidth()) - x); if (d < bd) { bd = d; best = i; } }
        return best;
    }
    APVTS& state; int dragBand = -1;
};

/** The Apollo mark: a gold "A" over a radiant star. */
void apolloMark (Graphics& g, PointF c, float size, float glowAlpha)
{
    glow (g, c, size * 1.6f, accent, glowAlpha);
    for (int i = 0; i < 8; ++i)
    {
        const float a = (float) i * juce::MathConstants<float>::pi / 4.0f, len = size * (i % 2 ? 0.55f : 1.05f);
        Path ray; ray.startNewSubPath (c.x + std::cos (a + 0.09f) * size * 0.12f, c.y + std::sin (a + 0.09f) * size * 0.12f);
        ray.lineTo (c.x + std::cos (a) * len, c.y + std::sin (a) * len);
        ray.lineTo (c.x + std::cos (a - 0.09f) * size * 0.12f, c.y + std::sin (a - 0.09f) * size * 0.12f); ray.closeSubPath();
        g.setGradientFill (goldGrad ({ c.x - size, c.y - size, size * 2, size * 2 })); g.fillPath (ray);
    }
    Path a; a.startNewSubPath (c.x - size * 0.5f, c.y + size * 0.55f); a.lineTo (c.x, c.y - size * 0.6f); a.lineTo (c.x + size * 0.5f, c.y + size * 0.55f);
    g.setColour (Colour (0xff0c0d10)); g.strokePath (a, juce::PathStrokeType (size * 0.22f, juce::PathStrokeType::mitered, juce::PathStrokeType::square));
    g.setGradientFill (goldGrad ({ c.x - size, c.y - size, size * 2, size * 2 }));
    g.strokePath (a, juce::PathStrokeType (size * 0.12f, juce::PathStrokeType::mitered, juce::PathStrokeType::square));
    g.fillRect (c.x - size * 0.24f, c.y + size * 0.12f, size * 0.48f, size * 0.09f);
}

//==============================================================================
// Rig (main screen)
//==============================================================================
class CabStrip final : public juce::Component
{
public:
    explicit CabStrip (ApolloAudioProcessor& p) : proc (p), curve (p.apvts),
        loCut (p.apvts, "cab_locut", "Low Cut", "ring"), hiCut (p.apvts, "cab_hicut", "High Cut", "ring"), level (p.apvts, "cab_level", "Level", "ring")
    {
        auto& s = p.apvts;
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter ("cab_type"))) type.addItemList (c->choices, 1);
        addAndMakeVisible (type);
        typeAtt = std::make_unique<APVTS::ComboBoxAttachment> (s, "cab_type", type);
        loadIR.setButtonText ("LOAD IR");
        loadIR.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> ("Load an impulse response (WAV / AIFF)", juce::File(), "*.wav;*.aif;*.aiff");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc) { const auto f = fc.getResult(); if (f.existsAsFile()) { proc.loadUserIR (f); repaint(); } });
        };
        addAndMakeVisible (loadIR);
        for (auto* k : { &loCut, &hiCut, &level }) addAndMakeVisible (k);
        cabOn.setColour (juce::ToggleButton::tickColourId, accent); addAndMakeVisible (cabOn);
        cabAtt = std::make_unique<APVTS::ButtonAttachment> (s, "cab_on", cabOn);
        eqOn.setColour (juce::ToggleButton::tickColourId, accent); addAndMakeVisible (eqOn);
        eqAtt = std::make_unique<APVTS::ButtonAttachment> (s, "eq_on", eqOn);
        cabOn.onStateChange = [this] { repaint(); };
        eqOn.onStateChange = [this] { curve.repaint(); };
        curve.showLabels = false;
        addAndMakeVisible (curve);
    }
    void paint (Graphics& g) override
    {
        if (! art.isValid() || art.getWidth() != getWidth())
        {
            art = juce::Image (juce::Image::ARGB, getWidth(), getHeight(), true);
            Graphics ag (art);
            ornatePanel (ag, left.toFloat(), 10.0f, 11);
            ornatePanel (ag, right.toFloat(), 10.0f, 12);
            // cabinet grille
            const auto gr = grille.toFloat();
            shadow (ag, gr, 10.0f, 18, 6, 0.7f);
            ag.setGradientFill (ColourGradient (Colour (0xff1a1a1d), 0.0f, gr.getY(), Colour (0xff070708), 0.0f, gr.getBottom(), false));
            ag.fillRoundedRectangle (gr, 10.0f);
            texture (ag, tex().grain, gr, 10.0f, 0.9f);
            const auto mesh = gr.reduced (14.0f);
            {
                Graphics::ScopedSaveState ss (ag);
                ag.reduceClipRegion (mesh.toNearestInt());
                ag.setColour (Colour (0xff0b0b0d)); ag.fillRect (mesh);
                ag.setColour (Colours::white.withAlpha (0.055f));
                for (float x = mesh.getX() - mesh.getHeight(); x < mesh.getRight(); x += 4.0f) { ag.drawLine (x, mesh.getBottom(), x + mesh.getHeight(), mesh.getY(), 0.8f); ag.drawLine (x, mesh.getY(), x + mesh.getHeight(), mesh.getBottom(), 0.8f); }
                ag.setGradientFill (ColourGradient (Colour (0xff7fb0ff).withAlpha (0.08f), mesh.getCentreX(), mesh.getY(), Colours::black.withAlpha (0.5f), mesh.getX(), mesh.getBottom() + 60.0f, true));
                ag.fillRect (mesh);
            }
            ag.setGradientFill (goldGrad (mesh)); ag.drawRoundedRectangle (mesh.expanded (3.0f), 5.0f, 1.4f);
            ag.setColour (Colours::black.withAlpha (0.85f)); ag.drawRoundedRectangle (gr.reduced (0.5f), 10.0f, 1.2f);
            apolloMark (ag, { mesh.getCentreX(), mesh.getCentreY() - 10.0f }, 46.0f, 0.18f);
            sectionLabel (ag, "Cabinet", left.reduced (18, 0).withY (left.getY() + 14).withHeight (14));
            sectionLabel (ag, "EQ", right.reduced (18, 0).withY (right.getY() + 14).withHeight (14));
        }
        g.drawImageAt (art, 0, 0);
        const auto mesh = grille.toFloat().reduced (14.0f);
        g.setColour (goldMid.withAlpha (0.9f)); g.setFont (font (9.5f, W::SemiBold, 0.34f));
        g.drawText (type.getText().toUpperCase(), Rectangle<float> (mesh.getX(), mesh.getCentreY() + 46.0f, mesh.getWidth(), 14.0f), juce::Justification::centred);
        if (! isOn (proc.apvts, "cab_on")) { g.setColour (Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (grille.toFloat(), 10.0f); }
    }
    void resized() override
    {
        const int sideW = 292;
        left = { 0, 0, sideW, getHeight() };
        right = { getWidth() - sideW, 0, sideW, getHeight() };
        grille = { sideW + 12, 0, getWidth() - 2 * sideW - 24, getHeight() };
        auto l = left.reduced (18, 12);
        cabOn.setBounds (l.getRight() - 36, l.getY() - 2, 36, 22);
        l.removeFromTop (22);
        type.setBounds (l.removeFromTop (28)); l.removeFromTop (4);
        auto kr = l.removeFromTop (78);
        auto kb = kr.removeFromLeft (172); const int kw = kb.getWidth() / 2;
        loCut.setBounds (kb.removeFromLeft (kw)); hiCut.setBounds (kb);
        level.setBounds (kr.withTrimmedLeft (4));
        loadIR.setBounds (l.removeFromTop (26).withTrimmedTop (2));
        auto r = right.reduced (18, 12);
        eqOn.setBounds (r.getRight() - 36, r.getY() - 2, 36, 22);
        r.removeFromTop (24);
        curve.setBounds (r);
        art = {};
    }
private:
    ApolloAudioProcessor& proc; EqCurve curve;
    juce::ComboBox type; std::unique_ptr<APVTS::ComboBoxAttachment> typeAtt;
    juce::TextButton loadIR; Knob loCut, hiCut, level;
    juce::ToggleButton cabOn, eqOn; std::unique_ptr<APVTS::ButtonAttachment> cabAtt, eqAtt;
    std::unique_ptr<juce::FileChooser> chooser;
    Rectangle<int> left, right, grille; juce::Image art;
};

class RigPage final : public juce::Component
{
public:
    explicit RigPage (ApolloAudioProcessor& p) : state (p.apvts), cab (p)
    {
        auto& s = p.apvts;
        for (int i = 0; i < 3; ++i) addAndMakeVisible (heads.add (new AmpHead (s, i)));
        addAndMakeVisible (cab);
        auto add = [&] (const char* n, const char* prm, Colour c, std::vector<std::pair<juce::String, juce::String>> ks, int seed)
        { addAndMakeVisible (plates.add (new PedalPlate (s, n, prm, c, std::move (ks), seed))); };
        add ("Voicer",  "mv_on",   Colour (0xffa47cf0), { { "mv1_semi", "Interval" }, { "mv1_level", "Voice" }, { "mv_dry", "Dry" } }, 101);
        add ("Squeeze", "comp_on", Colour (0xffff5a48), { { "comp_thresh", "Sustain" }, { "comp_ratio", "Ratio" }, { "comp_makeup", "Level" } }, 102);
        add ("Green",   "od1_on",  Colour (0xff3fcf6a), { { "od1_drive", "Drive" }, { "od1_tone", "Tone" }, { "od1_level", "Level" } }, 103);
        add ("Gold",    "od2_on",  Colour (0xffe6b23e), { { "od2_gain", "Gain" }, { "od2_treble", "Treble" }, { "od2_level", "Output" } }, 104);
        add ("Shimmer", "cho_on",  Colour (0xff3fa8ff), { { "cho_rate", "Rate" }, { "cho_depth", "Depth" }, { "cho_mix", "Mix" } }, 105);
        add ("Echo",    "dly_on",  Colour (0xff35cdbb), { { "dly_time", "Time" }, { "dly_fb", "Repeats" }, { "dly_mix", "Mix" } }, 106);
        add ("Hall",    "rev_on",  Colour (0xffb06cff), { { "rev_decay", "Decay" }, { "rev_tone", "Tone" }, { "rev_mix", "Mix" } }, 107);
        setAmp ((int) s.getRawParameterValue ("amp_type")->load());
    }
    void setAmp (int a) { activeAmp = juce::jlimit (0, 2, a); for (int i = 0; i < 3; ++i) heads[i]->setSelected (i == activeAmp); repaint(); }
    void paint (Graphics& g) override
    {
        const auto hb = heads[activeAmp]->getBounds().toFloat();
        glow (g, { hb.getCentreX(), hb.getCentreY() + 20.0f }, hb.getWidth() * 0.62f, skins[activeAmp].accent, 0.20f);
        g.setGradientFill (goldGrad (hb)); g.fillRoundedRectangle (hb.getCentreX() - 40.0f, hb.getBottom() + 3.0f, 80.0f, 2.0f, 1.0f);
        // a stage shelf under the heads
        const float sy = (float) heads[0]->getBottom() + 1.0f;
        g.setGradientFill (ColourGradient (Colour (0xff1b1c21), 0.0f, sy, Colour (0xff0b0b0d), 0.0f, sy + 6.0f, false));
        g.fillRect (16.0f, sy, (float) getWidth() - 32.0f, 6.0f);
        g.setGradientFill (ColourGradient (goldMid.withAlpha (0.6f), (float) getWidth() * 0.5f, sy, goldMid.withAlpha (0.0f), (float) getWidth() * 0.5f + 600.0f, sy, true));
        g.fillRect (16.0f, sy, (float) getWidth() - 32.0f, 1.0f);
    }
    void resized() override
    {
        const int hw = 396, gap = (getWidth() - 48 - 3 * hw) / 2;
        for (int i = 0; i < 3; ++i) heads[i]->setBounds (24 + i * (hw + gap), 8, hw, 182);
        cab.setBounds (24, 200, getWidth() - 48, 180);
        const int pw = (getWidth() - 48 - 6 * 8) / 7;
        for (int i = 0; i < plates.size(); ++i) plates[i]->setBounds (24 + i * (pw + 8), 392, pw, 188);
    }
    void refreshState() { for (auto* p : plates) p->repaint(); cab.repaint(); }
private:
    APVTS& state; juce::OwnedArray<AmpHead> heads; CabStrip cab; juce::OwnedArray<PedalPlate> plates; int activeAmp = 0;
};

//==============================================================================
// Detail pages
//==============================================================================
class AmpPage final : public juce::Component
{
public:
    explicit AmpPage (APVTS& s) : state (s), head (s, 0)
    {
        for (int i = 0; i < 3; ++i)
        {
            auto* b = select.add (new juce::TextButton (skins[i].name));
            b->onClick = [this, i] { selectAmp (state, i); };
            addAndMakeVisible (b);
        }
        head.clickToSelect = false; head.setSelected (true);
        addAndMakeVisible (head); addAndMakeVisible (refl);
        refl.setSource (&head, 110);
        setAmp ((int) s.getRawParameterValue ("amp_type")->load());
    }
    void setAmp (int a)
    {
        a = juce::jlimit (0, 2, a);
        if (a == amp) return;
        amp = a; head.setAmp (a);
        for (int i = 0; i < 3; ++i) select[i]->setToggleState (i == a, juce::dontSendNotification);
        repaint();
    }
    void paint (Graphics& g) override
    {
        drawFloor (g, getLocalBounds(), head.getBottom(), skins[amp].accent);
        const auto hb = head.getBounds().toFloat();
        glow (g, hb.getCentre(), hb.getWidth() * 0.6f, skins[amp].accent, 0.14f);
        caption (g, 40, 18, "Amplifier", skins[amp].name, skins[amp].desc);
        g.setColour (Colours::black.withAlpha (0.4f)); g.fillRoundedRectangle (tray.toFloat(), (float) tray.getHeight() * 0.5f);
        g.setGradientFill (goldGrad (tray.toFloat())); g.drawRoundedRectangle (tray.toFloat().reduced (0.5f), (float) tray.getHeight() * 0.5f, 0.8f);
    }
    void resized() override
    {
        tray = Rectangle<int> (getWidth() - 40 - 360, 26, 360, 36);
        auto sel = tray.reduced (3); const int sw = sel.getWidth() / 3;
        for (int i = 0; i < 3; ++i) select[i]->setBounds (sel.removeFromLeft (sw));
        head.setBounds (Rectangle<int> (0, 104, 792, 364).withX ((getWidth() - 792) / 2));
        refl.setBounds (head.getX(), head.getBottom() + 2, head.getWidth(), 110);
    }
    Reflection refl;
private:
    APVTS& state; AmpHead head; int amp = -1;
    juce::OwnedArray<juce::TextButton> select; Rectangle<int> tray;
};

class CabUnit final : public juce::Component
{
public:
    explicit CabUnit (ApolloAudioProcessor& p) : proc (p) {}
    void paint (Graphics& g) override
    {
        const int t = (int) proc.apvts.getRawParameterValue ("cab_type")->load();
        const auto c = getLocalBounds().toFloat();
        const bool cream = t == 1;
        const Colour tolex = cream ? Colour (0xffe2d6b8) : Colour (0xff111113);
        g.setGradientFill (ColourGradient (tolex.brighter (cream ? 0.05f : 0.22f), 0.0f, 0.0f, tolex.darker (0.45f), 0.0f, c.getBottom(), false));
        g.fillRoundedRectangle (c, 16.0f);
        texture (g, tex().grain, c, 16.0f, cream ? 0.55f : 0.9f);
        if (t == 2) filigree (g, c.reduced (6.0f), goldMid, 77, 0.25f);
        g.setColour (Colours::black.withAlpha (0.85f)); g.drawRoundedRectangle (c.reduced (0.5f), 16.0f, 1.2f);
        g.setGradientFill (goldGrad (c)); g.drawRoundedRectangle (c.reduced (6.0f), 12.0f, 1.4f);
        const auto in = c.reduced (24.0f);
        const Colour cloth = cream ? Colour (0xff5e2220) : Colour (0xff0d0d0f);
        g.setColour (cloth); g.fillRoundedRectangle (in, 6.0f);
        {
            Graphics::ScopedSaveState ss (g);
            Path clip; clip.addRoundedRectangle (in, 6.0f); g.reduceClipRegion (clip);
            const int n = (t == 1) ? 1 : (t == 3 ? 0 : 2);
            for (int row = 0; row < n; ++row)
                for (int col = 0; col < n; ++col)
                {
                    const float cw = in.getWidth() / (float) n, ch = in.getHeight() / (float) n;
                    const float d = juce::jmin (cw, ch) * (n == 1 ? 0.74f : 0.88f);
                    const PointF ctr (in.getX() + cw * ((float) col + 0.5f), in.getY() + ch * ((float) row + 0.5f));
                    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.03f), ctr.x, ctr.y, Colours::black.withAlpha (0.6f), ctr.x + d * 0.5f, ctr.y, true));
                    g.fillEllipse (ctr.x - d / 2, ctr.y - d / 2, d, d);
                    g.setColour (Colours::white.withAlpha (0.05f)); g.drawEllipse (ctr.x - d / 2, ctr.y - d / 2, d, d, 3.0f);
                    g.setColour (Colours::black.withAlpha (0.7f)); g.fillEllipse (ctr.x - d * 0.16f, ctr.y - d * 0.16f, d * 0.32f, d * 0.32f);
                }
            const float step = 4.0f;
            g.setColour ((cream ? goldMid : Colours::white).withAlpha (cream ? 0.14f : 0.05f));
            for (float x = in.getX() - in.getHeight(); x < in.getRight(); x += step) { g.drawLine (x, in.getBottom(), x + in.getHeight(), in.getY(), 0.8f); g.drawLine (x, in.getY(), x + in.getHeight(), in.getBottom(), 0.8f); }
            g.setGradientFill (ColourGradient (Colour (0xff7fb0ff).withAlpha (0.08f), in.getCentreX(), in.getY() - 30.0f, Colours::black.withAlpha (0.45f), in.getX(), in.getBottom() + 40.0f, true));
            g.fillRect (in);
            if (n == 0) { g.setColour (text.withAlpha (0.85f)); g.setFont (display (18.0f, true, 0.2f)); g.drawText ("USER IR", in, juce::Justification::centred); }
        }
        g.setColour (Colours::black.withAlpha (0.8f)); g.drawRoundedRectangle (in, 6.0f, 1.2f);
        apolloMark (g, { c.getCentreX(), in.getBottom() - 26.0f }, 14.0f, 0.1f);
        if (! isOn (proc.apvts, "cab_on")) { g.setColour (Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (c, 16.0f); }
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
        irName.setFont (font (12.0f)); irName.setColour (juce::Label::textColourId, textDim); irName.setMinimumHorizontalScale (0.7f);
        addAndMakeVisible (irName);
        power.setColour (juce::ToggleButton::tickColourId, accent);
        power.onStateChange = [this] { unit.repaint(); };
        addAndMakeVisible (power);
        powerAttachment = std::make_unique<APVTS::ButtonAttachment> (pr.apvts, "cab_on", power);
        for (auto* k : { &loCut, &hiCut, &level }) addAndMakeVisible (k);
        addAndMakeVisible (unit); addAndMakeVisible (refl);
        refl.setSource (&unit, 100);
        refresh();
    }
    void refresh() { irName.setText (proc.getUserIRName(), juce::dontSendNotification); unit.repaint(); repaint(); }
    void paint (Graphics& g) override
    {
        drawFloor (g, getLocalBounds(), unit.getBottom(), Colour (0xff7fb0ff));
        caption (g, 40, 18, "Cabinet", "Cabinet", "Matched speaker cabinets, or load your own impulse response.");
        ornatePanel (g, side.toFloat(), 12.0f, 21);
        auto s = side.reduced (24, 20);
        g.setColour (text); g.setFont (display (16.0f, true, 0.08f));
        g.drawText ("SPEAKER", s.removeFromTop (26), juce::Justification::centredLeft);
        sectionLabel (g, "Model", type.getBounds().translated (0, -20).withHeight (16));
        sectionLabel (g, "Impulse response", load.getBounds().translated (0, -20).withHeight (16).withWidth (200));
        sectionLabel (g, "Tone", Rectangle<int> (side.getX() + 24, loCut.getY() - 22, 200, 16));
    }
    void resized() override
    {
        unit.setBounds (250, 104, 360, 360);
        refl.setBounds (unit.getX(), unit.getBottom() + 2, unit.getWidth(), 100);
        side = Rectangle<int> (680, 112, 360, 340);
        auto s = side.reduced (24, 20);
        auto head = s.removeFromTop (26); power.setBounds (head.removeFromRight (40));
        s.removeFromTop (30);
        type.setBounds (s.removeFromTop (32)); s.removeFromTop (32);
        auto row = s.removeFromTop (30); load.setBounds (row.removeFromLeft (96)); row.removeFromLeft (12); irName.setBounds (row);
        s.removeFromTop (46);
        auto kr = s.removeFromTop (92); const int kw = kr.getWidth() / 3;
        for (auto* k : { &loCut, &hiCut, &level }) k->setBounds (kr.removeFromLeft (kw).withSizeKeepingCentre (76, 92));
    }
    Reflection refl;
private:
    ApolloAudioProcessor& proc; CabUnit unit;
    juce::ComboBox type; std::unique_ptr<APVTS::ComboBoxAttachment> typeAttachment;
    juce::TextButton load; juce::Label irName; juce::ToggleButton power; std::unique_ptr<APVTS::ButtonAttachment> powerAttachment;
    Knob loCut, hiCut, level; std::unique_ptr<juce::FileChooser> chooser; Rectangle<int> side;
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
        caption (g, 40, 18, "Equaliser", "Graphic EQ", "Nine bands of 12 dB after the cabinet. Drag the curve or the faders.");
        ornatePanel (g, panel.toFloat(), 14.0f, 31);
        g.setColour (text); g.setFont (display (16.0f, true, 0.08f));
        g.drawText ("RESPONSE", panel.getX() + 26, panel.getY() + 20, 200, 26, juce::Justification::centredLeft);
        static const char* const labels[9] { "62", "125", "250", "500", "1k", "2k", "4k", "8k", "16k" };
        g.setFont (font (10.0f, W::SemiBold, 0.06f)); g.setColour (isOn (state, "eq_on") ? goldMid : textDim);
        for (int i = 0; i < sliders.size(); ++i)
            g.drawText (labels[i], sliders[i]->getX() - 10, sliders[i]->getBottom() + 6, sliders[i]->getWidth() + 20, 14, juce::Justification::centred);
    }
    void resized() override
    {
        panel = Rectangle<int> (90, 106, getWidth() - 180, 450);
        auto r = panel.reduced (26, 20);
        auto head = r.removeFromTop (26);
        power.setBounds (head.removeFromRight (40)); head.removeFromRight (12); flat.setBounds (head.removeFromRight (64).reduced (0, 1));
        r.removeFromTop (14);
        curve.setBounds (r.removeFromTop (180));
        r.removeFromTop (16); r.removeFromBottom (24);
        const int w = r.getWidth() / sliders.size();
        for (auto* s : sliders) s->setBounds (r.removeFromLeft (w).withSizeKeepingCentre (40, r.getHeight()));
    }
private:
    APVTS& state; EqCurve curve;
    juce::OwnedArray<juce::Slider> sliders; juce::OwnedArray<APVTS::SliderAttachment> atts;
    juce::ToggleButton power; std::unique_ptr<APVTS::ButtonAttachment> powerAttachment; juce::TextButton flat; Rectangle<int> panel;
};

//==============================================================================
// Header widgets
//==============================================================================
class IconButton final : public juce::Button
{
public:
    enum Icon { prev, next, dots };
    IconButton (Icon i) : juce::Button ({}), icon (i) {}
    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (r, 6.0f);
        g.setColour (Colours::white.withAlpha (down ? 0.16f : (over ? 0.1f : 0.0f))); g.fillRoundedRectangle (r, 6.0f);
        g.setGradientFill (goldGrad (r)); g.drawRoundedRectangle (r, 6.0f, 0.8f);
        const auto c = r.getCentre();
        g.setColour (over ? ui::text : ui::textDim.brighter (0.2f));
        Path p;
        if (icon == prev)      { p.startNewSubPath (c.x + 2.5f, c.y - 5.0f); p.lineTo (c.x - 2.5f, c.y); p.lineTo (c.x + 2.5f, c.y + 5.0f); }
        else if (icon == next) { p.startNewSubPath (c.x - 2.5f, c.y - 5.0f); p.lineTo (c.x + 2.5f, c.y); p.lineTo (c.x - 2.5f, c.y + 5.0f); }
        else { for (int i = -1; i <= 1; ++i) g.fillEllipse (c.x + (float) i * 5.5f - 1.6f, c.y - 1.6f, 3.2f, 3.2f); return; }
        g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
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
        g.setColour (text); g.setFont (display (15.0f, true, 0.08f)); g.drawText ("SETTINGS", 0, 0, 200, 22, juce::Justification::centredLeft);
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

class TabBar final : public juce::Component
{
public:
    juce::StringArray names { "RIG", "AMP", "PEDALS", "CAB", "EQ", "FX" };
    std::function<void (int)> onSelect;
    int active = 0;
    void paint (Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setGradientFill (ColourGradient (Colour (0xf0141519), 0.0f, r.getY(), Colour (0xf00a0a0c), 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, 6.0f);
        g.setGradientFill (goldGrad (r)); g.drawRoundedRectangle (r, 6.0f, 1.0f);
        const float w = r.getWidth() / (float) names.size();
        for (int i = 0; i < names.size(); ++i)
        {
            const auto cell = Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight());
            if (i > 0) { g.setColour (goldMid.withAlpha (0.25f)); g.fillRect (cell.getX(), cell.getY() + 8.0f, 1.0f, cell.getHeight() - 16.0f); }
            const bool on = i == active, hot = i == hover;
            g.setFont (font (11.0f, W::SemiBold, 0.18f));
            if (on)
            {
                glow (g, { cell.getCentreX(), cell.getBottom() }, w * 0.5f, accent, 0.35f);
                g.setGradientFill (goldGrad (cell.reduced (0.0f, 8.0f)));
            }
            else g.setColour (hot ? ui::text : ui::textDim.brighter (0.15f));
            g.drawText (names[i], cell, juce::Justification::centred);
        }
    }
    void mouseMove (const juce::MouseEvent& e) override { const int h = cellAt (e.position.x); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override { const int i = cellAt (e.position.x); if (i >= 0 && onSelect) onSelect (i); }
private:
    int cellAt (float x) const { const int i = (int) (x / ((float) getWidth() / (float) names.size())); return juce::isPositiveAndBelow (i, names.size()) ? i : -1; }
    int hover = -1;
};
} // namespace

//==============================================================================
class ApolloAudioProcessorEditor::Content final : public juce::Component
{
public:
    static constexpr int topH = 172;

    explicit Content (ApolloAudioProcessor& pr)
        : proc (pr), rig (pr), amp (pr.apvts),
          pedals ("Pre", "Pedals", "Harmony, compression and two overdrives in front of the amp.", Colour (0xffa47cf0)),
          cab (pr), eq (pr.apvts),
          fx ("Post", "Effects", "Stereo chorus, delay and reverb after the cabinet.", Colour (0xff3fa8ff)),
          inKnob (pr.apvts, "in_gain", "", "ring"), outKnob (pr.apvts, "out_gain", "", "ring"),
          prev (IconButton::prev), next (IconButton::next), more (IconButton::dots)
    {
        auto& s = pr.apvts;
        pedals.board.add (new Pedal (s, "Voicer", "Harmony", "AP-01", "mv_on", Colour (0xffa47cf0),
                                     { { "mv_dry", "Dry" }, { "mv1_semi", "Voice 1" }, { "mv1_level", "Level 1" }, { "mv2_semi", "Voice 2" }, { "mv2_level", "Level 2" } }, 3, 501));
        pedals.board.add (new Pedal (s, "Squeeze", "Compressor", "AP-02", "comp_on", Colour (0xffff5a48),
                                     { { "comp_thresh", "Thresh" }, { "comp_ratio", "Ratio" }, { "comp_makeup", "Level" }, { "comp_attack", "Attack" }, { "comp_release", "Release" }, { "comp_mix", "Blend" } }, 3, 502));
        pedals.board.add (new Pedal (s, "Green", "Overdrive", "AP-03", "od1_on", Colour (0xff3fcf6a), { { "od1_drive", "Drive" }, { "od1_tone", "Tone" }, { "od1_level", "Level" } }, 3, 503));
        pedals.board.add (new Pedal (s, "Gold", "Transparent Drive", "AP-04", "od2_on", Colour (0xffe6b23e), { { "od2_gain", "Gain" }, { "od2_treble", "Treble" }, { "od2_level", "Output" } }, 3, 504));
        fx.board.pedalW = 236; fx.board.gap = 40;
        fx.board.add (new Pedal (s, "Shimmer", "Stereo Chorus", "AP-05", "cho_on", Colour (0xff3fa8ff), { { "cho_rate", "Rate" }, { "cho_depth", "Depth" }, { "cho_mix", "Mix" } }, 3, 505));
        fx.board.add (new DelayPedal (s));
        fx.board.add (new Pedal (s, "Hall", "Reverb", "AP-07", "rev_on", Colour (0xffb06cff), { { "rev_decay", "Decay" }, { "rev_tone", "Tone" }, { "rev_mix", "Mix" } }, 3, 507));

        pages = { &rig, &amp, &pedals, &cab, &eq, &fx };
        for (auto* p : pages) addChildComponent (p);
        reflections = { nullptr, &amp.refl, &pedals.refl, &cab.refl, nullptr, &fx.refl };

        tabs.onSelect = [this] (int i) { showPage (i, true); };
        addAndMakeVisible (tabs);

        const auto& fp = ApolloAudioProcessor::getFactoryPresets();
        presetName = fp[(size_t) juce::jlimit (0, (int) fp.size() - 1, proc.getCurrentProgram())].name;
        prev.onClick = [this] { stepPreset (-1); }; next.onClick = [this] { stepPreset (1); };
        more.onClick = [this] { showMoreMenu(); };
        for (auto* b : { &prev, &next, &more }) addAndMakeVisible (b);
        for (auto* k : { &inKnob, &outKnob }) addAndMakeVisible (k);

        setSize (ApolloAudioProcessorEditor::baseW, ApolloAudioProcessorEditor::baseH);
        showPage (0, false);
    }

    void showPage (int i, bool animate)
    {
        if (i == page) return;
        auto& anim = juce::Desktop::getInstance().getAnimator();
        const int dir = i > page ? 1 : -1;
        for (int k = 0; k < (int) pages.size(); ++k)
            if (k != i && pages[(size_t) k]->isVisible())
            {
                if (animate) anim.animateComponent (pages[(size_t) k], stage.translated (-dir * 30, 0), 0.0f, 180, true, 1.0, 1.0);
                pages[(size_t) k]->setVisible (false);
            }
        page = i; tabs.active = i; tabs.repaint();
        auto* p = pages[(size_t) i];
        anim.cancelAnimation (p, false);
        if (animate) { p->setBounds (stage.translated (dir * 30, 0)); p->setAlpha (0.0f); p->setVisible (true); anim.animateComponent (p, stage, 1.0f, 260, false, 2.0, 0.0); }
        else         { p->setBounds (stage); p->setAlpha (1.0f); p->setVisible (true); }
        reflDirty = true;
    }

    void tick()
    {
        auto& s = proc.apvts;
        const int a = (int) s.getRawParameterValue ("amp_type")->load();
        if (a != lastAmp) { lastAmp = a; rig.setAmp (a); amp.setAmp (a); reflDirty = true; }
        const int c = (int) s.getRawParameterValue ("cab_type")->load();
        if (c != lastCab) { lastCab = c; cab.refresh(); reflDirty = true; }
        double h = 0.0; int n = 0;
        for (auto* prm : proc.getParameters()) h += (double) prm->getValue() * (double) (++n * 7919 % 1009);
        if (h != lastHash) { lastHash = h; reflDirty = true; rig.refreshState(); if (page == 4) eq.repaint(); repaint (ioText); }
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
        if (! backdrop.isValid()) { backdrop = renderBackdrop (getWidth(), getHeight()); renderHeader(); }
        g.drawImageAt (backdrop, 0, 0);
        g.drawImageAt (header, 0, 0);
        g.setColour (text); g.setFont (font (14.0f, W::Medium));
        g.drawText (presetName, presetArea.reduced (16, 0).withTrimmedRight (20), juce::Justification::centredLeft);
        Path ar; const float ax = (float) presetArea.getRight() - 18.0f, ay = (float) presetArea.getCentreY();
        ar.startNewSubPath (ax - 4.0f, ay - 2.0f); ar.lineTo (ax, ay + 2.0f); ar.lineTo (ax + 4.0f, ay - 2.0f);
        g.setColour (goldMid); g.strokePath (ar, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        auto value = [&] (const char* id) { return juce::String (proc.apvts.getRawParameterValue (id)->load(), 1) + " dB"; };
        g.setColour (textDim); g.setFont (font (11.0f, W::Medium));
        g.drawText (value ("in_gain"), inKnob.getX() - 20, 116, inKnob.getWidth() + 40, 14, juce::Justification::centred);
        g.drawText (value ("out_gain"), outKnob.getX() - 20, 116, outKnob.getWidth() + 40, 14, juce::Justification::centred);
        auto meter = [&g] (Rectangle<int> r, float v)
        {
            const int segs = 22; const float sh = (float) r.getHeight() / (float) segs;
            g.setColour (Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (r.toFloat().expanded (2.0f), 3.0f);
            const float db = juce::jlimit (-60.0f, 0.0f, juce::Decibels::gainToDecibels (v, -60.0f));
            const int lit = (int) std::round ((db + 60.0f) / 60.0f * (float) segs);
            for (int i = 0; i < segs; ++i)
            {
                const float t = (float) i / (float) (segs - 1);
                const Colour col = i >= segs - 2 ? Colour (0xffff4a3c) : (t > 0.62f ? accent : Colour (0xff4f9dff).interpolatedWith (Colour (0xff7fd4ff), t));
                g.setColour (i < lit ? col : Colours::white.withAlpha (0.06f));
                g.fillRect ((float) r.getX(), (float) r.getBottom() - (float) (i + 1) * sh + 1.0f, (float) r.getWidth(), sh - 2.0f);
            }
        };
        meter (inMeter, mIn); meter (outMeter, mOut);
    }
    void mouseUp (const juce::MouseEvent& e) override { if (presetArea.contains (e.getPosition())) showPresetMenu(); }

    void resized() override
    {
        stage = { 0, topH, getWidth(), getHeight() - topH };
        for (auto* p : pages) p->setBounds (stage);
        const int cx = getWidth() / 2;
        presetArea = { cx - 200, 92, 320, 30 };
        prev.setBounds (presetArea.getRight() + 8, 92, 30, 30);
        next.setBounds (presetArea.getRight() + 40, 92, 30, 30);
        more.setBounds (presetArea.getRight() + 80, 92, 34, 30);
        tabs.setBounds (cx - 330, 132, 660, 32);
        inKnob.setBounds (40, 30, 62, 62);   inMeter = { 124, 20, 8, 96 };
        outKnob.setBounds (getWidth() - 102, 30, 62, 62); outMeter = { getWidth() - 132, 20, 8, 96 };
        ioText = { 0, 96, 160, 40 };
        repaint (Rectangle<int> (getWidth() - 160, 96, 160, 40));
        backdrop = {};
    }

private:
    void renderHeader()
    {
        header = juce::Image (juce::Image::ARGB, getWidth(), topH, true);
        Graphics g (header);
        const float w = (float) getWidth(), cx = w * 0.5f;
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.55f), 0.0f, 0.0f, Colours::transparentBlack, 0.0f, (float) topH, false));
        g.fillRect (0.0f, 0.0f, w, (float) topH);
        g.setColour (textDim); g.setFont (font (10.0f, W::Medium, 0.7f));
        g.drawText ("APOLLO  DEVELOPMENT", Rectangle<float> (cx - 200.0f, 10.0f, 400.0f, 14.0f), juce::Justification::centred);
        const auto title = Rectangle<float> (cx - 300.0f, 22.0f, 600.0f, 52.0f);
        g.setFont (display (50.0f, true, 0.1f));
        glowText (g, "TRINITY", title, juce::Justification::centred, accent, 2.5f);
        g.setColour (Colours::black.withAlpha (0.7f)); g.drawText ("TRINITY", title.translated (0.0f, 3.0f), juce::Justification::centred);
        g.setGradientFill (goldGrad (title.reduced (0.0f, 6.0f))); g.drawText ("TRINITY", title, juce::Justification::centred);
        // ornament rule with star
        const float oy = 82.0f;
        g.setGradientFill (ColourGradient (goldMid.withAlpha (0.0f), cx - 260.0f, oy, goldMid, cx - 30.0f, oy, false)); g.fillRect (cx - 260.0f, oy, 230.0f, 1.0f);
        g.setGradientFill (ColourGradient (goldMid, cx + 30.0f, oy, goldMid.withAlpha (0.0f), cx + 260.0f, oy, false)); g.fillRect (cx + 30.0f, oy, 230.0f, 1.0f);
        apolloMark (g, { cx, oy }, 9.0f, 0.25f);
        g.setColour (text.withAlpha (0.85f)); g.setFont (font (10.5f, W::SemiBold, 0.22f));
        g.drawText ("INPUT", inKnob.getX() - 20, 98, inKnob.getWidth() + 40, 16, juce::Justification::centred);
        g.drawText ("OUTPUT", outKnob.getX() - 20, 98, outKnob.getWidth() + 40, 16, juce::Justification::centred);
        // preset pill
        const auto pa = presetArea.toFloat();
        g.setColour (Colours::black.withAlpha (0.55f)); g.fillRoundedRectangle (pa, 6.0f);
        g.setGradientFill (goldGrad (pa)); g.drawRoundedRectangle (pa.reduced (0.5f), 6.0f, 0.9f);
    }

    void stepPreset (int d)
    {
        const int n = (int) ApolloAudioProcessor::getFactoryPresets().size();
        choosePreset (((proc.getCurrentProgram() + d) % n + n) % n);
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
        for (int i = 0; i < (int) fp.size(); ++i) m.addItem (i + 1, fp[(size_t) i].name, true, presetName == fp[(size_t) i].name);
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
    void showMoreMenu()
    {
        juce::PopupMenu m;
        m.addItem (1, "Save preset...");
        m.addItem (2, "Load preset file...");
        m.addSeparator();
        m.addItem (3, "Settings...");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&more), [this] (int r)
        {
            if (r == 1) savePreset();
            else if (r == 2) loadPreset();
            else if (r == 3) openSettings();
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
        juce::CallOutBox::launchAsynchronously (std::make_unique<SettingsPanel> (proc.apvts), top->getLocalArea (&more, more.getLocalBounds()), top);
    }
    static juce::File presetDir()
    {
        auto d = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Apollo Trinity Presets");
        d.createDirectory(); return d;
    }

    ApolloAudioProcessor& proc;
    RigPage rig; AmpPage amp; PedalPage pedals; CabPage cab; EqPage eq; PedalPage fx;
    std::array<juce::Component*, 6> pages {}; std::array<Reflection*, 6> reflections {};
    TabBar tabs;
    Knob inKnob, outKnob;
    IconButton prev, next, more;
    std::unique_ptr<juce::FileChooser> chooser;
    Rectangle<int> stage, presetArea, inMeter, outMeter, ioText;
    juce::Image backdrop, header; juce::String presetName;
    float mIn = 0.0f, mOut = 0.0f; double lastHash = -1.0;
    int page = -1, lastCab = -1, lastAmp = -1, reflCounter = 0; bool reflDirty = true;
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
    setResizeLimits (baseW * 3 / 5, baseH * 3 / 5, baseW * 2, baseH * 2);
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
void ApolloAudioProcessorEditor::showPage (int index) { if (content != nullptr) content->showPage (juce::jlimit (0, 5, index), false); }
