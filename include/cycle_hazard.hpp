#pragma once
#include "live_weapon.hpp"
#include <cmath>

namespace chambering::live {
// Read-only health and armour snapshots; do not clear global damage flags
// or change health. Missing readings are not treated as an actual hit.
class CycleHazard {
    std::optional<int32_t> health_;
    std::optional<float> armour_;
public:
    enum class Reason { None, Damage, Falling, Attacked };
    void reset() noexcept { health_.reset(); armour_.reset(); }
    Reason poll(const Inv& inv,Ped ped) noexcept {
        const auto health=inv.try_call<int32_t>(n::ENTITY::GET_ENTITY_HEALTH,ped);
        auto armour=inv.try_call<float>(n::PED::_GET_PED_TOTAL_ARMOUR,ped);
        if (armour && (!std::isfinite(*armour) || *armour<0.0f)) armour.reset();
        const bool hit=(health && health_ && *health < *health_) ||
                       (armour && armour_ && *armour+0.01f < *armour_);
        if (health) health_=health;
        if (armour) armour_=armour;
        // A hit can also be reflected in a stun/melee state before a health
        // decrease is reported. Do not cancel for ambient hostility/aiming.
        if (hit) return Reason::Damage;
        for (auto h : {n::PED::IS_PED_FALLING,n::PED::IS_PED_FALLING_OVER,n::PED::IS_PED_RAGDOLL})
            if (flag(inv,h,ped).value_or(false)) return Reason::Falling;
        for (auto h : {n::PED::IS_PED_BEING_STUNNED,n::PED::IS_PED_IN_MELEE_COMBAT})
            if (flag(inv,h,ped).value_or(false)) return Reason::Attacked;
        return Reason::None;
    }
};
}
