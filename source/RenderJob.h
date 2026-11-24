#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include "RenderLimits.h"
#include <atomic>
#include <thread>
namespace nst::native {
struct RenderRequest {
    juce::File input,output,weights,log;
    float strength=0.3f,cfg=1.f,apg=1.f;
    int steps=8,seedLeft=0,seedRight=0;
    bool dual=false;
    juce::String prompt,negativePrompt;
    double chunkSeconds=10.0,overlapSeconds=1.0;
};
class RenderJob {
public:
    explicit RenderJob(RenderRequest);
    ~RenderJob();
    void cancel() { cancelled=true; }
    bool isFinished() const { return finished.load(); }
    int progress() const { return percentage.load(); }
    int exitCode() const { return result.load(); }
private:
    void run(RenderRequest);
    std::atomic<bool> cancelled{false},finished{false};
    std::atomic<int> percentage{0},result{1};
    std::thread worker;
};
}
