#pragma once
#include <string>

namespace nst::ara
{
// Renderer assignments may change after publishing a take. Resolve the original
// queued identities against the document, without collecting a different track.
template <typename Region, typename Sources>
Region* findQueuedRegion(const Sources& sources, const std::string& sourceId,
                         const std::string& modificationId)
{
    for (auto* source : sources)
        if (source->getPersistentID() == sourceId)
            for (auto* modification : source->getAudioModifications())
                if (modification->getPersistentID() == modificationId)
                    for (auto* region : modification->getPlaybackRegions())
                        return static_cast<Region*>(region);
    return nullptr;
}
}
