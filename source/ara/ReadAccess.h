#pragma once
#include <JuceHeader.h>
#include <mutex>

namespace nst::ara
{
// A busy document can cost a realtime block, but offline rendering must wait for it.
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

// JUCE uses -1 for an unlimited read-ahead wait.
inline int sourceReadTimeout(juce::AudioProcessor::Realtime realtime) noexcept
{
    return realtime == juce::AudioProcessor::Realtime::no ? -1 : 0;
}
}
