#include "QrCodeGenerator.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace tracknotes
{

namespace
{
    // ISO/IEC 18004 Table 9 — ECC Level M parameters for Versions 1..10
    struct VersionSpecM
    {
        int version;
        int totalCodewords;
        int eccPerBlock;
        int numBlocksGroup1;
        int dataPerBlockGroup1;
        int numBlocksGroup2;
        int dataPerBlockGroup2;
    };

    constexpr VersionSpecM kSpecsM[] =
    {
        {  1,  26, 10, 1, 16, 0,  0 },
        {  2,  44, 16, 1, 28, 0,  0 },
        {  3,  70, 26, 1, 44, 0,  0 },
        {  4, 100, 18, 2, 32, 0,  0 },
        {  5, 134, 24, 2, 43, 0,  0 },
        {  6, 172, 16, 4, 27, 0,  0 },
        {  7, 196, 18, 4, 31, 0,  0 },
        {  8, 242, 22, 2, 38, 2, 39 },
        {  9, 292, 22, 3, 36, 2, 37 },
        { 10, 346, 26, 4, 43, 1, 44 },
    };

    // Alignment pattern center coordinates for versions 1..10
    std::vector<int> getAlignmentPositions (int version)
    {
        switch (version)
        {
            case  1: return {};
            case  2: return { 6, 18 };
            case  3: return { 6, 22 };
            case  4: return { 6, 26 };
            case  5: return { 6, 30 };
            case  6: return { 6, 34 };
            case  7: return { 6, 22, 38 };
            case  8: return { 6, 24, 42 };
            case  9: return { 6, 26, 46 };
            case 10: return { 6, 28, 50 };
            default: return {};
        }
    }

    uint8_t gfMul (uint8_t x, uint8_t y) noexcept
    {
        int z = 0;
        for (int i = 7; i >= 0; --i)
        {
            z = (z << 1) ^ ((z >> 7) * 0x11D);
            z ^= ((y >> i) & 1) * x;
        }
        return static_cast<uint8_t> (z);
    }

    std::vector<uint8_t> rsComputeDivisor (int degree)
    {
        std::vector<uint8_t> result (static_cast<size_t> (degree), 0);
        result.back() = 1;
        uint8_t root = 1;
        for (int i = 0; i < degree; ++i)
        {
            for (int j = 0; j < degree; ++j)
            {
                result[static_cast<size_t> (j)] = gfMul (result[static_cast<size_t> (j)], root);
                if (j + 1 < degree)
                    result[static_cast<size_t> (j)] ^= result[static_cast<size_t> (j + 1)];
            }
            root = gfMul (root, 0x02);
        }
        return result;
    }

    std::vector<uint8_t> rsComputeRemainder (const std::vector<uint8_t>& data,
                                             const std::vector<uint8_t>& divisor)
    {
        std::vector<uint8_t> result (divisor.size(), 0);
        for (uint8_t b : data)
        {
            const uint8_t factor = static_cast<uint8_t> (b ^ result[0]);
            result.erase (result.begin());
            result.push_back (0);
            for (size_t i = 0; i < divisor.size(); ++i)
                result[i] ^= gfMul (divisor[i], factor);
        }
        return result;
    }

    void appendBits (uint32_t val, int len, std::vector<bool>& bb)
    {
        for (int i = len - 1; i >= 0; --i)
            bb.push_back (((val >> i) & 1u) != 0);
    }

    struct QrGrid
    {
        int size = 0;
        std::vector<uint8_t> modules;
        std::vector<uint8_t> isFunction;

        explicit QrGrid (int s)
            : size (s),
              modules (static_cast<size_t> (s * s), 0),
              isFunction (static_cast<size_t> (s * s), 0)
        {
        }

        void setFunctionModule (int x, int y, bool dark)
        {
            if (x < 0 || y < 0 || x >= size || y >= size)
                return;
            const size_t idx = static_cast<size_t> (y * size + x);
            modules[idx] = dark ? 1 : 0;
            isFunction[idx] = 1;
        }

        void drawFinderPattern (int cx, int cy)
        {
            for (int dy = -4; dy <= 4; ++dy)
            {
                for (int dx = -4; dx <= 4; ++dx)
                {
                    const int dist = std::max (std::abs (dx), std::abs (dy));
                    const int x = cx + dx;
                    const int y = cy + dy;
                    if (x >= 0 && x < size && y >= 0 && y < size)
                        setFunctionModule (x, y, dist != 2 && dist != 4);
                }
            }
        }

        void drawAlignmentPattern (int cx, int cy)
        {
            for (int dy = -2; dy <= 2; ++dy)
                for (int dx = -2; dx <= 2; ++dx)
                    setFunctionModule (cx + dx, cy + dy, std::max (std::abs (dx), std::abs (dy)) != 1);
        }

        void drawFormatBits (int mask)
        {
            // ECC Level M format indicator bits = 00
            const int data = (0 << 3) | mask;
            int rem = data;
            for (int i = 0; i < 10; ++i)
                rem = (rem << 1) ^ ((rem >> 9) * 0x537);
            const int bits = ((data << 10) | rem) ^ 0x5412;

            for (int i = 0; i <= 5; ++i)
                setFunctionModule (8, i, ((bits >> i) & 1) != 0);
            setFunctionModule (8, 7, ((bits >> 6) & 1) != 0);
            setFunctionModule (8, 8, ((bits >> 7) & 1) != 0);
            setFunctionModule (7, 8, ((bits >> 8) & 1) != 0);
            for (int i = 9; i < 15; ++i)
                setFunctionModule (14 - i, 8, ((bits >> i) & 1) != 0);

            for (int i = 0; i < 8; ++i)
                setFunctionModule (size - 1 - i, 8, ((bits >> i) & 1) != 0);
            for (int i = 8; i < 15; ++i)
                setFunctionModule (8, size - 15 + i, ((bits >> i) & 1) != 0);
            setFunctionModule (8, size - 8, true); // dark module
        }

        void drawVersionBits (int version)
        {
            if (version < 7)
                return;

            int rem = version;
            for (int i = 0; i < 12; ++i)
                rem = (rem << 1) ^ ((rem >> 11) * 0x1F25);
            const int bits = (version << 12) | rem;

            for (int i = 0; i < 18; ++i)
            {
                const bool dark = ((bits >> i) & 1) != 0;
                const int a = size - 11 + (i % 3);
                const int b = i / 3;
                setFunctionModule (a, b, dark);
                setFunctionModule (b, a, dark);
            }
        }

        void drawFunctionPatterns (int version)
        {
            // Timing patterns
            for (int i = 0; i < size; ++i)
            {
                setFunctionModule (6, i, i % 2 == 0);
                setFunctionModule (i, 6, i % 2 == 0);
            }

            // 3 finder patterns
            drawFinderPattern (3, 3);
            drawFinderPattern (size - 4, 3);
            drawFinderPattern (3, size - 4);

            // Alignment patterns
            const auto pos = getAlignmentPositions (version);
            const size_t n = pos.size();
            for (size_t i = 0; i < n; ++i)
            {
                for (size_t j = 0; j < n; ++j)
                {
                    if ((i == 0 && j == 0) || (i == 0 && j == n - 1) || (i == n - 1 && j == 0))
                        continue;
                    drawAlignmentPattern (pos[i], pos[j]);
                }
            }

            drawFormatBits (0); // reserve format cells
            drawVersionBits (version);
        }

        void drawCodewords (const std::vector<uint8_t>& allCodewords)
        {
            size_t bitIdx = 0;
            const size_t totalBits = allCodewords.size() * 8;

            for (int right = size - 1; right >= 1; right -= 2)
            {
                if (right == 6)
                    right = 5;

                for (int vert = 0; vert < size; ++vert)
                {
                    for (int j = 0; j < 2; ++j)
                    {
                        const int x = right - j;
                        const bool upward = ((right + 1) & 2) == 0;
                        const int y = upward ? (size - 1 - vert) : vert;
                        const size_t idx = static_cast<size_t> (y * size + x);

                        if (isFunction[idx] == 0 && bitIdx < totalBits)
                        {
                            const bool bit = ((allCodewords[bitIdx >> 3] >> (7 - (bitIdx & 7))) & 1u) != 0;
                            modules[idx] = bit ? 1 : 0;
                            ++bitIdx;
                        }
                    }
                }
            }
        }

        void applyMask (int mask)
        {
            for (int y = 0; y < size; ++y)
            {
                for (int x = 0; x < size; ++x)
                {
                    const size_t idx = static_cast<size_t> (y * size + x);
                    if (isFunction[idx] != 0)
                        continue;

                    bool invert = false;
                    switch (mask)
                    {
                        case 0: invert = (x + y) % 2 == 0; break;
                        case 1: invert = y % 2 == 0; break;
                        case 2: invert = x % 3 == 0; break;
                        case 3: invert = (x + y) % 3 == 0; break;
                        case 4: invert = (x / 3 + y / 2) % 2 == 0; break;
                        case 5: invert = (x * y) % 2 + (x * y) % 3 == 0; break;
                        case 6: invert = ((x * y) % 2 + (x * y) % 3) % 2 == 0; break;
                        case 7: invert = ((x + y) % 2 + (x * y) % 3) % 2 == 0; break;
                        default: break;
                    }
                    if (invert)
                        modules[idx] ^= 1u;
                }
            }
        }

        int computePenaltyScore() const
        {
            int penalty = 0;
            auto at = [this] (int x, int y) { return modules[static_cast<size_t> (y * size + x)]; };

            // Adjacent modules in row/col having same color
            for (int y = 0; y < size; ++y)
            {
                int runLen = 1;
                for (int x = 1; x < size; ++x)
                {
                    if (at (x, y) == at (x - 1, y))
                    {
                        ++runLen;
                        if (runLen == 5) penalty += 3;
                        else if (runLen > 5) penalty += 1;
                    }
                    else
                    {
                        runLen = 1;
                    }
                }
            }
            for (int x = 0; x < size; ++x)
            {
                int runLen = 1;
                for (int y = 1; y < size; ++y)
                {
                    if (at (x, y) == at (x, y - 1))
                    {
                        ++runLen;
                        if (runLen == 5) penalty += 3;
                        else if (runLen > 5) penalty += 1;
                    }
                    else
                    {
                        runLen = 1;
                    }
                }
            }

            // 2x2 blocks of same color
            for (int y = 0; y < size - 1; ++y)
                for (int x = 0; x < size - 1; ++x)
                    if (at (x, y) == at (x + 1, y) && at (x, y) == at (x, y + 1) && at (x, y) == at (x + 1, y + 1))
                        penalty += 3;

            // Balance of dark/light modules
            int darkCount = 0;
            for (uint8_t m : modules)
                darkCount += (m != 0 ? 1 : 0);
            const int total = size * size;
            const int k = std::abs (darkCount * 20 - total * 10) / total;
            penalty += k * 10;

            return penalty;
        }
    };
} // namespace

QrCodeGenerator::Matrix QrCodeGenerator::encodeText (const juce::String& text)
{
    const auto utf8 = text.toUTF8();
    const size_t byteLen = std::strlen (utf8.getAddress());
    if (byteLen == 0)
        return {};

    // Pick smallest version (1..10) at ECC Level M that fits byteLen
    const VersionSpecM* chosen = nullptr;
    for (const auto& spec : kSpecsM)
    {
        const int dataCodewords = spec.numBlocksGroup1 * spec.dataPerBlockGroup1
                                + spec.numBlocksGroup2 * spec.dataPerBlockGroup2;
        const int charCountBits = (spec.version <= 9) ? 8 : 16;
        const int capacityBits = dataCodewords * 8;
        const int neededBits = 4 + charCountBits + static_cast<int> (byteLen) * 8;
        if (neededBits <= capacityBits)
        {
            chosen = &spec;
            break;
        }
    }

    if (chosen == nullptr)
        return {};

    const int dataCodewords = chosen->numBlocksGroup1 * chosen->dataPerBlockGroup1
                            + chosen->numBlocksGroup2 * chosen->dataPerBlockGroup2;
    const int charCountBits = (chosen->version <= 9) ? 8 : 16;

    // Encode byte-mode bit stream
    std::vector<bool> bb;
    bb.reserve (static_cast<size_t> (dataCodewords * 8));
    appendBits (0x4u, 4, bb); // Byte mode
    appendBits (static_cast<uint32_t> (byteLen), charCountBits, bb);
    for (size_t i = 0; i < byteLen; ++i)
        appendBits (static_cast<uint8_t> (utf8.getAddress()[i]), 8, bb);

    const int dataCapBits = dataCodewords * 8;
    const int terminatorBits = std::min (4, dataCapBits - static_cast<int> (bb.size()));
    appendBits (0, terminatorBits, bb);
    while (bb.size() % 8 != 0)
        bb.push_back (false);

    // Pad bytes 0xEC, 0x11 alternating
    for (uint8_t padByte = 0xEC; static_cast<int> (bb.size()) < dataCapBits; padByte ^= 0xEC ^ 0x11)
        appendBits (padByte, 8, bb);

    std::vector<uint8_t> dataBytes (static_cast<size_t> (dataCodewords), 0);
    for (size_t i = 0; i < bb.size(); ++i)
        if (bb[i])
            dataBytes[i >> 3] |= static_cast<uint8_t> (1u << (7 - (i & 7)));

    // Split into RS blocks & compute ECC
    const auto rsDiv = rsComputeDivisor (chosen->eccPerBlock);
    std::vector<std::vector<uint8_t>> dataBlocks;
    std::vector<std::vector<uint8_t>> eccBlocks;
    size_t offset = 0;

    auto addBlock = [&] (int blockLen)
    {
        std::vector<uint8_t> blk (dataBytes.begin() + static_cast<std::ptrdiff_t> (offset),
                                  dataBytes.begin() + static_cast<std::ptrdiff_t> (offset + static_cast<size_t> (blockLen)));
        offset += static_cast<size_t> (blockLen);
        eccBlocks.push_back (rsComputeRemainder (blk, rsDiv));
        dataBlocks.push_back (std::move (blk));
    };

    for (int i = 0; i < chosen->numBlocksGroup1; ++i)
        addBlock (chosen->dataPerBlockGroup1);
    for (int i = 0; i < chosen->numBlocksGroup2; ++i)
        addBlock (chosen->dataPerBlockGroup2);

    // Interleave data codewords, then ECC codewords
    std::vector<uint8_t> finalCodewords;
    finalCodewords.reserve (static_cast<size_t> (chosen->totalCodewords));

    const size_t maxDataBlockLen = static_cast<size_t> (std::max (chosen->dataPerBlockGroup1, chosen->dataPerBlockGroup2));
    for (size_t i = 0; i < maxDataBlockLen; ++i)
        for (const auto& blk : dataBlocks)
            if (i < blk.size())
                finalCodewords.push_back (blk[i]);

    for (size_t i = 0; i < static_cast<size_t> (chosen->eccPerBlock); ++i)
        for (const auto& ecc : eccBlocks)
            finalCodewords.push_back (ecc[i]);

    // Build grid & select optimal mask (0..7)
    const int gridSize = chosen->version * 4 + 17;
    QrGrid base (gridSize);
    base.drawFunctionPatterns (chosen->version);
    base.drawCodewords (finalCodewords);

    int bestMask = 0;
    int bestPenalty = std::numeric_limits<int>::max();
    for (int m = 0; m < 8; ++m)
    {
        QrGrid trial = base;
        trial.applyMask (m);
        trial.drawFormatBits (m);
        const int pen = trial.computePenaltyScore();
        if (pen < bestPenalty)
        {
            bestPenalty = pen;
            bestMask = m;
        }
    }

    base.applyMask (bestMask);
    base.drawFormatBits (bestMask);

    Matrix out;
    out.size = gridSize;
    out.modules = std::move (base.modules);
    return out;
}

juce::Image QrCodeGenerator::renderToImage (const Matrix& matrix,
                                            int targetPixelSize,
                                            int quietZoneModules,
                                            juce::Colour darkColour,
                                            juce::Colour lightColour)
{
    if (! matrix.isValid())
        return {};

    const int qz = std::max (2, quietZoneModules);
    const int totalModules = matrix.size + qz * 2;
    const int modulePx = std::max (2, targetPixelSize / totalModules);
    const int imgSize = totalModules * modulePx;

    juce::Image img (juce::Image::ARGB, imgSize, imgSize, true);
    juce::Graphics g (img);
    g.fillAll (lightColour);
    g.setColour (darkColour);

    for (int y = 0; y < matrix.size; ++y)
    {
        for (int x = 0; x < matrix.size; ++x)
        {
            if (matrix.getModule (x, y))
                g.fillRect ((x + qz) * modulePx, (y + qz) * modulePx, modulePx, modulePx);
        }
    }

    return img;
}

} // namespace tracknotes
