#pragma once
#include <JuceHeader.h>
#include <mutex>

namespace nst::ara
{
// Offline rendering must wait for model edits and disk read-ahead. Dropping a
// busy block is acceptable only on the realtime callback, never in an export.
class RenderReadGuard
{
public:
    RenderReadGuard(juce::ReadWriteLock& lockIn, juce::AudioProcessor::Realtime realtime)
        : lock(lockIn)
    {
        if (realtime == juce::AudioProcessor::Realtime::no)
        {
            lock.enterRead();
            locked = true;
        }
        else
            locked = lock.tryEnterRead();
    }
    ~RenderReadGuard() { if (locked) lock.exitRead(); }
    bool isLocked() const noexcept { return locked; }
    RenderReadGuard(const RenderReadGuard&) = delete;
    RenderReadGuard& operator=(const RenderReadGuard&) = delete;
private:
    juce::ReadWriteLock& lock;
    bool locked = false;
};

inline std::unique_lock<std::mutex> lockRenderReaders(
    std::mutex& mutex, juce::AudioProcessor::Realtime realtime)
{
    std::unique_lock<std::mutex> guard(mutex, std::defer_lock);
    if (realtime == juce::AudioProcessor::Realtime::no)
        guard.lock();
    else
        guard.try_lock();
    return guard;
}

// The audio callback must never wait for disk read-ahead; offline rendering must.
inline int sourceReadTimeout(juce::AudioProcessor::Realtime realtime) noexcept
{
    return realtime == juce::AudioProcessor::Realtime::no ? -1 : 0;
}
}
