#include "PresetManager.h"

namespace
{
    struct PresetEntry
    {
        const char* id;
        float value;
    };

    struct FactoryPatch
    {
        juce::String name;
        std::vector<PresetEntry> values;
    };

    const std::vector<FactoryPatch>& factoryPatches()
    {
        static const std::vector<FactoryPatch> patches
        {
            { "Init Sine", {
                { "osc1_wave", 0 }, { "osc1_ratio", 1.0f }, { "osc1_fine", 0.0f }, { "osc1_level", 1.0f },
                { "osc2_wave", 0 }, { "osc2_ratio", 2.0f }, { "osc2_fine", 0.0f }, { "osc2_level", 0.0f },
                { "osc3_wave", 0 }, { "osc3_ratio", 3.0f }, { "osc3_fine", 0.0f }, { "osc3_level", 0.0f },
                { "fm_2to1", 0.0f }, { "fm_3to2", 0.0f }, { "fm_3to1", 0.0f }, { "fm_env_depth", 0.0f },
                { "unison_voices", 1 }, { "unison_detune", 12.0f }, { "unison_spread", 0.5f },
                { "filter_type", 0 }, { "filter_cutoff", 8000.0f }, { "filter_res", 0.15f }, { "filter_env_amt", 0.0f },
                { "lfo_wave", 0 }, { "lfo_sync", 0 }, { "lfo_retrig", 1 }, { "lfo_rate", 5.0f }, { "lfo_div", 2 },
                { "lfo_filter_amt", 0.0f }, { "lfo_pitch_amt", 0.0f }, { "lfo_fm_amt", 0.0f },
                { "amp_attack", 0.005f }, { "amp_decay", 0.4f }, { "amp_sustain", 0.8f }, { "amp_release", 0.3f },
                { "mod_attack", 0.001f }, { "mod_decay", 0.25f }, { "mod_sustain", 0.0f }, { "mod_release", 0.3f },
                { "vel_sens", 40.0f }, { "voice_mode", 0 }, { "glide_time", 80.0f }, { "glide_legato", 1 },
                { "chorusVoices", 0 }, { "chorusRate", 0.0f }, { "chorusDepth", 0.0f }, { "chorusMix", 0.0f }, { "chorusFeedback", 0.0f },
                { "delaySync", 0 }, { "delayTime", 0.350f }, { "delayDiv", 2 }, { "delayFeedback", 0.0f },
                { "delayDamping", 0.4f }, { "delayMix", 0.0f }, { "delayBypass", 1 },
                { "satType", 0 }, { "satDrive", 0.0f }, { "satMix", 1.0f },
                { "eqBypass", 1 }, { "eqMix", 1.0f },
                { "masterClip", 0 }, { "masterGain", -3.0f }
            } },

            { "FM E-Piano", {
                { "osc1_wave", 0 }, { "osc1_ratio", 1.0f }, { "osc1_level", 1.0f },
                { "osc2_wave", 0 }, { "osc2_ratio", 1.0f }, { "osc2_level", 0.05f },
                { "osc3_wave", 0 }, { "osc3_ratio", 3.0f }, { "osc3_level", 0.0f },
                { "fm_2to1", 0.28f }, { "fm_3to2", 0.1f }, { "fm_3to1", 0.0f }, { "fm_env_depth", 0.65f },
                { "unison_voices", 2 }, { "unison_detune", 6.0f }, { "unison_spread", 0.4f },
                { "filter_type", 0 }, { "filter_cutoff", 12000.0f }, { "filter_res", 0.1f }, { "filter_env_amt", 0.1f },
                { "amp_attack", 0.002f }, { "amp_decay", 1.2f }, { "amp_sustain", 0.45f }, { "amp_release", 0.4f },
                { "mod_attack", 0.001f }, { "mod_decay", 0.7f }, { "mod_sustain", 0.08f }, { "mod_release", 0.5f },
                { "vel_sens", 55.0f },
                { "chorusMix", 0.12f }, { "delayMix", 0.1f }, { "delayTime", 0.250f },
                { "masterGain", -4.0f }
            } },

            { "Glass Bells", {
                { "osc1_wave", 0 }, { "osc1_ratio", 1.0f }, { "osc1_level", 1.0f },
                { "osc2_wave", 0 }, { "osc2_ratio", 3.5f }, { "osc2_level", 0.2f },
                { "osc3_wave", 0 }, { "osc3_ratio", 7.01f }, { "osc3_level", 0.1f },
                { "fm_2to1", 0.4f }, { "fm_3to2", 0.3f }, { "fm_3to1", 0.15f }, { "fm_env_depth", 0.8f },
                { "filter_type", 0 }, { "filter_cutoff", 9000.0f }, { "filter_res", 0.1f },
                { "amp_attack", 0.002f }, { "amp_decay", 2.5f }, { "amp_sustain", 0.0f }, { "amp_release", 1.2f },
                { "mod_attack", 0.001f }, { "mod_decay", 1.5f }, { "mod_sustain", 0.0f }, { "mod_release", 0.8f },
                { "vel_sens", 65.0f },
                { "delaySync", 1 }, { "delayDiv", 4 }, { "delayFeedback", 0.4f }, { "delayMix", 0.3f },
                { "chorusMix", 0.2f }, { "masterGain", -6.0f }
            } },

            { "Warm Analog Pad", {
                { "osc1_wave", 2 }, { "osc1_ratio", 1.0f }, { "osc1_fine", -4.0f }, { "osc1_level", 0.7f },
                { "osc2_wave", 2 }, { "osc2_ratio", 1.003f }, { "osc2_fine", 5.0f }, { "osc2_level", 0.5f },
                { "osc3_wave", 1 }, { "osc3_ratio", 0.5f }, { "osc3_level", 0.3f },
                { "fm_2to1", 0.0f }, { "fm_3to2", 0.0f }, { "fm_3to1", 0.0f }, { "fm_env_depth", 0.0f },
                { "unison_voices", 4 }, { "unison_detune", 14.0f }, { "unison_spread", 0.7f },
                { "filter_type", 1 }, { "filter_cutoff", 1800.0f }, { "filter_res", 0.2f }, { "filter_env_amt", 0.25f },
                { "lfo_sync", 1 }, { "lfo_div", 2 }, { "lfo_filter_amt", 0.3f }, { "lfo_wave", 0 },
                { "amp_attack", 0.8f }, { "amp_decay", 1.5f }, { "amp_sustain", 0.8f }, { "amp_release", 1.6f },
                { "mod_attack", 0.6f }, { "mod_decay", 1.2f }, { "mod_sustain", 0.4f }, { "mod_release", 1.4f },
                { "vel_sens", 20.0f },
                { "chorusMix", 0.35f }, { "chorusRate", 0.35f },
                { "delayMix", 0.15f }, { "delayFeedback", 0.3f }, { "delayDamping", 0.6f },
                { "masterGain", -7.0f }
            } },

            { "Poly Brass Stab", {
                { "osc1_wave", 2 }, { "osc1_ratio", 1.0f }, { "osc1_level", 0.8f },
                { "osc2_wave", 2 }, { "osc2_ratio", 1.006f }, { "osc2_level", 0.6f },
                { "osc3_wave", 2 }, { "osc3_ratio", 0.998f }, { "osc3_level", 0.4f },
                { "unison_voices", 3 }, { "unison_detune", 9.0f }, { "unison_spread", 0.55f },
                { "filter_type", 0 }, { "filter_cutoff", 900.0f }, { "filter_res", 0.3f }, { "filter_env_amt", 0.5f },
                { "amp_attack", 0.01f }, { "amp_decay", 0.35f }, { "amp_sustain", 0.15f }, { "amp_release", 0.25f },
                { "mod_attack", 0.005f }, { "mod_decay", 0.3f }, { "mod_sustain", 0.2f }, { "mod_release", 0.3f },
                { "vel_sens", 60.0f },
                { "satDrive", 0.2f }, { "masterGain", -6.0f }
            } },

            { "Mono Lead", {
                { "osc1_wave", 2 }, { "osc1_ratio", 1.0f }, { "osc1_level", 0.9f },
                { "osc2_wave", 3 }, { "osc2_ratio", 1.005f }, { "osc2_level", 0.4f },
                { "osc3_wave", 0 }, { "osc3_ratio", 2.0f }, { "osc3_level", 0.0f },
                { "unison_voices", 3 }, { "unison_detune", 8.0f }, { "unison_spread", 0.3f },
                { "filter_type", 0 }, { "filter_cutoff", 2400.0f }, { "filter_res", 0.35f }, { "filter_env_amt", 0.3f },
                { "lfo_pitch_amt", 0.05f }, { "lfo_rate", 5.5f },
                { "amp_attack", 0.004f }, { "amp_decay", 0.5f }, { "amp_sustain", 0.7f }, { "amp_release", 0.2f },
                { "vel_sens", 35.0f },
                { "voice_mode", 1 }, { "glide_time", 60.0f }, { "glide_legato", 1 },
                { "delaySync", 1 }, { "delayDiv", 4 }, { "delayFeedback", 0.35f }, { "delayMix", 0.25f },
                { "satDrive", 0.15f }, { "masterGain", -5.0f }
            } },

            { "Detuned Supersaw", {
                { "osc1_wave", 2 }, { "osc1_ratio", 1.0f }, { "osc1_level", 0.7f },
                { "osc2_wave", 2 }, { "osc2_ratio", 1.008f }, { "osc2_level", 0.6f },
                { "osc3_wave", 2 }, { "osc3_ratio", 0.996f }, { "osc3_level", 0.5f },
                { "unison_voices", 7 }, { "unison_detune", 22.0f }, { "unison_spread", 0.9f },
                { "filter_type", 1 }, { "filter_cutoff", 9000.0f }, { "filter_res", 0.1f },
                { "amp_attack", 0.05f }, { "amp_decay", 1.0f }, { "amp_sustain", 0.9f }, { "amp_release", 0.6f },
                { "chorusMix", 0.4f }, { "chorusRate", 0.5f }, { "chorusDepth", 0.5f },
                { "masterGain", -9.0f }
            } },

            { "Rubber Bass", {
                { "osc1_wave", 0 }, { "osc1_ratio", 0.5f }, { "osc1_level", 1.0f },
                { "osc2_wave", 3 }, { "osc2_ratio", 0.5f }, { "osc2_level", 0.4f },
                { "osc3_wave", 0 }, { "osc3_ratio", 1.0f }, { "osc3_level", 0.0f },
                { "fm_2to1", 0.2f }, { "fm_env_depth", 0.3f },
                { "filter_type", 1 }, { "filter_cutoff", 260.0f }, { "filter_res", 0.4f }, { "filter_env_amt", 0.45f },
                { "amp_attack", 0.001f }, { "amp_decay", 0.25f }, { "amp_sustain", 0.4f }, { "amp_release", 0.12f },
                { "mod_attack", 0.001f }, { "mod_decay", 0.3f }, { "mod_sustain", 0.1f }, { "mod_release", 0.2f },
                { "vel_sens", 45.0f },
                { "voice_mode", 1 }, { "glide_time", 40.0f },
                { "satDrive", 0.25f }, { "masterGain", -4.0f }
            } }
        };

        return patches;
    }
}

