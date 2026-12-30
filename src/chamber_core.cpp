#include "chamber_core.hpp"

namespace chambering {
void ChamberCore::save_active() noexcept {
    if (!weapon_.weapon_hash || weapon_.weapon_class == WeaponClass::Unsupported)
        return;
    for (auto& w : cache_) {
        if ((w.weapon_hash == weapon_.weapon_hash && w.id == weapon_.id) || w.weapon_hash == 0) {
            w = weapon_;
            return;
        }
    }
    cache_[replacement_++ % cache_.size()] = weapon_;
}

void ChamberCore::holster() noexcept {
    // Pending visual cycles are canceled by the adapter before holstering.
    // A committed action remains committed during the short post-cycle delay.
    if (!settings_.require_chamber_on_draw) save_active();
    weapon_ = {};
    remaining_ = 0.0;
}

void ChamberCore::on_weapon_equipped(std::uint32_t hash, WeaponClass cls, int ammo, WeaponId id) {
    if (hash == 0 || cls == WeaponClass::Unsupported) {
        holster();
        return;
    }
    if (hash == weapon_.weapon_hash && cls == weapon_.weapon_class && id == weapon_.id) {
        on_ammo_changed(ammo);
        return;
    }
    holster();
    if (!settings_.require_chamber_on_draw) {
        for (const auto& w : cache_) {
            if (w.weapon_hash == hash && w.weapon_class == cls && w.id == id) {
                weapon_ = w;
                on_ammo_changed(ammo);
                return;
            }
        }
    }
    weapon_ = {hash, cls, settings_.automatic_chambering && ammo > 0
        ? ChamberState::Chambered : ChamberState::Unchambered, ammo, id};
}

void ChamberCore::on_ammo_changed(int ammo) noexcept {
    const int old = weapon_.ammo_in_clip;
    weapon_.ammo_in_clip = ammo;
    if (ammo == 0 || (old == 0 && ammo > 0)) {
        weapon_.chamber = ChamberState::Unchambered;
        remaining_ = 0.0;
    }
}

CycleResult ChamberCore::request_cycle(bool ejection_confirmed) noexcept {
    if (!settings_.manual_chambering) return CycleResult::Disabled;
    if (weapon_.weapon_class == WeaponClass::Unsupported) return CycleResult::Unsupported;
    if (cycling()) return CycleResult::Busy;
    if (weapon_.chamber == ChamberState::Chambered) {
        if (weapon_.ammo_in_clip <= 0 || !ejection_confirmed)
            return CycleResult::EjectionUnavailable;
        // The verified adapter must have committed exactly one round loss.
        --weapon_.ammo_in_clip;
        remaining_ = 0.35;
        if (weapon_.ammo_in_clip == 0) {
            weapon_.chamber = ChamberState::Unchambered;
            return CycleResult::EjectedLastRound;
        }
        return CycleResult::EjectedAndChambered;
    }
    if (weapon_.ammo_in_clip == 0) return CycleResult::Empty;

    weapon_.chamber = ChamberState::Chambered;
    remaining_ = 0.35;
    return weapon_.ammo_in_clip < 0 ? CycleResult::GateReleasedUnverified
                                    : CycleResult::Chambered;
}

bool ChamberCore::request_manual_chamber() noexcept {
    const auto r = request_cycle(false);
    return r == CycleResult::Chambered || r == CycleResult::GateReleasedUnverified;
}

void ChamberCore::tick(double seconds) noexcept {
    if (seconds <= 0.0 || remaining_ <= 0.0) return;
    remaining_ -= seconds;
    if (remaining_ < 0.0) remaining_ = 0.0;
}

bool ChamberCore::can_fire() const noexcept {
    if (!settings_.manual_chambering || !settings_.block_fire_when_unchambered)
        return true;
    if (weapon_.weapon_class == WeaponClass::Unsupported) return true;
    return !cycling() && weapon_.chamber == ChamberState::Chambered
        && weapon_.ammo_in_clip != 0;
}

void ChamberCore::reset() noexcept {
    weapon_ = {};
    cache_ = {};
    replacement_ = 0;
    remaining_ = 0.0;
}
} // namespace chambering
