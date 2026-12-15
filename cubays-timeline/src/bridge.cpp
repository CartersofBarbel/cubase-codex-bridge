#include <windows.h>
#include <sddl.h>
#include "model.h"
#include <mutex>
#include <string>
#include <vector>
#include <cstring>
#include <atomic>

// A single outstanding, cancellable RPC. No Windows messages sent to the
// Cubase window, no network listener and no work on the audio thread.
namespace {
const CuHost* host = nullptr;
HANDLE pipeHandle=INVALID_HANDLE_VALUE, stopEvent=nullptr, doneEvent=nullptr, ioEvent=nullptr, worker=nullptr;
std::mutex gate;
uintptr_t sequence=0, pending=0;
cbread::Request request{};
cbread::Points incomingPoints{};
HANDLE clockWorker=nullptr,clockWake=nullptr;
std::atomic<bool> tickOutstanding{false};
void runTick(void*) {
    cbread::pump();
    tickOutstanding=false;
}
DWORD WINAPI runClock(void*) {
    HANDLE waits[]={stopEvent,clockWake};
    while(true){
        auto rc=WaitForMultipleObjects(2,waits,FALSE,cbread::isRunning()?20:INFINITE);
        if(rc==WAIT_OBJECT_0 || rc==WAIT_FAILED)return 0;
        if(rc==WAIT_TIMEOUT && cbread::isRunning() && !tickOutstanding.exchange(true))
            host->postToUi(host,runTick,nullptr);
    }
}
std::string response;
constexpr size_t maxReply=1024*1024;

HANDLE makePipe() {
    HANDLE token=nullptr;
    if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token))return INVALID_HANDLE_VALUE;
    DWORD len=0;
    GetTokenInformation(token,TokenLogonSid,nullptr,0,&len);
    std::vector<unsigned char> data(len);
    bool ok=len && GetTokenInformation(token,TokenLogonSid,data.data(),len,&len);
    CloseHandle(token);
    if(!ok) return INVALID_HANDLE_VALUE;
    auto* groups=reinterpret_cast<TOKEN_GROUPS*>(data.data());
    LPWSTR sid=nullptr;
    if(!groups->GroupCount || !ConvertSidToStringSidW(groups->Groups[0].Sid,&sid))return INVALID_HANDLE_VALUE;
    std::wstring acl=L"D:P(A;;GA;;;"; acl+=sid; acl+=L")";
    LocalFree(sid);
    PSECURITY_DESCRIPTOR desc=nullptr;
    if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(acl.c_str(),SDDL_REVISION_1,&desc,nullptr))
        return INVALID_HANDLE_VALUE;
    SECURITY_ATTRIBUTES sa{sizeof(sa),desc,FALSE};
    auto name=std::wstring(L"\\\\.\\pipe\\CubaysRead.v1.") + std::to_wstring(GetCurrentProcessId());
    HANDLE p=CreateNamedPipeW(name.c_str(),PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_REJECT_REMOTE_CLIENTS | PIPE_WAIT,1,65536,32768,1000,&sa);
    LocalFree(desc);
    return p;
}
void onUI(void* context) {
    const uintptr_t ticket=reinterpret_cast<uintptr_t>(context);
    cbread::Request q{};
    cbread::Points pts{};
    {
        std::lock_guard<std::mutex> lock(gate);
        if(!pending || pending!=ticket)return;
        q=request;pts=incomingPoints;
    }
    std::string result;
    try { result=cbread::query(host,q,pts); }
    catch (...) { result=R"({"ok":false,"error":"model_read_failed"})"; }
    {
        std::lock_guard<std::mutex> lock(gate);
        if(pending!=ticket)return;
        response=std::move(result); pending=0;
        SetEvent(doneEvent);
    }
}
std::string dispatch(const cbread::Request& q,const cbread::Points& pts) {
    if(!cbread::valid(q)) return R"({"ok":false,"error":"invalid_request"})";
    {
        std::lock_guard<std::mutex> lock(gate);
        ResetEvent(doneEvent);
        request=q;incomingPoints=pts;
        if(++sequence==0)++sequence;
        pending=sequence;
    }
    host->postToUi(host,onUI,reinterpret_cast<void*>(sequence));
    HANDLE waits[]={stopEvent,doneEvent};
    DWORD rc=WaitForMultipleObjects(2,waits,FALSE,4000);
    std::lock_guard<std::mutex> lock(gate);
    pending=0;
    if(rc!=WAIT_OBJECT_0+1) return R"({"ok":false,"error":"cubase_busy"})";
    return std::move(response);
}
enum class IO { Open, Read, Write };
bool transfer(IO type,void* buf,DWORD count,DWORD ms) {
    OVERLAPPED ov{}; ov.hEvent=ioEvent; ResetEvent(ioEvent);
    DWORD n=0;
    BOOL result=type==IO::Open?ConnectNamedPipe(pipeHandle,&ov):
        type==IO::Read?ReadFile(pipeHandle,buf,count,&n,&ov):WriteFile(pipeHandle,buf,count,&n,&ov);
    if(!result) {
        DWORD err=GetLastError();
        if(type==IO::Open && err==ERROR_PIPE_CONNECTED)return true;
        if(err!=ERROR_IO_PENDING)return false;
        HANDLE waits[]={stopEvent,ioEvent};
        if(WaitForMultipleObjects(2,waits,FALSE,ms)!=WAIT_OBJECT_0+1) {
            CancelIoEx(pipeHandle,&ov);
            GetOverlappedResult(pipeHandle,&ov,&n,TRUE);
            return false;
        }
        if(!GetOverlappedResult(pipeHandle,&ov,&n,FALSE))return false;
    }
    return type==IO::Open || n==count;
}
bool extraInput(const cbread::Request& q,cbread::Points& pts){
    if(q.op==cbread::PlanTimeline && q.slot==7){
        if(!cbread::valid(q))return false;
        pts.delta=std::make_shared<std::vector<cbread::Delta>>(q.limit);
        return transfer(IO::Read,pts.delta->data(),DWORD(sizeof(cbread::Delta)*q.limit),1600);
    }
    return (q.op!=cbread::PlanCurve&&q.op!=cbread::PlanQcCurve&&q.op!=cbread::PlanTimeline)
        || transfer(IO::Read,pts.p,sizeof pts.p,1500);
}
DWORD WINAPI serve(void*) {
    while(WaitForSingleObject(stopEvent,0)==WAIT_TIMEOUT) {
        try {
            cbread::Request q{};
            cbread::Points pts{};
            if(transfer(IO::Open,nullptr,0,INFINITE) && transfer(IO::Read,&q,sizeof(q),2000) &&
               extraInput(q,pts)) {
                auto reply=dispatch(q,pts);
                if(reply.size()>maxReply)reply=R"({"ok":false,"error":"reduce_page_size"})";
                uint32_t size=(uint32_t)reply.size();
                if(WaitForSingleObject(stopEvent,0)==WAIT_TIMEOUT &&
                    transfer(IO::Write,&size,4,1500) && transfer(IO::Write,reply.data(),size,2000)){
                    char ack;
                    transfer(IO::Read,&ack,1,1000); // let the peer finish reading before disconnect
                }
            }
        } catch(...) { /* A disconnected client never takes down the host. */ }
        DisconnectNamedPipe(pipeHandle);
    }
    return 0;
}
void stop() {
    cbread::stopAutomation();
    cbread::releaseTransport();
    if(stopEvent) SetEvent(stopEvent);
    if(clockWorker){WaitForSingleObject(clockWorker,INFINITE);CloseHandle(clockWorker);clockWorker=nullptr;}
    cbread::setSignal(nullptr);
    if(clockWake){CloseHandle(clockWake);clockWake=nullptr;}
    if(worker) {WaitForSingleObject(worker,INFINITE);CloseHandle(worker);worker=nullptr;}
    if(pipeHandle!=INVALID_HANDLE_VALUE) { CloseHandle(pipeHandle);pipeHandle=INVALID_HANDLE_VALUE; }
    for(HANDLE* h:{&stopEvent,&doneEvent,&ioEvent})if(*h){CloseHandle(*h);*h=nullptr;}
    cbread::projectChanged();
}
void onEvent(void*,CuEvent what) {
    if(what==CU_EVENT_PROJECT_CHANGED) cbread::projectChanged();
    if(what==CU_EVENT_SHUTDOWN && stopEvent){cbread::stopAutomation();cbread::releaseTransport();SetEvent(stopEvent);}
}
}
extern "C" CU_EXPORT int CubaysModMain(const CuHost* h) {
    if(!h || !CU_HOST_HAS_FN(h,log) || !CU_HOST_HAS_FN(h,postToUi) || !CU_HOST_HAS_FN(h,subscribe) ||
        !CU_HOST_HAS_FN(h,projectDir) || !CU_HOST_HAS_FN(h,trackList) || !CU_HOST_HAS_FN(h,trackInfo) ||
        !CU_HOST_HAS_FN(h,trackWatch) || !CU_HOST_HAS_FN(h,trackName) || !CU_HOST_HAS_FN(h,activeTrack) ||
        !CU_HOST_HAS_FN(h,insertCount) || !CU_HOST_HAS_FN(h,insertAt) || !CU_HOST_HAS_FN(h,insertName) ||
        !CU_HOST_HAS_FN(h,insertActive) || !CU_HOST_HAS_FN(h,insertBypassed) || !CU_HOST_HAS_FN(h,paramInfo) ||
        !CU_HOST_HAS_FN(h,paramCount) || !CU_HOST_HAS_FN(h,paramGet) || !CU_HOST_HAS_FN(h,paramToString))return 1;
    host=h;
    try {
        cbread::observeTransport(h);
        pipeHandle=makePipe();
        stopEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        doneEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        ioEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        clockWake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        cbread::setSignal(clockWake);
        if(clockWake && stopEvent)clockWorker=CreateThread(nullptr,0,runClock,nullptr,0,nullptr);
        if(pipeHandle!=INVALID_HANDLE_VALUE && stopEvent && doneEvent && ioEvent && clockWorker)
            worker=CreateThread(nullptr,0,serve,nullptr,0,nullptr);
    } catch(...) {}
    if(!worker) {
        host->log(host,CU_LOG_ERROR,"Cubase Bridge initialization failed (Win32 %lu)",GetLastError());
        stop();return 2;
    }
    host->subscribe(host,onEvent,nullptr);
    host->log(host,CU_LOG_INFO,"Cubase Bridge 2.2.0 ready, copy-scoped edits, logon-local pipe, pid=%lu",GetCurrentProcessId());
    return 0;
}
extern "C" CU_EXPORT void CubaysModExit() {stop();host=nullptr;}