//==============================================================================
PresetManager::PresetManager (juce::AudioProcessorValueTreeState& stateToUse)
    : apvts (stateToUse)
{
    factoryCount = (int) factoryPatches().size();
    rescanUserPresets();
    loadPreset (0);
}

juce::File PresetManager::getPresetDirectory()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Smoove")
               .getChildFile ("Presets");
}

void PresetManager::rescanUserPresets()
{
    userFiles.clear();
    userNames.clear();

    auto dir = getPresetDirectory();
    if (! dir.isDirectory())
        return;

    auto files = dir.findChildFiles (juce::File::findFiles, false, "*.xml");
    files.sort();

    for (auto& f : files)
    {
        userFiles.add (f);
        userNames.add (f.getFileNameWithoutExtension());
    }
}

int PresetManager::getNumPresets() const
{
    return factoryCount + userNames.size();
}

juce::StringArray PresetManager::getPresetNames() const
{
    juce::StringArray names;

    for (auto& patch : factoryPatches())
        names.add (patch.name);

    names.addArray (userNames);
    return names;
}

juce::String PresetManager::getPresetName (int index) const
{
    if (index < factoryCount)
        return juce::isPositiveAndBelow (index, factoryCount) ? factoryPatches()[(size_t) index].name
                                                               : juce::String();

    const int userIndex = index - factoryCount;
    return juce::isPositiveAndBelow (userIndex, userNames.size()) ? userNames[userIndex] : juce::String();
}

