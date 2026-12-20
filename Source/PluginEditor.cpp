#include "PluginEditor.h"
#include "BinaryData.h"
#include "Updater.h"
#include "dsp/PitchDetector.h"
using apollo::PitchDetector;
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

juce::Font script (float height)
{
    static juce::Typeface::Ptr tf = juce::Typeface::createSystemTypefaceFor (BinaryData::GreatVibesRegular_ttf, (size_t) BinaryData::GreatVibesRegular_ttfSize);
    return juce::Font (juce::FontOptions (tf).withHeight (height));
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

/** Gothic lancet: a tall pointed-arch path. */
Path lancet (Rectangle<float> r)
{
    const float w = r.getWidth(), spring = r.getY() + w * 0.9f;
    Path p;
    p.startNewSubPath (r.getX(), r.getBottom());
    p.lineTo (r.getX(), spring);
    p.quadraticTo (r.getX(), r.getY() + w * 0.25f, r.getCentreX(), r.getY());
    p.quadraticTo (r.getRight(), r.getY() + w * 0.25f, r.getRight(), spring);
    p.lineTo (r.getRight(), r.getBottom());
    p.closeSubPath();
    return p;
}

/** Glowing stained-glass window with lead lines and a rose of tracery at the top. */
void stainedWindow (Graphics& g, Rectangle<float> r, int seed, float bright = 1.0f)
{
    glow (g, r.getCentre(), r.getHeight() * 0.9f, Colour (0xff3d6dff), 0.22f * bright);
    const Path arch = lancet (r);
    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (arch);
        juce::Random rnd (seed);
        const Colour palette[6] { Colour (0xff1f4fd8), Colour (0xff2b6cff), Colour (0xff163aa8), Colour (0xff7ab0ff), Colour (0xffc23048), Colour (0xffe0a63a) };
        const float cw = r.getWidth() / 4.0f, ch = cw * 1.1f;
        for (float y = r.getY(); y < r.getBottom(); y += ch)
            for (float x = r.getX(); x < r.getRight(); x += cw)
            {
                const int pick = rnd.nextInt (100);
                const Colour c = palette[pick < 30 ? 0 : pick < 55 ? 1 : pick < 72 ? 2 : pick < 84 ? 3 : pick < 93 ? 4 : 5];
                const float t = 1.0f - (y - r.getY()) / r.getHeight() * 0.55f;
                g.setColour (c.withMultipliedBrightness ((0.55f + 0.5f * rnd.nextFloat()) * t * bright));
                g.fillRect (x, y, cw, ch);
            }
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.35f * bright), r.getCentreX(), r.getY() + r.getHeight() * 0.3f, Colours::transparentWhite, r.getCentreX() + r.getWidth(), r.getY() + r.getHeight() * 0.3f, true));
        g.fillRect (r);
        g.setColour (Colours::black.withAlpha (0.85f));          // lead lines
        for (float x = r.getX() + cw; x < r.getRight() - 1.0f; x += cw) g.fillRect (x - 0.8f, r.getY(), 1.6f, r.getHeight());
        for (float y = r.getY() + ch; y < r.getBottom(); y += ch) g.fillRect (r.getX(), y - 0.6f, r.getWidth(), 1.2f);
        const float rr = r.getWidth() * 0.32f; const PointF rc (r.getCentreX(), r.getY() + r.getWidth() * 0.62f);
        g.setColour (Colour (0xff10131c)); g.drawEllipse (rc.x - rr, rc.y - rr, rr * 2, rr * 2, 2.4f);
        for (int i = 0; i < 6; ++i)
        {
            const float a = (float) i * juce::MathConstants<float>::pi / 3.0f;
            g.drawLine (rc.x, rc.y, rc.x + std::cos (a) * rr, rc.y + std::sin (a) * rr, 1.6f);
        }
    }
    g.setColour (Colour (0xff0d1018)); g.strokePath (arch, juce::PathStrokeType (r.getWidth() * 0.09f));
    g.setColour (Colour (0xff6f9bff).withAlpha (0.25f * bright)); g.strokePath (arch, juce::PathStrokeType (1.0f), juce::AffineTransform::translation (-r.getWidth() * 0.06f, 0.0f));
}

void candle (Graphics& g, PointF base, float s)
{
    glow (g, { base.x, base.y - 7.0f * s }, 14.0f * s, Colour (0xffffb24a), 0.4f);
    g.setColour (Colour (0xffe9dcc4).withAlpha (0.8f)); g.fillRect (base.x - 1.4f * s, base.y - 4.0f * s, 2.8f * s, 8.0f * s);
    Path fl; fl.addEllipse (base.x - 1.4f * s, base.y - 10.0f * s, 2.8f * s, 6.0f * s);
    g.setColour (Colour (0xffffe2a0)); g.fillPath (fl);
}

/** Night-time gothic cathedral concert: vaulted arches, stained glass, gilded pillars, candles and stage beams. */
juce::Image renderBackdrop (int w, int h)
{
    juce::Image img (juce::Image::RGB, w, h, true);
    Graphics g (img);
    const float W_ = (float) w, H_ = (float) h, cx = W_ * 0.5f;
    g.setGradientFill (ColourGradient (Colour (0xff0c1430), 0.0f, 0.0f, Colour (0xff04050b), 0.0f, H_, false));
    g.fillAll();
    g.setGradientFill (ColourGradient (Colour (0xff23407e).withAlpha (0.55f), cx, H_ * 0.12f, Colours::transparentBlack, cx + W_ * 0.5f, H_ * 0.12f, true));
    g.fillRect (0.0f, 0.0f, W_, H_);

    // vaulted ribs and arcades
    for (int i = 0; i < 7; ++i)
    {
        const float t = (float) i / 6.0f, aw = W_ * (0.18f + 0.11f * t), ax = cx - aw * 0.5f, top = 10.0f + 26.0f * (1.0f - t);
        const Path a = lancet ({ ax, top, aw, H_ });
        g.setColour (Colour (0xff1a2747).withAlpha (0.55f - 0.05f * (float) i));
        g.strokePath (a, juce::PathStrokeType (3.0f + 2.0f * t));
        g.setColour (Colour (0xff6f9bff).withAlpha (0.06f)); g.strokePath (a, juce::PathStrokeType (1.0f));
    }
    for (int side = 0; side < 2; ++side)
        for (int i = 0; i < 4; ++i)
        {
            const float aw = 120.0f, ax = side ? W_ - 330.0f + (float) i * 64.0f : 210.0f - (float) i * 64.0f;
            const Path a = lancet ({ ax - aw * 0.5f, 60.0f + (float) i * 14.0f, aw, H_ });
            g.setColour (Colour (0xff141e38).withAlpha (0.7f)); g.strokePath (a, juce::PathStrokeType (5.0f));
            g.setColour (Colour (0xff6f9bff).withAlpha (0.05f)); g.strokePath (a, juce::PathStrokeType (1.0f));
        }

    // stained glass
    stainedWindow (g, { 342.0f, 66.0f, 58.0f, 150.0f }, 11, 1.0f);
    stainedWindow (g, { 880.0f, 66.0f, 58.0f, 150.0f }, 12, 1.0f);
    stainedWindow (g, { 236.0f, 110.0f, 40.0f, 110.0f }, 13, 0.7f);
    stainedWindow (g, { 1004.0f, 110.0f, 40.0f, 110.0f }, 14, 0.7f);
    stainedWindow (g, { cx - 34.0f, 6.0f, 68.0f, 70.0f }, 15, 0.45f);

    // gilded pillars at the edges
    auto pillar = [&] (float x, float pw, bool flip)
    {
        g.setGradientFill (ColourGradient (Colour (0xff2b2414), flip ? x + pw : x, 0.0f, Colour (0xff0a0806), flip ? x : x + pw, 0.0f, false));
        g.fillRect (x, 70.0f, pw, H_ - 70.0f);
        for (float fx = x + 5.0f; fx < x + pw - 3.0f; fx += 8.0f)
        {
            g.setColour (Colours::black.withAlpha (0.4f)); g.fillRect (fx, 70.0f, 2.0f, H_ - 70.0f);
            g.setColour (goldMid.withAlpha (0.10f)); g.fillRect (fx + 2.0f, 70.0f, 1.0f, H_ - 70.0f);
        }
        const Rectangle<float> cap (x - 14.0f, 40.0f, pw + 28.0f, 40.0f);
        g.setGradientFill (ColourGradient (Colour (0xff8a6a2a), 0.0f, cap.getY(), Colour (0xff2a1f0c), 0.0f, cap.getBottom(), false));
        g.fillRect (cap);
        filigree (g, cap, Colour (0xfff2cf7a), 900 + (int) x, 0.6f, 0.8f);
        glow (g, { x + pw * 0.5f, 120.0f }, 70.0f, Colour (0xffffb24a), 0.18f);
        for (int k = 0; k < 3; ++k) candle (g, { x + pw * 0.5f + ((float) k - 1.0f) * 14.0f, 36.0f - (k == 1 ? 6.0f : 0.0f) }, 1.0f);
        g.setGradientFill (ColourGradient (Colours::transparentBlack, 0.0f, H_ * 0.45f, Colours::black.withAlpha (0.75f), 0.0f, H_, false));
        g.fillRect (x - 16.0f, 0.0f, pw + 32.0f, H_);
    };
    pillar (14.0f, 52.0f, false); pillar (W_ - 66.0f, 52.0f, true);
    for (float x : { 300.0f, 980.0f }) for (int k = 0; k < 5; ++k) candle (g, { x + (float) k * 9.0f - 18.0f, 232.0f - (float) (k % 2) * 4.0f }, 0.8f);

    // stage beams
    for (int side = 0; side < 2; ++side)
    {
        const float sx = side ? W_ * 0.79f : W_ * 0.21f, tx = side ? W_ * 0.64f : W_ * 0.36f;
        Path beam; beam.startNewSubPath (sx - 14.0f, -10.0f); beam.lineTo (sx + 14.0f, -10.0f); beam.lineTo (tx + 150.0f, H_ * 0.75f); beam.lineTo (tx - 150.0f, H_ * 0.75f); beam.closeSubPath();
        g.setGradientFill (ColourGradient (Colour (0xff9cc4ff).withAlpha (0.22f), sx, 0.0f, Colour (0xff7fb0ff).withAlpha (0.0f), tx, H_ * 0.7f, false));
        g.fillPath (beam);
        glow (g, { sx, 2.0f }, 80.0f, Colour (0xffd4e4ff), 0.5f);
    }
    // haze, embers, vignette, grain
    g.setGradientFill (ColourGradient (Colour (0xff3a5fb0).withAlpha (0.16f), cx, H_ * 0.48f, Colours::transparentBlack, cx + W_ * 0.6f, H_ * 0.48f, true));
    g.fillRect (0.0f, 0.0f, W_, H_);
    juce::Random r (7);
    for (int i = 0; i < 80; ++i)
    {
        const float x = r.nextFloat() * W_, y = H_ * (0.2f + r.nextFloat() * 0.55f), rad = 1.5f + r.nextFloat() * 6.0f;
        glow (g, { x, y }, rad * 2.2f, r.nextInt (3) == 0 ? Colour (0xff7fb0ff) : Colour (0xffffc46a), 0.05f + r.nextFloat() * 0.12f);
    }
    g.setGradientFill (ColourGradient (Colours::transparentBlack, cx, H_ * 0.42f, Colours::black.withAlpha (0.6f), 0.0f, H_ * 0.42f - cx, true));
    g.fillRect (0.0f, 0.0f, W_, H_);
    g.setTiledImageFill (tex().grain, 0, 0, 0.12f);
    g.fillRect (0.0f, 0.0f, W_, H_);
    return img;
}

