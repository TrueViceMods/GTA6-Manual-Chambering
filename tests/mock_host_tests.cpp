#include <vise.hpp>
#include <vise_game.hpp>
#include <vise_builtins.hpp>
#include <vise_story.hpp>
#include "rack_animation.hpp"
#include "equip_rack_suppression.hpp"
#include <bit>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>
#include <algorithm>

VISE_PLUGIN_ENTRY(const vise_host_api_v1*, vise_plugin_info_v1*);
VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1*);
namespace {
namespace n = vise::natives;
using vise::game::joaat32;
void check(bool c, const char* msg) {
    if (!c) { std::cerr << "FAIL: " << msg << '\n'; std::exit(1); }
}
struct Fake {
    vise_tick_fn tick{};
    vise_key_fn key{};
    vise_hud_fn hud{};
    void* hud_user{};
    bool hud_available{true};
    unsigned rectangles{}, text_draws{}, dict_requests{}, dict_removes{};
    uint32_t last_clip{};
    std::string last_toast;
    void* tick_user{};
    void* key_user{};
    bool menu{}, mission{}, vehicle{}, dead{}, fail_block{}, fail_next{}, shooting{}, cutscene{}, reload{}, held{true}, read_fail{}, fail_write{}, dict_exists{}, anim_playing{};
    bool auto_body{}, auto_object{}, persist_auto_body{}, unrelated_playing{};
    bool running{}, sprinting{}, aiming{}, falling{}, ragdoll{}, melee{}, stunned{}, object_playing{};
    int32_t health{100};
    float armour{50.f};
    unsigned object_starts{};
    uint32_t observed_body{joaat32("rack")}, observed_object{joaat32("w_rack")};
    uint32_t object_last_clip{};
    unsigned rack_queries{}, auto_body_stops{}, auto_object_stops{}, unrelated_stops{};
    static constexpr uint32_t rack_dict = joaat32("gameplay@combat@weapon@pistol@polymer_01@racking@loco@stand@rh");
    uint64_t guid{111};
    int rounds{3};
    unsigned writes{}, anim_starts{};
    float progress{};
    unsigned blocks{}, next_blocks{}, auxiliary_blocks{};
    uint32_t weapon = 0x1234;
    uint32_t group = 0x18D5FA97u;
    std::vector<std::string> logs;
    bool has(std::string_view needle) {
        return std::any_of(logs.begin(), logs.end(), [&](auto& l) { return l.find(needle) != std::string::npos; });
    }
    void frame(double dt = .05) { tick(tick_user, dt); }
    void press(uint32_t k,uint32_t mods=0) { key(key_user,k,1,mods); }
    void release(uint32_t k) { key(key_user, k, 0, 0); }
};
void VISE_CALL log(void* p, vise_log_level_t, vise_str_view_t msg) {
    static_cast<Fake*>(p)->logs.emplace_back(vise::view(msg));
}
vise_status_t VISE_CALL tick_reg(void* p, vise_tick_fn fn, void* u, vise_handle_t* h) {
    auto& f = *static_cast<Fake*>(p); f.tick = fn; f.tick_user = u; *h = {1,1}; return VISE_OK;
}
vise_status_t VISE_CALL key_reg(void* p, vise_key_fn fn, void* u, vise_handle_t* h) {
    auto& f = *static_cast<Fake*>(p); f.key = fn; f.key_user = u; *h = {2,1}; return VISE_OK;
}
vise_status_t VISE_CALL tick_unreg(void* p, vise_handle_t h) {
    check(h.id == 1, "tick handle"); static_cast<Fake*>(p)->tick = nullptr; return VISE_OK;
}
vise_status_t VISE_CALL key_unreg(void* p, vise_handle_t h) {
    check(h.id == 2, "keyboard handle"); static_cast<Fake*>(p)->key = nullptr; return VISE_OK;
}
vise_status_t VISE_CALL hud_reg(void* p, vise_hud_fn fn, void* u, vise_handle_t* h) {
    auto& f = *static_cast<Fake*>(p);
    if (!f.hud_available) return VISE_ERR_NOT_SUPPORTED;
    f.hud = fn; f.hud_user = u; *h = {3,1}; return VISE_OK;
}
vise_status_t VISE_CALL hud_unreg(void* p, vise_handle_t h) {
    check(h.id == 3, "HUD handle"); static_cast<Fake*>(p)->hud = nullptr; return VISE_OK;
}
vise_status_t VISE_CALL cap(void* p, vise_str_view_t name, int32_t* out) {
    *out = vise::view(name) != "overlay_draw" || static_cast<Fake*>(p)->hud_available; return VISE_OK;
}
void VISE_CALL rect(void* p,float x,float y,float w,float h,float,float,float,float,float) {
    auto& f = *static_cast<Fake*>(p);
    check(x >= 1500 && y >= 850 && x+w <= 1920 && y+h <= 1080 && w <= 360 && h <= 80,
          "small lower-right non-modal rectangle");
    ++f.rectangles;
}
void VISE_CALL measure(void*,vise_str_view_t text,float size,int32_t,float* w,float* h) {
    *w = static_cast<float>(vise::view(text).size()) * size * .52f; *h = size;
}
void VISE_CALL draw_text(void* p,float,float,vise_str_view_t text,float size,int32_t,float,float,float,float alpha,int32_t align) {
    auto& f = *static_cast<Fake*>(p);
    check(size == 18.0f && alpha > 0.0f && alpha <= 1.0f && align == VISE_TEXT_ALIGN_LEFT, "small fading HUD text");
    ++f.text_draws; f.last_toast = std::string(vise::view(text));
}
void draw(Fake& f) {
    vise_draw_api_v1 api{};
    api.size=sizeof(api); api.ctx=&f; api.viewport_width=1920; api.viewport_height=1080;
    api.draw_rect=rect; api.measure_text_px=measure; api.draw_text_px=draw_text;
    check(f.hud != nullptr, "HUD registered");
    f.hud(f.hud_user,&api);
}
vise_status_t VISE_CALL menu_open(void* p, int32_t* out) { *out = static_cast<Fake*>(p)->menu; return VISE_OK; }
vise_status_t VISE_CALL image(void*, vise_target_image_info_v1* out) {
    out->build = vise::view("1.0.2.1"); return VISE_OK;
}
vise_status_t VISE_CALL invoke(void* p, uint64_t hash, vise_native_ctx_v1* c) {
    auto& f = *static_cast<Fake*>(p);
    c->return_count = 1;
    c->returns[0] = 1;
    if (hash == vise::story::mission_active_hash) { c->returns[0] = f.mission; }
    else if (hash == n::PLAYER::GET_PLAYER_PED) { c->returns[0] = 10; c->returns[1] = 0; c->return_count = 2; }
    else if (hash == n::ANIMSCENE::_IS_CUTSCENE_PLAYING) { c->returns[0] = f.cutscene; }
    else if (hash == n::ENTITY::DOES_ENTITY_EXIST) { check(c->arg_count == 2, "entity handle ABI"); }
    else if (hash == n::ENTITY::IS_ENTITY_DEAD) { c->returns[0] = f.dead; }
    else if (hash == n::PED::IS_PED_IN_ANY_VEHICLE) {
        check(c->arg_count == 5, "vehicle native ABI"); c->returns[0] = f.vehicle;
    }
    else if (hash == n::WEAPON::GET_CURRENT_PED_WEAPON) {
        check(c->arg_count == 5, "current weapon ABI");
        *reinterpret_cast<uint32_t*>(static_cast<uintptr_t>(c->args[2])) = f.weapon;
    }
    else if (hash == n::WEAPON::GET_WEAPONTYPE_GROUP) {
        check(c->arg_count == 1 && c->args[0] == f.weapon, "group ABI"); c->returns[0] = f.group;
    }
    else if (hash == n::WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX) {
        check(c->arg_count == 3 && c->args[2] == 0, "held entity ABI");
        c->return_count = 2; c->returns[0] = f.held ? 55 : 0; c->returns[1] = 0;
    }
    else if (hash == n::WEAPON::_GET_CURRENT_PED_WEAPON_GUID) {
        check(c->arg_count == 3 && c->args[0] == 10 && c->args[1] == 0, "GUID ABI");
        auto* guid = reinterpret_cast<uint64_t*>(static_cast<uintptr_t>(c->args[2]));
        check(c->args[2] % 16 == 0, "GUID buffer alignment");
        guid[0] = f.guid; guid[1] = 99;
        c->returns[0] = f.read_fail ? 0x100 : 0x101; // only low byte is bool
    }
    else if (hash == n::WEAPON::GET_AMMO_IN_CLIP_BY_INVENTORY_UID) {
        check(c->arg_count == 4, "clip read ABI");
        auto* rounds = reinterpret_cast<uint64_t*>(static_cast<uintptr_t>(c->args[2]));
        auto* guid = reinterpret_cast<uint64_t*>(static_cast<uintptr_t>(c->args[3]));
        check(guid[0] == f.guid && guid[1] == 99 && c->args[2] % 16 == 0, "read uses GUID");
        rounds[0] = static_cast<uint64_t>(f.rounds);
    }
    else if (hash == n::WEAPON::SET_AMMO_IN_CLIP) {
        check(c->arg_count == 4, "clip write ABI");
        auto* guid = reinterpret_cast<uint64_t*>(static_cast<uintptr_t>(c->args[2]));
        check(guid[0] == f.guid && guid[1] == 99 && c->args[3] == unsigned(f.rounds - 1), "setter GUID pointer and minus one");
        ++f.writes; if (!f.fail_write) f.rounds = static_cast<int>(c->args[3]); c->return_count = 0;
    }
    else if (hash == n::PED::IS_PED_RELOADING) { c->returns[0] = f.reload; }
    else if (hash == n::PED::IS_PED_SHOOTING) { c->returns[0] = f.shooting; }
    else if (hash == n::ENTITY::GET_ENTITY_HEALTH) {
        check(c->arg_count==2 && c->args[0]==10,"health read ABI");
        c->returns[0]=uint32_t(f.health);
    }
    else if (hash == n::PED::_GET_PED_TOTAL_ARMOUR) {
        check(c->arg_count==2 && c->args[0]==10,"armour read ABI");
        c->returns[0]=std::bit_cast<uint32_t>(f.armour);
    }
    else if (hash == n::PED::IS_PED_FALLING || hash == n::PED::IS_PED_FALLING_OVER) { c->returns[0]=f.falling; }
    else if (hash == n::PED::IS_PED_RAGDOLL) { c->returns[0]=f.ragdoll; }
    else if (hash == n::PED::IS_PED_IN_MELEE_COMBAT) { c->returns[0]=f.melee; }
    else if (hash == n::PED::IS_PED_BEING_STUNNED) { c->returns[0]=f.stunned; }
    else if (hash == n::PED::_IS_PED_AIMING || hash == n::CAMERA::IS_AIM_CAM_ACTIVE) { c->returns[0]=f.aiming; }
    else if (hash == n::TASK::IS_PED_RUNNING) { c->returns[0]=f.running; }
    else if (hash == n::TASK::IS_PED_SPRINTING) { c->returns[0]=f.sprinting; }
    else if (hash == n::PED::IS_PED_SWIMMING) { c->returns[0]=0; }
    else if (hash == n::STREAMING::DOES_ANIM_DICT_EXIST) { c->returns[0] = f.dict_exists; }
    else if (hash == n::STREAMING::REQUEST_ANIM_DICT || hash == n::STREAMING::REMOVE_ANIM_DICT) {
        check(c->arg_count == 1, "dict ABI");
        if (hash == n::STREAMING::REQUEST_ANIM_DICT) ++f.dict_requests; else ++f.dict_removes;
    }
    else if (hash == n::STREAMING::HAS_ANIM_DICT_LOADED) { c->returns[0] = 1; }
    else if (hash == n::TASK::PLAY_ENTITY_SCRIPTED_ANIM) {
        check(c->arg_count == 3 && c->args[2] % 16 == 0, "animation pointer ABI");
        auto* params = reinterpret_cast<chambering::live::AnimParams*>(static_cast<uintptr_t>(c->args[2]));
        check(params->dictionary && params->clip && params->speed==1,"animation layout");
        check(params->blend_in==.22f && params->blend_out==.28f,"soft blend values");
        if (c->args[0]==55) {
            check(params->ik==0 && params->secondary==0,"object animation uses no ped flags");
            ++f.object_starts; f.object_last_clip=params->clip; f.object_playing=true;
        } else {
            check(c->args[0]==10 && params->ik==0x8000 && params->secondary==0x80011,"upper-body locomotion flags");
            ++f.anim_starts; f.last_clip=params->clip; f.progress=0;
        }
    }
    else if (hash == n::ENTITY::IS_ENTITY_PLAYING_ANIM) {
        check(c->arg_count == 5 && c->args[4] == 1, "exact animation query ABI");
        ++f.rack_queries;
        const bool body = c->args[0]==10 && c->args[2]==Fake::rack_dict && c->args[3]==f.observed_body;
        const bool object = c->args[0]==55 && c->args[2]==Fake::rack_dict && c->args[3]==f.observed_object;
        c->returns[0] = (c->args[0]==10 && f.anim_playing) ||
                        (body && f.auto_body) || (object && f.auto_object) ||
                        (c->args[0]==55 && f.object_playing && c->args[3]==f.object_last_clip) ||
                        (f.unrelated_playing && c->args[3]==joaat32("unrelated"));
    }
    else if (hash == n::ENTITY::GET_ENTITY_ANIM_CURRENT_TIME) { c->returns[0] = std::bit_cast<uint32_t>(f.progress); }
    else if (hash == n::TASK::STOP_ANIM_TASK || hash == n::ENTITY::STOP_ENTITY_ANIM) {
        check(c->arg_count == 5, "stop specific animation ABI");
        const bool body = c->args[0]==10 && c->args[2]==Fake::rack_dict && c->args[3]==f.observed_body;
        const bool object = c->args[0]==55 && c->args[2]==Fake::rack_dict && c->args[3]==f.observed_object;
        if (body && f.auto_body) { ++f.auto_body_stops; if (!f.persist_auto_body) f.auto_body=false; }
        if (object && f.auto_object) {
            check(hash==n::ENTITY::STOP_ENTITY_ANIM, "object stop uses entity native");
            ++f.auto_object_stops; f.auto_object=false;
        }
        if (c->args[0]==55 && c->args[3]==f.object_last_clip) {
            check(hash==n::ENTITY::STOP_ENTITY_ANIM,"manual object stopped specifically"); f.object_playing=false;
        }
        if (c->args[3]==joaat32("unrelated")) ++f.unrelated_stops;
    }
    else if (hash == n::PAD::SET_CONTROL_VALUE_NEXT_FRAME) {
        check(c->arg_count == 3 && c->args[0] <= 1 && c->args[1] == 0x07CE1E61u && c->args[2] == 0,
              "next-frame attack forced to zero only");
        ++f.next_blocks;
        c->returns[0] = f.fail_next ? 0 : 1;
    }
    else if (hash == n::PAD::DISABLE_CONTROL_ACTION) {
        check(c->arg_count == 3 && c->args[0] <= 1 && c->args[1] == 0x07CE1E61u && c->args[2] == 1,
              "attack plus related actions, both control groups");
        if (c->args[0] == 0) ++f.blocks; else ++f.auxiliary_blocks;
        c->return_count = 0; if (f.fail_block) return VISE_ERR_UNAVAILABLE;
    }
    else if (hash == vise::ui::show_hint_hash) { check(false, "modal hint must never be called"); }
    else { check(false, "unexpected native"); return VISE_ERR_NOT_FOUND; }
    return VISE_OK;
}
}
int main() {
    Fake f;
    vise_host_api_v1 host{};
    host.size = sizeof(host); host.abi_major = VISE_ABI_MAJOR; host.abi_minor = VISE_ABI_MINOR;
    host.ctx = &f; host.log = log; host.register_tick = tick_reg; host.unregister_tick = tick_unreg;
    host.register_key = key_reg; host.unregister_key = key_unreg; host.query_capability = cap;
    host.register_hud = hud_reg; host.unregister_hud = hud_unreg;
    host.invoke_native = invoke; host.target_image = image; host.is_menu_open = menu_open;
    vise_plugin_info_v1 info{};
    check(vise_plugin_init(&host, &info) == VISE_OK, "plugin loads");
    auto tap = [&](uint32_t k) { f.press(k); f.frame(); f.release(k); };
    auto settle = [&] { for (int i=0;i<22;++i) f.frame(); };
    auto allowed = [&] { auto b=f.blocks; f.frame(); return f.blocks==b; };
    f.auto_body=true; f.auto_object=true; f.unrelated_playing=true;
    f.frame(); check(!f.auto_body && !f.auto_object && f.auto_body_stops==1 && f.auto_object_stops==1 && f.unrelated_stops==0 && f.writes==0 && f.has("equip rack detected before G"), "matching equip clips stopped without ammo writes or unrelated stop");
    check(f.blocks == 1 && f.auxiliary_blocks == 1 && f.next_blocks == 2 && f.has("live clip=3"), "live equip blocks attack in both groups and frames");
    draw(f); check(f.text_draws==1 && f.last_toast=="G  |  Chamber round", "compact equip prompt");
    f.running=f.sprinting=true; f.press(0x47,VISE_KEY_MOD_SHIFT); f.frame();
    const auto scans_after_first_g=f.rack_queries;
    check(f.rounds == 3 && f.writes == 0, "first G doesn't consume ammo");
    for (int i=0;i<22;++i) { f.press(0x47); f.frame(); }
    check(allowed() && f.writes == 0, "Shift+G works while sprinting, held G never repeats");
    f.running=f.sprinting=false;
    check(f.rack_queries==scans_after_first_g, "draw guard disarmed after manual G");
    draw(f); check(f.last_toast=="Chambered", "HUD reports successful chamber");
    f.release(0x47);
    tap(0x47); settle(); check(f.rounds == 2 && f.writes == 1 && allowed(), "second G subtracts one");
    draw(f); check(f.last_toast=="Round ejected", "nonmodal ejection toast");
    tap(0x47); settle(); check(f.rounds == 1 && f.writes == 2, "third G subtracts one");
    tap(0x47); settle(); check(f.rounds == 0 && f.writes == 3 && !allowed(), "last round leaves gun empty");
    tap(0x47); check(f.writes == 3, "empty G does not write");
    f.rounds=4; f.frame(); check(!allowed(), "empty reload is locked");
    f.reload=true; tap(0x47); settle(); check(!allowed() && f.writes == 3, "G during reload ignored");
    f.reload=false; tap(0x47); settle(); check(allowed(), "G after reload unlocks");
    f.guid=222; f.frame(); check(!allowed(), "same model different inventory id requires G");
    f.guid=111; f.frame(); check(!allowed(), "returning to same inventory item needs G");
    tap(0x47); settle(); check(allowed() && f.rounds==4, "new draw doesn't delete ammo");
    f.held=false; check(allowed(), "holstered weapon bypass");
    f.held=true; f.frame(); check(!allowed(), "holster/re-equip requires G");
    f.read_fail=true; check(!allowed(), "brief unavailable GUID protects draw");
    for (int i=0;i<24;++i) f.frame();
    check(allowed(), "persistent unavailable GUID fails open");
    f.read_fail=false;
    f.guid=333; f.frame();
    f.menu=true; tap(0x47); check(allowed(), "menu bypass");
    { auto count=f.text_draws; draw(f); check(f.text_draws==count, "HUD hidden in menu"); }
    f.menu=false; check(!allowed(), "menu G discarded");
    f.mission=true; check(allowed(), "mission bypass");
    f.mission=false; f.vehicle=true; check(allowed(), "vehicle bypass"); f.vehicle=false;
    f.cutscene=true; check(allowed(), "cutscene bypass"); f.cutscene=false;
    tap(0x70); check(allowed(), "F1 disabled");
    tap(0x70); check(!allowed(), "F1 enabled");
    // Verify animation defers the live write and completion checks real progress.
    f.dict_exists=true; f.anim_playing=false; f.running=f.sprinting=true; f.aiming=true; tap(0x47); f.frame();
    check(f.anim_starts==1 && !allowed(), "animation loads and locks");
    f.anim_playing=true; f.frame(); f.progress=.9f; f.frame(); f.anim_playing=false; f.frame(); settle();
    check(allowed() && f.has("stock animation playback confirmed"), "verified animation completed during running/aiming");
    check(f.object_starts==1 && f.object_last_clip==joaat32("w_rack") && f.has("matching held-object clip playback confirmed"),"held weapon animates with body");
    f.running=f.sprinting=f.aiming=false;
    check(f.dict_requests==1 && f.dict_removes==0, "dictionary retained after blend-out");
    const auto before=f.writes;
    tap(0x47); f.frame(); f.anim_playing=true; f.frame(); f.progress=.9f; f.frame();
    check(f.writes==before && f.rounds==4, "no write before animation completion");
    check(f.dict_requests==1 && f.dict_removes==0, "repeat uses retained dictionary");
    f.anim_playing=false; f.frame(); settle();
    check(f.writes == before+1 && f.rounds==3, "ejection commits at completion");
    // Genuine damage during animation cannot consume a round.
    tap(0x47); f.frame(); f.anim_playing=true; f.frame(); f.progress=.2f; f.frame();
    f.health-=5; f.frame(); f.anim_playing=false;
    check(f.writes==before+1 && f.has("Cycle interrupted: damage received"),"damage cancels cycle");
    tap(0x47); f.frame(); f.anim_playing=true; f.frame(); f.armour-=5; f.frame(); f.anim_playing=false;
    check(f.writes==before+1,"armour loss cancels cycle");
    tap(0x47); f.frame(); f.anim_playing=true; f.frame(); f.falling=true; f.frame();
    f.falling=false; f.anim_playing=false;
    check(f.writes==before+1 && f.has("Cycle interrupted: falling"),"fall cancels cycle");
    tap(0x47); f.frame(); f.anim_playing=true; f.frame(); f.melee=true; f.frame(); f.melee=false; f.anim_playing=false;
    check(f.writes==before+1 && f.has("Cycle interrupted: stun or melee"),"melee cancels cycle");
    // Animation canceled by switching same-model item.
    tap(0x47); f.frame(); f.guid=444; f.frame(); settle();
    check(f.writes == before+1 && !allowed(), "switch canceled pending ejection");
    f.dict_exists=false; tap(0x47); settle(); check(allowed(), "no animation fallback");
    f.fail_write=true; tap(0x47); settle();
    check(f.has("Ammo change could not be verified") && f.rounds==3 && f.writes==before+2, "unconfirmed write reported");
    tap(0x47); settle(); check(f.writes==before+2, "unconfirmed write never retried");
    f.guid=555; f.fail_block=true; f.frame();
    check(f.has("Attack-control unavailable"), "failed attack restriction reported");
    check(allowed(), "failed attack restriction disables gate");
    vise_plugin_shutdown(&host);
    check(!f.tick && !f.key && !f.hud, "callbacks unregistered");
    // Unsupported HUD: log-only functionality, never the old native hint.
    Fake nohud; nohud.hud_available=false; host.ctx=&nohud;
    check(vise_plugin_init(&host,&info)==VISE_OK && !nohud.hud, "no HUD still loads");
    nohud.frame(); nohud.press(0x47); nohud.frame();
    for(int i=0;i<22;++i) nohud.frame();
    check(nohud.has("HUD unavailable") && nohud.has("Chamber ready"), "log-only fallback");
    vise_plugin_shutdown(&host);
    Fake leak; host.ctx=&leak;
    check(vise_plugin_init(&host,&info)==VISE_OK, "gate leak test loads");
    leak.frame(); leak.shooting=true; --leak.rounds; leak.frame();
    check(leak.has("firing detected while logical gate was closed") && leak.writes==0,
          "unexpected shot is logged, never refunded or silently consumed by mod");
    leak.shooting=false; leak.fail_next=true; leak.frame();
    check(leak.has("next-frame attack override not confirmed"), "next-frame refusal visible");
    vise_plugin_shutdown(&host);
    // Integration: locomotion-displaced visuals do not cancel the cycle,
    // but real hazards during the fallback still prevent completion.
    Fake mobile; mobile.dict_exists=true; mobile.running=mobile.sprinting=true; host.ctx=&mobile;
    check(vise_plugin_init(&host,&info)==VISE_OK,"mobile test loads");
    mobile.frame(); mobile.press(0x47,VISE_KEY_MOD_SHIFT); mobile.frame(); mobile.release(0x47);
    mobile.frame(); mobile.anim_playing=true; mobile.frame(); mobile.progress=.2f; mobile.frame();
    mobile.anim_playing=false; mobile.frame();
    for(int i=0;i<30;++i) mobile.frame();
    const auto b=mobile.blocks; mobile.frame();
    check(mobile.blocks==b && mobile.writes==0 && mobile.has("timed gameplay cycle completed") && !mobile.has("Cycle interrupted"),"movement displacement completes cycle and releases gate");
    mobile.press(0x47,VISE_KEY_MOD_SHIFT); mobile.frame(); mobile.release(0x47);
    mobile.frame(); mobile.anim_playing=true; mobile.frame(); mobile.progress=.2f; mobile.frame();
    mobile.anim_playing=false; mobile.frame(); mobile.frame(.4);
    mobile.stunned=true; mobile.frame(); mobile.stunned=false;
    for(int i=0;i<25;++i) mobile.frame();
    check(mobile.writes==0 && mobile.has("Cycle interrupted: stun or melee"),"damage-style hazard during visual fallback cancels safely");
    vise_plugin_shutdown(&host);
    // Test candidate discovery/cache independent of gameplay.
    Fake clips; clips.dict_exists=true; host.ctx=&clips;
    const chambering::live::Inv inv{vise::Host(&host)};
    chambering::live::RackAnimation rack;
    const vise::NativeHandle ped{10,0};
    check(rack.begin(inv,ped,chambering::WeaponClass::Pistol,0x1234), "start search");
    rack.tick(inv,.05);
    check(clips.last_clip==joaat32("rack"), "known verified rack candidate first");
    rack.tick(inv,.5); rack.tick(inv,.05);
    check(clips.last_clip==joaat32("rack_a"), "try second after first fails");
    clips.anim_playing=true; rack.tick(inv,.05); clips.progress=.9f; rack.tick(inv,.05);
    clips.anim_playing=false;
    check(rack.tick(inv,.05)==chambering::live::AnimResult::Finished, "second candidate confirmed");
    check(rack.begin(inv,ped,chambering::WeaponClass::Pistol,0x1234), "repeat");
    rack.tick(inv,.05);
    check(clips.last_clip==joaat32("rack_a") && clips.dict_requests==1, "confirmed candidate reused immediately");
    rack.cancel(inv);
    check(clips.dict_removes==1, "dictionary release on cancel");
    // Exposed draw clip for this exact gun wins over family fallback.
    rack.learn(0x8888,{Fake::rack_dict,joaat32("racking_a"),joaat32("w_racking_a")});
    check(rack.begin(inv,ped,{55,0},chambering::WeaponClass::Pistol,0x8888),"begin captured draw playback");
    rack.tick(inv,.05);
    check(clips.last_clip==joaat32("racking_a"),"reuse actual observed model clip");
    clips.anim_playing=true; rack.tick(inv,.05);
    check(rack.take_audio_cue() && !rack.take_audio_cue(),"one sound cue on confirmed start");
    check(clips.object_last_clip==joaat32("w_racking_a"),"matching object clip requested");
    clips.progress=.2f; rack.tick(inv,.05);
    clips.anim_playing=false; const auto starts=clips.anim_starts;
    check(rack.tick(inv,.05)==chambering::live::AnimResult::Pending && clips.anim_starts==starts+1,"visual displacement retries once");
    for(int i=0;i<8;++i) rack.tick(inv,.05);
    check(rack.busy(),"movement visual loss waits through timed fallback");
    auto result=chambering::live::AnimResult::Pending;
    for(int i=0;i<15 && result==chambering::live::AnimResult::Pending;++i) result=rack.tick(inv,.05);
    check(result==chambering::live::AnimResult::VisualLost && !rack.take_audio_cue(),"visual loss completes timed cycle, no second cue");
    rack.cancel(inv);
    Fake drawclips; host.ctx=&drawclips;
    chambering::live::EquipRackSuppression guard;
    const vise::NativeHandle held{55,0};
    check(guard.observe(ped,held,chambering::WeaponClass::Pistol,0x1234), "new draw arms suppression");
    drawclips.auto_body=true; drawclips.persist_auto_body=true; drawclips.unrelated_playing=true;
    for (int i=0;i<70;++i) guard.tick(inv,.05);
    check(guard.observed().dict==Fake::rack_dict && guard.observed().body==drawclips.observed_body,"actual draw clip captured for manual reuse");
    check(!guard.active() && drawclips.auto_body_stops==4 && drawclips.unrelated_stops==0 && drawclips.has("stop not confirmed"), "two bounded attempts, both character stop natives, truthful failure");
    check(!guard.observe(ped,held,chambering::WeaponClass::Pistol,0x1234), "same draw does not rearm");
    guard.restart(ped,held,chambering::WeaponClass::Pistol,0x1234);
    drawclips.auto_body=false;
    const auto stops=drawclips.auto_body_stops;
    for (int i=0;i<70;++i) guard.tick(inv,.05);
    check(!guard.active() && drawclips.auto_body_stops==stops && drawclips.has("no exposed rack clip matched"), "unobservable stock motion has no speculative stop");
    guard.restart(ped,held,chambering::WeaponClass::Pistol,0x1234);
    guard.disarm();
    const auto queries=drawclips.rack_queries;
    guard.tick(inv,.1);
    check(drawclips.rack_queries==queries, "disarm stops visual query");
    std::cout << "All mock VISE integration tests passed.\n";
}
