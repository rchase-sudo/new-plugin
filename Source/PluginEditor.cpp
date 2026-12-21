#include "PluginEditor.h"
#include "BinaryData.h"
#include "Updater.h"
#include "Remote.h"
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

/** Artwork baked into the plugin (Resources/ui). */
const juce::Image& asset (const char* resourceName);

/** The seven pedal enclosures from the artwork, in board order. */
const juce::Image& pedalArt (int index)
{
    static const char* const names[8] { "tall_green_png", "tall_blue_png", "tall_red_png", "tall_gold_png", "tall_blue2_png", "tall_orange_png", "tall_purple_png", "tall_teal_png" };
    return asset (names[juce::jlimit (0, 7, index)]);
}

/** Worn cast-metal finish over a pedal face: grain, grime, scratches, pitting, bevel, chipped edges and sheen. */
void wornMetal (Graphics& g, Rectangle<float> b, float radius, Colour hue, int seed, float strength = 1.0f)
{
    juce::Path face; face.addRoundedRectangle (b, radius);
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (face);
    const float ox = (float) ((seed * 137) % 512), oy = (float) ((seed * 271) % 512);
    auto tile = [&] (const char* name, float alpha, float scale, float dx, float dy)
    {
        const auto& im = asset (name);
        if (! im.isValid()) return;
        juce::FillType ft (im, juce::AffineTransform::translation (-dx, -dy).scaled (scale).translated (b.getX(), b.getY()));
        ft.setOpacity (alpha);
        g.setFillType (ft); g.fillRect (b);
    };
    // two scales of grime so the pattern never reads as a tile
    tile ("grime_dark_png",  0.42f * strength, 0.6f, ox, oy);
    tile ("grime_dark_png",  0.18f * strength, 1.2f, oy, ox);
    tile ("grime_light_png", 1.0f * strength, 0.6f, oy + 91.0f, ox + 53.0f);
    tile ("grime_light_png", 0.5f * strength, 1.0f, ox + 17.0f, oy + 211.0f);
    // soot collects toward the edges, centre catches the light
    g.setGradientFill (ColourGradient (Colours::transparentBlack, b.getCentreX(), b.getCentreY() - b.getHeight() * 0.1f,
                                       Colours::black.withAlpha (0.3f * strength), b.getX() - b.getWidth() * 0.08f, b.getY(), true));
    g.fillRect (b);
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.14f * strength), b.getX(), b.getY(),
                                       Colours::transparentWhite, b.getX() + b.getWidth() * 0.55f, b.getY() + b.getHeight() * 0.55f, false));
    g.fillRect (b);
    // chipped, polished edges: light grime concentrated in a ring along the border
    {
        juce::Graphics::ScopedSaveState ring (g);
        juce::Path inner; inner.addRoundedRectangle (b.reduced (juce::jmax (4.0f, b.getWidth() * 0.035f)), radius * 0.7f);
        inner.setUsingNonZeroWinding (false); inner.addRoundedRectangle (b, radius);
        g.reduceClipRegion (inner);
        tile ("grime_light_png", 0.6f * strength, 0.4f, ox * 0.5f, oy * 0.5f);
        g.setColour (hue.withMultipliedSaturation (0.4f).brighter (0.6f).withAlpha (0.10f * strength)); g.fillRect (b);
    }
    // cast bevel
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.45f * strength), b.getX(), b.getY(),
                                       Colours::black.withAlpha (0.65f * strength), b.getRight(), b.getBottom(), false));
    g.strokePath (face, juce::PathStrokeType (2.2f));
    g.setColour (Colours::black.withAlpha (0.55f * strength));
    g.drawRoundedRectangle (b.reduced (3.2f), radius - 2.0f, 1.0f);
}

const juce::Image& asset (const char* resourceName)
{
    static std::map<juce::String, juce::Image> cache;
    auto& img = cache[resourceName];
    if (! img.isValid())
    {
        int size = 0;
        if (auto* d = BinaryData::getNamedResource (resourceName, size)) img = juce::ImageCache::getFromMemory (d, size);
    }
    return img;
}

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
    const auto& bg = asset ("background_jpg");
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    if (bg.isValid()) g.drawImage (bg, Rectangle<float> (0.0f, 0.0f, (float) w, (float) h), juce::RectanglePlacement::fillDestination);
    else g.fillAll (bg.isValid() ? Colours::black : Colour (0xff0a1022));
    // keep the header readable and the edges quiet
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.55f), 0.0f, 0.0f, Colours::transparentBlack, 0.0f, 150.0f, false));
    g.fillRect (0, 0, w, 150);
    g.setGradientFill (ColourGradient (Colours::transparentBlack, (float) w * 0.5f, (float) h * 0.45f, Colours::black.withAlpha (0.45f), 0.0f, (float) h * 0.45f - (float) w * 0.5f, true));
    g.fillRect (0, 0, w, h);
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
    if (style == "img")
    {
        const auto& im = asset ("knob_png");
        const float d = juce::jmin (area.getWidth(), area.getHeight());
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.6f), c.x, c.y + d * 0.2f, Colours::transparentBlack, c.x, c.y + d * 0.75f, true));
        g.fillEllipse (c.x - d * 0.62f, c.y - d * 0.45f, d * 1.24f, d * 1.24f);
        if (im.isValid())
        {
            g.setImageResamplingQuality (Graphics::highResamplingQuality);
            g.drawImageTransformed (im, juce::AffineTransform::translation (-(float) im.getWidth() * 0.5f, -(float) im.getHeight() * 0.5f)
                                          .scaled (d / (float) im.getWidth(), d / (float) im.getHeight()).rotated (angle).translated (c.x, c.y));
        }
        return;
    }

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
    if (style == "ghost") return;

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
    label.setFont (font (style == "img" ? 7.8f : (style == "ampk" ? 8.6f : (style.startsWith ("amp") ? 10.5f : 9.5f)), W::SemiBold, 0.1f));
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
    const bool small = slider.getProperties()["style"].toString() == "img";
    if (caption.isNotEmpty()) label.setBounds (r.removeFromBottom (small ? 11 : 16));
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
            auto* kn = knobs.add (new Knob (s, juce::String (ampPrefix[amp]) + "_" + suffix[k], caps[k], "img"));
            kn->setStyle ("img", Colour (0xff1c160b));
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
    /** Height for a given width, keeping the artwork's proportions. */
    int heightFor (int w) const { const auto& im = image(); return im.isValid() ? juce::roundToInt ((float) w * (float) im.getHeight() / (float) im.getWidth()) : w * 42 / 100; }

    void paint (Graphics& g) override
    {
        const auto& im = image();
        if (! im.isValid()) return;
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.drawImage (im, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
        if (! selected) AmpHead::drawLamp (g, lampRect.toFloat(), skins[amp].lamp, false);
    }
    void paintOverChildren (Graphics& g) override
    {
        if (selected) return;
        g.setColour (Colours::black.withAlpha (0.28f));
        g.drawImage (image(), getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit, true);
    }
    void mouseUp (const juce::MouseEvent& e) override { if (! e.mouseWasDraggedSinceMouseDown()) selectAmp (state, amp); }
    void resized() override
    {
        const auto& im = image();
        if (! im.isValid()) return;
        static const int plates[3][4] { { 30, 139, 503, 194 }, { 31, 140, 504, 196 }, { 31, 143, 505, 199 } };   // control plate in image pixels
        const float sx = (float) getWidth() / (float) im.getWidth(), sy = (float) getHeight() / (float) im.getHeight();
        const auto* pl = plates[amp];
        const Rectangle<int> plate (juce::roundToInt ((float) pl[0] * sx), juce::roundToInt ((float) pl[1] * sy),
                                    juce::roundToInt ((float) (pl[2] - pl[0]) * sx), juce::roundToInt ((float) (pl[3] - pl[1]) * sy));
        const int ls = juce::jmax (8, plate.getHeight() / 4);
        lampRect = Rectangle<int> (0, 0, ls, ls).withCentre ({ plate.getX() + plate.getHeight() / 2 + 4, plate.getCentreY() - 3 });
        lamp.setBounds (lampRect.expanded (ls / 2 + 2));
        auto kr = plate.withTrimmedLeft (plate.getHeight() + 6).withTrimmedRight (plate.getHeight() / 3).expanded (0, 2);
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
    }

private:
    const juce::Image& image() const
    {
        static const char* const names[3] { "amp_riot_png", "amp_soloist_png", "amp_cathedral_png" };
        return asset (names[amp]);
    }
    static constexpr const char* suffix[6] { "gain", "bass", "mid", "treble", "presence", "master" };
    APVTS& state; int amp; bool selected = false;
    juce::OwnedArray<Knob> knobs; juce::ToggleButton lamp; std::unique_ptr<APVTS::ButtonAttachment> lampAttachment;
    Rectangle<int> lampRect;
};

