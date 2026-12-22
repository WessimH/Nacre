#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/common/memorystream.h"
#include "Canvas.h"
#include "ChordFile.h"
#include "CompositionTest.h"
#include "Transfer.h"
#include <iostream>
using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace nacre;
#define CHECK(test) do{if(!(test)){std::cerr<<"CHECK failed: "<< #test <<" at line "<<__LINE__<<std::endl;std::exit(1);}}while(0)

static void screenshot(HWND child,const wchar_t* file) {
    auto dc=GetDC(child);
    HDC image=CreateCompatibleDC(dc);
    HBITMAP buffer=CreateCompatibleBitmap(dc,width,height);
    auto old=SelectObject(image,buffer);
    SendMessage(child,WM_PRINTCLIENT,WPARAM(image),PRF_CLIENT);
    SelectObject(image,old);
    CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
    {
        Gdiplus::Bitmap bmp(buffer,nullptr);CHECK(bmp.Save(file,&png,nullptr)==Gdiplus::Ok);
    }
    DeleteObject(buffer);DeleteDC(image);ReleaseDC(child,dc);
}
static void engineTest() {
    for(int bits:{8,16,24,32,33})for(int channels:{1,2}) {
        int size=std::min(bits,32)/8;
        Bytes riff(44+size*channels*100,0);
        auto put=[&](int i,uint32_t x){memcpy(riff.data()+i,&x,4);};
        memcpy(riff.data(),"RIFF",4);put(4,uint32_t(riff.size()-8));memcpy(riff.data()+8,"WAVEfmt ",8);
        put(16,16);riff[20]=bits==33?3:1;riff[22]=uint8_t(channels);put(24,48000);
        put(28,48000*size*channels);riff[32]=uint8_t(size*channels);riff[34]=uint8_t(size*8);
        memcpy(riff.data()+36,"data",4);put(40,uint32_t(riff.size()-44));
        if(bits==33)put(44,0x3f000000);
        else riff[44+size-1]=bits==8?192:64;
        wstring why;auto sample=decodeWav(riff,L"testing.wav",why);
        CHECK(sample && sample->frames.size()==100 && std::abs(sample->frames.front().l-.5)<.00001);
        riff.pop_back();CHECK(!decodeWav(riff,L"invalid.wav",why));
    }
    Phrase ph;
    std::ofstream file("checks.tsv");
    int count=0;
    for(int k=0;k<12;k++)for(int s=0;s<16;s++)for(int m=0;m<6;m++)for(int v=0;v<4;v++)for(int bars:{1,3,4,7,16,64}){
        Config c; c.root=60+k;c.scale=s;c.mood=m;c.idea=v;c.bars=bars;c.bank=1+(k*11+s*17+m*3)%9999;
        c.swing=(k+s+v)%11;c.density=1+(k+m+s+v)%5;
        ph.generate(c); int end=0;
        CHECK(Config::read(c.pack()).pack()==c.pack() && ph.count>0 && ph.notes[0].pitch==c.root);
        for(int i=0;i<ph.count;++i){
            auto n=ph.notes[i];
            CHECK(n.time>=end && n.length>0 && n.pitch>=0 && n.pitch<=127 && n.velocity>0 && n.velocity<=127);
            end=n.time+n.length;
            int relative=(n.pitch-c.root+120)%12;
            const Scale& scale=scales[c.scale];
            CHECK(std::find(scale.notes,scale.notes+scale.n,relative)!=scale.notes+scale.n);
            if(k==0 && bars==7){
                file<<c.root<<" "<<s<<" "<<m<<" "<<bars<<" "<<c.density<<" "<<c.swing<<" "<<c.bank<<" "<<v;
                file<<" "<<n.time<<" "<<n.length<<" "<<n.pitch<<" "<<n.velocity<<"\n";
            }
        }
        CHECK(end==bars*384 && ph.notes[ph.count-1].pitch==c.root);++count;
    }
    std::cout<<count<<" phrases checked."<<std::endl;
}
int main(int argc,char** argv){
    CHECK(argc==2);
    engineTest();
    for(bool drums:{false,true})for(auto area:areas){
        if(area.mode && area.mode!=(drums?2:1))continue;
        auto b=area.b;
        CHECK(b.x>=0 && b.y>=0 && b.right()<=width && b.end()<=height);
        CHECK(which(b.x+b.w/2,b.y+b.h/2,drums)==area.id);
    }
    compositionTest();
    {
        Kit kit;CHECK(matchFolder(L"Cendre",kit,991)==5);
        for(int j=0;j<5;j++)CHECK(classify(kit.clips[j]->name)==j);
        Config c;c=c.asMode(true);c.human=4;c.fills=3;c.bars=1;
        CHECK(Config::read(c.pack()).pack()==c.pack());
        int prev=0,rolls=0;
        for(int k=0;k<32;k++){
            auto s=strokeAt(k,c,beat(c));CHECK(s.time>=prev && s.time+s.length<=384);
            prev=s.time+s.length;
            if(s.roll && s.mask)++rolls;
        }
        CHECK(rolls>=2);
        std::filesystem::create_directories(L"stem-tests");
        auto out=stems(L"stem-tests",c,beat(c),kit,{},120);
        CHECK(!out.empty());
        for(int j=0;j<5;j++){
            Bytes raw;
            auto path=out/(std::to_wstring(j+1)+L" - "+tracks[j]);
            CHECK(readBytes(path.wstring()+L".wav",raw,MaxFile)&&raw.size()==44+96000*6);
            CHECK(readBytes(path.wstring()+L".mid",raw,MaxFile)&&raw==drumMidi(c,beat(c),{},j));
        }
        std::cout<<"Folder matcher, snare fill, hat roll, stems and C5 tracks PASS."<<std::endl;
    }
    {
        fs::path dir=L"transfer-check";fs::create_directories(dir);
        Bytes model;CHECK(readBytes(L"src/Nacre Recevoir.pyscript",model,10000));
        auto file=dir/L"Nacre Recevoir.pyscript";
        CHECK(saveBytes(file,Bytes(40,'A')));
        CHECK(!sendScore(dir,std::string(model.begin(),model.end()),{{0,20,60,98}}));
        CHECK(saveBytes(file,model));
        Config c;c.human=3;c.root=62;
        for(int i=0;i<7;i++){
            Plan p;p.part=i%5;
            if(i>=5){c=c.asMode(true);c.fills=3;}
            auto notes=collect(c,p,beat(c),i==6?3:-1);
            CHECK(sendScore(dir,std::string(model.begin(),model.end()),notes));
            fs::copy_file(file,dir/(std::to_string(i)+".pyscript"),fs::copy_options::overwrite_existing);
        }
        std::cout<<"Transfer payloads, update and protection of an unrelated script PASS."<<std::endl;
    }
    auto lib=LoadLibraryA(argv[1]);CHECK(lib);
    auto init=reinterpret_cast<bool(*)()>(GetProcAddress(lib,"InitDll"));
    auto done=reinterpret_cast<bool(*)()>(GetProcAddress(lib,"ExitDll"));
    auto get=reinterpret_cast<IPluginFactory*(*)()>(GetProcAddress(lib,"GetPluginFactory"));
    CHECK(init && done && get && init());
    IPluginFactory* fac=get();
    CHECK(fac && fac->countClasses()==1);
    PClassInfo inf{};fac->getClassInfo(0,&inf);
    IComponent* unit=nullptr;
    CHECK(fac->createInstance(inf.cid,IComponent::iid,reinterpret_cast<void**>(&unit))==kResultOk);
    HostApplication host;
    CHECK(unit->initialize(&host)==kResultOk);
    {
        FUnknownPtr<IAudioProcessor> audio(unit);
        FUnknownPtr<IEditController> ctl(unit);
        CHECK(audio && ctl);
        ProcessSetup setup{kRealtime,kSample32,512,48000};
        CHECK(audio->setupProcessing(setup)==kResultOk);
        CHECK(unit->setActive(true)==kResultOk && audio->setProcessing(true)==kResultOk);
        auto view=ctl->createView(ViewType::kEditor);
        CHECK(view);
        HWND parent=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,width,height,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
        CHECK(parent && view->attached(parent,kPlatformTypeHWND)==kResultOk);
        HWND child=GetWindow(parent,GW_CHILD);CHECK(child);
        std::cout<<"Editor attached in offscreen host."<<std::endl;
        screenshot(child,L"nacre.png");
        {
            Gdiplus::Bitmap cover(312,400,PixelFormat24bppRGB);
            Gdiplus::Graphics g(&cover);
            Gdiplus::Bitmap art(L"src/portrait.png");
            CHECK(art.GetLastStatus()==Gdiplus::Ok);
            Canvas(g).artPanel(Config{},&art,0,-1,{});
            CLSID bmp={0x557cf400,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
            CHECK(cover.Save(L"panel.bmp",&bmp,nullptr)==Gdiplus::Ok);
        }
        auto click=[&](int x,int y){
            SendMessage(child,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));
            SendMessage(child,WM_LBUTTONUP,0,MAKELPARAM(x,y));
        };
        auto press=[&](int id){auto b=box(id);click(b.x+b.w/2,b.y+b.h/2);};
        auto pick=[&](int id,int n){press(id);auto b=menu(id);click(b.x+18,b.y+17+25*n);};
        auto state=[&](){
            MemoryStream mem;CHECK(unit->getState(&mem)==kResultOk && mem.getSize()>=104);
            return Config::read(reinterpret_cast<uint64_t*>(mem.getData())[1]);
        };
        MemoryStream original;
        CHECK(unit->getState(&original)==kResultOk);
        press(ScaleChoice);screenshot(child,L"gammes.png");
        {auto b=menu(ScaleChoice);click(b.x+18,b.y+42);}
        CHECK(state().scale==1);
        pick(MoodChoice,2);CHECK(state().mood==2);
        pick(Key,3);CHECK(state().follow==0 && state().root==62);
        press(Higher);CHECK(state().root==74);
        press(Longer);CHECK(state().bars==5);
        {auto b=box(Density);click(b.right()-4,b.y+b.h/2);}CHECK(state().density==5);
        {auto b=box(Swing);click(b.x+3+(b.w-6)*9/10,b.y+b.h/2);}CHECK(state().swing==9);
        press(Generate);CHECK(state().bank==2);
        press(IdD);CHECK(state().idea==3);
        press(Prev);CHECK(state().bank==1);
        press(Sound);CHECK(!state().sound);
        press(BeatOn);CHECK(state().drums && !state().melody && state().bars==4);
        press(Sound);screenshot(child,L"drums.png");
        pick(LoadKit,1);
        MemoryStream built;CHECK(unit->getState(&built)==kResultOk && built.getSize()>600000);
        pick(LoadKit,2);
        MemoryStream second;CHECK(unit->getState(&second)==kResultOk && second.getSize()>built.getSize());
        pick(LoadKit,0);
        {
            auto b=box(Tune+1);
            SendMessageW(child,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(b.x+7,b.y+12));
            SendMessageW(child,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(b.x+7,b.y-8));
            SendMessageW(child,WM_LBUTTONUP,0,MAKELPARAM(b.x+7,b.y-8));
            press(Gain+3);MemoryStream values;
            CHECK(unit->getState(&values)==kResultOk);
            auto p=reinterpret_cast<uint8_t*>(values.getData()+68);
            auto kit=restoreKit(Bytes(p,p+u32(p-4)));
            CHECK(kit && kit->tune[1]==5 && kit->gain[3]<70);
            press(Undo);press(Undo);
        }
        pick(Style,3);CHECK(state().style==3);
        press(Mute+2);CHECK(state().mutes==4);
        press(Cell+1);press(Cell+18);
        press(Level);CHECK(state().level==5);
        press(MelOn);CHECK(state().melody && !state().drums && state().root==74 && state().bars==5);
        press(Generate);press(BeatOn);CHECK(state().drums && !state().melody && state().bank==1 && state().style==3);
        MemoryStream modified;CHECK(unit->getState(&modified)==kResultOk);
        CHECK(reinterpret_cast<uint16_t*>(modified.getData()+16)[0]==2);
        CHECK(reinterpret_cast<uint16_t*>(modified.getData()+16)[1]==4);
        press(Reset);
        MemoryStream reset;CHECK(unit->getState(&reset)==kResultOk);
        CHECK(reinterpret_cast<uint16_t*>(reset.getData()+16)[0]==0);
        modified.seek(0,0,nullptr);CHECK(unit->setState(&modified)==kResultOk);
        MemoryStream restored;CHECK(unit->getState(&restored)==kResultOk);
        CHECK(restored.getSize()==modified.getSize() && std::memcmp(restored.getData(),modified.getData(),size_t(modified.getSize()))==0);
        press(Style);
        screenshot(child,L"autre.png");
        press(Style);
        uint64_t legacy[]={0x0131455243414EULL, Config{}.pack()&((1ULL<<45)-1)};
        MemoryStream old(legacy,sizeof legacy);CHECK(unit->setState(&old)==kResultOk);
        CHECK(!state().drums && state().melody && state().sound);
        original.seek(0,0,nullptr);CHECK(unit->setState(&original)==kResultOk && state().pack()==(Config().pack()|(3ULL<<59)));
        CHECK(!state().drums);
        uint64_t both[]={0x0231455243414EULL, Config{}.pack()|(1ULL<<48),0,0,0,0,0};
        MemoryStream v2(both,sizeof both);CHECK(unit->setState(&v2)==kResultOk);
        CHECK(!state().drums && state().melody);
        ProcessContext context{};context.state=ProcessContext::kTempoValid|ProcessContext::kTimeSigValid|ProcessContext::kPlaying;
        context.tempo=120;context.timeSigNumerator=4;context.timeSigDenominator=4;context.sampleRate=48000;
        ProcessData d{};d.symbolicSampleSize=kSample32;d.processContext=&context;d.numOutputs=1;
        EventList inputs,outputs;
        d.inputEvents=&inputs;d.outputEvents=&outputs;
        AudioBusBuffers stereo{};float a[512]{},b[512]{};float* pair[]={a,b};
        stereo.numChannels=2;stereo.channelBuffers32=pair;d.outputs=&stereo;
        for(int v=0;v<4;++v){
            press(IdA+v);
            Config c=state();c.root=62;CHECK(c.idea==v);
            Phrase ph;ph.generate(c);
            auto bytes=midi(ph,{4,4});
            std::string name="Hijaz-";name+=char('A'+v);
            std::ofstream mid(name+".mid",std::ios::binary);
            mid.write(reinterpret_cast<char*>(bytes.data()),bytes.size());
            std::ofstream raw(name+".raw",std::ios::binary);
            int i=0,total=0;
            double peak=0;
            while(total<408000){
                d.numSamples=std::min(512,408000-total);
                inputs.clear();outputs.clear();
                if(!total){
                    Event e{};e.type=Event::kNoteOnEvent;e.sampleOffset=23;e.noteOn.pitch=62;e.noteOn.velocity=.75f;inputs.addEvent(e);
                    e.type=Event::kNoteOffEvent;e.sampleOffset=155;e.noteOff.pitch=62;inputs.addEvent(e);
                }
                CHECK(audio->process(d)==kResultOk);
                for(int s=0;s<d.numSamples;s++){
                    CHECK(a[s]==b[s] && std::isfinite(a[s]));
                    peak=std::max(peak,double(std::abs(a[s])));
                    int16_t pcm=int16_t(std::round(a[s]*32767.));raw.write(reinterpret_cast<char*>(&pcm),2);
                }
                for(int e=0;e<outputs.getEventCount();e++){
                    Event ev{};outputs.getEvent(e,ev);
                    CHECK(i/2<ph.count);
                    Note n=ph.notes[i/2];bool off=i%2==1;
                    CHECK((off?ev.noteOff.pitch:ev.noteOn.pitch)==n.pitch);
                    CHECK(ev.type==(off?Event::kNoteOffEvent:Event::kNoteOnEvent));
                    CHECK(std::abs(total+ev.sampleOffset-23-(n.time+(off?n.length:0))*250)<=1);
                    ++i;
                }
                total+=d.numSamples;
            }
            CHECK(i==ph.count*2 && peak>.05 && peak<.95 && state().root==62);
            std::cout<<name<<" MIDI OK, notes "<<ph.count<<", peak "<<peak<<std::endl;
        }
        press(Sound);press(Play);inputs.clear();outputs.clear();d.numSamples=512;
        audio->process(d);CHECK(outputs.getEventCount()==1 && stereo.silenceFlags==3);
        press(Play);outputs.clear();audio->process(d);CHECK(outputs.getEventCount()==1);
        press(Sound);press(BeatOn);press(IdA);
        CHECK(state().sound && state().drums && !state().melody);
        for(int style=0;style<6;++style){
            pick(Style,style);
            CHECK(state().style==style);
            Config c=state();
            Grid grid=beat(c);
            if(style==0){
                press(Cell+1);grid[0]^=2;
                press(Reset);grid[0]^=2;
                for(int lane=0;lane<5;++lane){
                    auto part=drumMidi(c,grid,{4,4},lane);
                    std::ofstream out("Lane-"+std::to_string(lane)+".mid",std::ios::binary);
                    out.write(reinterpret_cast<char*>(part.data()),part.size());
                }
            }
            auto bytes=drumMidi(c,grid,{4,4});
            auto name="Drums-"+std::to_string(style);
            std::ofstream mid(name+".mid",std::ios::binary);
            mid.write(reinterpret_cast<char*>(bytes.data()),bytes.size());
            std::ofstream raw(name+".raw",std::ios::binary);
            press(Play);
            double peak=0;int total=0,on=0,off=0,mel=0;
            while(total<408000){
                outputs.clear();d.numSamples=std::min(512,408000-total);
                CHECK(audio->process(d)==kResultOk);
                for(int s=0;s<d.numSamples;s++){
                    CHECK(a[s]==b[s] && std::isfinite(a[s]));
                    peak=std::max(peak,double(std::abs(a[s])));
                    int16_t pcm=int16_t(std::round(a[s]*32767.));raw.write(reinterpret_cast<char*>(&pcm),2);
                }
                for(int e=0;e<outputs.getEventCount();e++){
                    Event ev{};outputs.getEvent(e,ev);
                    bool hit=ev.type==Event::kNoteOnEvent;
                    if((hit?ev.noteOn.channel:ev.noteOff.channel)!=9){++mel;continue;}
                    int time=(total+ev.sampleOffset)/250-(hit?0:12);
                    int pitch=hit?ev.noteOn.pitch:ev.noteOff.pitch;
                    int j=int(std::find(pitches,pitches+5,pitch)-pitches);
                    CHECK(time>=0 && j<5 && time==hitTime(time/24,c) && (grid[j]>>(time/24%16)&1));
                    if(hit)++on;else ++off;
                }
                total+=d.numSamples;
                if(total==48128 && !style)screenshot(child,L"lecture.png");
            }
            int expected=0;
            for(int j=0;j<5;++j)for(int k=0;k<16;++k)expected+=(grid[j]>>k)&1;
            CHECK(on==off && on==4*expected && peak>.2 && peak<1 && mel==0);
            std::cout<<name<<" hits "<<on<<" peak "<<peak<<std::endl;
        }
        std::ofstream patterns("grids.tsv");
        for(int bank:{1,2,3,7,9,800,9999})for(int style=0;style<6;++style)for(int v=0;v<4;++v){
            Config c;c.style=style;c.idea=v;c.bank=bank;
            patterns<<bank<<" "<<style<<" "<<v;
            for(auto mask:beat(c))patterns<<" "<<mask;
            patterns<<"\n";
        }
        press(Loop);pick(Bars,0);press(Play);
        int starts=0;d.numSamples=512;
        for(int n=0;n<195;++n){
            outputs.clear();audio->process(d);
            for(int j=0;j<outputs.getEventCount();j++){
                Event ev{};outputs.getEvent(j,ev);
                if(ev.type==Event::kNoteOnEvent && ev.noteOn.channel==9 && ev.noteOn.pitch==36 &&
                    (n*512+ev.sampleOffset)%96000==0)++starts;
            }
        }
        CHECK(starts==2);press(Play);outputs.clear();audio->process(d);press(Loop);
        std::cout<<"Loop restart at sample 96000 OK."<<std::endl;
        // File-drop integration through the editor, including a non-native sample rate.
        auto drop=[&](const std::vector<std::wstring>& files,int lane){
            std::wstring paths;
            for(auto& path:files){paths+=std::filesystem::absolute(path).wstring();paths+=L'\0';}
            paths+=L'\0';
            auto mem=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,sizeof(DROPFILES)+paths.size()*sizeof(wchar_t));
            auto* p=static_cast<DROPFILES*>(GlobalLock(mem));
            p->pFiles=sizeof(DROPFILES);p->fWide=TRUE;p->pt={400,box(SampleBox+lane).y+7};
            memcpy(p+1,paths.data(),paths.size()*sizeof(wchar_t));GlobalUnlock(mem);
            SendMessageW(child,WM_DROPFILES,WPARAM(mem),0);
        };
        pick(Style,0);pick(Bars,2);
        // Drop a folder missing the open hat. Keep its original slot.
        {
            fs::path dir=L"test-partial-kit";fs::create_directories(dir);
            for(int j=0;j<4;j++){
                std::wstring name=std::wstring(tracks[j])+L" Cendre.wav";
                fs::copy_file(fs::path(L"Cendre")/name,dir/name,fs::copy_options::overwrite_existing);
            }
            drop({dir.wstring()},0);
            MemoryStream mem;CHECK(unit->getState(&mem)==kResultOk);
            auto first=reinterpret_cast<unsigned char*>(mem.getData())+68;
            auto kit=restoreKit(Bytes(first,first+u32(first-4)));CHECK(kit);
            for(int j=0;j<4;j++)CHECK(kit->clips[j]->name==std::wstring(tracks[j])+L" Cendre.wav");
            CHECK(kit->clips[4]==stockKit()[4]);
            screenshot(child,L"partial-kit.png");
            press(Undo);
        }
        for(std::wstring kitName:{L"Cendre",L"Quartz"}){
            std::vector<std::wstring> files;
            for(int j:{3,2,4,0,1})files.push_back(kitName+L"/"+tracks[j]+L" "+kitName+L".wav");
            drop(files,2);
            MemoryStream withWavs;CHECK(unit->getState(&withWavs)==kResultOk && withWavs.getSize()>640000);
            auto first=reinterpret_cast<uint8_t*>(withWavs.getData()+68);
            Bytes saved(first,first+u32(first-4));
            auto loaded=restoreKit(saved);CHECK(loaded && saveKit(*loaded)==saved);
            for(int j=0;j<5;++j)CHECK(loaded->clips[j]->name==std::filesystem::path(files[std::array<int,5>{3,4,1,0,2}[j]]).filename().wstring());
            std::ofstream kitFile(std::filesystem::path(kitName+L".nkit"),std::ios::binary);
            kitFile.write(reinterpret_cast<char*>(saved.data()),saved.size());
            Config c=state();CHECK(c.drums && !c.melody);
            auto wav=bounce(c,beat(c),*loaded,{4,4},120);
            CHECK(wav.size()==44+8*48000*6);
            std::ofstream loopFile(std::filesystem::path(kitName+L"-Loop.wav"),std::ios::binary);
            loopFile.write(reinterpret_cast<char*>(wav.data()),wav.size());
            // Confirm the reader can restore the embedded kit and reject invalid lengths.
            Bytes broken=saved;broken.resize(110);CHECK(!restoreKit(broken));
            press(Undo);withWavs.seek(0,0,nullptr);CHECK(unit->setState(&withWavs)==kResultOk);
            MemoryStream verify;CHECK(unit->getState(&verify)==kResultOk && verify.getSize()==withWavs.getSize());
            CHECK(!memcmp(withWavs.getData(),verify.getData(),size_t(verify.getSize())));
            press(PadPlay+1);outputs.clear();audio->process(d);CHECK(outputs.getEventCount()==0);
            bool widthOK=false;for(int s=0;s<d.numSamples;s++)if(a[s]!=b[s])widthOK=true;
            CHECK(widthOK);
            press(Solo+1);press(Play);int hits=0;
            for(int n=0;n<100;n++){
                outputs.clear();audio->process(d);
                for(int e=0;e<outputs.getEventCount();e++){
                    Event ev{};outputs.getEvent(e,ev);
                    if(ev.type==Event::kNoteOnEvent){CHECK(ev.noteOn.pitch==38 && ev.noteOn.channel==9);++hits;}
                }
            }
            CHECK(hits==1);
            press(MelOn);outputs.clear();audio->process(d);
            CHECK(stereo.silenceFlags==3 && state().melody && !state().drums);
            press(Play);outputs.clear();audio->process(d);CHECK(outputs.getEventCount()==1);
            press(BeatOn);outputs.clear();audio->process(d);
            CHECK(stereo.silenceFlags==3 && state().drums && !state().melody);
            press(Solo+1);
            press(Loop);press(Play);outputs.clear();audio->process(d);
            if(kitName==L"Cendre"){
                SendMessageW(child,WM_MOUSELEAVE,0,0);
                for(int n=0;n<95;++n){outputs.clear();audio->process(d);}
                screenshot(child,L"kit.png");
            }
            press(Play);outputs.clear();audio->process(d);press(Loop);
        }
        std::cout<<"Sampler, stereo audition, solo, mode isolation, 2 kits, WAV bounce, embedded state PASS."<<std::endl;
        DrumKit synth;synth.prepare(48000);
        for(int j=0;j<5;++j){
            auto& data=synth.samples[j].wave;
            std::ofstream raw("Shot-"+std::to_string(j)+".raw",std::ios::binary);
            for(auto sample:data){int16_t pcm=int16_t(std::round(32767.*std::clamp(double(sample),-.99,.99)));raw.write(reinterpret_cast<char*>(&pcm),2);}
        }
        press(MelOn);
        original.seek(0,0,nullptr);CHECK(unit->setState(&original)==kResultOk);
        pick(Key,3);pick(PartMenu,Topline);
        auto currentPlan=[&](){
            MemoryStream mem;CHECK(unit->getState(&mem)==kResultOk);
            auto first=reinterpret_cast<unsigned char*>(mem.getData())+68;
            Plan plan;memcpy(&plan,first+u32(first-4),sizeof plan);CHECK(plan.valid());return plan;
        };
        CHECK(currentPlan().part==Topline);press(Star);
        click(825,380);pick(LockMenu,1);press(Generate);
        auto changed=currentPlan();
        CHECK(changed.lock==1 && changed.first==2 && changed.last==2 && changed.frozen.count>0);
        screenshot(child,L"zone.png");
        pick(Favorites,0);CHECK(state().bank==1 && currentPlan().part==Topline);
        pick(Past,0);CHECK(state().bank==2);
        pick(Favorites,0);
        for(int role:{Topline,Chords,Sub,Counter}){
            pick(PartMenu,role);
            if(role==Topline)screenshot(child,L"topline.png");
            auto plan=currentPlan();CHECK(plan.part==role);
            Phrase phrase;compose(phrase,state(),plan);
            auto name="Part-"+std::to_string(role);
            CHECK(saveBytes(name+".mid",midi(phrase,{})));
            std::ofstream raw(name+".raw",std::ios::binary);
            press(Play);int ons=0,offs=0;
            for(int n=0;n<797;n++){
                inputs.clear();outputs.clear();d.numSamples=512;
                CHECK(audio->process(d)==kResultOk);
                for(int i=0;i<512;i++){
                    CHECK(std::isfinite(a[i])&&std::abs(a[i])<1.01f);
                    int16_t v=int16_t(std::lround(a[i]*32767));raw.write(reinterpret_cast<char*>(&v),2);
                }
                for(int e=0;e<outputs.getEventCount();e++){
                    Event ev{};outputs.getEvent(e,ev);
                    if(ev.type==Event::kNoteOnEvent)++ons;
                    if(ev.type==Event::kNoteOffEvent)++offs;
                }
            }
            CHECK(ons==phrase.count && ons==offs);
        }
        pick(PartMenu,Lead);drop({L"Part-2.mid"},0);CHECK(currentPlan().chords.beats==16);
        press(BeatOn);pick(Fills,3);pick(DrumFeel,2);CHECK(state().fills==3&&state().human==2);
        std::cout<<"Variation UI, favorites, MIDI drop and all 4 new parts in VST host PASS."<<std::endl;
        CHECK(view->removed()==kResultOk);view->release();DestroyWindow(parent);
        audio->setProcessing(false);unit->setActive(false);
    }
    unit->terminate();unit->release();fac->release();CHECK(done());FreeLibrary(lib);
    std::cout<<"PASS: UI, state, note trigger, audio, MIDI, preview, stop."<<std::endl;
}
