#pragma once
#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <fstream>
#include <filesystem>
#include <cwchar>
#include "DrumFiles.h"
#include "ChordFile.h"

namespace nacre {
using std::wstring;
using std::to_wstring;
constexpr int width=1040,height=660;
using Ink=unsigned int;
constexpr Ink bg=0x101111,field=0x1b1c1c,stroke=0x313333,light=0xf4f5ef,sub=0xa3a8a6,
    mint=0x64ff92,peach=0xff613e,navy=0x0b100c;
struct Box {
    int x,y,w,h;
    int right()const{return x+w;}
    int end()const{return y+h;}
    bool has(int xx,int yy)const{return xx>=x && xx<right() && yy>=y && yy<end();}
};
enum Id {Nothing, Sound, Play, Key, Lower, Higher, ScaleChoice, MoodChoice, Shorter,
    Bars, Longer, Density, Swing, IdA, IdB, IdC, IdD, Prev, Generate, Drag,
    MelOn, BeatOn, Style, Level, DragBeat, Reset, Loop, SaveKit, LoadKit, WaveOut, Undo,
    Match, Stems, Fills, DrumFeel, PartMenu, LockMenu, HarmonyFile, Human, Range, ClearRange,
    Favorites, Star, Past, Glide, SendFL, SendDrum, MatchNext,
    SampleBox=50,PadPlay=60,Mute=70,Solo=80,Gain=90,Tune=100,Lane=110,Cell=200};
struct Area {int id; Box b; int mode=0;};
constexpr Area areas[]={
    {MelOn,{338,17,110,40}},{BeatOn,{451,17,123,40}},
    {Sound,{727,18,119,38}},{Play,{856,17,113,40}},{Loop,{976,17,40,40}},
    {Key,{338,104,120,40},1},{Lower,{468,104,26,40},1},{Higher,{528,104,26,40},1},
    {ScaleChoice,{564,104,180,40},1},{MoodChoice,{754,104,143,40},1},
    {Shorter,{907,104,33,40}},{Bars,{940,104,43,40}},{Longer,{983,104,33,40}},
    {Density,{419,157,112,38},1},{Swing,{631,157,108,38},1},
    {IdA,{22,433,61,72}},{IdB,{91,433,61,72}},{IdC,{160,433,61,72}},{IdD,{229,433,61,72}},
    {Prev,{22,524,48,54}},{Generate,{78,524,212,54}},
    {PartMenu,{855,156,161,39},1},{LockMenu,{480,558,125,40},1},{HarmonyFile,{613,558,124,40},1},
    {Human,{338,558,118,40},1},{Range,{391,204,617,318},1},{ClearRange,{338,204,52,29},1},
    {Past,{22,595,113,41}},{Star,{143,595,42,41}},{Favorites,{193,595,97,41}},
    {SendFL,{745,558,143,40},1},{SendDrum,{890,572,126,32},2},
    {Drag,{896,558,120,40},1},{DragBeat,{890,532,126,32},2},{WaveOut,{764,532,118,32},2},
    {Style,{338,104,196,40},2},{Level,{733,105,154,38},2},
    {Swing,{562,105,143,38},2},{Reset,{626,532,130,32},2},
    {LoadKit,{338,532,113,32},2},{SaveKit,{459,532,111,32},2},{Undo,{578,532,40,32},2},
    {Match,{338,153,131,28},2},{MatchNext,{338,572,163,32},2},{DrumFeel,{508,572,110,32},2},{Fills,{626,572,130,32},2},{Stems,{764,572,118,32},2}
};
inline Box box(int id,bool drums=false){
    if(id>=Cell)return {587+((id-Cell)%16)*27,195+((id-Cell)/16)*68,23,48};
    int j=id%10,y=187+j*68;
    if(id>=Lane)return {370,y+1,60,26};
    if(id>=Tune)return {475,y+2,31,24};
    if(id>=Gain)return {510,y,59,28};
    if(id>=Solo)return {451,y+2,21,24};
    if(id>=Mute)return {427,y+2,21,24};
    if(id>=PadPlay)return {338,y+1,26,26};
    if(id>=SampleBox)return {338,y+31,231,29};
    for(auto a:areas)if(a.id==id && (id!=Swing || a.mode==(drums?2:1)))return a.b;return {};
}
inline int which(int x,int y,bool drums){
    if(drums && y>=187 && y<527){
        int j=(y-187)/68;
        if(x>=585 && x<1017 && box(Cell+j*16).y-4<=y && y<=box(Cell+j*16).end()+4)
            return Cell+j*16+(x-585)/27;
        for(int base:{SampleBox,PadPlay,Mute,Solo,Gain,Tune,Lane})
            if(box(base+j).has(x,y))return base+j;
    }
    for(auto a:areas)if((!a.mode||a.mode==(drums?2:1))&&a.b.has(x,y))return a.id;
    return Nothing;
}
constexpr int quickBars[]={1,2,4,8,12,16,24,32,48,64};
inline int rows(int id){return id==PartMenu?5:id==LockMenu?3:id==Favorites?4:id==Past?8:id==Key?13:id==ScaleChoice?16:id==MoodChoice||id==Style?6:id==Bars?10:id==LoadKit||id==Fills?4:id==DrumFeel?6:0;}
inline Box menu(int id) {
    auto b=box(id,id==Style);
    if(id==PartMenu)return {b.x,b.end()+4,b.w,10+25*rows(id)};
    if(id==LockMenu||id==Favorites||id==Past)
        return {id==Favorites||id==Past?22:b.x,b.y-14-25*rows(id),id==Favorites||id==Past?268:170,10+25*rows(id)};
    if(id==LoadKit)return {338,418,225,110};
    if(id==Fills||id==DrumFeel)return {b.x,b.y-14-25*rows(id),159,10+25*rows(id)};
    return {id==Bars?907:b.x,b.end()+4,id==Bars?109:id==Key?166:id==ScaleChoice?211:b.w,25*rows(id)+10};
}
inline int itemAt(int id,int x,int y){
    Box b=menu(id);
    return b.has(x,y)&&y>=b.y+5&&y<b.end()-5?(y-b.y-5)/25:-1;
}
inline wstring choice(int id,int i){
    if(id==LoadKit){const wchar_t* names[]={L"01   Nacre",L"02   Cendre",L"03   Quartz",L"Ouvrir un fichier .nkit…"};return names[i];}
    if(id==PartMenu)return partNames[i];
    if(id==LockMenu){const wchar_t* names[]={L"Libre",L"Rythme fixe",L"Notes fixes"};return names[i];}
    if(id==Fills){const wchar_t* names[]={L"Fills désactivés",L"Fill • Snare",L"Roll • Hats",L"Fill + Roll"};return names[i];}
    if(id==DrumFeel)return L"Humanize   "+to_wstring(i);
    if(id==Key)return i==0?L"Auto • Piano Roll":keys[i-1];
    if(id==ScaleChoice)return scales[i].name;
    if(id==MoodChoice)return moods[i].name;
    if(id==Style)return styles[i].name;
    return to_wstring(quickBars[i]);
}
struct Display {
    const Plan* plan=nullptr;
    int first=0,last=63,lock=0;
    bool pinned=false;
    std::array<wstring,8> labels;
    wstring sampleStatus;
    int missingLane=-1;
};
struct Canvas {
    Gdiplus::Graphics& g;
    explicit Canvas(Gdiplus::Graphics& graphics):g(graphics){
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    }
    static Gdiplus::Color color(Ink c){return Gdiplus::Color(0xff000000|c);}
    void rect(int x,int y,int w,int h,Ink c){
        Gdiplus::SolidBrush b(color(c)); g.FillRectangle(&b,x,y,w,h);
    }
    void line(int x,int y,int x2,int y2,Ink c,float size=1.f) {
        Gdiplus::Pen p(color(c),size);g.DrawLine(&p,x,y,x2,y2);
    }
    void dot(int x,int y,int r,Ink c){
        Gdiplus::SolidBrush b(color(c));g.FillEllipse(&b,x-r,y-r,2*r,2*r);
    }
    void round(Box a,int r,Ink c,Ink edge=0) {
        int d=r*2,x=a.x,y=a.y,w=a.w,h=a.h;
        Gdiplus::GraphicsPath p;
        p.AddArc(x,y,d,d,180,90);p.AddArc(x+w-d,y,d,d,270,90);
        p.AddArc(x+w-d,y+h-d,d,d,0,90);p.AddArc(x,y+h-d,d,d,90,90);p.CloseFigure();
        Gdiplus::SolidBrush brush(color(c));g.FillPath(&brush,&p);
        if(edge){Gdiplus::Pen pen(color(edge),1.f);g.DrawPath(&pen,&p);}
    }
    void text(const wstring& s,Box a,int sz,Ink c=light,int align=0,bool strong=false,const wchar_t* font=L"Segoe UI"){
        Gdiplus::Font f(font,float(sz),strong?Gdiplus::FontStyleBold:Gdiplus::FontStyleRegular,Gdiplus::UnitPixel);
        Gdiplus::StringFormat fmt(Gdiplus::StringFormat::GenericTypographic());
        fmt.SetAlignment(static_cast<Gdiplus::StringAlignment>(align));
        fmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        fmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap|Gdiplus::StringFormatFlagsNoClip);
        Gdiplus::SolidBrush b(color(c));
        g.DrawString(s.c_str(),-1,&f,Gdiplus::RectF(float(a.x),float(a.y),float(a.w),float(a.h)),&fmt,&b);
    }
    void arrow(int x,int y,Ink c,bool down=true) {
        int s=down?1:-1;line(x-4,y-2*s,x,y+2*s,c,1.6f);line(x,y+2*s,x+4,y-2*s,c,1.6f);
    }

