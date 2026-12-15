#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include <cstdint>
namespace timeline {
struct Failure { const char* code; };
inline void need(bool v,const char* error){if(!v)throw Failure{error};}
constexpr double resolution=480.0;
constexpr double timeTolerance=0.00009;
struct Tempo { double seconds,bpm,quarter=0; };
struct Signature { double seconds; int top,bottom; int bar=1; double quarter=0; };
struct Clock {
    std::vector<Tempo> tempo;
    std::vector<Signature> sig;
    bool ticks=false,bars=false;
    double beatAt(double sec)const {
        need(ticks && std::isfinite(sec),"tempo_map_unavailable");
        auto it=std::upper_bound(tempo.begin(),tempo.end(),sec,[](double s,const Tempo& t){return s<t.seconds;});
        const auto& t=it==tempo.begin()?*it:*std::prev(it);
        return t.quarter+(sec-t.seconds)*t.bpm/60.;
    }
    double secondsAt(double tick)const {
        need(ticks&&std::isfinite(tick),"tempo_map_unavailable");
        auto it=std::upper_bound(tempo.begin(),tempo.end(),tick/resolution,[](double q,const Tempo& t){return q<t.quarter;});
        const auto& t=it==tempo.begin()?*it:*std::prev(it);
        return t.seconds+(tick/resolution-t.quarter)*60./t.bpm;
    }
    void finish(bool ramps) {
        auto byTime=[](auto& a,auto& b){return a.seconds<b.seconds;};
        std::sort(tempo.begin(),tempo.end(),byTime);
        std::sort(sig.begin(),sig.end(),byTime);
        if(ramps||tempo.empty()||std::abs(tempo[0].seconds)>0.00001)return;
        for(size_t k=0;k<tempo.size();++k){
            auto& p=tempo[k];
            if(!std::isfinite(p.seconds)||!(p.bpm>=1 && p.bpm<=1000))return;
            if(k){
                const auto& prev=tempo[k-1];if(p.seconds<=prev.seconds)return;
                p.quarter=prev.quarter+(p.seconds-prev.seconds)*prev.bpm/60.;
            }
        }
        ticks=true;
        if(sig.empty()||std::abs(sig[0].seconds)>0.00001)return;
        for(size_t k=0;k<sig.size();++k){
            auto& z=sig[k];if(z.top<1||z.top>63||z.bottom<1||z.bottom>128||(z.bottom&(z.bottom-1)))return;
            z.quarter=beatAt(z.seconds);
            if(k){
                auto& p=sig[k-1];double n=(z.quarter-p.quarter)*p.bottom/(4.*p.top);
                if(!(n>0.99&&n<65536)||std::abs(n-std::round(n))>0.0002)return;
                z.bar=p.bar+int(std::round(n));
            }
        }
        bars=true;
    }
    double seconds(unsigned value,unsigned mode)const {
        if(!mode)return double(value)/1000.;
        if(mode==1)return secondsAt(value);
        need(mode==2 && bars,"bar_map_unavailable");
        int measure=int(value>>17),beat=int((value>>11)&63),tick=int(value&2047);
        const Signature* current=&sig.front();
        for(auto& s:sig)if(s.bar<=measure)current=&s;
        auto& s=*current;
        double width=resolution*4./s.bottom;
        need(measure>=1&&beat>=1&&beat<=s.top&&tick<width,"invalid_bar_beat");
        return secondsAt(s.quarter*resolution+((measure-s.bar)*s.top+(beat-1))*width+tick);
    }
};
inline bool sameTime(double a,double b){return std::abs(a-b)<=timeTolerance;}
inline bool allowedCC(unsigned c){
    switch(c){case 1:case 2:case 7:case 10:case 11:case 64:case 71:case 72:case 73:case 74:case 91:case 93:return true;default:return false;}
}
}
