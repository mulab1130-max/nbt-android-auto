#include "call_popup.hpp"
using namespace callpopup;
#define CHECK(x) do { if(!(x))return __LINE__; } while(0)
int main(){
    const View aa={true,true,true,false,false,true,3,1000};
    Gate g;
    CHECK(origin(0x08672836,4,3,0)==Incoming);
    CHECK(origin(0x086728f7,1,3,0)==Active);
    CHECK(origin(0x08672836,1,3,0)==Other);
    CHECK(origin(0x086728f7,1,3,1)==Other);
    CHECK(origin(0,4,3,0)==Other);
    CHECK(!g.suppress(Other,7,aa,true,0));
    CHECK(!g.suppress(Active,7,aa,true,0));
    CHECK(g.suppress(Incoming,7,aa,false,1));
    g.poll(true,true,500);
    CHECK(g.suppress(Active,7,aa,true,600));
    CHECK(!g.suppress(Other,7,aa,true,650));
    CHECK(g.suppress(Active,7,aa,true,700));
    g.poll(true,false,710);
    CHECK(!g.suppress(Active,7,aa,true,750));
    CHECK(g.suppress(Incoming,7,aa,true,900));
    CHECK(!g.suppress(Active,8,aa,true,999));
    CHECK(g.suppress(Incoming,7,aa,false,1000));
    CHECK(!g.suppress(Active,7,aa,true,3001));
    CHECK(!g.suppress(Incoming,0,aa,true,4000));
    CHECK(!g.suppress(Incoming,65535,aa,true,4001));
    for(int i=0;i<9;++i){
        View v=aa;
        switch(i){
        case 0:v.android=false;break;
        case 1:v.focused=false;break;
        case 2:v.visible=false;break;
        case 3:v.driverLeft=true;break;
        case 4:v.parking=true;break;
        case 5:v.singleExternal=false;break;
        case 6:v.gear=2;break;
        case 7:v.gear=-1;break;
        case 8:v.sinceParking=999;break;
        }
        CHECK(g.suppress(Incoming,7,aa,true,5000));
        CHECK(!g.suppress(Active,7,v,true,5100));
        CHECK(!g.suppress(Active,7,aa,true,5200));
        CHECK(!g.suppress(Incoming,7,v,true,5300));
    }
    Session s;
    s.sample(true,false,0);
    CHECK(!s.decide(Incoming,7,true,false,true,1));
    s.park(false,50);
    s.shift(3,100);
    s.sample(true,false,1049);
    CHECK(!s.decide(Incoming,7,true,false,true,1049));
    s.sample(true,false,1050);
    CHECK(s.decide(Incoming,7,true,false,true,1050));
    CHECK(s.decide(Active,7,true,true,true,1060));
    s.park(true,1070);
    CHECK(!s.decide(Active,7,true,true,true,1071));
    s.park(false,1090);
    s.sample(true,true,2089);
    CHECK(!s.decide(Incoming,8,true,true,true,2089));
    s.sample(true,true,2090);
    CHECK(!s.decide(Active,7,true,true,true,2090));
    CHECK(s.decide(Incoming,8,true,true,true,2090));
    s.shift(2,2100);
    CHECK(!s.decide(Incoming,8,true,true,true,2101));
    s.shift(1,2110);
    s.sample(true,true,3109);
    CHECK(!s.decide(Incoming,8,true,true,true,3109));
    s.sample(true,true,3110);
    CHECK(s.decide(Incoming,8,true,true,true,3110));
    s.revoke();
    CHECK(!s.decide(Active,8,true,true,true,3111));
    s.sample(true,false,4000);
    CHECK(!s.decide(Incoming,9,true,false,true,4601));
    CHECK(!s.decide(Incoming,9,true,false,true,3999));
    s.sample(true,true,5000);
    CHECK(!s.decide(Incoming,9,true,true,false,5000));
    CHECK(!s.decide(Incoming,9,false,true,true,5010));
    s.sample(false,true,5020);
    CHECK(!s.decide(Incoming,9,true,true,true,5020));
    // Outgoing call: fresh Active arrives before kCall (up=false), then follow-up Active after up=true.
    s.sample(true,false,6000);
    CHECK(s.decide(Active,10,true,false,true,6000));
    s.sample(true,true,6350);
    CHECK(s.decide(Active,10,true,true,true,6500));
    CHECK(!s.decide(Active,11,true,true,true,6550));
    s.sample(true,false,7000);
    // Mid-call Active with up=true and no tracked id still passes through to BMW.
    CHECK(!s.decide(Active,12,true,true,true,7050));
    return 0;
}
