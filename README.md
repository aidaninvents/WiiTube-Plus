# Wii Tube+

**Wii Tube+** merges the options, themes, RiiTube playback, and media engine of **[Passha64/WiiMCPlus](https://github.com/Passha64/WiiMCPlus)** with the YouTube channel viewer, live stream player, and TV-style GUI direction of **[aidaninvents/WiiTube](https://github.com/aidaninvents/WiiTube)**.

> Note: GitHub repository names cannot contain `+`, so the repository is named `WiiTube-Plus` and the Homebrew Channel app is **Wii Tube+** (`apps/wiitubeplus/`).

## Merged Features

### From WiiMC+ (`Passha64/WiiMCPlus`)
- Themes: **Black**, **White**, **Paper**, **WiiMC Classic**, and custom **SD themes** (`16:9` and `4:3` / CRT)
- **12-section Settings** (Normal & Advanced modes), **Calibrate the TV**, and **576p** support
- **RiiTube** plain-HTTP progressive VOD playback with seeking (keeps `WiiMC/3.1.0` User-Agent intact)
- **11 languages** + CJK & Cyrillic font loading
- DVD video & `.iso` / `VIDEO_TS` disc menus, SMB2/3, FTP, DLNA/UPnP, Music player with cover & queue, Internet radio / HLS `.m3u` lists, Nintendo (`.mo`, `.thp`, `.ppm`, `.kwz`) and classic formats (`.rm`, `.rmvb`, `.smk`)

### From Wii Tube (`aidaninvents/WiiTube`)
- `source/utils/wiitube_plus.h` / `.cpp` unified YouTube & Live engine adapted to WiiMC+'s `http_request()` API:
  - Normal VODs route to **RiiTube** (`http://riitube.rc24.xyz/video/wii/?q=<id>`)
  - Live streams route to the **Wii Tube proxy / Railway** (`https://wiitube-proxy-production.up.railway.app`) using **Matroska + AAC-LC** streaming
  - Search cards (`WTP_SearchCards`), Channel metadata (`WTP_FetchChannelInfo`), and Channel tab queries (`WTP_GetChannelTabCards`)
- App lives in `apps/wiitubeplus/` so it can coexist alongside both **WiiMC+** (`apps/wiimcplus/`) and **Wii Tube** (`apps/wiitube/`)

## Next Milestones
- Full **Wii Tube TV-style GUI** screen (`menu_youtube.cpp`) with theme-aware colors pulled from WiiMC+'s `look` system
- Interactive **Channel Viewer** tabs (**Home / Videos / Shorts / Live**) & live badge UI
- **Device Connect** remote pairing inside Online Media

## Credits
- **[Passha64/WiiMCPlus](https://github.com/Passha64/WiiMCPlus)** — themes, settings, RiiTube, media engine base
- **[aidaninvents/WiiTube](https://github.com/aidaninvents/WiiTube)** — YouTube live stream proxy, Matroska AAC-LC pipeline, channel & TV GUI
- **Tantric, rodries, Diego A.** — original WiiMC / WiiMC-SS
