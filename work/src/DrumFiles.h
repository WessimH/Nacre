#pragma once
#include "Sampler.h"
namespace nacre {
namespace fs=std::filesystem;
inline int classify(std::wstring text){
    for(auto& c:text){
        if(c>=L'A'&&c<=L'Z')c+=32;
        if(c==L'-'||c==L'.'||c==L'_'||c==L'/'||c==L'\\'||(c>=L'0'&&c<=L'9'))c=L' ';
    }
    text=L" "+text+L" ";
    auto has=[&](auto word){return text.find(word)!=std::wstring::npos;};
    if(has(L"kick")||has(L"grosse caisse")||has(L" bd "))return 0;
    if(has(L"snare")||has(L"rimshot")||has(L" rim ")||has(L" sd "))return 1;
    if(has(L"clap"))return 2;
    if(has(L"open")||has(L" oh "))return 4;
    if(has(L"hat")||has(L" hh ")||has(L"charley")||has(L" ch "))return 3;
    return -1;
}
inline int matchFolder(const fs::path& dir,Kit& kit,uint32_t seed){
    std::array<std::vector<fs::path>,5> candidates;
    std::error_code ec;
    fs::recursive_directory_iterator it(dir,fs::directory_options::skip_permission_denied,ec),end;
    int seen=0;
    for(;it!=end && !ec && seen++<8192;it.increment(ec)){
        const auto& file=it->path();
        if(it.depth()>=5)it.disable_recursion_pending();
        if(fs::is_symlink(it->symlink_status(ec))){it.disable_recursion_pending();continue;}
        if(!it->is_regular_file(ec)||_wcsicmp(file.extension().c_str(),L".wav"))continue;
        int j=classify(file.stem().wstring());
        if(j<0)j=classify(file.parent_path().filename().wstring());
        if(j>=0)candidates[j].push_back(file);
    }
    int matched=0;Rng rng{seed};
    for(int j=0;j<5;j++){
        auto& choices=candidates[j];if(choices.empty())continue;
        int n=int(choices.size()),start=rng.draw(n);
        for(int i=0;i<std::min(n,12);i++){
            auto& path=choices[(start+i)%n];
            if(i==0 && n>1 && path.filename().wstring()==kit.clips[j]->name)continue;
            std::wstring why;
            auto sample=loadWav(path.wstring(),why);
            if(sample){kit.clips[j]=sample;++matched;break;}
        }
    }
    return matched;
}
inline bool saveBytes(const fs::path& path,const Bytes& data){
    std::ofstream f(path,std::ios::binary);
    if(!f || data.empty())return false;
    f.write(reinterpret_cast<const char*>(data.data()),data.size());f.close();
    return bool(f);
}
// Each bounce gets its own fresh folder. Never overwrite another take.
inline fs::path stems(const fs::path& dir,Config c,Grid grid,const Kit& kit,Meter meter,double bpm){
    std::error_code ec;
    if(!std::isfinite(bpm)||bpm<1||c.bars*meter.beats()*60/bpm>180)return {};
    for(int n=1;n<=9999;n++){
        auto out=dir/(std::wstring(L"Nacre - ")+styles[c.style].name+L" - "+std::to_wstring(n));
        if(!fs::create_directory(out,ec)){if(ec)return {};continue;}
        for(int j=0;j<5;j++){
            auto base=std::to_wstring(j+1)+L" - "+tracks[j];
            if(!saveBytes(out/(base+L".wav"),bounce(c,grid,kit,meter,bpm,j))||
               !saveBytes(out/(base+L".mid"),drumMidi(c,grid,meter,j)))return {};
        }
        return out;
    }
    return {};
}
}
