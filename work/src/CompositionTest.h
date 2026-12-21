#pragma once
#include <stdexcept>
#include <iostream>
namespace nacre {
#define ensure(e) do{ if(!(e)){std::cerr<<"invariant "<<#e<<" at line "<<__LINE__<<", case "<<count<<std::endl;std::exit(2);} }while(0)
inline void compositionTest(){
    int count=0;
    std::ofstream naturalNotes("natural.tsv");
    for(int k:{0,62,127})for(int scale=0;scale<16;scale++)for(int part=0;part<=4;part++)
    for(int idea=0;idea<4;idea++)for(int h:{0,3,5})for(int bars:{1,4,64}){
        Config c;c.root=k;c.scale=scale;c.human=h;c.bars=bars;c.idea=idea;c.swing=10;c.density=5;
        Plan p;p.part=part;
        Phrase ph;compose(ph,c,p);
        ensure(ph.count>=bars && ph.count<=bars*12 && ph.ticks==bars*384);
        int last=0;
        for(int i=0;i<ph.count;i++){
            auto n=ph.notes[i];
            ensure(n.time>=last && n.pitch>=0 && n.pitch<128 && n.velocity>0 && n.velocity<128);
            ensure(n.length>0 && n.time%384+n.length<=384);
            last=n.time;
            if(k==62 && part<=1 && h && bars==4)
                naturalNotes<<scale<<" "<<part<<" "<<idea<<" "<<h<<" "<<n.time<<" "<<n.length<<" "<<n.pitch<<" "<<n.velocity<<"\n";
        }
        p.frozen=ph;p.anchor=k;p.first=p.last=bars-1;
        ensure(p.valid());
        for(int lock=0;lock<=(part<2?2:0);lock++){
            p.lock=lock;
            c.bank++;Phrase after;compose(after,c,p);
            if(lock)ensure(after.count==ph.count);
            for(int i=0;i<ph.count;i++){
                auto a=after.notes[i],b=ph.notes[i];
                if(b.time/384<bars-1)ensure(!memcmp(&a,&b,sizeof(Note)));
                if(lock==1)ensure(a.time==b.time && a.length==b.length);
                if(lock==2)ensure(a.pitch==b.pitch);
            }
        }
        ++count;
    }
    Config c;c.human=3;Plan plan;Phrase ph;plan.part=Chords;compose(ph,c,plan);
    auto bytes=midi(ph,{});
    Harmony h;ensure(readHarmony(bytes,h)&&h.valid()&&h.beats==16);
    for(size_t n=0;n<bytes.size();n++)ensure(!readHarmony(Bytes(bytes.begin(),bytes.begin()+n),h));
    plan.chords=h;plan.part=Lead;compose(ph,c,plan);
    for(int i=0;i<ph.count;i++)ensure(h.mask[ph.notes[i].time/96]>>(ph.notes[i].pitch%12)&1);
    std::cout<<count<<" composition cases, locks, partial regeneration, harmony MIDI import PASS.\n";
}
}