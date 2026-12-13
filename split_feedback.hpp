#pragma once
// Return effects to the physical controller used for the command.
// Sample committed changes, never held buttons or the other camera's state.
namespace feedback {
#if MENU_DATA_ADDRESS
using SetState=U32 (__attribute__((stdcall)) *)(U32,const U32*);
struct Motor {
    U32 slot,time,health,item,count,impact,shot,output;
};
struct State { SetState send; Motor motor[2]; };
static_assert(0xa0+sizeof(State)<=0xe8);
inline State& state() { return *reinterpret_cast<State*>(PAD_FEEDBACK); }
struct Envelope {
    U32 reserve,interval,lastFire,length,low,high,loss,hitLength,reload;
};
struct Dynamics { Envelope player[2]; U32 probeTick,port; };
static_assert(sizeof(Dynamics)<=0x200);
inline Dynamics& dynamics() {
    return *reinterpret_cast<Dynamics*>(MENU_DATA_ADDRESS+SPLIT_ARMORY_OFFSET+0x207000);
}
inline U32 cap(U32 x,U32 max) { return x<max ? x : max; }
// Gain is 0..256. Hold the initial edge across one slow frame and then decay.
inline U32 pulse(U32 end,U32 now,U32 length) {
    const U32 remaining=end-now;
    if (!length || remaining>length || !remaining) return 0;
    if (length<=22 || remaining>=length-22) return 256;
    return remaining*256/(length-22);
}
inline U32 read(U32 addr) {return *reinterpret_cast<const U32*>(addr);}
void write(Motor& m,U32 value,bool active=false,U32 pulse=0) {
    if (m.slot>=6) {
        native_ps::send(m.slot,active ? 1+(&m-state().motor) : 0,value,pulse);
        m.output=value;
        return;
    }
    if (value && native_ps::state().call &&
            !(native_ps::state().call(pad_api::Settings,0,nullptr)&pad_api::Vibration)) value=0;
    if (m.output==value || !m.slot || m.slot>4 || !state().send) return;
    // The packed little-endian WORDs are low and high frequency motors.
    m.output=state().send(m.slot-1,&value)==0 ? value : 0;
}
void clear(Motor& m) {
    write(m,0);
    dynamics().player[&m-state().motor]={};
    m={};
}
void stop() { for (auto& motor:state().motor) clear(motor); }
void fired(Motor& m,Envelope& e,U32 now) {
    // These are the current game's item tuning fields. Fall back to a short
    // neutral pulse for a missing definition or unsupported scripted item.
    const U32 def=read(0x1d39e70+4*(m.item&255u));
    U32 power=def ? read(def+0x238) : 0;
    U32 period=def ? read(def+0x258) : 0;
    if (!power || power>10000) power=25;
    if (period<30 || period>4000) period=100;
    power=cap(power,100);
    const U32 gap=now-e.lastFire;
    if (e.lastFire && gap>=25 && gap<period*2) {
        const U32 prev=e.interval ? e.interval : period;
        period=(prev+2*gap+period)/4;
    }
    e.interval=period;
    e.lastFire=now;
    // Leave a trough between repeated events even during a sustained burst.
    e.length=cap(41+power/2+cap(period,650)/12,period*3/4);
    e.low=4700+power*280+cap(period,650)*18;
    e.high=19500+power*330+cap(period,320)*18;
    m.shot=now+e.length;
    e.reload=0;
}
void sample(GuestInput& input,U32 seat,U32 slot,bool blocked) {
    if (!state().send && !native_ps::state().call) return;
    auto& m=state().motor[seat];
    const U32 players=read(0x9310f0);
    if ((players!=1 && players!=2) || *reinterpret_cast<const U8*>(0xa98aac) ||
        !input.cachedFocused || (read(CAMPAIGN_PLAYING) && !read(CAMPAIGN_STATE+8))) {
        stop();
        return;
    }
    if (players==1 && state().motor[1].slot) clear(state().motor[1]);
    if (seat>=players || !local_menu::playing(seat)) { clear(m); return; }
    if (m.slot!=slot || blocked) clear(m);
    if (blocked || slot<1 || (slot>4 && !native_ps::has(slot))) return;
    if (state().motor[1-seat].slot==slot) clear(state().motor[1-seat]);
    const U32 ps=seat ? 0x138ce0c : 0x1381d48;
    const U32 ent=0x1197ad8+seat*0x270;
    if (read(ent+0x10c)!=ps || read(ps+0x104)!=seat) { clear(m); return; }
    const auto now=nowTicks(input);
    auto& e=dynamics().player[seat];
    U32 reserve=~0u;
    U32 health=read(ent+0x150),item=read(ps+0x330),count=~0u;
    if (health>0x7fffffff) health=0;
    for (U32 i=0;i<15 && item;++i) {
        const U32 clip=ps+0x3cc+i*12;
        const U32 pool=ps+0x354+i*8;
        if ((read(clip)&255u)==(item&255u)) count=read(clip+4);
        if ((read(pool)&255u)==(item&255u)) reserve=read(pool+4);
        if (count!=~0u && reserve!=~0u) break;
    }
    if (m.slot && read(ps)>=m.time && read(ps)-m.time<300) {
        if (health<m.health) {
            e.loss=cap(m.health-health,100);
            e.hitLength=78+e.loss*2;
            m.impact=now+e.hitLength;
        }
        if (m.item!=item || count==~0u || m.count==~0u) {
            e.length=e.lastFire=e.interval=e.reload=0;
        } else if (count<m.count && health) fired(m,e,now);
        else if (count>m.count && reserve<e.reserve && e.reserve!=~0u && health)
            e.reload=now+152;
    } else { m.impact=m.shot=0; e={}; }
    e.reserve=reserve;
    m.slot=slot; m.time=read(ps); m.item=item; m.health=health; m.count=count;
    const U32 hit=pulse(m.impact,now,e.hitLength),fire=pulse(m.shot,now,e.length);
    const U32 latch=e.reload ? pulse(e.reload-106,now,46) : 0;
    const U32 settle=e.reload ? pulse(e.reload,now,64) : 0;
    const U32 low=((16000+e.loss*475)*hit+e.low*fire+5700*latch+13200*settle)>>8;
    const U32 high=((7200+e.loss*185)*hit+e.high*fire+22200*latch+8400*settle)>>8;
    U32 status=(fire*e.high>>8)|(cap(health,100)<<16)|(cap(hit,255)<<24);
    write(m,cap(low,65535) | (cap(high,65535)<<16),health!=0,status);
}
#else
inline void stop() {}
inline void sample(GuestInput&,U32,U32,bool) {}
#endif
}