    void mono(const wstring& s,Box b,int sz=12,Ink col=sub,int align=0,bool strong=false){
        text(s,b,sz,col,align,strong,L"Consolas");
    }
    void cross(int x,int y,Ink c){line(x-4,y,x+4,y,c);line(x,y-4,x,y+4,c);}
    void mark(int x,int y){
        for(int i=0;i<5;i++){
            int h=6+5*(2-std::abs(i-2));
            line(x+5*i,y+h/2,x+5*i+5,y-h/2,light,2.4f);
        }
    }
    void wordmark(int x,int y){
        Gdiplus::GraphicsPath p;
        Gdiplus::FontFamily family(L"Arial");
        Gdiplus::SolidBrush b(color(light));
        for(int i=0;i<5;i++){
            auto ch=L"NACRE"[i];
            Gdiplus::GraphicsPath glyph;
            glyph.AddString(&ch,1,&family,Gdiplus::FontStyleBold,77.f,Gdiplus::PointF(0,0),Gdiplus::StringFormat::GenericTypographic());
            Gdiplus::RectF bounds;glyph.GetBounds(&bounds);
            float sizes[]={47,54,49,49,44};
            float starts[]={0,50,106,161,216};
            Gdiplus::Matrix tx;
            tx.Translate(float(x)+starts[i],float(y));
            tx.Scale(sizes[i]/bounds.Width,54.f/bounds.Height);
            tx.Translate(-bounds.X,-bounds.Y);
            glyph.Transform(&tx);g.FillPath(&b,&glyph);
        }
    }
    void artPanel(Config c,Gdiplus::Bitmap* art,int hover,int head,const std::array<Grid,4>& grids,const Display& display={}){
        rect(0,0,312,height,0x0b0c0c);
        if(art)g.DrawImage(art,0,0,312,468);
        Gdiplus::LinearGradientBrush fade(Gdiplus::Point(0,242),Gdiplus::Point(0,400),
            Gdiplus::Color(0,11,12,12),color(0x0b0c0c));
        g.FillRectangle(&fade,0,243,312,157);rect(0,400,312,70,0x0b0c0c);
        mark(22,28);
        mono(L"NA / 04",{155,14,134,27},13,light,2,true);
        cross(24,222,light);cross(287,222,light);
        wordmark(25,285);
        mono(c.drums?L"02    DRUM SAMPLER":L"01    MELODY ENGINE",{24,349,221,22},12,light);
        for(int j=0;j<20;++j)rect(229+j*3,354,1+int(j%3==0),11,0xacb5af);
        mono(L"PROPOSITIONS",{22,395,137,28},13,light);
        auto no=to_wstring(c.bank);
        if(no.size()<3)no=wstring(3-no.size(),L'0')+no;
        mono(L"SÉRIE "+no,{157,395,133,28},13,sub,2);
        for(int i=0;i<4;i++){
            auto b=box(IdA+i);bool on=c.idea==i;
            round(b,4,on?0x16271c:hover==IdA+i?0x282a29:0x151716,on?mint:hover==IdA+i?sub:stroke);
            mono(wstring(1,wchar_t(L'A'+i)),{b.x+10,b.y+5,35,25},18,on?mint:light,0,true);
            if(on)dot(b.right()-12,b.y+16,3,mint);
            if(c.drums){
                for(int r=0;r<5;r++)for(int k=0;k<16;k++){
                    bool note=grids[i][r]>>k&1;
                    rect(b.x+7+k*3,b.y+38+r*5,2,3,note?(on?mint:0xd9dfd9):0x303530);
                }
                continue;
            }
            Phrase subphrase;Config tmp=c;tmp.idea=i;
            if(display.plan)compose(subphrase,tmp,*display.plan);else subphrase.generate(tmp);
            if(!subphrase.count)continue;
            for(int j=0;j<14;j++){
                auto note=subphrase.notes[j%subphrase.count];
                int h=std::clamp(4+int((note.pitch-subphrase.notes[0].pitch+4)*1.34)+(note.velocity%4),3,24);
                rect(b.x+10+j*3,b.y+59-h,2,h,on?mint:0x737975);
            }
        }
        round(box(Prev),4,hover==Prev?0x333735:field,stroke);
        line(51,545,44,551,light,1.8f);line(44,551,51,557,light,1.8f);
        round(box(Generate),4,hover==Generate?0xafffc0:mint);
        for(int i:{-1,1}) {
            int yy=551+6*i;
            line(99,yy,104,yy,navy,1.7f);line(104,yy,114,551-6*i,navy,1.7f);
            line(114,yy,121,yy,navy,1.7f);line(118,yy-3,121,yy,navy,1.6f);line(118,yy+3,121,yy,navy,1.6f);
        }
        bool some=c.melody&&(display.first||display.last<c.bars-1);
        text(c.drums?L"Générer 4 beats":some?L"Varier la zone":L"Générer 4 idées",{135,523,148,54},17,navy,0,true);
        for(int id:{Past,Star,Favorites}){
            round(box(id),4,hover==id?0x29302c:0x151716,id==Star&&display.pinned?mint:stroke);
        }
        text(L"Historique",box(Past),14,hover==Past?mint:light,1,true);
        text(L"Favoris",box(Favorites),14,hover==Favorites?mint:light,1,true);
        text(display.pinned?L"★":L"☆",box(Star),22,mint,1,false,L"Segoe UI Symbol");
    }
    void roll(const Phrase& ph,Config c,int playhead,const Display& d) {
        int lo=127,hi=0;
        for(int i=0;i<ph.count;++i){lo=std::min(lo,ph.notes[i].pitch);hi=std::max(hi,ph.notes[i].pitch);}
        lo=std::max(0,lo-1);hi=std::min(127,std::max(hi+1,lo+10));lo=std::max(0,std::min(lo,hi-10));
        const int x=391,y=235,w=617,h=223;
        const double dh=double(h)/(hi-lo+1);
        auto X=[&](int t){return x+int(std::lround(t*double(w)/ph.ticks));};
        auto Y=[&](int n){return y+int(std::lround((hi-n+.5)*dh));};
        round({338,204,678,319},4,0x0b0c0c,0x2d302f);
        bool cut=d.first||d.last<c.bars-1;
        if(cut){
            int a=X(d.first*384),b=X(std::min(c.bars,d.last+1)*384);
            rect(a,205,b-a,315,0x102017);rect(a,205,b-a,2,mint);
        }
        mono(cut?L"TOUT":L"BAR",{348,205,40,22},11,cut?mint:sub);
        g.SetSmoothingMode(Gdiplus::SmoothingModeNone);
        for(int i=hi;i>=lo;--i){
            int a=Y(i);bool tonic=i%12==c.root%12;
            int diff=((i-c.root)%12+12)%12;
            auto& sc=scales[c.scale];
            bool inScale=std::find(sc.notes,sc.notes+sc.n,diff)!=sc.notes+sc.n;
            if(tonic || (inScale && (dh>=11 || (diff>1 && diff<11 && (diff==7 || (diff>=3 && diff<=4))))))
                mono(keyName(i),{350,a-8,39,16},11,tonic?mint:0x959b98);
            if(tonic)rect(x,a-3,w,7,0x12251a);
            for(int q=0;q<64;++q)rect(x+q*w/64,a-1,2,2,tonic?0x305b3e:0x303433);
        }
        for(int k=0;k<c.bars;++k){
            int m=X(k*384);
            if(c.bars<=16 || !(k%(c.bars<=32?2:4))){
                line(m,212,m,515,0x363a38);
                mono((k<9?L"0":L"")+to_wstring(k+1),{m+7,205,30,22},11,sub);
            }
            if(c.bars<=4)for(int j=1;j<4;++j){
                int xx=X(k*384+j*96);
                line(xx,221,xx,227,0x454947);
            }
        }
        for(int i=0;i<ph.count;++i){
            auto n=ph.notes[i];
            int a=X(n.time),b=X(n.time+n.length),v=Y(n.pitch),hh=std::clamp(int(dh)-3,4,13);
            bool on=playhead>=n.time && playhead<n.time+n.length;
            Ink col=on||n.glide?peach:n.pitch%12==c.root%12?mint:light;
            int len=std::max(2,b-a-1);
            rect(a+1,v-hh/2,len,hh,col);
            if(hh>=12 && len>=34)mono(keyName(n.pitch),{a+5,v-8,len-6,16},10,0x151515,0,true);
            int vel=std::max(2,(n.velocity-50)*39/77);
            rect(a+1,511-vel,std::min(len,5),vel,on?peach:n.pitch%12==c.root%12?mint:0x77817a);
        }
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        line(347,469,1007,469,0x333735);
        mono(L"VEL",{350,477,39,24},11,sub);
        if(playhead>=0){
            int a=X(playhead);line(a,219,a,515,peach,1.5f);dot(a,218,3,peach);
        }
    }


