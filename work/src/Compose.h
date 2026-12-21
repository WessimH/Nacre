#pragma once
#include "Music.h"
namespace nacre {
enum Part { Lead, Topline, Chords, Counter, Sub };
constexpr const wchar_t* partNames[]={L"Mélodie",L"Topline",L"Accords",L"Contre-mélo",L"808"};
struct Harmony {
    // One chord per quarter of a bar, repeated at the source length.
    int beats=0;
    int mask[256]{},bass[256]{};
    bool valid()const{
        if(beats<0||beats>256)return false;
        for(int i=0;i<beats;i++)if(mask[i]<1||mask[i]>4095||bass[i]<0||bass[i]>11||!(mask[i]>>bass[i]&1))return false;
        return true;
    }
};
struct Plan {
    int part=0,lock=0,first=0,last=63,slides=1,anchor=60;
    Harmony chords;
    Phrase frozen;
    bool clipped(int bars)const{return first>0||last<bars-1;}
    void clear(){first=0;last=63;lock=0;frozen.count=0;}
    bool valid()const{
        if(part<0||part>4||lock<0||lock>2||first<0||first>last||last>63||anchor<0||anchor>127||
            slides<0||slides>1||!chords.valid()||frozen.count<0||frozen.count>768)return false;
        int prev=0,num=0;
        for(int i=0;i<frozen.count;i++){
            auto n=frozen.notes[i];
            if(n.time<prev||n.time>=64*384||n.length<1||n.length>384-n.time%384||
              n.pitch<0||n.pitch>127||n.velocity<1||n.velocity>127||n.glide<0||n.glide>24)return false;
            if(n.time/384!=prev/384)num=0;
            if(++num>12)return false;
            prev=n.time;
        }
        return true;
    }
};
inline int fold(int n){while(n>127)n-=12;while(n<0)n+=12;return n;}
inline int pitchFor(Config c,int degree){
    auto& scale=scales[c.scale];
    int d=(degree%scale.n+scale.n)%scale.n;
    return fold(c.root+scale.notes[d]+12*((degree-d)/scale.n));
}
inline int closestTone(int target,int mask,int up){
    for(int k=0;k<12;k++)for(int dir:{up,-up}){
        int p=target+dir*k;
        if(p>=0 && p<=127 && (mask>>(p%12)&1))return p;
    }
    return target;
}
inline uint32_t themeSeed(Config c){return c.bank*2654435761u+c.idea*2233781u+c.mood*98407u;}
inline void natural(Phrase& result,Config c,bool vocal){
    // A, reply, A', cadence. Rests and stresses are part of the motif.
    constexpr int grooves[][10]={
        {0,3,6,8,11,14,2,7,10,13},{0,2,5,8,10,13,7,12,4,15},
        {0,4,7,10,12,14,3,6,9,15},{0,3,5,7,10,12,2,9,13,15},
        {0,2,4,6,9,12,3,7,11,14},{0,4,6,9,11,14,2,5,8,13},
        {0,3,6,10,13,15,2,5,8,12},{0,2,5,8,11,14,3,7,10,13}
    };
    constexpr int lines[][10]={
        {0,1,2,2,1,0,-1,0,1,0},{0,0,2,3,4,3,1,0,-1,0},
        {0,2,3,2,0,-1,-2,0,1,2},{0,-1,0,2,1,3,4,3,2,0},
        {0,1,0,-1,0,2,3,4,2,1},{0,2,4,3,2,2,0,1,0,-1},
        {0,0,1,3,4,5,3,2,1,2},{0,3,2,1,2,0,-1,0,2,1}
    };
    const auto& mood=moods[c.mood];uint32_t seed=themeSeed(c);
    Rng theme{seed};int line=(theme.draw(8)+c.mood)%8;
    int pattern=(Rng{seed-c.idea*2233781u}.draw(8)+c.idea*3)%8;
    int reach=theme.draw(3)+2;
    result.count=0;result.ticks=c.bars*384;
    for(int bar=0;bar<c.bars;bar++){
        bool reply=bar%2,close=bar%4==3||bar==c.bars-1;
        Rng r{seed+(bar%2)*91967u+uint32_t(bar/4)*631u};
        int shape=(pattern+(reply?1+r.draw(6):0))%8;
        int hits=std::clamp(mood.count+c.density-3-(vocal?1:0)+r.draw(3)-1-int(close),3,vocal?7:10);
        int slots[10];std::copy_n(grooves[shape],hits,slots);
        std::sort(slots,slots+hits);
        // A pickup after a breath, a shorter response, a long end vowel.
        if(reply && slots[1]>=3)slots[0]=(vocal?2:1);
        if((reply || vocal) && hits>3 && slots[hits-1]>=13)--hits;
        int time[11],pitch[10],vel[10];time[hits]=384;
        Rng player{seed+bar*7919u+0xba8d21u};
        int pocket=player.draw(3)-1+(c.mood==5);
        for(int i=0;i<hits;i++){
            int k=slots[i],d=lines[line][i];
            if(reply)d=reach-d;
            if(bar%4==2 && i>=hits/2)d+=1+int(reach==4);
            if((bar/4)%2 && !reply)d+=2;
            if(close && i==hits-2 && hits>3)d=(reach>2?1:-1);
            if(close && i==hits-1)d=((c.idea+bar/4)%3==1?2:0);
            if(!bar&&!i)d=0;
            pitch[i]=pitchFor(c,d);
            int lean=(pocket+(i+1==hits?1:0)+player.draw(3)-1)*c.human/3;
            time[i]=k*24+(k%2)*c.swing+(k?lean:0);
            if(i)time[i]=std::max(time[i],time[i-1]+9);
            int accent=(i==0?9:k%4==0?5:k%2?-8:-3)+(i+1==hits?-8:0);
            vel[i]=std::clamp(mood.accent+accent+(player.draw(11)-5)*c.human/3+int(i==hits/2)*4,32,124);
        }
        for(int i=0;i<hits;i++){
            int space=time[i+1]-time[i],duration;
            if(i==hits-1){
                int breath=close?24+player.draw(24):reply?40+player.draw(28):10+player.draw(12);
                duration=std::max(space/2,space-breath);
            }else{
                int gate=vocal?94:mood.gate+4;
                if(i==hits/2-1 && hits>=5)gate-=vocal?17:24;
                duration=space*std::clamp(gate+(player.draw(9)-4)*c.human/3,40,99)/100;
            }
            result.notes[result.count++]={bar*384+time[i],std::max(2,duration),pitch[i],vel[i]};
        }
    }
}
inline void harmonize(Phrase& ph,const Harmony& h){
    if(!h.beats)return;
    for(int i=0;i<ph.count;i++){
        auto& n=ph.notes[i];
        n.pitch=closestTone(n.pitch,h.mask[(n.time/96)%h.beats],i%2?1:-1);
    }
}
inline int chordRoot(Config c,int bar){
    constexpr int progressions[][4]={{0,5,3,4},{0,3,5,4},{0,2,3,0},{0,4,5,3},{0,1,3,4},{0,3,2,4}};
    int d=progressions[(c.mood+c.idea+c.bank-1)%6][bar%4];
    return d%scales[c.scale].n;
}
inline void voicing(Phrase& out,Config c,const Plan& plan){
    const auto& h=plan.chords;
    Rng r{themeSeed(c)};
    for(int b=0;b<c.bars;b++){
        for(int j=0;j<4;){
            int index=(b*4+j)%std::max(1,h.beats),next=j+1;
            while(next<4 && (!h.beats || (h.mask[index]==h.mask[(b*4+next)%h.beats] &&
                 h.bass[index]==h.bass[(b*4+next)%h.beats])))++next;
            int pitches[3]{},voices=0;
            int deg=chordRoot(c,b);
            int bass=h.beats?h.bass[index]:pitchFor(c,deg)%12;
            int low=std::clamp(c.root,24,105)-15;
            int bottom=low+(bass-low%12+12)%12;
            if(h.beats){
                for(int d=0;d<12 && voices<3;d++)
                    if(h.mask[index]>>((bottom+d)%12)&1)pitches[voices++]=bottom+d;
            }else{
                for(int k=0;k<3;k++){
                    int p=pitchFor(c,deg+k*2);
                    pitches[voices++]=bottom+(p-bass+120)%12;
                }
                std::sort(pitches,pitches+voices);
            }
            for(int i=0;i<voices;i++){
                int lag=c.human*i;
                int len=(next-j)*96-lag-6-r.draw(4);
                out.notes[out.count++]={384*b+96*j+lag,len,pitches[i],88-i*6+r.draw(8)};
            }
            j=next;
        }
    }
}
inline void complement(Phrase& out,Config c,const Plan& p,const Phrase& lead){
    Rng r{themeSeed(c)+12459u};
    int cursor=0;
    for(int b=0;b<c.bars;b++){
        int begin=cursor;
        while(cursor<lead.count && lead.notes[cursor].time/384==b)++cursor;
        if(p.part==Counter){
            // Answer in the gaps. Descend against a rising line, keep a separate register.
            for(int i=begin;i<cursor;i++){
                auto n=lead.notes[i];
                int end=i+1<cursor?lead.notes[i+1].time:(b+1)*384;
                if(end-n.time<62 && i+1<cursor)continue;
                int t=n.time+std::min(n.length,(end-n.time)/2);
                if(end-t<4)continue;
                int move=(n.pitch>c.root+3?2:4)+r.draw(2);
                int pitch=pitchFor(c,move+scales[c.scale].n);
                if(p.chords.beats)pitch=closestTone(pitch,p.chords.mask[t/96%p.chords.beats],1);
                out.notes[out.count++]={t,end-t-3,pitch,std::clamp(n.velocity-13,35,102)};
            }
        }else{
            int slots[5]={0,3+r.draw(3),6+r.draw(2),9+r.draw(3),14};
            int num=c.density>=4?5:4;
            if(c.density<=2){slots[1]=slots[2];slots[2]=slots[3];num=3;}
            int base=out.count;
            for(int i=0;i<num;i++){
                int t=b*384+slots[i]*24+slots[i]%2*c.swing+(i?c.human*r.draw(3)/2:0);
                int pc=c.root%12;
                if(p.chords.beats)pc=p.chords.bass[t/96%p.chords.beats];
                else if(i && (i==num-1 || i==2)){
                    for(int k=begin;k<cursor&&lead.notes[k].time<=t;k++)pc=lead.notes[k].pitch%12;
                }
                int pitch=29+(pc+7)%12;
                if(i==num-1 && p.slides && (b%2 || c.bars==1))pitch+=12;
                bool glide=i==num-1 && p.slides && pitch!=out.notes[out.count-1].pitch;
                if(out.count>base){
                    auto& prev=out.notes[out.count-1];
                    prev.length=std::max(3,t-prev.time+(glide?10:-8-r.draw(10)));
                }
                out.notes[out.count++]={t,(b+1)*384-t-5,pitch,111-r.draw(13),glide?10:0};
            }
        }
    }
}
inline void combine(Phrase& fresh,Config c,const Plan& p){
    if(!p.frozen.count)return;
    Phrase mix;mix.ticks=fresh.ticks;int fi=0,oi=0;
    for(int b=0;b<c.bars;b++){
        int f=fi,o=oi;
        while(fi<fresh.count && fresh.notes[fi].time/384==b)++fi;
        while(oi<p.frozen.count && p.frozen.notes[oi].time/384==b)++oi;
        int nf=fi-f,no=oi-o;
        bool keep=b<p.first||b>p.last;
        if(!no || (!keep&&!p.lock)){
            for(int i=f;i<fi;i++)mix.notes[mix.count++]=fresh.notes[i];
            continue;
        }
        int prior=b*384;
        for(int i=0;i<no;i++){
            auto a=p.frozen.notes[o+i];
            a.pitch=fold(a.pitch+c.root-p.anchor);
            if(!keep && nf){
                auto n=fresh.notes[f+i*nf/no];
                if(p.lock==1)a.pitch=n.pitch;
                else{
                    // Preserve the exact pitch sequence, including repeats.
                    int start=(a.time-b*384)*2+(n.time-b*384);
                    int t=b*384+start/3;
                    t=std::max(t,prior);
                    a.time=t;a.velocity=n.velocity;
                    prior=t+4;
                }
            }
            mix.notes[mix.count++]=a;
        }
        if(!keep && p.lock==2){
            for(int i=mix.count-no;i<mix.count;i++){
                auto& n=mix.notes[i];int end=i+1<mix.count?mix.notes[i+1].time:(b+1)*384;
                n.length=std::max(1,end-n.time-(c.idea+2)*2);
            }
        }
    }
    fresh=mix;
}
inline void compose(Phrase& out,Config c,const Plan& plan){
    out.count=0;out.ticks=c.bars*384;
    if(plan.part==Chords)voicing(out,c,plan);
    else{
        Phrase lead;
        if(c.human||plan.part==Topline)natural(lead,c,plan.part==Topline);
        else lead.generate(c);
        harmonize(lead,plan.chords);
        if(plan.part==Counter||plan.part==Sub)complement(out,c,plan,lead);
        else out=lead;
    }
    combine(out,c,plan);
}
} // namespace nacre
