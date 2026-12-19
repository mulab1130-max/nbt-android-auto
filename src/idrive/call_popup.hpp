#ifndef F11_CALL_POPUP_HPP
#define F11_CALL_POPUP_HPP

namespace callpopup {
enum Request { Other, Incoming, Active };
// LegacyFW::openPopup tail-dispatches to the popup service. It preserves
// the PCC return PC but reorders the arguments. Check both before looking
// at any caller data. A manual PHONE request never qualifies by style alone.
inline Request origin(unsigned pc,unsigned style,unsigned type,unsigned option){
    if(type!=3||option!=0)return Other;
    if(pc==0x08672836u&&style==4)return Incoming;
    if(pc==0x086728f7u&&style==1)return Active;
    return Other;
}
struct View {
    bool android, focused, visible, driverLeft, parking, singleExternal;
    int gear;
    long long sinceParking;
    bool eligible() const {
        return android && focused && visible && !driverLeft && !parking &&
            singleExternal && (gear==1||gear==3||(gear>=5&&gear<=12)) && sinceParking>=1000;
    }
};

// Only automatic requests from the phone controller. Never consume a phone
// event, change the audio route, send a key or request focus.
struct Gate {
    unsigned id;
    long long started;
    bool matched;
    Gate():id(0),started(0),matched(false){}
    void clear(){id=0;started=0;matched=false;}
    void poll(bool allowed,bool up,long long now){
        if(!id)return;
        if(!allowed || now<started || (matched&&!up) || (!matched&&now-started>2000)){
            clear();return;
        }
        if(up)matched=true;
    }
    bool suppress(Request kind,unsigned ucid,const View& v,bool up,long long now){
        if(kind==Other)return false;
        poll(v.eligible(),up,now);
        if(!v.eligible() || !ucid || ucid>=0xffff){clear();return false;}
        if(kind==Incoming || (kind==Active && !id && !up)){
            // The BMW ring/dial notification precedes the audio connection (~320-350 ms
            // in F11 car logs). Allowing a fresh Active only when !id && !up covers
            // outgoing calls without ever suppressing mid-call popups after PDC/revoke.
            id=ucid;started=now;matched=up;return true;
        }
        if(ucid!=id || !matched){clear();return false;}
        return true;
    }
};
// All accesses are serialized by the plugin. Only the AA poller publishes
// a positive view. Parking, gear and focus events revoke it immediately.
struct Session {
    Gate gate;
    bool available,parking;
    int gear;
    long long sampled,protectedUntil;
    unsigned generation;
    Session():available(false),parking(true),gear(-1),sampled(0),protectedUntil(0),generation(0){}
    void revoke(){available=false;gate.clear();++generation;}
    void park(bool on,long long now){
        if(on||parking!=on){protectedUntil=now+1000;revoke();}
        parking=on;
    }
    void shift(int value,long long now){
        if(value==2||gear==2||value<1){protectedUntil=now+1000;revoke();}
        gear=value;
    }
    void sample(bool aa,bool up,long long now){
        sampled=now;
        if(!aa||parking||now<protectedUntil){revoke();return;}
        available=true;
        gate.poll(available,up,now);
    }
    bool decide(Request kind,unsigned id,bool external,bool up,bool live,long long now){
        if(kind==Other)return false;
        const bool fresh=available&&now>=sampled&&now-sampled<=600;
        const View view={fresh,fresh,live,!live,parking,external,gear,now-protectedUntil+1000};
        return gate.suppress(kind,id,view,up,now);
    }
};

}
#endif
