#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"

namespace ui
{
const juce::Colour bg       { 0xff0b0c0f };
const juce::Colour bar      { 0xff14161b };
const juce::Colour panel    { 0xff1a1d23 };
const juce::Colour panelHi  { 0xff262a33 };
const juce::Colour text     { 0xffeceef2 };
const juce::Colour textDim  { 0xff7d8490 };
const juce::Colour accent   { 0xffe8b04a };     // Apollo gold

inline juce::Font font (float size, bool bold = false, float kerning = 0.0f)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)).withExtraKerningFactor (kerning);
}

/** Procedural textures (noise grain, brushed metal), generated once. */
struct Textures
{
    Textures();
    juce::Image grain, brushed;
};

class Look final : public juce::LookAndFeel_V4
{
public:
    Look();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float startAngle, float endAngle, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (11.5f, true, 0.06f); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (13.5f); }
    juce::Font getPopupMenuFont() override { return font (14.0f); }
};

/** Rotary knob. Shows its caption, and swaps to the live value while hovered or dragged.
    style: "pedal", "bar", "amp0", "amp1", "amp2". */
class Knob final : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& paramID, const juce::String& caption, const juce::String& style = "pedal");
    void attach (juce::AudioProcessorValueTreeState&, const juce::String& paramID);
    void setStyle (const juce::String& style, juce::Colour captionColour);
    void resized() override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; refresh(); }
    void mouseExit (const juce::MouseEvent&) override  { hover = false; refresh(); }
    juce::Slider slider;
    juce::Label label;
private:
    void refresh();
    juce::String caption; bool hover = false;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};
} // namespace ui

class ApolloAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ApolloAudioProcessorEditor (ApolloAudioProcessor&);
    ~ApolloAudioProcessorEditor() override;
    void paint (juce::Graphics&) override {}
    void resized() override;
    void showPage (int index);

    static constexpr int baseW = 1040, baseH = 660;

private:
    class Content;
    void timerCallback() override;

    ApolloAudioProcessor& proc;
    ui::Look look;
    std::unique_ptr<Content> content;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ApolloAudioProcessorEditor)
};
