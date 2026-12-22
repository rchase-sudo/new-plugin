#include "NexusEditor.h"
#include "../dsp/PitchDetector.h"
#include "BinaryData.h"
#if APOLLO_STANDALONE_UI
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

namespace
{
/** What the standalone app's audio device is doing, so the header can say why there is no sound. */
struct AudioStatus { bool standalone = false, hasDevice = false, hasInput = false, muted = false; juce::String name; };
AudioStatus audioStatus()
{
    AudioStatus a;
   #if APOLLO_STANDALONE_UI
    if (juce::JUCEApplicationBase::isStandaloneApp())
        if (auto* h = juce::StandalonePluginHolder::getInstance())
        {
            a.standalone = true;
            a.muted = (bool) h->getMuteInputValue().getValue();
            if (auto* d = h->deviceManager.getCurrentAudioDevice())
            { a.hasDevice = true; a.name = d->getName(); a.hasInput = d->getActiveInputChannels().countNumberOfSetBits() > 0; }
        }
   #endif
    return a;
}
void openAudioSettings()
{
   #if APOLLO_STANDALONE_UI
    if (juce::JUCEApplicationBase::isStandaloneApp()) if (auto* h = juce::StandalonePluginHolder::getInstance()) h->showAudioSettingsDialog();
   #endif
}
void unmuteInput()
{
   #if APOLLO_STANDALONE_UI
    if (juce::JUCEApplicationBase::isStandaloneApp()) if (auto* h = juce::StandalonePluginHolder::getInstance()) h->getMuteInputValue().setValue (false);
   #endif
}
}

namespace nexus
{
using juce::Colour; namespace Colours = juce::Colours; using juce::Graphics; using juce::Rectangle;

//==============================================================================
// Look
namespace ui
{
const Colour bg (0xff07080c), panel (0xff10121a), panel2 (0xff161822), line (0x47c9a24a), gold (0xffd8b45c), goldDark (0xff8a6a2a),
             text (0xffeee7d8), dim (0xff9a9384), faint (0xff5d584e), live (0xff49d18c);

juce::Typeface::Ptr face (const char* name)
{
    static std::map<juce::String, juce::Typeface::Ptr> cache;
    auto& t = cache[name];
    if (t == nullptr) { int size = 0; if (auto* d = BinaryData::getNamedResource (name, size)) t = juce::Typeface::createSystemTypefaceFor (d, (size_t) size); }
    return t;
}
juce::Font font (float h, const char* w = "InterMedium_ttf", float tracking = 0.0f)
{
    juce::Font f (juce::FontOptions (face (w)).withHeight (h));
    if (tracking != 0.0f) f.setExtraKerningFactor (tracking);
    return f;
}
juce::Font display (float h) { return font (h, "CinzelBold_ttf", 0.04f); }

const juce::Image& asset (const char* name)
{
    static std::map<juce::String, juce::Image> cache;
    auto& img = cache[name];
    if (! img.isValid()) { int size = 0; if (auto* d = BinaryData::getNamedResource (name, size)) img = juce::ImageCache::getFromMemory (d, size); }
    return img;
}

/** Artwork for a model in the block panel. */
const char* artFor (const juce::String& id)
{
    if (id == "riot") return "amp_riot_png";
    if (id == "cathedral") return "amp_cathedral_png";
    if (id == "ember") return "amp_ember_png";
    if (id == "soloist") return "amp_soloist_png";
    if (id == "cab") return "cab_png";
    if (id == "green" || id == "harmony" || id == "octaver") return "tall_green_png";
    if (id == "comp" || id == "gate" || id == "boost" || id == "opto" || id == "swell") return "tall_blue_png";
    if (id == "treble" || id == "octfuzz" || id == "crusher") return "tall_red_png";
    if (id == "rotary" || id == "univibe" || id == "ringmod" || id == "pitch") return "tall_teal_png";
    if (id == "reverse" || id == "dual" || id == "looper") return "tall_orange_png";
    if (id == "dist") return "tall_red_png";
    if (id == "gold") return "tall_gold_png";
    if (id == "chorus" || id == "flanger" || id == "vibrato") return "tall_blue2_png";
    if (id == "delay" || id == "tape" || id == "analog" || id == "tremolo") return "tall_orange_png";
    if (id == "hall" || id == "plate" || id == "room" || id == "spring" || id == "fuzz") return "tall_purple_png";
    if (id == "doubler" || id == "phaser" || id == "wah") return "tall_teal_png";
    return nullptr;
}

class Look final : public juce::LookAndFeel_V4
{
public:
    Look()
    {
        setColour (juce::ComboBox::backgroundColourId, panel2); setColour (juce::ComboBox::outlineColourId, Colour (0x22ffffff));
        setColour (juce::ComboBox::textColourId, text); setColour (juce::ComboBox::arrowColourId, gold);
        setColour (juce::PopupMenu::backgroundColourId, Colour (0xff12141c)); setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, goldDark); setColour (juce::PopupMenu::highlightedTextColourId, Colours::white);
        setColour (juce::TextButton::buttonColourId, panel2); setColour (juce::TextButton::textColourOffId, text); setColour (juce::TextButton::textColourOnId, Colour (0xff1a1408));
        setColour (juce::TextButton::buttonOnColourId, gold);
        setColour (juce::AlertWindow::backgroundColourId, Colour (0xff12141c)); setColour (juce::AlertWindow::textColourId, text);
        setColour (juce::TextEditor::backgroundColourId, panel2); setColour (juce::TextEditor::textColourId, text); setColour (juce::TextEditor::outlineColourId, Colour (0x33ffffff));
    }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (13.0f); }
    juce::Font getPopupMenuFont() override { return font (14.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (12.0f, "InterSemiBold_ttf", 0.08f); }
    juce::Font getAlertWindowMessageFont() override { return font (14.0f); }
    juce::Font getAlertWindowTitleFont() override { return display (18.0f); }

    void drawButtonBackground (Graphics& g, juce::Button& b, const Colour&, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        if (on) g.setGradientFill (juce::ColourGradient (Colour (0xffe7c873), 0, r.getY(), Colour (0xffb48a35), 0, r.getBottom(), false));
        else g.setGradientFill (juce::ColourGradient (Colour (0xff1c1e28), 0, r.getY(), Colour (0xff12131a), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (on ? Colour (0xfff3dc98) : Colour (over ? 0x40ffffff : 0x1effffff));
        g.drawRoundedRectangle (r, 8.0f, 1.0f);
        if (down) { g.setColour (Colour (0x22000000)); g.fillRoundedRectangle (r, 8.0f); }
    }
    void drawToggleButton (Graphics& g, juce::ToggleButton& b, bool, bool) override
    {
        auto r = b.getLocalBounds().toFloat();
        const auto sw = r.removeFromRight (44.0f).withSizeKeepingCentre (40.0f, 22.0f);
        const bool on = b.getToggleState();
        g.setColour (on ? gold : Colour (0xff2a2b33)); g.fillRoundedRectangle (sw, 11.0f);
        g.setColour (on ? Colours::white : Colour (0xffbbbbbb));
        g.fillEllipse (on ? sw.getRight() - 19.0f : sw.getX() + 3.0f, sw.getY() + 3.0f, 16.0f, 16.0f);
        g.setColour (dim); g.setFont (font (12.0f, "InterSemiBold_ttf", 0.06f));
        g.drawText (b.getButtonText(), r, juce::Justification::centredLeft);
    }
    void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto area = Rectangle<int> (x, y, w, h).toFloat();
        const float d = juce::jmin (area.getWidth(), area.getHeight()) - 8.0f;
        const auto c = area.getCentre();
        const auto col = s.findColour (juce::Slider::rotarySliderFillColourId);
        const float angle = a0 + pos * (a1 - a0);
        // value arc
        juce::Path track; track.addCentredArc (c.x, c.y, d * 0.5f + 3.0f, d * 0.5f + 3.0f, 0, a0, a1, true);
        g.setColour (Colour (0x22ffffff)); g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        juce::Path arc; arc.addCentredArc (c.x, c.y, d * 0.5f + 3.0f, d * 0.5f + 3.0f, 0, a0, angle, true);
        g.setColour (col); g.strokePath (arc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        // knob artwork
        g.setGradientFill (juce::ColourGradient (Colours::black.withAlpha (0.6f), c.x, c.y + d * 0.2f, Colours::transparentBlack, c.x, c.y + d * 0.75f, true));
        g.fillEllipse (c.x - d * 0.6f, c.y - d * 0.45f, d * 1.2f, d * 1.2f);
        const auto& im = asset ("knob_png");
        if (im.isValid())
        {
            g.setImageResamplingQuality (Graphics::highResamplingQuality);
            g.drawImageTransformed (im, juce::AffineTransform::translation (-(float) im.getWidth() * 0.5f, -(float) im.getHeight() * 0.5f)
                                          .scaled (d / (float) im.getWidth(), d / (float) im.getHeight()).rotated (angle).translated (c.x, c.y));
        }
    }
};

void led (Graphics& g, juce::Point<float> c, float r, Colour col, bool on)
{
    if (on) { g.setGradientFill (juce::ColourGradient (col.withAlpha (0.55f), c.x, c.y, col.withAlpha (0.0f), c.x + r * 4.0f, c.y, true)); g.fillEllipse (c.x - r * 4.0f, c.y - r * 4.0f, r * 8.0f, r * 8.0f); }
    g.setColour (on ? col.brighter (0.5f) : Colour (0xff2a1a12)); g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
    g.setColour (Colours::black.withAlpha (0.5f)); g.drawEllipse (c.x - r, c.y - r, r * 2, r * 2, 0.8f);
}
} // namespace ui

//==============================================================================
/** A knob, switch or toggle bound to one parameter of the selected block. */
struct ParamControl final : public juce::Component
{
    ParamControl (NexusProcessor& p, int r, int c, int index, Colour col) : proc (p), row (r), slot (c), idx (index)
    {
        auto* b = proc.chain().at (row, slot);
        const auto& s = b->info.params[(size_t) idx];
        spec = s;
        if (s.isBool)
        {
            toggle.setButtonText (s.name.toUpperCase());
            toggle.setToggleState (b->get (idx) > 0.5f, juce::dontSendNotification);
            toggle.onClick = [this] { proc.setParam (row, slot, idx, toggle.getToggleState() ? 1.0f : 0.0f); };
            addAndMakeVisible (toggle);
        }
        else if (s.choices.size() > 0)
        {
            for (int i = 0; i < s.choices.size(); ++i) combo.addItem (s.choices[i], i + 1);
            combo.setSelectedId (juce::roundToInt (b->get (idx)) + 1, juce::dontSendNotification);
            combo.onChange = [this] { proc.setParam (row, slot, idx, (float) (combo.getSelectedId() - 1)); };
            addAndMakeVisible (combo);
        }
        else
        {
            knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            knob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            knob.setRange (0.0, 1.0);
            knob.setColour (juce::Slider::rotarySliderFillColourId, col);
            knob.setDoubleClickReturnValue (true, s.toNorm (s.def));
            knob.setValue (s.toNorm (b->get (idx)), juce::dontSendNotification);
            knob.onValueChange = [this] { proc.setParam (row, slot, idx, spec.fromNorm ((float) knob.getValue())); repaint(); };
            knob.setMouseDragSensitivity (220);
            addAndMakeVisible (knob);
        }
        knob.addMouseListener (this, false); combo.addMouseListener (this, false); toggle.addMouseListener (this, false);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu()) return;
        auto* b = proc.chain().at (row, slot); if (b == nullptr) return;
        const int cc = b->paramCC[(size_t) idx].load();
        juce::PopupMenu m;
        m.addSectionHeader (spec.name);
        m.addItem (1, "Assign a MIDI controller (move it now)");
        if (cc >= 0) m.addItem (2, "Remove MIDI controller (CC " + juce::String (cc) + ")");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int r)
        { if (r == 1) proc.startLearn (row, slot, idx); else if (r == 2) proc.clearCC (row, slot, idx); });
    }
    void paintOverChildren (Graphics& g) override
    {
        auto* b = proc.chain().at (row, slot);
        if (b == nullptr || idx >= b->numParams()) return;
        if (const int cc = b->paramCC[(size_t) idx].load(); cc >= 0)
        {
            const auto r = Rectangle<float> ((float) getWidth() - 40.0f, 0.0f, 38.0f, 14.0f);
            g.setColour (ui::gold.withAlpha (0.9f)); g.fillRoundedRectangle (r, 4.0f);
            g.setColour (Colour (0xff15110a)); g.setFont (ui::font (9.0f, "InterBold_ttf"));
            g.drawText ("CC " + juce::String (cc), r, juce::Justification::centred);
        }
    }
    bool isChoice() const { return spec.choices.size() > 0 || spec.isBool; }
    void refresh()
    {
        auto* b = proc.chain().at (row, slot);
        if (b == nullptr || idx >= b->numParams()) return;
        const float v = b->get (idx);
        if (spec.isBool) toggle.setToggleState (v > 0.5f, juce::dontSendNotification);
        else if (spec.choices.size() > 0) combo.setSelectedId (juce::roundToInt (v) + 1, juce::dontSendNotification);
        else if (! knob.isMouseButtonDown()) { knob.setValue (spec.toNorm (v), juce::dontSendNotification); repaint(); }
    }
    void paint (Graphics& g) override
    {
        if (spec.isBool) return;
        auto* b = proc.chain().at (row, slot);
        g.setColour (ui::text); g.setFont (ui::font (12.0f, "InterSemiBold_ttf", 0.06f));
        if (spec.choices.size() > 0) { g.setColour (ui::dim); g.drawText (spec.name.toUpperCase(), getLocalBounds().removeFromTop (18), juce::Justification::centredLeft); return; }
        auto r = getLocalBounds();
        g.drawText (spec.name.toUpperCase(), r.removeFromBottom (34).removeFromTop (16), juce::Justification::centred);
        g.setColour (ui::gold); g.setFont (ui::font (12.0f));
        if (b != nullptr) g.drawText (spec.text (b->get (idx)), getLocalBounds().removeFromBottom (18), juce::Justification::centred);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        if (spec.isBool) toggle.setBounds (r.withSizeKeepingCentre (r.getWidth(), 28));
        else if (spec.choices.size() > 0) combo.setBounds (r.withTrimmedTop (20).withHeight (30));
        else knob.setBounds (r.withTrimmedBottom (34).reduced (4));
    }
    NexusProcessor& proc; int row, slot, idx; ParamSpec spec;
    juce::Slider knob; juce::ComboBox combo; juce::ToggleButton toggle;
};

