#pragma once
#include "Compose.h"
#include <cstring>
namespace nacre {
// Standard MIDI files 0 and 1, PPQ timing. Quantise harmonic changes to a
// quarter of a bar, honour running status and ignore percussion channel 10.
inline bool readHarmony(const Bytes& file,Harmony& target){
    if(file.size()<22 || file.size()>4*1024*1024 || memcmp(file.data(),"MThd",4))return false;
    auto u16=[&](size_t i){return int(file[i])*256+file[i+1];};
    auto u32=[&](size_t i){return size_t(u16(i))*65536+u16(i+2);};
    int tracks=u16(10),ppq=u16(12);
    if(u32(4)!=6||u16(8)>1||tracks<1||tracks>256||!ppq||ppq>=32768)return false;
    size_t off=14; int num=4,den=4;int64_t last=0;
    struct Change {int64_t tick;int pitch,delta;};
    std::vector<Change> events;
    for(int tr=0;tr<tracks;tr++){
        if(off+8>file.size() || memcmp(file.data()+off,"MTrk",4))return false;
        size_t end=off+8+u32(off+4);off+=8;
        if(end>file.size())return false;
        auto vlq=[&](){
            int n=0;
            for(int j=0;j<4 && off<end;j++){
                int k=file[off++];n=n*128+(k&127);if(k<128)return n;
            }
            return -1;
        };
        int status=0;int64_t tick=0;
        while(off<end){
            int dt=vlq();if(dt<0||off>=end)return false;
            tick+=dt;
            if(file[off]>=128)status=file[off++];
            if(status==0xff||status==0xf0||status==0xf7){
                if(off>=end)return false;
                int type=status==0xff?file[off++]:-1;
                int size=vlq();if(size<0||off+size>end)return false;
                if(type==0x58 && tick==0 && size>=2 && file[off] && file[off+1]<6){
                    num=file[off];den=1<<file[off+1];
                }
                off+=size;status=0;continue;
            }
            if(status<128||status>=240)return false;
            int kind=status>>4,len=(kind==12||kind==13)?1:2;
            if(off+len>end||file[off]>=128||(len==2&&file[off+1]>=128))return false;
            if((kind==8||kind==9)&&(status&15)!=9){
                if(events.size()>=65536)return false;
                events.push_back({tick,file[off],kind==9&&file[off+1]?1:-1});
                last=std::max(last,tick);
            }
            off+=len;
        }
    }
    if(events.empty())return false;
    std::stable_sort(events.begin(),events.end(),[](auto a,auto b){return a.tick<b.tick;});
    Harmony h;
    double step=double(ppq)*num/den;
    h.beats=int(std::clamp(std::ceil(last/(step*4)),1.,64.))*4;
    int held[128]{},first=-1;size_t j=0;
    for(int i=0;i<h.beats;i++){
        while(j<events.size() && events[j].tick<=(i+.095)*step){
            auto e=events[j++];held[e.pitch]=std::max(0,held[e.pitch]+e.delta);
        }
        for(int p=0;p<128;p++)if(held[p]){
            if(!h.mask[i])h.bass[i]=p%12;
            h.mask[i]|=1<<(p%12);
        }
        if(!h.mask[i]&&i){h.mask[i]=h.mask[i-1];h.bass[i]=h.bass[i-1];}
        if(h.mask[i]&&first<0)first=i;
    }
    if(first<0)return false;
    for(int i=0;i<first;i++){h.mask[i]=h.mask[first];h.bass[i]=h.bass[first];}
    target=h;return true;
}
}
