#include "ara/Archive.h"
#include "render/Limits.h"
#include <array>
#include <bit>

namespace nst::ara
{
namespace
{
constexpr int archiveMagic = 0x4e535432;

bool readExact(juce::InputStream& input, void* data, int size)
{
    auto* destination = static_cast<char*>(data);
    for (int offset = 0; offset < size;)
    {
        const auto count = input.read(destination + offset, size - offset);
        if (count <= 0) return false;
        offset += count;
    }
    return true;
}

template<typename T> bool readNumber(juce::InputStream& input, T& value)
{
    std::array<unsigned char, sizeof(T)> bytes;
    if (!readExact(input, bytes.data(), static_cast<int>(bytes.size()))) return false;
    if constexpr (std::endian::native == std::endian::big) std::reverse(bytes.begin(), bytes.end());
    value = std::bit_cast<T>(bytes);
    return true;
}

bool readFlag(juce::InputStream& input, bool& value)
{
    unsigned char byte;
    if (!readExact(input, &byte, 1) || byte > 1) return false;
    value = byte != 0;
    return true;
}

bool readId(juce::InputStream& input, juce::String& result)
{
    juce::MemoryOutputStream bytes;
    for (int i = 0; i < 4096; ++i)
    {
        char byte;
        if (!readExact(input, &byte, 1)) return false;
        if (byte == 0) { result = bytes.toUTF8(); return result.isNotEmpty(); }
        bytes.writeByte(byte);
    }
    return false;
}

bool readSamples(juce::InputStream& input, std::vector<float>& samples)
{
    juce::int64 count;
    if (!readNumber(input, count) || count < 0 || count > maxArchivedSamples) return false;
    std::array<float, 4096> block;
    // Grow only after bytes arrive, so a truncated archive cannot reserve its advertised size.
    while (count > 0)
    {
        const auto size = static_cast<int>(std::min<juce::int64>(count, static_cast<juce::int64>(block.size())));
        if (!readExact(input, block.data(), size * static_cast<int>(sizeof(float)))) return false;
        for (int i = 0; i < size; ++i) if (!std::isfinite(block[static_cast<size_t>(i)])) return false;
        samples.insert(samples.end(), block.begin(), block.begin() + size);
        count -= size;
    }
    return true;
}

bool validTake(const RenderedTake& take)
{
    const auto validSamples = [](const auto& values)
    {
        return values.size() <= static_cast<size_t>(maxArchivedSamples)
            && std::all_of(values.begin(), values.end(), [](float value) { return std::isfinite(value); });
    };
    return take.sourceId.isNotEmpty() && take.modificationId.isNotEmpty()
        && take.sourceId.getNumBytesAsUTF8() < 4096 && take.modificationId.getNumBytesAsUTF8() < 4096
        && take.sourceStart >= 0 && take.sourceEnd > take.sourceStart
        && std::isfinite(take.sourceRate) && take.sourceRate > 0.0
        && std::isfinite(take.renderedRate) && take.renderedRate > 0.0
        && take.audio != nullptr && take.audio->right.size() >= 2 && validSamples(take.audio->left) && validSamples(take.audio->right)
        && (take.dualMode ? take.audio->left.size() == take.audio->right.size() : take.audio->left.empty());
}

bool writeSamples(juce::OutputStream& output, const std::vector<float>& samples)
{
    return output.writeInt64(static_cast<juce::int64>(samples.size()))
        && (samples.empty() || output.write(samples.data(), samples.size() * sizeof(float)));
}
}

bool readRenderArchive(juce::InputStream& input, RenderArchive& result) noexcept
{
    try
    {
        RenderArchive archive;
        int magic, version, count;
        double gain;
        if (!readNumber(input, magic) || magic != archiveMagic
            || !readNumber(input, version) || version != renderArchiveVersion
            || !readFlag(input, archive.muted) || !readFlag(input, archive.solo)
            || !readNumber(input, archive.centerSource) || archive.centerSource < 0 || archive.centerSource > 3
            || !readNumber(input, gain) || !std::isfinite(gain) || gain < 0.0 || gain > maxCenterGainLinear()
            || !readNumber(input, count) || count < 0 || count > 4096) return false;
        archive.centerGain = static_cast<float>(gain);
        for (int i = 0; i < count; ++i)
        {
            auto take = std::make_shared<RenderedTake>();
            auto audio = std::make_shared<GeneratedAudio>();
            take->audio = audio;
            if (!readId(input, take->sourceId) || !readId(input, take->modificationId)
                || !readFlag(input, take->dualMode) || !readNumber(input, take->sourceStart)
                || !readNumber(input, take->sourceEnd) || !readNumber(input, take->sourceRate)
                || !readNumber(input, take->renderedRate) || !readSamples(input, audio->left)
                || !readSamples(input, audio->right) || !validTake(*take)) return false;
            archive.takes.push_back(std::move(take));
        }
        result = std::move(archive);
        return true;
    }
    catch (...) { return false; }
}

bool writeRenderArchive(juce::OutputStream& output, const RenderArchive& archive) noexcept
{
    try
    {
        if (archive.centerSource < 0 || archive.centerSource > 3
            || !std::isfinite(archive.centerGain) || archive.centerGain < 0.0f || archive.centerGain > maxCenterGainLinear()
            || archive.takes.size() > 4096) return false;
        for (const auto& take : archive.takes) if (!take || !validTake(*take)) return false;
        if (!(output.writeInt(archiveMagic) && output.writeInt(renderArchiveVersion)
            && output.writeByte(archive.muted ? 1 : 0) && output.writeByte(archive.solo ? 1 : 0)
            && output.writeInt(archive.centerSource) && output.writeDouble(archive.centerGain)
            && output.writeInt(static_cast<int>(archive.takes.size())))) return false;
        for (const auto& take : archive.takes)
            if (!(output.writeString(take->sourceId) && output.writeString(take->modificationId)
                && output.writeByte(take->dualMode ? 1 : 0) && output.writeInt64(take->sourceStart)
                && output.writeInt64(take->sourceEnd) && output.writeDouble(take->sourceRate)
                && output.writeDouble(take->renderedRate) && writeSamples(output, take->audio->left)
                && writeSamples(output, take->audio->right))) return false;
        return true;
    }
    catch (...) { return false; }
}
}