//==============================================================================
struct NexusEditor::Content final : public juce::Component, private juce::Timer
{
    explicit Content (NexusProcessor& p) : proc (p)
    {
        setLookAndFeel (&look);
        setOpaque (true);
        for (auto* b : { &prevBtn, &nextBtn, &saveBtn, &seriesBtn, &parallelBtn, &dualBtn, &tunerBtn, &menuBtn, &updateBtn, &tDown, &tUp, &removeBtn, &bypassBtn, &replaceBtn, &tapBtn, &irBtn })
            addAndMakeVisible (b);
        addChildComponent (audioBtn);
        audioBtn.onClick = [this]
        {
            const auto a = audioStatus();
            if (a.hasDevice && a.hasInput && a.muted) unmuteInput(); else openAudioSettings();
            refreshAudioStatus();
        };
        refreshAudioStatus();
        dualBtn.setButtonText ("2 + 2"); dualBtn.setTooltip ("Two rigs side by side: A into B, blended with C into D");
        dualBtn.onClick = [this] { proc.setRouting (Chain::dual); rebuild(); };
        tapBtn.setButtonText ("TAP"); tapBtn.onClick = [this] { proc.tapTempo(); repaint (860, 76, 130, 32); };
        tapBtn.setTriggeredOnMouseDown (true);
        irBtn.setButtonText ("LOAD IR..."); irBtn.setVisible (false);
        irBtn.onClick = [this]
        {
            if (selRow < 0) return;
            auto* blk = proc.chain().at (selRow, selCol); if (blk == nullptr) return;
            const bool isNam = blk->fileKind() == "nam";
            chooser = std::make_unique<juce::FileChooser> (isNam ? "Load a NAM capture" : "Load an impulse response", Block::userFolder (blk->fileKind()), isNam ? "*.nam" : "*.wav;*.aif;*.aiff");
            const int r = selRow, c = selCol;
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, r, c, isNam] (const juce::FileChooser& fc)
            {
                const auto f = fc.getResult(); if (! f.existsAsFile()) return;
                proc.setBlockFile (r, c, f.getFullPathName());
                if (auto* b = proc.chain().at (r, c); b != nullptr && ! isNam) b->set (0, (float) CabBlock::userCab);
                rebuild();
            });
        };
        prevBtn.setButtonText ("<"); nextBtn.setButtonText (">"); saveBtn.setButtonText ("SAVE");
        seriesBtn.setButtonText ("SERIES"); parallelBtn.setButtonText ("PARALLEL"); tunerBtn.setButtonText ("TUNER"); menuBtn.setButtonText ("...");
        tDown.setButtonText ("-"); tUp.setButtonText ("+"); removeBtn.setButtonText ("REMOVE"); bypassBtn.setButtonText ("BYPASS"); replaceBtn.setButtonText ("CHANGE MODEL");
        updateBtn.setVisible (false); updateBtn.setToggleState (true, juce::dontSendNotification);
        prevBtn.onClick = [this] { stepPreset (-1); };
        nextBtn.onClick = [this] { stepPreset (1); };
        saveBtn.onClick = [this] { savePreset (false); };
        seriesBtn.onClick = [this] { proc.setRouting (Chain::series); rebuild(); };
        parallelBtn.onClick = [this] { proc.setRouting (Chain::parallel); rebuild(); };
        tunerBtn.onClick = [this] { setTuner (! tunerOn); };
        tDown.onClick = [this] { nudgeTranspose (-1); };
        tUp.onClick = [this] { nudgeTranspose (1); };
        menuBtn.onClick = [this] { showMenu(); };
        removeBtn.onClick = [this] { if (selRow >= 0) { proc.setBlock (selRow, selCol, {}); selRow = -1; rebuild(); } };
        bypassBtn.onClick = [this] { if (selRow >= 0) { proc.toggleBlock (selRow, selCol); rebuild(); } };
        replaceBtn.onClick = [this] { if (selRow >= 0) openPicker (selRow, selCol); };
        updateBtn.onClick = [this] { if (update.valid() && ! installing) { installing = true; updateBtn.setButtonText ("INSTALLING..."); updater.install (update); } };

        for (auto* k : { &inKnob, &outKnob })
        {
            k->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag); k->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            k->setColour (juce::Slider::rotarySliderFillColourId, ui::gold); addAndMakeVisible (k);
        }
        inAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "in_gain", inKnob);
        outAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "out_gain", outKnob);
        inKnob.onValueChange = outKnob.onValueChange = [this] { repaint (0, 0, getWidth(), 110); };

        updater.onAvailable = [this] (const apollo::Updater::Info& i) { update = i; updateBtn.setButtonText ("UPDATE " + i.version); updateBtn.setVisible (true); };
        updater.onChecked = [this] (bool found)
        {
            if (! checkingByHand) return;
            checkingByHand = false;
            if (found) { installing = true; updateBtn.setButtonText ("INSTALLING..."); updater.install (update); }
            else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Apollo Nexus",
                     updater.lastCheckFailed.load() ? juce::String ("Couldn't reach the update server.") : "You're on the latest version (" + juce::String (JucePlugin_VersionString) + ").");
        };
        updater.onInstallStarted = [this] (bool ok, const juce::String& msg)
        {
            installing = false;
            updateBtn.setButtonText (ok ? "UPDATED" : "UPDATE FAILED");
            if (! ok) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Update", msg);
        };
        updater.check();

        rebuild();
        startTimerHz (30);
    }
    ~Content() override { proc.tunerActive.store (false); setLookAndFeel (nullptr); }

    //==========================================================================
    // Layout constants
    static constexpr int W = 1280, H = 800;
    static constexpr int slotW = 128, slotH = 60, gapX = 18, gridX = (W - (8 * slotW + 7 * gapX)) / 2, rowTop = 164, rowPitch = 72;
    static int rowY (int r) { return rowTop + r * rowPitch; }
    static constexpr int sceneY = 122, sceneH = 30, sceneGap = 8, sceneW = (8 * slotW + 7 * gapX - 7 * sceneGap) / 8;
    Rectangle<int> sceneRect (int i) const { return { gridX + i * (sceneW + sceneGap), sceneY, sceneW, sceneH }; }
    int sceneAt (juce::Point<int> p) const { for (int i = 0; i < Block::numScenes; ++i) if (sceneRect (i).contains (p)) return i; return -1; }
    Rectangle<int> tempoRect() const { return { 920, 80, 62, 24 }; }
    Rectangle<int> slotRect (int r, int c) const { return { gridX + c * (slotW + gapX), rowY (r), slotW, slotH }; }
    std::pair<int, int> slotAt (juce::Point<int> p) const
    {
        for (int r = 0; r < Chain::rows; ++r) for (int c = 0; c < Chain::cols; ++c) if (slotRect (r, c).expanded (gapX / 2, 6).contains (p)) return { r, c };
        return { -1, -1 };
    }
    Rectangle<int> panelArea() const { return { 16, 452, W - 32, H - 452 - 14 }; }

    void resized() override
    {
        prevBtn.setBounds (418, 26, 32, 44); nextBtn.setBounds (830, 26, 32, 44);
        saveBtn.setBounds (872, 26, 70, 20); menuBtn.setBounds (W - 58, 14, 42, 26);
        seriesBtn.setBounds (456, 80, 62, 24); parallelBtn.setBounds (520, 80, 76, 24); dualBtn.setBounds (598, 80, 54, 24);
        tunerBtn.setBounds (656, 80, 74, 24); tDown.setBounds (742, 80, 26, 24); tUp.setBounds (836, 80, 26, 24);
        updateBtn.setBounds (872, 50, 110, 20);
        tapBtn.setBounds (872, 80, 44, 24);
        audioBtn.setBounds (1062, 40, 150, 20);
        inKnob.setBounds (232, 22, 60, 60); outKnob.setBounds (988, 22, 60, 60);
        auto pa = panelArea();
        bypassBtn.setBounds (pa.getX() + 20, pa.getBottom() - 44, 86, 28);
        replaceBtn.setBounds (pa.getX() + 112, pa.getBottom() - 44, 116, 28);
        removeBtn.setBounds (pa.getX() + 234, pa.getBottom() - 44, 64, 28);
        irBtn.setBounds (pa.getX() + 20, pa.getBottom() - 78, 278, 26);
        layoutControls();
        if (overlay != nullptr) overlay->setBounds (getLocalBounds());
    }

    //==========================================================================
    void paint (Graphics& g) override
    {
        g.fillAll (ui::bg);
        // backdrop: the cathedral, dimmed
        if (const auto& bg = ui::asset ("background_jpg"); bg.isValid())
        {
            g.setOpacity (0.22f); g.drawImage (bg, getLocalBounds().toFloat(), juce::RectanglePlacement::fillDestination); g.setOpacity (1.0f);
        }
        g.setGradientFill (juce::ColourGradient (Colours::transparentBlack, W * 0.5f, H * 0.35f, ui::bg.withAlpha (0.9f), 0, H * 0.35f - W * 0.5f, true));
        g.fillRect (getLocalBounds());
        paintHeader (g);
        paintScenes (g);
        paintGrid (g);
        paintPanel (g);
    }

    void paintHeader (Graphics& g)
    {
        g.setGradientFill (juce::ColourGradient (Colour (0xf00b0c12), 0, 0, Colour (0xc007080c), 0, 112, false));
        g.fillRect (0, 0, W, 112);
        g.setColour (ui::line); g.fillRect (0, 112, W, 1);
        // brand
        g.setColour (ui::dim); g.setFont (ui::font (11.0f, "InterSemiBold_ttf", 0.6f));
        g.drawText ("APOLLO", 24, 20, 180, 14, juce::Justification::left);
        g.setColour (ui::gold); g.setFont (ui::display (36.0f));
        g.drawText ("NEXUS", 22, 32, 200, 44, juce::Justification::left);
        g.setColour (ui::faint); g.setFont (ui::font (10.0f, "InterMedium_ttf", 0.2f));
        g.drawText ("MODULAR AMP & FX", 24, 76, 200, 14, juce::Justification::left);
        // preset box
        const auto box = Rectangle<float> (456.0f, 24.0f, 368.0f, 48.0f);
        g.setColour (Colour (0xcc12141c)); g.fillRoundedRectangle (box, 10.0f);
        g.setColour (presetHover ? ui::gold : ui::line); g.drawRoundedRectangle (box, 10.0f, 1.0f);
        const int slot = proc.presets.slotOf (proc.presets.current);
        const auto badge = box.withWidth (54.0f).reduced (6.0f);
        g.setColour (slot >= 0 ? ui::gold : ui::panel2); g.fillRoundedRectangle (badge, 7.0f);
        g.setColour (slot >= 0 ? Colour (0xff15110a) : ui::dim); g.setFont (ui::display (16.0f));
        g.drawText (slot >= 0 ? juce::String (slot / 8 + 1) + juce::String::charToString ((juce::juce_wchar) ('A' + slot % 8)) : juce::String ("-"), badge, juce::Justification::centred);
        g.setColour (Colours::white); g.setFont (ui::display (20.0f));
        g.drawText (proc.presetName() + (proc.modified ? " *" : ""), box.withTrimmedLeft (62.0f).withTrimmedRight (10.0f), juce::Justification::centredLeft, true);
        // transpose readout
        const int st = juce::roundToInt (proc.apvts.getRawParameterValue ("transpose")->load());
        g.setColour (Colour (0xcc12141c)); g.fillRoundedRectangle (770.0f, 80.0f, 64.0f, 24.0f, 6.0f);
        g.setColour (st != 0 ? ui::gold : ui::dim); g.setFont (ui::font (12.0f, "InterSemiBold_ttf"));
        g.drawText (st == 0 ? juce::String ("TUNE 0") : (st > 0 ? "+" : "") + juce::String (st) + " ST", 770, 80, 64, 24, juce::Justification::centred);
        // tempo
        {
            const auto tr = tempoRect().toFloat();
            g.setColour (Colour (0xcc12141c)); g.fillRoundedRectangle (tr, 6.0f);
            g.setColour (ui::gold); g.setFont (ui::font (12.0f, "InterSemiBold_ttf"));
            g.drawText (juce::String (proc.getTempo(), 1), tr, juce::Justification::centred);
        }
        // cpu
        {
            const float cpu = proc.cpuLoad.load() * 100.0f;
            g.setColour (cpu > 80.0f ? Colour (0xffff5a3a) : ui::dim); g.setFont (ui::font (9.0f, "InterSemiBold_ttf", 0.24f));
            g.drawText ("CPU " + juce::String (juce::roundToInt (cpu)) + "%", 1062, 22, 120, 12, juce::Justification::left);
        }
        if (proc.learning.load())
        {
            const auto lr = Rectangle<float> (456.0f, 24.0f, 368.0f, 48.0f);
            g.setColour (Colour (0xf0201608)); g.fillRoundedRectangle (lr, 10.0f);
            g.setColour (ui::gold); g.drawRoundedRectangle (lr, 10.0f, 1.5f);
            g.setFont (ui::font (14.0f, "InterSemiBold_ttf"));
            g.drawText ("Move a MIDI pedal, knob or switch now  (click to cancel)", lr, juce::Justification::centred);
        }
        // in / out
        auto meter = [&] (Rectangle<float> r, float v)
        {
            g.setColour (Colour (0x22ffffff)); g.fillRoundedRectangle (r, 2.0f);
            const float h = r.getHeight() * juce::jlimit (0.0f, 1.0f, juce::Decibels::gainToDecibels (v, -60.0f) / 60.0f + 1.0f);
            g.setGradientFill (juce::ColourGradient (Colour (0xff4ea3ff), 0, r.getBottom(), Colour (0xffff5a3a), 0, r.getY(), false));
            g.fillRoundedRectangle (r.withTop (r.getBottom() - h), 2.0f);
        };
        meter ({ 300.0f, 24.0f, 6.0f, 64.0f }, meterIn); meter ({ 974.0f, 24.0f, 6.0f, 64.0f }, meterOut);
        g.setColour (ui::dim); g.setFont (ui::font (10.0f, "InterSemiBold_ttf", 0.2f));
        g.drawText ("INPUT", 232, 84, 60, 12, juce::Justification::centred);
        g.drawText ("OUTPUT", 988, 84, 60, 12, juce::Justification::centred);
        g.setColour (ui::gold); g.setFont (ui::font (10.0f));
        g.drawText (juce::String (proc.apvts.getRawParameterValue ("in_gain")->load(), 1) + " dB", 232, 96, 60, 12, juce::Justification::centred);
        g.drawText (juce::String (proc.apvts.getRawParameterValue ("out_gain")->load(), 1) + " dB", 988, 96, 60, 12, juce::Justification::centred);
        // song status / remote address
        const auto sr = Rectangle<float> (1062.0f, 46.0f, 200.0f, 60.0f);
        if (auto* song = proc.currentSong())
        {
            g.setColour (ui::gold); g.setFont (ui::font (9.0f, "InterSemiBold_ttf", 0.24f));
            g.drawText (proc.playing.load() ? (proc.loopOn.load() ? "LOOPING" : "PLAYING") : "SONG", sr.withHeight (12.0f), juce::Justification::left);
            g.setColour (Colours::white); g.setFont (ui::display (14.0f));
            g.drawText (song->name, sr.withTrimmedTop (12.0f).withHeight (20.0f), juce::Justification::left, true);
            const int sec = proc.getSection();
            if (juce::isPositiveAndBelow (sec, (int) song->sections.size()))
            { g.setColour (ui::text); g.setFont (ui::font (11.0f)); g.drawText (song->sections[(size_t) sec].name, sr.withTrimmedTop (32.0f).withHeight (16.0f), juce::Justification::left, true); }
        }
        else if (const int prt = proc.getRemotePort(); prt > 0)
        {
            g.setColour (ui::dim); g.setFont (ui::font (9.0f, "InterSemiBold_ttf", 0.24f));
            g.drawText ("IPAD REMOTE", sr.withHeight (12.0f), juce::Justification::left);
            g.setColour (ui::text.withAlpha (0.8f)); g.setFont (ui::font (10.5f));
            const auto addr = RemoteServer::addresses (prt);
            for (int i = 0; i < juce::jmin (2, addr.size()); ++i)
                g.drawText (addr[i].fromFirstOccurrenceOf ("//", false, false), sr.withTrimmedTop (14.0f + 14.0f * (float) i).withHeight (14.0f), juce::Justification::left);
        }
    }

    void refreshAudioStatus()
    {
        const auto a = audioStatus();
        audioBtn.setVisible (a.standalone);
        if (! a.standalone) return;
        const bool bad = ! a.hasDevice || ! a.hasInput || a.muted;
        audioBtn.setButtonText (! a.hasDevice ? "NO AUDIO DEVICE - CLICK" : ! a.hasInput ? "NO INPUT CHOSEN - CLICK" : a.muted ? "INPUT MUTED - CLICK" : a.name.substring (0, 22));
        audioBtn.setColour (juce::TextButton::buttonColourId, bad ? Colour (0xffb3261e) : Colour (0xff12141c));
        audioBtn.setColour (juce::TextButton::textColourOffId, bad ? Colours::white : ui::dim);
        audioBtn.setTooltip (bad ? "Nexus is not getting your guitar. Click to fix." : "Audio device. Click for audio and MIDI settings.");
    }

    void paintScenes (Graphics& g)
    {
        const int cur = proc.getScene();
        for (int i = 0; i < Block::numScenes; ++i)
        {
            const auto r = sceneRect (i).toFloat(); const bool on = i == cur;
            g.setColour (on ? ui::gold : Colour (0xcc12141c)); g.fillRoundedRectangle (r, 8.0f);
            g.setColour (on ? ui::gold : (hoverScene == i ? ui::gold.withAlpha (0.6f) : ui::line)); g.drawRoundedRectangle (r, 8.0f, 1.0f);
            const auto letter = juce::String::charToString ((juce::juce_wchar) ('A' + i));
            g.setColour (on ? Colour (0xff15110a) : ui::gold); g.setFont (ui::display (15.0f));
            g.drawText (letter, r.withWidth (28.0f), juce::Justification::centred);
            auto name = proc.chain().sceneName (i); if (name.startsWith ("Scene ")) name = "SCENE";
            g.setColour (on ? Colour (0xff15110a) : ui::text.withAlpha (0.8f)); g.setFont (ui::font (11.0f, "InterSemiBold_ttf", 0.08f));
            g.drawText (name.toUpperCase(), r.withTrimmedLeft (28.0f).withTrimmedRight (6.0f), juce::Justification::centredLeft, true);
        }
    }

    void paintGrid (Graphics& g)
    {
        auto& ch = proc.chain();
        const int mode = ch.routing.load();
        auto yRow = [] (int r) { return (float) rowY (r) + slotH * 0.5f; };
        const float xIn = 24.0f, xOut = (float) W - 24.0f, xA0 = (float) gridX, xEnd = (float) (gridX + 8 * slotW + 7 * gapX);
        const float busL = xIn + 14.0f, busR = xOut - 14.0f, loopR = xEnd + 16.0f, loopL = xA0 - 16.0f;
        juce::Path wire;
        // rows r0..r1 in series: each row runs left to right, returns along the gap underneath, then feeds the next row
        auto snake = [&] (int r0, int r1, float xStart)
        {
            wire.startNewSubPath (xStart, yRow (r0)); wire.lineTo (xEnd, yRow (r0));
            for (int r = r0; r < r1; ++r)
            {
                const float ym = (float) rowY (r) + slotH + 6.0f;
                wire.quadraticTo (loopR, yRow (r), loopR, (yRow (r) + ym) * 0.5f); wire.quadraticTo (loopR, ym, xEnd, ym);
                wire.lineTo (xA0, ym);
                wire.quadraticTo (loopL, ym, loopL, (ym + yRow (r + 1)) * 0.5f); wire.quadraticTo (loopL, yRow (r + 1), xA0, yRow (r + 1));
                wire.lineTo (xEnd, yRow (r + 1));
            }
        };
        float yOut = yRow (0);
        if (mode == Chain::series)
        {
            int last = 0; for (int r = 0; r < Chain::rows; ++r) if (ch.rowUsed (r)) last = r;
            snake (0, last, xIn);
            wire.lineTo (xOut, yRow (last)); yOut = yRow (last);
        }
        else
        {
            // lanes side by side between a split on the left and a mix on the right
            const int step = mode == Chain::dual ? 2 : 1, lanes = Chain::numLanes (mode);
            float yMin = yRow (0), yMaxL = yRow (0), yMaxR = yRow (0); bool any = false;
            for (int k = 0; k < lanes; ++k)
            {
                if (! ch.laneUsed (mode, k)) continue;
                any = true;
                const int r0 = k * step, r1 = step == 2 && ch.rowUsed (r0 + 1) ? r0 + 1 : r0;
                snake (r0, r1, busL); wire.lineTo (busR, yRow (r1));
                yMaxL = std::max (yMaxL, yRow (r0)); yMaxR = std::max (yMaxR, yRow (r1));
            }
            if (! any) { wire.startNewSubPath (busL, yRow (0)); wire.lineTo (busR, yRow (0)); }
            wire.startNewSubPath (xIn, yRow (0)); wire.lineTo (busL, yRow (0)); wire.lineTo (busL, yMaxL);
            wire.startNewSubPath (busR, yMin); wire.lineTo (busR, yMaxR);
            wire.startNewSubPath (busR, yRow (0)); wire.lineTo (xOut, yRow (0));
        }
        g.setColour (Colour (0x55c9a24a));
        g.strokePath (wire, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        auto jack = [&] (float x, float y, const char* label)
        {
            g.setColour (ui::gold); g.fillEllipse (x - 7, y - 7, 14, 14);
            g.setColour (ui::bg); g.fillEllipse (x - 3, y - 3, 6, 6);
            g.setColour (ui::dim); g.setFont (ui::font (9.0f, "InterSemiBold_ttf", 0.2f));
            g.drawText (label, (int) x - 30, (int) y - 22, 60, 12, juce::Justification::centred);
        };
        jack (xIn, yRow (0), "IN"); jack (xOut, yOut, "OUT");
        g.setFont (ui::font (10.0f, "InterBold_ttf"));
        for (int r = 0; r < Chain::rows; ++r)
        {
            g.setColour (ch.rowUsed (r) ? ui::gold.withAlpha (0.8f) : ui::faint);
            g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + r)), 2, rowY (r) + slotH - 14, 14, 12, juce::Justification::centred);
        }

        for (int r = 0; r < Chain::rows; ++r)
            for (int c = 0; c < Chain::cols; ++c)
            {
                if (dragging && r == dragFrom.first && c == dragFrom.second) { paintEmpty (g, slotRect (r, c), true); continue; }
                if (auto* b = ch.at (r, c)) paintBlock (g, *b, slotRect (r, c).toFloat(), r == selRow && c == selCol);
                else paintEmpty (g, slotRect (r, c), hoverSlot == std::make_pair (r, c));
            }
        if (dragging)
            if (auto* b = ch.at (dragFrom.first, dragFrom.second))
            {
                g.setOpacity (0.85f);
                paintBlock (g, *b, slotRect (0, 0).toFloat().withCentre (dragPos.toFloat()), true);
                g.setOpacity (1.0f);
            }
    }

    void paintEmpty (Graphics& g, Rectangle<int> r, bool hot)
    {
        const auto f = r.toFloat().reduced (1.0f);
        g.setColour (Colour (hot ? 0x22d8b45c : 0x10ffffff)); g.fillRoundedRectangle (f, 12.0f);
        juce::Path p; p.addRoundedRectangle (f, 12.0f);
        juce::Path dashed; const float dash[] { 5.0f, 5.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, p, dash, 2);
        g.setColour (Colour (hot ? 0x99d8b45c : 0x33ffffff)); g.fillPath (dashed);
        g.setColour (Colour (hot ? 0xffd8b45c : 0x55ffffff)); g.setFont (ui::font (22.0f, "InterLight_ttf"));
        g.drawText ("+", r, juce::Justification::centred);
    }

    void paintBlock (Graphics& g, const Block& b, Rectangle<float> r, bool selected)
    {
        const auto col = b.info.getColour();
        const bool on = b.enabled.load();
        const auto f = r.reduced (1.0f);
        if (selected) { g.setColour (ui::gold.withAlpha (0.35f)); g.fillRoundedRectangle (f.expanded (5.0f), 15.0f); }
        g.setGradientFill (juce::ColourGradient (col.withMultipliedSaturation (on ? 1.0f : 0.25f).withMultipliedBrightness (on ? 0.55f : 0.3f), f.getX(), f.getY(),
                                                 Colour (0xff0e0f15), f.getRight(), f.getBottom(), false));
        g.fillRoundedRectangle (f, 12.0f);
        g.setColour (selected ? ui::gold : col.withAlpha (on ? 0.7f : 0.25f)); g.drawRoundedRectangle (f, 12.0f, selected ? 2.0f : 1.0f);
        // top: category + LED
        g.setColour (on ? col.brighter (0.4f) : ui::faint); g.setFont (ui::font (8.5f, "InterBold_ttf", 0.22f));
        g.drawText (juce::String (categoryName (b.info.category)).toUpperCase(), f.reduced (10.0f, 6.0f).removeFromTop (11.0f), juce::Justification::left);
        ui::led (g, { f.getRight() - 13.0f, f.getY() + 12.0f }, 3.5f, col, on);
        g.setColour (on ? Colours::white : ui::dim); g.setFont (ui::font (14.0f, "InterSemiBold_ttf"));
        g.drawFittedText (b.info.name, f.reduced (10.0f, 0.0f).withTrimmedTop (18.0f).withHeight (20.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
        const auto foot = f.reduced (10.0f, 6.0f).removeFromBottom (13.0f);
        if (! on) { g.setColour (ui::faint); g.setFont (ui::font (8.5f, "InterBold_ttf", 0.22f)); g.drawText ("BYPASSED", foot, juce::Justification::left); }
        else if (b.userFile.isNotEmpty()) { g.setColour (ui::gold.withAlpha (0.9f)); g.setFont (ui::font (10.0f)); g.drawText (juce::File (b.userFile).getFileNameWithoutExtension(), foot, juce::Justification::left, true); }
        else if (b.numParams() > 0)
        {
            const auto& sp = b.info.params[0];
            g.setColour (ui::gold.withAlpha (0.9f)); g.setFont (ui::font (10.0f));
            g.drawText (sp.name + "  " + sp.text (b.get (0)), foot, juce::Justification::left, true);
        }
    }

    void paintPanel (Graphics& g)
    {
        const auto pa = panelArea().toFloat();
        g.setColour (Colour (0xe010121a)); g.fillRoundedRectangle (pa, 16.0f);
        g.setColour (ui::line); g.drawRoundedRectangle (pa, 16.0f, 1.0f);
        auto* b = selRow >= 0 ? proc.chain().at (selRow, selCol) : nullptr;
        const auto info = Rectangle<float> (pa.getX() + 20.0f, pa.getY() + 18.0f, 300.0f, pa.getHeight() - 70.0f);
        if (b == nullptr)
        {
            g.setColour (Colours::white); g.setFont (ui::display (24.0f));
            g.drawText ("Signal Path", info.withHeight (30.0f), juce::Justification::left);
            g.setColour (ui::dim); g.setFont (ui::font (13.0f));
            g.drawFittedText ("Click an empty slot to add an amp, cab or effect. Click a block to edit it, drag it to move it, double-click to bypass, right-click for more.\n\n"
                              "SERIES runs A into B into C into D. PARALLEL runs every row you use side by side. 2 + 2 runs two rigs side by side: A into B, and C into D. "
                              "Set each path's level and pan here.",
                              info.withTrimmedTop (40.0f).toNearestInt(), juce::Justification::topLeft, 12);
            const int mode = proc.chain().routing.load();
            g.setFont (ui::font (11.0f, "InterBold_ttf", 0.2f));
            for (int k = 0; k < rowKnobs.size() / 2; ++k)
            {
                const int row = mode == Chain::dual ? k * 2 : k;
                g.setColour (proc.chain().laneUsed (mode, k) ? ui::gold : ui::faint);
                const auto letter = [] (int r) { return juce::String::charToString ((juce::juce_wchar) ('A' + r)); };
                g.drawText (mode == Chain::dual ? "PATH " + juce::String (k + 1) + "  (" + letter (row) + " > " + letter (row + 1) + ")" : "ROW " + letter (row),
                            (int) pa.getX() + 372 + k * 200, (int) pa.getY() + 24, 170, 14, juce::Justification::centred);
            }
            return;
        }
        const auto col = b->info.getColour();
        g.setColour (col); g.setFont (ui::font (10.0f, "InterBold_ttf", 0.24f));
        g.drawText (juce::String (categoryName (b->info.category)).toUpperCase(), info.withHeight (14.0f), juce::Justification::left);
        g.setColour (Colours::white); g.setFont (ui::display (26.0f));
        g.drawText (b->info.name, info.withTrimmedTop (14.0f).withHeight (34.0f), juce::Justification::left, true);
        g.setColour (ui::dim); g.setFont (ui::font (12.5f));
        g.drawFittedText (b->info.blurb, info.withTrimmedTop (50.0f).withHeight (40.0f).toNearestInt(), juce::Justification::topLeft, 3);
        const char* art = ui::artFor (b->info.id);
        if (b->info.id == "cab" && juce::roundToInt (b->get (0)) == 3) art = "cab_ember_png";
        if (const auto st = b->fileStatus(); st.isNotEmpty())
        {
            g.setColour (ui::gold.withAlpha (0.85f)); g.setFont (ui::font (12.0f));
            g.drawFittedText (st, (int) pa.getX() + 352, (int) pa.getBottom() - 46, (int) pa.getWidth() - 380, 30, juce::Justification::centredLeft, 2);
        }
        if (art != nullptr)
        {
            if (const auto& im = ui::asset (art); im.isValid())
            {
                auto a = info.withTrimmedTop (96.0f).withTrimmedBottom (b->fileKind().isNotEmpty() ? 38.0f : 2.0f);
                const float sc = juce::jmin (a.getWidth() / (float) im.getWidth(), a.getHeight() / (float) im.getHeight());
                auto dst = Rectangle<float> ((float) im.getWidth() * sc, (float) im.getHeight() * sc).withCentre (a.getCentre()).withX (a.getX());
                g.setOpacity (b->enabled.load() ? 1.0f : 0.4f);
                g.drawImage (im, dst, juce::RectanglePlacement::stretchToFit);
                g.setOpacity (1.0f);
            }
        }
        else if (b->info.category == Category::Amp)
        {
            // amps without their own artwork: a drawn head in the model's colour
            auto a = info.withTrimmedTop (104.0f).withHeight (118.0f).withWidth (290.0f);
            g.setOpacity (b->enabled.load() ? 1.0f : 0.4f);
            g.setGradientFill (juce::ColourGradient (Colour (0xff1b1c22), a.getX(), a.getY(), Colour (0xff0a0a0d), a.getX(), a.getBottom(), false));
            g.fillRoundedRectangle (a, 10.0f);
            g.setColour (ui::gold.withAlpha (0.8f)); g.drawRoundedRectangle (a.reduced (1.0f), 10.0f, 1.6f);
            auto grille = a.reduced (12.0f).withTrimmedBottom (42.0f);
            g.setColour (col.withAlpha (0.22f)); g.fillRoundedRectangle (grille, 5.0f);
            g.setColour (Colour (0x30000000));
            for (float x = grille.getX() + 4.0f; x < grille.getRight(); x += 6.0f) g.fillRect (x, grille.getY(), 2.0f, grille.getHeight());
            g.setColour (ui::gold); g.setFont (ui::display (26.0f));
            g.drawText (b->info.name.upToFirstOccurrenceOf (" ", false, false).toUpperCase(), grille, juce::Justification::centred);
            auto plate = a.reduced (12.0f).removeFromBottom (32.0f);
            g.setGradientFill (juce::ColourGradient (Colour (0xffd8b765), plate.getX(), plate.getY(), Colour (0xff8a6a2a), plate.getX(), plate.getBottom(), false));
            g.fillRoundedRectangle (plate, 4.0f);
            for (int i = 0; i < 6; ++i)
            {
                const float cx = plate.getX() + 26.0f + (float) i * (plate.getWidth() - 52.0f) / 5.0f, cy = plate.getCentreY();
                g.setColour (Colour (0xff111114)); g.fillEllipse (cx - 9.0f, cy - 9.0f, 18.0f, 18.0f);
                const float ang = juce::degreesToRadians (-135.0f + 270.0f * (i < b->numParams() ? b->info.params[(size_t) i].toNorm (b->get (i)) : 0.5f));
                g.setColour (Colours::white); g.drawLine (cx, cy, cx + std::sin (ang) * 8.0f, cy - std::cos (ang) * 8.0f, 1.6f);
            }
            g.setOpacity (1.0f);
        }
        g.setColour (ui::line); g.fillRect (pa.getX() + 336.0f, pa.getY() + 20.0f, 1.0f, pa.getHeight() - 40.0f);
    }

    //==========================================================================
    // Selected-block controls
    void rebuild()
    {
        controls.clear();
        rowKnobs.clear();
        auto* b = selRow >= 0 ? proc.chain().at (selRow, selCol) : nullptr;
        if (b == nullptr) selRow = -1;
        for (auto* btn : { &removeBtn, &bypassBtn, &replaceBtn }) btn->setVisible (b != nullptr);
        irBtn.setVisible (b != nullptr && b->fileKind().isNotEmpty());
        if (b != nullptr && b->fileKind().isNotEmpty())
            irBtn.setButtonText (b->userFile.isNotEmpty() ? juce::File (b->userFile).getFileNameWithoutExtension().substring (0, 22) : juce::String (b->fileKind() == "nam" ? "LOAD CAPTURE..." : "LOAD IR..."));
        if (b != nullptr)
        {
            bypassBtn.setButtonText (b->enabled.load() ? "BYPASS" : "TURN ON");
            for (int i = 0; i < b->numParams(); ++i) addAndMakeVisible (controls.add (new ParamControl (proc, selRow, selCol, i, b->info.getColour())));
        }
        else if (const int mode = proc.chain().routing.load(); mode != Chain::series)
        {
            const int lanes = Chain::numLanes (mode);
            for (int i = 0; i < lanes * 2; ++i)
            {
                auto* k = rowKnobs.add (new juce::Slider());
                k->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag); k->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
                k->setColour (juce::Slider::rotarySliderFillColourId, ui::gold);
                const int row = (i / 2) * (mode == Chain::dual ? 2 : 1); const bool isPan = (i % 2) == 1;
                k->setRange (isPan ? -1.0 : 0.0, isPan ? 1.0 : 1.5);
                k->setValue (isPan ? proc.chain().rowPan[row].load() : proc.chain().rowLevel[row].load(), juce::dontSendNotification);
                k->setDoubleClickReturnValue (true, isPan ? 0.0 : 1.0);
                k->onValueChange = [this, k, row, isPan] { (isPan ? proc.chain().rowPan[row] : proc.chain().rowLevel[row]).store ((float) k->getValue()); proc.modified = true; repaint(); };
                k->setName (isPan ? "Pan" : "Level");
                addAndMakeVisible (k);
            }
        }
        seriesBtn.setToggleState (proc.chain().routing.load() == Chain::series, juce::dontSendNotification);
        parallelBtn.setToggleState (proc.chain().routing.load() == Chain::parallel, juce::dontSendNotification);
        dualBtn.setToggleState (proc.chain().routing.load() == Chain::dual, juce::dontSendNotification);
        saveBtn.setToggleState (proc.modified, juce::dontSendNotification);
        layoutControls();
        repaint();
    }

    void layoutControls()
    {
        const auto pa = panelArea();
        auto area = Rectangle<int> (pa.getX() + 352, pa.getY() + 22, pa.getWidth() - 372, pa.getHeight() - 44);
        if (! rowKnobs.isEmpty())
        {
            for (int i = 0; i < rowKnobs.size(); ++i) rowKnobs[i]->setBounds (area.getX() + 20 + (i / 2) * 200 + (i % 2) * 90, area.getY() + 30, 80, 80);
            return;
        }
        // knobs on the first rows, switches and selectors in a strip underneath
        juce::Array<ParamControl*> knobs, others;
        for (auto* c : controls) (c->isChoice() ? others : knobs).add (c);
        const int kw = 96, kh = 122;
        const int perRow = juce::jmax (1, area.getWidth() / kw);
        for (int i = 0; i < knobs.size(); ++i)
            knobs[i]->setBounds (area.getX() + (i % perRow) * kw, area.getY() + (i / perRow) * kh, kw, kh);
        const int rowsUsed = (knobs.size() + perRow - 1) / perRow;
        const int y = area.getY() + juce::jmax (1, rowsUsed) * kh + (knobs.isEmpty() ? -kh : 6);
        for (int i = 0; i < others.size(); ++i) others[i]->setBounds (area.getX() + i * 200, y, 184, 54);
    }

    void paintOverChildren (Graphics& g) override
    {
        if (! rowKnobs.isEmpty())
        {
            g.setFont (ui::font (11.0f, "InterSemiBold_ttf", 0.06f));
            for (auto* k : rowKnobs)
            {
                g.setColour (ui::text); g.drawText (k->getName().toUpperCase(), k->getBounds().translated (0, 82).withHeight (14), juce::Justification::centred);
                g.setColour (ui::gold);
                const auto v = k->getValue();
                g.drawText (k->getName() == "Pan" ? (std::abs (v) < 0.02 ? juce::String ("C") : (v < 0 ? "L" : "R") + juce::String (juce::roundToInt (std::abs (v) * 100)))
                                                  : juce::String (juce::Decibels::gainToDecibels (v, -60.0), 1) + " dB",
                            k->getBounds().translated (0, 96).withHeight (14), juce::Justification::centred);
            }
        }
    }

    //==========================================================================
    // Mouse: select, drag to move, double-click bypass, right-click menu
    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto s = slotAt (e.getPosition());
        if (s != hoverSlot) { hoverSlot = s; repaint (0, 116, W, 336); }
        if (const int hs = sceneAt (e.getPosition()); hs != hoverScene) { hoverScene = hs; repaint (0, 116, W, 40); }
        const bool ph = Rectangle<int> (456, 24, 368, 48).contains (e.getPosition());
        if (ph != presetHover) { presetHover = ph; repaint (450, 20, 380, 56); }
    }
    void mouseExit (const juce::MouseEvent&) override { hoverSlot = { -1, -1 }; presetHover = false; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (proc.learning.load()) { proc.cancelLearn(); repaint(); return; }
        if (Rectangle<int> (456, 24, 368, 48).contains (e.getPosition())) { openPresets(); return; }
        if (tempoRect().contains (e.getPosition()))
        {
            askText ("Tempo", "BPM", juce::String (proc.getTempo(), 1), [this] (juce::String t) { if (t.getFloatValue() >= 30.0f) proc.setTempo (t.getFloatValue()); repaint(); });
            return;
        }
        if (const int sc = sceneAt (e.getPosition()); sc >= 0)
        {
            if (e.mods.isPopupMenu())
            {
                juce::PopupMenu m; m.addItem (1, "Rename scene..."); m.addItem (2, "Copy current scene here");
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, sc] (int r)
                {
                    if (r == 1) askText ("Rename scene", "Name", proc.chain().sceneName (sc), [this, sc] (juce::String n) { proc.renameScene (sc, n); repaint(); });
                    else if (r == 2) { for (auto& row : proc.chain().grid) for (auto& b : row) if (b) b->storeScene (sc); proc.edited(); }
                });
            }
            else { proc.setScene (sc); rebuild(); }
            return;
        }
        downSlot = slotAt (e.getPosition());
        if (downSlot.first < 0) return;
        if (e.mods.isPopupMenu()) { slotMenu (downSlot.first, downSlot.second); return; }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (downSlot.first < 0 || e.mods.isPopupMenu() || proc.chain().at (downSlot.first, downSlot.second) == nullptr) return;
        if (! dragging && e.getDistanceFromDragStart() > 6) { dragging = true; dragFrom = downSlot; }
        if (dragging) { dragPos = e.getPosition(); hoverSlot = slotAt (dragPos); repaint (0, 112, W, 300); }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (dragging)
        {
            dragging = false;
            const auto to = slotAt (e.getPosition());
            if (to.first >= 0 && to != dragFrom)
            {
                proc.moveBlock (dragFrom.first, dragFrom.second, to.first, to.second);
                selRow = to.first; selCol = to.second;
            }
            rebuild(); return;
        }
        if (e.mods.isPopupMenu() || downSlot.first < 0 || slotAt (e.getPosition()) != downSlot) return;
        if (proc.chain().at (downSlot.first, downSlot.second) == nullptr) openPicker (downSlot.first, downSlot.second);
        else { selRow = downSlot.first; selCol = downSlot.second; rebuild(); }
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const auto s = slotAt (e.getPosition());
        if (s.first >= 0 && proc.chain().at (s.first, s.second) != nullptr) { proc.toggleBlock (s.first, s.second); rebuild(); }
    }

    void slotMenu (int r, int c)
    {
        juce::PopupMenu m;
        auto* b = proc.chain().at (r, c);
        if (b == nullptr) { m.addItem (1, "Add block..."); }
        else
        {
            m.addSectionHeader (b->info.name);
            m.addItem (2, b->enabled.load() ? "Bypass" : "Turn on");
            m.addItem (3, "Change model...");
            m.addItem (4, "Duplicate");
            m.addSeparator();
            m.addItem (6, "Assign a MIDI switch to bypass (press it now)");
            if (b->bypassCC.load() >= 0) m.addItem (7, "Remove MIDI switch (CC " + juce::String (b->bypassCC.load()) + ")");
            m.addSeparator();
            m.addItem (5, "Remove");
        }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, r, c] (int res)
        {
            if (res == 1 || res == 3) openPicker (r, c);
            else if (res == 2) proc.toggleBlock (r, c);
            else if (res == 4)
            {
                if (auto* b = proc.chain().at (r, c))
                    for (int rr = 0; rr < Chain::rows; ++rr) for (int cc = 0; cc < Chain::cols; ++cc)
                        if (proc.chain().at (rr, cc) == nullptr)
                        {
                            const auto v = Chain::blockToVar (b);
                            proc.setBlock (rr, cc, b->info.id);
                            if (auto* nb = proc.chain().at (rr, cc))
                                if (auto* po = v.getProperty ("params", {}).getDynamicObject())
                                    for (int i = 0; i < nb->numParams(); ++i) nb->set (i, (float) po->getProperty (nb->info.params[(size_t) i].id));
                            selRow = rr; selCol = cc; rebuild(); return;
                        }
            }
            else if (res == 5) { proc.setBlock (r, c, {}); if (selRow == r && selCol == c) selRow = -1; }
            else if (res == 6) proc.startLearn (r, c, -1);
            else if (res == 7) proc.clearCC (r, c, -1);
            rebuild();
        });
    }

    //==========================================================================
    // Overlays
    struct Overlay : public juce::Component
    {
        explicit Overlay (Content& o) : owner (o) {}
        void paintDim (Graphics& g) { g.fillAll (Colours::black.withAlpha (0.66f)); }
        void mouseDown (const juce::MouseEvent& e) override { if (! panelRect().contains (e.getPosition())) owner.closeOverlay(); }
        virtual Rectangle<int> panelRect() const = 0;
        void paintPanel (Graphics& g, const juce::String& title)
        {
            const auto p = panelRect().toFloat();
            g.setColour (Colour (0xff0f1118)); g.fillRoundedRectangle (p, 18.0f);
            g.setColour (ui::line); g.drawRoundedRectangle (p, 18.0f, 1.0f);
            g.setColour (Colours::white); g.setFont (ui::display (24.0f));
            g.drawText (title, p.reduced (26.0f, 18.0f).removeFromTop (32.0f), juce::Justification::left);
        }
        Content& owner;
    };

    /** Block picker: categories on the left, model cards on the right. */
    struct Picker final : public Overlay
    {
        Picker (Content& o, int r, int c) : Overlay (o), row (r), col (c)
        {
            if (auto* b = o.proc.chain().at (r, c)) cat = (int) b->info.category;
        }
        Rectangle<int> panelRect() const override { return Rectangle<int> (980, 560).withCentre ({ 640, 392 }); }
        Rectangle<int> catRect (int i) const { auto p = panelRect(); return { p.getX() + 22, p.getY() + 72 + i * 44, 180, 38 }; }
        std::vector<const ModelInfo*> models() const { std::vector<const ModelInfo*> v; for (auto& m : catalog()) if ((int) m.category == cat) v.push_back (&m); return v; }
        Rectangle<int> cardRect (int i) const { auto p = panelRect(); return { p.getX() + 222 + (i % 3) * 248, p.getY() + 72 + (i / 3) * 112, 236, 100 }; }
        void paint (Graphics& g) override
        {
            paintDim (g);
            paintPanel (g, row >= 0 && owner.proc.chain().at (row, col) != nullptr ? "Change Model" : "Add Block");
            for (int i = 0; i < 10; ++i)
            {
                const auto r = catRect (i).toFloat(); const bool on = i == cat; const auto c = categoryColour ((Category) i);
                g.setColour (on ? c.withAlpha (0.22f) : Colour (0x0affffff)); g.fillRoundedRectangle (r, 9.0f);
                if (on) { g.setColour (c); g.fillRoundedRectangle (r.withWidth (4.0f), 2.0f); }
                g.setColour (on ? Colours::white : ui::dim); g.setFont (ui::font (14.0f, on ? "InterSemiBold_ttf" : "InterMedium_ttf"));
                g.drawText (categoryName ((Category) i), r.withTrimmedLeft (16.0f), juce::Justification::centredLeft);
            }
            const auto ms = models();
            for (int i = 0; i < (int) ms.size(); ++i)
            {
                const auto r = cardRect (i).toFloat(); const auto c = ms[(size_t) i]->getColour(); const bool hot = i == hover;
                g.setGradientFill (juce::ColourGradient (c.withMultipliedBrightness (hot ? 0.6f : 0.42f), r.getX(), r.getY(), Colour (0xff101118), r.getRight(), r.getBottom(), false));
                g.fillRoundedRectangle (r, 12.0f);
                g.setColour (hot ? ui::gold : c.withAlpha (0.55f)); g.drawRoundedRectangle (r, 12.0f, hot ? 2.0f : 1.0f);
                g.setColour (Colours::white); g.setFont (ui::font (16.0f, "InterSemiBold_ttf"));
                g.drawText (ms[(size_t) i]->name, r.reduced (14.0f, 12.0f).removeFromTop (20.0f), juce::Justification::left);
                g.setColour (ui::dim); g.setFont (ui::font (12.0f));
                g.drawFittedText (ms[(size_t) i]->blurb, r.reduced (14.0f, 12.0f).withTrimmedTop (26.0f).toNearestInt(), juce::Justification::topLeft, 3);
            }
        }
        void mouseMove (const juce::MouseEvent& e) override
        {
            int h = -1; const auto ms = models();
            for (int i = 0; i < (int) ms.size(); ++i) if (cardRect (i).contains (e.getPosition())) h = i;
            if (h != hover) { hover = h; repaint(); }
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            for (int i = 0; i < 10; ++i) if (catRect (i).contains (e.getPosition())) { cat = i; hover = -1; repaint(); return; }
            const auto ms = models();
            for (int i = 0; i < (int) ms.size(); ++i)
                if (cardRect (i).contains (e.getPosition()))
                {
                    owner.proc.setBlock (row, col, ms[(size_t) i]->id);
                    owner.selRow = row; owner.selCol = col;
                    owner.closeOverlay(); return;
                }
            Overlay::mouseDown (e);
        }
        int row, col, cat = (int) Category::Drive, hover = -1;
    };

    /** Preset grid: banks of eight, like the iPad. */
    struct PresetGrid final : public Overlay
    {
        explicit PresetGrid (Content& o) : Overlay (o)
        {
            const int s = o.proc.presets.slotOf (o.proc.presets.current);
            bank = s >= 0 ? s / 8 : 0;
            for (auto* b : { &prev, &next, &saveAs, &close }) addAndMakeVisible (b);
            prev.setButtonText ("<"); next.setButtonText (">"); saveAs.setButtonText ("SAVE AS..."); close.setButtonText ("DONE");
            saveAs.setToggleState (true, juce::dontSendNotification);
            prev.onClick = [this] { bank = (bank + banks() - 1) % banks(); repaint(); };
            next.onClick = [this] { bank = (bank + 1) % banks(); repaint(); };
            saveAs.onClick = [this] { owner.savePreset (true); };
            close.onClick = [this] { owner.closeOverlay(); };
        }
        int banks() const { int mx = -1; for (int i = 0; i < (int) owner.proc.presets.entries.size(); ++i) mx = juce::jmax (mx, owner.proc.presets.slotOf (i)); return juce::jmax (1, mx / 8 + 2); }
        Rectangle<int> panelRect() const override { return Rectangle<int> (1040, 540).withCentre ({ 640, 384 }); }
        Rectangle<int> tile (int k) const { auto p = panelRect(); return { p.getX() + 26 + (k % 4) * 250, p.getY() + 120 + (k / 4) * 176, 238, 160 }; }
        int entryAt (int slot) const { for (int i = 0; i < (int) owner.proc.presets.entries.size(); ++i) if (owner.proc.presets.slotOf (i) == slot) return i; return -1; }
        void resized() override
        {
            auto p = panelRect();
            prev.setBounds (p.getX() + 26, p.getY() + 70, 40, 36); next.setBounds (p.getX() + 236, p.getY() + 70, 40, 36);
            saveAs.setBounds (p.getRight() - 236, p.getY() + 22, 110, 30); close.setBounds (p.getRight() - 116, p.getY() + 22, 90, 30);
        }
        void paint (Graphics& g) override
        {
            paintDim (g);
            paintPanel (g, "Presets");
            auto& ps = owner.proc.presets;
            const auto p = panelRect();
            g.setColour (Colours::white); g.setFont (ui::display (20.0f));
            g.drawText ("BANK " + juce::String (bank + 1), p.getX() + 70, p.getY() + 70, 162, 36, juce::Justification::centred);
            for (int k = 0; k < 8; ++k)
            {
                const int slot = bank * 8 + k, idx = entryAt (slot);
                const auto r = tile (k).toFloat();
                const auto label = juce::String (bank + 1) + juce::String::charToString ((juce::juce_wchar) ('A' + k));
                if (idx < 0)
                {
                    g.setColour (Colour (0x0cffffff)); g.fillRoundedRectangle (r, 14.0f);
                    g.setColour (Colour (0x22ffffff)); g.drawRoundedRectangle (r, 14.0f, 1.0f);
                    g.setColour (ui::faint); g.setFont (ui::display (18.0f)); g.drawText (label, r.reduced (14.0f, 10.0f).removeFromTop (24.0f), juce::Justification::left);
                    g.setFont (ui::font (11.0f, "InterBold_ttf", 0.14f)); g.drawText ("+ SAVE CURRENT RIG", r, juce::Justification::centred);
                    continue;
                }
                const auto& e = ps.entries[(size_t) idx];
                const auto cs = ps.colours.getWithDefault (e.key(), juce::var()).toString();
                const auto c = cs.isNotEmpty() ? Colour::fromString ("ff" + cs.trimCharactersAtStart ("#")) : ui::gold;
                const bool cur = idx == ps.current;
                g.setGradientFill (juce::ColourGradient (c.withMultipliedBrightness (0.45f), r.getX(), r.getY(), Colour (0xff0e0f15), r.getRight(), r.getBottom(), false));
                g.fillRoundedRectangle (r, 14.0f);
                g.setColour (cur ? c : c.withAlpha (0.4f)); g.drawRoundedRectangle (r, 14.0f, cur ? 2.5f : 1.0f);
                g.setColour (c); g.setFont (ui::display (20.0f)); g.drawText (label, r.reduced (14.0f, 10.0f).removeFromTop (26.0f), juce::Justification::left);
                if (cur) { g.setColour (c); g.fillRoundedRectangle (r.getRight() - 52.0f, r.getY() + 12.0f, 40.0f, 18.0f, 5.0f); g.setColour (Colours::black); g.setFont (ui::font (9.0f, "InterBold_ttf", 0.2f)); g.drawText ("LIVE", (int) r.getRight() - 52, (int) r.getY() + 12, 40, 18, juce::Justification::centred); }
                g.setColour (Colours::white); g.setFont (ui::font (16.0f, "InterSemiBold_ttf"));
                g.drawFittedText (e.name, r.reduced (14.0f, 0.0f).withTrimmedTop (42.0f).withHeight (40.0f).toNearestInt(), juce::Justification::topLeft, 2);
                g.setColour (ui::dim); g.setFont (ui::font (10.0f, "InterBold_ttf", 0.16f));
                g.drawText (e.factory ? "FACTORY" : "USER", r.reduced (14.0f, 0.0f).withTrimmedTop (88.0f).withHeight (14.0f), juce::Justification::left);
                // block colours along the bottom
                float x = r.getX() + 14.0f;
                if (auto* rows = e.chain.getProperty ("rows", {}).getArray())
                    for (auto& rw : *rows) if (auto* sl = rw.getProperty ("slots", {}).getArray())
                        for (auto& b : *sl) if (auto* m = findModel (b.getProperty ("model", "").toString()))
                        {
                            if (x > r.getRight() - 20.0f) break;
                            g.setColour (m->getColour().withAlpha ((bool) b.getProperty ("on", true) ? 1.0f : 0.25f));
                            g.fillRoundedRectangle (x, r.getBottom() - 22.0f, 14.0f, 6.0f, 3.0f); x += 18.0f;
                        }
            }
            g.setColour (ui::faint); g.setFont (ui::font (12.0f));
            g.drawText ("Click to load  -  right-click to rename, colour, move or delete", p.withTop (p.getBottom() - 34), juce::Justification::centred);
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            for (int k = 0; k < 8; ++k)
                if (tile (k).contains (e.getPosition()))
                {
                    const int slot = bank * 8 + k, idx = entryAt (slot);
                    if (idx < 0) { owner.saveToSlot (slot); return; }
                    if (e.mods.isPopupMenu()) { menuFor (idx); return; }
                    owner.proc.loadPreset (idx); owner.selRow = -1; owner.rebuild(); repaint();
                    return;
                }
            Overlay::mouseDown (e);
        }
        void menuFor (int idx)
        {
            auto& ps = owner.proc.presets;
            const auto& e = ps.entries[(size_t) idx];
            juce::PopupMenu m, colours;
            const juce::StringArray sw { "#ff4a3a", "#ff8a2a", "#f2c14e", "#d8b45c", "#3fcf8a", "#4fd1d9", "#3f8cff", "#a76cff", "#ff6fae", "#c9c9d4" };
            const juce::StringArray swn { "Red", "Orange", "Yellow", "Gold", "Green", "Teal", "Blue", "Purple", "Pink", "Silver" };
            for (int i = 0; i < sw.size(); ++i) colours.addItem (100 + i, swn[i]);
            m.addSectionHeader (e.name);
            m.addItem (1, "Load");
            m.addItem (2, ps.favourites.contains (e.key()) ? "Remove from favourites" : "Add to favourites");
            m.addSubMenu ("Colour", colours);
            m.addItem (3, "Move to slot...");
            if (! e.factory) { m.addSeparator(); m.addItem (4, "Overwrite with current rig"); m.addItem (5, "Rename..."); m.addItem (6, "Delete"); }
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, idx, sw] (int r)
            {
                auto& ps = owner.proc.presets;
                if (! juce::isPositiveAndBelow (idx, (int) ps.entries.size())) return;
                const auto key = ps.entries[(size_t) idx].key(); const auto name = ps.entries[(size_t) idx].name;
                if (r == 1) { owner.proc.loadPreset (idx); owner.rebuild(); }
                else if (r == 2) { if (ps.favourites.contains (key)) ps.favourites.removeString (key); else ps.favourites.add (key); ps.saveLayout(); }
                else if (r >= 100) { ps.colours.set (key, sw[r - 100]); ps.saveLayout(); }
                else if (r == 3) owner.askText ("Move to slot", "Slot (e.g. 2C)", "", [this, key] (juce::String s)
                {
                    s = s.trim().toUpperCase(); if (s.length() < 2) return;
                    const int b = s.dropLastCharacters (1).getIntValue() - 1, k = s.getLastCharacter() - 'A';
                    if (b < 0 || k < 0 || k > 7) return;
                    auto& p = owner.proc.presets; const int to = b * 8 + k, from = p.slots.indexOf (key);
                    while (p.slots.size() <= juce::jmax (to, from)) p.slots.add ({});
                    const auto other = p.slots[to]; p.slots.set (to, key); if (from >= 0) p.slots.set (from, other);
                    p.saveLayout(); bank = b; repaint();
                });
                else if (r == 4) owner.proc.savePreset (name);
                else if (r == 5) owner.askText ("Rename preset", "New name", name, [this, idx] (juce::String s) { owner.proc.presets.rename (idx, s); ++owner.proc.changeCount; repaint(); });
                else if (r == 6) { owner.proc.presets.remove (idx); ++owner.proc.changeCount; }
                repaint();
            });
        }
        int bank = 0;
        juce::TextButton prev, next, saveAs, close;
    };

    /** Tuner: needle, note name, cents. */
    struct Tuner final : public Overlay, private juce::Timer
    {
        explicit Tuner (Content& o) : Overlay (o)
        {
            mute.setButtonText ("MUTE OUTPUT"); mute.setToggleState (o.proc.tunerMute.load(), juce::dontSendNotification);
            mute.onClick = [this] { owner.proc.tunerMute.store (mute.getToggleState()); };
            done.setButtonText ("DONE"); done.onClick = [this] { owner.setTuner (false); };
            addAndMakeVisible (mute); addAndMakeVisible (done);
            startTimerHz (30);
        }
        Rectangle<int> panelRect() const override { return Rectangle<int> (560, 320).withCentre ({ 640, 380 }); }
        void resized() override { auto p = panelRect(); mute.setBounds (p.getX() + 26, p.getBottom() - 52, 170, 30); done.setBounds (p.getRight() - 116, p.getBottom() - 52, 90, 30); }
        void timerCallback() override
        {
            freq = owner.proc.tunerEngine.hz.load();
            if (mute.getToggleState() != owner.proc.tunerMute.load()) mute.setToggleState (owner.proc.tunerMute.load(), juce::dontSendNotification);
            repaint();
        }
        void paint (Graphics& g) override
        {
            paintDim (g); paintPanel (g, "Tuner");
            const auto p = panelRect().toFloat();
            static const char* names[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            float cents = 0.0f; juce::String note = "-";
            if (freq > 0.0f)
            {
                const float m = 69.0f + 12.0f * std::log2 (freq / 440.0f);
                const int n = juce::roundToInt (m); cents = (m - (float) n) * 100.0f; note = names[((n % 12) + 12) % 12];
            }
            const bool inTune = freq > 0.0f && std::abs (cents) < 3.0f;
            const auto c = juce::Point<float> (p.getCentreX(), p.getY() + 210.0f);
            for (int i = -50; i <= 50; i += 10)
            {
                const float a = juce::degreesToRadians ((float) i * 1.1f);
                g.setColour (i == 0 ? ui::gold : Colour (0x44ffffff));
                g.drawLine (c.x + std::sin (a) * 140.0f, c.y - std::cos (a) * 140.0f, c.x + std::sin (a) * (i % 50 == 0 ? 120.0f : 130.0f), c.y - std::cos (a) * (i % 50 == 0 ? 120.0f : 130.0f), 2.0f);
            }
            if (freq > 0.0f)
            {
                const float a = juce::degreesToRadians (juce::jlimit (-50.0f, 50.0f, cents) * 1.1f);
                g.setColour (inTune ? ui::live : Colour (0xffff8a2a));
                g.drawLine (c.x, c.y, c.x + std::sin (a) * 136.0f, c.y - std::cos (a) * 136.0f, 3.0f);
            }
            g.setColour (inTune ? ui::live : Colours::white); g.setFont (ui::display (54.0f));
            g.drawText (note, (int) c.x - 80, (int) c.y - 100, 160, 60, juce::Justification::centred);
            g.setColour (ui::dim); g.setFont (ui::font (13.0f));
            g.drawText (freq > 0.0f ? juce::String (freq, 1) + " Hz   " + (cents >= 0 ? "+" : "") + juce::String (juce::roundToInt (cents)) + " cents" : juce::String ("Play a string"),
                        (int) c.x - 150, (int) c.y - 36, 300, 18, juce::Justification::centred);
        }
        float freq = 0.0f;
        juce::ToggleButton mute; juce::TextButton done;
    };

    struct GlobalEq final : public Overlay
    {
        explicit GlobalEq (Content& o) : Overlay (o)
        {
            static const char* ids[5] { "geq_lowcut", "geq_low", "geq_mid", "geq_high", "geq_highcut" };
            for (int i = 0; i < 5; ++i)
            {
                auto* k = knobs.add (new juce::Slider());
                k->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag); k->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
                k->setColour (juce::Slider::rotarySliderFillColourId, ui::gold);
                addAndMakeVisible (k);
                attach.add (new juce::AudioProcessorValueTreeState::SliderAttachment (o.proc.apvts, ids[i], *k));
                k->onValueChange = [this] { repaint(); };
            }
            done.setButtonText ("DONE"); done.onClick = [this] { owner.closeOverlay(); }; addAndMakeVisible (done);
            flat.setButtonText ("RESET"); addAndMakeVisible (flat);
            flat.onClick = [this] { for (auto* id : { "geq_lowcut", "geq_low", "geq_mid", "geq_high", "geq_highcut" }) if (auto* p = owner.proc.apvts.getParameter (id)) p->setValueNotifyingHost (p->getDefaultValue()); };
        }
        Rectangle<int> panelRect() const override { return Rectangle<int> (640, 300).withCentre ({ 640, 400 }); }
        void resized() override
        {
            auto p = panelRect();
            for (int i = 0; i < knobs.size(); ++i) knobs[i]->setBounds (p.getX() + 30 + i * 118, p.getY() + 96, 100, 90);
            done.setBounds (p.getRight() - 116, p.getBottom() - 50, 90, 30); flat.setBounds (p.getX() + 26, p.getBottom() - 50, 90, 30);
        }
        void paint (Graphics& g) override
        {
            paintDim (g); paintPanel (g, "Global EQ");
            const auto p = panelRect();
            g.setColour (ui::dim); g.setFont (ui::font (12.0f));
            g.drawText ("Shapes the final output of every preset - use it to fit the room or the PA.", p.getX() + 26, p.getY() + 54, 580, 18, juce::Justification::left);
            static const char* names[5] { "LOW CUT", "LOW", "MID", "HIGH", "HIGH CUT" };
            for (int i = 0; i < knobs.size(); ++i)
            {
                const auto b = knobs[i]->getBounds();
                g.setColour (ui::text); g.setFont (ui::font (11.0f, "InterSemiBold_ttf", 0.06f));
                g.drawText (names[i], b.translated (0, 92).withHeight (14), juce::Justification::centred);
                g.setColour (ui::gold); g.setFont (ui::font (11.0f));
                const double v = knobs[i]->getValue();
                g.drawText (i == 0 || i == 4 ? juce::String (juce::roundToInt (v)) + " Hz" : (v > 0 ? "+" : "") + juce::String (v, 1) + " dB", b.translated (0, 106).withHeight (14), juce::Justification::centred);
            }
        }
        juce::OwnedArray<juce::Slider> knobs; juce::OwnedArray<juce::AudioProcessorValueTreeState::SliderAttachment> attach; juce::TextButton done, flat;
    };
    void openGlobalEq() { closeOverlay(); overlay = std::make_unique<GlobalEq> (*this); addAndMakeVisible (*overlay); overlay->setBounds (getLocalBounds()); }

    void openPicker (int r, int c) { closeOverlay(); overlay = std::make_unique<Picker> (*this, r, c); addAndMakeVisible (*overlay); overlay->setBounds (getLocalBounds()); }
    void openPresets() { closeOverlay(); proc.presets.refresh(); overlay = std::make_unique<PresetGrid> (*this); addAndMakeVisible (*overlay); overlay->setBounds (getLocalBounds()); }
    void setTuner (bool on)
    {
        tunerOn = on; proc.tunerActive.store (on); tunerBtn.setToggleState (on, juce::dontSendNotification);
        if (on) { closeOverlay(); tunerOn = true; proc.tunerActive.store (true); overlay = std::make_unique<Tuner> (*this); addAndMakeVisible (*overlay); overlay->setBounds (getLocalBounds()); }
        else if (dynamic_cast<Tuner*> (overlay.get()) != nullptr) closeOverlay();
    }
    void closeOverlay()
    {
        if (dynamic_cast<Tuner*> (overlay.get()) != nullptr) { tunerOn = false; proc.tunerActive.store (false); tunerBtn.setToggleState (false, juce::dontSendNotification); }
        if (overlay != nullptr) { auto* o = overlay.release(); juce::MessageManager::callAsync ([o] { delete o; }); o->setVisible (false); }
        rebuild();
    }

    //==========================================================================
    void askText (const juce::String& title, const juce::String& label, const juce::String& def, std::function<void (juce::String)> done)
    {
        auto* w = new juce::AlertWindow (title, {}, juce::MessageBoxIconType::NoIcon, this);
        w->addTextEditor ("t", def, label);
        w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([w, done] (int r) { if (r == 1) done (w->getTextEditorContents ("t")); }), true);
    }
    void savePreset (bool asNew)
    {
        auto& ps = proc.presets;
        const bool canOverwrite = juce::isPositiveAndBelow (ps.current, (int) ps.entries.size()) && ! ps.entries[(size_t) ps.current].factory;
        if (! asNew && canOverwrite) { proc.savePreset (ps.entries[(size_t) ps.current].name); rebuild(); return; }
        askText ("Save preset", "Name", proc.presetName(), [this] (juce::String n) { if (n.trim().isNotEmpty()) { proc.savePreset (n); rebuild(); if (overlay) overlay->repaint(); } });
    }
    void saveToSlot (int slot)
    {
        askText ("Save current rig", "Name", proc.presetName(), [this, slot] (juce::String n)
        {
            const int i = proc.savePreset (n); if (i < 0) return;
            auto& ps = proc.presets; const auto key = ps.entries[(size_t) i].key();
            const int from = ps.slots.indexOf (key);
            while (ps.slots.size() <= slot) ps.slots.add ({});
            const auto other = ps.slots[slot]; ps.slots.set (slot, key); if (from >= 0 && from != slot) ps.slots.set (from, other);
            ps.saveLayout(); rebuild(); if (overlay) overlay->repaint();
        });
    }
    void stepPreset (int d)
    {
        auto& ps = proc.presets;
        if (ps.entries.empty()) return;
        // follow slot order
        std::vector<std::pair<int, int>> order;
        for (int i = 0; i < (int) ps.entries.size(); ++i) order.push_back ({ ps.slotOf (i), i });
        std::sort (order.begin(), order.end());
        int pos = 0;
        for (int k = 0; k < (int) order.size(); ++k) if (order[(size_t) k].second == ps.current) pos = k;
        pos = (pos + d + (int) order.size()) % (int) order.size();
        proc.loadPreset (order[(size_t) pos].second); selRow = -1; rebuild();
    }
    void nudgeTranspose (int d)
    {
        auto* p = proc.apvts.getParameter ("transpose");
        const float v = juce::jlimit (-12.0f, 12.0f, std::round (p->convertFrom0to1 (p->getValue())) + (float) d);
        p->setValueNotifyingHost (p->convertTo0to1 (v)); repaint (740, 78, 130, 28);
    }
    void showMenu()
    {
        juce::PopupMenu m;
        m.addItem (1, "Presets...");
        m.addItem (2, "iPad remote...");
        m.addItem (3, "Open song editor in browser");
        if (audioStatus().standalone) m.addItem (9, "Audio and MIDI settings...");
        {
            juce::PopupMenu in; const int cur = juce::roundToInt (proc.apvts.getRawParameterValue ("in_chan")->load());
            in.addItem (20 + 3, "Auto (whichever input you plug into)", true, cur == 3);
            in.addItem (20 + 0, "Input 1", true, cur == 0); in.addItem (20 + 1, "Input 2", true, cur == 1); in.addItem (20 + 2, "Both", true, cur == 2);
            m.addSubMenu ("Guitar input", in);
        }
        m.addItem (6, "Global EQ...");
        m.addItem (7, "MIDI controls...");
        m.addItem (8, "Credits...");
        m.addSeparator();
        m.addItem (4, update.valid() ? "Update to " + update.version + " now" : juce::String ("Check for updates and install"));
        m.addItem (5, "Version " + juce::String (JucePlugin_VersionString), false, false);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menuBtn), [this] (int r)
        {
            if (r == 1) openPresets();
            else if (r == 2)
            {
                const int prt = proc.getRemotePort();
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "iPad remote",
                    prt > 0 ? "On the iPad (same Wi-Fi), open Safari at:\n\n" + RemoteServer::addresses (prt).joinIntoString ("\n") + "\n\nThen Share > Add to Home Screen."
                            : juce::String ("The remote couldn't start: ports 8320-8329 are all in use."));
            }
            else if (r == 3) { if (const int prt = proc.getRemotePort(); prt > 0) juce::URL ("http://localhost:" + juce::String (prt)).launchInDefaultBrowser(); }
            else if (r == 6) openGlobalEq();
            else if (r == 9) openAudioSettings();
            else if (r >= 20 && r <= 23) { if (auto* prm = proc.apvts.getParameter ("in_chan")) prm->setValueNotifyingHost (prm->convertTo0to1 ((float) (r - 20))); }
            else if (r == 8)
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Credits",
                    "Apollo Nexus - Apollo Development LLC\n\n"
                    "NAM capture playback uses NeuralAmpModelerCore, Copyright (c) 2023 Steven Atkinson, under the MIT License: "
                    "Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files, to deal in the Software "
                    "without restriction... THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND. Full text: github.com/sdatkinson/NeuralAmpModelerCore\n\n"
                    "Also uses Eigen (MPL 2.0, eigen.tuxfamily.org), nlohmann/json (MIT) and JUCE.");
            else if (r == 7)
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "MIDI controls",
                    "Any MIDI foot controller or expression pedal works.\n\n"
                    "Right-click a block > Assign a MIDI switch: that switch turns the block on and off.\n"
                    "Right-click any knob > Assign a MIDI controller: an expression pedal sweeps it (wah, volume, delay mix...).\n\n"
                    "Built in:\n"
                    "Program Change 0-127: preset in that slot (or song section when a song is loaded)\n"
                    "CC 69, value 0-7: scene A-H\n"
                    "CC 64: tap tempo\n"
                    "CC 68: tuner on / off\n"
                    "CC 16: load song number\n"
                    "MIDI clock: tempo for synced delays, and song position");
            else if (r == 4)
            {
                if (update.valid()) { installing = true; updateBtn.setButtonText ("INSTALLING..."); updater.install (update); }
                else { checkingByHand = true; updater.checkNow(); }
            }
        });
    }

    void timerCallback() override
    {
        meterIn = std::max (proc.meterIn.load(), meterIn * 0.85f);
        meterOut = std::max (proc.meterOut.load(), meterOut * 0.85f);
        repaint (296, 20, 14, 72); repaint (970, 20, 14, 72);
        if (const int c = proc.changeCount.load(); c != seenChange) { seenChange = c; rebuild(); }
        else for (auto* pc : controls) pc->refresh();
        if (const bool want = proc.tunerActive.load(); want != tunerOn) setTuner (want);
        if (const int pr = proc.paramRev.load(); pr != seenParamRev) { seenParamRev = pr; for (auto* pc : controls) pc->repaint(); }
        if (tick % 15 == 0) refreshAudioStatus();
        if (++tick % 10 == 0) { repaint (0, 0, W, 112); repaint (0, 116, W, 336); saveBtn.setToggleState (proc.modified, juce::dontSendNotification); }
    }

    NexusProcessor& proc;
    ui::Look look;
    juce::TextButton prevBtn, nextBtn, saveBtn, seriesBtn, parallelBtn, dualBtn, tunerBtn, menuBtn, updateBtn, tDown, tUp, removeBtn, bypassBtn, replaceBtn, tapBtn, irBtn, audioBtn;
    std::unique_ptr<juce::FileChooser> chooser;
    int hoverScene = -1, seenParamRev = 0;
    juce::Slider inKnob, outKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> inAttach, outAttach;
    juce::OwnedArray<ParamControl> controls;
    juce::OwnedArray<juce::Slider> rowKnobs;
    std::unique_ptr<Overlay> overlay;
    int selRow = -1, selCol = -1, seenChange = -1, tick = 0;
    std::pair<int, int> hoverSlot { -1, -1 }, downSlot { -1, -1 }, dragFrom { -1, -1 };
    juce::Point<int> dragPos; bool dragging = false, presetHover = false, tunerOn = false;
    float meterIn = 0.0f, meterOut = 0.0f;
    apollo::Updater updater { JucePlugin_VersionString }; apollo::Updater::Info update; bool installing = false, checkingByHand = false;
};

//==============================================================================
NexusEditor::NexusEditor (NexusProcessor& p) : juce::AudioProcessorEditor (p), proc (p)
{
    content = std::make_unique<Content> (p);
    addAndMakeVisible (*content);
    content->setBounds (0, 0, Content::W, Content::H);
    constrainer.setFixedAspectRatio ((double) Content::W / Content::H);
    constrainer.setSizeLimits (Content::W / 2, Content::H / 2, Content::W * 2, Content::H * 2);
    setConstrainer (&constrainer);
    setResizable (true, true);
    setSize (Content::W, Content::H);
}

NexusEditor::~NexusEditor() = default;
void NexusEditor::paint (juce::Graphics& g) { g.fillAll (ui::bg); }
void NexusEditor::resized()
{
    const float s = (float) getWidth() / (float) Content::W;
    content->setTransform (juce::AffineTransform::scale (s));
}
void NexusEditor::select (int row, int col) { content->selRow = row; content->selCol = col; content->rebuild(); }
void NexusEditor::showPicker (int row, int col) { content->openPicker (row, col); }
void NexusEditor::showPresets (bool on) { if (on) content->openPresets(); else content->closeOverlay(); }
void NexusEditor::showTuner (bool on) { content->setTuner (on); }
} // namespace nexus
