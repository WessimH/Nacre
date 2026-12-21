#pragma once
#include "Beat.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <limits>

namespace nacre {
struct Frame { float l=0,r=0; };
struct Clip {
    inline static std::atomic<uint64_t> nextId{1};
    const uint64_t id=nextId.fetch_add(1,std::memory_order_relaxed);
    int rate=48000;
    std::wstring name;
    std::vector<Frame> frames;
    std::array<float,44> peaks{};
    void analyse() {
        float largest=.00001f;
        for(size_t i=0;i<frames.size();i++){
            auto& p=peaks[i*peaks.size()/frames.size()];
            p=std::max({p,std::abs(frames[i].l),std::abs(frames[i].r)});
            largest=std::max(largest,p);
        }
        for(auto& p:peaks)p=std::sqrt(p/largest);
    }
};
using Source=std::shared_ptr<const Clip>;
using Sources=std::array<Source,5>;
constexpr size_t MaxFile=16*1024*1024;
constexpr size_t MaxSeconds=12;
constexpr uint32_t MaxRate=192000;
constexpr size_t MaxKit=5*(MaxRate*MaxSeconds*sizeof(Frame)+1024)+1000;
inline uint32_t u32(const uint8_t* d){uint32_t v;std::memcpy(&v,d,4);return v;}
inline uint16_t u16(const uint8_t* d){uint16_t v;std::memcpy(&v,d,2);return v;}
inline bool readBytes(const std::filesystem::path& path,Bytes& bytes,size_t limit) {
    std::ifstream f(path,std::ios::binary|std::ios::ate);
    if(!f)return false;
    auto size=f.tellg();
    if(size<12 || size>std::streamoff(limit))return false;
    bytes.resize(size_t(size));f.seekg(0);
    return bool(f.read(reinterpret_cast<char*>(bytes.data()),size));
}
inline Source decodeWav(const Bytes& data, std::wstring name, std::wstring& why){
    why=L"WAV illisible ou incomplet. Le son précédent reste chargé.";
    if(data.size()<44 || data.size()>MaxFile || memcmp(data.data(),"RIFF",4) ||
       memcmp(data.data()+8,"WAVE",4))return {};
    const uint8_t* fmt=nullptr;const uint8_t* pcm=nullptr;
    size_t flen=0,bytes=0;
    for(size_t i=12;i+8<=data.size();){
        auto* p=data.data()+i;
        size_t n=u32(p+4);
        if(n>data.size()-i-8)return {};
        if(!memcmp(p,"fmt ",4)){fmt=p+8;flen=n;}
        if(!memcmp(p,"data",4)){pcm=p+8;bytes=n;}
        i+=8+n+(n&1);
    }
    if(!fmt||flen<16||!pcm||!bytes)return {};
    int type=u16(fmt),ch=u16(fmt+2),align=u16(fmt+12),bits=u16(fmt+14);
    uint32_t rate=u32(fmt+4);
    if(type==65534 && flen>=40 && u16(fmt+16)>=22)type=u16(fmt+24);
    if(ch<1 || ch>2 || rate<8000 || rate>MaxRate || 
       !((type==1&&(bits==8||bits==16||bits==24||bits==32)) || (type==3 && bits==32)) ||
       !align || align!=ch*(bits/8) || bytes%align){
        why=L"Utilise un WAV mono ou stéréo, PCM 8/16/24/32 bits ou flottant 32 bits.";
        return {};
    }
    size_t n=bytes/align;
    if(n>rate*MaxSeconds){why=L"Sample trop long. Choisis un WAV de 12 secondes maximum.";return {};}
    auto sample=[&](const uint8_t* p)->float{
        if(type==3){float x;memcpy(&x,p,4);return std::isfinite(x)?std::clamp(x,-1.f,1.f):0.f;}
        if(bits==8)return (p[0]-128)/128.f;
        if(bits==16)return int16_t(u16(p))/32768.f;
        if(bits==24)return int32_t((uint32_t(p[0])<<8)|(uint32_t(p[1])<<16)|(uint32_t(p[2])<<24))/2147483648.f;
        return int32_t(u32(p))/2147483648.f;
    };
    auto clip=std::make_shared<Clip>();
    clip->rate=rate;clip->name=name.substr(0,200);clip->frames.resize(n);
    for(size_t i=0;i<n;++i){
        auto p=pcm+align*i;
        float l=sample(p);
        clip->frames[i]={l,ch==2?sample(p+bits/8):l};
    }
    clip->analyse();why.clear();return clip;
}
inline Source loadWav(const std::filesystem::path& path,std::wstring& why){
    Bytes bytes;
    if(!readBytes(path,bytes,MaxFile)){why=L"Fichier inaccessible ou trop grand. Maximum 16 Mo par WAV.";return {};}
    return decodeWav(bytes,path.filename().wstring(),why);
}
inline const Sources& stockKit(){
    static const Sources data=[](){
        Sources sources;
        DrumKit synth;synth.prepare(48000);
        const wchar_t* names[]={L"Sub 01",L"Snap 02",L"Air 03",L"Tick 04",L"Wash 05"};
        for(int i=0;i<5;i++){
            auto c=std::make_shared<Clip>();c->name=names[i];
            c->frames.reserve(synth.samples[i].wave.size());
            for(float v:synth.samples[i].wave)c->frames.push_back({v,v});
            c->analyse();sources[i]=c;
        }
        return sources;
    }();
    return data;
}
struct Kit {
    Sources clips=stockKit();
    std::array<int,5> gain{100,100,100,100,100};
    std::array<int,5> tune{};
    int solo=-1;
    bool muted(Config c,int j)const{return solo>=0?solo!=j:bool(c.mutes>>j&1);}
    Config forMidi(Config c)const{if(solo>=0)c.mutes=31^(1<<solo);return c;}
};
using KitPtr=std::shared_ptr<const Kit>;
// Single playback reader. Reclaim samples on the publishing thread, outside process().
template<typename T> class SnapshotStore {
    using Ptr=std::shared_ptr<const T>;
    std::mutex guard;
    Ptr current=std::make_shared<T>(),held;
    std::atomic<const T*> published{current.get()},reading{nullptr};
public:
    Ptr snapshot(){std::lock_guard<std::mutex> lock(guard);return current;}
    void publish(Ptr next) {
        std::lock_guard<std::mutex> lock(guard);
        auto old=std::move(current);current=std::move(next);published.store(current.get());
        auto r=reading.load();
        if(r==old.get())held=std::move(old);
        else if(r!=held.get())held.reset();
    }
    const T* acquire()noexcept {
        const T* k;
        do { k=published.load();reading.store(k); }while(k!=published.load());
        return k;
    }
    void release()noexcept {reading.store(nullptr);}
};

using KitStore=SnapshotStore<Kit>;
inline Bytes saveKit(const Kit& kit) {
    Bytes out={'N','K','I','T',1,uint8_t(kit.solo+1)};
    auto write=[&](const void* block,size_t size){
        auto first=static_cast<const uint8_t*>(block);
        out.insert(out.end(),first,first+size);
    };
    auto scalar=[&](uint32_t n){write(&n,sizeof n);};
    for(int j=0;j<5;++j){
        const auto& clip=*kit.clips[j];
        out.push_back(uint8_t(kit.gain[j]));out.push_back(uint8_t(kit.tune[j]+12));
        if(kit.clips[j]==stockKit()[j]){scalar(0);continue;}
        scalar(uint32_t(clip.frames.size()));scalar(clip.rate);scalar(uint32_t(clip.name.size()));
        write(clip.name.data(),clip.name.size()*sizeof(wchar_t));
        write(clip.frames.data(),clip.frames.size()*sizeof(Frame));
    }
    return out;
}
inline KitPtr restoreKit(const Bytes& bytes){
    if(bytes.size()<36 || bytes.size()>MaxKit || memcmp(bytes.data(),"NKIT",4) || bytes[4]!=1 || bytes[5]>5)return {};
    auto kit=std::make_shared<Kit>();kit->solo=bytes[5]-1;
    size_t pos=6;
    for(int j=0;j<5;++j){
        if(pos+6>bytes.size())return {};
        kit->gain[j]=bytes[pos++];kit->tune[j]=bytes[pos++]-12;
        if(kit->gain[j]>125 || kit->tune[j]>12)return {};
        size_t count=u32(bytes.data()+pos);pos+=4;
        if(!count)continue;
        if(pos+8>bytes.size())return {};
        uint32_t rate=u32(bytes.data()+pos),len=u32(bytes.data()+pos+4);pos+=8;
        if(rate<8000 || rate>MaxRate || count>rate*MaxSeconds || len>200 ||
            pos+len*sizeof(wchar_t)+count*sizeof(Frame)>bytes.size())return {};
        auto clip=std::make_shared<Clip>();clip->name.resize(len);clip->rate=rate;
        memcpy(clip->name.data(),bytes.data()+pos,len*sizeof(wchar_t));pos+=len*sizeof(wchar_t);
        clip->frames.resize(count);
        memcpy(clip->frames.data(),bytes.data()+pos,count*sizeof(Frame));pos+=count*sizeof(Frame);
        for(auto f:clip->frames)if(!std::isfinite(f.l)||!std::isfinite(f.r)||std::abs(f.l)>1.01f||std::abs(f.r)>1.01f)return {};
        clip->analyse();kit->clips[j]=clip;
    }
    return pos==bytes.size()?kit:KitPtr{};
}
inline float ceiling(double x){
    return float(std::abs(x)>.86?std::copysign(.86+.13*std::tanh((std::abs(x)-.86)/.13),x):x);
}
struct Player {
    struct Pad {
        const Clip* clip=nullptr;
        uint64_t id=0;
        double pos=-1,step=0,level=0,tailL=0,tailR=0,prevL=0,prevR=0;
        bool preview=false;
        void cut(){tailL=prevL;tailR=prevR;pos=-1;}
    };
    Pad pads[5];
    double sr=48000,fade=.98;
    void reset(){for(auto& pad:pads)pad=Pad{};}
    void sync(const Kit& kit,double sampleRate){
        if(sampleRate!=sr){sr=sampleRate;fade=std::exp(-1300./sr);}
        for(int j=0;j<5;++j){
            auto& pad=pads[j];
            if(pad.id!=kit.clips[j]->id){pad.cut();pad.clip=kit.clips[j].get();pad.id=pad.clip->id;}
            pad.step=(pad.clip->rate/sr)*std::exp2(kit.tune[j]/12.);
        }
    }
    void fire(int j,int v,bool preview=false){
        if(j==3)pads[4].cut();
        auto& pad=pads[j];pad.cut();pad.pos=0;pad.level=v/127.;pad.preview=preview;
    }
    Frame render(Config c,const Kit& kit){
        double left=0,right=0;
        for(int j=0;j<5;++j){
            auto& pad=pads[j];
            if(pad.pos<0 && !pad.tailL && !pad.tailR)continue;
            double l=pad.tailL,r=pad.tailR;
            pad.tailL=std::abs(l)<.00001?0:l*fade;pad.tailR=std::abs(r)<.00001?0:r*fade;
            if(pad.pos>=0){
                const auto& v=pad.clip->frames;
                size_t i=size_t(pad.pos);
                auto a=v[i],b=v[std::min(i+1,v.size()-1)];
                double f=pad.pos-i,gain=pad.level*std::min(1.,(v.size()-pad.pos)/32.);
                l+=(a.l+(b.l-a.l)*f)*gain;r+=(a.r+(b.r-a.r)*f)*gain;
                pad.pos+=pad.step;
                if(pad.pos>=v.size())pad.pos=-1;
            }
            pad.prevL=l;pad.prevR=r;
            if(pad.preview || !kit.muted(c,j)){
                double gain=kit.gain[j]*.01;
                left+=l*gain;right+=r*gain;
            }
        }
        return {ceiling(left*c.level*.104),ceiling(right*c.level*.104)};
    }
};
// Exact-length stereo 24-bit drum bounce, using the same sampler as live playback.
inline Bytes bounce(Config c, Grid grid, const Kit& kit,Meter meter,double bpm,int lane=-1) {
    constexpr int sr=48000;
    if(!std::isfinite(bpm)||bpm<1)return {};
    const double perTick=sr*60.*meter.beats()/(384.*bpm);
    const double length=384.*c.bars*perTick;
    if(length>sr*180. || length<1)return {};
    size_t count=size_t(std::llround(length));
    Bytes data(44+count*6);
    auto put=[&](int i,uint32_t n,int size=4){memcpy(data.data()+i,&n,size);};
    memcpy(data.data(),"RIFF",4);put(4,uint32_t(data.size()-8));memcpy(data.data()+8,"WAVEfmt ",8);
    put(16,16);put(20,1,2);put(22,2,2);put(24,sr);put(28,sr*6);put(32,6,2);put(34,24,2);
    memcpy(data.data()+36,"data",4);put(40,uint32_t(count*6));
    Player player;player.sync(kit,sr);
    int k=0;auto stroke=strokeAt(0,c,grid);
    Kit mix=kit;if(lane>=0)mix.solo=lane;
    for(size_t i=0;i<count;i++){
        while(k<c.bars*16*subdivisions(c) && i>=size_t(std::llround(stroke.time*perTick))){
            for(int j=0;j<5;++j)if((lane>=0||!kit.muted(c,j))&&(stroke.mask>>j&1))player.fire(j,stroke.strength(j,c));
            stroke=strokeAt(++k,c,grid);
        }
        Frame s=player.render(c,mix);
        double fade=std::min(1.,(count-i)/96.);
        put(44+int(i)*6,uint32_t(int32_t(std::round(s.l*8388607.*fade))),3);
        put(47+int(i)*6,uint32_t(int32_t(std::round(s.r*8388607.*fade))),3);
    }
    return data;
}
} // namespace nacre
