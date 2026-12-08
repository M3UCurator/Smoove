#include "PresetManager.h"

namespace
{
    // A4 is a global instrument reference, not part of a patch. Preset recall
    // surrounds its parameter resets with this value so the session keeps it.
    constexpr const char* tuningParameterId = "a4_tuning";

    float readTuning (juce::AudioProcessorValueTreeState& apvts)
    {
        if (auto* p = apvts.getRawParameterValue (tuningParameterId))
            return p->load();

        return 440.0f;
    }

    void writeTuning (juce::AudioProcessorValueTreeState& apvts, float hz)
    {
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (tuningParameterId)))
        {
            const auto& range = p->getNormalisableRange();
            p->setValueNotifyingHost (range.convertTo0to1 (range.snapToLegalValue (hz)));
        }
    }
}

//==============================================================================
PresetManager::PresetManager (juce::AudioProcessorValueTreeState& stateToUse,
                              juce::File presetDirectory)
    : apvts (stateToUse),
      presetDir (presetDirectory.getFullPathName().isNotEmpty() ? presetDirectory
                                                                : getPresetDirectory())
{
    factoryCount = (int) SynthPresets::kFactoryPresets.size();
    rescanUserPresets();

    // A brand-new instance starts on the Init/utility template rather than a
    // musical preset; restored sessions override this via the saved state.
    int initial = 0;

    for (int i = 0; i < factoryCount; ++i)
        if (SynthPresets::kFactoryPresets[(size_t) i].category == SynthPresets::Category::INI)
        {
            initial = i;
            break;
        }

    loadPreset (initial);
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

    auto dir = presetDir;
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

    for (int i = 0; i < factoryCount; ++i)
        names.add (SynthPresets::kFactoryPresets[(size_t) i].getFullDisplayName());

    names.addArray (userNames);
    return names;
}

juce::String PresetManager::getPresetName (int index) const
{
    if (juce::isPositiveAndBelow (index, factoryCount))
        return SynthPresets::kFactoryPresets[(size_t) index].getFullDisplayName();

    const int userIndex = index - factoryCount;
    return juce::isPositiveAndBelow (userIndex, userNames.size()) ? userNames[userIndex] : juce::String();
}

juce::Array<int> PresetManager::getDisplayOrder() const
{
    juce::Array<int> order;

    if (! groupByCategory)
    {
        order.ensureStorageAllocated (getNumPresets());

        for (int i = 0; i < getNumPresets(); ++i)
            order.add (i);

        return order;
    }

    // Group the factory bank by its standard category prefix legend, keeping
    // bank/slot order inside each group.
    order.ensureStorageAllocated (getNumPresets());

    for (auto category : SynthPresets::kCategoryOrder)
        for (int i = 0; i < factoryCount; ++i)
            if (SynthPresets::kFactoryPresets[(size_t) i].category == category)
                order.add (i);

    // User presets follow the factory groups.
    for (int i = factoryCount; i < getNumPresets(); ++i)
        order.add (i);

    return order;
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
    const float tuning = readTuning (apvts);

    resetToDefaults();
    writeTuning (apvts, tuning);

    if (juce::isPositiveAndBelow (index, factoryCount))
        SynthPresets::applyPresetToAPVTS (index, apvts);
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
            {
                const float tuning = readTuning (apvts);
                apvts.replaceState (tree);
                writeTuning (apvts, tuning);
            }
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
    auto dir = presetDir;

    if (! dir.isDirectory() && ! dir.createDirectory().wasOk())
        return false;

    auto file = dir.getChildFile (juce::File::createLegalFileName (name.trim()) + ".xml");

    auto state = apvts.copyState();

    // Never store the global A4 reference in a patch.
    for (int i = state.getNumChildren(); --i >= 0;)
        if (state.getChild (i).getProperty ("id").toString() == tuningParameterId)
            state.removeChild (i, nullptr);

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