    void triangle(int x,int y,int r,Ink c){
        Gdiplus::Point pts[]={{x-r/2,y-r},{x-r/2,y+r},{x+r,y}};
        Gdiplus::SolidBrush b(color(c));g.FillPolygon(&b,pts,3);
    }
    void folder(int x,int y,Ink c){
        line(x,y,x+5,y,c);line(x+5,y,x+7,y+2,c);
        line(x+7,y+2,x+14,y+2,c);line(x+14,y+2,x+14,y+11,c);
        line(x+14,y+11,x,y+11,c);line(x,y+11,x,y,c);line(x,y+4,x+14,y+4,c);
    }
    void paint(Config c, const std::array<Grid,4>& grids, const Kit& kit,Gdiplus::Bitmap* art, Meter meter,int bpm,int head,
               int hover,int popup,int item,const wstring& status,bool loop,int drop,int flash,bool undo,const Display& display) {
        auto grid=grids[c.idea];
        g.Clear(color(bg));
        artPanel(c,art,hover,head,grids,display);line(312,0,312,height,stroke);
        auto hot=[&](int id){return hover==id || popup==id;};
        auto button=[&](int id,Ink fill=field,Ink border=stroke){
            round(box(id,c.drums),4,hot(id)?0x282e2a:fill,hot(id)?0x728077:border);
        };
        auto title=[&](int x,const wchar_t* t){mono(t,{x,79,185,23},13,sub,0,true);};
        // Exclusive mode selectors. The editor always has one active engine.
        for(int id:{MelOn,BeatOn}){
            bool on=id==BeatOn?c.drums:c.melody;auto b=box(id);
            Ink ink=on?navy:hot(id)?light:sub;
            round(b,4,on?mint:hot(id)?0x29302c:field,on?mint:stroke);
            if(id==MelOn){
                rect(354,41,7,3,ink);rect(360,35,7,3,ink);rect(367,30,6,3,ink);
            }else{
                for(int i=0;i<3;i++)for(int j=0;j<3;j++)
                    if((i+j)%3!=0 || j==2)rect(467+i*6,29+j*6,4,4,ink);
            }
            text(id==MelOn?L"Mélo":L"Drums",{b.x+45,b.y-1,b.w-48,b.h},17,ink,0,true);
        }
        wstring speed=to_wstring(bpm/10)+(bpm%10?L","+to_wstring(bpm%10):L"");
        mono(speed+L" BPM",{580,18,89,38},13,light,2,true);
        line(681,29,681,45,stroke);
        mono(to_wstring(meter.num)+L"/"+to_wstring(meter.den),{685,18,41,38},12,sub,1,true);
        button(Sound,bg);
        dot(740,37,3,c.sound?mint:sub);
        text(c.sound?L"Son interne":L"MIDI seul",{748,17,93,39},13,light,1,true);
        round(box(Play),4,hot(Play)?mint:light);
        if(head>=0)rect(870,31,12,12,navy);else triangle(876,37,7,navy);
        text(head>=0?L"Arrêter":L"Écouter",{891,16,75,40},15,navy,0,true);
        button(Loop,loop?0x182b1e:field,loop?0x427553:stroke);
        Ink repeat=loop?mint:light;
        for(int k:{-1,1}){
            int y=37-5*k;
            line(996-8*k,y+4*k,996-8*k,y+2*k,repeat,1.5f);
            line(996-8*k,y+2*k,996-6*k,y,repeat,1.5f);
            line(996-6*k,y,996+7*k,y,repeat,1.5f);
            line(996+4*k,y-3*k,996+7*k,y,repeat,1.5f);
            line(996+4*k,y+3*k,996+7*k,y,repeat,1.5f);
        }
        line(338,72,1016,72,stroke);
        if(c.melody){title(338,L"CLÉ");title(468,L"OCTAVE");title(564,L"GAMME");title(754,L"MOOD");}
        else {title(338,L"STYLE");title(562,L"SWING");title(733,L"VOLUME KIT");}
        title(907,L"MESURES");
        for(int id:{Key,ScaleChoice,MoodChoice,Style}) {
            if((id==Style)!=bool(c.drums))continue;
            button(id);auto b=box(id,c.drums);
            wstring label=id==Key?(c.follow?L"Auto "+keyName(c.root):wstring(keys[c.root%12])):
                          id==ScaleChoice?scales[c.scale].name:id==Style?styles[c.style].name:moods[c.mood].name;
            text(label,{b.x+11,b.y-1,b.w-38,b.h},15,id==Key||id==Style?mint:light,0,true);
            arrow(b.right()-16,b.y+b.h/2,sub,popup!=id);
        }
        if(c.melody)round({468,104,86,40},4,field,stroke);
        round({907,104,109,40},4,field,stroke);
        for(int id:{Lower,Higher,Shorter,Longer}){
            if(c.drums && (id==Higher||id==Lower))continue;
            auto a=box(id);int x=a.x+a.w/2;
            Ink col=hot(id)?mint:sub;
            line(x-4,124,x+4,124,col,1.7f);
            if(id==Higher||id==Longer)line(x,120,x,128,col,1.7f);
        }
        if(c.melody)mono(to_wstring(c.root/12),{494,104,34,40},17,light,1,true);
        mono(to_wstring(c.bars),box(Bars),17,hot(Bars)?mint:light,1,true);
        auto slider=[&](int id,int value,int maxV,bool tinyBar=false){
            Box a=box(id,c.drums);int y=a.y+a.h/2;
            int x=a.x+3,full=a.w-6,n=full*value/maxV;
            rect(x,y-1,full,2,0x444a46);if(n)rect(x,y-1,n,2,tinyBar?0x80b08c:light);
            int h=tinyBar?5:7;
            rect(x+n-2,y-h,5,h*2,hot(id)?mint:light);
        };
        auto exportButton=[&](int id,const wstring& t){
            auto a=box(id);button(id,0x18291e,hot(id)?mint:0x427553);
            int y=a.y+a.h/2;
            for(int x:{a.x+14,a.x+19})for(int v:{y-5,y,y+5})dot(x,v,1,mint);
            text(t,{a.x+22,a.y-1,a.w-46,a.h},id==Drag||id==DragBeat?11:14,mint,1,true);
            int x=a.right()-24;
            line(x,y+4,x+9,y-5,mint,1.5f);line(x+1,y-5,x+9,y-5,mint,1.5f);line(x+9,y-5,x+9,y+3,mint,1.5f);
        };
        slider(Swing,c.swing,10);
        if(c.melody){
            const auto& plan=*display.plan;
            Phrase ph;compose(ph,c,plan);
            mono(L"DENSITÉ",{338,156,76,40},13,sub);
            for(int i=0;i<5;++i)rect(419+i*23,172,18,8,i<c.density?light:hot(Density)?0x606661:stroke);
            mono(L"SWING",{569,156,60,40},13,sub);
            mono(to_wstring(c.swing),{745,156,35,40},13,light,1);
            mono(L"PARTIE",{794,156,60,40},13,sub);
            slider(Human,c.human,5);
            roll(ph,c,head,display);
            mono(L"HUMANIZE  "+to_wstring(c.human)+L"/5",{338,529,135,25},12,sub);
            mono(plan.part==Sub?L"GLISSEMENT":plan.part==Chords?L"VARIATION":L"VERROU",{480,529,122,25},12,sub);
            mono(L"SUIVI ACCORDS",{613,529,123,25},12,sub);
            mono(L"PIANO ROLL",{745,529,142,25},12,sub);
            mono(to_wstring(ph.count)+L" NOTES",{896,529,120,25},12,sub,2);
            for(int id:{PartMenu,LockMenu,HarmonyFile}){
                bool source=id==HarmonyFile,part=id==PartMenu;
                bool on=source?plan.chords.beats>0:part||display.lock>0;
                button(id,on?0x18251e:field,on?0x386146:stroke);
                auto b=box(id);
                wstring label=part?partNames[plan.part]:source?(plan.chords.beats?L"MIDI × "+to_wstring(plan.chords.beats/4):L"+ Fichier MIDI"):
                    plan.part==Sub?(plan.slides?L"Slides   On":L"Slides   Off"):plan.part==Chords?L"Par zone":choice(id,display.lock);
                text(label,{b.x+11,b.y-1,b.w-16,b.h},14,on?mint:light,0,true);
                if(!source&&(part||plan.part!=Chords&&plan.part!=Sub))arrow(b.right()-15,b.y+20,sub,popup!=id);
            }
            exportButton(Drag,L"Glisser le MIDI");
        }else{
            slider(Level,c.level,10);
            mono(to_wstring(c.swing),{656,79,49,23},12,light,2);
            mono(to_wstring(c.level*10)+L" %",{831,79,56,23},12,light,2);
            button(Match);text(L"Charger mes samples…",box(Match),12,mint,1,true);
            mono(L"TUNE",{469,154,46,27},11,sub,1);
            mono(L"VOL",{512,154,56,27},11,sub,1);
            int current=-1;
            if(head>=0){current=(head%384)/24;if(head%384<hitTime(current,c))--current;}
            for(int i=0;i<16;++i){
                auto a=box(Cell+i);
                mono((i<9?L"0":L"")+to_wstring(i+1),{a.x,154,23,27},12,i==current?peach:i%4==0?light:0x8c9490,1);
            }
            for(int j=0;j<5;++j){
                int y=187+j*68;
                line(338,y-3,1016,y-3,0x252827);
                bool muted=c.mutes>>j&1,live=!kit.muted(c,j),solo=kit.solo==j;
                bool lit=flash==j || (live && current>=0 && (grid[j]>>current&1));
                auto pad=box(PadPlay+j);
                round(pad,3,lit?mint:hot(PadPlay+j)?0x294335:field,lit?mint:stroke);
                triangle(pad.x+12,pad.y+13,5,lit?navy:mint);
                text(tracks[j],box(Lane+j),j==4?12:13,hot(Lane+j)?mint:live?light:sub,0,true);
                for(int id:{Mute+j,Solo+j}){
                    bool m=id==Mute+j,active=m?muted:solo;
                    auto b=box(id);
                    round(b,3,active?(m?peach:mint):hot(id)?0x3c443f:field);
                    mono(m?L"M":L"S",b,12,active?navy:sub,1,true);
                }
                mono((kit.tune[j]>0?L"+":L"")+to_wstring(kit.tune[j]),box(Tune+j),12,hot(Tune+j)?mint:light,1,true);
                slider(Gain+j,kit.gain[j],125,true);
                auto b=box(SampleBox+j);const auto& clip=*kit.clips[j];
                bool chosen=kit.clips[j]!=stockKit()[j],over=hot(SampleBox+j)||drop==j;
                round(b,3,over?0x183224:0x191c1b,over?mint:0x2d312f);
                folder(b.x+9,b.y+9,over||chosen?mint:sub);
                auto name=clip.name;
                if(name.size()>4 && name[name.size()-4]==L'.')name.resize(name.size()-4);
                if(name.size()>15)name=name.substr(0,14)+L"…";
                auto state=g.Save();
                g.SetClip(Gdiplus::Rect(b.x+30,b.y,107,b.h));
                mono(drop==j?L"Déposer ici":name,{b.x+30,b.y,104,b.h},12,chosen?mint:light);
                g.Restore(state);
                for(int i=0;i<44;++i){
                    int h=std::max(1,int(clip.peaks[i]*9+.5));
                    rect(b.x+137+i*2,b.y+15-h,1,2*h,chosen||over?mint:0x889c91);
                }
                for(int i=0;i<16;++i){
                    int id=Cell+16*j+i;auto a=box(id);bool on=(grid[j]>>i)&1;
                    Ink base=(i/4)%2?0x292d2b:0x1e211f;
                    Ink hit=!live?0x405147:i==current?light:j==0?mint:j==3?0x95dca8:0xc2ffce;
                    round(a,3,on?hit:hot(id)?0x444d47:base,hot(id)?light:i==current?peach:0);
                    if(on){
                        int v=velocity(j,i,head<0?0:head/384,c);
                        rect(a.x+4,a.end()-7,15*v/120,2,live?0x447f54:0x242b28);
                    }else dot(a.x+12,a.y+24,1,0x434945);
                }
            }
            line(338,524,1016,524,stroke);
            for(int id:{LoadKit,SaveKit,Undo,Reset})button(id);
            folder(350,543,light);
            for(int id:{Fills,Stems,DrumFeel})button(id);
            if(!display.sampleStatus.empty()){
                if(display.missingLane>=0)button(MatchNext);
                text(display.sampleStatus,box(MatchNext),12,display.missingLane>=0?mint:sub,1,true);
            }
            text(choice(DrumFeel,c.human),box(DrumFeel),13,light,1);
            text(c.fills?choice(Fills,c.fills):L"Fills   /   Off",box(Fills),13,c.fills?mint:light,1);
            text(L"Stems  ×  5",box(Stems),13,mint,1,true);
            text(L"Ouvrir kit",{375,531,80,32},13,light,0,true);
            text(L"Sauver kit",box(SaveKit),13,light,1,true);
            Ink back=undo?mint:0x676f6a;
            line(589,548,595,542,back,1.6f);line(589,548,595,554,back,1.6f);
            line(589,548,605,548,back,1.6f);line(605,548,605,554,back,1.6f);
            text(L"Réinitialiser",box(Reset),13,light,1);
            exportButton(WaveOut,L"WAV");exportButton(DragBeat,L"Glisser le MIDI");
        }
        int send=c.drums?SendDrum:SendFL;
        round(box(send),4,hot(send)?0xbaffcb:mint);
        text(L"Envoyer à FL",box(send),14,navy,1,true);
        line(338,613,1016,613,stroke);
        auto state=g.Save();
        g.SetClip(Gdiplus::Rect(338,614,680,43));
        text(status,{338,614,678,42},status.size()>100?11:13,sub);
        g.Restore(state);
        if(popup){
            Box r=menu(popup);round({r.x+3,r.y+4,r.w,r.h},4,0x070807);
            round(r,4,0x1d201f,0x505652);
            for(int i=0;i<rows(popup);++i){
                bool selected=popup==PartMenu?i==display.plan->part:popup==LockMenu?i==display.lock:popup==Key?(c.follow?i==0:i==1+c.root%12):
                    popup==Fills?i==c.fills:popup==DrumFeel?i==c.human:popup==ScaleChoice?i==c.scale:popup==MoodChoice?i==c.mood:popup==Style?i==c.style:popup==Bars&&c.bars==quickBars[i];
                int y=r.y+5+i*25;
                if(i==item)round({r.x+4,y,r.w-8,25},2,0x343936);
                text(popup==Favorites||popup==Past?display.labels[i]:choice(popup,i),{r.x+13,y,r.w-23,25},14,selected?mint:light,0,selected);
                if(selected)dot(r.right()-13,y+13,3,mint);
            }
        }
    }
};
} // namespace nacre
