#include "panel.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <unordered_map>

namespace bridgePanel {
namespace {
using std::string;
using cbread::Panel;
const CuHost* H=nullptr;
bool offline=false;
CuCanvasClass callbacks{};
enum Action { None, Stop, Browse, Review, History, Previous, Next, Earlier, Later,
              Reject, Accept, Refresh, Slot=100 };
struct Hit {
    int action=0;
    uint64_t ticket=0;
    bool operator==(const Hit&) const=default;
};
struct View {
    int slot=-1, offset=0, first=0, index=0, tab=Browse, hover=0;
    uint64_t tick=0, checked=0, newest=0, armed=0, until=0, notice=0, reset=0;
    int pageSize=1;
    bool allowed=false, failed=false;
    Hit down{};
    std::vector<std::pair<CuRect,Hit>> hits;
    Hit at(CuPoint p) const {
        for(const auto& [r,hit]:hits)
            if(p.x>=r.x && p.y>=r.y && p.x<r.x+r.w && p.y<r.y+r.h)return hit;
        return {};
    }
};
std::unordered_map<CuCanvas,View> views;
uint64_t epoch=1;
bool current(CuCanvas c){
    return offline || !CU_HOST_HAS_FN(H,canvasInActiveProject) || H->canvasInActiveProject(c)==1;
}
string percent(double value){
    char s[32]{};
    snprintf(s,sizeof s,"%.1f%%",100.*value);
    return s;
}
string seconds(uint32_t ms){
    char s[32]{};
    snprintf(s,sizeof s,"%.2f s",ms/1000.);
    return s;
}
string num(int v){return std::to_string(v);}
void refresh(View& v);
struct Ink {
    CuCanvas c;
    View& v;
    bool zh;
    CuColor base,card,text,muted,line,accent,amber,red;
    Ink(CuCanvas canvas,View& view):c(canvas),v(view) {
        const char* lang=CU_HOST_HAS_FN(H,uiLanguage)?H->uiLanguage():nullptr;
        zh=lang && !strncmp(lang,"zh",2);
        base=H->styleColor(CU_COL_PANEL_HEADER);
        card=H->styleColor(CU_COL_PANEL);
        text=H->styleColor(CU_COL_TEXT);
        const bool dark=(card&255)<128;
        muted=cuOverlay(card,text,.72f);line=cuOverlay(card,text,.16f);
        accent=dark?0xff69e0c2:0xff00684f;
        amber=dark?0xfff4c078:0xff854700;
        red=dark?0xffff8d89:0xffb52026;
    }
    const char* tr(const char* cn,const char* en)const{return zh?cn:en;}
    void fill(CuRect r,CuColor col,float radius=0) {
        if(r.w>0 && r.h>0)H->drawFillRect(c,r,col,radius);
    }
    void label(CuRect r,const string& s,CuColor col,CuFontRole f=CU_FONT_LABEL,CuAlign a=CU_ALIGN_LEFT) {
        if(r.w<=0 || r.h<=0)return;
        H->pushClip(c,r);
        H->drawText(c,r,s.c_str(),f,col,a);
        H->popClip(c);
    }
    void point(float x,float y,float r,CuColor col){H->drawCircle(c,{x,y},r,col,1,1);}
    void button(CuRect r,int action,const string& s,CuColor col,bool strong=false,uint64_t ticket=0){
        const bool hot=action && v.hover==action;
        if(action)v.hits.emplace_back(r,Hit{action,ticket});
        fill(r,strong?cuOverlay(col,text,hot?.2f:0.f):cuOverlay(card,col,hot?.25f:.10f),4);
        label(r,s,strong?base:col,CU_FONT_LABEL,CU_ALIGN_CENTER);
    }
    void header(float w,const Panel& p,uint64_t now) {
        fill({0,0,w,44},card);
        const float heights[]={7,17,10,22,13};
        for(int i=0;i<5;i++)fill({15+4.f*i,22-heights[i]/2,2.6f,heights[i]},accent,1);
        if(w>=370)label({47,0,121,44},"Codex Bridge",text,CU_FONT_BANNER);
        if(w>500){
            fill({154,12,1,20},line);
            bool seen=p.lastRequest && now-p.lastRequest<15000;
            point(172,22,3,offline?muted:accent);
            label({183,0,w-413,44},offline?tr("离线预览","Offline preview"):
                seen?tr("刚收到请求","Recent request"):
                (p.projectService && v.allowed)?tr("已核对工程文件","Project file verified"):tr("本机桥接就绪","Local bridge ready"),muted);
        }
        if(w>=260){
            const auto col=v.allowed?accent:amber;
            button({w-211,9,91,26},offline?None:Refresh,
                v.allowed?tr("副本可写","Copy enabled"):tr("只读模式","Read only"),col);
        }
        button({w-109,9,97,26},p.running?Stop:None,tr("■  停止手势","■  Stop edit"),p.running?red:muted,p.running);
    }
    void history(CuRect r,const Panel& p) {
        using A=cbread::Activity;
        const char* cn[]={"预览","已取消","已核对","待核对","已开始","已发送","已停止","已拒绝"};
        const char* en[]={"Preview","Discarded","Verified","Check","Started","Sent","Stopped","Refused"};
        fill(r,card,5);
        label({r.x+14,r.y,r.w-64,39},tr("最近操作","Activity"),text,CU_FONT_BANNER);
        label({r.x+r.w-72,r.y,58,39},tr("仅本工程","Session"),muted,CU_FONT_SMALL,CU_ALIGN_RIGHT);
        fill({r.x+12,r.y+38,r.w-24,1},line);
        if(!p.count){
            const float mid=r.x+r.w/2,y=r.y+r.h*.48f;
            H->drawCircle(c,{mid,y},13,line,0,2);
            H->drawLine(c,{mid,y-7},{mid,y},muted,1.5f);
            H->drawLine(c,{mid,y},{mid+5,y+3},muted,1.5f);
            label({r.x,y+19,r.w,24},tr("暂无参数操作","No parameter activity"),muted,CU_FONT_LABEL,CU_ALIGN_CENTER);
        }
        for(int i=0;i<p.count;i++){
            float y=r.y+43+i*46.f;
            if(y+41>r.y+r.h)break;
            const auto& e=p.recent[i];
            auto col=e.action==A::Refused || e.action==A::Check?amber:
                e.action==A::Stopped || e.action==A::Discard?muted:accent;
            point(r.x+16,y+12,2.5f,col);
            label({r.x+26,y,r.w-102,22},e.label,text);
            label({r.x+r.w-80,y,66,22},e.time,muted,CU_FONT_SMALL,CU_ALIGN_RIGHT);
            label({r.x+26,y+20,r.w-110,18},e.track,muted,CU_FONT_SMALL);
            label({r.x+r.w-87,y+20,73,18},tr(cn[int(e.action)],en[int(e.action)]),col,CU_FONT_SMALL,CU_ALIGN_RIGHT);
        }
    }
    void inserts(CuRect r,const string& track,const std::vector<int>& slots,CuTrack t){
        fill(r,card,5);
        fill({r.x+13,r.y+13,3,17},accent,1);
        label({r.x+24,r.y,r.w-38,43},track,text,CU_FONT_BANNER);
        fill({r.x+12,r.y+42,r.w-24,1},line);
        label({r.x+14,r.y+47,r.w-80,26},tr("插入效果","Inserts"),muted);
        const int n=int(slots.size()),cap=std::max(1,int((r.h-78)/31));
        v.first=std::clamp(v.first,0,std::max(0,n-cap));
        if(n>cap){
            button({r.x+r.w-62,r.y+49,22,21},v.first>0?Earlier:None,"−",muted);
            button({r.x+r.w-35,r.y+49,22,21},v.first+cap<n?Later:None,"+",muted);
        }
        for(int row=0;row<cap && v.first+row<n;row++){
            const int slot=slots[v.first+row];
            auto i=H->insertAt(t,slot);
            if(!i)continue;
            CuRect b{r.x+7,r.y+76+row*31.f,r.w-14,28};
            v.hits.emplace_back(b,Hit{Slot+slot});
            bool active=slot==v.slot;
            if(active || v.hover==Slot+slot)fill(b,cuOverlay(card,active?accent:text,.12f),4);
            char name[512]{};
            H->insertName(i,name,sizeof name);name[sizeof name-1]=0;
            label({b.x+8,b.y,23,28},(slot<9?"0":"")+num(slot+1),active?accent:muted,CU_FONT_DATA);
            label({b.x+35,b.y,b.w-55,28},name,active?accent:text);
            point(b.x+b.w-11,b.y+14,2.6f,!H->insertActive(i)?muted:H->insertBypassed(i)?amber:accent);
        }
        if(!n)label({r.x+14,r.y+78,r.w-28,24},tr("无插入效果","No inserts"),muted);
    }
    void params(CuRect r,CuInsert ins){
        if(!ins){
            label(r,tr("选择一条带插入效果的轨道","Select a track with inserts"),muted,CU_FONT_TITLE,CU_ALIGN_CENTER);
            return;
        }
        char name[512]{};
        H->insertName(ins,name,sizeof name);name[sizeof name-1]=0;
        const int total=std::clamp(H->paramCount(ins),0,1000000);
        const int cap=std::clamp(int((r.h-41)/31),1,24);
        v.pageSize=cap;
        v.offset=std::clamp(v.offset,0,std::max(0,((total-1)/cap)*cap));
        const int last=std::min(total,v.offset+cap);
        label({r.x,r.y,r.w-172,35},name,text,CU_FONT_BANNER);
        auto range=total?num(v.offset+1)+" – "+num(last)+"  /  "+num(total):"0";
        label({r.x+r.w-170,r.y,104,35},range,muted,CU_FONT_SMALL,CU_ALIGN_RIGHT);
        button({r.x+r.w-56,r.y+6,24,23},v.offset?Previous:None,"‹",v.offset?text:muted);
        button({r.x+r.w-27,r.y+6,24,23},last<total?Next:None,"›",last<total?text:muted);
        for(int k=v.offset;k<last;k++){
            CuParamInfo a{};
            if(H->paramInfo(ins,k,&a)!=0)continue;
            a.title[sizeof a.title-1]=0;
            double level=H->paramGet(ins,a.id);
            float y=r.y+39+(k-v.offset)*31.f;
            float title=r.w*.37f, bar=r.w*.36f;
            label({r.x,y,title-9,28},a.title,text);
            bool ok=std::isfinite(level) && level>=0 && level<=1;
            char value[256]{};
            if(ok)H->paramToString(ins,a.id,level,value,sizeof value);
            value[sizeof value-1]=0;
            const auto color=(a.flags&2)?muted:accent;
            fill({r.x+title,y+12,bar,4},line,2);
            if(ok){
                float size=bar*float(level);
                fill({r.x+title,y+12,size,4},color,2);
                point(r.x+title+size,y+14,3.3f,color);
            }
            label({r.x+title+bar+8,y,r.w-title-bar-9,28},!ok?"—":*value?string(value):percent(level),text,CU_FONT_DATA,CU_ALIGN_RIGHT);
        }
    }
    void graph(CuRect r,const Panel& p){
        const float x=r.x+37,y=r.y+8,w=r.w-47,h=r.h-31;
        if(w<=16 || h<=10 || p.size<2)return;
        const auto duration=p.points[p.size-1].ms;
        if(!duration)return;
        fill({x,y,w,h},base,3);
        for(int i=0;i<5;i++){
            const float a=y+i*h/4;
            fill({x,a,w,1},line);fill({x+i*w/4,y,1,h},line);
            if(i%2==0)label({r.x,a-8,32,16},num(100-i*25)+"%",muted,CU_FONT_SMALL,CU_ALIGN_RIGHT);
        }
        auto vertex=[&](unsigned i){
            return CuPoint{x+w*p.points[i].ms/duration,y+h*(1-p.points[i].level/1e9f)};
        };
        for(unsigned k=1;k<p.size;k++){
            auto a=vertex(k-1),b=vertex(k);
            // Bounded screen-space fill, independent of gesture duration.
            const float step=std::max(2.f,w/240);
            for(float u=a.x;u<b.x;u+=step){
                const float at=a.y+(b.y-a.y)*(u-a.x)/(b.x-a.x);
                fill({u,at,std::min(step,b.x-u),y+h-at},cuOverlay(base,accent,.16f));
            }
        }
        for(unsigned k=0;k<p.size;k++){
            auto a=vertex(k);
            if(k)H->drawLine(c,vertex(k-1),a,accent,2);
            point(a.x,a.y,4,accent);point(a.x,a.y,2,base);
        }
        if(p.running)fill({x+w*p.progress/duration,y,1.5f,h},text);
        label({x,y+h+2,64,20},"0 s",muted,CU_FONT_SMALL);
        label({x+w-90,y+h+2,90,20},seconds(duration),muted,CU_FONT_SMALL,CU_ALIGN_RIGHT);
    }
    void review(CuRect r,const Panel& p,uint64_t now){
        if(!p.running && !p.ticket){
            label(r,tr("在 Codex 中预览参数或曲线后，改动会出现在这里","Preview a parameter or curve in Codex to review it here"),muted,CU_FONT_LABEL,CU_ALIGN_CENTER);
            return;
        }
        bool page=!p.running && p.pending>1;
        label({r.x,r.y,r.w-(page?112:0),24},p.track+"   /   "+(p.quick?"QC ":"#")+num(p.slot)+"   /   "+p.source,muted);
        if(page){
            label({r.x+r.w-113,r.y,53,23},num(p.index+1)+" / "+num(p.pending),muted,CU_FONT_SMALL,CU_ALIGN_RIGHT);
            button({r.x+r.w-54,r.y,23,23},Previous,"‹",text);
            button({r.x+r.w-26,r.y,23,23},Next,"›",text);
        }
        string tag=p.running?tr("执行中","Running"):num(p.remaining)+tr(" 秒后过期"," s left");
        label({r.x,r.y+23,r.w-104,24},p.label,text,CU_FONT_BANNER);
        label({r.x+r.w-101,r.y+23,101,24},tag,p.running?accent:muted,CU_FONT_SMALL,CU_ALIGN_RIGHT);
        const float bottom=r.y+r.h-32;
        if(r.h<154 || r.w<290){
            label({r.x,r.y+54,r.w,30},tr("请放大面板查看完整预览","Enlarge the panel for review"),amber);
            return;
        }
        if(p.curve)graph({r.x,r.y+52,r.w,r.h-94},p);
        else{
            const float y=r.y+52+(r.h-94)*.5f;
            for(int i=0;i<2;i++){
                const auto& s=i?p.after:p.before;
                const double d=i?p.to:p.from;
                const float width=r.w*.44f,x=i?r.x+r.w-width:r.x;
                label({x,y-25,width,22},tr(i?"目标":"当前",i?"Target":"Current"),muted,CU_FONT_SMALL);
                label({x,y-5,width,23},(s.empty()?percent(d):s+"   ·   "+percent(d)),i?accent:text,CU_FONT_BANNER);
                fill({x,y+21,width,3},line,1);
                fill({x,y+21,width*float(d),3},i?accent:muted,1);
            }
            label({r.x+r.w*.44f,y-9,r.w*.12f,23},"→",muted,CU_FONT_BANNER,CU_ALIGN_CENTER);
        }
        if(p.running){
            label({r.x,bottom,r.w,29},tr("实时手势 · 请在宿主中核对写入结果","Live gesture · verify automation in Cubase"),accent);
            return;
        }
        const bool can=v.allowed && p.selected;
        const bool armed=v.armed==p.ticket && now<v.until;
        // Starting a live gesture on the canvas never manages playback.
        const char* description=!v.allowed?tr("只读","Read only"):!p.selected?tr("请选中目标轨","Select target"):
            p.autoWrite?tr("播放中确认 · 结束恢复 R/W","During playback · restore R/W"):
            p.curve?tr("需开启 W · 不自动播放","W required · no playback"):tr("单次调整","Single edit");
        label({r.x,bottom,r.w-176,29},description,muted,CU_FONT_SMALL);
        button({r.x+r.w-166,bottom,64,28},Reject,tr("丢弃","Discard"),muted,false,p.ticket);
        const char* title=p.autoWrite?(armed?tr("确认开 W","Confirm W"):tr("自动开 W","Auto W")):
            p.curve?(armed?tr("确认手势","Confirm"):tr("发送手势","Gesture")):
            (armed?tr("确认写入","Confirm"):tr("应用","Apply"));
        button({r.x+r.w-94,bottom,94,28},can?Accept:None,title,can?(armed?amber:accent):muted,can,p.ticket);
    }
    void render(){
        auto b=H->canvasBounds(c);
        const float w=b.w,h=b.h;
        fill(b,base);
        v.hits.clear();
        if(!current(c)){
            label(b,tr("请激活此工程","Activate this project"),muted,CU_FONT_TITLE,CU_ALIGN_CENTER);
            return;
        }
        const auto now=GetTickCount64();
        if(v.reset!=epoch){v=View{};v.reset=epoch;}
        auto p=cbread::snapshot(H,v.index);
        if((p.running && v.tab!=Review) || (p.serial && p.serial>v.newest)){
            v.tab=Review;v.newest=p.serial;v.armed=0;v.notice=0;
            if(!offline && !p.running)refresh(v);
        }
        if(w<160 || h<43)return;
        header(w,p,now);
        if(w<334 || h<217){
            label({0,45,w,h-45},tr("放大面板查看参数与预览","Expand to see details"),muted,CU_FONT_LABEL,CU_ALIGN_CENTER);
            return;
        }
        auto t=H->activeTrack();
        char name[512]{};
        if(t)H->trackName(t,name,sizeof name);
        name[sizeof name-1]=0;
        string track=*name?name:tr("未选择通道","No channel");
        std::vector<int> slots;
        int count=t?std::clamp(H->insertCount(t),0,256):0;
        for(int i=0;i<count;i++)if(H->insertAt(t,i))slots.push_back(i);
        if(std::find(slots.begin(),slots.end(),v.slot)==slots.end()){
            v.slot=slots.empty()?-1:slots[0];v.offset=0;
        }
        bool wide=w>=900,middle=w>=615;
        float left=middle?std::clamp(w*.22f,190.f,270.f):0;
        float right=wide?std::clamp(w*.225f,204.f,280.f):0;
        float height=h-64;
        if(middle)inserts({10,54,left,height},track,slots,t);
        if(wide)history({w-10-right,54,right,height},p);
        if(wide && v.tab==History)v.tab=Browse;
        const float x=middle?20+left:10;
        const float width=w-x-10-(wide?10+right:0);
        fill({x,54,width,height},card,5);
        for(int i=0;i<(wide?2:3);i++){
            const int id=Browse+i;
            const float a=x+13+89*i;
            string title=i==0?tr("插件参数","Parameters"):i==1?tr("写入预览","Preview"):tr("最近操作","Activity");
            if(i==1 && p.pending)title+="  "+num(p.pending);
            v.hits.emplace_back(CuRect{a,54,88,37},Hit{id});
            label({a,54,87,37},title,v.tab==id?accent:v.hover==id?text:muted,CU_FONT_TITLE);
            if(v.tab==id)fill({a,89,70,2},accent);
        }
        fill({x+12,91,width-24,1},line);
        CuRect content{x+14,99,width-28,height-55};
        if(v.tab==Review)review(content,p,now);
        else if(v.tab==History)history(content,p);
        else{
            if(!middle && slots.size()>1){
                label({content.x,content.y,content.w-74,25},track,muted);
                button({content.x+content.w-65,content.y,65,24},Slot+*std::next(slots.begin(),
                    (std::find(slots.begin(),slots.end(),v.slot)-slots.begin()+1)%slots.size()),tr("下一槽","Next FX"),text);
                content.y+=28;content.h-=28;
            }
            params(content,v.slot<0?nullptr:H->insertAt(t,v.slot));
        }
        if(now<v.notice){
            std::erase_if(v.hits,[](const auto& b){return b.second.action==Accept || b.second.action==Reject;});
            CuRect r{x+9,h-53,width-18,37};
            const char* msg=v.failed?tr("未确认写入，请核对目标和 W 状态","Check the target and W before previewing again"):
                tr("已处理，请核对最近操作","Processed · check Activity");
            fill(r,base,4);label(r,msg,v.failed?amber:accent,CU_FONT_LABEL,CU_ALIGN_CENTER);
        }
    }
};
void refresh(View& v){
    v.checked=GetTickCount64();
    v.allowed=!offline && cbread::permission(H);
}
void paint(void*,CuCanvas c) noexcept {
    if(!H)return;
    try{
        auto& v=views[c];
        if(v.reset!=epoch){v=View{};v.reset=epoch;}
        if(!v.checked && current(c))refresh(v);
        Ink(c,v).render();
    } catch(...) {views.erase(c);}
}
void tick(void*,CuCanvas c) noexcept {
    if(!H)return;
    try{
        auto& v=views[c];const auto now=GetTickCount64();
        if(now-v.tick<(cbread::isRunning()?65u:450u))return;
        v.tick=now;
        if(!offline && current(c) && v.checked && now-v.checked>=5000 && !cbread::isRunning())refresh(v);
        H->canvasInvalidate(c);
    }catch(...) {}
}
void mouse(void*,CuCanvas c,const CuMouseEvent* e) noexcept {
    if(!H || !e)return;
    try {
        auto it=views.find(c);
        if(it==views.end())return;
        auto& v=it->second;
        if(!current(c) || v.reset!=epoch || e->kind==CU_MOUSE_LEAVE || e->kind==CU_MOUSE_CAPTURE_LOST){
            v.down={};v.hover=0;v.armed=0;H->canvasInvalidate(c);return;
        }
        Hit hit=v.at(e->pos);
        if(e->kind==CU_MOUSE_MOVE){
            if(v.hover!=hit.action){v.hover=hit.action;H->canvasInvalidate(c);}
            if(CU_HOST_HAS_FN(H,canvasSetCursor))H->canvasSetCursor(c,hit.action?1:0);
            return;
        }
        if(e->buttons!=CU_BUTTON_LEFT)return;
        if(e->kind==CU_MOUSE_DOWN){
            v.down=hit;
            if(hit.action==Stop){cbread::stopAutomation();v.armed=0;H->canvasInvalidate(c);}
            return;
        }
        if(e->kind!=CU_MOUSE_UP)return;
        auto prev=v.down;v.down={};
        if(!hit.action || !(prev==hit))return;
        auto now=GetTickCount64();
        if(hit.action!=Accept)v.armed=0;
        if(hit.action>=Slot){v.slot=hit.action-Slot;v.offset=0;v.tab=Browse;}
        if(hit.action>=Browse && hit.action<=History){v.tab=hit.action;v.index=0;}
        if(hit.action==Refresh)refresh(v);
        if(hit.action==Later || hit.action==Earlier)v.first+=hit.action==Later?1:-1;
        if(hit.action==Previous || hit.action==Next){
            int step=hit.action==Next?1:-1;
            if(v.tab==Review){
                const auto p=cbread::snapshot(H,v.index);
                if(p.pending)v.index=(p.index+step+p.pending)%p.pending;
            }else{
                v.offset+=step*v.pageSize;
            }
        }
        if(!offline && hit.ticket && (hit.action==Accept || hit.action==Reject)){
            if(hit.action==Accept && (v.armed!=hit.ticket || now>=v.until)){
                v.armed=hit.ticket;v.until=now+5000;
            }else{
                v.armed=0;
                bool ok=cbread::decide(H,hit.ticket,hit.action==Accept?cbread::Decision::Commit:cbread::Decision::Discard);
                // Host callbacks may close or replace a canvas during an edit.
                if(!H || !views.contains(c))return;
                auto& liveView=views.at(c);
                liveView.notice=now+2200;liveView.failed=!ok;liveView.index=0;
                refresh(liveView);
            }
        }
        if(H)H->canvasInvalidate(c);
    }catch(...) {}
}
void destroyed(void*,CuCanvas c) noexcept {views.erase(c);}
void event(void*,CuEvent e) noexcept {
    if(!H)return;
    if(e==CU_EVENT_PROJECT_CHANGED || e==CU_EVENT_PROJECT_FILE_CHANGED || e==CU_EVENT_SHUTDOWN)++epoch;
    if(e==CU_EVENT_ACTIVE_TRACK_CHANGED || e==CU_EVENT_INSERTS_CHANGED){
        for(auto& pair:views){
            auto& v=pair.second;
            v.armed=0;v.down={};v.slot=-1;v.first=v.offset=0;
        }
    }
}
} // namespace

bool start(const CuHost* host,bool preview){
#define NEED(fn) if(!CU_HOST_HAS_FN(host,fn))return false
    NEED(zoneTabRegister);NEED(canvasBounds);NEED(canvasInvalidate);NEED(drawFillRect);
    NEED(drawText);NEED(drawCircle);NEED(drawLine);NEED(pushClip);NEED(popClip);NEED(styleColor);
    NEED(activeTrack);NEED(trackName);NEED(insertCount);NEED(insertAt);NEED(insertName);
    NEED(insertActive);NEED(insertBypassed);NEED(paramCount);NEED(paramInfo);NEED(paramGet);
    NEED(paramToString);NEED(subscribe);
#undef NEED
    if(host->subscribe(host,event,nullptr)<=0)return false;
    H=host;offline=preview;
    callbacks={};
    callbacks.paint=paint;callbacks.mouse=mouse;callbacks.timer=tick;
    callbacks.destroyed=destroyed;callbacks.detached=destroyed;
    CuZoneTabDesc tab{};
    tab.id="cubays_bridge.monitor";tab.title=L"Codex Bridge";tab.priority=1080;tab.canvas=&callbacks;
    if(H->zoneTabRegister(H,&tab)!=0){stop();return false;}
    return true;
}
bool registered() noexcept{return H!=nullptr;}
void stop() noexcept {H=nullptr;views.clear();offline=false;++epoch;}
} // namespace bridgePanel