//==============================================================================
// Pedals
//==============================================================================
/** Compact etched pedal plate for the rig screen: click the plate to stomp. */
class PedalPlate final : public juce::Component
{
public:
    PedalPlate (APVTS& s, const juce::String& name, const char* onParam, Colour hue_, std::vector<std::pair<juce::String, juce::String>> ks, int seed_, const char* imageName = nullptr)
        : state (s), title (name.toUpperCase()), param (onParam), hue (hue_), seed (seed_), imgName (imageName)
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
            if (const auto& tall = pedalArt (seed - 101); tall.isValid())
            {
                // the middle of the enclosure's face, between the side jacks
                ag.setImageResamplingQuality (Graphics::highResamplingQuality);
                const int sx = tall.getWidth() * 8 / 100, sw = tall.getWidth() - 2 * sx;
                const int sh = juce::roundToInt ((float) sw * b.getHeight() / b.getWidth()), sy = tall.getHeight() * 16 / 100;
                juce::Path clip; clip.addRoundedRectangle (b, 7.0f);
                { juce::Graphics::ScopedSaveState ss (ag); ag.reduceClipRegion (clip);
                  ag.drawImage (tall, (int) b.getX(), (int) b.getY(), (int) b.getWidth(), (int) b.getHeight(), sx, sy, sw, sh); }
                wornMetal (ag, b.reduced (1.0f), 7.0f, hue, seed, 0.35f);
                ag.setGradientFill (ColourGradient (Colours::black.withAlpha (0.0f), 0.0f, b.getY() + b.getHeight() * 0.62f, Colours::black.withAlpha (0.35f), 0.0f, b.getBottom(), false));
                ag.fillRoundedRectangle (b.reduced (4.0f), 5.0f);
            }
            else
            {
                etched (ag, b, 7.0f, hue, seed, 0.8f);
                wornMetal (ag, b, 7.0f, hue, seed, 0.8f);
                for (auto pt : { b.getTopLeft().translated (8, 8), b.getTopRight().translated (-8, 8), b.getBottomLeft().translated (8, -8), b.getBottomRight().translated (-8, -8) })
                    screw (ag, pt.x, pt.y, 2.8f);
            }
            const auto nameR = Rectangle<float> (b.getX(), b.getBottom() - 32.0f, b.getWidth(), 22.0f);
            ag.setFont (font (15.5f, W::Bold, 0.05f));
            glowText (ag, title, nameR, juce::Justification::centred, hue, 1.5f);
            ag.setColour (Colours::black.withAlpha (0.7f)); ag.drawText (title, nameR.translated (0.0f, 1.5f), juce::Justification::centred);
            ag.setColour (Colours::white.withAlpha (0.96f)); ag.drawText (title, nameR, juce::Justification::centred);
        }
        g.drawImageAt (art, 0, 0);
        led (g, { 22.0f, 24.0f }, 3.6f, hue.brighter (0.5f), isOn (state, param));
    }
    void paintOverChildren (Graphics& g) override
    {
        if (! isOn (state, param)) { g.setColour (Colours::black.withAlpha (0.22f)); g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 7.0f); }
    }
    void resized() override
    {
        auto r = getLocalBounds().withTrimmedLeft (32).withTrimmedRight (14).withTrimmedTop (8);
        auto kr = r.removeFromTop (58);
        const int kw = kr.getWidth() / juce::jmax (1, knobs.size());
        for (auto* k : knobs) k->setBounds (kr.removeFromLeft (kw));
        art = {};
    }
    void mouseUp (const juce::MouseEvent& e) override { if (! e.mouseWasDraggedSinceMouseDown()) { toggle (state, param); repaint(); } }
