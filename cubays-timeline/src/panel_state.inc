// This file shares the UI-thread plan store with the named pipe.
// Never export panel tickets, parameter text or activity through another channel.
struct Journal {
    std::array<Entry,8> recent{};
    int count=0;
    uint64_t lastRequest=0;
} journal;
uint64_t previewSerial=0;
bool displayable(const Plan& p) {
    return p.req.op==PlanParam || p.req.op==PlanQuick ||
           p.req.op==PlanCurve || p.req.op==PlanQcCurve;
}
void record(Activity action,const Plan& p) noexcept {
    if(!displayable(p))return;
    try {
        SYSTEMTIME t{};GetLocalTime(&t);
        char when[12]{};
        snprintf(when,sizeof when,"%02d:%02d:%02d",t.wHour,t.wMinute,t.wSecond);
        Entry item{action,when,p.label,p.trackName};
        auto& rows=journal.recent;
        std::move_backward(rows.begin(),rows.end()-1,rows.end());
        rows[0]=std::move(item);
        journal.count=std::min(journal.count+1,int(rows.size()));
    } catch(...) {} // a display failure must not change the disposition of an edit
}
