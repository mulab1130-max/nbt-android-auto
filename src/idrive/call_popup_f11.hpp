// Included once by aa_entry_plugin.cpp. F11 HU_NBT image only.
// Keep the original program text, global vtables and state manager untouched.
// aa_loader.c keeps the plugin loaded until process exit. The table and the
// original dispatch address remain valid even for a reader delayed by destroy.
namespace cid {
typedef unsigned Word;
typedef char RequireX86[(sizeof(void*)==4 && sizeof(Word)==4)?1:-1];
static const Word originalTable=0x0961a660u,originalOpen=0x08992394u;
static const char off[]="/var/opt/hmi/data/rw/NbtAndroidAutoRT/cid-popup.off";
static pthread_mutex_t mu=PTHREAD_MUTEX_INITIALIZER;
static callpopup::Session session;
static Word table[2+11];
static Word* owner=0;
static bool stopped=false,attempted=false;
static bool absent(const char* path){return access(path,F_OK)<0&&errno==ENOENT;}

// LegacyFW::openPopup uses a tail jump into CHmiPopupService. Its service
// interface is nine stack words, not the twelve at the PCC call sites.
typedef Word (*Open)(Word*,Word,Word,Word,Word,Word,Word,Word,Word);
static bool externalCall(const unsigned char* frame,callpopup::Request kind,
                         Word activity,Word& id){
    // Only called for the two verified PCC return addresses. The caller
    // owns the controller, current entry and activity throughout this call.
    const Word* pcc=*(const Word* const*)(frame+8);
    if(!pcc||pcc[0]!=0x0957c688u)return false;
    const Word* popup=(const Word*)pcc[(kind==callpopup::Incoming?0x54:0x64)/4];
    const Word* calls=(const Word*)pcc[0x38/4];
    if(!popup||popup[1]!=activity||!calls||calls[0x34/4]!=1)return false;
    id=*(const unsigned short*)(frame-0x1c);
    // Same read-only predicate as PCC's noNADCall. Don't guess from the
    // ring connection file, which can be published after this request.
    typedef unsigned char (*HasNad)(const Word*);
    return !((HasNad)0x0904491cu)(calls);
}
static __attribute__((noinline)) Word openPhone(Word* self,Word state,Word type,
        Word activity,Word style,Word option,Word a,Word b,Word c){
    const Word pc=(Word)__builtin_return_address(0);
    const callpopup::Request kind=callpopup::origin(pc,style,type,option);
    if(kind!=callpopup::Other){
        const int saved=errno;
        // No filesystem calls or HMI lookups under the session lock. A
        // concurrent PDC or leave event must be able to revoke the view.
        bool skip=false,check=false;
        unsigned generation=0;
        if(pthread_mutex_trylock(&mu)==0){
            check=!stopped&&owner==self&&session.available;
            generation=session.generation;
            pthread_mutex_unlock(&mu);
        }
        if(check){
            Word id=0;
            const unsigned char* frame=(const unsigned char*)__builtin_frame_address(1);
            const bool external=externalCall(frame,kind,activity,id);
            const bool up=access(kCall,F_OK)==0;
            const bool live=(up||errno==ENOENT)&&absent(off)&&absent(kHidden)&&
                absent(kPhoneBack)&&absent(kLeave);
            if(pthread_mutex_trylock(&mu)==0){
                if(!stopped&&owner==self&&generation==session.generation)
                    skip=session.decide(kind,id,external,up,live,now_ms());
                pthread_mutex_unlock(&mu);
            }
        }
        plog(skip?"CID automatic phone popup skipped":"CID automatic phone popup passed",kind);
        errno=saved;
        // Only the two PCC calls discard the result. Do not queue a blocked
        // popup for reappearance and never consume a phone or key event.
        if(skip)return 0;
    }
    return ((Open)originalOpen)(self,state,type,activity,style,option,a,b,c);
}

static Word pageCrc(Word base){
    Word crc=~0u;
    for(unsigned i=0;i<4096;i++){
        crc^=((const unsigned char*)base)[i];
        for(int bit=0;bit<8;bit++)crc=(crc>>1)^((crc&1)?0xedb88320u:0u);
    }
    return ~crc;
}
static bool imageMatches(const OeMap* maps,int count){
    static const Word pages[][2]={
        {0x08672000u,0xae3bc5d8u},{0x080bc000u,0x84e729b8u},
        {0x09044000u,0x64c3b5f8u},{0x08992000u,0x546fe928u},
        {0x0961a000u,0x3915b7d1u},{0x0957c000u,0x5dff2a33u}
    };
    for(unsigned p=0;p<sizeof(pages)/sizeof(pages[0]);++p){
        const Word base=pages[p][0];
        bool found=false;
        for(int i=0;i<count;i++){
            if(maps[i].start<=base && maps[i].end>=base+4096 && !maps[i].w &&
               (p>=4||maps[i].x)){found=true;break;}
        }
        if(!found||pageCrc(base)!=pages[p][1])return false;
    }
    return true;
}

// g_oeMu protects the existing context and oeMaps scratch space. Use the
// same context lookup as the OE integration, without scanning heap objects.
static __attribute__((noinline)) bool bind(const OeMap* maps,int n,Word ctx){
    if(!imageMatches(maps,n))return false;
    if(!ctx||!oeInMaps(maps,n,ctx,0)||!oeInMaps(maps,n,ctx+3,0))return false;
    const Word vt=*(const Word*)ctx;
    if(!oeInRodata(maps,n,vt)||!oeInRodata(maps,n,vt+19))return false;
    const Word get=((const Word*)vt)[4];
    if(!oeInMaps(maps,n,get,1))return false;
    typedef Word* (*GetService)(Word,int);
    Word* const service=((GetService)get)(ctx,23);
    if(!service||((Word)service&3u))return false;
    bool writable=false;
    for(int i=0;i<n;i++)
        if(maps[i].w&&!maps[i].x&&maps[i].start<=(Word)service&&
           maps[i].end>=(Word)service+sizeof(Word)){writable=true;break;}
    if(!writable||*service!=originalTable)return false;
    const Word* orig=(const Word*)originalTable;
    if(orig[-2]!=0||orig[-1]!=0x0961a728u||orig[2]!=originalOpen||orig[11]!=0xfffffffcu)
        return false;
    for(int i=0;i<11;i++)if(!oeInMaps(maps,n,orig[i],1))return false;
    memcpy(table,orig-2,sizeof table);
    table[2+2]=(Word)&openPhone;
    // Publish once. Never edit the copy after publication. No PROT changes,
    // thread suspension, partial instruction writes or repeated re-binding.
    pthread_mutex_lock(&mu);
    const bool bound=!stopped&&__sync_bool_compare_and_swap(service,originalTable,(Word)&table[2]);
    if(bound)owner=service;
    pthread_mutex_unlock(&mu);
    return bound;
}
}
static void cidParking(bool busy){
    pthread_mutex_lock(&cid::mu);
    cid::session.park(busy,now_ms());
    pthread_mutex_unlock(&cid::mu);
}
static void cidGear(int gear){
    pthread_mutex_lock(&cid::mu);
    cid::session.shift(gear,now_ms());
    pthread_mutex_unlock(&cid::mu);
}
static void cidLeave(){
    pthread_mutex_lock(&cid::mu);
    cid::session.revoke();
    pthread_mutex_unlock(&cid::mu);
}
static void cidTick(bool running,bool up,long long now){
    using namespace cid;
    const bool enabled=running&&g_slot&&absent(off)&&
        access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-6wa",F_OK)==0;
    pthread_mutex_lock(&mu);
    const bool pending=enabled&&!attempted&&!stopped;
    pthread_mutex_unlock(&mu);
    if(pending){
        pthread_mutex_lock(&g_oeMu);
        if(g_oeHooked&&g_oeAppMgrHooked&&g_oeSvcObj&&g_oeSvcCtxOff>=0){
            static OeMap maps[1024];
            const int n=oeMaps(maps,1024);
            pthread_mutex_lock(&mu);
            const bool start=!stopped&&!attempted;
            if(start)attempted=true;
            pthread_mutex_unlock(&mu);
            if(start){
                const bool bound=bind(maps,n,g_oeSvcObj+(Word)g_oeSvcCtxOff);
                plog(bound?"CID F11 popup adapter ready":"CID F11 adapter unavailable, BMW retained");
            }
        }
        pthread_mutex_unlock(&g_oeMu);
    }
    const bool visible=enabled&&absent(kLeave)&&absent(kHidden);
    pthread_mutex_lock(&mu);
    const bool aa=visible&&owner&&!stopped&&entry.holdFocused()&&entry.holdVisible()&&
        !entry.menuMask&&g_driverLeftMs<entry.lastFocusMs&&!g_pdcActive&&!g_pdcBack&&
        !g_pdcReturnUntil&&now-g_pdcOffMs>=1000;
    session.sample(aa,up,now);
    pthread_mutex_unlock(&mu);
}
static __attribute__((noinline)) void cidStop(){
    using namespace cid;
    pthread_mutex_lock(&mu);
    stopped=true;
    session.revoke();
    if(owner){
        const bool restored=__sync_bool_compare_and_swap(owner,(Word)&table[2],originalTable);
        owner=0;
        plog(restored?"CID F11 original popup service restored":"CID F11 service changed, left untouched");
    }
    pthread_mutex_unlock(&mu);
}
