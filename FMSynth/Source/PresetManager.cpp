#include "PresetManager.h"
#include "SmooveParameters.h"
#include "SmooveWavetableSerialisation.h"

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

    // Factory patches carry no wavetable. Drop any session wavetable so a
    // factory recall does not keep the previous sound's imported wave.
    apvts.state.removeProperty (smoove::dsp::wavetableDataProperty, nullptr);
    apvts.state.removeProperty (smoove::dsp::wavetableNameProperty, nullptr);

    if (onStateReplaced)
        onStateReplaced();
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

                // Read the old units before replaceState clamps them.
                const auto savedTree = tree.createCopy();

                apvts.replaceState (tree);
                smoove::params::convertLegacyAdsrUnits (apvts, savedTree);
                writeTuning (apvts, tuning);

                if (onStateReplaced)
                    onStateReplaced();
            }
        }

        currentIsUser = true;
    }

    currentIndex = index;
    currentName = getPresetName (index);
}

void PresetManager::randomize()
{
    juce::Random rng;

    for (int i = 0; i < apvts.state.getNumChildren(); ++i)
    {
        const auto id = apvts.state.getChild (i).getProperty ("id").toString();

        if (id == tuningParameterId)
            continue;

        auto* param = apvts.getParameter (id);

        if (param == nullptr)
            continue;

        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (param))
        {
            const int n = choice->choices.size();

            if (n <= 0)
                continue;

            const int idx = rng.nextInt (n);
            const float norm = (n > 1) ? (float) idx / (float) (n - 1) : 0.0f;
            choice->setValueNotifyingHost (norm);
        }
        else if (auto* boolean = dynamic_cast<juce::AudioParameterBool*> (param))
        {
            boolean->setValueNotifyingHost (rng.nextBool() ? 1.0f : 0.0f);
        }
        else if (auto* floatParam = dynamic_cast<juce::AudioParameterFloat*> (param))
        {
            const auto& range = floatParam->getNormalisableRange();
            const float v = range.snapToLegalValue (range.convertFrom0to1 (rng.nextFloat()));
            floatParam->setValueNotifyingHost (range.convertTo0to1 (v));
        }
    }

    currentName = "Random";
    currentIsUser = false;
}

void PresetManager::initialize()
{
    int initIndex = 0;

    for (int i = 0; i < factoryCount; ++i)
        if (SynthPresets::kFactoryPresets[(size_t) i].category == SynthPresets::Category::INI)
        {
            initIndex = i;
            break;
        }

    loadPreset (initIndex);
}

namespace
{
    struct TempProcessor : juce::AudioProcessor
    {
        TempProcessor()
            : AudioProcessor (juce::AudioProcessor::BusesProperties().withOutput ("Output",
                                                                       juce::AudioChannelSet::stereo(), true))
        {
        }

        void prepareToPlay (double, int) override {}
        void releaseResources() override {}
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
        juce::AudioProcessorEditor* createEditor() override { return nullptr; }
        bool hasEditor() const override { return false; }
        const juce::String getName() const override { return "Temp"; }
        bool acceptsMidi() const override { return true; }
        bool producesMidi() const override { return false; }
        bool isMidiEffect() const override { return false; }
        double getTailLengthSeconds() const override { return 0.0; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return {}; }
        void changeProgramName (int, const juce::String&) override {}
        void getStateInformation (juce::MemoryBlock&) override {}
        void setStateInformation (const void*, int) override {}
        bool isBusesLayoutSupported (const juce::AudioProcessor::BusesLayout&) const override { return true; }
    };

    std::vector<float> featureVector (const juce::AudioProcessorValueTreeState& state)
    {
        std::vector<float> v;
        juce::StringArray ids;

        for (int i = 0; i < state.state.getNumChildren(); ++i)
        {
            const auto id = state.state.getChild (i).getProperty ("id").toString();

            if (id.isNotEmpty() && id != tuningParameterId)
                ids.add (id);
        }

        ids.sort (true);

        for (auto& id : ids)
        {
            if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (state.getParameter (id)))
            {
                const auto& range = p->getNormalisableRange();
                v.push_back (range.convertTo0to1 (p->getValue()));
            }
        }

        return v;
    }

    float euclidean (const std::vector<float>& a, const std::vector<float>& b)
    {
        const size_t n = std::min (a.size(), b.size());
        float sum = 0.0f;

        for (size_t i = 0; i < n; ++i)
        {
            const float d = a[i] - b[i];
            sum += d * d;
        }

        return std::sqrt (sum);
    }
}

bool PresetManager::saveAllPresets (const juce::File& folder, juce::String& error)
{
    error.clear();

    if (! folder.isDirectory() && ! folder.createDirectory().wasOk())
    {
        error = "Cannot create the preset folder";
        return false;
    }

    juce::StringArray writtenNames;

    // Build every factory patch in a temporary state tree and write it out.
    TempProcessor proc;
    juce::AudioProcessorValueTreeState temp (proc, nullptr, "PARAMETERS",
                                             smoove::params::createLayout());

    for (int i = 0; i < factoryCount; ++i)
    {
        for (auto* p : temp.processor.getParameters())
            p->setValueNotifyingHost (p->getDefaultValue());

        SynthPresets::applyPresetToAPVTS (i, temp);

        auto state = temp.copyState();

        // Never store the global A4 reference in a patch.
        for (int c = state.getNumChildren(); --c >= 0;)
            if (state.getChild (c).getProperty ("id").toString() == tuningParameterId)
                state.removeChild (c, nullptr);

        const auto fullName = SynthPresets::kFactoryPresets[(size_t) i].getFullDisplayName();
        state.setProperty ("presetName", fullName, nullptr);
        state.setProperty ("presetFormat", presetFormatVersion, nullptr);

        auto xml = state.createXml();

        if (xml == nullptr)
        {
            error = "Cannot build preset " + fullName;
            return false;
        }

        const auto fileName = juce::File::createLegalFileName (fullName) + ".xml";
        const auto file = folder.getChildFile (fileName);

        if (! xml->writeTo (file))
        {
            error = "Cannot write " + file.getFullPathName();
            return false;
        }

        writtenNames.add (fileName);
    }

    // Copy the user presets as they are, so a wavetable stays with its preset.
    for (const auto& source : userFiles)
    {
        auto fileName = source.getFileName();
        auto target = folder.getChildFile (fileName);

        if (target == source)
            continue;

        if (writtenNames.contains (fileName, true))
        {
            const auto stem = source.getFileNameWithoutExtension();
            fileName = stem + " (User).xml";

            int n = 2;

            while (writtenNames.contains (fileName, true) || folder.getChildFile (fileName) == source)
                fileName = stem + " (User " + juce::String (++n) + ").xml";

            target = folder.getChildFile (fileName);
        }

        if (! target.replaceWithText (source.loadFileAsString()))
        {
            error = "Cannot write " + target.getFullPathName();
            return false;
        }

        writtenNames.add (fileName);
    }

    return true;
}

