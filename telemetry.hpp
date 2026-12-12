// DriveHUD VI v1, GPL-3.0-or-later. Read-only, Xbox Series master 1.0.2.1.
// Seat lookup ported from iceboerg00/larp-amd amd-4.6.1 mousehook.rs
// (Darner / TrustNo1). Engine and transmission reads adapted from
// Suxto/ForzaSpeedoVI v1.0.0 and ReVIctory.
namespace {
template<class T> T get(uintptr_t addr,T fallback={}) {
    T out{}; return safe_read(addr,out)?out:fallback;
}
bool valid(uintptr_t v) {return v>=0x10000 && v<0x7fffffffffffull && !(v&3);}
bool driver(uintptr_t base,uintptr_t ped,uint32_t vehicle) {
    constexpr uint32_t mask=0x1ffff;
    if((vehicle&0x3e0000)!=0x40000 || (vehicle&mask)==mask) return false;
    auto reg=base+0xabbf3b0+((vehicle>>17)&31)*0x238;
    auto stride=get<uint32_t>(reg+0x14);
    auto slot=get<uint8_t>(reg+0x77,255);
    auto map=get<uintptr_t>(reg+0x20),pools=get<uintptr_t>(reg+0x30);
    if(slot==255 || stride>512 || slot>=stride || !valid(pools) || map<0x10000 || map>>47 || (map&1)) return false;
    auto index=get<uint16_t>(map+2*((vehicle&mask)*stride+slot),65535);
    auto storage=get<uintptr_t>(pools+16*slot);
    auto size=get<uint64_t>(pools+16*slot+8);
    if(index==65535 || !valid(storage) || !size || size>0x40000) return false;
    auto seats=storage+index*size+0x40;
    auto seat=get<uint8_t>(seats,255);
    if(seat>15) return false;
    auto ref=get<uint32_t>(seats+0x44+4*seat,mask);
    auto id=ref&mask;
    if(id==mask) return false;
    auto pool=get<uintptr_t>(base+0xabb6918);
    if(!valid(pool)) pool=get<uintptr_t>(base+0xabbe7d8);
    if(!valid(pool)) return false;
    auto start=get<uintptr_t>(pool), flags=get<uintptr_t>(pool+0x28);
    auto width=get<uint32_t>(pool+8),occupied=get<uint32_t>(pool+0x30);
    if(!valid(start)||!valid(flags)||!occupied||!width||width>0x40000) return false;
    auto flag=get<uint32_t>(flags+4*id);
    return (flag&occupied)==occupied && (flag&0x07fe0000)==(ref&0xfffe0000)
        && start+uintptr_t(id)*width==ped && get<uint8_t>(ped+0x30)==3;
}
struct Sample {
    uint32_t id=0;
    uint64_t model=0;
    uint32_t category=0;
    bool driving=false,hb=false;
    float mps=0,forward=0,rpm=0,limit=0,throttle=0,brake=0;
    int gear=-2,top=0;
};
bool check_build(uintptr_t game_base) {
    auto check_sig = [&](uintptr_t rva, const uint8_t* expect, size_t n) -> bool {
        uint8_t buf[16]{};
        return safe_read_bytes(game_base + rva, buf, n) && std::memcmp(buf, expect, n) == 0;
    };
    const uint8_t sig_trans[16] = { 0x89,0xc8,0x25,0x00,0x00,0x3e,0x00,0x3d,0x00,0x00,0x04,0x00,0x75,0x3a,0x81,0xe1 };
    const uint8_t sig_thr[16]   = { 0x48,0x83,0xec,0x28,0x48,0x8d,0x54,0x24,0x20,0x49,0xb8,0x00,0x00,0x00,0x00,0xdc };
    const uint8_t sig_brk[16]   = { 0x48,0x83,0xec,0x28,0x48,0x8d,0x54,0x24,0x20,0x49,0xb8,0x00,0x00,0x00,0x00,0x3c };
    const uint8_t sig_hb[16]    = { 0x56,0x48,0x83,0xec,0x30,0x48,0x8d,0x74,0x24,0x28,0x49,0xb8,0x00,0x00,0x00,0x00 };
    return check_sig(OFF_SIG_CHECK,SIG_1021,16) &&
        check_sig(RVA_VEH_TRANSMISSION, sig_trans, 16) &&
        check_sig(RVA_VEH_GET_THROTTLE, sig_thr, 16) &&
        check_sig(RVA_VEH_GET_BRAKE,    sig_brk, 16) &&
        check_sig(RVA_VEH_IS_HANDBRAKE, sig_hb, 16);

}
bool sample_impl(uintptr_t game_base,Sample& s) {
    if(!is_in_play(game_base)||get<uint32_t>(game_base+0x07453ed0))return false;
    auto ped=get<uintptr_t>(game_base+OFF_PLAYER_PED);
    if(!valid(ped)||get<uint8_t>(ped+OFF_ENTITY_TYPE)!=3)return false;
    auto ped_id=get<uint32_t>(ped+OFF_ENTITY_ID);
    if((ped_id&0x3e0000)!=0x60000)return false;
    auto fn_ped_veh_seated = reinterpret_cast<FnEntityToComp>(game_base + RVA_PED_VEH_SEATED);
    auto fn_ecs_dyn52      = reinterpret_cast<FnEntityToComp>(game_base + RVA_ECS_DYN_KIND52);
    auto fn_entity_get_vel = reinterpret_cast<FnEntityGetVel>(game_base + RVA_ENTITY_GET_VEL);
    auto fn_veh_parts      = reinterpret_cast<FnEntityToComp>(game_base + RVA_VEHICLE_PARTS);
    auto fn_veh_trans      = reinterpret_cast<FnEntityToComp>(game_base + RVA_VEH_TRANSMISSION);
    auto fn_veh_controls   = reinterpret_cast<FnEntityToComp>(game_base + RVA_VEH_CONTROLS);
    auto fn_get_throttle   = reinterpret_cast<FnCtrlF32>(game_base + RVA_VEH_GET_THROTTLE);
    auto fn_get_brake      = reinterpret_cast<FnCtrlF32>(game_base + RVA_VEH_GET_BRAKE);
    auto fn_is_handbrake   = reinterpret_cast<FnCtrlBool>(game_base + RVA_VEH_IS_HANDBRAKE);


    auto veh=fn_ped_veh_seated(ped_id);
    if(!valid(veh)||get<uint8_t>(veh+OFF_ENTITY_TYPE)!=2)return false;
    auto id=get<uint32_t>(veh+OFF_ENTITY_ID);
    if((id&0x3e0000)!=0x40000||(id&0x1ffff)==0x1ffff)return false;
    auto model=get<uintptr_t>(veh+0x20);
    if(valid(model)&&(get<uint8_t>(model+0x99)&7)==5) {
        s.model=get<uint64_t>(model+8);
        s.category=get<uint32_t>(model+0xc8);
        auto type=get<uint32_t>(model+0x1dc,255);
        if(type==1 || type==5 || type==6 || (type>=8 && type<=13))return false;
    }
    s.id=id;
    s.driving=driver(game_base,ped,id);
    auto dyn=fn_ecs_dyn52(id);
    if(!valid(dyn))return false;
    Vec4f vel{};
    fn_entity_get_vel(dyn,&vel);
    auto a=vel.v;
    s.mps=std::sqrt(a[0]*a[0]+a[1]*a[1]+a[2]*a[2]);
    if(!std::isfinite(s.mps)||s.mps>500)return false;
    if(!s.driving)return true;
    float f[3]{};
    if(safe_read(veh+OFF_ENTITY_FWD,f))s.forward=a[0]*f[0]+a[1]*f[1]+a[2]*f[2];
    auto parts=fn_veh_parts(id);
    if(valid(parts)){
        auto engines=get<uintptr_t>(parts+0xf0);
        auto count=std::min(get<uint32_t>(parts+0xec),4u);
        if(valid(engines))for(unsigned i=0;i<count;++i){
            auto e=engines+i*0x120;
            auto cur=get<float>(e+0x34,-1),lim=get<float>(e+0x70);
            if(cur>=0 && cur<6000 && lim>10 && lim<6000 && cur*30/PI>=s.rpm){
                s.rpm=cur*30/PI;s.limit=lim*30/PI;
            }
        }
    }
    auto trans=fn_veh_trans(id);
    if(valid(trans)){
        int cur,n,top,rev,first;
        if(safe_read(trans+0xd4,cur)&&safe_read(trans+0xe4,n)&&safe_read(trans+0xe8,top)
          &&safe_read(trans+0xf4,rev)&&safe_read(trans+0xf8,first)
          &&cur>=-1&&cur<=32&&top>=-1&&top<=32&&first>=0&&first<=32&&rev>=-1&&rev<=32){
            int gear=decode_gear(cur,rev,first,top,n,s.top);
            if((s.top>0||rev>=0) && gear<=s.top)s.gear=gear;
        }
    }
    auto controls=fn_veh_controls(id);
    if(valid(controls)){
        auto clean=[](float v){return std::isfinite(v)?std::min(1.f,std::abs(v)):0.f;};
        s.throttle=clean(fn_get_throttle(controls));
        s.brake=clean(fn_get_brake(controls));
        s.hb=fn_is_handbrake(controls)!=0;
    }
    return get<uint32_t>(veh+OFF_ENTITY_ID)==id && get<uintptr_t>(game_base+OFF_PLAYER_PED)==ped;
}
// Fail closed if a vehicle disappears while querying the engine.
bool sample(uintptr_t base, Sample& s) {
    __try {return sample_impl(base,s);}
    __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){return false;}
}
// Model keys and broad class labels for Series 1.0.2.1 from
// shyncf-source, vehicles.tsv (see CREDITS.md).
// Dial ranges are display presets, not measured vehicle speed limits.
int range_kmh(uint64_t model,uint32_t category){
    switch(model){
        case 0xDA58F0E6EFC40711ULL: return 300; // animus
        case 0x4892BE1F9E76DE37ULL: return 300; // banshee
        case 0x006FB8715D528CAEULL: return 300; // buffalo6
        case 0xAB50F48174204E80ULL: return 300; // carbonizzare
        case 0xA7F6AF9F0637077CULL: return 300; // cheetah2
        case 0xF061C09618DF81F2ULL: return 300; // comet7
        case 0xD13C87879EDBAE35ULL: return 300; // cometretro
        case 0x96F79E5E3405B7E9ULL: return 300; // coquette4
        case 0xEAAF21F38026627DULL: return 300; // coquette
        case 0x321B763D05866BADULL: return 300; // cypher
        case 0xC9B18CF6B7CCF553ULL: return 300; // dominator7
        case 0x72D7BF7ED381CA0CULL: return 300; // dominator9
        case 0x23C17EE8ED35894AULL: return 300; // drafter
        case 0xD3A19CECE719C563ULL: return 300; // elegy
        case 0xD8AD81C94214C243ULL: return 300; // fr36
        case 0x1E4C5B339626C217ULL: return 300; // gauntlet4
        case 0x89A0FB6C8537830EULL: return 300; // gauntlet5
        case 0x45F41128D3E3CCE2ULL: return 300; // growler
        case 0x541613F9417C82BAULL: return 300; // infernus2
        case 0x910B1F8191B0BE04ULL: return 300; // jugular
        case 0x7BC49229355A3150ULL: return 300; // mambagt
        case 0xE37CF089BDAFE9F0ULL: return 300; // neon
        case 0xD97CB42A0C5CC67DULL: return 300; // paragon
        case 0xF2126B1FE8E6E83CULL: return 300; // raiden
        case 0x503D4B6178ED53FFULL: return 300; // schafter3
        case 0x17E47FD641C94862ULL: return 300; // sultan
        case 0x973E6181F0D879DDULL: return 300; // tailgater2
        case 0xA01897A6CC17886AULL: return 300; // toros
        case 0xCAD62DB35E82D608ULL: return 300; // vectre
        case 0x30034415462A23E1ULL: return 300; // vigero3
        case 0xFD47A5EC186F2E11ULL: return 300; // vstr
        case 0x736D06980A834213ULL: return 300; // carbonrs
        case 0xBBE573F0B7DA49A8ULL: return 300; // double
        case 0x3E6C5CF47EB6609DULL: return 300; // lectro
        case 0x074C429DDE950BC5ULL: return 300; // sfb1000
        case 0x9132B1FA6B156C7CULL: return 360; // emerus
        case 0x53A3F4AE497E0C3BULL: return 360; // furia
        case 0xFC18EF4CCE88602DULL: return 360; // italirsx
        case 0xC5DFEB180225A12AULL: return 360; // tempesta
        case 0x98616824B640027AULL: return 360; // thrax
        case 0xE2DB600C92AC9F01ULL: return 360; // zorrusso
        case 0xB6D4DCD1E5ACCBE0ULL: return 360; // vitello
    }
    switch(category){
        case 0xC37A7332: case 0x40AE4073: case 0x2AB5ACE6: // truck, RV, industrial
        case 0x21BC7C66: case 0x76A53442: case 0xBB89A6EB: return 200;
        default:return 240;
    }
}
struct Drive {
    Sample last{};
    float speed=0,rpm=0;
    int end=240;
    void update(const Sample& s,float dt){
        if(last.id!=s.id || last.driving!=s.driving){
            speed=s.mps;rpm=s.rpm;
        }else{
            speed+=(s.mps-speed)*(1-std::exp(-dt*22));
            rpm+=(s.rpm-rpm)*(1-std::exp(-dt*18));
        }
        if(s.mps<.08f && speed<.1f)speed=0;
        if(last.id!=s.id || s.model!=last.model || s.category!=last.category)
            end=range_kmh(s.model,s.category);
        last=s;
    }
    std::wstring gear()const{
        if(!last.driving)return L"";
        if(last.gear==-1)return L"R";
        if(last.gear==0)return speed<.35f?L"P":L"N";
        if(last.gear>0)return std::to_wstring(last.gear);
        return L"–";
    }
};
}

