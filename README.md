<div align="center">

# OpenCE : Faber

**An expansive Creation, Survival, Forge, Theater, and Multiplayer Suite built on [OpenCE](https://github.com/OpenCommunityEdition/OpenCE) (Halo: Combat Evolved Decompilation Port).**

[![Latest Release](https://img.shields.io/github/v/release/SutlabSol/OpenCE-Faber?label=release&color=2ea44f)](https://github.com/SutlabSol/OpenCE-Faber/releases/latest)
[![Platform: Windows](https://img.shields.io/badge/Platform-Windows-0078D6)](#installation)
[![Engine: 512 MB Map Support](https://img.shields.io/badge/Map%20Limit-512%20MB%20%2F%201%20GB%20RAM-orange)](#10-engine--memory-upgrades-512-mb-map-limit)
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

**OpenCE : Faber** builds directly on the native C decompilation and cross-platform architecture of **OpenCE** (`build-435`, based on Xbox build `01.01.14.2342`), transforming Halo: Combat Evolved into a complete creation and replayable sandbox platform while preserving **100% compatibility** with standard OpenCE installations:

- **Shared Root & Zero Conflicts:** OpenCE : Faber reads your existing `maps/`, `custom_maps/`, `mcc_maps/`, `saves/`, `config.toml`, `brokers.txt`, and `masters.txt` directly. All Faber-exclusive tag caches, custom UI panels, marker bundles, and creator attributions live cleanly inside `Faber_data/`.
- **Network Cross-Play & Forge Isolation:** Standard Multiplayer supports OpenCE protocol version `44` with `43–44` cross-play compatibility, while live Forge Multiplayer sessions isolate into `FORGE_NETWORK_VERSION` (`0x4631`) so stock lobbies are never disrupted.
- **Standalone, Drop-In & Self-Updating:** Download the **Full Standalone Release** (including `OpenCE - Faber.exe`, `halo.exe`, `SDL3.dll`, `brokers.txt`, `masters.txt`, and `Faber_data/`), drop `OpenCE - Faber.exe` and `Faber_data/` straight into an existing OpenCE directory, and stay current via built-in release update checks against `SutlabSol/OpenCE-Faber`.
- **Cross-Compatible Custom Maps:** Maps forged or modified in **OpenCE : Faber** export as standard Halo Custom Edition `.map` files in `custom_maps/`, complete with baked tags and AI encounters, so they can be hosted and P2P-shared with standard OpenCE players.
- **Original Campaign & Upgrades Intact:** All upstream OpenCE features—including 128-player P2P/LAN netcode, 4-player split-screen, Campaign Co-Op, MCC Workshop map support, the Enemy & Weapon Randomizer, 40 Skulls, Daily Challenges, and High-Res HUD/Text—remain fully intact.

> [!IMPORTANT]
> **No proprietary game maps or copyrighted assets are included in this repository or its releases.** You must supply your own Halo: Combat Evolved `maps/` (or Xbox `.iso` / `.xiso` disc image) and optional Halo Custom Edition `custom_maps/`. On first launch in Forge or the Creation Hub, OpenCE : Faber builds your local tag cache in `Faber_data/cached_tags/` directly from your own maps.

---

## Features

### 1. Unified Select Gamemode Hub
Opening **Multiplayer** presents the Halo Custom Edition-styled **Select Gamemode** hub with seven dedicated modes:
- **STANDARD:** Classic Halo CE Multiplayer & Co-Op Campaign over Split-Screen, System Link (LAN), or Internet Play (up to 128 players).
- **RANKED:** Competitive skill-ranked playlists featuring persistent Halo 3-style **1–50 Skill Ranks** alongside Career XP progression.
- **FIREFIGHT:** Wave-based survival on **any** Campaign or Multiplayer map with dynamic dropships, Pelicans, skulls, and generator defense.
- **FORGE:** Real-time 3D In-Engine World Editor & Multiplayer Co-Op Sandbox with cross-map `.ftag` runtime cloning.
- **THEATER:** Automatic match film recording (`.ocreplay`) and in-engine replay playback with free-roam camera director controls.
- **CREATION HUB:** Map creation wizard, live in-game Tag Editor, custom tag cache manager, and the **4-Zone Forerunner Firing Range**.
- **DEDICATED SERVER:** In-game Dedicated / Listen Server Director, map rotation builder, one-click CLI generator, and live Web Admin Panel.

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

### 4. Creation Hub, In-Game Tag Editor & 4-Zone Forerunner Firing Range

The **Creation Hub** streamlines map authoring, weapon/character tuning, and live combat testing without leaving the game:
- **Create / Edit a Map & Cross-Format Tag Injection (`MCC ↔ CE ↔ Xbox`):** Choose your new map's name, pick any base map to build from, and inject weapons, vehicles, and AI actors bidirectionally between **Halo 1 MCC**, **Halo Custom Edition**, and **Xbox** maps via portable `FABB` v2 tag bundles—complete with 3D model/texture previews, live tag injection toggles (`game.randomizer_tag_profile`), and native-scale MCC HUD preservation.
- **Live In-Game Tag Editor:** Tune weapon and actor tag parameters in real time—including fire rate, rounds per second, damage min/max, spread cones, recoil, projectile velocity, magazine capacity, reserve ammo, and AI shield/body vitality—and commit edits back to your tag cache or target map.
- **4-Zone Forerunner Firing Range:** A purpose-built Forerunner testing facility featuring distant `a30`-style Forerunner beam emitter structures and **5 interactive `c_uplink` computer terminals** (walk up to any terminal and press **`E`** to open its Halo CE configuration menu):
  1. **35m Gun Range Corridor (`35m × 2m`):** Features a central weapon spawn table flanked by the **Weapon Dispenser** terminal on the left and the **Target Settings** terminal on the right. Configure target type, shields/health, and range (`5m–30m`) while tracking live HUD ballistics telemetry: **DPS**, **TTK (Time-to-Kill)**, **Spread Circle Diameter (m)**, and **Accuracy %**.
  2. **Vehicle & Flight Test Arena (`40m × 25m × 50m` Open-Roof Skybox):** Includes a **Vehicle Spawner** terminal & spawn pad alongside a **Track AI Settings** terminal to spawn AI targets inside the track. Exiting the arena automatically cleans up active track AI and optionally despawns unattended vehicles.
  3. **Animation & Model Inspection Zone:** Equipped with an **Animation Inspector** terminal and live mirror view to inspect 1st/3rd-person weapon and biped animation states.
  4. **Enclosed AI Fight Room:** Features a **Fight Room AI** terminal outside the doorway to spawn active combat AI bipeds that move, strafe, and shoot back inside the arena (and automatically despawn when the player exits the room).

---

### 5. Theater Mode & Saved Films (`.ocreplay`)
Relive and analyze your best Campaign, Firefight, and Multiplayer matches:
- **Automatic Film Recording:** Matches are automatically recorded to lightweight `.ocreplay` film files in `replays/`.
- **Halo CE Theater Browser:** Browse recent games, save favorite films permanently, rename clips, or delete old recordings.
- **In-Engine Director Controls:** Watch films back in the live engine with **FOLLOW CAM**, **FIRST PERSON**, **FREE DIRECTOR**, and **CINEMATIC** camera modes, tripod zoom, pause, slow-motion (`0.25x` / `0.5x`), fast-forward (`2x` / `4x`), D-pad timeline keyframe scrubbing, and dynamic keyboard/controller button hints.

---

### 6. Dedicated Server Director & Web Admin Dashboard
Host and manage servers directly from the game UI or headlessly via CLI:
- **In-Game Server Setup Screen:** Scrollable setup screen for Server Name, UDP Port, Max Players, Public/Private listing, Password, Map & Gametype Rotation Presets, AI Bot fill count/difficulty, Firefight scaling, and Web Admin Port.
- **Instant Listen Server or Headless CLI:** Start hosting immediately in-game, or click **Copy CLI Command** to copy the exact `--server` command line for a headless Windows/Linux dedicated server.
- **Embedded Web Admin Panel (`http://127.0.0.1:8080`):** Includes a built-in dark-themed Web Admin Dashboard accessible from any browser for live player/scoreboard monitoring, advancing the map rotation, kicking/banning players, and executing RCON console commands.

---

### 7. AI Bots & Dynamic Scoring Multipliers
- **Configurable AI Bots:** Add `0–15` AI Bots across 6 skill tiers (**Recruit**, **Easy**, **Normal**, **Heroic**, **Veteran**, **Legendary**, or **Distributed** bell-curve skill variation) to Multiplayer matches, Campaign Co-Op, and Firefight sessions, with automatic player-slot replacement (`bots.replace_on_join`).
- **Dynamic Score Multipliers:** Campaign and Firefight scoring dynamically scales your point multiplier based on base difficulty, active skulls, enemy bot density, and allied bot assistance.

---

### 8. MCC Workshop & CEA Map Support (`mcc_maps/`)
- **Steam Workshop & Local MCC Packages:** Automatically discovers subscribed Halo 1 MCC Steam Workshop items on desktop or loads local MCC packages placed in `mcc_maps/` (with campaign mission ordering, collection grouping, and preview thumbnails). Steam Discovery and Campaign Missions are enabled by default under **Settings > Network Setup > Map Sharing > MCC Packages**, and OpenCE reuses installed MCC base resources directly when needed (if your Steam library is not auto-detected, set `[paths] steam = 'C:\Steam'` in `config.toml`).
- **Automatic MCC Map Sharing:** Host-shared MCC packages and Custom Edition maps download automatically in-game when joining servers with Map Sharing enabled (`network.map_share`). See [docs/mcc_maps.md](docs/mcc_maps.md) for package layout and shared resource details.

---

### 9. Service Record, Career Ranks & Spartan Customization
- **Halo 3 / MCC-Style Progression:** Earn persistent Career XP and climb through military ranks and **1–50 Competitive Skill Ranks**, rendered live on the top-right Main Menu nameplate and in-game scoreboard.
- **Service Record & Medal Chest:** View lifetime Kills, Deaths, K/D Ratio, Campaign & Firefight high scores, and a visual **Medal Chest** tracking every earned spree and multikill medal.
- **2-Layer Emblem & Armor Customization:** Customize your Spartan's armor color (18 colors) and build a personalized 2-layer emblem from 50 foreground icons, 32 background shapes, primary/secondary/tertiary colors, and foreground layer toggle.

---

### 10. Engine & Memory Upgrades (512 MB Map Limit)
To support massive Custom Edition and MCC overhaul maps and heavy runtime tag injection without running into Xbox memory ceiling crashes:
- **1 GB Contiguous Memory Window:** Raised the virtual Xbox contiguous memory reservation from 64 MB to **1 GB** (`0x40000000` bytes).
- **512 MB Map & Tag Cache Limit:** Increased `HALO_PORT_TAG_CACHE_SIZE` and the Custom Edition tag cache buffer to **512 MB** (`0x20000000` bytes), with automatic structure BSP rebasing on `.map` export.
- **256 MB D3D Texture Heap:** Expanded the texture cache to smoothly stream high-resolution bitmaps and custom shaders across complex maps.

---

### 11. Online Co-Op, Gameplay & Engine Enhancements (OpenCE `build-435`)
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

### Option A: Full Standalone Release (Recommended)
Use `OpenCE-Faber-Windows-Full.zip` from [Releases](https://github.com/SutlabSol/OpenCE-Faber/releases/latest) if you want a complete, ready-to-run installation:
1. Download **`OpenCE-Faber-Windows-Full.zip`** from the [Releases](https://github.com/SutlabSol/OpenCE-Faber/releases/latest) page and extract it to a new folder (e.g. `C:\Games\OpenCE-Faber\`).
2. Copy your `maps/` folder (or Halo Xbox `.iso` / `.xiso`) and optional `custom_maps/` / `mcc_maps/` folders into that directory.
3. Launch **`OpenCE - Faber.exe`** (or `halo.exe`).

```text
OpenCE-Faber/
├── OpenCE - Faber.exe      # Primary OpenCE : Faber executable
├── halo.exe                # Standard executable name (identical build, for launcher/URI compatibility)
├── SDL3.dll                # SDL3 runtime library
├── brokers.txt             # P2P lobby broker list
├── masters.txt             # Custom Edition master server list
├── Faber_data/             # Faber UI assets, marker tags, custom_tags/, and local cached_tags/
├── maps/                   # (User-provided) Halo Xbox / PC campaign & multiplayer .map files
├── custom_maps/            # (User-provided) Halo Custom Edition .map files & resource maps
└── mcc_maps/               # (Optional) Local Halo 1 MCC packages
```

---

### Option B: Drop-In Overlay for an Existing OpenCE Folder
Use `OpenCE-Faber-DropIn.zip` if you already have an existing OpenCE installation setup with your maps, saves, and `config.toml`:
1. Download **`OpenCE-Faber-DropIn.zip`** from the [Releases](https://github.com/SutlabSol/OpenCE-Faber/releases/latest) page.
2. Extract **`OpenCE - Faber.exe`** and the **`Faber_data/`** folder directly into your existing OpenCE folder alongside `halo.exe` and `SDL3.dll`.
3. Launch **`OpenCE - Faber.exe`**. It will automatically use your existing `maps/`, `custom_maps/`, `saves/`, and `config.toml`.

---

## Building from Source

### Prerequisites (Windows)
- **Python 3.9+**
- **Ninja** (`ninja`)
- **LLVM / Clang** (`clang`, `lld-link`, `llvm-rc`, `llvm-objcopy`) targeting `i686-pc-windows-msvc`
- **Visual Studio Build Tools / Windows SDK** (32-bit x86 MSVC CRT & Windows SDK headers/libs)

*(SDL3 is downloaded and verified automatically by `configure.py` into `build/windows/third_party/`.)*

### Compile
```powershell
python configure.py --release --portable
ninja windows
```
*(Run `python configure.py` without `--release --portable` for debug/dev builds.)*

This builds:
- `build/windows/halo.exe`
- `build/windows/OpenCE - Faber.exe`
- `build/windows/SDL3.dll`
- `build/windows/brokers.txt` & `build/windows/masters.txt`
- `build/windows/Faber_data/`

### Other platforms
The Linux, Android and web builds (`ninja linux`, `ninja android`, `ninja web`; see [AGENTS.md](AGENTS.md) and the READMEs under `port/`) compile everything in `port/linux/game/`, including Firefight, Theater, the firing range, the tag editor and the server director, but **not Forge** (`port/forge/`), which is Windows-only for now. See [port/forge/assets/README.md](port/forge/assets/README.md).

---

## Credits & License
- **OpenCE : Faber** is developed by **SutlabSol**, expanding upon the [OpenCE](https://github.com/OpenCommunityEdition/OpenCE) project.
- Built on the decompilation of Halo: Combat Evolved (`01.01.14.2342`) and the OpenCE cross-platform runtime layer.
- Community custom map tags extracted by the local tag cache builder are automatically attributed to their original map creators in `Faber_data/credits.md`.
- Licensed under the [GNU Affero General Public License v3.0 or later (`AGPL-3.0-or-later`)](LICENSE). Each vendored library's licence, version and upstream are listed in its README under [`port/third_party/`](port/third_party).
