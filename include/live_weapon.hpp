#pragma once
#include <vise_game.hpp>
#include "chamber_core.hpp"
#include <array>
#include <optional>

namespace chambering::live {
namespace n = vise::natives;
using Inv = vise::game::NativeInvoker;
using Ped = vise::NativeHandle;

// 1.0.2.1 inventory native ABI, documented in the supplied SDK and
// corroborated by the user's Chamber Check on Demand source.
struct alignas(16) Guid {
    std::array<uint64_t, 4> cells{};
    WeaponId id() const noexcept { return {cells[0], cells[1]}; }
    bool valid() const noexcept { return cells[0] || cells[1]; }
};
template<class... A>
std::optional<bool> flag(const Inv& inv, uint64_t native, const A&... args) noexcept {
    vise::NativeCall call{};
    if (!(Inv::push_arg(call, args) && ...)) return std::nullopt;
    if (!inv.call_raw(native, call) || call.ctx.return_count == 0) return std::nullopt;
    return (call.return_u64() & 0xffu) != 0;
}
inline std::optional<Guid> current_guid(const Inv& inv, Ped ped) noexcept {
    Guid guid{};
    if (!flag(inv, n::WEAPON::_GET_CURRENT_PED_WEAPON_GUID, ped, guid.cells.data()).value_or(false)
        || !guid.valid()) return std::nullopt;
    return guid;
}
inline std::optional<int> clip(const Inv& inv, Ped ped, Guid guid) noexcept {
    alignas(16) std::array<uint64_t, 2> rounds{};
    if (!flag(inv, n::WEAPON::GET_AMMO_IN_CLIP_BY_INVENTORY_UID, ped,
              rounds.data(), guid.cells.data()).value_or(false)) return std::nullopt;
    const int count = static_cast<int32_t>(rounds[0] & 0xffffffffu);
    if (count < 0 || count > 1000) return std::nullopt;
    return count;
}
struct Sample { Guid guid; int rounds; };
inline std::optional<Sample> sample(const Inv& inv, Ped ped) noexcept {
    const auto guid = current_guid(inv, ped);
    if (!guid) return std::nullopt;
    const auto rounds = clip(inv, ped, *guid);
    if (!rounds) return std::nullopt;
    return Sample{*guid, *rounds};
}
inline std::optional<WeaponClass> weapon_class(const Inv& inv, uint32_t hash) noexcept {
    const auto group = inv.try_call<uint32_t>(n::WEAPON::GET_WEAPONTYPE_GROUP, hash);
    if (!group || !*group) return std::nullopt;
    switch (*group) {
        case 0x18D5FA97u: return WeaponClass::Pistol;
        case 0x39D5C192u: case 0xDC8FB3E9u: return WeaponClass::Rifle;
        case 0xC6E9A5C5u: return WeaponClass::Smg;
        case 0xB7BBD827u: return WeaponClass::Sniper;
        case 0x33431399u: return WeaponClass::Shotgun;
        // Revolvers and other classes are intentionally left alone.
        default: return WeaponClass::Unsupported;
    }
}
enum class WriteResult { Confirmed, NotAttempted, Unconfirmed };
inline WriteResult eject_one(const Inv& inv, Ped ped, const Sample& expected) noexcept {
    // A fresh read is required before a write. The setter receives a real GUID
    // pointer (never a weapon hash) and is called exactly once per action.
    auto before = sample(inv, ped);
    if (!before || before->guid.id() != expected.guid.id() || before->rounds != expected.rounds ||
        before->rounds <= 0) return WriteResult::NotAttempted;
    const int32_t target = before->rounds - 1;
    const bool sent = inv.invoke_void(n::WEAPON::SET_AMMO_IN_CLIP, ped,
                                     before->guid.cells.data(), target);
    const auto after = sample(inv, ped);
    if (sent && after && after->guid.id() == before->guid.id() && after->rounds == target)
        return WriteResult::Confirmed;
    // Never retry automatically: the game could have applied the first write.
    return WriteResult::Unconfirmed;
}
}