private:
    APVTS& state; juce::String title, param; Colour hue; int seed; const char* imgName; juce::OwnedArray<Knob> knobs; juce::Image art;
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
            auto* kn = knobs.add (new Knob (s, k.first, k.second, "img"));
            kn->setStyle ("img", Colours::white.withAlpha (0.92f));
            addAndMakeVisible (kn);
        }
        foot.getProperties().set ("style", "ghost");
        foot.setMouseCursor (juce::MouseCursor::PointingHandCursor);
        foot.onStateChange = [this] { repaint(); };
        addAndMakeVisible (foot);
        footAttachment = std::make_unique<APVTS::ButtonAttachment> (s, onParam, foot);
    }
    void paint (Graphics& g) override
    {
        const bool on = foot.getToggleState();
        const auto& im = pedalArt (artIndex());
        if (! art.isValid() || art.getWidth() != getWidth() || art.getHeight() != getHeight())
        {
            art = juce::Image (juce::Image::ARGB, getWidth(), getHeight(), true);
            Graphics ag (art);
            const auto b = artRect.toFloat();
            ag.setGradientFill (ColourGradient (Colours::black.withAlpha (0.85f), b.getCentreX(), b.getBottom(), Colours::transparentBlack, b.getCentreX() + b.getWidth() * 0.7f, b.getBottom(), true));
            ag.fillEllipse (b.getX() - 14.0f, b.getBottom() - 10.0f, b.getWidth() + 28.0f, 20.0f);
            shadow (ag, b.reduced (6.0f, 2.0f), 10.0f, 22, 10, 0.75f);
            ag.setImageResamplingQuality (Graphics::highResamplingQuality);
            ag.drawImage (im, b, juce::RectanglePlacement::stretchToFit);
            // smoked glass behind the controls so the labels read over the tracery
            for (auto& row : knobRows)
            {
                const auto rr = row.toFloat().expanded (6.0f, 2.0f);
                ag.setColour (Colours::black.withAlpha (0.42f)); ag.fillRoundedRectangle (rr, 9.0f);
                ag.setColour (colour.withAlpha (0.35f)); ag.drawRoundedRectangle (rr, 9.0f, 1.0f);
            }
            // name plate under the enclosure
            ag.setFont (display (title.length() > 7 ? 21.0f : 24.0f, true, 0.1f));
            glowText (ag, title, nameArea.withHeight (28).toFloat(), juce::Justification::centred, colour, 2.0f);
            ag.setColour (Colours::white); ag.drawText (title, nameArea.withHeight (28), juce::Justification::centred);
            ag.setColour (Colours::white.withAlpha (0.55f)); ag.setFont (font (8.0f, W::SemiBold, 0.36f));
            ag.drawText (subtitle + "   " + modelNo, nameArea.withTrimmedTop (28).withHeight (13), juce::Justification::centred);
        }
        g.drawImageAt (art, 0, 0);
        led (g, ledPos, 4.4f, colour.brighter (0.4f), on);
    }
    void paintOverChildren (Graphics& g) override
    {
        if (foot.isDown()) { g.setColour (Colours::black.withAlpha (0.25f)); g.fillEllipse (foot.getBounds().toFloat().reduced (6.0f)); }
        if (! foot.getToggleState())
        {
            g.setColour (Colours::black.withAlpha (0.3f));
            g.drawImage (pedalArt (artIndex()), artRect.toFloat(), juce::RectanglePlacement::stretchToFit, true);
        }
    }
    void resized() override
    {
        const auto& im = pedalArt (artIndex());
        nameArea = getLocalBounds().removeFromBottom (44);
        auto area = getLocalBounds().withTrimmedBottom (48).withTrimmedTop (2);
        const float aspect = im.isValid() ? (float) im.getWidth() / (float) im.getHeight() : 0.5f;
        const int h = juce::jmin (area.getHeight(), juce::roundToInt ((float) area.getWidth() / aspect));
        artRect = area.withSizeKeepingCentre (juce::roundToInt ((float) h * aspect), h).withY (area.getY());
        body = artRect;
        const auto at = [this] (float fx, float fy) { return juce::Point<int> (artRect.getX() + juce::roundToInt (fx * (float) artRect.getWidth()), artRect.getY() + juce::roundToInt (fy * (float) artRect.getHeight())); };
        // the art's footswitch becomes the bypass switch
        const int fs = juce::roundToInt ((float) artRect.getWidth() * 0.34f);
        foot.setBounds (Rectangle<int> (fs, fs).withCentre (at (0.48f, 0.835f)));
        ledPos = at (0.48f, 0.72f).toFloat();
        // knobs across the upper face
        const int rows = (knobs.size() + perRow - 1) / perRow;
        const int rowH = 58;
        auto kr = Rectangle<int> (artRect.getX() + artRect.getWidth() / 10, at (0, 0.075f).y, artRect.getWidth() * 8 / 10, rows * rowH + (rows - 1) * 8);
        knobRows.clear();
        int i = 0;
        for (int row = 0; row < rows; ++row)
        {
            auto rr = kr.removeFromTop (rowH); kr.removeFromTop (8);
            const int inRow = juce::jmin (perRow, knobs.size() - i);
            const int cw = juce::jmin (54, rr.getWidth() / inRow);
            rr = rr.withSizeKeepingCentre (cw * inRow, rr.getHeight());
            knobRows.add (rr);
            for (int k = 0; k < inRow; ++k, ++i) knobs[i]->setBounds (rr.removeFromLeft (cw).reduced (2, 1));
        }
        extraArea = Rectangle<int> (artRect.getX() + 10, kr.getY() + 4, artRect.getWidth() - 20, 28);
        art = {};
    }
    Rectangle<int> extraArea;
protected:
    juce::String title, subtitle, modelNo; Colour colour; int perRow, seed;
    juce::OwnedArray<Knob> knobs; juce::ToggleButton foot; std::unique_ptr<APVTS::ButtonAttachment> footAttachment;
    Rectangle<int> body, nameArea, artRect; PointF ledPos; juce::Image art; juce::Array<Rectangle<int>> knobRows;
    int artIndex() const { return modelNo.fromLastOccurrenceOf ("-", false, false).getIntValue() - 1; }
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
        auto r = extraArea.withSizeKeepingCentre (juce::jmin (extraArea.getWidth(), 164), 24);
        knobRows.add (r);
        ping.setBounds (r.removeFromLeft (112)); tap.setBounds (r.withTrimmedLeft (4).reduced (0, 2));
    }
private:
    APVTS& state; juce::ToggleButton ping; std::unique_ptr<APVTS::ButtonAttachment> pingAttachment; juce::TextButton tap; double lastTap = 0.0;
};

