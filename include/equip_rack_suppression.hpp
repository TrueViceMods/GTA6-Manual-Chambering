#pragma once
#include "rack_profiles.hpp"
#include <array>
#include <algorithm>
#include <cstdio>
#include <string_view>

namespace chambering::live {
// Target only observable, matching rack clips during a recent weapon draw.
// This is deliberately not a general task clear, animation freeze, or
// engine memory patch. If the automatic motion belongs to an internal
// animation graph which isn't exposed by the native, do not guess a stop.
class EquipRackSuppression {
    struct Probe {
        uint32_t dict{}, clip{};
        bool object{}, seen{}, confirmed_end{};
        unsigned attempts{};
        double last_attempt{};
    };
    std::array<Probe,64> probes_{};
    std::size_t count_{}, cursor_{};
    Ped ped_{}, weapon_{};
    uint32_t hash_{};
    RackClip observed_{};
    double elapsed_{};
    bool active_{}, any_seen_{};
    static constexpr double window_seconds = 3.0;
    static constexpr std::size_t probes_per_tick = 16;

    void family(const char* name) noexcept {
        // Prioritize standing/rh (known stock rack dictionary families).
        for (const char* stance : {"stand", "crouch"}) {
            const auto dict = rack_dict(name,stance);
            for (auto body : rack_names) {
                if (count_+2 > probes_.size()) return;
                probes_[count_++] = {dict, vise::game::joaat32(body), false};
                probes_[count_++] = {dict, object_clip(body), true};
            }
        }
    }
    void start(Ped ped, Ped held, WeaponClass cls, uint32_t hash) noexcept {
        reset();
        ped_=ped; weapon_=held; hash_=hash;
        // The dictionaries correspond to the known stock rack families.
        // The exact clip used by native equip is still not known; each
        // candidate must return a live true before a stop can be requested.
        switch (cls) {
            case WeaponClass::Pistol: family("pistol@polymer_01"); break;
            case WeaponClass::Rifle:
                if (hash==0x5DD5E66Du || hash==0xA13BCF8Eu)
                    family("autorifle@assault_01");
                else family("autorifle@carbine_01");
                break;
            case WeaponClass::Smg:
                family("autorifle@carbine_01");
                family("autorifle@assault_01");
                break;
            case WeaponClass::Sniper: family("autorifle@carbine_01"); break;
            case WeaponClass::Shotgun: family("shotgun@pumpaction_01"); break;
            default: break;
        }
        active_ = count_ != 0 && ped.valid() && held.valid();
    }
    void log_match(const Inv& inv, const Probe& q, const char* action) const noexcept {
        char buf[168]{};
        std::snprintf(buf,sizeof buf,
          "Manual Chambering: equip rack %s (%s), dict=0x%08X clip=0x%08X",
          action, q.object ? "weapon object" : "character",
          static_cast<unsigned>(q.dict),static_cast<unsigned>(q.clip));
        inv.host().log(VISE_LOG_INFO, buf);
    }
    void finish(const Inv& inv) noexcept {
        if (!any_seen_)
            inv.host().log(VISE_LOG_INFO, "Manual Chambering: no exposed rack clip matched the draw; native automatic motion may be internal.");
        else {
            for (std::size_t i=0;i<count_;++i)
                if (probes_[i].seen && !probes_[i].confirmed_end) {
                    log_match(inv,probes_[i],"stop not confirmed");
                }
        }
        active_=false;
    }
public:
    bool active() const noexcept { return active_; }
    RackClip observed() const noexcept { return observed_; }
    void reset() noexcept { *this = {}; }
    // Retain the draw identity; don't rearm automatically on next tick.
    void disarm() noexcept { active_=false; }
    bool observe(Ped ped, Ped held, WeaponClass cls, uint32_t hash) noexcept {
        if (ped==ped_ && held==weapon_ && hash==hash_) return false;
        start(ped,held,cls,hash);
        return true;
    }
    void restart(Ped ped, Ped held, WeaponClass cls, uint32_t hash) noexcept {
        start(ped,held,cls,hash);
    }
    void tick(const Inv& inv, double dt) noexcept {
        if (!active_) return;
        elapsed_ += std::clamp(dt,0.0,0.25);
        if (elapsed_ >= window_seconds) { finish(inv); return; }
        for (std::size_t i=0;i<std::min(probes_per_tick,count_);++i) {
            auto& q=probes_[cursor_++ % count_];
            const Ped entity=q.object ? weapon_ : ped_;
            // Use the same hash-based task query that already worked for G
            // on this runner. Never stop an absent or unconfirmed match.
            const auto playing=flag(inv,n::ENTITY::IS_ENTITY_PLAYING_ANIM,
                                    entity,q.dict,q.clip,int32_t{1});
            if (!playing) continue;
            if (!*playing) {
                if (q.seen && !q.confirmed_end) {
                    q.confirmed_end=true;
                    log_match(inv,q,"no longer playing after stop request");
                }
                continue;
            }
            if (!q.seen) {
                q.seen=true; any_seen_=true;
                // Cache an actual exposed draw match, rather than treating
                // a guessed name as the specific weapon's animation.
                if (!q.object && !observed_.valid()) {
                    observed_={q.dict,q.clip,0};
                    for (auto name:rack_names)
                        if (vise::game::joaat32(name)==q.clip) observed_.object=object_clip(name);
                }
                log_match(inv,q,"detected before G");
            }
            // Bounded retries; no repeated task destruction every frame.
            if (q.attempts >= 2 || (q.attempts && elapsed_-q.last_attempt<.20)) continue;
            q.confirmed_end=false;
            ++q.attempts; q.last_attempt=elapsed_;
            if (!q.object)
                (void)inv.invoke_void(n::TASK::STOP_ANIM_TASK,entity,q.dict,q.clip,-8.0f);
            (void)inv.invoke_void(n::ENTITY::STOP_ENTITY_ANIM,entity,q.dict,q.clip,-8.0f);
        }
    }
};
}
