#include "RenderJob.h"
#include "TextEncoder.h"
#include "AudioModels.h"
#include "NoiseSchedule.h"
#include <mutex>
#include <cmath>
#include <chrono>
#include <soxr.h>
namespace nst::native {
namespace {
// MLX device/allocator state is shared. Serialize offline jobs across NST instances.
std::timed_mutex engineMutex;
struct Cancelled final : std::exception {};
using Clock=std::chrono::steady_clock;
std::vector<float> readMono(const juce::File& file) {
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> reader(wav.createReaderFor(file.createInputStream().release(),true));
    if(!reader || reader->lengthInSamples<=1 || reader->lengthInSamples>INT_MAX
        || !std::isfinite(reader->sampleRate) || reader->sampleRate<=0) throw std::runtime_error("Invalid source WAV");
    juce::AudioBuffer<float> buffer(static_cast<int>(reader->numChannels),static_cast<int>(reader->lengthInSamples));
    if(!reader->read(&buffer,0,buffer.getNumSamples(),0,true,true)) throw std::runtime_error("Cannot read source WAV");
    std::vector<float> mono(static_cast<size_t>(buffer.getNumSamples()),0.f);
    for(int ch=0;ch<buffer.getNumChannels();++ch) for(int i=0;i<buffer.getNumSamples();++i) mono[static_cast<size_t>(i)]+=buffer.getSample(ch,i)/static_cast<float>(buffer.getNumChannels());
    if(reader->sampleRate!=44100.0) {
        const auto length=static_cast<double>(mono.size())*44100.0/reader->sampleRate;
        if (!std::isfinite(length) || length<2 || length>INT_MAX-1) throw std::runtime_error("Invalid resampled audio length");
        const int count=static_cast<int>(std::llround(length));
        std::vector<float> resampled(static_cast<size_t>(count)+1);
        size_t consumed=0,produced=0;
        const auto io=soxr_io_spec(SOXR_FLOAT32_I,SOXR_FLOAT32_I);
        const auto quality=soxr_quality_spec(SOXR_HQ,0);
        const auto error=soxr_oneshot(reader->sampleRate,44100,1,mono.data(),mono.size(),&consumed,
            resampled.data(),resampled.size(),&produced,&io,&quality,nullptr);
        if(error || consumed!=mono.size())throw std::runtime_error(error?error:"Incomplete resampling");
        if (produced<2) throw std::runtime_error("Resampled audio is too short");
        resampled.resize(produced);
        mono=std::move(resampled);
    }
    for(auto value:mono) if(!std::isfinite(value)) throw std::runtime_error("Non-finite source audio");
    return mono;
}
void writeStereo(const juce::File& file,const std::vector<float>& left,const std::vector<float>& right) {
    if(left.size()!=right.size() || left.empty() || left.size()>INT_MAX) throw std::runtime_error("Invalid render length");
    juce::AudioBuffer<float> buffer(2,static_cast<int>(left.size()));
    for(int i=0;i<buffer.getNumSamples();++i){
        if(!std::isfinite(left[static_cast<size_t>(i)])||!std::isfinite(right[static_cast<size_t>(i)])) throw std::runtime_error("Model produced non-finite audio");
        buffer.setSample(0,i,left[static_cast<size_t>(i)]);buffer.setSample(1,i,right[static_cast<size_t>(i)]);
    }
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream=file.createOutputStream();
    if(!stream) throw std::runtime_error("Cannot create render WAV");
    auto writer=wav.createWriterFor(stream,juce::AudioFormatWriterOptions{}.withSampleRate(44100).withChannelLayout(juce::AudioChannelSet::stereo()).withBitsPerSample(32));
    if(!writer || !writer->writeFromAudioSampleBuffer(buffer,0,buffer.getNumSamples())) throw std::runtime_error("Cannot write render WAV");
}
Tensor guided(const DiT& dit,const Tensor& x,const Tensor& time,const Tensor& cross,const Tensor& global,
              const std::optional<Tensor>& negative,float cfg,float apg) {
    if(cfg==1.f) return dit(x,time,cross,global);
    auto y=dit(mx::concatenate({x,x},0),mx::concatenate({time,time},0),mx::concatenate({cross,*negative},0),mx::concatenate({global,global},0));
    auto parts=mx::split(y,2,0);
    auto sigma=mx::reshape(mx::astype(time,mx::float32),{-1,1,1});
    auto f=mx::astype(x,mx::float32);
    auto conditioned=f-mx::astype(parts[0],mx::float32)*sigma;
    auto unconditioned=f-mx::astype(parts[1],mx::float32)*sigma;
    auto diff=conditioned-unconditioned;
    if(apg>0.f && cfg>1.f) {
        auto norm=mx::sqrt(mx::sum(conditioned*conditioned,std::vector<int>{-2,-1},true));
        auto unit=conditioned/mx::maximum(norm,Tensor(1e-8f));
        auto parallel=mx::sum(diff*unit,std::vector<int>{-2,-1},true)*unit;
        diff=apg>=1.f?diff-parallel:Tensor(apg)*(diff-parallel)+Tensor(1-apg)*diff;
    }
    return mx::astype((f-(conditioned+Tensor(cfg-1)*diff))/sigma,x.dtype());
}
}
RenderJob::RenderJob(RenderRequest request) : worker([this,jobRequest=std::move(request)]() mutable {run(std::move(jobRequest));}) {}
RenderJob::~RenderJob(){cancel();if(worker.joinable())worker.join();}
void RenderJob::run(RenderRequest request) {
    const auto started=Clock::now();
    std::unique_lock<std::timed_mutex> lock(engineMutex,std::defer_lock);
    const auto check=[&]{if(cancelled.load())throw Cancelled();};
    try {
        check();
        if(request.input==request.output)throw std::runtime_error("Render output must differ from input");
        if(!std::isfinite(request.strength) || request.strength<static_cast<float>(minStrength) || request.strength>static_cast<float>(maxStrength)
           || request.steps<1 || request.seedLeft<0 || request.seedLeft>maxSeed || request.seedRight<0 || request.seedRight>maxSeed || request.steps>maxSteps || !std::isfinite(request.cfg) || request.cfg<0.f || request.cfg>4.f
           || !std::isfinite(request.apg) || request.apg<0.f || request.apg>1.f
           || !std::isfinite(request.chunkSeconds) || request.chunkSeconds<=0 || request.chunkSeconds>120
           || !std::isfinite(request.overlapSeconds) || request.overlapSeconds<=0
           || request.chunkSeconds<2*request.overlapSeconds)
            throw std::runtime_error("Invalid render settings");
        while(!lock.try_lock_for(std::chrono::milliseconds(50)))check();
        check();
#if JUCE_WINDOWS
        const auto dtype=mx::float32;
        mx::set_default_device(mx::Device::cpu);
#else
        const bool gpu=mx::is_available(mx::Device::gpu);
        const auto dtype=gpu?mx::float16:mx::float32;
        mx::set_default_device(gpu?mx::Device::gpu:mx::Device::cpu);
#endif
        mx::reset_peak_memory();
        auto source=readMono(request.input);percentage=5;
        const int chunk=static_cast<int>(std::llround(request.chunkSeconds*44100)),overlap=static_cast<int>(std::llround(request.overlapSeconds*44100));
        if(chunk<2*overlap || overlap<=0 || source.size()>INT_MAX)throw std::runtime_error("Invalid chunk settings");
        const int total=static_cast<int>(source.size()),hop=chunk-overlap;
        std::vector<int> starts{0};while(starts.back()+chunk<total)starts.push_back(starts.back()+hop);
        const int passes=request.dual?2:1,partCount=passes*static_cast<int>(starts.size());
        std::vector<std::vector<float>> takes;
        double modelSeconds=0;
        for(int pass=0;pass<passes;++pass){
            std::vector<float> sum(static_cast<size_t>(total),0),weights(static_cast<size_t>(total),0);
            for(size_t index=0;index<starts.size();++index){
                check();const auto partStarted=Clock::now();
                const int start=starts[index],actual=std::min(chunk,total-start),part=pass*static_cast<int>(starts.size())+static_cast<int>(index);
                const auto report=[&](float fraction){percentage=5+static_cast<int>(90*(static_cast<float>(part)+fraction)/static_cast<float>(partCount));};
                std::vector<float> mono(static_cast<size_t>(chunk),0);
                // Match the reference PCM16 intermediate used for audio-to-audio encoding.
                for(int i=0;i<actual;++i)mono[static_cast<size_t>(i)]=std::floor(std::clamp(source[static_cast<size_t>(start+i)],-1.f,32767.f/32768.f)*32768.f)/32768.f;
                Tensor embeds=mx::zeros({1}),mask=mx::zeros({1}),negativeEmbeds=mx::zeros({1}),negativeMask=mx::zeros({1});
                {
                    TextEncoder text(request.weights.getChildFile("t5gemma_f16.npz"),check);check();
                    std::tie(embeds,mask)=text.encode(request.prompt.toStdString());
                    if(request.cfg!=1.f && request.negativePrompt.isNotEmpty())std::tie(negativeEmbeds,negativeMask)=text.encode(request.negativePrompt.toStdString());
                }
                report(.2f);check();mx::clear_cache();
                const int latentCount=static_cast<int>(std::ceil(request.chunkSeconds*44100/4096));
                const int padded=latentCount*4096;
                std::vector<float> stereo(static_cast<size_t>(2*padded),0.f);
                for(int ch=0;ch<2;++ch)std::copy_n(mono.begin(),std::min(chunk,padded),stereo.begin()+ch*padded);
                auto audio=Tensor(stereo.data(),{1,2,padded},mx::float32);
                auto patches=mx::reshape(mx::transpose(mx::reshape(audio,{1,2,padded/256,256}),{0,1,3,2}),{1,512,padded/256});
                Tensor initial=mx::zeros({1});
                {
                    AudioCodec encoder(request.weights.getChildFile("same_l_encoder_f32.npz"),false,check);
                    initial=mx::astype(encoder(patches),dtype);mx::eval(initial);
                }
                report(.3f);check();mx::clear_cache();
                Tensor sampled=mx::zeros({1});
                const uint64_t seed=static_cast<uint64_t>((request.dual && pass==0?request.seedLeft:request.seedRight)+static_cast<int>(index));
                {
                    DiT dit(request.weights.getChildFile("dit_medium_f16.npz"),dtype,check);
                    auto [cross,global]=dit.conditioning(embeds,mask,static_cast<float>(request.chunkSeconds));
                    std::optional<Tensor> negative;
                    if(request.cfg!=1.f)negative=request.negativePrompt.isNotEmpty()?dit.conditioning(negativeEmbeds,negativeMask,static_cast<float>(request.chunkSeconds)).first:mx::zeros_like(cross);
                    auto key=mx::random::key(seed);
                    auto noise=mx::random::normal({1,256,latentCount},dtype,key);
                    sampled=initial*Tensor(1-request.strength,dtype)+noise*Tensor(request.strength,dtype);
                    const auto times=pingpongSchedule(request.steps,request.strength);
                    auto schedule=Tensor(times.data(),{request.steps+1},mx::float32);
                    auto samplerKey=mx::random::key(seed+1);
                    for(int step=0;step<request.steps;++step){
                        check();auto current=mx::take(schedule,step),next=mx::take(schedule,step+1);
                        auto time=current*mx::ones({1},dtype);
                        auto velocity=guided(dit,sampled,time,cross,global,negative,request.cfg,request.apg);
                        auto denoised=sampled-mx::astype(current,dtype)*velocity;
                        if(step<request.steps-1 && next.item<float>()>0){
                            auto keys=mx::random::split(samplerKey);samplerKey=keys.first;
                            auto n=mx::random::normal(sampled.shape(),dtype,keys.second);
                            sampled=mx::astype(Tensor(1.f)-next,dtype)*denoised+mx::astype(next,dtype)*n;
                        }else sampled=denoised;
                        mx::eval(sampled);report(.35f+.48f*static_cast<float>(step+1)/static_cast<float>(request.steps));
                    }
                }
                check();mx::clear_cache();
                Tensor decoded=mx::zeros({1});
                {
                    AudioCodec decoder(request.weights.getChildFile("same_l_decoder_f32.npz"),true,check);
                    auto p=decoder(mx::astype(sampled,mx::float32));
                    decoded=mx::reshape(mx::transpose(mx::reshape(p,{1,2,256,latentCount*16}),{0,1,3,2}),{1,2,padded});mx::eval(decoded);
                }
                auto generated=mx::reshape(sliceAxis(decoded,1,1,2),{1,padded});mx::eval(generated);
                const float* data=generated.data<float>();
                for(int i=0;i<actual;++i){
                    float blend=1;
                    if(index){const int fade=std::min(starts[index-1]+chunk-start,actual);if(i<fade)blend*=fade==1?.001f:.001f+.999f*static_cast<float>(i)/static_cast<float>(fade-1);}
                    if(index+1<starts.size()){const int fade=std::min(start+actual-starts[index+1],actual);if(i>=actual-fade)blend*=fade==1?1.f:1.f-.999f*static_cast<float>(i-(actual-fade))/static_cast<float>(fade-1);}
                    sum[static_cast<size_t>(start+i)]+=data[i]*blend;weights[static_cast<size_t>(start+i)]+=blend;
                }
                modelSeconds+=std::chrono::duration<double>(Clock::now()-partStarted).count();report(1.f);mx::clear_cache();
            }
            for(size_t i=0;i<sum.size();++i)sum[i]/=std::max(weights[i],1e-8f);
            double sourceEnergy=0,takeEnergy=0;
            for(size_t i=0;i<sum.size();++i){sourceEnergy+=double(source[i])*source[i];takeEnergy+=double(sum[i])*sum[i];}
            const double takeRms=std::sqrt(takeEnergy/total);
            if(takeRms>1e-8){const float gain=static_cast<float>(std::min(2.0,.85*std::sqrt(sourceEnergy/total)/takeRms));for(auto& value:sum)value*=gain;}
            takes.push_back(std::move(sum));
        }
        check();writeStereo(request.output,request.dual?takes[0]:source,takes.back());
        const auto wall=std::chrono::duration<double>(Clock::now()-started).count();
        request.log.replaceWithText("NST_RENDER_TIMING MODEL: "+juce::String(modelSeconds,2)+" S | TOTAL: "+juce::String(wall,2)+" S | CHUNKS: "+juce::String(partCount)+" | PEAK MODEL MEMORY: "+juce::String(static_cast<double>(mx::get_peak_memory())/1e9,2)+" GB\n");
        result=0;percentage=100;
    }catch(const Cancelled&){request.log.replaceWithText("Render stopped\n");result=143;}
     catch(const std::exception& e){request.log.replaceWithText(juce::String::fromUTF8(e.what())+"\n");result=1;}
    if(lock.owns_lock())mx::clear_cache();
    finished.store(true);
}
}
