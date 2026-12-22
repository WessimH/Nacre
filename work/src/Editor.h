#pragma once
#include "Canvas.h"
#include "Transfer.h"
#include <shlwapi.h>
#include <memory>
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"
extern HINSTANCE ghInst;
namespace nacre {
class Editor final: public EditorView, public IPlugViewContentScaleSupport {
    static constexpr wchar_t className[]=L"Nacre4_457ef645_33ee40ed";
    Instrument* owner;
    HWND hwnd=nullptr;
    ULONG_PTR token=0;
    int hover=0,popup=0,item=-1,captured=0,downX=0,downY=0;
    int head=-1,bpm=1200,signature=1028;
    uint64_t settings=0;
    unsigned revision=0;
    bool drawOn=false;
    std::unique_ptr<Gdiplus::Bitmap> portrait;
    void loadPortrait(){
        auto data=FindResourceW(ghInst,MAKEINTRESOURCEW(101),RT_RCDATA);
        if(!data)return;
        auto source=static_cast<const BYTE*>(LockResource(LoadResource(ghInst,data)));
        if(!source)return;
        IStream* stream=SHCreateMemStream(source,SizeofResource(ghInst,data));
        if(!stream)return;
        {
            Gdiplus::Bitmap original(stream);
            if(original.GetLastStatus()==Gdiplus::Ok){
                portrait=std::make_unique<Gdiplus::Bitmap>(624,936,PixelFormat32bppPARGB);
                Gdiplus::Graphics target(portrait.get());
                target.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                target.DrawImage(&original,0,0,624,936);
            }
        }
        stream->Release();
    }
    wstring info,transferStatus;
    bool transferDrums=false;
    int missingMask=0;
    bool folderScanned=false;
    std::array<uint64_t,5> unmatchedId{};
    int pendingLanes(const Kit& kit)const{
        int mask=missingMask;
        for(int j=0;j<5;j++)if(kit.clips[j]->id!=unmatchedId[j])mask&=~(1<<j);
        return mask;
    }
    ULONGLONG until=0;
    static LRESULT CALLBACK window(HWND h,UINT msg,WPARAM wp,LPARAM lp) {
        auto self=reinterpret_cast<Editor*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(msg==WM_NCCREATE) {
            self=static_cast<Editor*>(reinterpret_cast<CREATESTRUCT*>(lp)->lpCreateParams);
            SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
            self->hwnd=h;
        }
        if(self && msg==WM_NCDESTROY) {
            self->hwnd=nullptr;SetWindowLongPtrW(h,GWLP_USERDATA,0);
        } else if(self) {
            try {return self->message(msg,wp,lp);}
            catch(...) {return 0;}
        }
        return DefWindowProcW(h,msg,wp,lp);
    }
    void redraw() {if(hwnd)InvalidateRect(hwnd,nullptr,FALSE);}
    void notify(const wchar_t* s){info=s;until=GetTickCount64()+3800;redraw();}
    Config read() const {return Config::read(owner->config.load());}
    int dropRow=-1,flash=-1,startTune=0;
    ULONGLONG flashUntil=0;
    bool oleReady=false;
    int first=0,last=63,lockMode=0,origin=0;
    int barAt(int x){return std::clamp((x-391)*read().bars/617,0,read().bars-1);}
    void selectBars(int x){int b=barAt(x);first=std::min(b,origin);last=std::max(b,origin);redraw();}
    void resetPlan(Plan& plan){first=0;last=63;lockMode=0;plan.clear();owner->setPlan(plan);}
    struct History {
        Config c;
        std::array<Grid,4> flips;
        KitPtr kit;
        std::shared_ptr<const Plan> plan;
    };
    std::vector<History> history,melHistory;
    void remember(){
        if(!read().drums){
            if(melHistory.size()>=24)melHistory.erase(melHistory.begin());
            melHistory.push_back({read(),{},{},owner->score.snapshot()});return;
        }
        if(history.size()>=12)history.erase(history.begin());
        // Avoid retaining hundreds of megabytes for repeated full-kit swaps.
        size_t retained=0;
        for(size_t i=history.size();i>0;i--){
            auto& past=history[i-1].kit;
            for(int j=0;j<5;++j){
                if(i==history.size() || past->clips[j]!=history[i].kit->clips[j])
                    retained+=past->clips[j]->frames.size()*sizeof(Frame);
            }
            if(retained>128*1024*1024){history.erase(history.begin(),history.begin()+i);break;}
        }
        History h{read(),{},owner->kit.snapshot(),{}};
        for(int i=0;i<4;i++)h.flips[i]=owner->edits(i);
        history.push_back(std::move(h));
    }
    void recall(History h){
        h.c.sound=read().sound;owner->change(h.c);
        if(h.c.melody){
            first=h.plan->first;last=h.plan->last;lockMode=h.plan->lock;
            owner->setPlan(*h.plan);
        }else{
            for(int i=0;i<4;i++)for(int j=0;j<5;j++)owner->flips[i][j]=h.flips[i][j];
            if(h.kit)owner->newKit(h.kit);
        }
        ++owner->revision;redraw();
    }
    void back(int index=0){
        auto& list=read().drums?history:melHistory;
        if(index<0||index>=int(list.size()))return;
        auto at=list.end()-1-index;
        auto h=*at;list.erase(at,list.end());recall(h);
    }
    static wstring label(Config c,int role){
        return (c.drums?wstring(styles[c.style].name):wstring(partNames[role])+L" "+keyName(c.root))+
            L"  ·  "+to_wstring(c.bank)+wchar_t(L'A'+c.idea)+L"  ·  "+to_wstring(c.bars)+L" m";
    }
    bool same(const Instrument::Favorite& f,Config c,const Plan& plan){
        if(!f.value||((f.value^c.pack())&~(1ULL<<44)))return false;
        if(c.melody)return !memcmp(&f.plan,&plan,sizeof plan);
        for(int i=0;i<4;i++)if(f.edits[i]!=owner->edits(i))return false;
        return true;
    }
    Display display(Config c,const Plan& plan){
        Display d{&plan,first,last,lockMode};
        if(c.drums && folderScanned){
            int mask=pendingLanes(*owner->kit.snapshot()),loaded=5;
            for(int j=0;j<5;j++)if(mask>>j&1){--loaded;if(d.missingLane<0)d.missingLane=j;}
            d.sampleStatus=to_wstring(loaded)+L"/5   "+(d.missingLane>=0?wstring(tracks[d.missingLane])+L" à choisir ›":wstring(L"samples chargés"));
        }
        std::lock_guard<std::mutex> guard(owner->shelf);
        for(int i=0;i<4;i++){
            auto& f=owner->library.slots[i+4*c.drums];
            if(same(f,c,plan))d.pinned=true;
            if(popup==Favorites)d.labels[i]=to_wstring(i+1)+L"    "+(f.value?label(Config::read(f.value),f.plan.part):L"Vide");
        }
        if(popup==Past){
            auto& list=c.drums?history:melHistory;
            for(size_t i=0;i<8;i++){
                if(i>=list.size()){d.labels[i]=L"—";continue;}
                auto& h=list[list.size()-i-1];
                d.labels[i]=to_wstring(i+1)+L"    "+label(h.c,h.plan?h.plan->part:0);
            }
        }
        return d;
    }
    void favorite(int index){
        auto c=read();auto plan=owner->score.snapshot();History h{};
        {
            std::lock_guard<std::mutex> guard(owner->shelf);
            auto* slots=&owner->library.slots[c.drums*4];
            if(index>=0){
                const auto& f=slots[index];if(!f.value)return;
                h.c=Config::read(f.value).asMode(c.drums);h.flips=f.edits;
                h.plan=std::make_shared<Plan>(f.plan);
            }else{
                int free=-1;
                for(int i=0;i<4;i++){
                    if(same(slots[i],c,*plan)){free=i;break;}
                    if(free<0&&!slots[i].value)free=i;
                }
                if(free<0){notify(L"Quatre favoris par mode. Rappelle un favori et reclique sur son étoile pour le retirer.");return;}
                auto& f=slots[free];
                if(f.value){f=Instrument::Favorite{};notify(L"Favori retiré.");}
                else{
                    f.value=c.pack();
                    if(c.melody)f.plan=*plan;else for(int i=0;i<4;i++)f.edits[i]=owner->edits(i);
                    notify(c.drums?L"Rythme épinglé. Utilise Sauver kit pour garder les samples séparément.":L"Favori épinglé dans ce projet.");
                }
            }
        }
        if(index>=0){remember();recall(h);}
        owner->setDirty(true);redraw();
    }
    void transfer(int lane=-1){
        auto c=read();if(c.drums)c=owner->kit.snapshot()->forMidi(c);
        auto notes=collect(c,*owner->score.snapshot(),beat(c,owner->edits(c.idea)),lane);
        if(notes.empty()){notify(L"Aucune note à envoyer. Active une piste ou ajoute des frappes.");return;}
        auto data=FindResourceW(ghInst,MAKEINTRESOURCEW(104),RT_RCDATA);
        auto raw=data?static_cast<const char*>(LockResource(LoadResource(ghInst,data))):nullptr;
        PWSTR path=nullptr;
        if(!raw||FAILED(SHGetKnownFolderPath(FOLDERID_Documents,0,nullptr,&path))){
            notify(L"Dossier Documents introuvable. Utilise le bouton MIDI.");return;
        }
        auto dir=fs::path(path)/L"Image-Line/FL Studio/Settings/Piano roll scripts";
        CoTaskMemFree(path);
        if(!sendScore(dir,std::string(raw,SizeofResource(ghInst,data)),notes)){
            notify(L"Dossier FL absent ou script modifié. Glisse le MIDI sur le Piano Roll.");return;
        }
        transferDrums=c.drums;
        transferStatus=to_wstring(notes.size())+L" notes prêtes   ·   Piano Roll cible  ›  Tools  ›  Script  ›  Nacre Recevoir";
        info.clear();until=0;redraw();
    }
    void importChordFile(const wstring& file){
        Bytes bytes;Plan plan=*owner->score.snapshot();
        if(!readBytes(file,bytes,4*1024*1024)||!readHarmony(bytes,plan.chords)){
            notify(L"Choisis un MIDI d’accords, format 0 ou 1, jusqu’à 4 Mo.");return;
        }
        remember();resetPlan(plan);notify(L"Suivi MIDI activé. Clic droit sur le fichier MIDI pour retirer la progression.");
    }
    void chordDialog(){
        wchar_t name[4096]{};OPENFILENAMEW dialog{};dialog.lStructSize=sizeof dialog;dialog.hwndOwner=hwnd;
        dialog.lpstrFile=name;dialog.nMaxFile=4096;dialog.Flags=OFN_NOCHANGEDIR|OFN_FILEMUSTEXIST|OFN_EXPLORER;
        dialog.lpstrFilter=L"Accords MIDI (*.mid, *.midi)\0*.mid;*.midi\0\0";
        if(GetOpenFileNameW(&dialog))importChordFile(name);
    }
    void previewPad(int j){
        if(!read().sound){notify(L"Active Son interne pour préécouter les samples.");return;}
        owner->audition=j+1;flash=j;flashUntil=GetTickCount64()+170;redraw();
    }
    void folderAction(int id,const std::filesystem::path& dir){
        auto c=read();auto k=std::make_shared<Kit>(*owner->kit.snapshot());
        if(id==Match){
            auto previous=k->clips;
            int n=matchFolder(dir,*k,uint32_t(GetTickCount64()));
            missingMask=0;folderScanned=true;
            for(int j=0;j<5;j++)if(k->clips[j]==previous[j]){
                missingMask|=1<<j;unmatchedId[j]=k->clips[j]->id;
            }
            if(!n){notify(L"Aucun one-shot WAV reconnu. Les noms Kick, Snare, Clap, Hi-hat et Open hat sont acceptés.");return;}
            remember();owner->newKit(k);
            notify((to_wstring(n)+L" / 5 samples chargés. Les autres pistes sont conservées.").c_str());
        }else{
            auto out=stems(dir,c,beat(c,owner->edits(c.idea)),*k,Meter::decode(owner->meter),owner->tempo/10.);
            if(out.empty())notify(L"Export incomplet. Vérifie le dossier et la durée de la boucle (3 min max).");
            else notify((L"5 WAV + 5 MIDI (C5)   /   "+out.filename().wstring()).c_str());
        }
    }
    void chooseFolder(int id){
        IFileOpenDialog* dialog=nullptr;
        if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog)))){
            notify(L"Sélecteur de dossier indisponible.");return;
        }
        dialog->SetOptions(FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_NOCHANGEDIR|FOS_PATHMUSTEXIST);
        dialog->SetTitle(id==Match?L"Nacre   /   Chercher des samples WAV":L"Nacre   /   Exporter 5 WAV et 5 MIDI");
        IShellItem* item=nullptr;PWSTR path=nullptr;
        if(SUCCEEDED(dialog->Show(hwnd)) && SUCCEEDED(dialog->GetResult(&item))){
            item->GetDisplayName(SIGDN_FILESYSPATH,&path);item->Release();
        }
        dialog->Release();
        if(path){wstring dir(path);CoTaskMemFree(path);folderAction(id,dir);}
    }
    bool importFiles(const std::vector<wstring>& paths,int j){
        if(read().drums && paths.size()==1 && std::filesystem::is_directory(paths[0])){
            folderAction(Match,paths[0]);return true;
        }
        if(!read().drums || paths.empty() || j<0 || j>=5)return false;
        if(paths.size()>5){notify(L"Dépose cinq WAV maximum à la fois.");return false;}
        auto kit=std::make_shared<Kit>(*owner->kit.snapshot());
        std::array<int,5> jobs{-1,-1,-1,-1,-1};bool used[5]{};
        if(paths.size()>1)for(size_t i=0;i<paths.size();++i){
            int k=classify(std::filesystem::path(paths[i]).filename().wstring());
            if(k>=0 && !used[k]){jobs[i]=k;used[k]=true;}
        }
        for(size_t i=0;i<paths.size();++i){
            int k=jobs[i];
            if(k<0){while(used[j])j=(j+1)%5;used[j]=true;k=j;}
            wstring why;auto sample=loadWav(paths[i],why);
            if(!sample){notify(why.c_str());return false;}
            kit->clips[k]=sample;
        }
        remember();owner->newKit(kit);
        if(paths.size()==1){notify(L"Sample chargé. Clic droit sur le fichier pour retrouver le son d’origine.");previewPad(j);}
        else notify(L"Samples chargés. Vérifie les pistes et utilise la flèche de retour pour annuler.");
        return true;
    }
    void pickFile(int id){
        wchar_t name[4096]{};
        OPENFILENAMEW dialog{};dialog.lStructSize=sizeof dialog;dialog.hwndOwner=hwnd;
        dialog.lpstrFile=name;dialog.nMaxFile=4096;dialog.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_EXPLORER;
        if(id>=SampleBox){
            dialog.lpstrFilter=L"Sample WAV (*.wav)\0*.wav\0\0";dialog.lpstrTitle=L"Nacre   /   Choisir un sample";
            dialog.Flags|=OFN_FILEMUSTEXIST;
            if(GetOpenFileNameW(&dialog))importFiles({name},id-SampleBox);
            return;
        }
        dialog.lpstrFilter=L"Kit Nacre (*.nkit)\0*.nkit\0\0";dialog.lpstrDefExt=L"nkit";
        if(id==LoadKit){
            dialog.Flags|=OFN_FILEMUSTEXIST;
            if(!GetOpenFileNameW(&dialog))return;
            Bytes data;auto kit=readBytes(name,data,MaxKit)?restoreKit(data):KitPtr{};
            if(!kit){notify(L"Kit incomplet ou incompatible. Les sons actuels sont conservés.");return;}
            remember();folderScanned=false;owner->newKit(kit);notify(L"Kit chargé. Le rythme est conservé.");
        }else{
            dialog.Flags|=OFN_OVERWRITEPROMPT;wcscpy_s(name,L"Nacre Kit.nkit");
            if(GetSaveFileNameW(&dialog))notify(writeFile(name,saveKit(*owner->kit.snapshot()))?
                L"Kit sauvegardé avec ses samples, volumes et accords.":L"Impossible de sauvegarder le kit.");
        }
    }
    bool filesDropped(HDROP files,int j){
        UINT n=DragQueryFileW(files,0xffffffff,nullptr,0);
        if(!n || n>5){notify(L"Dépose entre un et cinq fichiers WAV.");return false;}
        std::vector<wstring> paths;
        for(UINT i=0;i<n;++i){
            UINT length=DragQueryFileW(files,i,nullptr,0);
            if(!length || length>32767)return false;
            wstring path(length+1,L'\0');
            DragQueryFileW(files,i,path.data(),length+1);path.resize(length);paths.push_back(path);
        }
        if(read().melody){if(paths.size()==1)importChordFile(paths[0]);return paths.size()==1;}
        return importFiles(paths,j);
    }
    int rowAt(POINT p){
        RECT r{};GetClientRect(hwnd,&r);
        int x=p.x*width/std::max(1,int(r.right)),y=p.y*height/std::max(1,int(r.bottom));
        if(read().melody && x>=338 && x<=1016 && y>=196 && y<=600)return 5;
        return read().drums && x>=333 && x<1020 && y>=184 && y<524?(y-184)/68:-1;
    }
    struct DropTarget final:IDropTarget{
        Editor* editor;
        ULONG refs=1;
        bool canDrop=false;
        explicit DropTarget(Editor* e):editor(e){}
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** p)override{
            if(!p)return E_POINTER;
            *p=nullptr;
            if(id!=IID_IUnknown && id!=IID_IDropTarget)return E_NOINTERFACE;
            *p=static_cast<IDropTarget*>(this);AddRef();return S_OK;
        }
        ULONG STDMETHODCALLTYPE AddRef()override{return ++refs;}
        ULONG STDMETHODCALLTYPE Release()override{auto n=--refs;if(!n)delete this;return n;}
        FORMATETC type{CF_HDROP,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
        HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* obj,DWORD key,POINTL p,DWORD* effect)override{
            canDrop=obj && obj->QueryGetData(&type)==S_OK;return DragOver(key,p,effect);
        }
        HRESULT STDMETHODCALLTYPE DragOver(DWORD,POINTL p,DWORD* effect)override{
            if(!editor){*effect=0;return S_OK;}
            POINT pt{p.x,p.y};ScreenToClient(editor->hwnd,&pt);
            int j=canDrop?editor->rowAt(pt):-1;
            *effect=j<0?0:(*effect&DROPEFFECT_COPY);
            if(j!=editor->dropRow){editor->dropRow=j;editor->redraw();}
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE DragLeave()override{
            if(editor){editor->dropRow=-1;editor->redraw();}
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE Drop(IDataObject* obj,DWORD key,POINTL p,DWORD* effect)override{
            DragOver(key,p,effect);
            if(*effect && editor && obj){
                STGMEDIUM stg{};*effect=0;
                if(SUCCEEDED(obj->GetData(&type,&stg))){
                    try{if(editor->filesDropped(HDROP(stg.hGlobal),editor->dropRow))*effect=DROPEFFECT_COPY;}catch(...){}
                    ReleaseStgMedium(&stg);
                }
            }
            return DragLeave();
        }
    };
    DropTarget* receiver=nullptr;
    wstring hint(Config c)const {
        if(!info.empty())return info;
        if(!transferStatus.empty() && transferDrums==bool(c.drums) && (!hover || hover==SendFL || hover==SendDrum))return transferStatus;
        if(hover>=Cell)return L"Clique ou glisse pour écrire et effacer des frappes. La grille se répète à chaque mesure.";
        if(hover>=Lane)return L"Clic droit pour le MIDI C5. Maj + clic droit pour envoyer cette piste à Nacre Recevoir.";
        if(hover>=Tune)return L"Glisse verticalement pour accorder le sample de −12 à +12 demi-tons. Clic droit pour revenir à 0.";
        if(hover>=Gain)return L"Niveau du sample    "+to_wstring(owner->kit.snapshot()->gain[hover-Gain])+L" %     ·     Clic droit pour rétablir 100 %.";
        if(hover>=Solo)return L"Solo. Clique de nouveau pour retrouver les autres pistes.";
        if(hover>=Mute)return L"Couper ou réactiver cette piste.";
        if(hover>=PadPlay)return L"Préécouter le son de cette piste.";
        if(hover>=SampleBox)return L"Charger un WAV    /    "+owner->kit.snapshot()->clips[hover-SampleBox]->name.substr(0,53)+L"    ·    Clic droit pour restaurer.";
        switch(hover) {
            case Star:return L"Épingle la proposition dans le projet ou retire-la de tes favoris.";
            case Past:return L"Rappelle un état précédent. L’historique repart à zéro à la fermeture de l’éditeur.";
            case Favorites:return L"Quatre favoris par mode dans ce projet. Les rythmes utilisent le kit actif.";
            case PartMenu:return L"Choisis une partie à générer. Glisse un fichier MIDI sur la grille pour suivre tes accords.";
            case LockMenu:return L"Garde le rythme ou les notes à la prochaine génération. En 808, active ou coupe les slides.";
            case Human:return L"Humanize   "+to_wstring(c.human)+L" / 5    ·    Placement et accents. À zéro, Mélodie reprend le moteur classique.";
            case HarmonyFile:return L"Charge un MIDI d’accords. Clic droit pour le retirer. Toutes les mesures restent éditables.";
            case ClearRange:case Range:return L"Glisse pour choisir les mesures à varier. Clic droit pour revenir à toute la phrase.";
            case SendFL:case SendDrum:return L"Prépare la sélection pour le script Nacre Recevoir dans le Piano Roll de ton instrument.";
            case Key:return L"Auto suit la note du Piano Roll. Choisis une clé pour la fixer.";
            case Lower: case Higher:return L"Changer d’octave fixe la clé. Pour suivre de nouveau le Piano Roll, choisis Auto.";
            case ScaleChoice:return L"La gamme détermine les notes disponibles. Les variantes orientales sont en demi-tons.";
            case MoodChoice:return L"Le mood joue sur les motifs, le rythme, les accents et la durée des notes.";
            case Shorter: case Longer: case Bars:return L"De 1 à 64 mesures. Clique sur le nombre pour choisir une durée courante.";
            case Density:return L"Glisse pour choisir de 1 à 5 niveaux de densité.";
            case Swing:return L"Glisse pour retarder les doubles croches impaires. À 0, le jeu est droit.";
            case Play:return L"Écoute la proposition au tempo du projet. Clique de nouveau pour l’arrêter.";
            case Loop:return L"Lecture en boucle du bouton Écouter. Les notes du Piano Roll restent des déclencheurs.";
            case Sound:return L"En mode MIDI seul, envoie les notes à un autre instrument avec les ports MIDI de FL.";
            case Drag:return L"Glisse la mélodie sur un instrument ou clique pour enregistrer son MIDI.";
            case DragBeat:return L"Glisse les drums vers un kit ou clique pour enregistrer les pistes actives en MIDI.";
            case MatchNext:return L"Choisir un fichier WAV pour la prochaine piste à compléter.";
            case Match:return L"Crée un kit à partir des noms de WAV et sous-dossiers. Clique de nouveau pour une autre sélection.";
            case Stems:return L"Exporte les 5 pistes en WAV et MIDI C5, y compris les pistes coupées, dans un nouveau dossier.";
            case Fills:return L"Ajoute un fill ou un roulement sur chaque quatrième mesure et la dernière.";
            case DrumFeel:return L"Humanize modifie légèrement le placement des frappes et leur intensité.";
            case Style:return L"Changer de style remplace les grilles de drums de la série.";
            case MelOn:return L"Mode Mélo. Le kit et les rythmes sont conservés.";
            case BeatOn:return L"Mode Drums. La mélodie et ses réglages sont conservés.";
            case Level:return L"Volume des drums internes    "+to_wstring(c.level*10)+L" %";
            case Reset:return L"Rétablit la grille de drums de la proposition actuelle.";
            case WaveOut:return L"Glisse la boucle audio dans la Playlist ou clique pour l’enregistrer en WAV stéréo 24 bits.";
            case Undo:return L"Annuler la dernière modification des drums ou du kit.";
            case SaveKit:return L"Sauvegarder les cinq samples et leurs réglages dans un fichier .nkit indépendant du rythme.";
            case LoadKit:return L"Choisis Nacre, Cendre, Quartz ou un kit .nkit. Tes rythmes restent en place.";
            case Prev:return L"Revenir à la série précédente avec les mêmes réglages.";
            case Generate:return c.drums?L"Quatre nouveaux rythmes, avec le même kit. La flèche de retour annule le changement.":L"Quatre nouvelles mélodies avec la même clé, gamme et ambiance.";
            case IdA: case IdB: case IdC: case IdD:return L"Sélectionne une proposition. Pendant l’écoute, elle démarre immédiatement.";
        }
        if(c.drums)return L"Dépose tes WAV sur les pistes ou clique sur un fichier pour le remplacer. Clic droit sur une piste pour son MIDI.";
        return c.follow?L"Joue une note dans le Piano Roll pour fixer la clé, ou choisis-la dans le menu Clé.":
            L"Clé fixe. Joue une note pour démarrer la mélodie, ou clique sur Écouter.";
    }
    void paint(HDC target,int w,int h) {
        if(w<=0 || h<=0)return;
        Gdiplus::Bitmap buffer(w,h,PixelFormat32bppPARGB);
        {
            Gdiplus::Graphics g(&buffer);
            g.ScaleTransform(w/float(width),h/float(height));
            auto c=read();
            std::array<Grid,4> patterns{};
            if(c.drums)for(int i=0;i<4;i++){auto tmp=c;tmp.idea=i;patterns[i]=beat(tmp,owner->edits(i));}
            auto plan=owner->score.snapshot();
            Canvas(g).paint(c,patterns,*owner->kit.snapshot(),portrait.get(),Meter::decode(owner->meter),owner->tempo,owner->pos,
                hover,popup,item,hint(c),owner->loop.load(),dropRow,flash,!history.empty(),display(c,*plan));
        }
        Gdiplus::Graphics out(target);
        out.DrawImage(&buffer,0,0,w,h);
    }
    void edit(int id,int x,int selected=-1) {
        auto c=read();
        if(id>=Cell){
            int j=(id-Cell)/16,k=(id-Cell)%16;
            bool on=(beat(c,owner->edits(c.idea))[j]>>k)&1;
            if(captured<Cell)drawOn=!on;
            if(on!=drawOn)owner->flip(c.idea,j,k);
            redraw();return;
        }
        if(id>=Lane){previewPad(id-Lane);return;}
        if(id>=SampleBox){
            int j=id%10;
            if(id<PadPlay){pickFile(id);return;}
            if(id<Mute){previewPad(j);return;}
            auto k=std::make_shared<Kit>(*owner->kit.snapshot());
            if(id>=Tune)k->tune[j]=std::clamp(startTune+(downY-lastY)/4,-12,12);
            else if(id>=Gain)k->gain[j]=std::clamp(int(std::lround((x-box(id).x-3)*125./53.)),0,125);
            else if(id>=Solo)k->solo=k->solo==j?-1:j;
            else c.mutes^=1<<j;
            if(id>=Solo){owner->newKit(k);info.clear();redraw();return;}
        }
        switch(id) {
            case SendFL:case SendDrum:transfer();return;
            case PartMenu:{
                auto plan=*owner->score.snapshot();plan.part=selected;resetPlan(plan);break;
            }
            case Past:back(selected);return;
            case Star:favorite(-1);return;
            case Favorites:favorite(selected);return;
            case HarmonyFile:chordDialog();return;
            case Human:c.human=std::clamp(int(std::lround((x-box(Human).x-3)*5./(box(Human).w-6))),0,5);break;
            case LockMenu:lockMode=selected;break;
            case ClearRange:first=0;last=63;break;
            case Key:
                c.follow=selected==0;
                if(selected>0){
                    c.root=c.root/12*12+selected-1;
                    if(c.root>127)c.root-=12;
                } break;
            case ScaleChoice: c.scale=selected;break;
            case MoodChoice: c.mood=selected;break;
            case Bars: c.bars=quickBars[selected];break;
            case Lower: case Higher:
                if(int r=c.root+(id==Higher?12:-12);r>=0 && r<=127){ c.root=r;c.follow=0; }
                break;
            case Shorter: case Longer:c.bars=std::clamp(c.bars+(id==Longer?1:-1),1,64);break;
            case MatchNext:{
                int mask=pendingLanes(*owner->kit.snapshot());
                if(folderScanned)for(int j=0;j<5;j++)if(mask>>j&1){pickFile(SampleBox+j);break;}
                return;
            }
            case Match:case Stems:chooseFolder(id);return;
            case Fills:c.fills=selected;break;
            case DrumFeel:c.human=selected;break;
            case Style:c.style=selected;break;
            case MelOn:case BeatOn:
                owner->switchMode(id==BeatOn);hover=0;flash=-1;info.clear();redraw();return;
            case LoadKit:{
                if(selected==3){pickFile(id);return;}
                KitPtr k;
                if(selected==0)k=std::make_shared<Kit>();
                else {
                    auto data=FindResourceW(ghInst,MAKEINTRESOURCEW(101+selected),RT_RCDATA);
                    auto start=data?static_cast<const uint8_t*>(LockResource(LoadResource(ghInst,data))):nullptr;
                    if(start)k=restoreKit(Bytes(start,start+SizeofResource(ghInst,data)));
                }
                if(k){remember();folderScanned=false;owner->newKit(k);notify(L"Kit chargé. Clique sur un nom de sample pour le remplacer.");}
                else notify(L"Impossible de charger ce kit.");
                return;
            }
            case SaveKit:pickFile(id);return;
            case Undo:back();info.clear();redraw();return;
            case Reset:owner->resetGrid(c.idea);owner->setDirty(true);break;
            case Density:c.density=std::clamp(1+(x-419)/23,1,5);break;
            case Swing:case Level:{
                auto a=box(id,c.drums);
                int value=std::clamp(int(std::lround((x-a.x-3)*10./(a.w-6))),0,10);
                if(id==Swing)c.swing=value;else c.level=value;break;
            }
            case IdA: case IdB: case IdC: case IdD:c.idea=id-IdA;break;
            case Prev: case Generate:
                if(c.melody){
                    auto plan=*owner->score.snapshot();
                    Phrase ph;compose(ph,c,plan);
                    plan.first=first;plan.last=last;plan.lock=lockMode;plan.anchor=c.root;
                    if(plan.clipped(c.bars)||plan.lock)plan.frozen=ph;else plan.frozen={};
                    owner->setPlan(plan);
                }
                c.bank=1+(c.bank-1+(id==Prev?9998:1))%9999; c.idea=0;break;
            case Play:owner->command=(owner->pos.load()>=0?-1:1);break;
            case Loop:owner->loop=!owner->loop.load();break;
            case Sound:c.sound=1-c.sound;break;
            default:break;
        }
        if(c.melody && (c.bars!=read().bars || c.scale!=read().scale || c.mood!=read().mood)){
            Plan p=*owner->score.snapshot();resetPlan(p);
        }
        if(id!=Play && owner->config.load()!=c.pack())owner->change(c);
        info.clear();redraw();
    }
    static bool writeFile(const wstring& path, const Bytes& content) {
        std::ofstream file(std::filesystem::path(path),std::ios::binary);
        if(!file) return false;
        file.write(reinterpret_cast<const char*>(content.data()),content.size());
        file.close();
        return bool(file);
    }
    void exportFile(bool drag,bool drums,int lane=-1,bool wave=false) {
        Config c=read();
        Phrase phrase;auto plan=owner->score.snapshot();compose(phrase,c,*plan);
        auto grid=beat(c,owner->edits(c.idea));
        auto sounds=owner->kit.snapshot();
        if(drums)c=sounds->forMidi(c);
        bool audible=false;
        for(int j=0;j<5;++j)if(!(c.mutes>>j&1) && grid[j])audible=true;
        if(drums && !c.fills && (lane<0?!audible:!grid[lane])){notify(L"Active au moins une frappe avant d’exporter les drums.");return;}
        auto meter=Meter::decode(owner->meter);
        auto data=wave?bounce(c,grid,*sounds,meter,owner->tempo.load()/10.):drums?drumMidi(c,grid,meter,lane):midi(phrase,meter);
        if(data.empty()){notify(L"Raccourcis la boucle pour exporter un WAV de trois minutes maximum.");return;}
        wstring scale=scales[c.scale].name;
        std::replace(scale.begin(),scale.end(),L'/',L'-');
        auto label=wstring(L"Nacre - ")+partNames[plan->part]+L" - "+keyName(c.root)+L" "+scale+L" - "+moods[c.mood].name+
            L" "+to_wstring(c.bank)+wchar_t(L'A'+c.idea)+L" - "+to_wstring(c.bars)+L" bars.mid";
        if(drums)label=wstring(L"Nacre - Drums ")+styles[c.style].name+L" "+to_wstring(c.bank)+wchar_t(L'A'+c.idea)+L" - "+to_wstring(c.bars)+L" bars.mid";
        if(lane>=0)label=wstring(tracks[lane])+L" - "+label;
        if(wave)label=label.substr(0,label.size()-4)+L".wav";
        if(!drag) {
            wchar_t name[2048]{};
            wcscpy_s(name,label.c_str());
            OPENFILENAMEW dialog{};dialog.lStructSize=sizeof dialog; dialog.hwndOwner=hwnd;
            dialog.lpstrFile=name;dialog.nMaxFile=2048;dialog.lpstrFilter=L"Fichier MIDI (*.mid)\0*.mid\0\0";
            dialog.lpstrDefExt=L"mid";dialog.Flags=OFN_OVERWRITEPROMPT|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST;
            if(wave){dialog.lpstrFilter=L"Audio WAV (*.wav)\0*.wav\0\0";dialog.lpstrDefExt=L"wav";}
            if(GetSaveFileNameW(&dialog))notify(writeFile(name,data)?L"Fichier enregistré.":L"Impossible d’enregistrer ce fichier.");
            return;
        }
        HRESULT init=OleInitialize(nullptr);
        if(FAILED(init)){notify(L"Glisser indisponible. Clique sur le bouton d’export pour enregistrer le fichier.");return;}
        wchar_t temp[MAX_PATH+1]{},uid[42]{};
        GUID guid{};CoCreateGuid(&guid);StringFromGUID2(guid,uid,42);
        auto n=GetTempPathW(MAX_PATH,temp);
        wstring dir=wstring(temp)+L"Nacre-"+uid;
        wstring path=dir+L"\\"+label;
        bool sent=false;
        if(n && n<MAX_PATH && CreateDirectoryW(dir.c_str(),nullptr) && writeFile(path,data)){
            IShellItem* file=nullptr;
            if(SUCCEEDED(SHCreateItemFromParsingName(path.c_str(),nullptr,IID_PPV_ARGS(&file)))){
                IDataObject* object=nullptr;
                if(SUCCEEDED(file->BindToHandler(nullptr,BHID_DataObject,IID_PPV_ARGS(&object)))){
                    DWORD effect=0;
                    SHDoDragDrop(hwnd,object,nullptr,DROPEFFECT_COPY,&effect);
                    sent=effect!=0;object->Release();
                }
                file->Release();
            }
            if(!sent){DeleteFileW(path.c_str()); RemoveDirectoryW(dir.c_str());}
        }
        OleUninitialize();
        notify(sent?L"Fichier déposé.":L"Glisser annulé. Un clic sur le bouton ouvre la boîte de sauvegarde.");
    }
    int lastY=0;
    LRESULT message(UINT msg,WPARAM wp,LPARAM lp) {
        RECT r{};GetClientRect(hwnd,&r);
        int w=int(r.right),h=int(r.bottom);
        int x=GET_X_LPARAM(lp)*width/std::max(1,w),y=GET_Y_LPARAM(lp)*height/std::max(1,h);
        switch(msg){
            case WM_DROPFILES:{
                auto files=HDROP(wp);POINT pt{};DragQueryPoint(files,&pt);
                try{filesDropped(files,rowAt(pt));}catch(...){}
                DragFinish(files);return 0;
            }
            case WM_ERASEBKGND:return 1;
            case WM_PAINT:{
                PAINTSTRUCT ps{};HDC dc=BeginPaint(hwnd,&ps);
                paint(dc,w,h);EndPaint(hwnd,&ps);return 0;
            }
            case WM_PRINTCLIENT:paint(HDC(wp),w,h);return 0;
            case WM_TIMER:{
                int p=owner->pos.load(),t=owner->tempo.load(),m=owner->meter.load();
                auto s=owner->config.load();
                if(revision!=owner->revision.load()){revision=owner->revision.load();redraw();}
                if(flash>=0 && GetTickCount64()>flashUntil){flash=-1;redraw();}
                if(until && GetTickCount64()>until){info.clear();until=0;redraw();}
                if(head!=p || t!=bpm || signature!=m || settings!=s){
                    head=p;bpm=t;signature=m;settings=s;redraw();
                }
                return 0;
            }
            case WM_SETCURSOR:
                SetCursor(LoadCursorW(nullptr,hover||item>=0?IDC_HAND:IDC_ARROW));return TRUE;
            case WM_MOUSELEAVE:hover=0;item=-1;redraw();return 0;
            case WM_MOUSEMOVE:{
                TRACKMOUSEEVENT t{sizeof t,TME_LEAVE,hwnd,0};TrackMouseEvent(&t);
                if(captured==Range){selectBars(x);return 0;}
                if(captured==Human || captured==Density || captured==Swing || captured==Level || (captured>=Gain && captured<Lane)) {lastY=y;edit(captured,x);return 0;}
                if(captured>=Cell){
                    int hit=which(x,y,read().drums);
                    if(hit>=Cell && hit!=hover){hover=hit;edit(hit,x);}
                    return 0;
                }
                if((captured==Drag || captured==DragBeat || captured==WaveOut) && (std::abs(x-downX)>4 || std::abs(y-downY)>4)){
                    bool drums=captured!=Drag,wave=captured==WaveOut;
                    captured=0;ReleaseCapture();exportFile(true,drums,-1,wave);return 0;
                }
                int id=popup?0:which(x,y,read().drums),row=popup?itemAt(popup,x,y):-1;
                if(id!=hover || item!=row){hover=id;item=row;redraw();}
                return 0;
            }
            case WM_LBUTTONDOWN:{
                if(popup){
                    int choose=itemAt(popup,x,y),id=popup;popup=0;item=-1;
                    if(choose>=0){if(id!=LoadKit&&id!=Favorites&&id!=Past&&id!=LockMenu)remember();edit(id,x,choose);}
                    redraw();return 0;
                }
                int id=which(x,y,read().drums);
                if(id==Range){captured=Range;origin=barAt(x);selectBars(x);SetCapture(hwnd);return 0;}
                if(id==LockMenu){
                    auto plan=*owner->score.snapshot();
                    if(plan.part==Sub){remember();plan.slides^=1;owner->setPlan(plan);redraw();return 0;}
                    if(plan.part==Chords){notify(L"Glisse sur la grille pour choisir les accords à varier.");return 0;}
                }
                if(rows(id)){popup=id;item=-1;redraw();return 0;}
                if((id>=IdA && id<=IdD) || id==Human || id==Density || id==Lower || id==Higher || id>=Cell || (id>=Mute && id<Lane) || id==Reset || id==Generate || id==Prev || id==Level || id==Swing || id==Longer || id==Shorter)remember();
                if(id>=Gain && id<Lane){
                    startTune=owner->kit.snapshot()->tune[id%10];captured=id;downY=lastY=y;SetCapture(hwnd);
                    if(id< Tune)edit(id,x);
                    return 0;
                }
                if(id>=Cell){edit(id,x);captured=id;hover=id;SetCapture(hwnd);return 0;}
                if(id==Drag || id==Human || id==Density || id==Swing || id==DragBeat || id==Level || id==WaveOut){
                    captured=id;downX=x;downY=y;SetCapture(hwnd);
                    if(id==Drag || id==DragBeat || id==WaveOut)return 0;
                }
                edit(id,x);return 0;
            }
            case WM_CAPTURECHANGED:captured=0;return 0;
            case WM_LBUTTONUP:{
                int was=captured;captured=0;
                if(GetCapture()==hwnd)ReleaseCapture();
                if((was==Drag||was==DragBeat||was==WaveOut) && which(x,y,read().drums)==was)exportFile(false,was!=Drag,-1,was==WaveOut);
                return 0;
            }
            case WM_RBUTTONDOWN:{
                int id=which(x,y,read().drums);
                if(!popup && id==HarmonyFile){
                    remember();auto plan=*owner->score.snapshot();plan.chords={};resetPlan(plan);
                }
                if(!popup && id==Range){first=0;last=63;}
                if(!popup && id>=Lane && id<Cell){
                    if(wp&MK_SHIFT)transfer(id-Lane);else exportFile(false,true,id-Lane);
                }
                if(!popup && ((id>=SampleBox && id<PadPlay)||(id>=Gain && id<Lane))){
                    remember();auto k=std::make_shared<Kit>(*owner->kit.snapshot());int j=id%10;
                    if(id>=Tune)k->tune[j]=0;else if(id>=Gain)k->gain[j]=100;else k->clips[j]=stockKit()[j];
                    owner->newKit(k);
                }
                popup=0;item=-1;redraw();return 0;
            }
            case WM_KILLFOCUS:popup=0;item=-1;redraw();return 0;
        }
        return DefWindowProcW(hwnd,msg,wp,lp);
    }
    void close() {
        if(owner->loop.exchange(false) && owner->pos.load()>=0)owner->command=-2;
        if(receiver){
            receiver->editor=nullptr;
            if(hwnd)RevokeDragDrop(hwnd);
            receiver->Release();receiver=nullptr;
        }
        if(oleReady){OleUninitialize();oleReady=false;}
        if(hwnd){KillTimer(hwnd,1);DestroyWindow(hwnd);}
        UnregisterClassW(className,ghInst);
        portrait.reset();
        if(token){Gdiplus::GdiplusShutdown(token);token=0;}
    }
public:
    explicit Editor(Instrument* p):EditorView(p),owner(p) {rect=ViewRect(0,0,width,height);}
    ~Editor() override {if(token)close();}
    tresult PLUGIN_API isPlatformTypeSupported(FIDString name) override {
        return name&&!strcmp(name,kPlatformTypeHWND)?kResultTrue:kResultFalse;
    }
    tresult PLUGIN_API attached(void* parent,FIDString name) override {
        if(!parent || hwnd || isPlatformTypeSupported(name)!=kResultTrue)return kResultFalse;
        Gdiplus::GdiplusStartupInput input;
        if(Gdiplus::GdiplusStartup(&token,&input,nullptr)!=Gdiplus::Ok)return kResultFalse;
        loadPortrait();
        WNDCLASSW cls{};cls.hInstance=ghInst;cls.lpfnWndProc=window; cls.lpszClassName=className;
        if(!RegisterClassW(&cls) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS){close();return kResultFalse;}
        if(!CreateWindowExW(0,className,L"Nacre",WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS,
                0,0,rect.getWidth(),rect.getHeight(),HWND(parent),nullptr,ghInst,this)){
            close();return kResultFalse;
        }
        oleReady=SUCCEEDED(OleInitialize(nullptr));
        if(oleReady){
            receiver=new DropTarget(this);
            if(FAILED(RegisterDragDrop(hwnd,receiver))){receiver->Release();receiver=nullptr;}
        }
        if(!receiver)DragAcceptFiles(hwnd,TRUE);
        SetTimer(hwnd,1,33,nullptr);
        return EditorView::attached(parent,name);
    }
    tresult PLUGIN_API removed() override {close();return EditorView::removed();}
    tresult PLUGIN_API onSize(ViewRect* r) override {
        if(!r)return kInvalidArgument;
        if(hwnd)MoveWindow(hwnd,0,0,r->getWidth(),r->getHeight(),TRUE);
        return EditorView::onSize(r);
    }
    tresult PLUGIN_API setContentScaleFactor(ScaleFactor f) override {
        if(!(f>=.5f && f<=4.f))return kResultFalse;
        auto size=ViewRect(0,0,int(std::round(width*f)),int(std::round(height*f)));
        if(plugFrame && hwnd)return plugFrame->resizeView(this,&size);
        rect=size;return kResultTrue;
    }
    tresult PLUGIN_API queryInterface(const TUID id,void** p) override {
        if(FUnknownPrivate::iidEqual(id,IPlugViewContentScaleSupport::iid)){
            *p=static_cast<IPlugViewContentScaleSupport*>(this);addRef();return kResultOk;
        }
        return EditorView::queryInterface(id,p);
    }
    REFCOUNT_METHODS(EditorView)
};
IPlugView* PLUGIN_API Instrument::createView(FIDString name) {
    return name && !strcmp(ViewType::kEditor,name)?new Editor(this):nullptr;
}
}
