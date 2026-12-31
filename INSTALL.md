# Installing Plug

## What you need first
- Grand Theft Auto VI (PC) — a copy you own.
- ViceHook 0.14+ installed, with a loader that loads `.asi` plugins (its `mods` folder is where plugins live).

## Steps

1. **Driver.** Copy `release/Plug.asi` into your loader's `mods` folder.

2. **Phone UI.** The app's on-screen layout ships as a `data.rpf`. Build it once:
   - Generate the layouts: `python tools/make_plug_mod.py` (writes the `.zmt.xml` files).
   - Put `phone-ui/app_icon_plug.png` in `data/ttdb/ui/ttdb_ui.ttpf/`.
   - Pack everything into `data.rpf` with ViceHook's `vicerpf` tool, using `phone-ui/vicerpf-mod.json`.
   - Drop the resulting `data.rpf` into your `mods` folder.
   See `phone-ui/README.md` for the exact layout.

3. **Settings.** Copy `config/plug_phone.ini` into the `mods` folder. Open it in a text editor to
   change the hotkey, how often buyers show up, and so on.

4. **(Optional) Voices.** See "Voices" in the main README.

5. **Wallpaper (optional).** Plug can show a background image behind the app. Add your own image
   as `plug_bg_gloss.png` in `data/ttdb/ui/ttdb_ui.ttpf/` and repack. (Not included here — bring your own.)

6. **Play.** Launch the game. Open the phone, scroll to the **Plug** tile, press A. The first run
   helps you line the app up with your phone's screen. Press `F6` to open Plug anytime.

## Updating
Replace `Plug.asi` with a newer build. If you changed the layout, rebuild and replace `data.rpf` too.

## Uninstall
Remove `Plug.asi`, the Plug `data.rpf`, and the `plug_*` files from your `mods` folder.
