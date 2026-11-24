#pragma once
#include "RenderedAudio.h"
#include <memory>

namespace nst::ara
{
// Version 6 stores generated channels only; the original center is read from ARA.
inline constexpr int renderArchiveVersion = 6;
struct RenderArchive
{
    bool muted = false, solo = false;
    int centerSource = 2;
    float centerGain = 0.5f;
    std::vector<std::shared_ptr<const RenderedTake>> takes;
};
bool readRenderArchive(juce::InputStream&, RenderArchive&) noexcept;
bool writeRenderArchive(juce::OutputStream&, const RenderArchive&) noexcept;
}