void PresetManager::resetToDefaults()
{
    for (auto* p : apvts.processor.getParameters())
        p->setValueNotifyingHost (p->getDefaultValue());
}

void PresetManager::setParameterValue (const juce::String& paramId, float value)
{
    if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (paramId)))
    {
        const auto& range = p->getNormalisableRange();
        p->setValueNotifyingHost (range.convertTo0to1 (range.snapToLegalValue (value)));
    }
}

void PresetManager::applyFactoryPreset (int index)
{
    resetToDefaults();

    if (juce::isPositiveAndBelow (index, factoryCount))
        for (auto& entry : factoryPatches()[(size_t) index].values)
            setParameterValue (entry.id, entry.value);
}

void PresetManager::loadPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPresets()))
        return;

    if (index < factoryCount)
    {
        applyFactoryPreset (index);
        currentIsUser = false;
    }
    else
    {
        const int userIndex = index - factoryCount;

        if (! juce::isPositiveAndBelow (userIndex, userFiles.size()))
            return;

        if (auto xml = juce::XmlDocument::parse (userFiles[userIndex]))
        {
            auto tree = juce::ValueTree::fromXml (*xml);

            // Refuse a preset written by a newer Smoove instead of loading
            // fields this parameter set does not know about. Presets saved
            // before the version existed count as format 1.
            if ((int) tree.getProperty ("presetFormat", 1) > presetFormatVersion)
                return;

            if (tree.isValid())
                apvts.replaceState (tree);
        }

        currentIsUser = true;
    }

    currentIndex = index;
    currentName = getPresetName (index);
}

