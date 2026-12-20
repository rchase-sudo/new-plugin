#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"

namespace ui
{
const juce::Colour bg       { 0xff0a0b0e };
const juce::Colour surface  { 0xff15171c };
const juce::Colour text     { 0xffeef0f3 };
const juce::Colour textDim  { 0xff8a909b };
const juce::Colour textFaint{ 0xff5a606a };
const juce::Colour accent   { 0xffe8b04a };     // Apollo gold

enum class W { Light, Regular, Medium, SemiBold, Bold };
juce::Font font (float height, W weight = W::Regular, float kerning = 0.0f);
/** Roman display capitals (Cinzel). */
juce::Font display (float height, bool bold = false, float kerning = 0.0f);

class Look final : public juce::LookAndFeel_V4
{
public:
    Look();
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float startAngle, float endAngle, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void drawCallOutBoxBackground (juce::CallOutBox&, juce::Graphics&, const juce::Path&, juce::Image&) override;
    void drawBubble (juce::Graphics&, juce::BubbleComponent&, const juce::Point<float>& tip, const juce::Rectangle<float>& body) override;
    juce::Font getSliderPopupFont (juce::Slider&) override { return font (12.0f, W::SemiBold); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (13.0f, W::Medium); }
    juce::Font getPopupMenuFont() override { return font (14.0f, W::Regular); }
    juce::Font getLabelFont (juce::Label& l) override { return l.getFont(); }
    int getCallOutBoxBorderSize (const juce::CallOutBox&) override { return 18; }
};

/** Rotary knob. Shows its caption, and the live value while hovered or dragged.
    style: "pedal", "ring", "amp0", "amp1", "amp2". An empty caption hides the label. */
class Knob final : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& paramID, const juce::String& caption, const juce::String& style = "pedal");
    void attach (juce::AudioProcessorValueTreeState&, const juce::String& paramID);
    void setStyle (const juce::String& style, juce::Colour ink);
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
    void showPage (int index);          // no animation; used by tests
    void showTuner (bool on);
    void showPresets (bool on);

    static constexpr int baseW = 1280, baseH = 720;

private:
    class Content;
    void timerCallback() override;

    ApolloAudioProcessor& proc;
    ui::Look look;
    std::unique_ptr<Content> content;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ApolloAudioProcessorEditor)
};