class ReverbPedal final : public Pedal
{
public:
    explicit ReverbPedal (APVTS& s)
        : Pedal (s, "Reverb", "Hall", "AP-07", "rev_on", Colour (0xffa76cff), { { "rev_decay", "Decay" }, { "rev_tone", "Tone" }, { "rev_mix", "Mix" } }, 3, 507)
    {
        shimmer.setButtonText ("SHIMMER");
        shimmer.setColour (juce::ToggleButton::tickColourId, Colour (0xffc9a6ff)); shimmer.setColour (juce::ToggleButton::textColourId, Colours::white);
        addAndMakeVisible (shimmer);
        attachment = std::make_unique<APVTS::ButtonAttachment> (s, "rev_shimmer", shimmer);
    }
    void resized() override
    {
        Pedal::resized();
        auto r = extraArea.withSizeKeepingCentre (juce::jmin (extraArea.getWidth(), 120), 24);
        knobRows.add (r);
        shimmer.setBounds (r);
    }
private:
    juce::ToggleButton shimmer; std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

struct PedalBoard final : public juce::Component
{
    juce::OwnedArray<Pedal> items; int pedalW = 200, gap = 40;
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
        board.setBounds (0, 218, getWidth(), 384);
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
        const auto& cab = asset ("cab_png");
        if (! cab.isValid()) return;
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        const auto r = getLocalBounds().toFloat();
        shadow (g, r.reduced (4.0f), 6.0f, 18, 6, 0.7f);
        drawSliced (g, cab, r, false);
        const float floorY = r.getBottom() - r.getHeight() * 0.09f;
        drawMicImage (g, (int) s.getRawParameterValue ("cab_mic_a")->load(), { r.getX() + r.getWidth() * 0.27f, floorY }, r.getHeight() * 0.76f, false);
        drawMicImage (g, (int) s.getRawParameterValue ("cab_mic_b")->load(), { r.getX() + r.getWidth() * 0.73f, floorY }, r.getHeight() * 0.76f, true);
        if (! isOn (s, "cab_on")) { g.setColour (Colours::black.withAlpha (0.5f)); drawSliced (g, cab, r, true); }
    }
private:
    /** Draws the cabinet at any width: the end caps and the centre (RC monogram) keep their proportions, only the grille stretches. */
    static void drawSliced (Graphics& g, const juce::Image& im, Rectangle<float> r, bool alphaOnly)
    {
        const float iw = (float) im.getWidth(), ih = (float) im.getHeight(), sc = r.getHeight() / ih;
        const float xs[6] { 0.0f, iw * 0.07f, iw * 0.36f, iw * 0.64f, iw * 0.93f, iw };
        const float fixedW = (xs[1] + (xs[3] - xs[2]) + (xs[5] - xs[4])) * sc;
        const float stretchW = juce::jmax (0.0f, (r.getWidth() - fixedW) * 0.5f);
        const float dw[5] { xs[1] * sc, stretchW, (xs[3] - xs[2]) * sc, stretchW, (xs[5] - xs[4]) * sc };
        float x = r.getX();
        for (int i = 0; i < 5; ++i)
        {
            const auto src = im.getClippedImage (Rectangle<int> ((int) xs[i], 0, juce::jmax (1, (int) (xs[i + 1] - xs[i])), (int) ih));
            g.drawImage (src, Rectangle<float> (x, r.getY(), dw[i] + 0.5f, r.getHeight()), juce::RectanglePlacement::stretchToFit, alphaOnly);
            x += dw[i];
        }
    }
    static void drawMicImage (Graphics& g, int type, PointF base, float height, bool mirror)
    {
        const char* name = type == 3 ? "mic_condenser_png" : (type == 2 ? "mic_ribbon_png" : "mic_dynamic_png");
        const auto& im = asset (name);
        if (! im.isValid()) return;
        const float h = height * (type == 0 || type == 1 ? 0.95f : 1.0f), sc = h / (float) im.getHeight(), w = (float) im.getWidth() * sc;
        auto t = juce::AffineTransform::scale (sc);
        if (mirror) t = t.followedBy (juce::AffineTransform::scale (-1.0f, 1.0f).translated (w, 0.0f));
        if (type == 1) t = t.followedBy (juce::AffineTransform::rotation (mirror ? 0.22f : -0.22f, w * 0.5f, h));     // off-axis: tilted away
        t = t.translated (base.x - w * 0.5f, base.y - h);
        g.setColour (Colours::black.withAlpha (0.45f));
        g.fillEllipse (base.x - w * 0.42f, base.y - 5.0f, w * 0.84f, 10.0f);
        g.drawImageTransformed (im, t);
    }
    ApolloAudioProcessor& proc;
};