int PresetManager::findPresetIndexByName (const juce::String& name) const
{
    for (int i = 0; i < getNumPresets(); ++i)
        if (getPresetName (i) == name)
            return i;

    return -1;
}

void PresetManager::restoreFromState (const juce::ValueTree& tree)
{
    // The parameters are already in the tree and have been applied by
    // replaceState; here we only restore the preset identity so the editor and
    // the host show the name the session was saved with instead of Init Sine.
    const auto savedName = tree.getProperty ("presetName").toString().trim();

    if (savedName.isEmpty())
        return;

    currentName = savedName;

    const int match = findPresetIndexByName (savedName);

    if (match >= 0)
    {
        currentIndex = match;
        currentIsUser = match >= factoryCount;
    }
    // Otherwise the restored state is a custom/unsaved patch: keep its name and
    // leave the index alone rather than forcing Init Sine.
}

void PresetManager::nextPreset()
{
    const int count = getNumPresets();

    if (count <= 1)
        return;

    loadPreset ((currentIndex + 1) % count);
}

void PresetManager::previousPreset()
{
    const int count = getNumPresets();

    if (count <= 1)
        return;

    loadPreset ((currentIndex - 1 + count) % count);
}

bool PresetManager::saveUserPreset (const juce::String& name)
{
    auto dir = getPresetDirectory();

    if (! dir.isDirectory() && ! dir.createDirectory().wasOk())
        return false;

    auto file = dir.getChildFile (juce::File::createLegalFileName (name.trim()) + ".xml");

    auto state = apvts.copyState();
    state.setProperty ("presetName", name, nullptr);
    state.setProperty ("presetFormat", presetFormatVersion, nullptr);

    auto xml = state.createXml();
    if (xml == nullptr || ! xml->writeTo (file))
        return false;

    rescanUserPresets();

    for (int i = 0; i < userFiles.size(); ++i)
    {
        if (userFiles[i] == file)
        {
            currentIndex = factoryCount + i;
            currentIsUser = true;
            currentName = name;
            break;
        }
    }

    return true;
}

bool PresetManager::deleteCurrentUserPreset()
{
    if (! currentIsUser)
        return false;

    const int userIndex = currentIndex - factoryCount;

    if (! juce::isPositiveAndBelow (userIndex, userFiles.size()))
        return false;

    const bool removed = userFiles[userIndex].deleteFile();

    rescanUserPresets();

    const int count = getNumPresets();
    currentIndex = juce::jlimit (0, juce::jmax (0, count - 1), currentIndex);
    loadPreset (currentIndex);

    return removed;
}
