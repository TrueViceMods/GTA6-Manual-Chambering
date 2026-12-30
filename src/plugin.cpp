#include <vise.hpp>
#include <vise_builtins.hpp>
#include <vise_game.hpp>
#include <vise_story.hpp>
#include "chamber_core.hpp"
#include "live_weapon.hpp"
#include "rack_animation.hpp"
#include "equip_rack_suppression.hpp"
#include "cycle_hazard.hpp"
#include "foley.hpp"
#include "chamber_hud.hpp"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <optional>

namespace {
using namespace chambering;
using namespace chambering::live;
namespace nat = vise::natives;
using vise::game::joaat32;

vise::Host session(nullptr);
vise_handle_t tick_handle{}, keyboard_handle{}, hud_handle{};
ChamberHud hud;
bool hud_registered = false;
ChamberCore core;
RackAnimation animation;
EquipRackSuppression equip_rack;
CycleHazard hazard;
bool audio_warned=false;
std::optional<Sample> pending;
Ped active_ped{};
std::atomic<bool> g_down{}, f1_down{}, cycle_requested{}, toggle_requested{};
bool enabled = true, attack_failed = false, write_failed = false, read_warned = false;
bool next_frame_warned = false, gate_logged = false, leak_logged = false;
double missing_clip_seconds = 0.0;
uint32_t classified_hash{};
std::optional<WeaponClass> classified;
constexpr uint32_t attack_action = 0x07CE1E61u;

void hint(const char* msg, Toast toast) noexcept {
    session.log(VISE_LOG_INFO, msg);
    if (hud_registered && core.settings().show_hud_status) hud.push(toast);
}
void VISE_CALL on_hud(void*, const vise_draw_api_v1* draw) { hud.draw(draw); }

void VISE_CALL on_key(void*, uint32_t vk, int32_t down, uint32_t mods) {
    if (vk == 0x47u) {
        if (const bool old = g_down.exchange(down != 0); down && !old && (mods & (VISE_KEY_MOD_CTRL|VISE_KEY_MOD_ALT|VISE_KEY_MOD_REPEAT)) == 0)
            cycle_requested.store(true);
    } else if (vk == 0x70u) {
        if (const bool old = f1_down.exchange(down != 0); down && !old && mods == 0)
            toggle_requested.store(true);
    }
}
void cancel(const Inv& inv) noexcept {
    animation.cancel(inv);
    stop_foley();
    pending.reset();
    hazard.reset();
}
void clear_tracking(const Inv& inv) noexcept {
    equip_rack.reset();
    cancel(inv);
    core.reset();
    gate_logged = leak_logged = false;
    missing_clip_seconds = 0.0;
    active_ped = {};
    classified_hash = 0;
    classified.reset();
}
void holster(const Inv& inv) noexcept {
    equip_rack.reset();
    if (core.weapon().weapon_hash) hud.clear();
    cancel(inv);
    core.holster();
    gate_logged = leak_logged = false;
    missing_clip_seconds = 0.0;
}
bool block_attack(const Inv& inv) noexcept {
    // The 0.6 gate only disabled the primary action in control group 0,
    // using false for the "disable related actions" parameter. On this
    // runner that did not reliably prevent shots. Now drive the attack
    // value to zero for the next frame as well, and disable the action
    // and related controls for both gameplay and camera control groups.
    // Never touch aim, movement, reload, draw-weapon or UI actions.
    bool primary_ok = false, next_ok = false;
    for (int32_t group : {0, 1}) {
        const bool zeroed = flag(inv, nat::PAD::SET_CONTROL_VALUE_NEXT_FRAME,
                                 group, attack_action, 0.0f).value_or(false);
        const bool disabled = inv.invoke_void(nat::PAD::DISABLE_CONTROL_ACTION,
                                             group, attack_action, true);
        if (group == 0) { primary_ok = disabled; next_ok = zeroed; }
    }
    if (!next_ok && !next_frame_warned) {
        session.log(VISE_LOG_WARN, "Manual Chambering: next-frame attack override not confirmed; continuing with related-action disable.");
        next_frame_warned = true;
    }
    if (primary_ok) {
        if (!gate_logged) {
            session.log(VISE_LOG_INFO, "Manual Chambering: firing gate engaged; attack and related actions restricted (groups 0/1).");
            gate_logged = true;
        }
        return true;
    }
    attack_failed = true;
    clear_tracking(inv);
    hint("Attack-control unavailable; mod disabled for this session.", Toast::Unavailable);
    return false;
}
void learn_draw(const Inv& inv,uint32_t hash,double dt) noexcept {
    equip_rack.tick(inv,dt);
    animation.learn(hash,equip_rack.observed());
}
void play_cycle_sound(WeaponClass cls,uint32_t hash) noexcept {
    if (play_foley(cls,hash)) session.log(VISE_LOG_INFO,"Manual Chambering: auxiliary mechanical sound cue submitted.");
    else if (!audio_warned) {
        audio_warned=true;
        session.log(VISE_LOG_WARN,"Manual Chambering: auxiliary sound output unavailable.");
    }
}
const char* hazard_message(CycleHazard::Reason r) noexcept {
    switch (r) {
        case CycleHazard::Reason::Damage: return "Cycle interrupted: damage received.";
        case CycleHazard::Reason::Falling: return "Cycle interrupted: falling or ragdoll.";
        case CycleHazard::Reason::Attacked: return "Cycle interrupted: stun or melee combat.";
        default: return "Cycle interrupted.";
    }
}
void finish_cycle(const Inv& inv, Ped ped, const Sample& initial, const Sample& now) noexcept {
    // Don't commit a round loss if the selected item or count changed while
    // loading/playing the visual. No native ammo operation in menu/key callbacks.
    if (initial.guid.id() != now.guid.id() || initial.rounds != now.rounds) {
        hint("Cycle canceled: weapon or ammunition changed.", Toast::Changed);
        return;
    }
    if (core.weapon().chamber == ChamberState::Chambered) {
        if (write_failed) {
            hint("Live ejection disabled after an unconfirmed ammo update.", Toast::EjectionUnavailable);
            return;
        }
        const auto result = eject_one(inv, ped, now);
        if (result != WriteResult::Confirmed) {
            if (result == WriteResult::Unconfirmed) {
                write_failed = true;
                hint("Ammo change could not be verified. No automatic retry; ejection disabled until restart.", Toast::EjectionUnavailable);
            } else hint("Ejection canceled: weapon or ammo changed.", Toast::Changed);
            return;
        }
        const auto r = core.request_cycle(true);
        if (r == CycleResult::EjectedLastRound) hint("One round removed from in-gun ammo. Empty.", Toast::Empty);
        else if (r == CycleResult::EjectedAndChambered) hint("One round removed from in-gun ammo.", Toast::Ejected);
    } else {
        if (core.request_cycle(false) == CycleResult::Chambered) hint("Chamber ready. Fire enabled after cycling.", Toast::Chambered);
        else hint("No ammunition to chamber.", Toast::Empty);
    }
}

void VISE_CALL on_tick(void*, double dt) {
    if (!session || dt <= 0.0) return;
    Inv inv(session);
    const bool cycle = cycle_requested.exchange(false);
    const bool toggle = toggle_requested.exchange(false);
    int32_t menu = 0;
    if (session.is_menu_open(&menu) != VISE_OK || menu != 0) { hud.clear(); equip_rack.disarm(); cancel(inv); return; }
    if (toggle) {
        enabled = !enabled;
        clear_tracking(inv);
        hint(enabled ? "Manual chambering enabled." : "Manual chambering disabled.", enabled ? Toast::Enabled : Toast::Disabled);
    }
    if (!enabled || attack_failed) return;
    core.tick(dt);
    animation.maintenance(inv, dt);
    const auto mission = vise::story::is_mission_active(session);
    if (!mission || *mission || flag(inv, nat::ANIMSCENE::_IS_CUTSCENE_PLAYING).value_or(true)) {
        hud.clear(); clear_tracking(inv); return;
    }
    const auto ped = vise::game::Player::local(session).ped_handle();
    if (!ped.valid() || !flag(inv, nat::ENTITY::DOES_ENTITY_EXIST, ped).value_or(false) ||
        flag(inv, nat::ENTITY::IS_ENTITY_DEAD, ped).value_or(true)) {
        hud.clear(); clear_tracking(inv); return;
    }
    if (ped != active_ped) { clear_tracking(inv); active_ped = ped; }
    if (flag(inv, nat::PED::IS_PED_IN_ANY_VEHICLE, ped, false, false, false).value_or(true)) {
        holster(inv); return;
    }
    const auto hash = vise::game::Weapon(inv).current_weapon(ped);
    const auto held = inv.try_call<Ped>(nat::WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX, ped, int32_t{0});
    if (!hash || !*hash || *hash == joaat32("WEAPON_UNARMED") || !held || !held->valid() ||
        !flag(inv, nat::ENTITY::DOES_ENTITY_EXIST, *held).value_or(false)) {
        holster(inv); return;
    }
    if (classified_hash != *hash || !classified) {
        classified_hash = *hash;
        classified = weapon_class(inv, *hash);
    }
    if (!classified || *classified == WeaponClass::Unsupported) { holster(inv); return; }

    // Track the first held-entity transition as soon as possible, before
    // inventory GUID resolution (which may lag behind drawing).
    const bool new_draw = equip_rack.observe(ped, *held, *classified, *hash);
    if (new_draw) { if (pending) cancel(inv); hazard.reset(); }
    const auto live = sample(inv, ped);
    if (!live) {
        // During the equip transition, the inventory GUID may briefly not
        // resolve even though the gun is already held. Avoid an early shot
        // window, but bail out after one second if the native stays unavailable.
        cancel(inv);
        core.holster();
        missing_clip_seconds += dt;
        if (missing_clip_seconds <= 1.0) {
            if (block_attack(inv) && equip_rack.active()) {
                if (flag(inv,nat::PED::IS_PED_RELOADING,ped).value_or(true)) equip_rack.disarm();
                else learn_draw(inv,*hash,dt);
            }
        } else if (!read_warned) {
            session.log(VISE_LOG_WARN, "Manual Chambering: live weapon GUID/clip unavailable after equip; leaving controls unchanged.");
            read_warned = true;
            hint("Manual chambering unavailable for this weapon.", Toast::Unavailable);
        }
        return;
    }
    missing_clip_seconds = 0.0;
    read_warned = false;
    if (pending && (pending->guid.id() != live->guid.id() || pending->rounds != live->rounds)) {
        cancel(inv);
        hint("Cycle canceled: weapon or ammunition changed.",Toast::Changed);
    }
    const bool new_weapon = core.weapon().weapon_hash != *hash || core.weapon().id != live->guid.id();
    if (new_weapon && !new_draw && core.weapon().weapon_hash != 0)
        equip_rack.restart(ped,*held,*classified,*hash);
    if (!new_weapon && gate_logged && !core.can_fire() &&
        live->rounds < core.weapon().ammo_in_clip &&
        flag(inv, nat::PED::IS_PED_SHOOTING, ped).value_or(false) && !leak_logged) {
        session.log(VISE_LOG_WARN, "Manual Chambering: firing detected while logical gate was closed; runner input path bypassed restriction.");
        leak_logged = true;
    }
    core.on_weapon_equipped(*hash, *classified, live->rounds, live->guid.id());
    if (new_weapon) {
        gate_logged = leak_logged = false;
        char msg[112]{};
        std::snprintf(msg, sizeof msg, "Manual Chambering: weapon 0x%08X, live clip=%d",
                      static_cast<unsigned>(*hash), live->rounds);
        session.log(VISE_LOG_INFO, msg);
        if (!core.can_fire()) hint(live->rounds ? "Press G to chamber." : "Empty. Reload, then press G.", live->rounds ? Toast::NeedChamber : Toast::Reload);
    }

    const bool was_pending = pending.has_value();
    // Gate first, then allow a change only if the gate call succeeded.
    const bool must_block = !core.can_fire() || was_pending || cycle;
    if (must_block) {
        if (!block_attack(inv)) return;
    } else if (gate_logged) {
        session.log(VISE_LOG_INFO, "Manual Chambering: firing gate released.");
        gate_logged = false;
    }
    // The new visual guard is active only before the player initiates G.
    // It cannot touch the manually requested animation or later reloads.
    if (!was_pending && core.weapon().chamber==ChamberState::Unchambered && equip_rack.active()) {
        if (flag(inv,nat::PED::IS_PED_RELOADING,ped).value_or(true)) equip_rack.disarm();
        else learn_draw(inv,*hash,dt);
    }
    else if (core.weapon().chamber==ChamberState::Chambered)
        equip_rack.disarm();
    if (was_pending) {
        const auto risk=hazard.poll(inv,ped);
        if (risk!=CycleHazard::Reason::None) {
            cancel(inv); hint(hazard_message(risk),Toast::Interrupted); return;
        }
        const auto result=animation.tick(inv,dt);
        if (animation.take_audio_cue()) play_cycle_sound(*classified,*hash);
        if (result==AnimResult::Pending) return;
        if (result!=AnimResult::Finished)
            session.log(VISE_LOG_WARN,"Manual Chambering: stock visual unavailable or displaced; timed gameplay cycle completed without claiming visual success.");
        else session.log(VISE_LOG_INFO,"Manual Chambering: stock animation playback confirmed.");
        const auto start = *pending;
        pending.reset();
        finish_cycle(inv, ped, start, *live);
        return;
    }
    if (!cycle || core.cycling()) return;
    // Shift+G is allowed; locomotion and aiming are not cancel reasons.
    // Reload changes inventory and cannot safely start a simultaneous cycle.
    if (flag(inv,nat::PED::IS_PED_RELOADING,ped).value_or(false)) {
        hint("Wait for reload to finish.",Toast::Busy); return;
    }
    hazard.reset();
    const auto risk=hazard.poll(inv,ped);
    if (risk!=CycleHazard::Reason::None) { hint(hazard_message(risk),Toast::Interrupted); return; }
    if (!live->rounds) { hint("Empty. Reload, then press G.", Toast::Reload); return; }
    if (core.weapon().chamber == ChamberState::Chambered && write_failed) {
        hint("Live ejection disabled until restart.", Toast::EjectionUnavailable); return;
    }
    equip_rack.disarm();
    if (animation.begin(inv,ped,*held,*classified,*hash)) {
        pending = *live;
        return;
    }
    session.log(VISE_LOG_WARN,"Manual Chambering: cycle adapter unavailable.");
}
}

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    const vise::Host api(host);
    if (const auto s = api.check(); s != VISE_OK) return s;
    if (session) return VISE_ERR_ALREADY_REGISTERED;
    vise_target_image_info_v1 image{};
    if (api.target_image(&image) != VISE_OK || vise::view(image.build) != "1.0.2.1")
        return VISE_ERR_NOT_SUPPORTED;
    if (!api.has_capability("script_tick") || !api.has_keyboard() || !api.has_natives())
        return VISE_ERR_NOT_SUPPORTED;
    if (const auto s = vise::fill_info(info, "GTA6 Manual Chambering", "0.9.0", "Locomotion-friendly manual rack and mechanical audio"); s != VISE_OK)
        return s;
    session = api;
    core.reset(); animation = {}; equip_rack.reset(); pending.reset(); active_ped = {}; hazard.reset(); audio_warned=false;
    classified_hash = 0; classified.reset();
    enabled = true; attack_failed = write_failed = read_warned = false;
    next_frame_warned = gate_logged = leak_logged = false; missing_clip_seconds = 0.0;
    hud.clear(); hud_registered = false;
    if (const auto s = api.register_tick(on_tick, nullptr, &tick_handle); s != VISE_OK) {
        session = vise::Host(nullptr); return s;
    }
    if (const auto s = api.register_key(on_key, nullptr, &keyboard_handle); s != VISE_OK) {
        (void)api.unregister_tick(tick_handle); tick_handle = {}; session = vise::Host(nullptr); return s;
    }
    if (api.has_capability("overlay_draw") &&
        api.register_hud(on_hud, nullptr, &hud_handle) == VISE_OK) {
        hud_registered = true;
    } else {
        session.log(VISE_LOG_WARN, "Manual Chambering: HUD unavailable; notifications will be log-only (no modal fallback).");
    }
    session.log(VISE_LOG_INFO, "Manual Chambering 0.9.0: movement-friendly cycles, damage interruption, per-model draw clip capture and auxiliary sound. G / Shift+G=cycle, F1=toggle.");
    return VISE_OK;
}
VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host) {
    if (!session || session.get() != host) return;
    hud.clear();
    if (hud_registered) (void)session.unregister_hud(hud_handle);
    hud_registered = false;
    (void)session.unregister_key(keyboard_handle);
    (void)session.unregister_tick(tick_handle);
    // No game native calls from the host's shutdown thread.
    release_foley();
    core.reset(); animation = {}; equip_rack.reset(); pending.reset(); hazard.reset();
    cycle_requested.store(false); toggle_requested.store(false);
    g_down.store(false); f1_down.store(false);
    keyboard_handle = {}; tick_handle = {}; hud_handle = {};
    session = vise::Host(nullptr);
}
