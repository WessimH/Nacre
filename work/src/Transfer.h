#pragma once
#include "DrumFiles.h"
#include "Compose.h"
namespace nacre {
inline std::vector<Note> collect(Config c,const Plan& plan,Grid grid,int lane=-1){
    std::vector<Note> events;
    if(c.melody){
        Phrase phrase;compose(phrase,c,plan);
        events.assign(phrase.notes.begin(),phrase.notes.begin()+phrase.count);
    }else{
        for(int k=0;k<c.bars*16*subdivisions(c);k++){
            auto s=strokeAt(k,c,grid);
            for(int j=0;j<5;j++){
                if(lane>=0?j!=lane:bool(c.mutes>>j&1))continue;
                if(s.mask>>j&1)events.push_back({s.time,s.length,lane<0?pitches[j]:60,s.strength(j,c)});
            }
        }
    }
    return events;
}
// Only write the bundled receiver, using a fixed destination name and integer fields.
// Refuse to overwrite another script or a receiver with custom code.
inline bool sendScore(const fs::path& dir,const std::string& model,const std::vector<Note>& notes){
    size_t at=model.find("events = [");
    if(notes.empty()||at==std::string::npos||!fs::is_directory(dir))return false;
    at+=10;
    auto end=model.find(']',at);
    if(end==std::string::npos)return false;
    auto prefix=model.substr(0,at),suffix=model.substr(end);
    auto dest=dir/L"Nacre Recevoir.pyscript";
    bool exists=fs::exists(dest);
    if(exists){
        Bytes bytes;
        if(!readBytes(dest,bytes,1024*1024))return false;
        std::string old(bytes.begin(),bytes.end());
        auto lf=[](std::string s){s.erase(std::remove(s.begin(),s.end(),'\r'),s.end());return s;};
        old=lf(old);
        if(old.compare(0,lf(prefix).size(),lf(prefix)) || old.size()<lf(prefix).size()+lf(suffix).size() ||
           old.compare(old.size()-lf(suffix).size(),lf(suffix).size(),lf(suffix)))return false;
        auto body=old.substr(lf(prefix).size(),old.size()-lf(prefix).size()-lf(suffix).size());
        if(body.find_first_not_of("0123456789(), \n")!=std::string::npos)return false;
    }
    std::string payload=prefix+"\n";
    for(auto n:notes)payload+="("+std::to_string(n.time)+","+std::to_string(n.length)+","+
        std::to_string(n.pitch)+","+std::to_string(n.velocity)+","+std::to_string(n.glide)+"),\n";
    payload+=suffix;
    wchar_t tmp[MAX_PATH]{};
    if(!GetTempFileNameW(dir.c_str(),L"NAC",0,tmp))return false;
    if(saveBytes(tmp,Bytes(payload.begin(),payload.end()))&&
        MoveFileExW(tmp,dest.c_str(),MOVEFILE_WRITE_THROUGH|(exists?MOVEFILE_REPLACE_EXISTING:0)))return true;
    DeleteFileW(tmp);return false;
}
}
