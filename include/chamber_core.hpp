#pragma once
#include <array>
#include <cstdint>

namespace chambering {
enum class ChamberState : std::uint8_t { Unknown, Unchambered, Chambered };
enum class WeaponClass : std::uint8_t { Unsupported, Pistol, Rifle, Shotgun, Smg, Sniper };
enum class CycleResult : std::uint8_t {
    Unsupported, Disabled, Busy, Empty,
    Chambered, GateReleasedUnverified, EjectedAndChambered, EjectedLastRound,
    EjectionUnavailable
};

struct Settings {
    bool manual_chambering = true;
    bool automatic_chambering = false;
    bool require_chamber_on_draw = true;
    bool block_fire_when_unchambered = true;
    bool weapon_specific_rules = true;
    bool show_hud_status = true;
    std::uint32_t keyboard_chamber_key = 0x47;
};

struct WeaponId {
    std::uint64_t lo{}, hi{};
    bool operator==(const WeaponId&) const noexcept = default;
};

struct WeaponState {
    std::uint32_t weapon_hash = 0;
    WeaponClass weapon_class = WeaponClass::Unsupported;
    ChamberState chamber = ChamberState::Unknown;
    // -1: no verified live clip count. Otherwise this is the total in-gun
    // ammunition INCLUDING the chamber. Never invent a live count.
    int ammo_in_clip = -1;
    WeaponId id{};
};

class ChamberCore {
public:
    explicit ChamberCore(Settings settings = {}) : settings_(settings) {}
    const Settings& settings() const noexcept { return settings_; }
    Settings& settings() noexcept { return settings_; }
    void on_weapon_equipped(std::uint32_t hash, WeaponClass cls, int ammo, WeaponId id = {});
    void holster() noexcept;
    // The caller may supply true only when its ammo adapter owns/has confirmed
    // the decrement. The offline tests exercise this with a synthetic clip.
    CycleResult request_cycle(bool ejection_confirmed = false) noexcept;
    bool request_manual_chamber() noexcept;
    void on_ammo_changed(int ammo) noexcept;
    void tick(double seconds) noexcept;
    bool can_fire() const noexcept;
    bool cycling() const noexcept { return remaining_ > 0.0; }
    void reset() noexcept;
    const WeaponState& weapon() const noexcept { return weapon_; }

private:
    void save_active() noexcept;
    Settings settings_{};
    WeaponState weapon_{};
    std::array<WeaponState, 32> cache_{};
    std::size_t replacement_{};
    double remaining_ = 0.0;
};
} // namespace chambering
