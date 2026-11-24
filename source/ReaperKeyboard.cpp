#include "ReaperKeyboard.h"
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wshadow-field-in-constructor"
#endif
#include <juce_audio_processors_headless/format_types/VST3_SDK/pluginterfaces/base/funknown.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
#include <array>
#include <cstring>

namespace
{
// ABI from Cockos' reaper_vst3_interfaces.h (IReaperHostApplication).
class ReaperHost : public Steinberg::FUnknown
{
public:
    virtual void* PLUGIN_API getReaperApi(Steinberg::CStringA) = 0;
    virtual void* PLUGIN_API getReaperParent(Steinberg::uint32) = 0;
    virtual void* PLUGIN_API reaperExtended(Steinberg::uint32, void*, void*, void*) = 0;
};
}

struct ReaperKeyboard::State
{
    ReaperHost* host = nullptr;
    void* owner = nullptr;
    int fx = -1;
    bool take = false;
    std::array<unsigned char, 16> guid {};

    template <typename Fn> Fn api(const char* name) const
    {
        return host != nullptr ? reinterpret_cast<Fn>(host->getReaperApi(name)) : nullptr;
    }

    using GetConfig = bool (*)(void*, int, const char*, char*, int);
    using SetConfig = bool (*)(void*, int, const char*, const char*);
    using GetGuid = const void* (*)(void*, int);

    void restore()
    {
        if (owner == nullptr)
            return;
        const auto validate = api<bool (*)(void*, void*, const char*)>("ValidatePtr2");
        const auto getGuid = api<GetGuid>(take ? "TakeFX_GetFXGUID" : "TrackFX_GetFXGUID");
        const auto set = api<SetConfig>(take ? "TakeFX_SetNamedConfigParm" : "TrackFX_SetNamedConfigParm");
        if (validate != nullptr && getGuid != nullptr && set != nullptr
            && validate(host->getReaperParent(3), owner, take ? "MediaItem_Take*" : "MediaTrack*"))
            if (const auto* currentGuid = getGuid(owner, fx))
                if (std::memcmp(currentGuid, guid.data(), guid.size()) == 0)
                    set(owner, fx, "want_all_kb", "0");
        owner = nullptr;
    }

    void enable()
    {
        if (host == nullptr || owner != nullptr)
            return;
        const auto focused = api<bool (*)(int, int*, int*, int*, int*, int*)>("GetTouchedOrFocusedFX");
        const auto getTrack = api<void* (*)(void*, int)>("GetTrack");
        const auto getMaster = api<void* (*)(void*)>("GetMasterTrack");
        if (focused == nullptr || getTrack == nullptr || getMaster == nullptr)
            return;
        int trackIndex = -1, itemIndex = -1, takeIndex = -1, fxIndex = -1, focusState = 0;
        if (! focused(1, &trackIndex, &itemIndex, &takeIndex, &fxIndex, &focusState)
            || focusState != 0 || fxIndex < 0)
            return;
        auto* project = host->getReaperParent(3);
        auto* track = trackIndex < 0 ? getMaster(project) : getTrack(project, trackIndex);
        void* target = track;
        const bool isTake = itemIndex >= 0;
        if (isTake)
        {
            const auto getItem = api<void* (*)(void*, int)>("GetTrackMediaItem");
            const auto getTake = api<void* (*)(void*, int)>("GetMediaItemTake");
            if (track == nullptr || getItem == nullptr || getTake == nullptr)
                return;
            auto* item = getItem(track, itemIndex);
            target = item != nullptr ? getTake(item, takeIndex) : nullptr;
        }
        // Limit changes to this plug-in's own track/take, including container FX.
        if (target == nullptr || target != host->getReaperParent(isTake ? 2 : 1))
            return;
        const auto get = api<GetConfig>(isTake ? "TakeFX_GetNamedConfigParm" : "TrackFX_GetNamedConfigParm");
        const auto set = api<SetConfig>(isTake ? "TakeFX_SetNamedConfigParm" : "TrackFX_SetNamedConfigParm");
        const auto getGuid = api<GetGuid>(isTake ? "TakeFX_GetFXGUID" : "TrackFX_GetFXGUID");
        char previous[16] {};
        if (get == nullptr || set == nullptr || getGuid == nullptr
            || ! get(target, fxIndex, "want_all_kb", previous, sizeof(previous))
            || juce::String(previous).getIntValue() != 0)
            return;
        const auto* currentGuid = getGuid(target, fxIndex);
        if (currentGuid == nullptr)
            return;
        std::memcpy(guid.data(), currentGuid, guid.size());
        if (set(target, fxIndex, "want_all_kb", "1"))
        {
            owner = target;
            fx = fxIndex;
            take = isTake;
        }
    }
};

ReaperKeyboard::ReaperKeyboard() : state(std::make_unique<State>()) {}

ReaperKeyboard::~ReaperKeyboard()
{
    state->restore();
    if (state->host != nullptr)
        state->host->release();
}

void ReaperKeyboard::setIHostApplication(Steinberg::FUnknown* application)
{
    state->restore();
    if (state->host != nullptr)
        state->host->release();
    state->host = nullptr;
    if (application == nullptr)
        return;
    const Steinberg::FUID iid(0x79655E36, 0x77EE4267, 0xA573FEF7, 0x4912C27C);
    void* result = nullptr;
    if (application->queryInterface(iid.toTUID(), &result) == Steinberg::kResultOk)
        state->host = static_cast<ReaperHost*>(result);
}

void ReaperKeyboard::setTextEditing(bool editing)
{
    if (editing)
        state->enable();
    else
        state->restore();
}
