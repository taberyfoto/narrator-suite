#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace ns
{
struct FactoryPreset
{
    juce::String name;
    std::vector<std::pair<juce::String, float>> values;   // parameter id -> real (unnormalised) value
};

/** Built-in starting points.  Every preset starts from the default state. */
const std::vector<FactoryPreset>& factoryPresets();

/** Resets every parameter to default, then applies the preset values. */
void applyFactoryPreset (juce::AudioProcessorValueTreeState& apvts, const FactoryPreset& p);

/** Folder for user presets: Documents/Narrator Suite/Presets */
juce::File userPresetFolder();
} // namespace ns
