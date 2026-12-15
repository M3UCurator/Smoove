#pragma once

#include <juce_core/juce_core.h>

#include <cmath>
#include <cstring>
#include <memory>

#include "SmooveWavetable.h"

namespace smoove::dsp
{
    /** State-tree property names shared by the processor, presets and tests. */
    inline constexpr const char* wavetableDataProperty = "wavetableData";
    inline constexpr const char* wavetableNameProperty = "wavetableName";

    /** Stores one wavetable table as base64 text for the state tree / preset XML. */
    inline juce::String encodeWavetable (const Wavetable::Table& table)
    {
        return juce::Base64::toBase64 (table.data.data(),
                                       table.data.size() * sizeof (float));
    }

    /** Decodes the base64 text back to a table. Returns null when the text is
        missing, has the wrong size, or holds non-finite values. */
    inline std::shared_ptr<Wavetable::Table> decodeWavetable (const juce::String& text)
    {
        if (text.isEmpty())
            return nullptr;

        juce::MemoryOutputStream out;

        if (! juce::Base64::convertFromBase64 (out, text))
            return nullptr;

        if (out.getDataSize() != Wavetable::tableSize * sizeof (float))
            return nullptr;

        auto table = std::make_shared<Wavetable::Table>();
        std::memcpy (table->data.data(), out.getData(), out.getDataSize());

        for (const float v : table->data)
            if (! std::isfinite (v))
                return nullptr;

        return table;
    }
}