/** Small "room" picture: a stained window with beams, as in a venue preview. */
void roomPicture (Graphics& g, Rectangle<float> r)
{
    const auto& bg = asset ("background_jpg");
    if (! bg.isValid()) return;
    // the centre of the hall: rose window, chandeliers and the floor
    const auto crop = Rectangle<int> (bg.getWidth() * 34 / 100, bg.getHeight() * 16 / 100, bg.getWidth() * 32 / 100, bg.getHeight() * 64 / 100);
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    g.drawImage (bg.getClippedImage (crop), r, juce::RectanglePlacement::fillDestination);
    g.setGradientFill (ColourGradient (Colours::transparentBlack, r.getCentreX(), r.getCentreY(), Colours::black.withAlpha (0.45f), r.getX(), r.getY(), true));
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
        for (auto* k : { &mix, &room }) { k->setStyle ("img", goldMid); addAndMakeVisible (k); }
        auto add = [&] (const char* n, const char* prm, Colour c, std::vector<std::pair<juce::String, juce::String>> ks, int seed, const char* img)
        { addAndMakeVisible (plates.add (new PedalPlate (s, n, prm, c, std::move (ks), seed, img))); };
        add ("Harmony",    "mv_on",   Colour (0xff3fcf8a), { { "mv1_semi", "Interval" }, { "mv1_level", "Voice" }, { "mv_dry", "Dry" } }, 101, "pedal_green_png");
        add ("Compressor", "comp_on", Colour (0xff3f8cff), { { "comp_thresh", "Sustain" }, { "comp_ratio", "Ratio" }, { "comp_makeup", "Level" } }, 102, "pedal_blue_png");
        add ("Overdrive",  "od1_on",  Colour (0xffff5a3a), { { "od1_drive", "Drive" }, { "od1_tone", "Tone" }, { "od1_level", "Level" } }, 103, "pedal_red_png");
        add ("Gold Drive", "od2_on",  Colour (0xffe3b23c), { { "od2_gain", "Gain" }, { "od2_treble", "Treble" }, { "od2_level", "Output" } }, 104, "pedal_gold_png");
        add ("Doubler",    "dbl_on",  Colour (0xff4fd1d9), { { "dbl_mix", "Mix" }, { "dbl_spread", "Spread" }, { "dbl_detune", "Detune" } }, 108, "pedal_blue2_png");
        add ("Chorus",     "cho_on",  Colour (0xff3fa8ff), { { "cho_rate", "Rate" }, { "cho_depth", "Depth" }, { "cho_mix", "Mix" } }, 105, "pedal_blue2_png");
        add ("Delay",      "dly_on",  Colour (0xffff8a2a), { { "dly_time", "Time" }, { "dly_fb", "Repeats" }, { "dly_mix", "Mix" } }, 106, "pedal_orange_png");
        add ("Reverb",     "rev_on",  Colour (0xffa76cff), { { "rev_decay", "Decay" }, { "rev_tone", "Tone" }, { "rev_mix", "Mix" } }, 107, "pedal_purple_png");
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
        const int hw = 400, gap = (getWidth() - 2 * 26 - 3 * hw) / 2;
        for (int i = 0; i < 3; ++i)
            for (auto* h : heads)
                if (h->ampIndex() == order[i])
                {
                    const int hh = h->heightFor (hw);
                    h->setBounds (26 + i * (hw + gap), 370 - hh, hw, hh);
                }
        ledgeY = 368.0f;
        front.setBounds (302, 400, 684, 184);
        cabType.setBounds (34, 424, 244, 28);
        micA.setBounds (34, 476, 244, 28);
        micB.setBounds (34, 528, 244, 28);
        mix.setBounds (1006, 430, 66, 46);
        room.setBounds (1006, 516, 66, 46);
        const int pw = 150, pgap = (1280 - 2 * 14 - 8 * pw) / 7;
        for (int i = 0; i < plates.size(); ++i) plates[i]->setBounds (14 + i * (pw + pgap), 598, pw, 112);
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

//==============================================================================
// Presets: in-app browser (no file dialogs)
//==============================================================================
class PresetBrowser final : public juce::Component, private juce::ListBoxModel
{
public:
    PresetBrowser (PresetManager& m) : mgr (m)
    {
        static const char* const cats[4] { "ALL", "FACTORY", "USER", "FAVOURITES" };
        for (int i = 0; i < 4; ++i)
        {
            auto* b = catButtons.add (new juce::TextButton (cats[i]));
            b->onClick = [this, i] { category = i; rebuild(); };
            addAndMakeVisible (b);
        }
        auto style = [] (juce::TextEditor& t, const juce::String& hint)
        {
            t.setFont (font (13.5f)); t.setTextToShowWhenEmpty (hint, textFaint);
            t.setColour (juce::TextEditor::backgroundColourId, Colours::black.withAlpha (0.55f));
            t.setColour (juce::TextEditor::outlineColourId, Colours::white.withAlpha (0.2f));
            t.setColour (juce::TextEditor::focusedOutlineColourId, accent);
            t.setColour (juce::TextEditor::textColourId, text);
            t.setColour (juce::CaretComponent::caretColourId, accent);
            t.setIndents (10, 7);
        };
        style (search, "Search presets"); style (nameBox, "Preset name");
        search.onTextChange = [this] { rebuild(); };
        nameBox.onReturnKey = [this] { saveNew(); };
        addAndMakeVisible (search); addAndMakeVisible (nameBox);
        list.setModel (this); list.setRowHeight (34);
        list.setColour (juce::ListBox::backgroundColourId, Colours::transparentBlack);
        list.setColour (juce::ListBox::outlineColourId, Colours::transparentBlack);
        list.getViewport()->setScrollBarThickness (8);
        addAndMakeVisible (list);
        saveNewB.setButtonText ("SAVE NEW"); saveB.setButtonText ("SAVE"); renameB.setButtonText ("RENAME"); deleteB.setButtonText ("DELETE"); doneB.setButtonText ("DONE");
        saveNewB.setToggleState (true, juce::dontSendNotification);
        saveNewB.onClick = [this] { saveNew(); };
        saveB.onClick = [this] { overwrite(); };
        renameB.onClick = [this] { doRename(); };
        deleteB.onClick = [this] { doDelete(); };
        doneB.onClick = [this] { if (onClose) onClose(); };
        for (auto* b : { &saveNewB, &saveB, &renameB, &deleteB, &doneB }) addAndMakeVisible (b);
    }
    std::function<void()> onClose, onChanged;

    void open()
    {
        mgr.refresh(); confirmDelete = false; message = {};
        nameBox.setText (! mgr.entries.empty() && mgr.current >= 0 && ! mgr.entries[(size_t) mgr.current].factory ? mgr.entries[(size_t) mgr.current].name : juce::String(), false);
        rebuild();
        for (int r = 0; r < (int) rows.size(); ++r) if (rows[(size_t) r] == mgr.current) { list.selectRow (r); list.scrollToEnsureRowIsOnscreen (r); }
    }

    void paint (Graphics& g) override
    {
        g.setColour (Colours::black.withAlpha (0.55f)); g.fillAll();
        const auto box = panel.toFloat();
        ornatePanel (g, box, 16.0f, 88);
        g.setGradientFill (goldGrad (box)); g.setFont (display (18.0f, true, 0.3f));
        g.drawText ("PRESETS", box.withHeight (44.0f).translated (0.0f, 8.0f), juce::Justification::centred);
        g.setColour (Colours::white.withAlpha (0.08f));
        g.fillRect (sidebar.getRight() + 10, listArea.getY(), 1, listArea.getHeight());
        g.setColour (Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (listArea.toFloat().expanded (4.0f), 8.0f);
        g.setColour (textDim); g.setFont (font (11.0f, W::Medium));
        const auto msg = confirmDelete ? juce::String ("Click DELETE again to remove \"") + selectedName() + "\"" : message;
        g.drawText (msg, footerMsg, juce::Justification::centredLeft);
        if (rows.empty())
        {
            g.setColour (textFaint); g.setFont (font (13.0f));
            g.drawText (category == 3 ? "Star presets to collect them here." : (category == 2 ? "Save a preset to see it here." : "No presets match."), listArea, juce::Justification::centred);
        }
    }
    void resized() override
    {
        panel = Rectangle<int> (0, 0, 780, 456).withCentre (getLocalBounds().getCentre().translated (0, 50));
        auto r = panel.reduced (26, 20);
        r.removeFromTop (44);
        auto footer = r.removeFromBottom (40);
        r.removeFromBottom (12);
        sidebar = r.removeFromLeft (150);
        for (auto* b : catButtons) { b->setBounds (sidebar.removeFromTop (32)); sidebar.removeFromTop (8); }
        sidebar = r.withWidth (150).withX (panel.getX() + 26);
        r.removeFromLeft (22);
        search.setBounds (r.removeFromTop (34)); r.removeFromTop (10);
        listArea = r; list.setBounds (r);
        nameBox.setBounds (footer.removeFromLeft (220).reduced (0, 4)); footer.removeFromLeft (8);
        saveNewB.setBounds (footer.removeFromLeft (96).reduced (0, 5)); footer.removeFromLeft (6);
        saveB.setBounds (footer.removeFromLeft (70).reduced (0, 5)); footer.removeFromLeft (6);
        renameB.setBounds (footer.removeFromLeft (80).reduced (0, 5)); footer.removeFromLeft (6);
        deleteB.setBounds (footer.removeFromLeft (80).reduced (0, 5));
        doneB.setBounds (footer.removeFromRight (86).reduced (0, 5));
        footerMsg = Rectangle<int> (panel.getX() + 26, panel.getBottom() - 22, 600, 16);
    }
    void mouseUp (const juce::MouseEvent& e) override { if (! panel.contains (e.getPosition()) && onClose) onClose(); }

private:
    int getNumRows() override { return (int) rows.size(); }
    void paintListBoxItem (int row, Graphics& g, int w, int h, bool selected) override
    {
        if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
        const int i = rows[(size_t) row];
        const auto& e = mgr.entries[(size_t) i];
        const auto r = Rectangle<float> (2.0f, 1.0f, (float) w - 4.0f, (float) h - 2.0f);
        if (i == mgr.current) { g.setColour (accent.withAlpha (0.16f)); g.fillRoundedRectangle (r, 5.0f); g.setColour (accent.withAlpha (0.7f)); g.drawRoundedRectangle (r, 5.0f, 1.0f); }
        else if (selected) { g.setColour (Colours::white.withAlpha (0.07f)); g.fillRoundedRectangle (r, 5.0f); }
        // star
        const PointF sc (20.0f, (float) h * 0.5f);
        Path star;
        for (int k = 0; k < 10; ++k)
        {
            const float a = (float) k * juce::MathConstants<float>::pi / 5.0f - juce::MathConstants<float>::halfPi, rad = k % 2 ? 3.2f : 7.5f;
            const PointF p (sc.x + std::cos (a) * rad, sc.y + std::sin (a) * rad);
            if (k == 0) star.startNewSubPath (p); else star.lineTo (p);
        }
        star.closeSubPath();
        if (mgr.isFavourite (i)) { g.setGradientFill (goldGrad ({ sc.x - 8.0f, sc.y - 8.0f, 16.0f, 16.0f })); g.fillPath (star); }
        else { g.setColour (Colours::white.withAlpha (0.25f)); g.strokePath (star, juce::PathStrokeType (1.0f)); }
        g.setColour (i == mgr.current ? text : text.withAlpha (0.85f)); g.setFont (font (13.5f, i == mgr.current ? W::SemiBold : W::Regular));
        g.drawText (e.factory ? juce::String (e.index + 1).paddedLeft ('0', 2) + "   " + e.name : e.name, 40, 0, w - 140, h, juce::Justification::centredLeft);
        g.setColour (e.factory ? goldMid.withAlpha (0.8f) : Colour (0xff7fb0ff).withAlpha (0.8f)); g.setFont (font (9.0f, W::SemiBold, 0.2f));
        g.drawText (e.factory ? "FACTORY" : "USER", w - 96, 0, 84, h, juce::Justification::centredRight);
    }
    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
        const int i = rows[(size_t) row];
        confirmDelete = false; message = {};
        if (e.x < 36) { mgr.toggleFavourite (i); if (category == 3) rebuild(); list.repaint(); return; }
        if (mgr.load (i))
        {
            if (! mgr.entries[(size_t) i].factory) nameBox.setText (mgr.entries[(size_t) i].name, false);
            if (onChanged) onChanged();
        }
        list.repaint(); repaint();
    }
    void returnKeyPressed (int) override { if (onClose) onClose(); }

    int selectedIndex() const { const int r = list.getSelectedRow(); return juce::isPositiveAndBelow (r, (int) rows.size()) ? rows[(size_t) r] : mgr.current; }
    juce::String selectedName() const { const int i = selectedIndex(); return juce::isPositiveAndBelow (i, (int) mgr.entries.size()) ? mgr.entries[(size_t) i].name : juce::String(); }
    void rebuild()
    {
        rows.clear();
        const auto q = search.getText().trim().toLowerCase();
        for (int i = 0; i < (int) mgr.entries.size(); ++i)
        {
            const auto& e = mgr.entries[(size_t) i];
            if (category == 1 && ! e.factory) continue;
            if (category == 2 && e.factory) continue;
            if (category == 3 && ! mgr.isFavourite (i)) continue;
            if (q.isNotEmpty() && ! e.name.toLowerCase().contains (q)) continue;
            rows.push_back (i);
        }
        for (int i = 0; i < catButtons.size(); ++i) catButtons[i]->setToggleState (i == category, juce::dontSendNotification);
        list.updateContent(); list.repaint(); repaint();
    }
    void afterSave (int i, const juce::String& what)
    {
        if (i < 0) { message = "Couldn't save that preset."; repaint(); return; }
        message = what; confirmDelete = false;
        if (category == 1) category = 0;
        rebuild();
        for (int r = 0; r < (int) rows.size(); ++r) if (rows[(size_t) r] == i) { list.selectRow (r); list.scrollToEnsureRowIsOnscreen (r); }
        if (onChanged) onChanged();
    }
    void saveNew()
    {
        auto name = nameBox.getText().trim();
        if (name.isEmpty()) { message = "Type a name first."; repaint(); return; }
        for (auto& e : mgr.entries) if (! e.factory && e.name.equalsIgnoreCase (juce::File::createLegalFileName (name))) { message = "A preset with that name exists. Use SAVE to overwrite it."; repaint(); return; }
        afterSave (mgr.save (name), "Saved \"" + name + "\".");
    }
    void overwrite()
    {
        const int cur = mgr.current;
        if (! juce::isPositiveAndBelow (cur, (int) mgr.entries.size()) || mgr.entries[(size_t) cur].factory) { message = "Factory presets can't be overwritten. Use SAVE NEW."; repaint(); return; }
        const auto name = mgr.entries[(size_t) cur].name;
        afterSave (mgr.save (name), "Updated \"" + name + "\".");
    }
    void doRename()
    {
        const int i = selectedIndex();
        if (! juce::isPositiveAndBelow (i, (int) mgr.entries.size()) || mgr.entries[(size_t) i].factory) { message = "Pick one of your presets to rename."; repaint(); return; }
        const auto name = nameBox.getText().trim();
        if (name.isEmpty() || name == mgr.entries[(size_t) i].name) { message = "Type the new name in the box first."; repaint(); return; }
        if (! mgr.rename (i, name)) { message = "Couldn't rename (is the name taken?)."; repaint(); return; }
        message = "Renamed to \"" + name + "\"."; rebuild(); if (onChanged) onChanged();
    }
    void doDelete()
    {
        const int i = selectedIndex();
        if (! juce::isPositiveAndBelow (i, (int) mgr.entries.size()) || mgr.entries[(size_t) i].factory) { message = "Factory presets can't be deleted."; confirmDelete = false; repaint(); return; }
        if (! confirmDelete) { confirmDelete = true; repaint(); return; }
        const auto name = mgr.entries[(size_t) i].name;
        confirmDelete = false;
        message = mgr.remove (i) ? "Deleted \"" + name + "\"." : juce::String ("Couldn't delete that preset.");
        rebuild(); if (onChanged) onChanged();
    }

    PresetManager& mgr;
    juce::OwnedArray<juce::TextButton> catButtons;
    juce::TextEditor search, nameBox; juce::ListBox list;
    juce::TextButton saveNewB, saveB, renameB, deleteB, doneB;
    std::vector<int> rows; int category = 0; bool confirmDelete = false; juce::String message;
    Rectangle<int> panel, sidebar, listArea, footerMsg;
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
          updater (JucePlugin_VersionString), transpose (pr.apvts), tuner (pr), presetMgr (pr.presets), browser (presetMgr)
    {
        auto& s = pr.apvts;
        pedals.board.add (new Pedal (s, "Harmony", "Multi Voicer", "AP-01", "mv_on", Colour (0xff3fcf8a),
                                     { { "mv_dry", "Dry" }, { "mv1_semi", "Voice 1" }, { "mv1_level", "Level 1" }, { "mv2_semi", "Voice 2" }, { "mv2_level", "Level 2" } }, 3, 501));
        pedals.board.add (new Pedal (s, "Compressor", "Sustain", "AP-02", "comp_on", Colour (0xff3f8cff),
                                     { { "comp_thresh", "Thresh" }, { "comp_ratio", "Ratio" }, { "comp_makeup", "Level" }, { "comp_attack", "Attack" }, { "comp_release", "Release" }, { "comp_mix", "Blend" } }, 3, 502));
        pedals.board.add (new Pedal (s, "Overdrive", "Mid Drive", "AP-03", "od1_on", Colour (0xffff5a3a), { { "od1_drive", "Drive" }, { "od1_tone", "Tone" }, { "od1_level", "Level" } }, 3, 503));
        pedals.board.add (new Pedal (s, "Gold Drive", "Transparent", "AP-04", "od2_on", Colour (0xffe3b23c), { { "od2_gain", "Gain" }, { "od2_treble", "Treble" }, { "od2_level", "Output" } }, 3, 504));
        fx.board.pedalW = 236; fx.board.gap = 40;
        fx.board.add (new Pedal (s, "Doubler", "Stereo Takes", "AP-08", "dbl_on", Colour (0xff4fd1d9), { { "dbl_mix", "Mix" }, { "dbl_spread", "Spread" }, { "dbl_detune", "Detune" } }, 3, 508));
        fx.board.add (new Pedal (s, "Chorus", "Stereo", "AP-05", "cho_on", Colour (0xff3fa8ff), { { "cho_rate", "Rate" }, { "cho_depth", "Depth" }, { "cho_mix", "Mix" } }, 3, 505));
        fx.board.add (new DelayPedal (s));
        fx.board.add (new ReverbPedal (s));

        pages = { &rig, &cab, &pedals, &eq, &fx };
        for (auto* p : pages) addChildComponent (p);
        reflections = { nullptr, nullptr, &pedals.refl, nullptr, &fx.refl };

        tabs.onSelect = [this] (int i) { showPage (i, true); };
        addAndMakeVisible (tabs);

        if (presetMgr.current < 0) presetMgr.current = juce::jlimit (0, (int) presetMgr.entries.size() - 1, proc.getCurrentProgram());
        presetName = proc.presetDisplayName();
        browser.onClose = [this] { browser.setVisible (false); };
        browser.onChanged = [this] { presetLoaded(); };
        addChildComponent (browser);
        prev.onClick = [this] { stepPreset (-1); }; next.onClick = [this] { stepPreset (1); };
        more.onClick = [this] { showMoreMenu(); };
        for (auto* b : { &prev, &next, &more }) addAndMakeVisible (b);
        addAndMakeVisible (transpose); addAndMakeVisible (tunerButton);
        tunerButton.onClick = [this] { setTuner (true); };
        tuner.onClose = [this] { setTuner (false); };
        addChildComponent (tuner);
        for (auto* k : { &inKnob, &outKnob }) { k->setStyle ("img", goldMid); addAndMakeVisible (k); }

        // over-the-air updates
        installButton.setButtonText ("INSTALL UPDATE");
        installButton.setToggleState (true, juce::dontSendNotification);
        installButton.onClick = [this] { startInstall(); };
        dismissButton.setButtonText ("LATER");
        dismissButton.onClick = [this] { bannerVisible = false; layoutUpdate(); repaint(); };
        addChildComponent (installButton); addChildComponent (dismissButton);
        // always-visible one-press update button in the header once a new version is out
        updateNowButton.setToggleState (true, juce::dontSendNotification);
        updateNowButton.onClick = [this] { if (update.valid() && ! installing) startInstall(); };
        addChildComponent (updateNowButton);
        updater.onAvailable = [this] (const apollo::Updater::Info& info) { update = info; bannerVisible = true; layoutUpdate(); repaint(); };
        updater.onChecked = [this] (bool found)
        {
            if (installAfterCheck) { installAfterCheck = false; if (found) startInstall(); else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Apollo Trinity", updater.lastCheckFailed.load() ? juce::String ("Couldn't reach the update server. Check the internet connection and try again.") : juce::String ("You're on the latest version (") + JucePlugin_VersionString + ")."); }
        };
        updater.onProgress = [this] (float p) { progress = p; repaint (bannerArea()); };
        updater.onInstallStarted = [this] (bool ok, const juce::String& msg)
        {
            installing = false;
           #if JUCE_MAC
            status = ok ? juce::String ("Updated. Restart your DAW to load the new version.") : msg;
           #else
            status = ok ? juce::String ("Installer started. Close your DAW if it asks, then reopen.") : msg;
           #endif
            if (ok && proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
                if (auto* app = juce::JUCEApplicationBase::getInstance()) app->systemRequestedQuit();
            layoutUpdate(); repaint();
        };

        setSize (ApolloAudioProcessorEditor::baseW, ApolloAudioProcessorEditor::baseH);
        showPage (0, false);
        updater.check();
        presetHash = paramHash();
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
        if (const int c = proc.changeCount.load(); c != seenChange)
        {
            seenChange = c;
            presetName = proc.presetDisplayName();
            repaint (presetArea);
            juce::Timer::callAfterDelay (80, [safe = juce::Component::SafePointer<Content> (this)] { if (safe != nullptr) { safe->presetHash = safe->paramHash(); safe->repaint (safe->presetArea); } });
        }
        if (++songTick % 3 == 0) repaint (songArea);
        if (songTick % (30 * 60 * 20) == 0 && ! update.valid()) updater.checkNow();     // look for new versions every 20 minutes
        repaint (inMeter.expanded (3)); repaint (outMeter.expanded (3));
    }

    void paint (Graphics& g) override
    {
        if (! backdrop.isValid()) { backdrop = renderBackdrop (getWidth(), getHeight()); renderHeader(); }
        g.drawImageAt (backdrop, 0, 0);
        g.drawImageAt (header, 0, 0);
        g.setColour (text); g.setFont (font (13.5f, W::Medium));
        g.drawText (presetName + (std::abs (lastHash - presetHash) > 1.0e-9 && presetHash != 0.0 ? "  *" : ""), presetArea.reduced (12, 0).withTrimmedRight (20), juce::Justification::centredLeft);
        Path ar; const float ax = (float) presetArea.getRight() - 16.0f, ay = (float) presetArea.getCentreY();
        ar.startNewSubPath (ax - 4.0f, ay - 2.0f); ar.lineTo (ax, ay + 2.0f); ar.lineTo (ax + 4.0f, ay - 2.0f);
        g.setColour (text.withAlpha (0.8f)); g.strokePath (ar, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        drawSongStatus (g);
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
    void mouseUp (const juce::MouseEvent& e) override { if (presetArea.contains (e.getPosition())) openBrowser(); }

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
        browser.setBounds (getLocalBounds());
        inKnob.setBounds (113, 36, 64, 64);   inMeter = { 207, 26, 12, 104 };
        outKnob.setBounds (1103, 36, 64, 64); outMeter = { 1061, 26, 12, 104 };
        ioText[0] = { 85, 132, 120, 16 }; ioText[1] = { 1075, 132, 120, 16 };
        layoutUpdate();
        backdrop = {};
    }

private:
    Rectangle<int> bannerArea() const { return { 0, 0, getWidth(), 34 }; }
    void layoutUpdate()
    {
        const bool show = update.valid() && (bannerVisible || update.required) && ! installing;
        updateNowButton.setVisible (update.valid() && ! update.required && ! installing);
        updateNowButton.setButtonText ("UPDATE " + update.version);
        updateNowButton.setBounds (918, 136, 112, 26);
        updateNowButton.toFront (false);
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
        // APOLLO, flanked by fine rules, over the title artwork
        const auto brand = Rectangle<float> (cx - 120.0f, 2.0f, 240.0f, 16.0f);
        g.setColour (text.withAlpha (0.85f)); g.setFont (font (12.0f, W::Medium, 0.95f));
        g.drawText ("APOLLO", brand, juce::Justification::centred);
        g.setGradientFill (ColourGradient (goldMid.withAlpha (0.0f), cx - 220.0f, 10.0f, goldMid.withAlpha (0.8f), cx - 64.0f, 10.0f, false)); g.fillRect (cx - 220.0f, 10.0f, 156.0f, 1.0f);
        g.setGradientFill (ColourGradient (goldMid.withAlpha (0.8f), cx + 64.0f, 10.0f, goldMid.withAlpha (0.0f), cx + 220.0f, 10.0f, false)); g.fillRect (cx + 64.0f, 10.0f, 156.0f, 1.0f);
        const auto& title = asset ("title_png");
        if (title.isValid())
        {
            const float th = 116.0f, tw = th * (float) title.getWidth() / (float) title.getHeight();
            g.setImageResamplingQuality (Graphics::highResamplingQuality);
            g.drawImage (title, Rectangle<float> (cx - tw * 0.5f, 16.0f, tw, th), juce::RectanglePlacement::stretchToFit);
        }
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
        presetMgr.refresh();
        const int n = (int) presetMgr.entries.size(); if (n == 0) return;
        const int i = ((juce::jmax (0, presetMgr.current) + d) % n + n) % n;
        if (presetMgr.load (i)) presetLoaded();
    }
    void presetLoaded()
    {
        presetName = proc.presetDisplayName();
        cab.refresh();
        juce::Timer::callAfterDelay (60, [safe = juce::Component::SafePointer<Content> (this)] { if (safe != nullptr) { safe->presetHash = safe->paramHash(); safe->repaint (safe->presetArea); } });
        repaint (presetArea);
    }
    double paramHash() const
    {
        double h = 0.0; int n = 0;
        for (auto* prm : proc.getParameters()) h += (double) prm->getValue() * (double) (++n * 7919 % 1009);
        return h;
    }
    void drawSongStatus (Graphics& g)
    {
        const auto* song = proc.currentSong();
        const auto r = songArea.toFloat();
        if (song == nullptr)
        {
            if (const int prt = proc.getRemotePort(); prt > 0)
            {
                g.setColour (textDim.withAlpha (0.7f)); g.setFont (font (9.0f, W::SemiBold, 0.2f));
                g.drawText ("IPAD REMOTE", r.withHeight (14.0f), juce::Justification::centredLeft);
                g.setColour (text.withAlpha (0.75f)); g.setFont (font (11.0f, W::Medium));
                auto addr = RemoteServer::addresses (prt);
                for (int i = 0; i < juce::jmin (3, addr.size()); ++i)
                    g.drawText (addr[i].fromFirstOccurrenceOf ("//", false, false), r.withTrimmedTop (16.0f + 15.0f * (float) i).withHeight (14.0f), juce::Justification::centredLeft);
            }
            return;
        }
        const int sec = proc.getSection();
        const bool playing = proc.playing.load(), loop = proc.loopOn.load();
        g.setColour (goldMid); g.setFont (font (9.0f, W::SemiBold, 0.24f));
        g.drawText (juce::String (playing ? (loop ? "LOOPING" : "PLAYING") : "SONG") + (proc.extClockActive.load() ? "  -  PLAYBACK SYNC" : ""), r.withHeight (14.0f), juce::Justification::centredLeft);
        g.setColour (Colours::white); g.setFont (display (17.0f, true, 0.04f));
        g.drawText (song->name, r.withTrimmedTop (14.0f).withHeight (24.0f), juce::Justification::centredLeft, true);
        if (juce::isPositiveAndBelow (sec, (int) song->sections.size()))
        {
            const auto& s = song->sections[(size_t) sec];
            apollo::SongTimeline t; t.build (*song);
            const double pos = proc.posBeats.load();
            const int meter = song->sectionMeter (sec);
            const int bar = juce::jlimit (1, s.bars, (int) ((pos - t.start[sec]) / meter) + 1);
            g.setColour (Colour::fromString ("ff" + s.colour.trimCharactersAtStart ("#")));
            g.fillEllipse (r.getX(), r.getY() + 44.0f, 8.0f, 8.0f);
            g.setColour (text); g.setFont (font (12.0f, W::SemiBold));
            g.drawText (s.name + "   bar " + juce::String (bar) + "/" + juce::String (s.bars), r.withTrimmedTop (38.0f).withTrimmedLeft (14.0f).withHeight (20.0f), juce::Justification::centredLeft, true);
            const float prog = (float) juce::jlimit (0.0, 1.0, (pos - t.start[sec]) / juce::jmax (1.0e-6, t.start[sec + 1] - t.start[sec]));
            const auto bar0 = Rectangle<float> (r.getX(), r.getY() + 62.0f, r.getWidth(), 3.0f);
            g.setColour (Colours::white.withAlpha (0.12f)); g.fillRoundedRectangle (bar0, 1.5f);
            g.setColour (goldMid); g.fillRoundedRectangle (bar0.withWidth (bar0.getWidth() * prog), 1.5f);
        }
    }
public:
    void openBrowser() { browser.open(); browser.setVisible (true); browser.toFront (true); }
    void closeBrowser() { browser.setVisible (false); }
private:
    void showMoreMenu()
    {
        juce::PopupMenu m;
        m.addItem (1, "Presets...");
        m.addSeparator();
        m.addItem (3, "Settings...");
        m.addItem (6, "iPad remote...");
        m.addItem (7, "Open song editor in browser");
        m.addItem (4, update.valid() ? "Update to " + update.version + " now" : juce::String ("Check for updates and install"));
        m.addSeparator();
        m.addItem (5, juce::String ("Version ") + JucePlugin_VersionString, false, false);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&more), [this] (int r)
        {
            if (r == 1) openBrowser();
            else if (r == 3) openSettings();
            else if (r == 6)
            {
                const int prt = proc.getRemotePort();
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "iPad remote",
                    prt > 0 ? "On the iPad (same Wi-Fi), open Safari and go to:\n\n" + RemoteServer::addresses (prt).joinIntoString ("\n")
                              + "\n\nThen Share > Add to Home Screen for a full-screen controller."
                            : juce::String ("The remote couldn't start: ports 8320-8329 are all in use."));
            }
            else if (r == 7) { if (const int prt = proc.getRemotePort(); prt > 0) juce::URL ("http://localhost:" + juce::String (prt)).launchInDefaultBrowser(); }
            else if (r == 4)
            {
                // one press: check the server now and install straight away if there's something newer
                if (update.valid()) startInstall();
                else { installAfterCheck = true; status = "Checking for updates..."; updater.checkNow(); }
            }
        });
    }
    void openSettings()
    {
        auto* top = getTopLevelComponent();
        juce::CallOutBox::launchAsynchronously (std::make_unique<SettingsPanel> (proc.apvts), top->getLocalArea (&more, more.getLocalBounds()), top);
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
    PresetManager& presetMgr; PresetBrowser browser; int seenChange = -1, songTick = 0;
    Rectangle<int> songArea { 846, 30, 196, 70 }; double presetHash = 0.0;
    juce::TextButton updateNowButton; bool installAfterCheck = false;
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
void ApolloAudioProcessorEditor::showPresets (bool on) { if (content != nullptr) { if (on) content->openBrowser(); else content->closeBrowser(); } }
void ApolloAudioProcessorEditor::showPage (int index) { if (content != nullptr) content->showPage (juce::jlimit (0, 4, index), false); }
