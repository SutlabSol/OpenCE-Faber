<div align="center">

# OpenCE : Faber

**An expansive Creation, Survival, Forge, Theater, and Multiplayer Suite built on [OpenCE](https://github.com/OpenCommunityEdition/OpenCE) (Halo: Combat Evolved Decompilation Port).**

[![Latest Release](https://img.shields.io/github/v/release/SutlabSol/OpenCE-Faber?label=release&color=2ea44f)](https://github.com/SutlabSol/OpenCE-Faber/releases/latest)
[![Platform: Windows](https://img.shields.io/badge/Platform-Windows-0078D6)](#installation)
[![License: AGPL-3.0-or-later](https://img.shields.io/badge/license-AGPL--3.0--or--later-blue)](LICENSE)

[**Download Latest Release**](https://github.com/SutlabSol/OpenCE-Faber/releases/latest) ·
[Overview & Compatibility](#expanding-on-opence--continued-compatibility) ·
[Features](#features) ·
[Installation](#installation) ·
[Building from Source](#building-from-source)

![OpenCE : Faber Main Menu](docs/images/main_menu.png)

</div>

---

## Expanding on OpenCE & Continued Compatibility

**OpenCE : Faber (`FaberCE v3.27.1`)** builds directly on the native C decompilation and cross-platform architecture of **OpenCE** (`build-486` / `cda675c8` with selective OpenCE `1.0.9` / `build-567` Tier 1 sync and `v46` server/network parity, based on Xbox build `01.01.14.2342`), transforming Halo: Combat Evolved into a direct-boot Firefight, Forge (with SharedForge `.ofpack` support), Theater, OpenSauce (`.yelo`), SPV3 Co-op, OCEM v1/v2 (`.ocem` / `.ocemu` with `SHADER_PBR` & Chimera Zstd/Zlib `.map`), Mantle CS Playtest Bridge, and Competitive Sandbox build (now with dual Classic/Modern UI layouts, per-menu `[menu_layouts]` theme overrides, opt-in MendicantCE Tactical AI, and live-updating Recast & Detour NavMesh + off-mesh drop-down/teleporter links + smart following and cliff safety across Structure BSP and Forge bases) while preserving **100% compatibility** with standard OpenCE installations:

- **Shared Root & Zero Conflicts:** OpenCE : Faber reads your existing `maps/`, `custom_maps/`, `mcc_maps/`, `saves/`, `config.toml`, `brokers.txt`, and `masters.txt` directly. All Faber-exclusive tag caches, custom UI panels, SharedForge `.ofpack` packs (`Faber_data/packs/` or `HALO_FORGE_SHARED_ROOT`), and creator attributions live cleanly inside `Faber_data/` (auto-migrated from legacy v1 layouts).
- **Network Cross-Play & Forge Isolation:** Standard Multiplayer supports OpenCE protocol version `46` with `43–46` cross-play compatibility, while live Forge Multiplayer sessions isolate into `FORGE_NETWORK_VERSION` (`0x4631`) with `!FP:<csv>` MP Asset Guard so stock lobbies are never disrupted.
- **Standalone & Offline-First (with Optional FaberOnline Lite SDK):** Download **`FaberCE-windows-release.zip`** (shipping `FaberCE.exe`, `SDL3.dll`, optional `FaberOnlineLite.dll` v5.19.1, `talking-timer.bin`, `brokers.txt`, `masters.txt`, `init.txt.example`, `gametypes/`, licenses, `README.md`, `CHANGELOG.md`, `CREDITS.MD`, and `Faber_data/`) and run 100% locally offline—or sign in via `FaberOnlineLite.dll` / launch inside **FaberOnline** (`FaberOnline.exe`) for overlay, on-demand cosmetics streaming, and web stats sync. Self-update checks target `SutlabSol/OpenCE-Faber` (`update.faber_repository`) and automatically yield to FaberOnline when managed (`HALO_UPDATE_AUTO=false` / `HALO_DISABLE_SELF_UPDATE=1`).
- **HaloStats.cc & Social Comms (`https://halostats.cc`):** When opted in, sync your Service Record, Firefight/Social/Ranked stats, 96 daily & weekly Challenges, 1,000G Achievements, and live multi-channel `[T]` chat cleanly via the **FaberOnline Lite SDK** (`FaberOnlineLite.dll`) or external FaberOnline overlay (`[Alt+F1]`). Offline standalone play requires no account and performs zero background web traffic.
- **Cross-Compatible Custom Maps & Saves:** Maps forged or modified in **OpenCE : Faber** export as standard Halo Custom Edition `.map` files in `custom_maps/` within vanilla OpenCE's memory layout (`22 MB` Xbox / `23 MB` Custom Edition tag cache, `0x81A00000` game-state base), complete with baked tags and AI encounters, so maps and mid-mission campaign checkpoint saves stay interchangeable with standard OpenCE and OpenForge installations.
- **Original Campaign & Upgrades Intact:** All upstream OpenCE features—including 128-player P2P/LAN netcode, 4-player split-screen, Campaign Co-Op, MCC Workshop map support, the Enemy & Weapon Randomizer, 40 Skulls, Daily Challenges, and High-Res HUD/Text—remain fully intact.

> [!IMPORTANT]
> **No proprietary game maps or copyrighted assets are included in this repository or its releases.** You must supply your own Halo: Combat Evolved `maps/` (or Xbox `.iso` / `.xiso` disc image) and optional Halo Custom Edition `custom_maps/`. On first launch in Forge or the Creation Hub, OpenCE : Faber builds your local tag cache in `Faber_data/cached_tags/` directly from your own maps.

---

## Features

### 1. Unified Select Gamemode Hub
Opening **Multiplayer** presents the Halo Custom Edition-styled **Select Gamemode** hub with five dedicated modes:
- **STANDARD:** Classic Halo CE Multiplayer & Co-Op Campaign over Split-Screen, System Link (LAN), or Internet Play (up to 128 players).
- **RANKED:** Competitive skill-ranked playlists featuring persistent Halo 3-style **1–50 Skill Ranks** alongside Career XP progression.
- **FIREFIGHT:** Wave-based survival on **any** Campaign or Multiplayer map with dynamic dropships, Pelicans, skulls, and generator defense.
- **FORGE:** Real-time 3D In-Engine World Editor & Multiplayer Co-Op Sandbox with cross-map `.ftag` runtime cloning.
- **THEATER:** Automatic match film recording (`.ocreplay`) and in-engine replay playback with free-roam camera director controls.

*(Headless dedicated servers continue to work via OpenCE's `--server` CLI; see [`docs/dedicated_server.md`](docs/dedicated_server.md).)*

---

### 2. Firefight 2.0 — Wave Survival on Any Map

![OpenCE : Faber Firefight Gameplay](docs/images/firefight_gameplay.png)

Play Halo: ODST / Reach-style **Firefight** across **every** Campaign mission and Multiplayer map (including custom maps):
- **Sets, Rounds, Waves & Bonus Rounds:** Structured 5-wave rounds, boss waves with high-ranking commanders, and timed Bonus Rounds with skull multipliers.
- **Dynamic 3D Dropships & Pelicans:** Covenant Spirit Dropships (`c_dropship`) physically descend along 3D flight paths to deploy enemy squads, while UNSC Pelicans (`pelican`) fly in between sets to drop allied Marines, ODSTs, and weapon resupplies.
- **3D Generator Defense:** Optional objective mode spawning physical, destructible Forerunner/Covenant field generators (`c_field_generator` / `c_uplink`) that Covenant squads actively target and players must defend.
- **Progressive Firefight Skulls:** Skulls (`Tough Luck`, `Catch`, `Fog`, `Famine`, `Tilt`, `Mythic`, `Iron`, `Black Eye`, and more) activate progressively per set or can be customized in the pre-game lobby.
- **Custom Firefight HUD Banner:** Real-time wave status (`SET | RND | WAVE`), active skull badges, shared team lives pool, remaining hostiles counter (with automatic straggler radar reveal), and live score multiplier readout.

---

### 3. 3D Forge Mode & Local Tag Cache (`Faber_data/`)
Edit any map in real time, solo or in online Co-Op Forge sessions:
- **3D Monitor Flight & Physics Beam:** Press **`B`** (or **`Tab`**) to toggle between your Spartan and 3D Monitor mode. Grab, move, rotate (Pitch / Yaw / Roll with angle snapping), clone, lock, and delete objects in 3D space.
- **Spawn Palette Previews & Dynamic Lighting:** Browse injectables with live 3D/bitmap Spawn Palette previews backed by the local donor tag cache, and place dynamic lights with clean engine lifecycle cleanup across map resets.
- **Multiplayer Slot Sync & Session Continuity:** Synchronizes Forge palette/object slots reliably across co-op editors with rejoin spawn safety and uninterrupted session state.
- **Cross-Map Runtime Tag Cloning (`.ftag`):** Spawn vehicles, weapons, scenery, interactive machines/doors, bipeds, gametype markers, and live AI combat units from across the entire Campaign and Custom Edition library into any map at runtime.
- **Active In-Engine AI Placement:** Spawn Friendly or Enemy AI actors (`Marines`, `Elites`, `Grunts`, `Jackals`, `Hunters`, `Flood`, `Sentinels`) that immediately initialize with combat perception and pathfinding, and bake directly into `scenario->ai_encounters` when exported.
- **First-Launch Local Tag Cache Builder:** Automatically indexes and extracts `.ftag` bundles and embedded diffuse bitmaps from your local `maps/` and `custom_maps/` into `Faber_data/cached_tags/` on first use, recording full creator attributions in `Faber_data/credits.md`.
- **Standalone `.map` Export (`[F5]`):** Save your creation to `custom_maps/<map_name>.map`, with its preview thumbnail and description stored inside the map (drop a `Faber_data/custom_bmp/<map_name>.bmp` to use your own thumbnail), backed by reserved/non-Faber overwrite guards, atomic `.tmp` saves, and pre-write tag/BSP overlap verification.

> [!NOTE]
> Forge is currently built into the Windows build only.

---

### 4. FaberOnline Overlay, Global Social & Live Chat (`[Alt+F1]` / `[T]`)
Stay connected across main menus, lobbies, custom UI maps, and [`https://halostats.cc`](https://halostats.cc):
- **FaberOnline `[Alt+F1]` Overlay:** Friends, Online players, Lobby roster, Requests, and persistent friend codes (`FBR-XXXX`) are handled through the **`FaberOnline`** / **`FaberOnlineLite.dll`** `[Alt+F1]` overlay (the legacy right-edge vertical `S O C I A L` tab has been removed; `[F10]` stays reserved for screenshots).
- **Online / Away / Appear Offline Presence (`social.status`):** Click the drawer status pill (or run `/status online|away|offline` in chat) to switch your live presence state across both in-game drawers and the **HaloStats.cc** directory.
- **Multi-Channel `[T]` / `[U]` Chat Popup:** Send real-time Ed25519/HMAC-authenticated messages across **Global**, **Clan**, **Friends**, and **DM** channels synced directly with HaloStats.cc Comms.

---

### 5. Theater Mode & Saved Films (`.ocreplay`)
Relive and analyze your best Campaign, Firefight, and Multiplayer matches:
- **Automatic Film Recording:** Matches are automatically recorded to lightweight `.ocreplay` film files in `replays/`.
- **Halo CE Theater Browser:** Browse recent games, save favorite films permanently, rename clips, or delete old recordings.
- **In-Engine Director Controls:** Watch films back in the live engine with **FOLLOW CAM**, **FIRST PERSON**, **FREE DIRECTOR**, and **CINEMATIC** camera modes, tripod zoom, pause, slow-motion (`0.25x` / `0.5x`), fast-forward (`2x` / `4x`), D-pad timeline keyframe scrubbing, and dynamic keyboard/controller button hints.

---

### 6. Dedicated Server CLI
Run headless Windows or Linux dedicated servers via `--server` (`--port`, `--name`, `init.txt`, `gametypes/` templates, and the embedded web status interface); see [`docs/dedicated_server.md`](docs/dedicated_server.md) for CLI flags and deployment examples.

---

### 7. AI Bots & Dynamic Scoring Multipliers
- **Configurable AI Bots:** Add `0–15` AI Bots across 6 skill tiers (**Recruit**, **Easy**, **Normal**, **Heroic**, **Veteran**, **Legendary**, or **Distributed** bell-curve skill variation) to Multiplayer matches, Campaign Co-Op, and Firefight sessions, with automatic player-slot replacement (`bots.replace_on_join`).
- **Dynamic Score Multipliers:** Campaign and Firefight scoring dynamically scales your point multiplier based on base difficulty, active skulls, enemy bot density, and allied bot assistance.

---

### 8. MCC Workshop & CEA Map Support (`mcc_maps/`)
- **Steam Workshop & Local MCC Packages:** Automatically discovers subscribed Halo 1 MCC Steam Workshop items on desktop or loads local MCC packages placed in `mcc_maps/` (with campaign mission ordering, collection grouping, and preview thumbnails). Steam Discovery and Campaign Missions are enabled by default under **Settings > Network Setup > Map Sharing > MCC Packages**, and OpenCE reuses installed MCC base resources directly when needed (if your Steam library is not auto-detected, set `[paths] steam = 'C:\Steam'` in `config.toml`).
- **Automatic MCC Map Sharing:** Host-shared MCC packages and Custom Edition maps download automatically in-game when joining servers with Map Sharing enabled (`network.map_share`), with optional in-memory zlib transfer compression (`network.map_share_compress`, on by default with automatic V1 fallback). See [docs/mcc_maps.md](docs/mcc_maps.md) for package layout and shared resource details.

---

### 9. Service Record, Armor Hall, Challenges & HaloStats.cc Sync
- **Halo 3 / MCC-Style Progression:** Earn persistent Career XP and climb through military ranks and **1–50 Competitive Skill Ranks**, rendered live on the top-right Main Menu nameplate and in-game scoreboard.
- **3D Armor Hall & Cross-Platform Biped Sync (Spartan-II & Sangheili Elite):** Inspect and customize your live rotating 3D Spartan-II and Sangheili Elite models directly inside Main Menus—including custom UI maps—with armor presets, primary/secondary/glow colors, weapon swaps (`[R]`), and rotation controls, synchronized live across multiplayer lobbies via **`FaberOnlineLite.dll` v5.19.1** (`faber_lite_fetch_lobby_armor` / `faber_lite_set_local_armor`).
- **196 Emblems, 141+ Streamed Nameplates, 16 Visors, 16 Armor FX & 32 Weapon/Armor Skins:** Customize a 2-layer emblem from **196 Halo 3, Halo 4 & Season 2 foregrounds** × **16 beveled backgrounds** with 32-bit color palette accuracy, **141+ high-res nameplates** (streamed on demand via `FaberOnlineLite.dll` including 24 country flags & seasonal rewards), **16 Custom Metallic Visor Styles**, **16 Mythic Armor Effects**, **16 Weapon Skins**, and **16 Armor Skins** with per-category opt-out toggles.
- **96-Challenge Rotation, 1,000G Achievements & HaloStats.cc:** Track Daily/Weekly Challenges and 1,000G Achievements in-game and sync automatically to [`https://halostats.cc`](https://halostats.cc) via local **Ed25519 profile keys** (with private Firefight / Social / Ranked K/D split, visibility controls, and 6-digit web pairing).

---

### 10. Online Co-Op, Gameplay & Engine Enhancements (OpenCE `build-486`)
Recent engine synchronization and Faber stability passes also include:
- **Online Co-Op & Custom Scene Fixes:** Prioritizes scripted/cutscene cameras over spectating, fixes collision-safe horizontal host-follow camera positioning, queues BSP volume trigger crossings until co-op synchronization completes (with scripted BSP switch hold and stranded player rescue), and validates player placement with safe-location retries and checkpoint rewind.
- **Custom Edition Menus & Controls:** Adds in-game **Choose Team** support and map-authored pause/settings widgets on Custom Edition maps, full **Controller Remapping**, and expanded Server Setup options.
- **Rendering, Vehicles & Audio:** Adds Vehicle Riding with smooth rider node interpolation, first-person arm shield flare (`display.viewmodel_shield`), non-power-of-two (NPOT) DXT Custom Edition bitmap support, and expanded software sound mixer virtual/actual channels.

---

## Installation

### Requirements
You need your own copy of **Halo: Combat Evolved** map files (no `.map` files are included in this repo or release):
- **Xbox / Retail Maps (`maps/`):** Place your Xbox `.map` files (or an Xbox `.iso` / `.xiso` disc image, which the game will automatically unpack on first launch) into the `maps/` folder beside the executable.
- **Custom Edition Maps (`custom_maps/` — Optional, Recommended for Forge & Creation Hub):** Place Halo Custom Edition `.map` files along with `bitmaps.map`, `sounds.map`, and `loc.map` inside `custom_maps/`.
- **MCC Workshop & CEA Maps (`mcc_maps/` — Optional):** Subscribed Steam Workshop maps are discovered automatically on desktop, or local MCC packages can be placed in `mcc_maps/`.

---

### Full Standalone Release
Use `FaberCE-windows-release.zip` from [Releases](https://github.com/SutlabSol/OpenCE-Faber/releases/latest) — a complete, self-contained installation:
1. Download **`FaberCE-windows-release.zip`** from the [Releases](https://github.com/SutlabSol/OpenCE-Faber/releases/latest) page and extract it to a new folder (e.g. `C:\Games\FaberCE\`).
2. Copy your `maps/` folder (or Halo Xbox `.iso` / `.xiso`) and optional `custom_maps/` / `mcc_maps/` folders into that directory.
3. Launch **`FaberCE.exe`**.

```text
FaberCE/
├── FaberCE.exe             # Primary OpenCE : Faber executable
├── SDL3.dll                # SDL3 runtime library
├── FaberOnlineLite.dll     # Optional FaberOnline Lite v5.19.1 runtime SDK
├── brokers.txt             # P2P lobby broker list
├── masters.txt             # Custom Edition master server list
├── init.txt.example        # Dedicated server command template
├── gametypes/              # Built-in server gametype templates
├── LICENSE.txt             # AGPL-3.0 license + third-party notices (*-LICENSE.txt)
├── Faber_data/             # Faber UI assets, marker tags, custom_tags/, and local cached_tags/
├── maps/                   # (User-provided) Halo Xbox / PC campaign & multiplayer .map files
├── custom_maps/            # (User-provided) Halo Custom Edition .map files & resource maps
└── mcc_maps/               # (Optional) Local Halo 1 MCC packages
```

---

## Building from Source

### Prerequisites (Windows)
- **Python 3.9+**
- **Ninja** (`ninja`)
- **LLVM / Clang** (`clang`, `lld-link`, `llvm-rc`, `llvm-objcopy`) targeting `i686-pc-windows-msvc`
- **Visual Studio Build Tools / Windows SDK** (32-bit x86 MSVC CRT & Windows SDK headers/libs)

*(SDL3 is downloaded and verified automatically by `configure.py` into `build/windows/third_party/`.)*

### Compile & Package
```powershell
python configure.py --release --portable
ninja windows
# Or build + package standalone dist/FaberCE-windows-release.zip:
python tools/ci_build.py windows release --zip
```
*(Run `python configure.py` without `--release --portable` for debug/dev builds.)*

This builds:
- `build/windows/FaberCE.exe`
- `build/windows/SDL3.dll`
- `build/windows/brokers.txt`, `masters.txt`, `init.txt.example`, `gametypes/`, and license notices
- `build/windows/Faber_data/` (including `themes/` & `tools/ui_theme_studio/`)
- `build/windows/Launch_UI_Studio.bat` — Companion Visual UI & HUD Theme Studio launcher

### UI & HUD Theme Customization, Live UI Forge `[F7]`, and Companion Studio
- **Theme Packs (`Faber_data/themes/<id>/`)**: Customize all 88+ menus (`menus/` + `<override>` patches), HUD elements (`hud/hud_layout.xml` & `hud/images/*.png`), overlays (`overlays/overlays.xml`), Social/Firefight icons (`social/*.png`), Forge 3D overlay (`forge/forge_ui.xml`), fonts (`fonts/fonts.json` + `.ttf`), and cursor (`cursor/menu_cursor.png`), with `theme.toml` inheritance and `Settings -> UI` switching.
- **In-Engine Live UI Forge Mode (`[F7]`, or `Shift+F7` in Forge)**: Drag, resize, recolor, swap PNGs, toggle visibility, and save changes live over menus and HUD (`[F8]` or `ui_theme_reload` for instant reload).
- **Companion Visual Theme Studio (`Launch_UI_Studio.bat`)**: Browser-based drag-and-drop XML/PNG editor for themes, menus, HUD, overlays, and Forge UI with live game reload triggers.

### Other platforms (Linux / Steam Deck)
The Linux, Android and web builds (`ninja linux`, `ninja android`, `ninja web`; see [AGENTS.md](AGENTS.md) and the READMEs under `port/`) compile everything in `port/linux/game/`, including Firefight, Theater, the firing range, the tag editor and the server director, but **not Forge** (`port/forge/`), which is Windows-only for now. See [port/forge/assets/README.md](port/forge/assets/README.md). To run the full Windows build (including Forge) on Linux or Steam Deck via Proton, see [docs/LINUX_STEAM_DECK.md](docs/LINUX_STEAM_DECK.md).

---

## Credits & License
- **OpenCE : Faber (`FaberCE`)** is developed by **Mota-lev (`SutlabSol`)**, expanding upon the [OpenCE](https://github.com/OpenCommunityEdition/OpenCE) project (`bnunu/halo-1`, `punpckhdq/halo`, and contributors).
- Complete source code, library, shader, SDK, and **transitive upstream attribution** (including **GulchCE / `chestahh`**, **OpenH1 / `g0atbutt`**, **Chimera & Invader / `SnowyMouse`**, **OpenSauce / `Kornman00`**, **TriggerEffectGenerator / John "Nielk1" Klein**, **SDL3**, **Bungie `hcex`**, **Gearbox Halo PC/CE**, **Overpass**, **Newtown / Roger White**, **Lucide / Feather Icons**, **Kenney**, **AL2009man**, **Rose on Toast**, and all 22 `port/third_party/` libraries) is documented in [`CREDITS.MD`](CREDITS.MD) and [`AUTHORS.md`](AUTHORS.md), and viewable in-game via **Settings -> `ABOUT`**, **`MODS -> CREDITS`**, or the **`credits`** console command.
- The high-res HUD is built on the work of Aerocatia, MrBruh, and Jessie in [Halo PC Restored](https://github.com/Aerocatia/halopc-restored).
- Community custom map tags extracted by the local tag cache builder are cataloged in `Faber_data/credits.md`.
- Licensed under the [GNU Affero General Public License v3.0 or later (`AGPL-3.0-or-later`)](LICENSE). Each vendored library's licence, version and upstream are listed in [`CREDITS.MD`](CREDITS.MD) and [`port/third_party/`](port/third_party).
