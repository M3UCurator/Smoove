#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

//==============================================================================
/** Factory patches plus XML user presets stored in the user application data folder. */
class PresetManager
{
public:
    /** Presets (and host sessions) record this so future fields stay readable. */
    static constexpr int presetFormatVersion = 2;

    explicit PresetManager (juce::AudioProcessorValueTreeState& stateToUse);

    int getNumPresets() const;
    juce::StringArray getPresetNames() const;
    juce::String getPresetName (int index) const;

    void loadPreset (int index);
    void nextPreset();
    void previousPreset();

    /** Restores the preset identity (not the parameters, which the caller has
        already applied) from a host/session state tree. */
    void restoreFromState (const juce::ValueTree& tree);

    int getCurrentPresetIndex() const noexcept  { return currentIndex; }
    juce::String getCurrentPresetName() const   { return currentName.isNotEmpty() ? currentName
                                                                                  : getPresetName (currentIndex); }
    bool isCurrentPresetUser() const noexcept   { return currentIsUser; }

    bool saveUserPreset (const juce::String& name);
    bool deleteCurrentUserPreset();

    void rescanUserPresets();

    static juce::File getPresetDirectory();

private:
    void applyFactoryPreset (int index);
    void resetToDefaults();
    void setParameterValue (const juce::String& paramId, float value);
    int  findPresetIndexByName (const juce::String& name) const;

    juce::AudioProcessorValueTreeState& apvts;

    juce::StringArray userNames;
    juce::Array<juce::File> userFiles;
    int  factoryCount = 0;
    int  currentIndex = 0;
    bool currentIsUser = false;

    // Authoritative display name: may be a session's saved name that no longer
    // matches a factory/user preset (a custom, unsaved patch).
    juce::String currentName;
};
