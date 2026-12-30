# GTA6 Manual Chambering 0.9.0 — movement, damage interruption, weapon animation & Foley
Target: VISE Runner 1.2.1 / 1.2.2; game profile 1.0.2.1, Windows x64.

## Install/update
1. Close the game. Extract this ZIP over your existing project at
   B:\mod build\GTA6_Manual_Chambering_Starter (the folder with CMakeLists.txt).
   Replace existing files when prompted.
2. Open that folder in Visual Studio and select Build > Build All.
   The default SDK location remains B:\mod build\VISE-Offline-Luau-0.1.0-windows-x64.
   If CMake does not refresh automatically, reconfigure the project first.
3. Copy the newly built GTA6_Manual_Chambering.asi from
   out\build\x64-debug to your runner's bin\plugins folder and replace
   the old ASI. Keep only one version. There is no extra Luau script or
   runtime WAV file: the sounds are compiled into the ASI.
4. Launch free roam. Hold Shift while running and press G. Verify the
   chamber cycle and sound. Try it with a pistol, SMG, rifle and shotgun.
   F1 toggles the mod for the current session.

## Behavior
- Firing restriction from 0.7.0 (confirmed by user) is unchanged: on a new
  supported draw, trigger is restricted until the manual cycle completes.
  G while already logically chambered retains the previously confirmed
  one-round in-clip reduction. No speculative ammo writes or refunds.
- G or Shift+G works while walking, running, sprinting, or aiming. Upper-body
  animation, secondary slot and keep-locomotion flags are retained; ordinary
  movement no longer cancels the cycle.
- If the game visually blends the animation out early, it retries the
  same clip once without restarting the audio, then finishes the logical
  cycle on a short timed fallback. The game controls animation priority,
  so this cannot guarantee visible movement-compatible playback.
- Actual health loss or armor loss, falling/falling-over, ragdoll, stun or
  melee combat cancel the pending cycle before it commits. Ambient hostility
  or aiming alone are not reasons to cancel. A reload in progress prevents
  a new cycle; ammo/weapon changes, holstering, menus, cutscenes, missions,
  vehicles, death, and enabling/disabling the mod can still safely cancel
  or bypass a pending cycle. This avoids charging a round to another item.
- Small non-modal HUD from 0.6.0 is retained.

## Weapon-specific animation and audio
- Known stock animation families: polymer pistol, carbine, assault rifle,
  pump shotgun. The SMG and sniper use the closest exposed rifle family
  when no exact match has been captured. Only existing game native
  playback APIs are used; no game animation files are redistributed.
- At draw, the targeted guard scans matching rack-family body/object clip
  names for three seconds. If an actual exposed stock body clip is found,
  it saves that dictionary/clip for the specific model in session memory,
  requests targeted stops only for observed rack clips, and prefers that
  exact observed body clip on the next G. A matching w_ clip is attempted
  on the held weapon entity with the body phase, if available. Native
  playback is logged only if observed; a successful native call is not
  sufficient evidence of playback.
- The engine may use an internal draw/equip action that doesn't appear in
  the queried rack dictionaries. This was reported still happening on 0.8.0,
  and neither the log supplied previously nor the SDK identifies that
  original internal function. This build cannot promise to eliminate
  the automatic draw motion or exactly reproduce it for every model.
  Look for "equip rack detected before G" or "no exposed rack clip
  matched the draw" in vise.log. The latter means the guard did not find
  an exposed matching clip; it did not patch the internal engine action.
- The exact stock weapon sound event/bank is not identified. Four original
  short, dry mechanical Foley effects (generated with OpenAI Sound,
  trimmed, downmixed and level-adjusted) are embedded in the ASI, selected
  by weapon family and played once when manual playback starts or the
  timed fallback begins. They are approximations, NOT extracted game
  sounds or one unique sound for every gun. Playback uses one private
  WinMM waveOut device routed to the Windows default output, outside the
  game's spatial audio mix. It stops when a cycle is canceled. If a
  particular stock clip also emits sound, the auxiliary cue may overlap.
  Sound files are included under assets for rebuilding the embedded array;
  tools/embed_foley.py regenerates src/foley_samples.inc (Python standard
  library only). No runtime dependency on Python or the WAVs.

## Validation
Both C++20 test suites were compiled and executed with GCC on Linux
against the uploaded VISE SDK, with -Wall -Wextra -Werror. Mock integration
tests cover Shift+G, movement/aiming, actual health/armor loss, falling,
melee/stun, matching character/object animation arguments, per-model
capture and reuse, visual-only displacement retry and fallback, single
audio cue timing, unchanged firing gate, live clip readback, interruption
without an ammo write, empty/reload handling, switching weapons, HUD,
and missing-native failures. The platform audio backend and actual game
engine have not been tested here. Windows Visual Studio must build the ASI.
The PCM sound files' duration, peak and waveform were checked; sound
quality and synchronization still need in-game verification.

## Credits
User-supplied VISE Developer SDK 1.2.1; user-supplied Chamber Check on Demand
(kGierek/lagman, https://github.com/kGierek/chamber-check-on-demand) informs
the public API and animation naming/parameter layout, not redistributed
implementation or game assets. VISE public documentation:
https://github.com/letilav0/VISE/blob/main/docs/modding-guide.md
Original auxiliary sound effects generated for this project.
