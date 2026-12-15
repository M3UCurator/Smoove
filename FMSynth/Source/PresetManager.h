#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "SynthPresets.h"

#include <functional>

//==============================================================================
/** Factory patches (a 64-slot, category-prefixed bank) plus XML user presets
    stored in the user application data folder. */
class PresetManager
{
public:
    /** Presets (and host sessions) record this so future fields stay readable. */
    static constexpr int presetFormatVersion = 3;

    /** `presetDirectory` defaults to the user application-data folder; tests
        pass a temporary directory so they never touch real user presets. */
    explicit PresetManager (juce::AudioProcessorValueTreeState& stateToUse,
                            juce::File presetDirectory = {});

    int getNumPresets() const;
    juce::StringArray getPresetNames() const;
    juce::String getPresetName (int index) const;

    void loadPreset (int index);

    /** Sets every parameter to a random value inside its range. Keeps the
        global A4 tuning. */
    void randomize();

    /** Resets every parameter to its default value (the Init template). */
    void initialize();

    /** Returns up to `count` preset indices whose parameter values are closest
        to the current patch, measured as Euclidean distance in a normalised
        parameter space. The current preset is excluded. */
    juce::Array<int> findSimilarPatches (int count) const;

    /** Restores the preset identity (not the parameters, which the caller has
        already applied) from a host/session state tree. */
    void restoreFromState (const juce::ValueTree& tree);

    /** When enabled, presets are presented grouped by their standard category
        prefix (BAS, KEY, BEL, ...) instead of bank order. */
    void setGroupByCategory (bool shouldGroup) noexcept  { groupByCategory = shouldGroup; }

    /** Called after preset recall replaces or changes the state tree, so the
        processor can reload state that lives outside the parameters (wavetable). */
    std::function<void()> onStateReplaced;

    /** Preset indices in the order they should be shown in the browser. */
    juce::Array<int> getDisplayOrder() const;

    /** MIDI program numbers are 0-based and map straight to the preset bank:
        factory presets first, then the user presets. */
    int presetIndexForProgramChange (int programNumber) const noexcept
    {
        return juce::isPositiveAndBelow (programNumber, getNumPresets()) ? programNumber : -1;
    }

    int getCurrentPresetIndex() const noexcept  { return currentIndex; }
    juce::String getCurrentPresetName() const   { return currentName.isNotEmpty() ? currentName
                                                                                  : getPresetName (currentIndex); }
    bool isCurrentPresetUser() const noexcept   { return currentIsUser; }

    bool saveUserPreset (const juce::String& name);
    bool deleteCurrentUserPreset();

    /** Writes every factory preset and every user preset to `folder` as XML
        files, so a user can keep a local copy of the full preset bank.
        Returns false and sets `error` when the folder cannot be created or a
        file cannot be written. */
    bool saveAllPresets (const juce::File& folder, juce::String& error);

    /** Imports preset XML files from a local folder (or one XML file) into
        the user preset folder. Returns the number of imported presets.
        `error` is set when nothing can be imported. */
    int importPresets (const juce::File& source, juce::String& error);

    void rescanUserPresets();

    static juce::File getPresetDirectory();

private:
    void applyFactoryPreset (int index);
    void resetToDefaults();
    void setParameterValue (const juce::String& paramId, float value);
    int  findPresetIndexByName (const juce::String& name) const;

    juce::AudioProcessorValueTreeState& apvts;
    juce::File presetDir;

    juce::StringArray userNames;
    juce::Array<juce::File> userFiles;
    int  factoryCount = 0;
    int  currentIndex = 0;
    bool currentIsUser = false;
    bool groupByCategory = false;

    // Authoritative display name: may be a session's saved name that no longer
    // matches a factory/user preset (a custom, unsaved patch).
    juce::String currentName;
};
