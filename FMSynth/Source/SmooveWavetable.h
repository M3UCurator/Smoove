#pragma once

#include <array>
#include <cmath>
#include <memory>

namespace smoove::dsp
{
    /** Single-cycle wavetable shared by all voices and by the UI scope.
        The message thread swaps in a new table with setTable(); the audio
        thread takes a snapshot once per block, so no lock is needed. */
    class Wavetable
    {
    public:
        static constexpr int tableSize = 2048;

        struct Table
        {
            std::array<float, tableSize> data {};

            /** Linear interpolation at a wrapped phase (0 .. 1). */
            float sample (float phase) const noexcept
            {
                phase -= std::floor (phase);
                const float pos = phase * (float) tableSize;
                int i0 = (int) pos;

                if (i0 < 0)
                    i0 = 0;
                else if (i0 >= tableSize)
                    i0 = tableSize - 1;

                const int i1 = (i0 + 1) % tableSize;
                const float frac = pos - (float) i0;
                const float a = data[(size_t) i0];
                const float b = data[(size_t) i1];
                return a + (b - a) * frac;
            }
        };

        void setTable (std::shared_ptr<const Table> newTable) noexcept
        {
            std::atomic_store (&table, std::move (newTable));
        }

        std::shared_ptr<const Table> snapshot() const noexcept
        {
            return std::atomic_load (&table);
        }

        bool hasTable() const noexcept
        {
            return std::atomic_load (&table) != nullptr;
        }

    private:
        std::shared_ptr<const Table> table;
    };
}
