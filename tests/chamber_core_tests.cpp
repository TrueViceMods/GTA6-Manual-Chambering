#include "chamber_core.hpp"
#include <cstdlib>
#include <iostream>
using namespace chambering;
static void check(bool v, const char* what) {
    if (!v) { std::cerr << "FAIL: " << what << '\n'; std::exit(1); }
}
int main() {
    ChamberCore c;
    c.on_weapon_equipped(123, WeaponClass::Pistol, 3);
    check(!c.can_fire(), "first equip locked");
    check(c.request_cycle() == CycleResult::Chambered, "first G chambers");
    check(c.weapon().ammo_in_clip == 3, "first cycle does not delete ammo");
    check(!c.can_fire(), "during cycle locked");
    check(c.request_cycle() == CycleResult::Busy, "repeated action while busy ignored");
    c.tick(0.4);
    check(c.can_fire(), "cycle done");
    check(c.request_cycle() == CycleResult::EjectionUnavailable, "unconfirmed ejection refused");
    check(c.weapon().ammo_in_clip == 3, "no unconfirmed ammo deletion");
    check(c.request_cycle(true) == CycleResult::EjectedAndChambered, "confirmed synthetic ejection");
    check(c.weapon().ammo_in_clip == 2, "one round decremented");
    c.tick(0.4);
    check(c.can_fire(), "still chambered with remaining ammo");
    c.on_ammo_changed(1);
    check(c.request_cycle(true) == CycleResult::EjectedLastRound, "last round ejected");
    c.tick(0.4);
    check(!c.can_fire() && c.weapon().ammo_in_clip == 0, "empty stays locked");
    check(c.request_cycle() == CycleResult::Empty, "cannot chamber zero ammo");
    c.on_ammo_changed(4);
    check(!c.can_fire(), "empty reload requires G");
    check(c.request_cycle() == CycleResult::Chambered, "loaded again");
    c.tick(0.4);
    c.on_weapon_equipped(456, WeaponClass::Rifle, 30);
    check(!c.can_fire(), "new weapon locked");
    c.on_weapon_equipped(123, WeaponClass::Pistol, 4);
    check(!c.can_fire(), "returning to a previously chambered gun requires G");
    check(c.request_cycle() == CycleResult::Chambered, "new draw chambers without deleting ammo");
    c.tick(.4);
    c.holster();
    c.on_weapon_equipped(123, WeaponClass::Pistol, 4);
    check(!c.can_fire(), "same gun re-equipping requires G");
    c.holster();
    check(c.can_fire(), "holstered weapon not blocked");
    c.reset();
    c.on_weapon_equipped(123, WeaponClass::Pistol, -1);
    check(!c.can_fire(), "unknown clip still locks input initially");
    check(c.request_cycle() == CycleResult::GateReleasedUnverified, "unknown clip uses input-only fallback");
    c.tick(0.4);
    check(c.can_fire(), "fallback releases input");
    check(c.request_cycle() == CycleResult::EjectionUnavailable, "unknown clip never fabricates ejection");
    check(c.weapon().ammo_in_clip == -1, "unknown count not fabricated");
    c.reset();
    c.on_weapon_equipped(1, WeaponClass::Unsupported, -1);
    check(c.can_fire() && c.request_cycle() == CycleResult::Unsupported, "non-firearm unaffected");
    Settings retain; retain.require_chamber_on_draw = false;
    ChamberCore optional(retain);
    optional.on_weapon_equipped(9,WeaponClass::Pistol,4,{12,34});
    check(optional.request_cycle()==CycleResult::Chambered,"optional retain mode chambers");
    optional.tick(.4); optional.holster();
    optional.on_weapon_equipped(9,WeaponClass::Pistol,4,{12,34});
    check(optional.can_fire(),"optional retain mode available internally");
    std::cout << "All chamber state tests passed.\n";
}