/** "RC" signature monogram: tall serif letters on a compass spike with a four-point star. */
void rcMonogram (Graphics& g, PointF c, float size, float glowAlpha)
{
    glow (g, c, size * 1.8f, accent, glowAlpha);
    const auto gold = goldGrad ({ c.x - size, c.y - size * 1.3f, size * 2.0f, size * 2.6f });
    Path spike; spike.startNewSubPath (c.x, c.y - size * 1.25f); spike.lineTo (c.x + size * 0.035f, c.y); spike.lineTo (c.x, c.y + size * 1.35f); spike.lineTo (c.x - size * 0.035f, c.y); spike.closeSubPath();
    g.setColour (Colours::black.withAlpha (0.6f)); g.fillPath (spike, juce::AffineTransform::translation (1.5f, 2.0f));
    g.setGradientFill (gold); g.fillPath (spike);
    const PointF st (c.x, c.y + size * 0.82f);
    glow (g, st, size * 0.5f, Colour (0xfffff0c0), 0.5f);
    Path star;
    for (int i = 0; i < 8; ++i)
    {
        const float a = (float) i * juce::MathConstants<float>::pi / 4.0f - juce::MathConstants<float>::halfPi;
        const float rad = (i % 2 == 0) ? size * (i == 0 || i == 4 ? 0.38f : 0.28f) : size * 0.06f;
        const PointF p (st.x + std::cos (a) * rad, st.y + std::sin (a) * rad);
        if (i == 0) star.startNewSubPath (p); else star.lineTo (p);
    }
    star.closeSubPath();
    g.setGradientFill (gold); g.fillPath (star);
    g.setFont (display (size * 1.35f, false, 0.0f));
    const auto rr = Rectangle<float> (c.x - size * 0.98f, c.y - size * 0.8f, size, size * 1.3f);
    const auto cr = Rectangle<float> (c.x - size * 0.02f, c.y - size * 0.8f, size, size * 1.3f);
    g.setColour (Colours::black.withAlpha (0.65f));
    g.drawText ("R", rr.translated (1.5f, 2.5f), juce::Justification::centredRight);
    g.drawText ("C", cr.translated (1.5f, 2.5f), juce::Justification::centredLeft);
    g.setGradientFill (gold);
    g.drawText ("R", rr, juce::Justification::centredRight);
    g.drawText ("C", cr, juce::Justification::centredLeft);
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
    else if (style == "ampk")  g.setGradientFill (ColourGradient (Colour (0xff2c2d31), c.x, kb.getY(), Colour (0xff050506), c.x, kb.getBottom(), false));
    else                       g.setGradientFill (ColourGradient (Colour (0xff3a3e46), c.x, kb.getY(), Colour (0xff0e0f12), c.x, kb.getBottom(), false));
    g.fillEllipse (kb);
    g.setColour (Colours::black.withAlpha (0.8f)); g.drawEllipse (kb, 1.0f);
    if (style == "ampk")
    {
        for (int i = 0; i < 24; ++i)      // fluted skirt
        {
            const float a = (float) i * juce::MathConstants<float>::twoPi / 24.0f;
            g.setColour (Colours::white.withAlpha (i % 2 ? 0.04f : 0.09f));
            g.drawLine (c.x + std::sin (a) * kr * 0.78f, c.y - std::cos (a) * kr * 0.78f, c.x + std::sin (a) * kr * 0.97f, c.y - std::cos (a) * kr * 0.97f, 1.0f);
        }
        const auto rim = kb.reduced (kr * 0.2f);
        g.setGradientFill (chrome (rim)); g.drawEllipse (rim, juce::jmax (1.0f, kr * 0.07f));
    }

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
    if (style == "lamp")
    {
        const float d = juce::jmin (r.getWidth(), r.getHeight()) * 0.47f;
        const auto lr = r.withSizeKeepingCentre (d, d);
        if (on) glow (g, c, d * 2.4f, col, 0.6f);
        g.setGradientFill (chrome (lr.expanded (2.0f))); g.fillRoundedRectangle (lr.expanded (2.0f), 3.0f);
        if (on) g.setGradientFill (ColourGradient (Colours::white, c.x - d * 0.2f, c.y - d * 0.2f, col, lr.getRight(), lr.getBottom(), true));
        else    g.setGradientFill (ColourGradient (col.withMultipliedBrightness (0.35f), 0.0f, lr.getY(), col.withMultipliedBrightness (0.12f), 0.0f, lr.getBottom(), false));
        g.fillRoundedRectangle (lr, 2.0f);
        g.setColour (Colours::white.withAlpha (on ? 0.5f : 0.15f)); g.drawLine (lr.getX() + 2.0f, lr.getY() + 2.5f, lr.getRight() - 3.0f, lr.getY() + 2.5f, 1.0f);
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
    label.setFont (font (style == "ampk" ? 8.6f : (style.startsWith ("amp") ? 10.5f : 9.5f), W::SemiBold, 0.1f));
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
struct AmpSkin { const char* name; Colour lamp, accent; };
const AmpSkin skins[3] { { "RIOT", Colour (0xffff3b30), Colour (0xffff5a4a) },
                         { "Soloist", Colour (0xffffa53d), Colour (0xffffb35a) },
                         { "CATHEDRAL", Colour (0xffffa53d), Colour (0xffffc070) } };
const char* const ampPrefix[3] { "rect", "blues", "brit" };
const int screenOrder[3] { 2, 0, 1 };      // left to right: Cathedral, Riot, Soloist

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
            auto* kn = knobs.add (new Knob (s, juce::String (ampPrefix[amp]) + "_" + suffix[k], caps[k], "ampk"));
            kn->setStyle ("ampk", Colour (0xff1c160b));
            addAndMakeVisible (kn);
        }
        lamp.getProperties().set ("style", "lamp");
        lamp.setColour (juce::ToggleButton::tickColourId, skins[amp].lamp);
        lamp.onStateChange = [this] { repaint(); };
        addChildComponent (lamp);
        lampAttachment = std::make_unique<APVTS::ButtonAttachment> (s, "amp_on", lamp);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    void setSelected (bool s) { if (s != selected) { selected = s; lamp.setVisible (s); repaint(); } }
    int ampIndex() const noexcept { return amp; }

    void paint (Graphics& g) override
    {
        const float k = (float) getWidth() / 394.0f, W_ = (float) getWidth();
        const float crest = 38.0f * k;
        const auto b = Rectangle<float> (4.0f * k, crest, W_ - 8.0f * k, (float) getHeight() - crest - 2.0f * k);

        // corner handle mounts
        for (int side = 0; side < 2; ++side)
        {
            const Rectangle<float> bar (side ? W_ - 130.0f * k : 34.0f * k, crest - 11.0f * k, 96.0f * k, 13.0f * k);
            g.setGradientFill (ColourGradient (Colour (0xff2e2b27), 0.0f, bar.getY(), Colour (0xff0b0a09), 0.0f, bar.getBottom(), false));
            g.fillRoundedRectangle (bar, 4.0f * k);
            g.setColour (Colours::white.withAlpha (0.08f)); g.drawRoundedRectangle (bar, 4.0f * k, 0.8f);
            for (float ex : { bar.getX(), bar.getRight() - 9.0f * k })
            { const Rectangle<float> cap (ex, bar.getY() + 2.0f * k, 9.0f * k, 11.0f * k); g.setGradientFill (goldGrad (cap)); g.fillRoundedRectangle (cap, 2.0f * k); }
        }
        if (amp == 0)       // chrome strap handle
        {
            const Rectangle<float> strap (W_ * 0.5f - 80.0f * k, crest - 14.0f * k, 160.0f * k, 15.0f * k);
            g.setGradientFill (ColourGradient (Colour (0xff1d1b19), 0.0f, strap.getY(), Colour (0xff050505), 0.0f, strap.getBottom(), false));
            g.fillRoundedRectangle (strap.reduced (14.0f * k, 0.0f), 5.0f * k);
            for (float ex : { strap.getX(), strap.getRight() - 20.0f * k })
            { const Rectangle<float> cap (ex, strap.getY() + 3.0f * k, 20.0f * k, 12.0f * k); g.setGradientFill (chrome (cap)); g.fillRoundedRectangle (cap, 3.0f * k); }
        }

        // shell
        shadow (g, b, 6.0f * k, (int) (18 * k), (int) (6 * k), 0.75f);
        g.setGradientFill (ColourGradient (Colour (0xff1f1d1b), 0.0f, b.getY(), Colour (0xff070707), 0.0f, b.getBottom(), false));
        g.fillRoundedRectangle (b, 6.0f * k);
        texture (g, tex().grain, b, 6.0f * k, 1.0f);
        filigree (g, b.reduced (3.0f * k), goldMid, 700 + amp, 0.22f, k);
        g.setGradientFill (goldGrad (b)); g.drawRoundedRectangle (b.reduced (1.5f * k), 6.0f * k, 3.0f * k);
        g.setColour (Colours::black.withAlpha (0.7f)); g.drawRoundedRectangle (b.reduced (4.5f * k), 5.0f * k, 1.0f);

        // crests
        if (amp == 2) cathedralCrest (g, { W_ * 0.5f, crest + 8.0f * k }, k);
        if (amp == 1) soloistCrest (g, { W_ * 0.5f, crest + 2.0f * k }, k);

        // front panel
        const auto f = front.toFloat();
        if (amp == 0) g.setGradientFill (ColourGradient (Colour (0xff35363b), f.getX(), f.getY(), Colour (0xff111215), f.getRight(), f.getBottom(), false));
        else          g.setGradientFill (ColourGradient (Colour (0xff171615), f.getX(), f.getY(), Colour (0xff060606), f.getRight(), f.getBottom(), false));
        g.fillRoundedRectangle (f, 3.0f * k);
        texture (g, tex().grain, f, 3.0f * k, amp == 0 ? 1.0f : 0.6f);
        filigree (g, f, amp == 0 ? Colour (0xffb9bec7) : Colour (0xffe8c470), 720 + amp, amp == 0 ? 0.22f : 0.5f, k);
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.55f), f.getCentreX(), f.getCentreY(), Colours::transparentBlack, f.getX(), f.getCentreY(), true));
        g.fillRect (f.reduced (f.getWidth() * 0.2f, 0.0f));
        g.setGradientFill (goldGrad (f)); g.drawRoundedRectangle (f, 3.0f * k, 1.3f * k);

        const auto c = f.getCentre();
        if (amp == 2)
        {
            const auto nr = f.withSizeKeepingCentre (f.getWidth(), 40.0f * k);
            g.setFont (display (31.0f * k, false, 0.1f));
            glowText (g, skins[amp].name, nr, juce::Justification::centred, skins[amp].accent, 2.0f * k);
            g.setColour (Colours::black.withAlpha (0.75f)); g.drawText (skins[amp].name, nr.translated (0.0f, 2.0f * k), juce::Justification::centred);
            g.setGradientFill (goldGrad (nr.reduced (0.0f, 8.0f * k))); g.drawText (skins[amp].name, nr, juce::Justification::centred);
            const float tw = juce::GlyphArrangement::getStringWidth (display (31.0f * k, false, 0.1f), skins[amp].name);
            for (float d : { -1.0f, 1.0f })
            {
                Path sw; const PointF s0 (c.x + d * (tw * 0.5f + 6.0f * k), c.y + 9.0f * k);
                sw.startNewSubPath (s0);
                sw.cubicTo (s0.x + d * 20.0f * k, s0.y + 8.0f * k, s0.x + d * 40.0f * k, s0.y - 10.0f * k, s0.x + d * 52.0f * k, s0.y - 2.0f * k);
                g.setColour (goldMid.withAlpha (0.85f)); g.strokePath (sw, juce::PathStrokeType (1.3f * k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        }
        else if (amp == 0)
        {
            for (float d : { -1.0f, 1.0f })        // chrome wings
                for (int i = 0; i < 5; ++i)
                {
                    const float len = (78.0f - (float) i * 11.0f) * k, y0 = c.y - 8.0f * k + (float) i * 4.2f * k;
                    const float x0 = c.x + d * 54.0f * k;
                    Path fth; fth.startNewSubPath (x0, y0 - 2.4f * k);
                    fth.lineTo (x0 + d * len, y0 - 6.0f * k - (float) (4 - i) * 1.2f * k);
                    fth.lineTo (x0 + d * len * 0.92f, y0 + 1.0f * k);
                    fth.lineTo (x0, y0 + 2.4f * k); fth.closeSubPath();
                    g.setColour (Colours::black.withAlpha (0.6f)); g.fillPath (fth, juce::AffineTransform::translation (0.0f, 1.5f * k));
                    g.setGradientFill (chrome ({ x0 - len, y0 - 10.0f * k, len * 2.0f, 14.0f * k })); g.fillPath (fth);
                }
            const auto nr = f.withSizeKeepingCentre (f.getWidth(), 50.0f * k);
            Graphics::ScopedSaveState ss (g);
            g.addTransform (juce::AffineTransform::translation (-c.x, -c.y).sheared (-0.22f, 0.0f).translated (c.x, c.y));
            g.setFont (font (44.0f * k, W::Bold, 0.02f));
            g.setColour (Colours::black.withAlpha (0.85f));
            for (float dx : { -1.5f, 1.5f }) for (float dy : { -1.5f, 1.5f }) g.drawText (skins[amp].name, nr.translated (dx * k, dy * k + 1.0f * k), juce::Justification::centred);
            g.setGradientFill (chrome (nr.reduced (0.0f, 9.0f * k))); g.drawText (skins[amp].name, nr, juce::Justification::centred);
        }
        else
        {
            const auto nr = f.withSizeKeepingCentre (f.getWidth(), 60.0f * k).translated (0.0f, -3.0f * k);
            g.setFont (script (52.0f * k));
            glowText (g, skins[amp].name, nr, juce::Justification::centred, skins[amp].accent, 1.8f * k);
            g.setColour (Colours::black.withAlpha (0.75f)); g.drawText (skins[amp].name, nr.translated (0.0f, 2.0f * k), juce::Justification::centred);
            g.setGradientFill (goldGrad (nr.reduced (0.0f, 12.0f * k))); g.drawText (skins[amp].name, nr, juce::Justification::centred);
            Path sw; sw.startNewSubPath (c.x - 92.0f * k, c.y + 16.0f * k);
            sw.cubicTo (c.x - 40.0f * k, c.y + 24.0f * k, c.x + 40.0f * k, c.y + 6.0f * k, c.x + 96.0f * k, c.y + 14.0f * k);
            g.setColour (goldMid.withAlpha (0.8f)); g.strokePath (sw, juce::PathStrokeType (1.2f * k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // control strip
        const auto p = strip.toFloat();
        ColourGradient cream (Colour (0xfff3e6bd), 0.0f, p.getY(), Colour (0xffb29453), 0.0f, p.getBottom(), false);
        cream.addColour (0.45, Colour (0xffe0c98f));
        g.setGradientFill (cream); g.fillRoundedRectangle (p, 3.0f * k);
        texture (g, tex().brushed, p, 3.0f * k, 0.35f);
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.45f), 0.0f, p.getY(), Colours::black.withAlpha (0.45f), 0.0f, p.getBottom(), false));
        g.drawRoundedRectangle (p.reduced (0.5f), 3.0f * k, 1.0f);
        g.setColour (Colours::black.withAlpha (0.7f)); g.drawRoundedRectangle (p.expanded (1.0f), 3.5f * k, 1.0f);
        if (! selected) drawLamp (g, lampRect.toFloat(), skins[amp].lamp, false);
        const PointF sw (p.getX() + 21.0f * k, p.getBottom() - 12.0f * k);     // little toggle under the lamp
        g.setGradientFill (chrome ({ sw.x - 4.0f * k, sw.y - 4.0f * k, 8.0f * k, 8.0f * k })); g.fillEllipse (sw.x - 4.0f * k, sw.y - 4.0f * k, 8.0f * k, 8.0f * k);
        g.setColour (Colour (0xff111111)); g.fillEllipse (sw.x - 1.6f * k, sw.y - 1.6f * k, 3.2f * k, 3.2f * k);
        const PointF jk (p.getRight() - 13.0f * k, p.getCentreY() - 3.0f * k);
        g.setGradientFill (chrome ({ jk.x - 5.0f * k, jk.y - 5.0f * k, 10.0f * k, 10.0f * k })); g.fillEllipse (jk.x - 5.0f * k, jk.y - 5.0f * k, 10.0f * k, 10.0f * k);
        g.setColour (Colour (0xff050505)); g.fillEllipse (jk.x - 2.2f * k, jk.y - 2.2f * k, 4.4f * k, 4.4f * k);

        // ornate corners
        for (int cx = 0; cx < 2; ++cx)
            for (int cy = 0; cy < 2; ++cy)
            {
                const float x0 = cx ? b.getRight() - 18.0f * k : b.getX(), y0 = cy ? b.getBottom() - 18.0f * k : b.getY();
                Path cp; cp.addRoundedRectangle (x0, y0, 18.0f * k, 18.0f * k, 5.0f * k, 5.0f * k, ! cx && ! cy, cx && ! cy, ! cx && cy, cx && cy);
                g.setGradientFill (goldGrad ({ x0, y0, 18.0f * k, 18.0f * k })); g.fillPath (cp);
                filigree (g, { x0, y0, 18.0f * k, 18.0f * k }, Colour (0xff3a2a0c), 40 + cx * 2 + cy, 0.8f, 0.5f * k);
                g.setColour (Colours::black.withAlpha (0.55f)); g.strokePath (cp, juce::PathStrokeType (0.7f));
            }
    }
    void paintOverChildren (Graphics& g) override
    {
        if (! selected)
        {
            const float k = (float) getWidth() / 394.0f;
            g.setColour (Colours::black.withAlpha (0.2f));
            g.fillRoundedRectangle (Rectangle<float> (4.0f * k, 38.0f * k, (float) getWidth() - 8.0f * k, (float) getHeight() - 40.0f * k), 6.0f * k);
        }
    }
    void mouseUp (const juce::MouseEvent& e) override { if (! e.mouseWasDraggedSinceMouseDown()) selectAmp (state, amp); }
    void resized() override
    {
        const float k = (float) getWidth() / 394.0f;
        auto b = Rectangle<int> (juce::roundToInt (4.0f * k), juce::roundToInt (38.0f * k), getWidth() - juce::roundToInt (8.0f * k), getHeight() - juce::roundToInt (40.0f * k));
        auto in = b.reduced (juce::roundToInt (10.0f * k));
        strip = in.removeFromBottom (juce::roundToInt (58.0f * k));
        in.removeFromBottom (juce::roundToInt (5.0f * k));
        front = in;
        lampRect = Rectangle<int> (0, 0, juce::roundToInt (14.0f * k), juce::roundToInt (14.0f * k)).withCentre ({ strip.getX() + juce::roundToInt (21.0f * k), strip.getY() + juce::roundToInt (18.0f * k) });
        lamp.setBounds (lampRect.expanded (juce::roundToInt (8.0f * k)));
        auto kr = strip.withTrimmedLeft (juce::roundToInt (40.0f * k)).withTrimmedRight (juce::roundToInt (24.0f * k)).withTrimmedTop (juce::roundToInt (2.0f * k));
        const int kw = kr.getWidth() / 6;
        for (int i = 0; i < 6; ++i) knobs[i]->setBounds (kr.removeFromLeft (kw));
    }

    static void drawLamp (Graphics& g, Rectangle<float> r, Colour col, bool on)
    {
        if (on) glow (g, r.getCentre(), r.getWidth() * 2.4f, col, 0.6f);
        g.setGradientFill (chrome (r.expanded (2.0f))); g.fillRoundedRectangle (r.expanded (2.0f), 3.0f);
        if (on) g.setGradientFill (ColourGradient (Colours::white, r.getCentreX() - r.getWidth() * 0.2f, r.getCentreY() - r.getHeight() * 0.2f, col, r.getRight(), r.getBottom(), true));
        else    g.setGradientFill (ColourGradient (col.withMultipliedBrightness (0.35f), 0.0f, r.getY(), col.withMultipliedBrightness (0.12f), 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, 2.0f);
        g.setColour (Colours::white.withAlpha (on ? 0.5f : 0.15f)); g.drawLine (r.getX() + 2.0f, r.getY() + 2.5f, r.getRight() - 3.0f, r.getY() + 2.5f, 1.0f);
    }

private:
    static void cathedralCrest (Graphics& g, PointF base, float k)
    {
        const float w = 124.0f * k;
        const Rectangle<float> block (base.x - w * 0.5f, base.y - 30.0f * k, w, 30.0f * k);
        glow (g, { base.x, base.y - 22.0f * k }, 70.0f * k, Colour (0xffffb24a), 0.35f);
        for (int i = -3; i <= 3; ++i)      // pinnacles
        {
            const float px = base.x + (float) i * 18.0f * k, ph = (i == 0 ? 40.0f : (std::abs (i) == 3 ? 16.0f : 26.0f - (float) std::abs (i) * 2.0f)) * k;
            Path sp; sp.startNewSubPath (px - 4.5f * k, block.getY() + 2.0f * k); sp.lineTo (px, block.getY() - ph + 14.0f * k); sp.lineTo (px + 4.5f * k, block.getY() + 2.0f * k); sp.closeSubPath();
            g.setGradientFill (goldGrad ({ px - 5.0f, block.getY() - ph, 10.0f, ph })); g.fillPath (sp);
        }
        g.setGradientFill (ColourGradient (Colour (0xffc99b45), 0.0f, block.getY(), Colour (0xff5a4018), 0.0f, block.getBottom(), false));
        g.fillRect (block);
        filigree (g, block, Colour (0xfffff0c0), 55, 0.5f, 0.6f * k);
        for (int i = -2; i <= 2; ++i)      // glowing arched windows
        {
            const float ww = (i == 0 ? 13.0f : 9.0f) * k, wh = (i == 0 ? 24.0f : 18.0f) * k;
            const Rectangle<float> wr (base.x + (float) i * 22.0f * k - ww * 0.5f, block.getBottom() - wh - 2.0f * k, ww, wh);
            const Path a = lancet (wr);
            g.setGradientFill (ColourGradient (Colour (0xfffff2c8), wr.getCentreX(), wr.getCentreY(), Colour (0xffff8a1e), wr.getCentreX(), wr.getY(), true));
            g.fillPath (a);
            g.setColour (Colour (0xff3a2608)); g.strokePath (a, juce::PathStrokeType (1.0f * k));
        }
        g.setColour (Colours::black.withAlpha (0.5f)); g.drawRect (block, 0.8f);
    }
    static void soloistCrest (Graphics& g, PointF base, float k)
    {
        Path p; p.startNewSubPath (base.x - 46.0f * k, base.y);
        p.cubicTo (base.x - 30.0f * k, base.y - 4.0f * k, base.x - 22.0f * k, base.y - 22.0f * k, base.x, base.y - 26.0f * k);
        p.cubicTo (base.x + 22.0f * k, base.y - 22.0f * k, base.x + 30.0f * k, base.y - 4.0f * k, base.x + 46.0f * k, base.y);
        p.closeSubPath();
        g.setGradientFill (ColourGradient (Colour (0xffd8ac55), 0.0f, base.y - 26.0f * k, Colour (0xff5a4018), 0.0f, base.y, false)); g.fillPath (p);
        filigree (g, p.getBounds(), Colour (0xfffff0c0), 66, 0.5f, 0.5f * k);
        g.setGradientFill (goldGrad (p.getBounds())); g.strokePath (p, juce::PathStrokeType (1.2f * k));
        const PointF gem (base.x, base.y - 12.0f * k);
        glow (g, gem, 22.0f * k, Colour (0xffff5a2a), 0.6f);
        g.setGradientFill (ColourGradient (Colour (0xffffd6a0), gem.x - 2.0f * k, gem.y - 2.0f * k, Colour (0xffb51e10), gem.x + 5.0f * k, gem.y + 5.0f * k, true));
        g.fillEllipse (gem.x - 6.0f * k, gem.y - 5.0f * k, 12.0f * k, 10.0f * k);
    }

    static constexpr const char* suffix[6] { "gain", "bass", "mid", "treble", "presence", "master" };
    APVTS& state; int amp; bool selected = false;
    juce::OwnedArray<Knob> knobs; juce::ToggleButton lamp; std::unique_ptr<APVTS::ButtonAttachment> lampAttachment;
    Rectangle<int> front, strip, lampRect;
};

//==============================================================================
// Pedals
//==============================================================================
/** Compact etched pedal plate for the rig screen: click the plate to stomp. */
class PedalPlate final : public juce::Component
{
public:
    PedalPlate (APVTS& s, const juce::String& name, const char* onParam, Colour hue_, std::vector<std::pair<juce::String, juce::String>> ks, int seed_)
        : state (s), title (name.toUpperCase()), param (onParam), hue (hue_), seed (seed_)
    {
        for (auto& k : ks)
        {
            auto* kn = knobs.add (new Knob (s, k.first, k.second, "pedal"));
            kn->setStyle ("pedal", Colours::white.withAlpha (0.9f));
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
            const auto b = getLocalBounds().toFloat().reduced (2.0f);
            shadow (ag, b, 7.0f, 12, 5, 0.7f);
            etched (ag, b, 7.0f, hue, seed, 0.8f);
            for (auto pt : { b.getTopLeft().translated (8, 8), b.getTopRight().translated (-8, 8), b.getBottomLeft().translated (8, -8), b.getBottomRight().translated (-8, -8) })
                screw (ag, pt.x, pt.y, 2.8f);
            const auto nameR = Rectangle<float> (b.getX(), b.getBottom() - 36.0f, b.getWidth(), 24.0f);
            ag.setFont (font (16.5f, W::Bold, 0.05f));
            glowText (ag, title, nameR, juce::Justification::centred, hue, 1.5f);
            ag.setColour (Colours::black.withAlpha (0.7f)); ag.drawText (title, nameR.translated (0.0f, 1.5f), juce::Justification::centred);
            ag.setColour (Colours::white.withAlpha (0.96f)); ag.drawText (title, nameR, juce::Justification::centred);
        }
        g.drawImageAt (art, 0, 0);
        led (g, { 20.0f, 22.0f }, 4.0f, hue.brighter (0.5f), isOn (state, param));
    }
    void paintOverChildren (Graphics& g) override
    {
        if (! isOn (state, param)) { g.setColour (Colours::black.withAlpha (0.22f)); g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 7.0f); }
    }
    void resized() override
    {
        auto r = getLocalBounds().withTrimmedLeft (30).withTrimmedRight (8).withTrimmedTop (4);
        auto kr = r.removeFromTop (66);
        const int kw = kr.getWidth() / juce::jmax (1, knobs.size());
        for (auto* k : knobs) k->setBounds (kr.removeFromLeft (kw));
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
        : Pedal (s, "Delay", "Stereo", "AP-06", "dly_on", Colour (0xffff8a2a),
                 { { "dly_time", "Time" }, { "dly_fb", "Repeats" }, { "dly_mix", "Mix" }, { "dly_tone", "Tone" } }, 2, 506), state (s)
    {
        ping.setButtonText ("PING PONG");
        ping.setColour (juce::ToggleButton::tickColourId, Colour (0xffff8a2a)); ping.setColour (juce::ToggleButton::textColourId, Colours::white);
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
        setInterceptsMouseClicks (false, true);
        addAndMakeVisible (board); addAndMakeVisible (refl);
        refl.setSource (&board, 100);
    }
    void paint (Graphics& g) override { drawFloor (g, getLocalBounds(), board.getBottom() - 10, tint); }
    void resized() override
    {
        board.setBounds (0, 226, getWidth(), 362);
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
/** Draws one microphone. base = floor point of its stand; dir = +1 points up-right, -1 up-left. */
void drawMic (Graphics& g, int type, PointF base, float s, float dir)
{
    const auto stand = [&] (PointF top)
    {
        g.setColour (Colour (0xff0b0b0c));
        g.drawLine (base.x, base.y, top.x, top.y, 3.0f * s);
        for (float d : { -1.0f, 1.0f }) g.drawLine (base.x, base.y - 2.0f * s, base.x + d * 16.0f * s, base.y + 4.0f * s, 2.2f * s);
        g.setColour (Colours::white.withAlpha (0.12f)); g.drawLine (base.x - 1.0f * s, base.y, top.x - 1.0f * s, top.y, 0.8f);
    };
    if (type == 3)   // condenser in a shock mount
    {
        const float tilt = -dir * 0.12f;
        const PointF top (base.x, base.y - 46.0f * s);
        stand (top);
        Graphics::ScopedSaveState ss (g);
        g.addTransform (juce::AffineTransform::rotation (tilt, top.x, top.y));
        const Rectangle<float> bodyR (top.x - 11.0f * s, top.y - 56.0f * s, 22.0f * s, 40.0f * s);
        const Rectangle<float> head (top.x - 13.0f * s, top.y - 92.0f * s, 26.0f * s, 38.0f * s);
        g.setColour (Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (bodyR.translated (2.0f, 3.0f), 6.0f * s);
        g.setGradientFill (ColourGradient (Colour (0xffe9ecf0), bodyR.getX(), 0.0f, Colour (0xff6c727c), bodyR.getRight(), 0.0f, false));
        g.fillRoundedRectangle (bodyR, 5.0f * s);
        g.setGradientFill (ColourGradient (Colour (0xffdfe3e8), head.getX(), 0.0f, Colour (0xff5c626b), head.getRight(), 0.0f, false));
        g.fillRoundedRectangle (head, 12.0f * s);
        {
            Graphics::ScopedSaveState s2 (g);
            Path clip; clip.addRoundedRectangle (head, 12.0f * s); g.reduceClipRegion (clip);
            g.setColour (Colours::black.withAlpha (0.35f));
            for (float x = head.getX() - head.getHeight(); x < head.getRight(); x += 2.6f * s) { g.drawLine (x, head.getBottom(), x + head.getHeight(), head.getY(), 0.6f); g.drawLine (x, head.getY(), x + head.getHeight(), head.getBottom(), 0.6f); }
        }
        g.setColour (Colour (0xff2a2d33)); g.fillRect (head.getX(), head.getBottom() - 4.0f * s, head.getWidth(), 3.0f * s);
        g.setColour (goldMid); g.fillEllipse (bodyR.getCentreX() - 2.0f * s, bodyR.getY() + 8.0f * s, 4.0f * s, 4.0f * s);
        const Rectangle<float> ring (top.x - 24.0f * s, top.y - 48.0f * s, 48.0f * s, 34.0f * s);   // shock mount
        g.setColour (Colour (0xffb8bdc6)); g.drawEllipse (ring, 2.2f * s);
        g.setColour (Colours::black.withAlpha (0.7f));
        for (float d : { -1.0f, 1.0f }) { g.drawLine (ring.getCentreX() + d * 22.0f * s, ring.getCentreY(), bodyR.getCentreX() + d * 10.0f * s, ring.getCentreY() - 8.0f * s, 1.0f); g.drawLine (ring.getCentreX() + d * 22.0f * s, ring.getCentreY(), bodyR.getCentreX() + d * 10.0f * s, ring.getCentreY() + 8.0f * s, 1.0f); }
        g.setColour (Colour (0xff15161a)); g.fillRect (top.x - 3.0f * s, top.y - 16.0f * s, 6.0f * s, 16.0f * s);
        return;
    }
    const float ang = (type == 1 ? 0.30f : (type == 2 ? 0.0f : 0.68f));
    const float a = dir > 0 ? -ang : -(juce::MathConstants<float>::pi - ang);
    const PointF pole (base.x, base.y - 40.0f * s);
    const PointF tail (pole.x - std::cos (a) * 18.0f * s, pole.y - std::sin (a) * 18.0f * s);
    stand (pole);
    g.setColour (Colour (0xff0b0b0c)); g.drawLine (pole.x, pole.y, tail.x, tail.y, 2.6f * s);
    Graphics::ScopedSaveState ss (g);
    g.addTransform (juce::AffineTransform::rotation (a).translated (tail));
    if (type == 2)   // ribbon
    {
        const Rectangle<float> body (0.0f, -15.0f * s, 64.0f * s, 30.0f * s);
        g.setColour (Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (body.translated (2.0f, 3.0f), 12.0f * s);
        g.setGradientFill (ColourGradient (Colour (0xff3a3326), 0.0f, body.getY(), Colour (0xff0e0c09), 0.0f, body.getBottom(), false));
        g.fillRoundedRectangle (body, 12.0f * s);
        const auto grille = body.reduced (12.0f * s, 4.0f * s);
        g.setGradientFill (ColourGradient (Colour (0xffd9dde3), 0.0f, grille.getY(), Colour (0xff6a707a), 0.0f, grille.getBottom(), false));
        g.fillRoundedRectangle (grille, 6.0f * s);
        g.setColour (Colours::black.withAlpha (0.5f));
        for (float x = grille.getX() + 3.0f * s; x < grille.getRight() - 2.0f * s; x += 3.0f * s) g.fillRect (x, grille.getY() + 2.0f * s, 1.0f * s, grille.getHeight() - 4.0f * s);
        g.setGradientFill (goldGrad (body)); g.drawRoundedRectangle (body, 12.0f * s, 1.0f * s);
        return;
    }
    // dynamic: black body, silver ball grille
    const Rectangle<float> body (0.0f, -7.0f * s, 64.0f * s, 14.0f * s);
    g.setColour (Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (body.translated (2.0f, 3.0f), 5.0f * s);
    g.setGradientFill (ColourGradient (Colour (0xff3a3b40), 0.0f, body.getY(), Colour (0xff060607), 0.0f, body.getBottom(), false));
    g.fillRoundedRectangle (body, 5.0f * s);
    g.setGradientFill (chrome ({ 54.0f * s, -8.0f * s, 6.0f * s, 16.0f * s })); g.fillRect (54.0f * s, -7.5f * s, 4.0f * s, 15.0f * s);
    const Rectangle<float> head (58.0f * s, -9.0f * s, 24.0f * s, 18.0f * s);
    g.setGradientFill (ColourGradient (Colour (0xffd5d9df), 0.0f, head.getY(), Colour (0xff4a4f57), 0.0f, head.getBottom(), false));
    g.fillRoundedRectangle (head, 8.0f * s);
    Graphics::ScopedSaveState s2 (g);
    Path clip; clip.addRoundedRectangle (head, 8.0f * s); g.reduceClipRegion (clip);
    g.setColour (Colours::black.withAlpha (0.35f));
    for (float x = head.getX() - head.getHeight(); x < head.getRight(); x += 2.4f * s) { g.drawLine (x, head.getBottom(), x + head.getHeight(), head.getY(), 0.6f); g.drawLine (x, head.getY(), x + head.getHeight(), head.getBottom(), 0.6f); }
}

/** The cabinet front: basket-weave grille, two mics and the RC monogram. */
class CabFront final : public juce::Component
{
public:
    explicit CabFront (ApolloAudioProcessor& p) : proc (p) { setInterceptsMouseClicks (false, false); }
    void paint (Graphics& g) override
    {
        auto& s = proc.apvts;
        const auto b = getLocalBounds().toFloat();
        g.setGradientFill (ColourGradient (Colour (0xff1c1a18), 0.0f, b.getY(), Colour (0xff060606), 0.0f, b.getBottom(), false));
        g.fillRoundedRectangle (b, 6.0f);
        texture (g, tex().grain, b, 6.0f, 1.0f);
        const auto mesh = b.reduced (14.0f, 12.0f);
        {
            Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (mesh.toNearestInt());
            g.setColour (Colour (0xff121214)); g.fillRect (mesh);
            for (float y = mesh.getY(); y < mesh.getBottom(); y += 6.0f)            // basket weave
                for (float x = mesh.getX() + (((int) ((y - mesh.getY()) / 6.0f)) % 2 ? 3.0f : 0.0f); x < mesh.getRight(); x += 6.0f)
                {
                    g.setColour (Colours::white.withAlpha (0.07f)); g.fillRect (x, y + 1.0f, 3.0f, 1.2f);
                    g.setColour (Colours::black.withAlpha (0.5f)); g.fillRect (x + 3.0f, y + 1.0f, 1.0f, 4.0f);
                }
            g.setGradientFill (ColourGradient (Colour (0xff6f9bff).withAlpha (0.10f), mesh.getCentreX(), mesh.getY() - 20.0f, Colours::black.withAlpha (0.55f), mesh.getX(), mesh.getBottom() + 60.0f, true));
            g.fillRect (mesh);
        }
        g.setColour (Colours::black.withAlpha (0.85f)); g.drawRoundedRectangle (mesh.expanded (2.0f), 4.0f, 2.0f);
        g.setGradientFill (goldGrad (b)); g.drawRoundedRectangle (b.reduced (1.0f), 6.0f, 1.6f);
        g.setGradientFill (goldGrad (mesh)); g.drawRoundedRectangle (mesh.expanded (5.0f), 5.0f, 0.9f);
        const float sc = mesh.getHeight() / 160.0f;
        rcMonogram (g, { mesh.getCentreX(), mesh.getCentreY() - 8.0f * sc }, 44.0f * sc, 0.16f);
        drawMic (g, (int) s.getRawParameterValue ("cab_mic_a")->load(), { mesh.getX() + mesh.getWidth() * 0.27f, mesh.getBottom() - 4.0f }, 1.05f * sc, 1.0f);
        drawMic (g, (int) s.getRawParameterValue ("cab_mic_b")->load(), { mesh.getX() + mesh.getWidth() * 0.74f, mesh.getBottom() - 4.0f }, 1.05f * sc, -1.0f);
        if (! isOn (s, "cab_on")) { g.setColour (Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (b, 6.0f); }
    }
private:
    ApolloAudioProcessor& proc;
};

/** Small "room" picture: a stained window with beams, as in a venue preview. */
void roomPicture (Graphics& g, Rectangle<float> r)
{
    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (r.toNearestInt());
    g.setGradientFill (ColourGradient (Colour (0xff0f1a3a), 0.0f, r.getY(), Colour (0xff04060c), 0.0f, r.getBottom(), false)); g.fillRect (r);
    for (int i = 0; i < 4; ++i)
    {
        const float aw = r.getWidth() * (0.5f + 0.15f * (float) i);
        g.setColour (Colour (0xff1c2a4c).withAlpha (0.8f)); g.strokePath (lancet ({ r.getCentreX() - aw * 0.5f, r.getY() + 8.0f + 6.0f * (float) i, aw, r.getHeight() }), juce::PathStrokeType (2.0f));
    }
    stainedWindow (g, { r.getCentreX() - 18.0f, r.getY() + 22.0f, 36.0f, 70.0f }, 21, 1.0f);
    const PointF src (r.getRight() - 16.0f, r.getY() + 6.0f);
    Path beam; beam.startNewSubPath (src.x - 4.0f, src.y); beam.lineTo (src.x + 4.0f, src.y); beam.lineTo (r.getCentreX() - 10.0f, r.getBottom()); beam.lineTo (r.getCentreX() - 60.0f, r.getBottom()); beam.closeSubPath();
    g.setGradientFill (ColourGradient (Colour (0xffbcd6ff).withAlpha (0.4f), src.x, src.y, Colours::transparentWhite, r.getCentreX(), r.getBottom(), false)); g.fillPath (beam);
    glow (g, src, 18.0f, Colour (0xffd4e4ff), 0.6f);
    for (int k = 0; k < 9; ++k) candle (g, { r.getX() + 14.0f + (float) k * (r.getWidth() - 28.0f) / 8.0f, r.getBottom() - 14.0f }, 0.55f);
    g.setGradientFill (ColourGradient (Colour (0xffffe6b0).withAlpha (0.35f), r.getCentreX(), r.getBottom() - 30.0f, Colours::transparentWhite, r.getCentreX(), r.getBottom() - 60.0f, true));
    g.fillRect (r);
}

void dropdownLabel (Graphics& g, const juce::String& s, Rectangle<int> r)
{
    g.setColour (text.withAlpha (0.92f)); g.setFont (font (12.5f, W::SemiBold, 0.06f));
    g.drawText (s.toUpperCase(), r, juce::Justification::centredLeft);
}

class RigPage final : public juce::Component
{
public:
    explicit RigPage (ApolloAudioProcessor& p) : proc (p), front (p),
        mix (p.apvts, "cab_mic_mix", "", "ampk"), room (p.apvts, "cab_room", "", "ampk")
    {
        auto& s = p.apvts;
        setInterceptsMouseClicks (false, true);
        for (int i = 0; i < 3; ++i) addAndMakeVisible (heads.add (new AmpHead (s, i)));
        addAndMakeVisible (front);
        auto addChoice = [&s, this] (juce::ComboBox& box, const char* id, std::unique_ptr<APVTS::ComboBoxAttachment>& att)
        {
            if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (id))) box.addItemList (c->choices, 1);
            box.onChange = [this] { front.repaint(); };
            addAndMakeVisible (box);
            att = std::make_unique<APVTS::ComboBoxAttachment> (s, id, box);
        };
        addChoice (cabType, "cab_type", cabAtt);
        addChoice (micA, "cab_mic_a", micAAtt);
        addChoice (micB, "cab_mic_b", micBAtt);
        for (auto* k : { &mix, &room }) { k->setStyle ("ampk", goldMid); addAndMakeVisible (k); }
        auto add = [&] (const char* n, const char* prm, Colour c, std::vector<std::pair<juce::String, juce::String>> ks, int seed)
        { addAndMakeVisible (plates.add (new PedalPlate (s, n, prm, c, std::move (ks), seed))); };
        add ("Harmony",    "mv_on",   Colour (0xff3fcf8a), { { "mv1_semi", "Interval" }, { "mv1_level", "Voice" }, { "mv_dry", "Dry" } }, 101);
        add ("Compressor", "comp_on", Colour (0xff3f8cff), { { "comp_thresh", "Sustain" }, { "comp_ratio", "Ratio" }, { "comp_makeup", "Level" } }, 102);
        add ("Overdrive",  "od1_on",  Colour (0xffff5a3a), { { "od1_drive", "Drive" }, { "od1_tone", "Tone" }, { "od1_level", "Level" } }, 103);
        add ("Gold Drive", "od2_on",  Colour (0xffe3b23c), { { "od2_gain", "Gain" }, { "od2_treble", "Treble" }, { "od2_level", "Output" } }, 104);
        add ("Chorus",     "cho_on",  Colour (0xff3fa8ff), { { "cho_rate", "Rate" }, { "cho_depth", "Depth" }, { "cho_mix", "Mix" } }, 105);
        add ("Delay",      "dly_on",  Colour (0xffff8a2a), { { "dly_time", "Time" }, { "dly_fb", "Repeats" }, { "dly_mix", "Mix" } }, 106);
        add ("Reverb",     "rev_on",  Colour (0xffa76cff), { { "rev_decay", "Decay" }, { "rev_tone", "Tone" }, { "rev_mix", "Mix" } }, 107);
        setAmp ((int) s.getRawParameterValue ("amp_type")->load());
    }
    void setAmp (int a) { activeAmp = juce::jlimit (0, 2, a); for (auto* h : heads) h->setSelected (h->ampIndex() == activeAmp); repaint(); }

    void paint (Graphics& g) override
    {
        if (! art.isValid()) renderArt();
        g.drawImageAt (art, 0, 0);
        for (auto* h : heads)
            if (h->ampIndex() == activeAmp)
            {
                const auto hb = h->getBounds().toFloat();
                glow (g, { hb.getCentreX(), ledgeY + 4.0f }, hb.getWidth() * 0.5f, skins[activeAmp].accent, 0.22f);
            }
        auto& s = proc.apvts;
        g.setColour (text.withAlpha (0.9f)); g.setFont (font (12.5f, W::SemiBold, 0.08f));
        g.drawText ("MIX", mix.getX() - 20, mix.getY() - 20, mix.getWidth() + 40, 16, juce::Justification::centred);
        g.drawText ("ROOM", room.getX() - 20, room.getY() - 20, room.getWidth() + 40, 16, juce::Justification::centred);
        g.setColour (textDim); g.setFont (font (11.5f, W::Medium));
        auto pct = [&s] (const char* id) { const float v = s.getRawParameterValue (id)->load(); return juce::String (v, v >= 99.95f ? 0 : 1) + "%"; };
        g.drawText (pct ("cab_mic_mix"), mix.getX() - 20, mix.getBottom() + 2, mix.getWidth() + 40, 14, juce::Justification::centred);
        g.drawText (pct ("cab_room"), room.getX() - 20, room.getBottom() + 2, room.getWidth() + 40, 14, juce::Justification::centred);
    }
    void resized() override
    {
        const int order[3] { 2, 0, 1 };
        const int xs[3] { 42, 452, 845 }, ws[3] { 394, 377, 394 };
        for (int i = 0; i < 3; ++i)
            for (auto* h : heads)
                if (h->ampIndex() == order[i])
                {
                    const int hh = juce::roundToInt (180.0f * (float) ws[i] / 394.0f);
                    h->setBounds (xs[i], 368 - hh, ws[i], hh);
                }
        ledgeY = 368.0f;
        front.setBounds (302, 400, 684, 184);
        cabType.setBounds (34, 424, 244, 28);
        micA.setBounds (34, 476, 244, 28);
        micB.setBounds (34, 528, 244, 28);
        mix.setBounds (1006, 430, 66, 46);
        room.setBounds (1006, 516, 66, 46);
        const int pw = 170, gap = (1280 - 2 * 18 - 7 * pw) / 6;
        for (int i = 0; i < plates.size(); ++i) plates[i]->setBounds (18 + i * (pw + gap), 594, pw, 120);
        art = {};
    }
    void refreshState() { for (auto* p : plates) p->repaint(); front.repaint(); repaint (Rectangle<int> (990, 400, 100, 184)); }

private:
    void renderArt()
    {
        art = juce::Image (juce::Image::ARGB, getWidth(), getHeight(), true);
        Graphics g (art);
        // marble ledge the heads stand on
        const Rectangle<float> ledge (6.0f, 366.0f, (float) getWidth() - 12.0f, 30.0f);
        shadow (g, ledge, 4.0f, 16, 6, 0.7f);
        g.setGradientFill (ColourGradient (Colour (0xff26272c), 0.0f, ledge.getY(), Colour (0xff0b0b0d), 0.0f, ledge.getBottom(), false));
        g.fillRoundedRectangle (ledge, 4.0f);
        {
            Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (ledge.toNearestInt());
            juce::Random r (5);
            for (int i = 0; i < 26; ++i)
            {
                Path v; const float x0 = r.nextFloat() * ledge.getWidth();
                v.startNewSubPath (x0, ledge.getY());
                v.cubicTo (x0 + 30.0f, ledge.getY() + 8.0f, x0 - 20.0f, ledge.getY() + 20.0f, x0 + 50.0f * (r.nextFloat() - 0.3f), ledge.getBottom());
                g.setColour ((i % 4 == 0 ? goldMid : Colours::white).withAlpha (0.05f + 0.07f * r.nextFloat())); g.strokePath (v, juce::PathStrokeType (0.8f + r.nextFloat()));
            }
        }
        g.setGradientFill (goldGrad (ledge)); g.fillRect (ledge.getX(), ledge.getY(), ledge.getWidth(), 1.5f);
        g.fillRect (ledge.getX(), ledge.getBottom() - 2.0f, ledge.getWidth(), 1.5f);
        // cabinet body under the ledge
        const Rectangle<float> body (8.0f, 396.0f, (float) getWidth() - 16.0f, 192.0f);
        g.setGradientFill (ColourGradient (Colour (0xff1c1a18), 0.0f, body.getY(), Colour (0xff060606), 0.0f, body.getBottom(), false));
        g.fillRect (body);
        texture (g, tex().grain, body, 0.0f, 1.0f);
        filigree (g, body, goldMid, 808, 0.16f, 1.0f);
        g.setGradientFill (goldGrad (body)); g.drawRect (body, 1.4f);
        // side panels
        auto panel = [&g] (Rectangle<float> r)
        {
            g.setColour (Colour (0xf00d0d10)); g.fillRoundedRectangle (r, 8.0f);
            g.setColour (Colours::white.withAlpha (0.10f)); g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
            g.setGradientFill (goldGrad (r)); g.drawRoundedRectangle (r.expanded (3.0f), 10.0f, 1.0f);
        };
        panel ({ 18.0f, 404.0f, 276.0f, 176.0f });
        panel ({ 996.0f, 404.0f, 86.0f, 176.0f });
        const Rectangle<float> pic (1090.0f, 404.0f, 174.0f, 176.0f);
        roomPicture (g, pic);
        g.setGradientFill (goldGrad (pic)); g.drawRect (pic.expanded (2.0f), 2.0f);
        dropdownLabel (g, "Cabinet", { 34, 406, 200, 16 });
        dropdownLabel (g, "Mic A", { 34, 458, 200, 16 });
        dropdownLabel (g, "Mic B", { 34, 510, 200, 16 });
    }

    ApolloAudioProcessor& proc;
    juce::OwnedArray<AmpHead> heads; CabFront front;
    juce::ComboBox cabType, micA, micB; std::unique_ptr<APVTS::ComboBoxAttachment> cabAtt, micAAtt, micBAtt;
    Knob mix, room;
    juce::OwnedArray<PedalPlate> plates; int activeAmp = 0; float ledgeY = 368.0f; juce::Image art;
};

//==============================================================================
// Detail pages
//==============================================================================
class CabPage final : public juce::Component
{
public:
    explicit CabPage (ApolloAudioProcessor& pr) : proc (pr), front (pr),
        mix (pr.apvts, "cab_mic_mix", "Mix", "ring"), room (pr.apvts, "cab_room", "Room", "ring"),
        loCut (pr.apvts, "cab_locut", "Low Cut", "ring"), hiCut (pr.apvts, "cab_hicut", "High Cut", "ring"), level (pr.apvts, "cab_level", "Level", "ring")
    {
        auto& s = pr.apvts;
        setInterceptsMouseClicks (false, true);
        auto addChoice = [&s, this] (juce::ComboBox& box, const char* id, std::unique_ptr<APVTS::ComboBoxAttachment>& att)
        {
            if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (id))) box.addItemList (c->choices, 1);
            box.onChange = [this] { front.repaint(); };
            addAndMakeVisible (box);
            att = std::make_unique<APVTS::ComboBoxAttachment> (s, id, box);
        };
        addChoice (type, "cab_type", typeAtt);
        addChoice (micA, "cab_mic_a", micAAtt);
        addChoice (micB, "cab_mic_b", micBAtt);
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
        power.onStateChange = [this] { front.repaint(); };
        addAndMakeVisible (power);
        powerAtt = std::make_unique<APVTS::ButtonAttachment> (s, "cab_on", power);
        for (auto* k : { &mix, &room, &loCut, &hiCut, &level }) addAndMakeVisible (k);
        addAndMakeVisible (front);
        refresh();
    }
    void refresh() { irName.setText (proc.getUserIRName(), juce::dontSendNotification); front.repaint(); }
    void paint (Graphics& g) override
    {
        ornatePanel (g, panel.toFloat(), 12.0f, 21);
        dropdownLabel (g, "Cabinet", type.getBounds().translated (0, -20).withHeight (16));
        dropdownLabel (g, "Mic A", micA.getBounds().translated (0, -20).withHeight (16));
        dropdownLabel (g, "Mic B", micB.getBounds().translated (0, -20).withHeight (16));
        g.setColour (text.withAlpha (0.9f)); g.setFont (font (12.5f, W::SemiBold, 0.06f));
        g.drawText ("CABINET ON", power.getX() - 100, power.getY(), 94, power.getHeight(), juce::Justification::centredRight);
    }
    void resized() override
    {
        front.setBounds (190, 216, 900, 262);
        panel = { 90, 494, 1100, 212 };
        type.setBounds (118, 540, 260, 30);
        load.setBounds (118, 594, 96, 28); irName.setBounds (222, 594, 160, 28);
        micA.setBounds (410, 540, 230, 30);
        micB.setBounds (410, 600, 230, 30);
        power.setBounds (1140, 508, 40, 22);
        int x = 676;
        for (auto* k : { &mix, &room, &loCut, &hiCut, &level }) { k->setBounds (x, 548, 86, 100); x += 98; }
    }
private:
    ApolloAudioProcessor& proc; CabFront front;
    juce::ComboBox type, micA, micB; std::unique_ptr<APVTS::ComboBoxAttachment> typeAtt, micAAtt, micBAtt;
    juce::TextButton load; juce::Label irName; juce::ToggleButton power; std::unique_ptr<APVTS::ButtonAttachment> powerAtt;
    Knob mix, room, loCut, hiCut, level; std::unique_ptr<juce::FileChooser> chooser; Rectangle<int> panel;
};

class EqPage final : public juce::Component
{
public:
    explicit EqPage (APVTS& s) : state (s), curve (s)
    {
        setInterceptsMouseClicks (false, true);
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
        panel = Rectangle<int> (110, 220, getWidth() - 220, 486);
        auto r = panel.reduced (26, 20);
        auto head = r.removeFromTop (26);
        power.setBounds (head.removeFromRight (40)); head.removeFromRight (12); flat.setBounds (head.removeFromRight (64).reduced (0, 1));
        r.removeFromTop (14);
        curve.setBounds (r.removeFromTop (190));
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
        smooth.setButtonText ("SMOOTH TRANSPOSE"); smooth.setColour (juce::ToggleButton::tickColourId, accent); smooth.setColour (juce::ToggleButton::textColourId, text);
        addAndMakeVisible (smooth);
        smoothAtt = std::make_unique<APVTS::ButtonAttachment> (s, "transpose_hq", smooth);
        setSize (300, 296);
    }
    void paint (Graphics& g) override
    {
        g.setColour (text); g.setFont (display (15.0f, true, 0.08f)); g.drawText ("SETTINGS", 0, 0, 200, 22, juce::Justification::centredLeft);
        sectionLabel (g, "Guitar input", { 0, 34, 140, 14 });
        sectionLabel (g, "Oversampling", { 160, 34, 140, 14 });
        g.setColour (Colours::white.withAlpha (0.07f)); g.fillRect (0, 96, getWidth(), 1); g.fillRect (0, 222, getWidth(), 1);
        g.setColour (textDim); g.setFont (font (10.5f));
        g.drawText ("Off: tighter feel. On: smoother on held chords.", 0, 276, getWidth(), 16, juce::Justification::centredLeft);
    }
    void resized() override
    {
        source.setBounds (0, 52, 146, 32); quality.setBounds (160, 52, 140, 32);
        gate.setBounds (0, 132, 150, 28);
        gateKnob.setBounds (190, 108, 84, 100);
        smooth.setBounds (0, 252, 220, 28);
    }
private:
    juce::ComboBox source, quality; std::unique_ptr<APVTS::ComboBoxAttachment> sourceAtt, qualityAtt;
    juce::ToggleButton gate, smooth; std::unique_ptr<APVTS::ButtonAttachment> gateAtt, smoothAtt; Knob gateKnob;
};

//==============================================================================
// Tuner and transpose widgets
//==============================================================================
class TunerPanel final : public juce::Component
{
public:
    explicit TunerPanel (ApolloAudioProcessor& p) : proc (p)
    {
        mute.setButtonText ("MUTE OUTPUT"); mute.setColour (juce::ToggleButton::tickColourId, accent); mute.setColour (juce::ToggleButton::textColourId, text);
        mute.setToggleState (proc.tunerMute.load(), juce::dontSendNotification);
        mute.onClick = [this] { proc.tunerMute.store (mute.getToggleState()); };
        addAndMakeVisible (mute);
        close.setButtonText ("DONE"); close.onClick = [this] { if (onClose) onClose(); };
        addAndMakeVisible (close);
        for (auto* b : { &refDown, &refUp }) addAndMakeVisible (b);
        refDown.setButtonText ("-"); refUp.setButtonText ("+");
        refDown.onClick = [this] { refHz = juce::jmax (420, refHz - 1); repaint(); };
        refUp.onClick   = [this] { refHz = juce::jmin (460, refHz + 1); repaint(); };
    }
    std::function<void()> onClose;

    void tick()
    {
        int s1, n1, s2, n2;
        const int ready = proc.tunerFifo.getNumReady();
        proc.tunerFifo.prepareToRead (ready, s1, n1, s2, n2);
        if (n1 > 0) det.push (proc.tunerData.data() + s1, n1, proc.getTunerRate());
        if (n2 > 0) det.push (proc.tunerData.data() + s2, n2, proc.getTunerRate());
        proc.tunerFifo.finishedRead (n1 + n2);
        const float f = det.detect();
        if (f > 0.0f)
        {
            const float midi = 69.0f + 12.0f * std::log2 (f / (float) refHz);
            const int note = (int) std::lround (midi);
            const float c = (midi - (float) note) * 100.0f;
            if (note != lastNote) { cents = c; lastNote = note; } else cents += 0.35f * (c - cents);
            freq = f; holdFrames = 12;
        }
        else if (holdFrames > 0 && --holdFrames == 0) lastNote = -1;
        repaint();
    }
    void paint (Graphics& g) override
    {
        g.setColour (Colours::black.withAlpha (0.55f)); g.fillAll();
        const auto box = panel.toFloat();
        ornatePanel (g, box, 16.0f, 77);
        g.setGradientFill (goldGrad (box)); g.setFont (display (18.0f, true, 0.3f));
        g.drawText ("TUNER", box.withHeight (44.0f).translated (0.0f, 10.0f), juce::Justification::centred);
        const bool has = lastNote >= 0;
        const bool inTune = has && std::abs (cents) < 3.0f;
        const auto c = PointF (box.getCentreX(), box.getY() + 210.0f);
        const float R = 150.0f;
        // scale
        for (int i = -50; i <= 50; i += 5)
        {
            const float a = juce::degreesToRadians ((float) i * 1.2f);
            const bool major = i % 25 == 0;
            const float r0 = R - (major ? 18.0f : 10.0f);
            g.setColour ((i == 0 ? Colour (0xff59e07a) : goldMid).withAlpha (major ? 0.95f : 0.5f));
            g.drawLine (c.x + std::sin (a) * r0, c.y - std::cos (a) * r0, c.x + std::sin (a) * R, c.y - std::cos (a) * R, major ? 2.0f : 1.2f);
        }
        g.setColour (textDim); g.setFont (font (10.0f, W::SemiBold));
        for (int i : { -50, -25, 25, 50 })
        {
            const float a = juce::degreesToRadians ((float) i * 1.2f);
            g.drawText ((i > 0 ? "+" : "") + juce::String (i), Rectangle<float> (c.x + std::sin (a) * (R + 16.0f) - 16.0f, c.y - std::cos (a) * (R + 16.0f) - 7.0f, 32.0f, 14.0f), juce::Justification::centred);
        }
        // needle
        if (has)
        {
            const float a = juce::degreesToRadians (juce::jlimit (-50.0f, 50.0f, cents) * 1.2f);
            const Colour col = inTune ? Colour (0xff59e07a) : (std::abs (cents) < 15.0f ? accent : Colour (0xffff6a3a));
            const PointF tip (c.x + std::sin (a) * (R - 4.0f), c.y - std::cos (a) * (R - 4.0f));
            glow (g, tip, 22.0f, col, 0.6f);
            g.setColour (col); g.drawLine (c.x, c.y, tip.x, tip.y, 3.0f);
        }
        g.setGradientFill (goldGrad ({ c.x - 8.0f, c.y - 8.0f, 16.0f, 16.0f })); g.fillEllipse (c.x - 7.0f, c.y - 7.0f, 14.0f, 14.0f);
        // note name
        static const char* const names[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const auto noteR = Rectangle<float> (box.getX(), c.y - 112.0f, box.getWidth(), 70.0f);
        if (has)
        {
            g.setFont (display (66.0f, true, 0.02f));
            if (inTune) glowText (g, names[lastNote % 12], noteR, juce::Justification::centred, Colour (0xff59e07a), 3.0f);
            g.setGradientFill (inTune ? ColourGradient (Colour (0xffb9ffcc), 0.0f, noteR.getY(), Colour (0xff3fcf6a), 0.0f, noteR.getBottom(), false) : goldGrad (noteR.reduced (0.0f, 10.0f)));
            g.drawText (names[lastNote % 12], noteR, juce::Justification::centred);
            g.setColour (textDim); g.setFont (font (13.0f, W::Medium));
            g.drawText (juce::String (lastNote / 12 - 1) + "   " + juce::String (freq, 1) + " Hz   " + (cents >= 0.0f ? "+" : "") + juce::String (cents, 1) + " cents",
                        Rectangle<float> (box.getX(), c.y + 16.0f, box.getWidth(), 18.0f), juce::Justification::centred);
        }
        else
        {
            g.setColour (textDim); g.setFont (font (14.0f, W::Medium));
            g.drawText ("Play a string", noteR, juce::Justification::centred);
        }
        g.setColour (text.withAlpha (0.85f)); g.setFont (font (12.0f, W::SemiBold, 0.08f));
        g.drawText ("A4 = " + juce::String (refHz) + " Hz", refDown.getRight() + 4, refDown.getY(), refUp.getX() - refDown.getRight() - 8, refDown.getHeight(), juce::Justification::centred);
    }
    void resized() override
    {
        panel = Rectangle<int> (0, 0, 460, 360).withCentre (getLocalBounds().getCentre().translated (0, 40));
        const int by = panel.getBottom() - 54;
        mute.setBounds (panel.getX() + 26, by, 150, 28);
        refDown.setBounds (panel.getCentreX() - 76, by + 1, 26, 26);
        refUp.setBounds (panel.getCentreX() + 50, by + 1, 26, 26);
        close.setBounds (panel.getRight() - 112, by, 86, 28);
    }
    void mouseUp (const juce::MouseEvent& e) override { if (! panel.contains (e.getPosition()) && onClose) onClose(); }
private:
    ApolloAudioProcessor& proc; PitchDetector det;
    juce::ToggleButton mute; juce::TextButton close, refDown, refUp;
    Rectangle<int> panel; int refHz = 440, lastNote = -1, holdFrames = 0; float cents = 0.0f, freq = 0.0f;
};

/** Header control: < TRANSPOSE -2 > (semitones). Click the value to reset. */
class TransposeControl final : public juce::Component
{
public:
    explicit TransposeControl (APVTS& s) : state (s) { setRepaintsOnMouseActivity (true); }
    void paint (Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        const int st = (int) std::lround (state.getRawParameterValue ("transpose")->load());
        g.setColour (Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (r, 5.0f);
        g.setColour (st != 0 ? accent.withAlpha (0.8f) : Colours::white.withAlpha (0.28f)); g.drawRoundedRectangle (r, 5.0f, 1.0f);
        const float aw = 24.0f;
        for (int side = 0; side < 2; ++side)
        {
            const auto ar = side ? r.withLeft (r.getRight() - aw) : r.withWidth (aw);
            const bool hot = isMouseOver() && ar.contains (getMouseXYRelative().toFloat());
            const auto c = ar.getCentre();
            Path p;
            if (side) { p.startNewSubPath (c.x - 2.5f, c.y - 4.5f); p.lineTo (c.x + 2.5f, c.y); p.lineTo (c.x - 2.5f, c.y + 4.5f); }
            else      { p.startNewSubPath (c.x + 2.5f, c.y - 4.5f); p.lineTo (c.x - 2.5f, c.y); p.lineTo (c.x + 2.5f, c.y + 4.5f); }
            g.setColour (hot ? text : textDim); g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (textDim); g.setFont (font (9.5f, W::SemiBold, 0.16f));
        g.drawText ("TRANSPOSE", getLocalBounds().withTrimmedLeft (28), juce::Justification::centredLeft);
        g.setColour (st != 0 ? accent : text); g.setFont (font (13.0f, W::SemiBold));
        g.drawText ((st > 0 ? "+" : "") + juce::String (st), getLocalBounds().withTrimmedRight (30), juce::Justification::centredRight);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const int st = (int) std::lround (state.getRawParameterValue ("transpose")->load());
        if (e.x < 26)                      setParam (state, "transpose", (float) juce::jmax (-12, st - 1));
        else if (e.x > getWidth() - 26)    setParam (state, "transpose", (float) juce::jmin (12, st + 1));
        else                               setParam (state, "transpose", 0.0f);
        repaint();
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        const int st = (int) std::lround (state.getRawParameterValue ("transpose")->load());
        setParam (state, "transpose", (float) juce::jlimit (-12, 12, st + (w.deltaY > 0 ? 1 : -1))); repaint();
    }
private:
    APVTS& state;
};

class TunerButton final : public juce::Button
{
public:
    TunerButton() : juce::Button ("Tuner") {}
    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (r, 5.0f);
        g.setColour (Colours::white.withAlpha (down ? 0.16f : (over ? 0.08f : 0.0f))); g.fillRoundedRectangle (r, 5.0f);
        g.setColour (Colours::white.withAlpha (0.28f)); g.drawRoundedRectangle (r, 5.0f, 1.0f);
        const PointF c (r.getX() + 16.0f, r.getCentreY());          // tuning fork
        g.setColour (over ? ui::text : ui::textDim);
        g.drawLine (c.x - 3.0f, c.y - 7.0f, c.x - 3.0f, c.y + 1.0f, 1.6f); g.drawLine (c.x + 3.0f, c.y - 7.0f, c.x + 3.0f, c.y + 1.0f, 1.6f);
        Path u; u.addCentredArc (c.x, c.y + 1.0f, 3.0f, 3.0f, 0.0f, juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi * 3.0f, true);
        g.strokePath (u, juce::PathStrokeType (1.6f)); g.drawLine (c.x, c.y + 4.0f, c.x, c.y + 8.0f, 1.6f);
        g.setFont (font (10.5f, W::SemiBold, 0.16f));
        g.drawText ("TUNER", r.withTrimmedLeft (28.0f), juce::Justification::centredLeft);
    }
};

class TabBar final : public juce::Component
{
public:
    juce::StringArray names { "AMP", "CAB", "PEDALS", "EQ", "FX" };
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
    ~Content() override { proc.tunerActive.store (false); }

    explicit Content (ApolloAudioProcessor& pr)
        : proc (pr), rig (pr),
          pedals ("Pre", "Pedals", "", Colour (0xff3fcf8a)),
          cab (pr), eq (pr.apvts),
          fx ("Post", "Effects", "", Colour (0xff3fa8ff)),
          inKnob (pr.apvts, "in_gain", "", "ampk"), outKnob (pr.apvts, "out_gain", "", "ampk"),
          prev (IconButton::prev), next (IconButton::next), more (IconButton::dots),
          updater (JucePlugin_VersionString), transpose (pr.apvts), tuner (pr)
    {
        auto& s = pr.apvts;
        pedals.board.add (new Pedal (s, "Harmony", "Multi Voicer", "AP-01", "mv_on", Colour (0xff3fcf8a),
                                     { { "mv_dry", "Dry" }, { "mv1_semi", "Voice 1" }, { "mv1_level", "Level 1" }, { "mv2_semi", "Voice 2" }, { "mv2_level", "Level 2" } }, 3, 501));
        pedals.board.add (new Pedal (s, "Compressor", "Sustain", "AP-02", "comp_on", Colour (0xff3f8cff),
                                     { { "comp_thresh", "Thresh" }, { "comp_ratio", "Ratio" }, { "comp_makeup", "Level" }, { "comp_attack", "Attack" }, { "comp_release", "Release" }, { "comp_mix", "Blend" } }, 3, 502));
        pedals.board.add (new Pedal (s, "Overdrive", "Mid Drive", "AP-03", "od1_on", Colour (0xffff5a3a), { { "od1_drive", "Drive" }, { "od1_tone", "Tone" }, { "od1_level", "Level" } }, 3, 503));
        pedals.board.add (new Pedal (s, "Gold Drive", "Transparent", "AP-04", "od2_on", Colour (0xffe3b23c), { { "od2_gain", "Gain" }, { "od2_treble", "Treble" }, { "od2_level", "Output" } }, 3, 504));
        fx.board.pedalW = 236; fx.board.gap = 40;
        fx.board.add (new Pedal (s, "Chorus", "Stereo", "AP-05", "cho_on", Colour (0xff3fa8ff), { { "cho_rate", "Rate" }, { "cho_depth", "Depth" }, { "cho_mix", "Mix" } }, 3, 505));
        fx.board.add (new DelayPedal (s));
        fx.board.add (new Pedal (s, "Reverb", "Hall", "AP-07", "rev_on", Colour (0xffa76cff), { { "rev_decay", "Decay" }, { "rev_tone", "Tone" }, { "rev_mix", "Mix" } }, 3, 507));

        pages = { &rig, &cab, &pedals, &eq, &fx };
        for (auto* p : pages) addChildComponent (p);
        reflections = { nullptr, nullptr, &pedals.refl, nullptr, &fx.refl };

        tabs.onSelect = [this] (int i) { showPage (i, true); };
        addAndMakeVisible (tabs);

        const auto& fp = ApolloAudioProcessor::getFactoryPresets();
        { const int i = juce::jlimit (0, (int) fp.size() - 1, proc.getCurrentProgram()); presetName = juce::String (i + 1).paddedLeft ('0', 2) + " - " + fp[(size_t) i].name; }
        prev.onClick = [this] { stepPreset (-1); }; next.onClick = [this] { stepPreset (1); };
        more.onClick = [this] { showMoreMenu(); };
        for (auto* b : { &prev, &next, &more }) addAndMakeVisible (b);
        addAndMakeVisible (transpose); addAndMakeVisible (tunerButton);
        tunerButton.onClick = [this] { setTuner (true); };
        tuner.onClose = [this] { setTuner (false); };
        addChildComponent (tuner);
        for (auto* k : { &inKnob, &outKnob }) { k->setStyle ("ampk", goldMid); addAndMakeVisible (k); }

        // over-the-air updates
        installButton.setButtonText ("INSTALL UPDATE");
        installButton.setToggleState (true, juce::dontSendNotification);
        installButton.onClick = [this] { startInstall(); };
        dismissButton.setButtonText ("LATER");
        dismissButton.onClick = [this] { bannerVisible = false; layoutUpdate(); repaint(); };
        addChildComponent (installButton); addChildComponent (dismissButton);
        updater.onAvailable = [this] (const apollo::Updater::Info& info) { update = info; bannerVisible = true; layoutUpdate(); repaint(); };
        updater.onProgress = [this] (float p) { progress = p; repaint (bannerArea()); };
        updater.onInstallStarted = [this] (bool ok, const juce::String& msg)
        {
            installing = false;
            status = ok ? juce::String ("Installer started. Close your DAW if it asks, then reopen.") : msg;
            if (ok && proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
                if (auto* app = juce::JUCEApplicationBase::getInstance()) app->systemRequestedQuit();
            layoutUpdate(); repaint();
        };

        setSize (ApolloAudioProcessorEditor::baseW, ApolloAudioProcessorEditor::baseH);
        showPage (0, false);
        updater.check();
    }

    void showPage (int i, bool animate)
    {
        if (i == page) return;
        auto& anim = juce::Desktop::getInstance().getAnimator();
        const int dir = i > page ? 1 : -1;
        for (int k = 0; k < (int) pages.size(); ++k)
            if (k != i && pages[(size_t) k]->isVisible())
            {
                if (animate) anim.animateComponent (pages[(size_t) k], getLocalBounds().translated (-dir * 30, 0), 0.0f, 180, true, 1.0, 1.0);
                pages[(size_t) k]->setVisible (false);
            }
        page = i; tabs.active = i; tabs.repaint();
        auto* p = pages[(size_t) i];
        anim.cancelAnimation (p, false);
        if (animate) { p->setBounds (getLocalBounds().translated (dir * 30, 0)); p->setAlpha (0.0f); p->setVisible (true); anim.animateComponent (p, getLocalBounds(), 1.0f, 260, false, 2.0, 0.0); }
        else         { p->setBounds (getLocalBounds()); p->setAlpha (1.0f); p->setVisible (true); }
        reflDirty = true;
    }

    void tick()
    {
        auto& s = proc.apvts;
        const int a = (int) s.getRawParameterValue ("amp_type")->load();
        if (a != lastAmp) { lastAmp = a; rig.setAmp (a); }
        const int c = (int) s.getRawParameterValue ("cab_type")->load();
        if (c != lastCab) { lastCab = c; cab.refresh(); reflDirty = true; }
        double h = 0.0; int n = 0;
        for (auto* prm : proc.getParameters()) h += (double) prm->getValue() * (double) (++n * 7919 % 1009);
        if (std::abs (h - lastHash) > 1.0e-9) { lastHash = h; reflDirty = true; rig.refreshState(); cab.refresh(); if (page == 3) eq.repaint(); repaint (ioText[0]); repaint (ioText[1]); }
        if (reflDirty && ++reflCounter >= 3)
        {
            reflCounter = 0; reflDirty = false;
            if (auto* r = reflections[(size_t) page]) r->refresh();
        }
        auto decay = [] (float& v, float in) { v = in > v ? in : v * 0.86f; };
        decay (mIn, proc.meterIn.load()); decay (mOut, proc.meterOut.load());
        if (tuner.isVisible()) tuner.tick();
        transpose.repaint();
        repaint (inMeter.expanded (3)); repaint (outMeter.expanded (3));
    }

    void paint (Graphics& g) override
    {
        if (! backdrop.isValid()) { backdrop = renderBackdrop (getWidth(), getHeight()); renderHeader(); }
        g.drawImageAt (backdrop, 0, 0);
        g.drawImageAt (header, 0, 0);
        g.setColour (text); g.setFont (font (13.5f, W::Medium));
        g.drawText (presetName, presetArea.reduced (12, 0).withTrimmedRight (20), juce::Justification::centredLeft);
        Path ar; const float ax = (float) presetArea.getRight() - 16.0f, ay = (float) presetArea.getCentreY();
        ar.startNewSubPath (ax - 4.0f, ay - 2.0f); ar.lineTo (ax, ay + 2.0f); ar.lineTo (ax + 4.0f, ay - 2.0f);
        g.setColour (text.withAlpha (0.8f)); g.strokePath (ar, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        auto value = [&] (const char* id) { return juce::String (proc.apvts.getRawParameterValue (id)->load(), 1) + " dB"; };
        g.setColour (text.withAlpha (0.8f)); g.setFont (font (12.0f, W::Medium));
        g.drawText (value ("in_gain"), ioText[0], juce::Justification::centred);
        g.drawText (value ("out_gain"), ioText[1], juce::Justification::centred);
        auto meter = [&g] (Rectangle<int> r, float v)
        {
            const int segs = 18; const float sh = (float) r.getHeight() / (float) segs;
            g.setColour (Colours::black.withAlpha (0.7f)); g.fillRoundedRectangle (r.toFloat().expanded (3.0f), 3.0f);
            g.setGradientFill (goldGrad (r.toFloat())); g.drawRoundedRectangle (r.toFloat().expanded (3.0f), 3.0f, 0.8f);
            const float db = juce::jlimit (-60.0f, 0.0f, juce::Decibels::gainToDecibels (v, -60.0f));
            const int lit = (int) std::round ((db + 60.0f) / 60.0f * (float) segs);
            for (int i = 0; i < segs; ++i)
            {
                const float t = (float) i / (float) (segs - 1);
                const Colour col = t > 0.55f ? Colour (0xffffb04a).interpolatedWith (Colour (0xffff6a2a), (t - 0.55f) / 0.45f) : Colour (0xff3f8cff).interpolatedWith (Colour (0xff8fd0ff), t / 0.55f);
                g.setColour (i < lit ? col : col.withAlpha (0.12f));
                g.fillRect ((float) r.getX(), (float) r.getBottom() - (float) (i + 1) * sh + 1.0f, (float) r.getWidth(), sh - 2.0f);
            }
        };
        meter (inMeter, mIn); meter (outMeter, mOut);
    }
    void paintOverChildren (Graphics& g) override
    {
        if (! update.valid()) return;
        if (update.required)
        {
            g.setColour (Colours::black.withAlpha (0.82f)); g.fillAll();
            const auto box = Rectangle<float> (0.0f, 0.0f, 460.0f, 210.0f).withCentre (getLocalBounds().toFloat().getCentre());
            ornatePanel (g, box, 14.0f, 91);
            g.setGradientFill (goldGrad (box)); g.setFont (display (24.0f, true, 0.08f));
            g.drawText ("UPDATE REQUIRED", box.withHeight (70.0f).translated (0.0f, 16.0f), juce::Justification::centred);
            g.setColour (text); g.setFont (font (13.0f));
            g.drawFittedText ("Version " + update.version + " must be installed to keep using Apollo Trinity." + (update.notes.isNotEmpty() ? "\n" + update.notes : juce::String()),
                              box.reduced (30.0f, 0.0f).withTrimmedTop (78.0f).withHeight (56.0f).toNearestInt(), juce::Justification::centredTop, 3);
            drawUpdateStatus (g, box.withTrimmedTop (box.getHeight() - 36.0f).toNearestInt());
            return;
        }
        if (! bannerVisible) return;
        const auto r = bannerArea().toFloat();
        g.setGradientFill (ColourGradient (Colour (0xf2241c0c), 0.0f, r.getY(), Colour (0xf2120e06), 0.0f, r.getBottom(), false));
        g.fillRect (r);
        g.setGradientFill (goldGrad (r)); g.fillRect (r.getX(), r.getBottom() - 1.0f, r.getWidth(), 1.0f);
        g.setColour (text); g.setFont (font (12.5f, W::SemiBold));
        g.drawText ("Apollo Trinity " + update.version + " is available" + (update.notes.isNotEmpty() ? "  -  " + update.notes : juce::String()),
                    r.withTrimmedLeft (18.0f).withTrimmedRight (260.0f), juce::Justification::centredLeft);
        drawUpdateStatus (g, r.withTrimmedLeft (r.getWidth() - 520.0f).withTrimmedRight (250.0f).toNearestInt());
    }
    void mouseUp (const juce::MouseEvent& e) override { if (presetArea.contains (e.getPosition())) showPresetMenu(); }

    void resized() override
    {
        for (auto* p : pages) p->setBounds (getLocalBounds());
        presetArea = { 480, 136, 228, 26 };
        prev.setBounds (716, 136, 26, 26);
        next.setBounds (744, 136, 26, 26);
        more.setBounds (776, 136, 30, 26);
        tabs.setBounds (340, 175, 600, 27);
        transpose.setBounds (306, 136, 162, 26);
        tunerButton.setBounds (818, 136, 92, 26);
        tuner.setBounds (getLocalBounds());
        inKnob.setBounds (111, 34, 68, 68);   inMeter = { 207, 26, 12, 104 };
        outKnob.setBounds (1101, 34, 68, 68); outMeter = { 1061, 26, 12, 104 };
        ioText[0] = { 85, 132, 120, 16 }; ioText[1] = { 1075, 132, 120, 16 };
        layoutUpdate();
        backdrop = {};
    }

private:
    Rectangle<int> bannerArea() const { return { 0, 0, getWidth(), 34 }; }
    void layoutUpdate()
    {
        const bool show = update.valid() && (bannerVisible || update.required) && ! installing;
        installButton.setVisible (show); dismissButton.setVisible (show && ! update.required);
        if (update.required)
        {
            const auto c = getLocalBounds().getCentre();
            installButton.setBounds (Rectangle<int> (0, 0, 180, 32).withCentre ({ c.x, c.y + 54 }));
        }
        else
        {
            installButton.setBounds (getWidth() - 238, 5, 140, 24);
            dismissButton.setBounds (getWidth() - 90, 5, 72, 24);
        }
        installButton.toFront (false); dismissButton.toFront (false);
    }
    void drawUpdateStatus (Graphics& g, Rectangle<int> r)
    {
        g.setColour (textDim); g.setFont (font (11.5f, W::Medium));
        if (installing) g.drawText ("Downloading... " + juce::String (juce::roundToInt (progress * 100.0f)) + "%", r, juce::Justification::centred);
        else if (status.isNotEmpty()) g.drawText (status, r, juce::Justification::centred);
    }
public:
    void setTuner (bool on)
    {
        proc.tunerActive.store (on);
        tuner.setVisible (on);
        if (on) tuner.toFront (false);
    }
private:
    void startInstall()
    {
        installing = true; progress = 0.0f; status = {};
        updater.install (update);
        layoutUpdate(); repaint();
    }

    void renderHeader()
    {
        header = juce::Image (juce::Image::ARGB, getWidth(), 214, true);
        Graphics g (header);
        const float w = (float) getWidth(), cx = w * 0.5f;
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.6f), 0.0f, 0.0f, Colours::transparentBlack, 0.0f, 214.0f, false));
        g.fillRect (0.0f, 0.0f, w, 214.0f);
        // APOLLO, flanked by fine rules
        const auto brand = Rectangle<float> (cx - 120.0f, 10.0f, 240.0f, 20.0f);
        g.setColour (text.withAlpha (0.88f)); g.setFont (font (15.0f, W::Medium, 0.95f));
        g.drawText ("APOLLO", brand, juce::Justification::centred);
        g.setGradientFill (ColourGradient (goldMid.withAlpha (0.0f), cx - 240.0f, 20.0f, goldMid.withAlpha (0.8f), cx - 80.0f, 20.0f, false)); g.fillRect (cx - 240.0f, 20.0f, 160.0f, 1.0f);
        g.setGradientFill (ColourGradient (goldMid.withAlpha (0.8f), cx + 80.0f, 20.0f, goldMid.withAlpha (0.0f), cx + 240.0f, 20.0f, false)); g.fillRect (cx + 80.0f, 20.0f, 160.0f, 1.0f);
        // :ARCHETYPE:
        g.setColour (Colour (0xffe9dcc0)); g.setFont (display (17.0f, false, 0.36f));
        g.drawText (":ARCHETYPE:", Rectangle<float> (cx - 200.0f, 38.0f, 400.0f, 22.0f), juce::Justification::centred);
        // name
        const auto title = Rectangle<float> (cx - 400.0f, 56.0f, 800.0f, 60.0f);
        g.setFont (display (56.0f, false, 0.02f));
        glowText (g, "RYAN CHASE", title, juce::Justification::centred, accent, 2.5f);
        g.setColour (Colours::black.withAlpha (0.75f)); g.drawText ("RYAN CHASE", title.translated (0.0f, 3.0f), juce::Justification::centred);
        g.setGradientFill (goldGrad (title.reduced (0.0f, 8.0f))); g.drawText ("RYAN CHASE", title, juce::Justification::centred);
        // ornament rule with compass star
        const float oy = 122.0f;
        g.setGradientFill (ColourGradient (goldMid.withAlpha (0.0f), cx - 300.0f, oy, goldMid, cx - 20.0f, oy, false)); g.fillRect (cx - 300.0f, oy, 280.0f, 1.2f);
        g.setGradientFill (ColourGradient (goldMid, cx + 20.0f, oy, goldMid.withAlpha (0.0f), cx + 300.0f, oy, false)); g.fillRect (cx + 20.0f, oy, 280.0f, 1.2f);
        glow (g, { cx, oy }, 26.0f, Colour (0xfffff0c0), 0.45f);
        Path star;
        for (int i = 0; i < 8; ++i)
        {
            const float a = (float) i * juce::MathConstants<float>::pi / 4.0f - juce::MathConstants<float>::halfPi;
            const float rad = (i % 2 == 0) ? (i == 0 || i == 4 ? 14.0f : 9.0f) : 2.0f;
            const PointF p (cx + std::cos (a) * rad, oy + std::sin (a) * rad);
            if (i == 0) star.startNewSubPath (p); else star.lineTo (p);
        }
        star.closeSubPath();
        g.setGradientFill (goldGrad ({ cx - 14.0f, oy - 14.0f, 28.0f, 28.0f })); g.fillPath (star);
        // IO labels
        g.setColour (text.withAlpha (0.92f)); g.setFont (font (14.0f, W::Medium, 0.06f));
        g.drawText ("INPUT", 85, 112, 120, 18, juce::Justification::centred);
        g.drawText ("OUTPUT", 1075, 112, 120, 18, juce::Justification::centred);
        // preset box
        const auto pa = presetArea.toFloat();
        g.setColour (Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (pa, 5.0f);
        g.setColour (Colours::white.withAlpha (0.28f)); g.drawRoundedRectangle (pa.reduced (0.5f), 5.0f, 1.0f);
    }

    void stepPreset (int d)
    {
        const int n = (int) ApolloAudioProcessor::getFactoryPresets().size();
        choosePreset (((proc.getCurrentProgram() + d) % n + n) % n);
    }
    void choosePreset (int i)
    {
        proc.setCurrentProgram (i);
        const auto& fp = ApolloAudioProcessor::getFactoryPresets();
        presetName = juce::String (i + 1).paddedLeft ('0', 2) + " - " + fp[(size_t) i].name;
        cab.refresh(); repaint (presetArea);
    }
    void showPresetMenu()
    {
        juce::PopupMenu m;
        m.addSectionHeader ("FACTORY");
        const auto& fp = ApolloAudioProcessor::getFactoryPresets();
        for (int i = 0; i < (int) fp.size(); ++i) m.addItem (i + 1, juce::String (i + 1).paddedLeft ('0', 2) + " - " + fp[(size_t) i].name, true, presetName.endsWith (fp[(size_t) i].name));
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
        m.addItem (4, "Check for updates");
        m.addSeparator();
        m.addItem (5, juce::String ("Version ") + JucePlugin_VersionString, false, false);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&more), [this] (int r)
        {
            if (r == 1) savePreset();
            else if (r == 2) loadPreset();
            else if (r == 3) openSettings();
            else if (r == 4)
            {
                if (update.valid()) { bannerVisible = true; layoutUpdate(); repaint(); }
                else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Apollo Trinity", juce::String ("You're on the latest version (") + JucePlugin_VersionString + ").");
            }
        });
    }
    void savePreset()
    {
        chooser = std::make_unique<juce::FileChooser> ("Save preset", presetDir().getChildFile ("My Preset.apollo"), "*.apollo");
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
    RigPage rig; PedalPage pedals; CabPage cab; EqPage eq; PedalPage fx;
    std::array<juce::Component*, 5> pages {}; std::array<Reflection*, 5> reflections {};
    TabBar tabs;
    Knob inKnob, outKnob;
    IconButton prev, next, more;
    juce::TextButton installButton, dismissButton;
    apollo::Updater updater; apollo::Updater::Info update;
    TransposeControl transpose; TunerButton tunerButton; TunerPanel tuner;
    bool bannerVisible = false, installing = false; float progress = 0.0f; juce::String status;
    std::unique_ptr<juce::FileChooser> chooser;
    Rectangle<int> presetArea, inMeter, outMeter, ioText[2];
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
void ApolloAudioProcessorEditor::showTuner (bool on) { if (content != nullptr) content->setTuner (on); }
void ApolloAudioProcessorEditor::showPage (int index) { if (content != nullptr) content->showPage (juce::jlimit (0, 4, index), false); }
