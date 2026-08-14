# Red-IPTV

All-in-one native media hub for jailbroken PlayStation 4, built with the
[OpenOrbis PS4 Toolchain](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain).
Developed by **IDrissx**.

One app, one minimal AMOLED-black UI:

| Feature | Details |
| --- | --- |
| IPTV / Live TV | Xtream Codes `player_api.php`: live channels, VOD, series/episodes, categories, EPG, search, favorites |
| Playlists | Plain `.m3u` / `.m3u8` playlists over HTTP(S) or from USB, including HLS master playlists; the **Playlists** tile lists every saved playlist with its groups, search and favorites |
| DLNA / UPnP browser | SSDP discovery, MediaServer `ContentDirectory` Browse/Search, DIDL-Lite parsing, folder-through playback |
| DLNA receiver (cast target) | Console advertises itself as a MediaRenderer: AVTransport + RenderingControl, so phones and PCs can cast to it and keep control of play/pause/seek/volume |
| USB & local playback | Browses `/mnt/usb*`, internal storage and any configured path; video, audio, images are detected by extension |
| Player | `libSceAvPlayer` — HLS, TS, MP4, MKV, local files; pause, seek, volume, aspect modes, timed-text subtitles, OSD, queue autoplay, resume-where-you-left-off |
| Codec check | Streams whose codec the PS4 has no decoder for (AV1, VP9, VVC) get a badge in the list and an explanation dialog instead of opening on a black screen |
| Extras | Favorites, watch history, the console's own `SceImeDialog` keyboard (drawn keyboard as fallback), accent colours, true-black toggle, clock/FPS overlay, in-app log viewer, About screen |

## Layout

```
src/core     logging, JSON, XML, settings/favorites/history, task runner, utils
src/net      HTTP client (sceHttp/sceSsl) and minimal HTTP server
src/iptv     Xtream Codes client, M3U/HLS parser
src/dlna     SSDP, MediaServer browser, MediaRenderer (cast receiver)
src/media    libSceAvPlayer wrapper rendering into an SDL texture
src/ui       theme, FreeType text, primitives/icons, image cache, input, widgets
src/app      App controller and every screen
```

## Building

```sh
export OO_PS4_TOOLCHAIN=/path/to/OpenOrbis/PS4Toolchain
make          # eboot.bin + IV0000-REDI00001_00-REDIPTVMEDIAHUB0.pkg
make elf      # eboot.bin only
make clean
```

Requirements: OpenOrbis PS4 Toolchain (v0.5.4 tested) with `clang`, `clang++` and
`ld.lld` (LLVM 18) on `PATH`. On Linux the toolchain's `PkgTool.Core`,
`create-fself` and `create-gp4` need .NET and `libssl1.1`.

The produced `.pkg` installs like any other homebrew package (Remote Package
Installer, direct pkg install on 9.00 / 11.00 jailbreaks, ...).

## First run

1. **Settings → Add Xtream portal** — enter the portal URL (`http://host:port`),
   username, password and a display name, then **Test connection**.
   Credentials are stored only on the console, in `settings.json` next to the app
   data directory; nothing is hard-coded or transmitted anywhere else.
2. **Settings → Add M3U playlist** for plain playlists (optional) — an `http(s)`
   address or a path on storage such as `/mnt/usb0/tv.m3u`. Saved playlists are
   opened from the **Playlists** tile on the home screen.
3. **Cast** — enable the DLNA receiver, then pick the console (default name
   `Red-IPTV (PS4)`) in VLC / BubbleUPnP / Windows "Cast to device" / Kodi.
4. **Network** — browse Plex, Jellyfin, a NAS or any DLNA MediaServer.
5. **USB** — plug in an exFAT/FAT32 drive and browse it.

## Controls

| Button | Action |
| --- | --- |
| D-pad / left stick | Navigate |
| ✕ | Select / play, pause & resume in the player |
| ◯ | Back / stop playback |
| □ | Toggle favorite |
| △ | Context (aspect ratio in the player) |
| L1 / R1 | Page up/down, previous/next item in the player |
| L2 / R2 | Skip ±90 s in the player |
| OPTIONS | Screen menu: search, refresh, re-scan, player menu |
| TOUCHPAD | Toggle the on-screen display |

Every hint bar draws the DualShock glyphs with vector primitives, so they show up
regardless of the glyph coverage of the bundled fonts. Settings → About lists the
full legend.

## Notes

* Playback follows the same open → start → event-driven state model as the
  PsVue-Mod video player, implemented natively on `libSceAvPlayer`.
* The toolchain ships FreeType and AvPlayer headers with stripped prototypes;
  `src/ui/freetype_api.h`, `src/media/avplayer_api.h` and `src/net/orbis_http.h`
  declare the entry points actually exported by the system libraries.
* The build produces a signed-for-homebrew fake package; behaviour on real
  hardware depends on your firmware and jailbreak.
* Startup follows the OpenOrbis SDL sample exactly: `libSceFreeTypeOl` is force
  loaded before the first FreeType call (skipping it kills the process with
  CE-34878-0), the window is created at 1920x1080 and drawing goes through the
  window surface software renderer. The user service is left to the SDL port.
* If the app still fails to start, copy `red-iptv.log` from `/data/RedIPTV` (it
  records every initialisation step) and open an issue with it.