int PresetManager::importPresets (const juce::File& source, juce::String& error)
{
    error.clear();

    auto dir = presetDir;

    if (! dir.isDirectory() && ! dir.createDirectory().wasOk())
    {
        error = "Cannot create the preset folder";
        return 0;
    }

    juce::Array<juce::File> files;

    if (source.isDirectory())
    {
        files = source.findChildFiles (juce::File::findFiles, false, "*.xml");
        files.sort();
    }
    else if (source.existsAsFile() && source.hasFileExtension ("xml"))
    {
        files.add (source);
    }
    else
    {
        error = "Choose a folder with preset XML files";
        return 0;
    }

    if (files.isEmpty())
    {
        error = "No preset XML files found";
        return 0;
    }

    int imported = 0;
    int skipped = 0;

    for (const auto& file : files)
    {
        auto xml = juce::XmlDocument::parse (file);
        auto tree = xml != nullptr ? juce::ValueTree::fromXml (*xml) : juce::ValueTree();

        if (! tree.isValid()
            || (int) tree.getProperty ("presetFormat", 1) > presetFormatVersion)
        {
            ++skipped;
            continue;
        }

        // A preset must hold at least one known parameter.
        bool hasParameter = false;

        for (int c = 0; c < tree.getNumChildren() && ! hasParameter; ++c)
        {
            const auto id = tree.getChild (c).getProperty ("id").toString();
            hasParameter = apvts.getParameter (id) != nullptr;
        }

        if (! hasParameter)
        {
            ++skipped;
            continue;
        }

        auto name = tree.getProperty ("presetName").toString().trim();

        if (name.isEmpty())
            name = file.getFileNameWithoutExtension().trim();

        if (name.isEmpty())
        {
            ++skipped;
            continue;
        }

        const auto target = dir.getChildFile (juce::File::createLegalFileName (name) + ".xml");

        if (target == file)
            continue; // Already in the user preset folder.

        // Keep the stored format version so older presets still get their unit
        // conversion on load. Add the name when the XML has none.
        tree.setProperty ("presetName", name, nullptr);

        auto out = tree.createXml();

        if (out == nullptr || ! out->writeTo (target))
        {
            ++skipped;
            continue;
        }

        ++imported;
    }

    if (imported > 0)
        rescanUserPresets();

    if (imported == 0)
    {
        error = skipped > 0 ? "No valid preset files found"
                            : "No new presets found";
        return 0;
    }

    return imported;
}

juce::Array<int> PresetManager::findSimilarPatches (int count) const
{
    const auto currentVec = featureVector (apvts);

    std::vector<std::pair<float, int>> dists;

    for (int i = 0; i < getNumPresets(); ++i)
    {
        if (i == currentIndex)
            continue;

        TempProcessor proc;
        juce::AudioProcessorValueTreeState temp (proc, nullptr, "PARAMETERS",
                                                 smoove::params::createLayout());

        if (i < factoryCount)
        {
            SynthPresets::applyPresetToAPVTS (i, temp);
        }
        else
        {
            const int userIndex = i - factoryCount;

            if (! juce::isPositiveAndBelow (userIndex, userFiles.size()))
                continue;

            if (auto xml = juce::XmlDocument::parse (userFiles[userIndex]))
            {
                auto tree = juce::ValueTree::fromXml (*xml);

                if (tree.isValid())
                    temp.replaceState (tree);
            }
        }

        const auto vec = featureVector (temp);
        dists.push_back ({ euclidean (currentVec, vec), i });
    }

    std::sort (dists.begin(), dists.end());

    juce::Array<int> result;

    for (int i = 0; i < count && i < (int) dists.size(); ++i)
        result.add (dists[(size_t) i].second);

    return result;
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

    // A name match is the most stable link: the user bank can gain or lose a
    // patch and shift every index after it, but a name stays put.
    const int match = findPresetIndexByName (savedName);

    if (match >= 0)
    {
        currentIndex = match;
        currentIsUser = match >= factoryCount;
        return;
    }

    // A custom/unsaved patch keeps its name. Restore its bank slot too, so a
    // host program change on project load cannot swap the restored sound for
    // whatever patch now sits on the old index.
    const int savedIndex = (int) tree.getProperty ("presetIndex", -1);
    const bool savedIsUser = (bool) tree.getProperty ("presetIsUser", false);

    if (juce::isPositiveAndBelow (savedIndex, getNumPresets()))
    {
        currentIndex = savedIndex;
        currentIsUser = savedIsUser && savedIndex >= factoryCount;
    }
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
