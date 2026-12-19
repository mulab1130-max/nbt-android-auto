// Host-only stress model of one immutable service table, concurrent readers,
// AA state changes and teardown. Does not require any vehicle data.
#include "call_popup.hpp"
#include <atomic>
#include <mutex>
#include <thread>
#include <cstdio>

namespace {
struct Service { unsigned slot[11]; };
const Service original={{0,1,2,3,4,5,6,7,8,9,10}};
const Service filtered={{0,1,12,3,4,5,6,7,8,9,10}};
std::atomic<const Service*> current(&original);
std::atomic<int> ready(0),errors(0),passed(0),skipped(0);
std::atomic<bool> start(false);
std::mutex mu;
callpopup::Session session;
bool enabled=false;
void reader(){
    ++ready;
    while(!start.load())std::this_thread::yield();
    for(int i=0;i<100000;i++){
        const Service* selected=current.load();
        for(int slot=0;slot<11;slot++)
            if(slot!=2&&selected->slot[slot]!=original.slot[slot])++errors;
        bool skip=false;
        if(selected==&filtered&&mu.try_lock()){
            if(enabled){
                const callpopup::Request kind=i%2?callpopup::Incoming:callpopup::Other;
                skip=session.decide(kind,7,true,true,true,2000);
                if(skip&&(kind!=callpopup::Incoming||session.parking||session.gear==2))++errors;
            }
            mu.unlock();
        }
        if(skip)++skipped;else ++passed;
    }
}
}
int main(){
    std::thread workers[4];
    for(int i=0;i<4;i++)workers[i]=std::thread(reader);
    while(ready.load()!=4)std::this_thread::yield();
    const Service* expected=&original;
    if(!current.compare_exchange_strong(expected,&filtered))return 1;
    session.park(false,0);
    session.shift(3,0);
    session.sample(true,true,2000);
    enabled=true;
    start.store(true);
    for(int i=0;i<10000;i++){
        std::lock_guard<std::mutex> lock(mu);
        session.park(i%3==0,0);
        session.shift(i%5==0?2:3,0);
        session.sample(i%7!=0,true,2000);
        if(i%11==0)session.revoke();
    }
    {
        std::lock_guard<std::mutex> lock(mu);
        enabled=false;
        session.revoke();
        expected=&filtered;
        if(!current.compare_exchange_strong(expected,&original))++errors;
    }
    for(int i=0;i<4;i++)workers[i].join();
    std::printf("4 readers, %d forwarded, %d suppressed, %d errors\n",
                passed.load(),skipped.load(),errors.load());
    return errors.load()||passed.load()+skipped.load()!=400000||current.load()!=&original;
}
