#pragma once

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>

#include <cstdint>
#include <vector>

namespace tracknotes
{

/** Self-contained ISO/IEC 18004 QR Code encoder (Versions 1..10, Byte mode, ECC Level M). */
class QrCodeGenerator final
{
public:
    struct Matrix
    {
        int size = 0;
        std::vector<uint8_t> modules; // 1 = dark, 0 = light

        bool isValid() const noexcept { return size >= 21 && static_cast<int> (modules.size()) == size * size; }
        bool getModule (int x, int y) const noexcept
        {
            if (x < 0 || y < 0 || x >= size || y >= size)
                return false;
            return modules[static_cast<size_t> (y * size + x)] != 0;
        }
    };

    static Matrix encodeText (const juce::String& text);

    static juce::Image renderToImage (const Matrix& matrix,
                                      int targetPixelSize = 240,
                                      int quietZoneModules = 4,
                                      juce::Colour darkColour = juce::Colour (0xff0e1118),
                                      juce::Colour lightColour = juce::Colours::white);
};

} // namespace tracknotes
