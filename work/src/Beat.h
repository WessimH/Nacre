#pragma once
#include "Music.h"
namespace nacre {
using Grid=std::array<uint16_t,5>;
constexpr int pitches[5]={36,38,39,42,46};
constexpr const wchar_t* tracks[5]={L"Kick",L"Snare",L"Clap",L"Hi-hat",L"Open hat"};
inline Grid beat(Config c, Grid flips={}) {
    auto base=styles[c.style].pattern[(c.bank-1+c.idea)%4];
    Grid mask;
    std::copy_n(base,5,mask.begin());
    if(c.bank>1){
        mask[3]^=1<<(1+2*((c.bank*5+c.idea)%8));
        mask[3]&=~mask[4];
        if(!(c.bank%3)) mask[1]^=1<<(c.idea%2?7:15);
    }
    for(int j=0;j<5;++j) mask[j]^=flips[j];
    return mask;
}
inline int velocity(int lane,int step,int bar,Config c){
    const int base[5]={113,103,87,74,81};
    int accent=lane==3?(step%4==0?5:step%2?-15:-3):0;
    return base[lane]+accent+(bar*7+step*5+lane*3+c.bank+c.idea)%9-4;
}
inline int hitTime(int k,Config c){return k*24+(k%2)*c.swing;}
struct Stroke {
    int time,length,mask,step;
    bool roll;
    int strength(int lane,Config c)const{
        int v=velocity(lane,step%16,step/16,c);
        int feel=((step*29+lane*11+c.bank)%7-3)*c.human/2;
        return std::clamp(v+feel+(roll?-17+(step%4)*4:0),25,126);
    }
};
inline int subdivisions(Config c){return c.fills?2:1;}
inline int startAt(int step,Config c){
    int lean=step%4?((step*13+c.bank*7+c.idea)%7-3)*c.human/5:0;
    return hitTime(step,c)+lean;
}
inline Stroke strokeAt(int index,Config c,Grid grid){
    int step=index/subdivisions(c),bar=step/16,k=step%16;
    int t=startAt(step,c),next=startAt(step+1,c),mid=(t+next)/2;
    bool second=c.fills&&index%2;
    bool last=bar+1==c.bars || !((bar+1)%4);
    int mask=0;
    if(!second)for(int j=0;j<5;j++)mask|=((grid[j]>>k)&1)<<j;
    if(c.fills && last && k>=12){
        // Half-time snare fill or accelerating hat roll at the end of a phrase.
        if(c.fills&1){
            if((!second && k>=13) || (second && k==15))mask|=2;
            if(k==15)mask&=~1;
        }
        if((c.fills&2) && (k>=14 || !second || (c.style==1 && k==13))){
            mask|=8;mask&=~16;
        }
    }
    int length=c.fills?std::max(1,std::min(9,(second?next-mid:mid-t)-1)):std::min(12,next-t-1);
    return {second?mid:t,length,mask,step,second};
}
inline Bytes drumMidi(Config c,Grid grid,Meter meter,int lane=-1){
    Bytes out={'M','T','h','d',0,0,0,6,0,0,0,1,3,192,'M','T','r','k',0,0,0,0};
    int power=0;
    while ((1<<power)<meter.den) ++power;
    out.insert(out.end(),{0,255,88,4,uint8_t(meter.num),uint8_t(power),24,8});
    int last=0;
    auto delta=[&](int t) {
        int now=int(std::lround(t * meter.beats() * 2.5)),n=now-last;last=now;
        int bits=0;
        for(int q=n>>7;q;q>>=7) bits+=7;
        for(;bits>0;bits-=7) out.push_back(128|((n>>bits)&127));
        out.push_back(n&127);
    };
    for(int k=0;k<c.bars*16*subdivisions(c);++k){
        auto stroke=strokeAt(k,c,grid);
        for(int off=0;off<2;++off) for(int j=0;j<5;++j){
            if((lane>=0?j!=lane:bool(c.mutes>>j&1)) || !(stroke.mask>>j&1))continue;
            delta(stroke.time+off*stroke.length);
            out.insert(out.end(),{uint8_t((off?128:144)+(lane<0?9:0)),uint8_t(lane<0?pitches[j]:60),
                uint8_t(off?0:stroke.strength(j,c))});
        }
    }
    delta(c.bars*384);out.insert(out.end(),{255,47,0});
    uint32_t n=uint32_t(out.size()-22);
    for(int i=0;i<4;i++) out[21-i]=uint8_t(n>>(8*i));
    return out;
}

// Synthesise once outside the audio callback. All time constants are in seconds.
struct DrumKit {
    struct Sample {
        std::vector<float> wave;
        int cursor=-1;
        double gain=0;
        void fire(int v){cursor=0;gain=v/127.;}
        double render(){
            if(cursor<0)return 0;
            double out=gain*wave[cursor];
            if(++cursor>=int(wave.size()))cursor=-1;
            return out;
        }
    };
    std::array<Sample,5> samples;
    void prepare(double sr){
        sr=std::clamp(sr,8000.,384000.);
        constexpr double tau=6.28318530718;
        constexpr double times[]={.75,.42,.42,.17,.63};
        for(int j=0;j<5;++j){
            Rng rng{60593u+j*17281u};
            auto& s=samples[j]; s.cursor=-1; s.wave.resize(size_t(sr*times[j]));
            double lp=0,body=0,phase=0;
            for(int i=0;i<int(s.wave.size());++i){
                const double t=i/sr;
                double n=rng.draw(65536)/32768.-1.;
                lp+=(n-lp)*(1.-std::exp(-tau*4700./sr));
                body+=(n-body)*(1.-std::exp(-tau*1150./sr));
                double air=n-lp,sand=lp-body,out=0;
                if(j==0){
                    phase+=tau*(48+121*std::exp(-t*51)+710*std::exp(-t*570))/sr;
                    out=.60*std::tanh(1.7*std::sin(phase)*std::exp(-t*9.2)+.55*n*std::exp(-t*408));
                }else if(j==1){
                    phase+=tau*(184+111*std::exp(-t*79))/sr;
                    out=.32*std::sin(phase)*std::exp(-t*24)+.46*(sand+.58*air)*std::exp(-t*21);
                }else if(j==2){
                    double bursts=std::exp(-t*22);
                    for(double delay:{0.,.009,.019,.027})if(t>=delay)bursts+=.87*std::exp(-(t-delay)*260.);
                    out=.34*(sand+.14*air)*bursts;
                }else{
                    double metal=0;
                    for(double freq:{3251.,4937.,5613.,7297.,8711.})
                        if(freq<sr*.43)metal+=std::sin(tau*freq*t);
                    out=(.29*air+.017*metal)*std::exp(-t*(j==3?66:12))*(j==3?1.:.77);
                }
                out*=std::min(1.,t*3000.)*std::min(1.,(times[j]-t)*110.);
                s.wave[i]=float(out);
            }
        }
    }
    void reset(){for(auto& s:samples) s.cursor=-1;}
    void fire(int j,int v){if(j==3)samples[4].cursor=-1; if(!samples[j].wave.empty())samples[j].fire(v);}
    double render(){double value=0;for(auto& s:samples)value+=s.render();return value;}
};
} // namespace nacre
