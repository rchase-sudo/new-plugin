#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "NexusProcessor.h"
#include "../Updater.h"

namespace nexus
{
class NexusEditor final : public juce::AudioProcessorEditor
{
public:
    explicit NexusEditor (NexusProcessor&);
    ~NexusEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    /** Test hooks. */
    void select (int row, int col);
    void showPicker (int row, int col);
    void showPresets (bool on);
    void showTuner (bool on);

    struct Content;
private:
    NexusProcessor& proc;
    std::unique_ptr<Content> content;
    juce::ComponentBoundsConstrainer constrainer;
};
} // namespace nexus
