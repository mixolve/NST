#include "plugin/Processor.h"


#include <cmath>
#include <set>
#include <tuple>

namespace
{
juce::Result writeItem(const nst::ara::RenderedTake& take,
                       const nst::ara::DocumentController& controller,
                       juce::Range<juce::int64> range, const juce::File& destination)
{
    if (take.source == nullptr || ! take.source->isSampleAccessEnabled()
        || take.sourceRate <= 0.0 || take.renderedRate <= 0.0
        || range.isEmpty() || take.audio == nullptr || take.audio->right.size() < 2
        || (take.dualMode && take.audio->left.size() < 2))
        return juce::Result::fail("ARA result is unavailable");

    juce::TemporaryFile temporary(destination);
    std::unique_ptr<juce::OutputStream> stream(temporary.getFile().createOutputStream());
    if (stream == nullptr)
        return juce::Result::fail("Could not create the WAV file");

    juce::WavAudioFormat wav;
    const auto options = juce::AudioFormatWriterOptions{}
        .withSampleRate(take.sourceRate)
        .withChannelLayout(juce::AudioChannelSet::stereo())
        .withBitsPerSample(24);
    auto writer = wav.createWriterFor(stream, options);
    if (writer == nullptr)
        return juce::Result::fail("Could not start writing the WAV file");

    juce::ARAAudioSourceReader sourceReader(take.source);
    juce::AudioBuffer<float> source(2, 4096), output(2, 4096);
    const auto length = range.getLength();
    const auto centerGain = controller.getCenterGain();
    const auto centerMuted = controller.isCenterMuted();
    const auto centerSolo = controller.isCenterSolo();
    const auto centerSource = controller.getCenterSource();
    for (juce::int64 offset = 0; offset < length; offset += 4096)
    {
        const auto count = static_cast<int>(juce::jmin<juce::int64>(4096, length - offset));
        if (! sourceReader.read(&source, 0, count, range.getStart() + offset, true, true))
            return juce::Result::fail("Could not read the ARA source");

        const auto* sourceLeft = source.getReadPointer(0);
        const auto* sourceRight = take.source->getChannelCount() > 1
            ? source.getReadPointer(1) : sourceLeft;
        auto* left = output.getWritePointer(0);
        auto* right = output.getWritePointer(1);
        for (int i = 0; i < count; ++i)
        {
            const auto mixed = nst::ara::mixRenderedAudio(&take,
                static_cast<double>(range.getStart() + offset + i), sourceLeft[i], sourceRight[i],
                centerMuted, centerSolo, centerSource, centerGain);
            left[i] = mixed.first;
            right[i] = mixed.second;
        }
        if (! writer->writeFromAudioSampleBuffer(output, 0, count))
            return juce::Result::fail("Could not write the WAV samples");
    }
    writer.reset();
    if (! temporary.overwriteTargetFileWithTemporary())
        return juce::Result::fail("Could not finish the WAV file");
    return juce::Result::ok();
}
}

std::vector<Processor::ExportItem> Processor::collectExportItems() const
{
    std::vector<ExportItem> items;
    std::set<std::tuple<std::string, juce::int64, juce::int64>> seen;
    for (auto* region : availableAraRegions())
    {
        auto* controller = nst::ara::controllerFor(region);
        if (controller == nullptr)
            continue;
        auto take = controller->currentFor(region);
        if (take == nullptr || take->source == nullptr
            || take->source != region->getAudioModification()->getAudioSource()
            || ! take->source->isSampleAccessEnabled())
            continue;
        const auto start = region->getStartInAudioModificationSamples();
        const auto end = region->getEndInAudioModificationSamples();
        if (end <= start)
            continue;
        const auto range = nst::ara::renderedRange(*take, {start, end});
        if (range.isEmpty() || !seen.emplace(take->modificationId.toStdString(), range.getStart(),
                                             range.getEnd()).second)
            continue;
        items.push_back({std::move(take), controller, range});
    }
    return items;
}

int Processor::getExportableResultCount() const
{
    return static_cast<int>(collectExportItems().size());
}

juce::Result Processor::exportResults(const juce::File& destination,
                                               bool directoryMode,
                                               juce::StringArray& exportedFiles) const
{
    exportedFiles.clear();
    const auto items = collectExportItems();
    if (items.empty())
        return juce::Result::fail("No processed ARA audio to export");
    if (! directoryMode && items.size() > 1)
        return juce::Result::fail("Select a destination folder for multiple items");
    if (directoryMode && ! destination.isDirectory())
        return juce::Result::fail("Destination folder is unavailable");

    for (size_t index = 0; index < items.size(); ++index)
    {
        const auto file = directoryMode
            ? destination.getNonexistentChildFile(
                "NST_" + juce::String(static_cast<int>(index + 1)).paddedLeft('0', 2),
                ".wav", false)
            : destination.withFileExtension(".wav");
        const auto result = writeItem(*items[index].take, *items[index].controller, items[index].range, file);
        if (result.failed())
            return result;
        exportedFiles.add(file.getFullPathName());
    }
    return juce::Result::ok();
}

