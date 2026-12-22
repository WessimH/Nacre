#include "public.sdk/source/vst/vstsinglecomponenteffect.h"
#include "public.sdk/source/main/pluginfactory.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include <atomic>
#include "Sampler.h"
#include "ChordFile.h"

namespace nacre {
using namespace Steinberg;
using namespace Steinberg::Vst;

// Percussive electric keys. Each note has its own release to avoid discontinuities.
struct Voice {
    double phase=0, step=0, env=0, bright=0, attack=0, gain=0;
    bool released=true,sub=false;
    double target=0,increment=0;
    int ramp=0,pitch=-1,end=0;
    void bass(Note n,double sr,int from){
        play(n,sr);sub=true;target=step;
        if(n.glide && from>=0){
            step=target*std::exp2((from-n.pitch)/12.);
            ramp=int(.048*sr);increment=(target-step)/ramp;
        }
    }
    void play(Note n,double sr) {
        step=6.28318530718*440.*std::exp2((n.pitch-69)/12.)/sr;
        sub=false;ramp=0;pitch=n.pitch;end=n.time+n.length;
        phase=0; env=1; bright=1; attack=0;
        gain=.245*n.velocity/127.;
        released=false;
    }
    double render(double attackRate,double decay,double damp,double fade){
        if(env<.00005) return 0;
        double tone=std::sin(phase);
        if(ramp){step+=increment;--ramp;}
        if(sub)tone=2.2*std::tanh(1.45*tone+.21*std::sin(phase*2));
        else if(step<1.54) tone+=bright*(.33*std::sin(phase*2)+.18*std::sin(phase*2.997));
        attack=std::min(1.,attack+attackRate);
        phase+=step;
        env*=released?fade:sub?(.8+.2*decay):decay;
        bright*=damp;
        return gain*attack*env*tone;
    }
};

class Instrument final: public SingleComponentEffect {
public:
    static FUnknown* make(void*) { return static_cast<IComponent*>(new Instrument); }
    tresult PLUGIN_API initialize(FUnknown* context) override {
        auto result=SingleComponentEffect::initialize(context);
        if(result!=kResultOk) return result;
        addAudioOutput(STR16("Stereo"),SpeakerArr::kStereo);
        addEventInput(STR16("Tonique"),16);
        addEventOutput(STR16("Nacre MIDI"),16);
        addUnit(new Unit(STR16("Nacre"),kRootUnitId,kNoParentUnitId));
        parameters.addParameter(STR16("Son interne"),nullptr,1,1.,ParameterInfo::kCanAutomate,0);
        processContextRequirements.needTempo().needTimeSignature().needTransportState().needProjectTimeMusic();
        return kResultOk;
    }
    tresult PLUGIN_API setBusArrangements(SpeakerArrangement*,int32 ni,SpeakerArrangement* out,int32 no) override {
        if(ni!=0 || no!=1 || !out || (out[0]!=SpeakerArr::kStereo && out[0]!=SpeakerArr::kMono))
            return kResultFalse;
        return SingleComponentEffect::setBusArrangements(nullptr,0,out,1);
    }
    tresult PLUGIN_API canProcessSampleSize(int32 s) override {
        return s==kSample32 || s==kSample64?kResultTrue:kResultFalse;
    }
    tresult PLUGIN_API setupProcessing(ProcessSetup& s) override {
        return SingleComponentEffect::setupProcessing(s);
    }
    uint32 PLUGIN_API getTailSamples() override {return kInfiniteTail;}
    tresult PLUGIN_API setProcessing(TBool on) override {
        if(!on) {
            playing=false; hostRunning=false; hasPosition=false;
            active=-1; pos=-1; voices={}; command=0; player.reset(); sounding=0;audition=0;
        }
        return kResultOk;
    }
    IPlugView* PLUGIN_API createView(FIDString name) override;
    std::atomic<uint16_t> flips[4][5]{};
    std::atomic<unsigned> revision{0};
    Grid edits(int idea)const {
        Grid f{};
        for(int j=0;j<5;++j) f[j]=flips[idea][j].load();
        return f;
    }
    void resetGrid(int idea=-1) {
        for(int i=0;i<4;i++)if(i==idea || idea<0)for(auto& x:flips[i])x=0;
        ++revision;
    }
    void flip(int idea,int j,int step) {
        flips[idea][j].fetch_xor(uint16_t(1u<<step));++revision;setDirty(true);
    }
    KitStore kit;
    SnapshotStore<Plan> score;
    struct Favorite {
        uint64_t value=0;
        std::array<Grid,4> edits{};
        Plan plan;
    };
    struct Library {Favorite slots[8];};
    Library library{};
    std::mutex shelf;
    std::atomic<unsigned> scoreRevision{0};
    void setPlan(const Plan& p){
        score.publish(std::make_shared<Plan>(p));++scoreRevision;++revision;setDirty(true);
    }
    std::atomic<int> audition{0};
    std::atomic<uint64_t> inactive{Config{}.asMode(true).pack()};
    void switchMode(bool drums){
        auto old=Config::read(config.load());
        if(bool(old.drums)==drums)return;
        auto next=Config::read(inactive.exchange(old.pack())).asMode(drums);
        next.sound=old.sound;
        config.store(next.pack());
        command=-1;audition=0;pos=-1;loop=false;
        ++revision;setDirty(true);
    }
    void newKit(KitPtr k){
        kit.publish(std::move(k));++revision;setDirty(true);
    }
    tresult PLUGIN_API getState(IBStream* st) override try {
        if(!st) return kInvalidArgument;
        uint64_t data[2]={0x0431455243414EULL,config.load()};
        int32 n=0;
        if(st->write(data,sizeof data,&n)!=kResultOk || n!=sizeof data)return kResultFalse;
        for(int i=0;i<4;++i){
            Grid grid=edits(i);
            if(st->write(grid.data(),sizeof grid,&n)!=kResultOk || n!=sizeof grid)return kResultFalse;
        }
        uint64_t other=inactive.load();
        Bytes payload=saveKit(*kit.snapshot());
        int32 size=int32(payload.size());
        if(st->write(&other,8,&n)!=kResultOk || n!=8 || st->write(&size,4,&n)!=kResultOk || n!=4)return kResultFalse;
        for(int32 offset=0;offset<size;offset+=n){
            int32 chunk=std::min<int32>(65536,size-offset);
            if(st->write(payload.data()+offset,chunk,&n)!=kResultOk||n!=chunk)return kResultFalse;
        }
        auto plan=score.snapshot();
        if(st->write(const_cast<Plan*>(plan.get()),sizeof(Plan),&n)!=kResultOk||n!=sizeof(Plan))return kResultFalse;
        std::lock_guard<std::mutex> guard(shelf);
        if(st->write(&library,sizeof library,&n)!=kResultOk||n!=sizeof library)return kResultFalse;
        return kResultOk;
    } catch(...){return kResultFalse;}
    tresult PLUGIN_API setState(IBStream* st) override try {
        if(!st) return kInvalidArgument;
        uint64_t data[2]{};
        int32 n=0;
        if(st->read(data,sizeof data,&n)!=kResultOk || n!=sizeof data) return kResultFalse;
        Config c=Config::read(data[1]);
        Grid saved[4]{};
        if(data[0]==0x0131455243414EULL){c.drums=0;c.melody=1;c.level=7;}
        else if(data[0]==0x0231455243414EULL || data[0]==0x0331455243414EULL || data[0]==0x0431455243414EULL){
            for(auto& grid:saved)if(st->read(grid.data(),sizeof grid,&n)!=kResultOk || n!=sizeof grid)return kResultFalse;
        }else return kResultFalse;
        c=c.asMode(c.drums && !c.melody);
        uint64_t other=c.asMode(!c.drums).pack();
        KitPtr next=std::make_shared<Kit>();
        if(data[0]==0x0331455243414EULL || data[0]==0x0431455243414EULL){
            int32 size=0;
            if(st->read(&other,8,&n)!=kResultOk || n!=8 || st->read(&size,4,&n)!=kResultOk || n!=4 ||
                size<36 || size>int32(MaxKit))return kResultFalse;
            Bytes payload(size);
            for(int32 offset=0;offset<size;offset+=n){
                int32 chunk=std::min<int32>(65536,size-offset);
                if(st->read(payload.data()+offset,chunk,&n)!=kResultOk || n!=chunk)return kResultFalse;
            }
            next=restoreKit(payload);if(!next)return kResultFalse;
        }
        auto plan=std::make_shared<Plan>();
        auto favorites=std::make_unique<Library>();
        if(data[0]==0x0431455243414EULL){
            if(st->read(plan.get(),sizeof(Plan),&n)!=kResultOk||n!=sizeof(Plan)||!plan->valid())return kResultFalse;
            if(st->read(favorites.get(),sizeof(Library),&n)!=kResultOk||n!=sizeof(Library))return kResultFalse;
            for(auto& slot:favorites->slots)if(!slot.plan.valid())return kResultFalse;
        }
        {std::lock_guard<std::mutex> guard(shelf);library=*favorites;}
        score.publish(plan);++scoreRevision;
        inactive=Config::read(other).asMode(!c.drums).pack();
        kit.publish(next);audition=0;loop=false;
        for(int i=0;i<4;++i)for(int j=0;j<5;++j)flips[i][j]=saved[i][j];
        ++revision;
        config.store(c.pack()); command=-1;
        SingleComponentEffect::setParamNormalized(0,c.sound);
        return kResultOk;
    } catch(...){return kResultFalse;}
    tresult PLUGIN_API setParamNormalized(ParamID id, ParamValue value) override {
        if(!id) setSound(value>=.5);
        return SingleComponentEffect::setParamNormalized(id,value);
    }
    tresult PLUGIN_API getParamValueByString(ParamID id,TChar* s,ParamValue& value) override {
        if(!id && s){
            if(!std::wcscmp(reinterpret_cast<wchar_t*>(s),L"On")) {value=1.;return kResultOk;}
            if(!std::wcscmp(reinterpret_cast<wchar_t*>(s),L"Off")){value=0.;return kResultOk;}
        }
        return SingleComponentEffect::getParamValueByString(id,s,value);
    }
    void setSound(bool on){
        if(on) config.fetch_or(uint64_t(1)<<44);
        else config.fetch_and(~(uint64_t(1)<<44));
    }
    void change(Config c) {
        Config was=Config::read(config.exchange(c.pack()));
        if(c.drums && (c.bank!=was.bank || c.style!=was.style))resetGrid();
        if(was.sound!=c.sound){
            beginEdit(0);
            SingleComponentEffect::setParamNormalized(0,c.sound);
            performEdit(0,c.sound); endEdit(0);
        }
        setDirty(true);
    }
    std::atomic<uint64_t> config{Config{}.pack()|(3ULL<<59)};
    std::atomic<int> command{0},pos{-1},meter{1028},tempo{1200};
    std::atomic<bool> loop{false};
private:
    Phrase seq;
    Player player;
    bool lastDrum=false;
    int step=0,sounding=0,offTick=0;
    void drumOff(ProcessData& d,int offset) {
        if(d.outputEvents)for(int j=0;j<5;j++)if(sounding&(1<<j)){
            Event e{};e.type=Event::kNoteOffEvent;e.sampleOffset=offset;
            e.noteOff.channel=9;e.noteOff.pitch=int16(pitches[j]);e.noteOff.noteId=200+j;
            d.outputEvents->addEvent(e);
        }
        sounding=0;
    }
    void stepOn(ProcessData& d,int offset,Config c,Stroke stroke,const Kit& sounds){
        offTick=stroke.time+stroke.length;
        for(int j=0;j<5;++j)if(!sounds.muted(c,j) && (stroke.mask>>j&1)){
            int v=stroke.strength(j,c);
            player.fire(j,v);
            if(d.outputEvents){
                Event e{};e.type=Event::kNoteOnEvent;e.sampleOffset=offset;
                e.noteOn.velocity=v/127.f;e.noteOn.channel=9;e.noteOn.pitch=int16(pitches[j]);e.noteOn.noteId=200+j;
                d.outputEvents->addEvent(e);sounding|=1<<j;
            }
        }
    }
    std::array<Voice,12> voices{};
    int cursor=0,active=-1,voice=0;
    unsigned generatedPlan=0;
    bool sub=false;
    uint64_t keyFor(Config c)const{return c.pack()&~(1ULL<<44);}
    bool playing=false,hostRunning=false,hasPosition=false,preview=false;
    double tick=0,bpm=120,nextBeat=0;
    uint64_t generated=0;
    void releaseNote(ProcessData& d,int offset,Voice& v){
        int pitch=v.pitch;
        if(v.released||pitch<0)return;
        if(d.outputEvents) {
            Event e{}; e.type=Event::kNoteOffEvent; e.sampleOffset=offset;
            e.noteOff.pitch=int16(pitch); e.noteOff.noteId=pitch;
            d.outputEvents->addEvent(e);
        }
        v.released=true;
    }
    void sendOff(ProcessData& d,int offset){
        for(auto& v:voices)releaseNote(d,offset,v);
        active=-1;
    }
    void stop(ProcessData& d,int offset) {
        sendOff(d,offset);drumOff(d,offset);
        playing=false;
    }
    void begin(ProcessData& d,int offset,Config c) {
        sendOff(d,offset);drumOff(d,offset);step=0;
        uint64_t key=keyFor(c);
        if(c.drums){seq.count=0;seq.ticks=c.bars*384;generated=key;}
        else if(key!=generated||generatedPlan!=scoreRevision.load()){
            generatedPlan=scoreRevision.load();
            auto plan=score.acquire();compose(seq,c,*plan);sub=plan->part==Sub;
            score.release();generated=key;
        }
        playing=true; cursor=0; tick=0;
    }
    void strike(ProcessData& d,int offset,Note n,double sr) {
        voice=(voice+1)%int(voices.size());
        releaseNote(d,offset,voices[voice]);
        if(sub)voices[voice].bass(n,sr,active);
        else voices[voice].play(n,sr);
        active=n.pitch;
        if(d.outputEvents) {
            Event e{}; e.type=Event::kNoteOnEvent; e.sampleOffset=offset;
            e.noteOn.pitch=int16(n.pitch); e.noteOn.noteId=n.pitch;
            e.noteOn.velocity=n.velocity/127.f;
            d.outputEvents->addEvent(e);
        }
    }
public:
    tresult PLUGIN_API process(ProcessData& d) override {
        if(d.inputParameterChanges) {
            for(int i=0;i<d.inputParameterChanges->getParameterCount();++i) {
                auto* q=d.inputParameterChanges->getParameterData(i);
                int32 t=0; ParamValue v=0;
                if(q && !q->getParameterId())for(int p=0;p<q->getPointCount();++p)
                    if(q->getPoint(p,t,v)==kResultOk && p==q->getPointCount()-1)setSound(v>=.5);
            }
        }
        if(d.numSamples<=0) return kResultOk;
        double sr=processSetup.sampleRate>100?processSetup.sampleRate:44100.;
        auto* ctx=d.processContext;
        if(ctx) {
            if((ctx->state&ProcessContext::kTempoValid) && ctx->tempo>=1 && ctx->tempo<=999) {
                bpm=ctx->tempo; tempo=int(std::round(bpm*10));
            }
            if(ctx->state&ProcessContext::kTimeSigValid) {
                int n=ctx->timeSigNumerator,b=ctx->timeSigDenominator;
                if(n>=1 && n<=64 && b>=1 && b<=32 && !(b&(b-1))) meter=Meter{n,b}.encode();
            }
            bool running=(ctx->state&ProcessContext::kPlaying)!=0;
            bool valid=(ctx->state&ProcessContext::kProjectTimeMusicValid)!=0;
            if(hostRunning && (!running || (valid && hasPosition && std::abs(nextBeat-ctx->projectTimeMusic)>.125)))
                {stop(d,0);player.reset();voices={};}
            hostRunning=running; hasPosition=valid;
            if(valid) nextBeat=ctx->projectTimeMusic+d.numSamples*bpm/(60.*sr);
        }
        auto c=Config::read(config.load());
        const Kit* sounds=kit.acquire();
        Grid grid{};
        if(bool(c.drums)!=lastDrum){
            stop(d,0);player.reset();voices={};generated=0;lastDrum=c.drums!=0;
        }
        if(c.drums)grid=beat(c,edits(c.idea));
        int request=command.exchange(0);
        if(request==-1 || (request==-2 && preview)){stop(d,0);player.reset();voices={};}
        if(c.drums)player.sync(*sounds,sr);
        int hit=audition.exchange(0);
        if(c.drums && hit>0 && hit<=5 && d.processMode!=kOffline)player.fire(hit-1,110,true);
        if(request>0){preview=true;begin(d,0,c);}
        else if(playing && (generated!=keyFor(c)||(!c.drums&&generatedPlan!=scoreRevision.load())))begin(d,0,c);
        bool cycle=loop.load() && d.processMode!=kOffline;
        const double advance=bpm*384./(60.*sr*Meter::decode(meter.load()).beats());
        const double attackRate=1./(.004*sr),decay=std::exp(-2.8/sr),damp=std::exp(-6./sr),fade=std::exp(-21./sr);
        int eventCount=d.inputEvents?d.inputEvents->getEventCount():0,index=0;
        Event event{};
        auto next=[&](){
            while(index<eventCount) {
                if(d.inputEvents->getEvent(index++,event)==kResultOk && event.type==Event::kNoteOnEvent
                    && event.noteOn.velocity>0 && event.noteOn.pitch>=0 && event.noteOn.pitch<=127) return;
            }
            event.sampleOffset=d.numSamples;
        };
        next();
        AudioBusBuffers* audio=d.numOutputs>0?d.outputs:nullptr;
        bool silent=true;
        int scheduled=-1;Stroke stroke{};
        for(int i=0;i<d.numSamples;++i){
            while(event.sampleOffset<=i) {
                // A trigger launches a complete phrase. Its note-off does not shorten it.
                if(c.melody && c.follow) {
                    c.root=event.noteOn.pitch;
                    auto old=config.load();
                    if((old&128) && !((old>>48)&1)) config.compare_exchange_strong(old,(old&~127ULL)|c.root);
                }
                preview=false;begin(d,i,c); next();
            }
            if(playing){
                if(c.melody)for(auto& v:voices)if(!v.released && tick+.0000001>=v.end)releaseNote(d,i,v);
                while(cursor<seq.count && tick+.0000001>=seq.notes[cursor].time){
                    if(c.melody)strike(d,i,seq.notes[cursor],sr);
                    ++cursor;
                }
                if(sounding && tick+.0000001>=offTick)drumOff(d,i);
                if(c.drums && step<c.bars*16*subdivisions(c)){
                    if(scheduled!=step){scheduled=step;stroke=strokeAt(step,c,grid);}
                    if(tick+.0000001>=stroke.time){stepOn(d,i,c,stroke,*sounds);++step;}
                }
                tick+=advance;
                if(tick+.0000001>=seq.ticks){
                    stop(d,i);
                    if(preview && cycle){
                        tick=std::max(0.,tick-seq.ticks);step=cursor=0;playing=true;
                    }
                }
            }
            Frame frame{};
            if(c.drums)frame=player.render(c,*sounds);
            else {
                double sample=0;
                for(auto& v:voices)sample+=v.render(attackRate,decay,damp,fade);
                frame.l=frame.r=ceiling(sample);
            }
            if(!c.sound)frame={};
            if(frame.l!=0 || frame.r!=0)silent=false;
            if(audio && audio->channelBuffers32) for(int j=0;j<audio->numChannels;++j) {
                double sample=audio->numChannels==1?.5*(frame.l+frame.r):j?frame.r:frame.l;
                if(d.symbolicSampleSize==kSample64){
                    if(auto* dst=audio->channelBuffers64[j]) dst[i]=sample;
                } else if(auto* dst=audio->channelBuffers32[j]) dst[i]=float(sample);
            }
        }
        kit.release();
        if(audio) audio->silenceFlags=silent?((1ULL<<std::min(63,std::max(0,int(audio->numChannels))))-1):0;
        pos=playing?int(tick):-1;
        return kResultOk;
    }
};
}

#include "Editor.h"
using namespace Steinberg;
using namespace Steinberg::Vst;
BEGIN_FACTORY_DEF ("Nacre Audio", "", "")
    DEF_CLASS2 (INLINE_UID (0x457EF645,0x33EE40ED,0xBC2E8745,0xFA7A6F10),
        PClassInfo::kManyInstances,kVstAudioEffectClass,"Nacre",0,
        "Instrument|Synth","4.0.1",kVstVersionString,nacre::Instrument::make)
END_FACTORY
