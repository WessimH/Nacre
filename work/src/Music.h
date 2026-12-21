#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include <array>
namespace nacre {
#include "Tables.h"
constexpr const wchar_t* keys[] = {L"C",L"C#",L"D",L"D#",L"E",L"F",L"F#",L"G",L"G#",L"A",L"A#",L"B"};
inline std::wstring keyName(int p) { return keys[p%12] + std::to_wstring(p/12); }
struct Config {
    int root=60, follow=1, scale=0, mood=0, bars=4, density=3, swing=2, bank=1, idea=0, sound=1;
    int style=0, drums=0, melody=1, level=7, mutes=0;
    int human=0, fills=0;
    Config asMode(bool drum)const{
        auto c=*this;c.drums=drum;c.melody=!drum;return c;
    }
    uint64_t pack() const {
        return uint64_t(root) | uint64_t(follow)<<7 | uint64_t(scale)<<8 | uint64_t(mood)<<12
           | uint64_t(bars-1)<<15 | uint64_t(density-1)<<21 | uint64_t(swing)<<24
           | uint64_t(bank)<<28 | uint64_t(idea)<<42 | uint64_t(sound)<<44
           | uint64_t(style)<<45 | uint64_t(drums)<<48 | uint64_t(melody)<<49
           | uint64_t(level)<<50 | uint64_t(mutes)<<54 | uint64_t(human)<<59 | uint64_t(fills)<<62;
    }
    static Config read(uint64_t u) {
        return {int(u&127),int((u>>7)&1),int((u>>8)&15),int((u>>12)&7)%6,
           int((u>>15)&63)+1,int((u>>21)&7)%5+1,int((u>>24)&15)%11,
           std::clamp(int((u>>28)&16383),1,9999),int((u>>42)&3),int((u>>44)&1),
           int((u>>45)&7)%6,int((u>>48)&1),int((u>>49)&1),int((u>>50)&15)%11,int((u>>54)&31),int((u>>59)&7)%6,int(u>>62)};
    }
};
struct Rng {
    uint32_t x;
    int draw(int n) { x = x*1664525u+1013904223u; return (x >> 8) % n; }
};
struct Note { int time, length, pitch, velocity, glide=0; };
struct Phrase {
    std::array<Note,64*12> notes{};
    int count=0;
    int ticks=0;
    void generate(Config c) {
        const Scale& s=scales[c.scale];
        const Mood& m=moods[c.mood];
        const uint32_t base=c.bank*2654435761u + c.mood*98407u;
        uint32_t seed=base + c.idea*2233781u;
        Rng theme{seed};
        int pattern=(Rng{base}.draw(4)+c.idea)%4;
        int start=theme.draw(6), lift=theme.draw(3);
        int turns[12];
        for (auto& i:turns) i=theme.draw(5)-2;
        count=0;
        ticks=c.bars*384;
        for(int bar=0;bar<c.bars;++bar) {
            int part=bar%4, response=part%2;
            bool ending=bar==c.bars-1;
            Rng rng{seed+response*71491u+(bar/4)*631u};
            auto steps=m.steps[(pattern+response*(1+rng.draw(3)))%4];
            int hits=std::clamp(m.count+(c.density-3)*2+rng.draw(3)-1-int(ending && c.bars>1),c.bars==1?4:3,12);
            int slots[12],times[13];
            for(int i=0;i<hits;++i) slots[i]=steps[i]<='9'?steps[i]-'0':steps[i]-'a'+10;
            std::sort(slots,slots+hits);
            for(int i=0;i<hits;++i) times[i]=slots[i]*24+(slots[i]%2)*c.swing;
            times[hits]=384;
            int prev=0,earlier=-100;
            for(int i=0;i<hits;++i){
                int slot=slots[i],idx=(i+start+3*response)%12;
                int degree=m.contour[idx]+(slot%4?turns[idx]:0);
                if(part==2 && i>=hits/2) degree+=1+lift;
                if((bar/4)%2 && i<hits/2) degree+=2;
                if(i==0){const int first[]={0,2+lift,0,4}; degree=first[part];}
                else if((c.scale<=1 || c.scale==15) && !part) {
                    if(i==1) degree=(!(c.idea%2) && hits>4)?1:2;
                    if(i==2) degree=(!(c.idea%2) && hits>4)?2:1;
                }
                if(i && std::abs(degree-prev)>4) degree=prev+(degree>prev?3:-3);
                if(ending || part==3) {
                    if(i==hits-2 && (hits>4 || c.bars>1)) degree=prev>=0?1:-1;
                    if(i==hits-1) degree=0;
                } else if(i==hits-1 && response) degree=2+lift;
                if(i>=2 && degree==prev && prev==earlier && i<hits-1) degree+=degree<4?1:-1;
                if(i && i<hits-1 && std::abs(degree-prev)==4 && c.mood!=2) degree=prev+(degree>prev?2:-2);
                earlier=prev;prev=degree;
                const int ix=(degree%s.n+s.n)%s.n;
                int pitch=c.root+12*((degree-ix)/s.n)+s.notes[ix];
                while(pitch>127) pitch-=12;
                while(pitch<0) pitch+=12;
                int strength=!(slot%4)?11:(!(slot%2)?3:-6);
                int vel=m.accent+strength+rng.draw(13)-6;
                int duration=(times[i+1]-times[i])*(m.gate+rng.draw(9)-4)/100;
                if(ending && i==hits-1) duration=384-times[i];
                notes[count++]={bar*384+times[i],duration,pitch,vel};
            }
        }
    }
};
struct Meter {
    int num=4,den=4;
    double beats() const { return 4.*num/den; }
    static Meter decode(int code) {return {code>>8,code&255};}
    int encode() const {return num*256+den;}
};
using Bytes=std::vector<uint8_t>;
inline Bytes midi(const Phrase& phrase, Meter meter) {
    // Format 0. No tempo event so that importing a phrase never overrides the DAW tempo.
    Bytes out={'M','T','h','d',0,0,0,6,0,0,0,1,3,192,'M','T','r','k',0,0,0,0};
    int power=0;
    while ((1<<power)<meter.den) ++power;
    out.insert(out.end(),{0,255,88,4,uint8_t(meter.num),uint8_t(power),24,8});
    auto delta=[&](int n) {
        int bits=0;
        for(int q=n>>7;q;q>>=7) bits+=7;
        for(;bits>0;bits-=7) out.push_back(128|((n>>bits)&127));
        out.push_back(n&127);
    };
    struct EventPoint { int time, status, pitch, vel; };
    std::vector<EventPoint> points;
    auto tick=[&](int t) { return int(std::lround(t * meter.beats() * 2.5)); };
    for(int i=0;i<phrase.count;++i){
        const auto& note=phrase.notes[i];
        int t=tick(note.time),end=tick(note.time+note.length);
        points.push_back({t,144,note.pitch,note.velocity});
        points.push_back({std::min(tick(phrase.ticks),std::max(t+1,end)),128,note.pitch,0});
    }
    std::stable_sort(points.begin(),points.end(),[](auto a,auto b){
        return a.time!=b.time?a.time<b.time:a.status<b.status;
    });
    int last=0;
    for(auto e:points){
        delta(e.time-last);
        out.insert(out.end(),{uint8_t(e.status),uint8_t(e.pitch),uint8_t(e.vel)});
        last=e.time;
    }
    delta(tick(phrase.ticks)-last);
    out.insert(out.end(),{255,47,0});
    uint32_t n=uint32_t(out.size()-22);
    for(int i=0;i<4;i++) out[21-i]=uint8_t(n>>(8*i));
    return out;
}
} // namespace nacre
