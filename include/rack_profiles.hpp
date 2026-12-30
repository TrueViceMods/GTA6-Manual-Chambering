#pragma once
#include "live_weapon.hpp"
#include <array>
#include <cstdio>
#include <string_view>

namespace chambering::live {
struct RackClip {
    uint32_t dict{}, body{}, object{};
    bool valid() const noexcept { return dict != 0 && body != 0; }
};
inline constexpr std::array<std::string_view,8> rack_names{
    "rack", "rack_a", "racking", "racking_a", "rack_01", "racking_01", "racking_rh", "racking_lh"
};
inline uint32_t object_clip(std::string_view name) noexcept {
    char buf[48]{};
    std::snprintf(buf,sizeof buf,"w_%.*s",static_cast<int>(name.size()),name.data());
    return vise::game::joaat32(buf);
}
inline const char* rack_family(WeaponClass cls,uint32_t hash) noexcept {
    switch(cls) {
        case WeaponClass::Pistol: return "pistol@polymer_01";
        case WeaponClass::Rifle:
            return (hash == 0x5DD5E66Du || hash == 0xA13BCF8Eu)
                ? "autorifle@assault_01" : "autorifle@carbine_01";
        case WeaponClass::Smg: case WeaponClass::Sniper: return "autorifle@carbine_01";
        case WeaponClass::Shotgun: return "shotgun@pumpaction_01";
        default: return nullptr;
    }
}
inline uint32_t rack_dict(const char* family,const char* stance="stand",const char* hand="rh") noexcept {
    char name[128]{};
    std::snprintf(name,sizeof name,"gameplay@combat@weapon@%s@racking@loco@%s@%s",family,stance,hand);
    return vise::game::joaat32(std::string_view(name));
}
}
