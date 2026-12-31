# Plug on PS5 (jailbroken) — porting notes & checklist

**Status:** experimental / planning. **Offline single-player only. Never go online with mods installed — that's a ban.**

The PC version of Plug is a [ViceHook](https://github.com/0x000NULL/vicehook) `.asi`. On a jailbroken
PS5, [VIModLoader](https://github.com/flashierpeak/VIModLoader) runs PC `.asi`/`.dll` GTA VI mods "as
they are" and bundles a **ViceHook** compatibility layer — so Plug's driver is a real candidate to load
without a rewrite. This file is the plan to make that happen.

## TL;DR

- **Driver should load** (buyers, deals, money, map markers, meet-ups, the F6 overlay, controller input) — it's all ViceHook, same framework Kerosene uses.
- **The in-phone app tile won't port** — it's built by repacking the game's `data.rpf` with vicerpf, which VIModLoader doesn't do. Use Plug's **F6 overlay** instead (it draws itself via ViceHook).
- **Voices won't work** (Windows audio / SAPI) → run subtitles-only: set `tts=0` in `plug_phone.ini`.
- **Native hashes differ** on the PS5 game build → re-probe with the diagnostic already in `src/plug_asi.cpp` (the load-time native probe + FarSpot logging), read the log, patch the hashes that come back missing.

## Requirements (on the console)

- Jailbroken PS5 on **FW 14.40 / 14.42** (temporary WebKit jailbreak — re-run after every reboot).
- **GTA VI, PPSA38500**, matching the exact version VIModLoader supports (currently **v01.003.001**; confirm before anything).
- Likely a **decrypted / dumped copy**: from FW14, retail disc/Store copies are encrypted and the PS5 locks the game's code, so memory mods can't read/change it. (This is the usual reason cheats are "partly working.")

## Setup chain (in this order)

1. **ElNino** — WebKit exploit from the PS5's own browser. Entry point; temporary.
2. **kstuff-ng v1.06** — use the `kstuff-14xx.elf` build (covers 14.00–14.42). Kernel signature bypass.
3. **ShadowMount+** — mounts your fake-package/homebrew so the console registers it.
4. **ps5debug-NG v1.3.5+** — send `ps5debug-NG.elf` with a umtx ELF loader (elfldr); it listens on TCP **744**. This is the live memory read/write (the Cheat Engine equivalent), verified on 14.40.
5. **VIModLoader** (flashierpeak, GPL-3) — inject its ELF over port **9021**, then run `vimod.py` to place mods in `/data/GTAVI-MODS`.

Shortcut: **BrianJr03's "GTA Mod Pack PS5"** adds Leonida Enhanced + ps5debug-NG in Payload Manager and runs one `GTA Mod Pack.elf` that starts VIModLoader + a menu in the tested order.

## Compatibility map (Plug specifically)

ViceHook calls Plug makes (~40): scriptRegister/Wait, nativeInit/Push/Call/Exists/Watch, worldGetAll,
moneyGet/Add, mapMarkerAdd(/ForEntity/Remove), hudObjective/Prompt/Notice/Subtitle, drawRect/Text/
TextFont/Poly/Image, createTexture, getTextWidth, getPadKind, blockGameInput, keyboardHandlerRegister,
showNotification, memRead, logLine, spawnPed/Object/Vehicle, giveWeapon, phoneAppAdd/Remove.

- **Expected OK:** the drawing calls (overlay), natives, world/money/marker/hud, pad input.
- **Expected to fail / degrade on PS5:**
  - `phoneAppAdd/Remove` → the in-phone tile. Skip it; rely on F6 overlay.
  - `spawnPed/spawnObject` → already flaky on the PC setup ("no ped task type"); treat as unavailable.
  - Windows audio (voice `.wav` playback, SAPI TTS) → off; subtitles only.
  - `keyboardHandlerRegister` → no keyboard on console; input must come through the pad (we already read pad via getPadKind/blockGameInput).
- **Unknown until tested:** exactly which `vh.*` VIModLoader's ViceHook layer exposes, and which native hashes resolve on PPSA38500.

## Test loop (each console session)

1. **Prove the pipeline first** — load a known-good mod (Kerosene or Homestead) through VIModLoader. If it runs, the door's open.
2. Drop `Plug.asi` into `/data/GTAVI-MODS`, load it, watch the console / ps5debug log.
3. Run with the **native-probe diagnostic** build; collect which hashes report `YES`/`no` and what FarSpot does.
4. Patch the PS5-specific native hashes, set `tts=0`, confirm the F6 overlay draws. Iterate — same loop as the PC highway fix.

## Known risks

- VIModLoader is an **early beta**: crashes and even console shutdowns. **Save by hand first.**
- **Single-player only. Never online.**
- Everything is **version-locked** to the game build; a game update can break it.

## Answer these at the console (then we tailor the rest)

- [ ] Exact GTA VI version installed (e.g. 01.003.001).
- [ ] Copy type: disc / PS Store / dumped FPKG.
- [ ] Which firmware exactly (14.40 or 14.42) and whether the JB stack (kstuff-ng + ps5debug-NG) is stable.

## Sources

- VIModLoader — https://github.com/flashierpeak/VIModLoader
- GTA Mod Pack PS5 — https://github.com/BrianJr03/gta6-mod-pack-ps5
- ps5debug-NG — https://github.com/Pharaoh2k/ps5debug-NG
- kstuff-ng — https://github.com/EchoStretch/kstuff-ng
- ViceHook — https://github.com/0x000NULL/vicehook
- Awesome GTA VI reverse engineering — https://github.com/Ahmet-Dedeler/awesome-gta6-reverse-engineering
