# Changelog

## FaberCE v3.27.2
- Removed the top-right `faber_logo` watermark from the main menu (`menu_functions.c`).
- Removed the bottom-left `F6: FABERONLINE` / `F9: FABERONLINE` on-screen prompt (`menu_switch.c`) while keeping keyboard return hotkeys active.
- Removed the bottom-left `CHAT` button and live fading feed overlay (and its click hit-test) from the main menu (`faber_social.c`).

## FaberCE v3.27.1
- Maintenance release.

## FaberCE v3.27.0
- Maintenance release.

## FaberCE v3.26.0
- Added `--theater-play` auto-boot replay playback in main menu init for direct launching from `FaberTheater`.
- Synchronized version metadata across credits, telemetry, README, and Theater integration tests.

## FaberCE v3.25.3
- Maintenance release.

## FaberCE v3.25.2
- Maintenance release.

## FaberCE v3.25.1
- Maintenance release.

## FaberCE v3.25.0
- Maintenance release.

## FaberCE v3.24.7
- Maintenance release.

## FaberCE v3.24.6
- Synced bundled `FaberOnlineLite.dll` to `v5.20.2` (frozen ABI `1U`, `694,272` bytes, SHA-256 `7fcaa7f59885aa3991940c9f9641342b23c8d9113030191bc3fd4c7929d3407a`) and updated pinned DLL tests.

## FaberCE v3.24.5
- Synced bundled `FaberOnlineLite.dll` to `v5.20.1` (frozen ABI `1U`, `694,272` bytes, SHA-256 `90f17b05b08e8c3a8e09609493ab25355abb8937cb074f566b16d40739c34173`), updated pinned DLL regression tests, and synchronized `ASSET_PROVENANCE.json` to `3.24.5`.

## FaberCE v3.24.4
- Hardened Windows `shell32.dll` lookup in `forge_runtime_tags.c` to use `LoadLibraryExA(..., LOAD_LIBRARY_SEARCH_SYSTEM32)`.

## FaberCE v3.24.3
- Added `tools/faberce_bump.py` SemVer check/bump automation and refactored 13 version regression tests to read `FORGE_VERSION_STRING` dynamically.
- Synced bundled `FaberOnlineLite.dll` to `v5.19.1` (`92bb16660b443683e7843392ea44df2b1a9a15723eb625b1f3c3f09831147407`), updated `README.md`, and added `docs/LINUX_STEAM_DECK.md`.

## FaberCE v3.24.2
- Synced bundled `FaberOnlineLite.dll` to `v5.19.0` (frozen ABI `1U`, `694,272` bytes, SHA-256 `bdaba13d8c6054ffd5a4c95f63178f5385993a1b66d8b991962f736c4207adb4`) and updated pinned SHA-256 tests.
- Fixed `CREDITS.MD` license/link label for `FaberOnline Lite SDK` (`FaberOnlineLite.dll`) from stale `Proprietary / SDK Interface` (`SutlabSol/FaberOnline`) to `AGPL-3.0-or-later` (`SutlabSol/FaberSuite`).

## FaberCE v3.24.1
- **Bug Sweep & Polish:**
  - Fixed Service Record redirect use-after-free crash by deferring `ui_widget_port_go_back()` out of `service_record_update()` (which runs inside `ui_widget_render()`) into the safe frame update loop `pc_menu_join_update()` (`port/linux/game/menu_functions.c`).
  - Synced bundled `FaberOnlineLite.dll` to `v5.17.1` (frozen ABI `1U`, `694,272` bytes, SHA-256 `e3c5dc3d9fea4ca91c5df4664f989acb48422cc65baf90d3a0bdb3f7c7481411`) and updated the 5 pinned DLL sync regression tests.

## FaberCE v3.24.0
- **FaberOnline Guide Sub-Blade Service Record Redirect (Option A):** Added `platform_overlay_signal_service_record()` (`Local\FaberOnline_OverlayServiceRecord_<pid>` with OverlayGuide fallback) and `faber_guide_open_service_record()` so clicking SERVICE RECORD when connected to FaberOnline smoothly opens the curved 360 Guide Sub-Blade directly to FaberCE's Service Record, with seamless offline local fallback when disconnected or standalone (`menu_functions.c`, `faber_guide.{h,c}`, `sdl_platform.c`, `platform.h`).
- **Menu Nameplate Anti-Overlap:** Suppressed the corner menu nameplate on dense screens (`header_join_game`, `join_game_items_list`, `lobby_list`, `bots_options_menu`, `gametype_select_list_2`) so it never overlaps menu headers or player rosters (`menu_functions.c`).

## FaberCE v3.23.0
- **Theme-Linked Custom `ui.map` Auto-Bundling & Sharing:**
  - Upgraded `[F7]` **`LINK MAP`** (`ui_live_editor.c`, `ui_theme.c`, `ui_maps.{h,c}`) to automatically copy the active custom Xbox/CE UI `.map` into `Faber_data/themes/<theme>/maps/<name>.map` and write `ui_map = "maps/<name>.map"` to `theme.toml` (never copying or bundling stock `maps/ui.map`).
  - Fixed `ui_theme_resolve_ui_map_file()` and `ui_maps_selected_level_name()` so linked specs like `custom_maps/<name>`, `maps/<name>.map`, or bare `<name>` resolve and stage bundled `.map` files cleanly whenever a theme is activated.
  - Added **Linked Custom UI Map (`ui_map` / `ui_style`)** controls in UI Theme Studio (`GET /api/ui-maps`, `POST /api/theme/<id>/bundle-ui-map`), preserved `ui_map`/`ui_style` across manifest saves, auto-bundled linked custom `.map` files on **Export ZIP**, and raised ZIP import limits to 128 MB compressed / 256 MB uncompressed (reporting `bundled_ui_maps`).

## FaberCE v3.22.2

- **In-Game Safety Parity & Profile Masking:** Added standalone chat slash commands (`/mute <name> [voice|chat|both]`, `/unmute <name>`, `/block <name>`, `/report <name> [notes]`) routed via signed requests to `/api/messages` and `/api/reports`, and passed `viewer_id` on remote profile inspections so blocked viewers receive deterministic placeholder masking (`Spartan #XXXX`).

## FaberCE v3.22.1
- Upgraded Sangheili Elite 3D body bone retargeting to use rest-pose delta matrices (`s_elite_rel_mat`, `matrix4x3_inverse`, `matrix4x3_transform_point`) keyed per active cyborg model (`s_bone_map_cyborg_model`), keeping folded first-person bones collapsed while replacing the old `+0.045f` mandible offset hack (`faber_armor.c`).
- Added first-person Sangheili Elite arms support (`faber_armor_get_custom_fp_hands_model`, `faber_armor_apply_unit_colors`, `faber_armor_fp_hands_override`) with native `characters\elite\fp\fp` loading and fallback retargeted Elite arms (`R_x90` / `R_x180` / `R_id`, `0.77f` scale, `"arms"` region isolation, `lod_pixels = 1000.0f`), preserving `viewmodel_shield_apply()` and FP hands skin flags (`first_person_weapons.c`).
- Synced bundled `FaberOnlineLite.dll` to `v5.7.3` (frozen ABI `1U`, `693,760` bytes, SHA-256 `fb8a0271b3e44bddffd34a376094ae0062b5824d93610a7d22e52ef67764d212`).

## FaberCE v3.22.0
- Restricted Live UI Edit Mode (`[F7]`) and UI theme hot-reload (`[F8]`) strictly to Main Menu screens, eliminating the `[F8]` collision with Forge's Firefight Builder and draining `[F7]`/`[F8]` inputs in-game so they never queue up.
- Fixed the use-after-free crash on theme reload (`text_hires_reload_theme()` now zeroes tag font slots and validates `font < font_count`, and `rasterizer_text_invalidate_hires_fonts()` clears cached font handles), invalidated deleted GL texture handles in `hud_hires_reload_theme()`, and ensured `main_menu_load()` unloads the active map before running a deferred menu XML reload (fixing invisible menus after exiting Forge).
- Removed Single Player campaign levels from appearing in Forge (`FORGE → SINGLE PLAYER` and `MULTIPLAYER`) in both Classic and Modern UI layouts so Solo Forge defaults directly to Multiplayer/Custom/MCC/YELO MP maps and launches offline solo without hosting.
- Added theme-linked custom UI maps (`ui_map` and optional `ui_style` in `theme.toml`, supporting `inherits`, bare stem lookup, and self-contained `.map` files bundled inside the theme folder) plus a one-click `LINK MAP` button in the `[F7]` main-menu toolbar.
- Updated Forge Monitor optical visor HUD overlays (`monitor_hud_blue.png` and `monitor_hud_yellow.png` plus the C89 procedural fallback) to OpenForge v1.38.2's **Option B — Soft Visor Veil** design (`R_INNER=0.600`, `R_OUTER=0.650`, `ALPHA_SCALE=0.72`, `peak_alpha=173`, `edge_alpha=21`, smooth veil extending to all four screen edges/corners with a clear interior).
- Defaulted unconfigured Firefight Builder `starting_lives` to `7` when opened.

## FaberCE v3.21.10
- Fixed Elite corpses reverting on the death camera by falling back to `owner_player_index`, local `dead_unit_index`, and remote `player_data` `dead_unit_index` iteration (`faber_armor.c`).
- Enabled first-person Elite legs by allowing `faber_armor_render_override()` on the legs pass while keeping `!legs` guards on visor tint, widgets, and child objects (`render_objects.c`), and guarded mandible offset against folded FP bones (`dst_mats[i].scale > 0.05f`, `faber_armor.c`).
- Synced bundled `FaberOnlineLite.dll` to `v5.7.2` (frozen ABI `1U`, `693,760` bytes, SHA-256 `811e6cfd769c29698a4a519a590e13fa57cac3151f5b39e04f1e2f6424603e4a`).

## FaberCE v3.21.9
- Fixed freezing and stuttering in both Classic and Modern server browsers as servers load:
  - Replaced the single-entry custom-map `FLG1` lookup cache with a 256-entry hash cache (`custom_edition_cache.c`) so browsing multiple Custom Edition servers no longer rescans `custom_maps/` on every row and frame.
  - Added a dedicated browser snapshot lock (`p2p_lobby.c`, `p2p_signal.c`, `master_list.c`) so the UI never blocks on `p2p_lock` while the background thread runs crypto checks, Discord IPC (`p2p_discord.c`), or LAN address lookups (`p2p.c`), and batched master server list updates into a single publish per master.
  - Replaced stock Xbox map lookups with a static zero-disk-I/O list (`ui_widget_port_xbox_multiplayer_maps`), removed the per-server disk probe in `browser_resolve_spv3_map()`, and switched ellipsis truncation in `menu_map_vote.c` to binary search.
  - Gated redundant per-frame layout, row, details, thumbnail, and sort-arrow work behind dirty checks in both Classic and Modern server browsers (`menu_functions.c`, `menu_lobby.h`, `menu_lobby.c`).

## FaberCE v3.21.8
- Fixed Sangheili Elite biped extraction from compressed Xbox v5 donor maps (`faber_armor_ensure_xbox_elites_extracted()` now passes every existing fallback candidate through `forge_get_readable_donor_map_path()`, checks `HALO_FORGE_SHARED_ROOT/xbox_cache/`, trusts `extracted_v1.flag` only when a `bipd_elite_*.ocetags` file actually exists, and mirrors extracted Elite `.ocetags` to `HALO_FORGE_SHARED_ROOT/cosmetics/elites/`).
- Added `Faber_data/cosmetics/elites` and `HALO_FORGE_SHARED_ROOT/{cosmetics/elites,custom_tags,cached_tags}` direct lookups to `load_native_ocetags_package_runtime()` in `forge_runtime_tags.c`.
- Added `firefight_stats_sync_cosmetics_now()` and wired startup/map-load cosmetics sync before `menu_chief_draw()` and inside `faber_armor_on_map_load()`, plus cleared `s_elite_resolve_attempted[0..1]` on Elite species switches when a model isn't cached yet.

## FaberCE v3.21.7
- Fixed the animated 3D Spartan & Sangheili Elite character preview staying stuck on `LOADING 3D MODEL...` on Custom Edition and SPV3 UI maps: `source/cache/cache_files.c` now calls `menu_chief_tags_loaded()` on both Custom Edition and SPV3 main-menu load paths, and `port/linux/game/menu_chief.c` guards appended donor tag handles against 16-bit salt wraparound (`0x0000` / `0xFFFF`).

## FaberCE v3.21.6
- Fixed `Alt+F1` opening the main-menu Quit confirmation dialog behind the FaberOnline overlay: `Alt+F1` (and standalone `Shift+Tab`) are now swallowed completely before `input_state.keys`, `keys_pressed`, and `queue_keystroke()`, and `xinput_sdl.c` guards `F1`/`Tab` against `Alt`/`Shift` (`sdl_platform.c`, `platform.h`, `xinput_sdl.c`, `faber_guide.c`).
- Fixed `SDL_EVENT_WINDOW_FOCUS_LOST` failing to clear `keys_pressed[]` and `mouse_buttons_down`, moved key-rebinding capture ahead of `F7`/`F8`/`F9` hotkeys, and blocked `F6`/`F9` hub return while typing at the main menu (`sdl_platform.c`, `launchpad_mode.c`).
- Fixed built-in main-menu `CHAT` and `[F7]` Live UI Editor map-card typing lockouts, wired `F8`/`F9`/`Esc` in `platform_halo_key_is_down()` for invite toasts and startup-join cancel, and guarded `[F8]` theme reload while an invite toast is active (`xinput_sdl.c`, `ui_live_editor.{h,c}`, `faber_social.c`, `menu_functions.c`).
- Fixed Modern LAN/Direct Link row selection, details/preview pane, and row-click joining via `browser_chosen_row(boolean modern)`; cached `p2p_lobby_hidden_games()` in `browser_details()`, cleared `forge_set_ocem_lobby_client(0)` on Modern join failure, and stopped Classic browser `dots_phase` redraw churn when idle (`menu_functions.c`).
- Fixed `faber_social.c` leaking hosted `map_name`/`gametype` and player counts when Offline/Away/presence-hidden, shifted bottom-left `CHAT`/feed and bottom-right status toast clear of the unified `236x34` corner nameplate, and updated retired `[F10]`/Roster clan prompts (`faber_social.c`).
- Fixed non-Forge loading of Forge maps with `FF_SPAWN` wiping stock teleporters/CTF/KOTH/Oddball/Race flags, preserved baked `FORGE_NETGAME_FLAG_FIREFIGHT_SPAWN (15)` in `tag_schema_scenario.c`, cleared stale `s_orig_sp_*`/`s_orig_nf_*` and map statics across menu round-trips (`forge_3d_reset_map_statics()`), zeroed skipped forced slots, preserved stock spawn metadata on undo, masked `pad_inst & 0x7Fu` for `bsp_index`, read `type1..type3` in `forge_extract_map_blueprint()`, and fixed `Esc` leaking and frame-0 input on the `Home` Dev Commands modal (`forge_engine.h`, `forge_3d_mode.c`, `forge_hooks.c`, `forge_cache_builder.c`, `tag_schema_scenario.c`).
- Fixed Firefight REQ menu double-scaled mouse coordinates above 480p, fixed Skulls restart/revert/BSP carrier despawn/loaded-save claim edge cases, preserved dropship squad subtypes with bounds checks and cleared inbound dropships on Bonus Round expiry, smoothed client `downed_ticks` sync, and reset `recast_halo.c` timers on backward checkpoint clock reverts (`firefight_hud.c`, `skulls.c`, `firefight_spawner.c`, `firefight_network.c`, `recast_halo.c`).

## FaberCE v3.21.5
- Removed the legacy right-edge vertical `S O C I A L` tab and built-in slide-out roster drawer (`faber_social.c`, `ui_live_editor.c`), since the FaberOnline `[Alt+F1]` overlay now handles social features. The `[Alt+F1]` overlay pipeline (both standalone `FaberOnlineLite.dll` v5.4.0 and Hub-hosted `HALO_FABERONLINE_HOST_OVERLAY=1`), bottom-left main-menu `CHAT` button/feed, `[F9]/[F8]` invite toasts, presence heartbeats, lobby metadata sync, and `Edit Profile Settings > SOCIAL` remain completely intact.

## FaberCE v3.21.4
- Synced bundled `FaberOnlineLite.dll` to `v5.4.0` (frozen ABI `1U`, `690,688` bytes, SHA-256 `032b289b0e50d40f9092d8cb401b9292845e0e8e0def1b795d58d014ab5d20e2`; no SDK loader changes). Automatically yields `[Alt+F1]` to `FaberOnline.exe`'s Guide Blade when `HALO_FABERONLINE_HOST_OVERLAY=1` is set while remaining loaded for cosmetics, armor sync, and stats.
- Unified the standalone main-menu corner nameplate (`menu_functions.c`) to the canonical single-line `236x34` MCC banner shared with OpenForge and FaberOnline: full-bleed nameplate art, dark readability scrim, crisp `1px` accent/theme outer trim, `24x24` emblem at `(x0+6, y0+5)`, `20x20` MCC rank shield at `(x0+34, y0+7)`, vertically centered single-line bold white `"[CLAN] Gamertag"` (or `"Gamertag"`), and top-right `FABER` watermark snapped cleanly to `card_y1 + 4`.
- Upgraded `faber_social.c` heartbeat and invite payloads: widened `jaddr` to `240` chars (`e_jaddr` to `320` chars) so long P2P invite URLs never truncate, included `map_name` and `gametype` JSON fields while hosting, and tracked `s_prev_hosting` to immediately reset `s_last_hb_ms = 0` when lobbies open or close.

## FaberCE v3.21.3
- Fixed players spawning at random locations across the map in standard CTF matches: Forge no longer rewrites scenario player spawns or netgame flags outside Forge mode, and Forge preserves original stock spawn teams and gametype slots verbatim when importing or saving maps (`forge_engine.h`, `forge_3d_mode.c`).
- Fixed severe lag and freezing in the Classic and Modern server browsers as the server list fills up: throttled browser list polling behind a lock-free lobby revision counter, eliminated redundant per-frame `p2p_lock` acquisitions and row text rewrites, stopped uncached disk scans during custom-map name lookups, pre-warmed the DTLS certificate and read `brokers.txt` outside `p2p_lock`, tore down orphaned host servers when opening the browser, and always stopped browsing on screen close (`p2p.h`, `p2p.c`, `p2p_lobby.c`, `p2p_signal.c`, `menu_functions.c`, `custom_edition_maps.c`, `ui_widget_event_handler_functions.c`).

## FaberCE v3.21.2
- Fixed Firefight REQ Terminal and AI Director tactical camera input softlocks caused by circular `network_chat_typing()` gating and suppressed gameplay keystrokes, added dedicated raw keyboard/gamepad polling with gameplay suppression while open, per-player gamepad edge state, non-Windows `[Esc]` guard, and PGCR/cinematic/death/map-unload cleanup (`network_chat.{h,c}`, `sdl_platform.c`, `xinput_sdl.c`, `firefight_hud.c`, `forge_hooks.c`).
- Fixed `F6`/`F9` external launchpad return exiting mid-match or colliding with Forge's `F6` no-HUD toggle (`launchpad_mode.c`).
- Fixed AI Director Team 1 permanent spawn softlock, split-screen camera override scoping, input/facing inhibition, postgame cleanup, Versus/Director Team 1 kill/betrayal scoring, `game_engine_get_team_score()`, Team 1 scoreboard/PGCR colors, and win stats (`firefight.c`, `source/game/game_engine.c`, `source/camera/director.c`, `firefight_stats.c`).
- Fixed Downed/Revive combat lockout (weapon/melee/grenade/jump/vehicle ejection/shield regen), negative `body_vitality` corruption, bottomless-pit survival, disconnect leaks, client bleedout timer decrement, and same-team navpoint gating (`firefight.c`, `firefight_hud.c`, `strings.xml`).
- Fixed untrusted `!FFDIR` `NaN`/`Inf` coordinate bypass and removed the raw unterminated `!FF` chat intercept (`forge_hooks.c`, `firefight_network.c`, `firefight.c`), initialized `esc_ladder_weap_tags`/`hvt_unit_index` to `NONE` with weapon tag-group validation, fixed 128-player assist mask shift UB, shrunk `FFV3` player sync bloat, fixed client straggler/ordnance navpoints & late-join banner, silenced failed-command alert spam, and preserved explicit `starting_lives == 0` (LMS).
- Fixed Firefight generator damage `short` overflow, post-victory defeat overwrite, Team 1 `player_close` block, and stale scenery index cleanup; fixed `firefight_stats.c` C89 declaration order, 0-kill death double-counting, and victory `waves_cleared` count; fixed `_firefight_shields_none` regeneration.
- Fixed Firefight spawner occupied/player vehicle deletion & straggler teleporting, passenger driver hijacking, raw-dir cliff step in `direct_actor_toward_unit`, Pelican dropship/friendly-slot lifecycle, and reverse/strafe cliff checks (`firefight_spawner.c`).
- Fixed Recast navcache bounds/integer-overflow validation, OOM NULL deref, `recast_nav_rebake_bounds_halo`, infantry-only dropdown dirty-tile rebaking, cached teleporter links, teleporter `body_position` sync & identifier-checked timers, Forge dirty-box overflow, openable-machine/offmesh cache hashing, partial path residuals, evasion `max_ledge_drop`, and `forge_server_mark_dirty()` wiring (`recast_nav.cpp`, `recast_halo.{h,c}`, `source/ai/actor_moving.c`, `forge_runtime_tags.c`).
- Fixed MendicantCE `mendicant_order` / `actor_count` bounds checks and guarded hostile Firefight UNSC Marines across convoy, vehicle autopilot, squads, grenades, spacing, and lanes (`mendicant_*.c`).
- Fixed split-screen Firefight HUD/navpoint/armor-FX/REQ-pointer coordinates and 4:3 banner overlaps, restored `[F7]` Live UI Editor status toasts and guarded unsaved edits from Modern-layout auto-close, added Firefight rules to Modern Lobby, fixed Modern Gametype Editor description indices, aligned `resolution_scaling_spinner` options, fixed `menu_map_selection_tab` Yelo edge bounds, and fixed `win32_threading.c` mutex/`nvapi.dll` leaks and stale non-NVIDIA receipt recovery.
- Updated drifted test expectations for Headhunter/Team Headhunter (`test_deploy_gametypes.py`) and Windows CRLF stdout (`test_text_filter.py`).

## FaberCE v3.21.1
- Synced fallback 32×32 rank badge icons (`mcc_rank_icons_data.h`) with the updated 30 MCC Career Rank and 42 Halo 3 Skill Rank badges live on `halostats.cc`.
- Updated bundled `FaberOnlineLite.dll` to `v5.3.2` (frozen ABI `1U`, `681,984` bytes, SHA-256 `aa963e33384a5a5f05efc4e83ff2d0f8499156b5264e92ff06b096fd2c5881c3`; no loader or game hook changes).
- Added `display.nvidia_threading` (`HALO_NVIDIA_THREADING`, default `"on"`) adapted for `FaberCE.exe` to request NVIDIA OpenGL threaded optimisation during startup via a temporary self-cleaning profile on Windows and `__GL_THREADED_OPTIMIZATIONS=1` on Linux (`driver_threading.{h,c}`, `win32_threading.c`, `port_config.c`, `sdl_platform.c`).

## FaberCE v3.21.0
- Fixed Firefight preset options (`Gruntpocalypse`, `Low-G Chaos`, `FF Escalation`) so progression skulls stay off as configured, and added Loadout Preset & Downed/Revive selectors in Firefight Options.
- Fixed Firefight `30s` prep countdown, wave-limit spinner order, map-config difficulty sync, and lobby rules summary so configured rules match what plays.
- Fixed Versus and AI Director teams: Team 1 players keep their team color and win on Defender defeat, don't trigger Last Man Standing or generator lockdown, and respect per-team lives on late join.
- Upgraded Firefight network sync (`FFV3`) with audio cues, generator positions and under-attack state, ordnance, HVT & straggler navpoints, Escalation weapon ladder, deaths/sprees/boss kills, and downed/revive progress.
- Added optional co-op Downed/Revive (`20s` bleedout, hold `E` for `3s` near a downed teammate to revive at 65% HP for `+100` score), unified assists/sprees/scoreboard totals, and real multiplayer audio cues.
- Added mouse and gamepad support for the REQ terminal, removed the `[F3]` REQ conflict, added AI Director `[C]` overhead tactical camera with ground drop reticle, fixed HUD gold color & ASCII dashes, shifted right-edge badges clear of medal toasts, and added a `+N` skull overflow badge.
- Fixed ODST Pelican dropship to deploy allied units aimed at enemies (never swept as driverless), honored boss vehicle choices, fixed AI ground/ceiling raycasts on Forge geometry, routed enemy ground vehicles via Recast with cliff/LOS checks, and extended MendicantCE to handle hostile UNSC waves and Recast-backed `encounter_index == NONE` actors cleanly.
- Fixed competitive integrity so variant-enabled infinite ammo/bottomless clip don't taint Firefight stats, fixed local-only career/challenge tracking and score deduplication, gated `flood_waves` event progress on Flood waves, and populated `best_medals`.

## FaberCE v3.20.4

### Disable Live UI Edit Mode (`[F7]`) on Modern (OpenCE) UI Layout
- Disabled Live UI Edit Mode (`[F7]` and **LIVE UI EDIT MODE [F7]**) while the Modern (OpenCE) UI layout is active — either globally (`display.ui_layout = "modern"`) or on a per-menu Modern screen — with clear on-screen feedback (`ui_live_editor.{h,c}`, `menu_functions.c`).
- Leaving the Classic (FaberCE) layout as the editable UI mode for now while keeping all Modern layout and editor code intact for future reactivation.

## FaberCE v3.20.3

### OpenCE `build-633` (`7cacd0850`) Hotfix Sync
- **MCC Settings ownership (`PR #926`):** Closing another map's pause menu no longer blocks opening Settings on an MCC map, and saving Gamepads inside MCC Settings keeps pause ownership tied to its controller (`mcc_ui.{h,c}`, `menu_functions.c`).
- **Large MCC AI encounter capacity (`PR #929`):** Supports MCC maps exceeding 1,024 squads or 256 platoons via MCC-owned `extended_encounter_limits` inside the CPU arena tail while leaving native limits unchanged (`mcc_cache.c`, `mcc_checkpoint.{h,c}`, `mcc_script_threads.{h,inl}`, `source/ai/encounters.{h,c}`).
- **MCC BSP tangent frame reconstruction (`PR #930`):** Reconstructs invalid tangent frames on MCC BSP materials instead of rejecting valid maps during conversion (`mcc_geometry.c`, `mcc_geometry_check.c`).
- **MCC damage flag 15 (`PR #932`):** Honors "does not hurt players" in MCC campaign and co-op area damage and hit reports (`mcc_damage.{h,c}`, `source/objects/damage.c`, `network_damage.c`; fixes Cursed Halo Again kick jumps).
- **AMD GPU Modern Soft shadow fallback (`PR #934`):** Temporarily hides Modern Soft and falls back to Modern Hard on AMD/Radeon OpenGL renderers without overwriting saved `"soft"` preferences (`modern_shadows.{h,c}`, `d3d8_gl.c`, `menu_functions.c`, `menu_tags.c`, `port_config.c`).
- **Android `musl` mirror cache & `--android` flag (`PR #936`):** Verifies and caches Android `musl` across 4 HTTPS mirrors with pinned SHA-256 and skips Android setup in non-Android CI builds (`configure.py`, `tools/ci_build.py`, `tools/android_build.py`).

## FaberCE v3.20.2

### OpenCE 1.1.0 / FaberSuite v5.3.0 Netcode v46 Sync & `FaberOnlineLite.dll` v5.3.0
- Split Netcode v46 advertised capabilities (`HALO_PORT_ADVERTISED_CAPABILITIES_FLAG = 0x80`, always set on hosts and trusted on both modded and non-modded advertisements) from stock OpenCE 1.1.0 capability/preview bits (`HALO_PORT_ADVERTISED_STOCK_CAPABILITIES_FLAG = 0x08` and `HALO_PORT_ADVERTISED_PREVIEW_FLAG = 0x10`, strictly gated on `!is_modded` so modded hosts keep `0x08` = Skulls and `0x10` = Skull Drops).
- Renumbered mode-isolated SPV3 Co-op distributed messages from `164..165` to `113..114` (`SPV3_NET_VERSION` remains `14U`; `NUMBER_OF_DISTRIBUTED_MESSAGES == 115`, `160..163` continue dispatching early) and updated `port/linux/network_format.txt`.
- Added compile-time `offsetof` assertions locking `starting_fragmentation_grenades` / `starting_plasma_grenades` at `0x27..0x28` and `ranked_playlist` / `ranked_max_players` at `0x6E..0x6F` (`game_engine.h`), bumped `PLAYLIST_PROFILE_OPTIONS_VERSION` from `3` to `4` with automatic v3→v4 migration (`playlist_profile.c`).
- Updated bundled `FaberOnlineLite.dll` to `v5.3.0` (frozen ABI `1U`, `681,984` bytes, SHA-256 `fb47d23c5f7598ef30bf20208f873aab8d9fa52c14fac906b48ea757d17058b8`; no loader or game hook changes).

## FaberCE v3.20.1

### FaberOnline Launchpad Hotkey Guard (`F9` / `F6`) & Standalone Overlay Cosmetics/Identity Fallback
- Guarded `F9` return-to-FaberOnline and Guide suppression in `sdl_platform.c` on both `HALO_EXTERNAL_LAUNCHPAD=1` and `HALO_FABERLIVE_OVERLAY=1` so launching with built-in overlays active (`HALO_FABERLIVE_OVERLAY` unset) keeps `F9` wired to the built-in Guide Blade while `F6` returns directly to FaberOnline.
- Updated the main-menu return prompt in `menu_switch.c` to display `F6: FABERONLINE` when built-in overlays are active and `F9: FABERONLINE` when `HALO_FABERLIVE_OVERLAY=1`.
- Allowed `HALO_FABER_COSMETICS_DIR` cache misses for nameplate PNGs and emblem atlases to fall back to `FaberOnlineLite.dll` when standalone overlays are active (`firefight_hud.c`), and adopted an existing valid `HALO_FABER_IDENTITY_FILE` instead of overwriting it (`firefight_stats.c`).
- Fixed **PER-MENU LAYOUTS...** in **Edit Profile Settings > USER INTERFACE** failing to open its subscreen (`port_settings.py` now emits `run="port settings keep" open="..."` for screen targets).

## FaberCE v3.20.0

### Live Forge Dirty-Tile NavMesh Rebaking, Smart Follow Sprint, Cliff Safety, Stuck Escape & Off-Mesh Links
- Moving, placing, rotating, scaling, or deleting a Forge piece now incrementally rebakes only the touched NavMesh tiles (2 tiles per tick) so soldiers and vehicles immediately adapt around base changes without stuttering (`recast_halo.c`, `forge_3d_mode.c`).
- Friendly squads now use combat-run animations and distance-scaled catch-up speed when following moving players out of combat (`ai.recast.smart_follow`), spreading subtly behind the leader and staying clear of walls.
- Ground steps and combat dodges are clamped against cliffs, map drops, and unrailed Forge bridge edges (`ai.recast.cliff_guard`), and stalled soldiers or vehicles automatically sidestep or reverse out after 18 ticks without horizontal progress (`recast_halo_guard_actor_step`).
- One-way ledge drop-down links (`0.35u–1.80u`) and paired Forge teleporter links (`ai.recast.offmesh_links`) let AI drop down from elevated platforms and follow players through map teleporters cleanly.

## FaberCE v3.19.0

### Actor Pathing, MendicantCE Detour Routes, Synthetic Forge Cover & Vehicle NavMesh Autopilot
- Soldiers and Covenant now navigate through custom Forge doorways, around walls, up ramps, and across elevated bridges even where no static level surface exists beneath them, streaming multi-leg Detour corridors seamlessly without hitting the stock 1,024-surface limit (`source/ai/actor_moving.c`, `recast_halo.c`).
- MendicantCE tactical drills, free movement, and follow orders query Detour directly, recognize Forge scenery and machines as crouch/stand cover, and generate synthetic Forge cover and flanking positions when an arena has no pre-placed scenario firing positions (`mendicant_move.c`, `recast_nav_sample_cover_candidates_halo`).
- Marine and Elite vehicle autopilot drivers now steer along the wider Vehicle NavMesh around Forge bases and over bridges (`mendicant_vehicles.c`).
- Turning on `ai.recast.debug_draw` now also draws active soldier/vehicle Detour routes in green and sampled Forge cover points in orange (`recast_halo_render_debug`).

## FaberCE v3.18.0

### Unified Recast & Detour Tiled NavMesh (`ai.recast.*`) & Forge Scenery Extractor
- **Vendored Recast & Detour v1.6.0 (`port/third_party/recastnavigation/`, Zlib License):** Added clean C++11 NavMesh builder and query wrapper ([recast_nav.h](port/linux/game/recast_nav.h), [recast_nav.cpp](port/linux/game/recast_nav.cpp)) with pure C ABI, zero STL/exceptions/RTTI, Halo Z-up -> Recast Y-up transforms, incremental per-tile rasterization, dirty-tile AABB rebaking, and binary disk caching under `Faber_data/navcache/`.
- **Unified Structure BSP + Forge Scenery/Machine Extractor (`recast_halo.{h,c}`):** Extracts walkable and blocking geometry uniformly from `global_structure_bsp->collision_bsp` and placed Forge scenery/machines (`_object_mask_scenery | _object_mask_machine`), honoring `plane_designator` winding, negative-determinant mirrored transforms, `_collision_surface_two_sided_bit` thin ramps/bridges, breakable surfaces, and openable door exclusions, building both an infantry (`0.28u` radius) and wider vehicle (`0.95u` radius) NavMesh on the host.
- **Settings & `[Home]` Dev Commands Integration:** Added `ai.recast.enabled`, `ai.recast.vehicle_mesh`, `ai.recast.cache`, and `ai.recast.debug_draw` settings, exposed `RECAST NAVMESH` and `NAVMESH DEBUG DRAW` under **Edit Profile Settings > GAMEPLAY > TACTICAL AI**, and added **RECAST NAVMESH OVERLAY** and **REBUILD RECAST NAVMESH** to **Dev Commands > WORLD/AI** (Cyan: static BSP, Gold: Forge scenery, Magenta: off-mesh links).
- **Bundled `FaberOnlineLite.dll` v5.2.6 Sync:** Updated bundled `FaberOnlineLite.dll` to `v5.2.6` (frozen ABI `1U`, `681,984` bytes, SHA-256 `0b5ca21bf44a40f058e7b36d47758e306e38ae05b98630d9bf8eca4aaceb628a`; no loader or game hook changes).

## FaberCE v3.17.0

### MendicantCE Tactical AI Brain (`ai.mendicant.*`) & `Gameplay > TACTICAL AI`
- **Tactical Squad & Soldier AI (`port/linux/game/mendicant/`, `mendicant_models.aibw`):** Integrated the native C MendicantCE tactical brain (off by default to preserve stock gameplay until enabled in settings). On the host in Campaign, Co-op, Firefight, and Forge/AI-enabled multiplayer games, Covenant and Marines fight as coordinated squads with neural inference (`models.aibw` + scripted drill fallback), threat-weighted targeting, squad discipline, friendly-fire grenade safety, individual soldier traits & quirks, Marine Warthog convoy following, squad spacing, and early vehicle lane clearing.
- **Settings Screens (`Edit Profile Settings -> Gameplay -> TACTICAL AI` & `SOLDIER CHARACTER`):** Added dedicated in-game toggles for enabling Mendicant AI, trained models, squad discipline, threat targeting, individual tactics, Marine fire rate, aim scaling, and per-soldier character modules.
- **Bundled `FaberOnlineLite.dll` v5.2.5 Sync:** Updated bundled `FaberOnlineLite.dll` to `v5.2.5` (frozen ABI `1U`, `681,984` bytes, SHA-256 `2a257d46042c871eec67c40e4a6e70398df5b714033b2df8bad2ce2ccefda6ba`; no loader or game hook changes).

## FaberCE v3.16.2

### OpenCE 1.1.0 Compatibility, `Home` DevTools Hotkey & Single Skull Drops
- **OpenCE 1.1.0 Advertisement & Mode Compatibility (`network_client_manager.c`, `network_server_message_handler.c`, `game_modes.c`, `updater.c`):** Gated remote randomizer/skulls parsing on `HALO_PORT_MODDED_VERSION_MARK` so stock OpenCE 1.1.0 (`build-616`) capabilities (`0x08`) and preview (`0x10`) flags never collide with skulls or skull drops; included `HALO_PORT_ADVERTISED_SKULL_DROPS_FLAG` in modded advertisement checks; synced Headhunter (`kind = 4` on `game_engine_king`) and starting-grenades sanitization; and preserved co-installed `OpenCE.exe` / `OpenCE.pdb` during self-updates.
- **In-Game DevTools Hotkey (`forge_3d_mode.c`):** Changed the Dev Commands toggle from `F7` to `Home` (`[HOME] CLOSE`, leaving Live UI Forge Mode on `F7` without conflict) and guarded non-Forge local sessions against active Credits/UI Editor/Social/Guide overlays.
- **Single Skull Drop per Campaign Mission (`skulls.c`):** Stopped Legendary Super-Elite carrier re-promotion after the first carrier drop in a mission and added per-mission deduplication (`s_dropped_this_mission`) so Thunderstorm (and other skulls) can never drop twice in the same mission.

## FaberCE v3.16.1

### In-Game Scoreboard & Carnage Report Alignment
- Added a dedicated badge lane between `Place` and `Name` across Standard, Ranked, SPV3 Co-op, Firefight, and Campaign scoreboards so emblems, MCC rank icons, and Halo 3 ranked badges no longer overlap placement text, player names, or voice chat indicators.
- Widened the `Ping` column and inset nameplate/visor borders around each row so three-digit pings (`267`, `999+`) and two-column layouts stay clear of nameplate borders on 4:3 and widescreen displays.
- Updated the Post-Game Carnage Report so ranked badges clear the `[MVP]` tag and player rows stop above the Medals & Career XP showcase panels (`tools/test_scoreboard_layout.py`).

## FaberCE v3.16.0

### Dual Classic & Modern UI Layouts, Per-Menu Theme Overrides & Theme Editor Controls
- **Global Classic/Modern UI Toggle (`display.ui_layout`):** Classic FaberCE / Halo PC menus stay default; switching to Modern UI enables the redesigned Server Browser (favourites stars, bot counts, human-vs-bot totals, ping colors, and LAN Connect-by-IP), two-column Pregame Lobby & Preview (roster pings, team columns, countdown, and split-screen status), visual Map Vote grid ballot, filmstrip/card Map & Gametype Selectors + Gametype Editor (`display.map_selection_layout`, `display.map_thumbnail_style`), and categorized Video Settings (`Display`, `Graphics`, `User Interface`, `Performance`, `HDR Calibration`).
- **Per-Menu Layout Overrides (`[menu_layouts]`):** Mix and match Classic and Modern screens individually inside any custom UI theme via **Edit Profile Settings -> UI -> Per-Menu Layouts**, the compact Per-Menu Layout Strip inside Live UI Forge Mode (`[F7]`, with full undo and in-place screen reopening), or **UI Theme Studio** (`server.py` & `app.js`), while keeping every panel color, bitmap, overlay, and Map Card editable.

## FaberCE v3.15.0

### OpenCE v46 Server Compatibility, Headhunter, Enemy Vehicle Entry & Parity Sync
- **Network Protocol v46 & Server Browser Parity (`halo_port_limits.h`, `network_format.txt`, `p2p_lobby.c`, `network_client_manager.c`, `network_server_manager.{h,c}`, `network_server_message_handler.c`, `network_lobby.{h,c}`, `network_preview.{h,c}`, `network_map_vote.{h,c}`):** Upgraded to OpenCE network protocol version `46` (`43–46` crossplay, default advertised `44` with non-modded capability/preview negotiation on bits `0x08`/`0x10`, lobby status bit `0x2000`, UTF-8 chat bit `0x4000`, and enemy vehicle entry bit `0x8000`) while keeping all modded skull flags (`0xFF00`) and OCEM/Forge lobbies cleanly isolated. Added pre-join roster previews (`_message_client_preview`/`_message_server_preview`), separated human and bot counts plus map format flags in P2P/master server listings (`STAMP_SEPARATE_BOTS`), added master `server_id` favourite tracking and browser filter/sort options, and expanded map-vote ballots to distinct level paths.
- **Headhunter, Enemy Vehicle Entry & Starting Grenades (`headhunter.{h,c}`, `game_modes.{h,c}`, `game_engine*.{h,c}`, `network_coop.{h,c}`, `menu_functions.c`, `server_rotation.{h,c}`, `server_gametypes.c`, `port_config.c`):** Added the **Headhunter** and **Team Headhunter** gametypes (`_game_mode_headhunter`), the **Enemy Vehicle Entry** multiplayer rule (`PR #835`), and configurable **Starting Frag / Plasma Grenades** (`PR #905`) cleanly into `game_variant_options` alongside FaberCE's Ranked Playlists and Firefight modes.
- **UTF-8 Chat, Lobby & Carnage Report Chat, Dedicated Server OPs & Load Logging (`win32_chat_font.c`, `network_chat.{h,c}`, `server_commands.c`, `server_director.{h,c}`, `network_votekick.{h,c}`, `server_status.c`, `server_http.c`, `app.js`, `game_engine.c`):** Added UTF-8 chat support (with Song typeface fallback on Windows, CJK input handling, chat across lobby/carnage report/co-op cutscenes, and per-player `[G]`/`[C]`/`[F]` Social chat preservation), `ops.txt` authenticated operator sign-in (`!op`, `!kick`, `!ban`, `!mute`, `!unmute`, `!next`, `!map`), host-only `!vote yes`/`!vote no`, scoreboard kick/ban confirmation, kill-streak/spree announcements, and dedicated-server per-machine loading time logs (`PR #876`).
- **Simulation, Co-op & Map Cache Parity (`cache_file_formats.{h,c}`, `custom_edition_cache.c`, `mcc_tags.c`, `coop_spectate.{h,c}`, `network_coop.c`, `director.c`, `game_engine.c`, `cheats.{h,c}`, `hs.c`):** Fixed Custom Edition and MCC deterministic effect flags (`PR #903`, `PR #914`), preserved CE/MCC flamethrower and gravity rifle map weapons (`PR #913`), showed dead co-op players their own body for four seconds before switching to teammate spectating (`PR #908`), preserved client map-script rules (`rider_ejection`), and allowed team auto-balance before starting when map downloads hold players back.

## FaberCE v3.14.5

### Security Hardening Backport (Alert 4), Regression Suite & Housekeeping
- **Lite Loader Hardening (`port/faberlite_sdk/faber_lite_loader.c`):** Added strict `1..16` ASCII digit validation (`fl_pid_is_digits()`) on `HALO_FABERLIVE_OVERLAY_PID`, switched explicit `FaberOnlineLite.dll` loads to `LoadLibraryExA(..., NULL, LOAD_WITH_ALTERED_SEARCH_PATH)`, and removed the bare CWD `LoadLibraryA("FaberOnlineLite.dll")` hijack fallback.
- **OCEM BVH, Chimera, BC & Opus Bounds (`ocem_bvh.c`, `ocem_cache.c`, `ocem_codecs.c`):** Rejected cyclic/back-edge BVH2 child indices (`right <= i + 1U || right >= node_count`), rejected NULL `out_pixels` in `ocem_container_decode_texture_page_ex()`, hardened `chimera_write_cb()` against `uint32_t` wrap and decompression bombs (`<= 0x40000000U`), capped Opus PCM decoding at `0x01000000u` frames, and capped BC surface decoding dimensions at `<= 16384u x 16384u`.
- **HTTPS-Only Network Enforcement (`community_net.c`, `firefight_stats.c`):** Enforced `https://` URLs and `1..262144` `answer_size` bounds in `community_net_start()` (with Android/Web stub guards), and hardened `get_stats_telemetry_url()`, `firefight_stats_get_api_base_url()`, and `stats_telemetry_thread_proc()` to reject non-HTTPS overrides without silent downgrade.
- **Forge Network, SharedForge Packs & Marker Extraction (`forge_network.c`, `shared_forge_packs.c`, `forge_runtime_tags.c`):** Failed closed when `machine_index` is out of range on client-to-host packets, enforced unsigned `256 MiB` `.ofpack` file caps and NaN-safe float bounds (`!(v >= min && v <= max)`), capped embedded marker extraction at `16 MiB`, and rejected `:` drive letters / `..` / path separators via `forge_marker_name_is_safe()`.
- **Security Regression Suite & Housekeeping (`tools/test_faber_security.py`, `tools/test_openforge_v123.py`):** Added compiled C security tests with negative controls covering BVH cycles, Chimera overflow, BC dims, PID validation, HTTPS enforcement, NaN clamps, and marker safety; updated `test_monitor_hud_png_assets_and_provenance()` to verify fresh checkouts cleanly; removed stale `dist/release-v2.5.0/`.

## FaberCE v3.14.4

### Non-Windows Fallback Integrity (`forge_fallbacks.c`)
- **Monitor HUD Stubs & Netcode v45 Fallback (`port/linux/game/forge_fallbacks.c`):** Added missing non-Windows stubs for `openforge_monitor_mode_active()` and `openforge_monitor_hud_render()` (preventing Linux/Android/Web linker failures from `source/interface/hud_unit.c` and `source/render/render.c`), and aligned `forge_network_version_plays()` with `HALO_PORT_NETWORK_VERSION` (`45`) so non-Windows builds accept v45 lobbies.

## FaberCE v3.14.3

### FaberOnline v5.2.1 / HaloStats Integration Sync & Expat Static Fix
- **Bundled `FaberOnlineLite.dll` v5.2.1 (`port/faberlite_sdk/bin/x86/FaberOnlineLite.dll`):** Synced the 32-bit `FaberOnlineLite.dll` (`681,984` bytes, SHA-256 `39A569AE19D81E9658E4E734CAC344140B11BE6348C36D70BCCE50907A3D3672`, frozen ABI v1) across SDK, root, `build/windows/`, and release staging outputs.
- **Signed `GET /api/social?action=poll` & `action=profile` (`port/linux/include/halo_firefight.h`, `port/linux/game/firefight_stats.c`, `port/linux/include/faber_social.h`, `port/linux/game/faber_social.c`):** Added `firefight_stats_build_signed_headers_ex(method, ...)` omitting `Content-Type` on `GET`/`HEAD` requests, percent-encoded social query parameters via `url_encode_param()` without double-encoding `lobby_names`, and ported `_faber_chat_room` (`wire_ch = 5` / `/room <slug>`), `active_game="faberce"`, `0x3F` 4/6-tab channel alignment, sub-object bounds checks before `parse_emblem_obj`/`parse_armor_obj`, and footer-bounded drawer card hit-testing while keeping FaberCE offline-first gates intact.
- **Armor, Events, SPV3 Inflate & Static Expat Build (`faber_armor.c`, `faber_events.c`, `spv3_inflate.c`, `tools/windows_build.py`, `tools/linux_build.py`):** Initialized defaults + `s_armor_initialized = TRUE` in `faber_armor_load_profile_line()` with clamped appends, synced `_time64`/`_gmtime64` UTC handling, balanced `{}` scanning, server `is_active` preservation under `auto`, and clamped appends in `faber_events.c`, returned `0` on truncated EOF in `spv3_inflate_reader_read()`, and added `-DXML_STATIC` for Expat compilation to eliminate `LNK4217` linker warnings.

## FaberCE v3.14.2

### Bug Sweep, Stability Polish & Comment Hygiene
- **Mantle Bridge (`port/linux/game/mantle_bridge_game.c`):** Fixed 32-bit salted `datum_index` truncation (`short` -> `long p_idx`) across player/camera/telemetry endpoints, fixed backslash parity escaping in JSON key/object scanning (`mantle_is_escaped_quote()`), clamped truncated `vsnprintf` output via `mantle_buf_appendf()` to prevent unsigned underflow, and guarded `mantle_b64_encode()` buffer bounds/padding.
- **Shutdown Thread Join & Social Guard (`port/linux/include/faber_social.h`, `port/linux/game/faber_social.c`, `port/linux/src/sdl_platform.c`, `port/linux/game/launchpad_mode.c`):** Added `faber_social_shutdown()` to join background `lite_lobby_armor_thread_proc` threads before `fl_loader_shutdown()`, fixed stuck `s_remote_profile.loading` state on early return, and cleaned up dead state/implicit declarations in `launchpad_mode.c`.
- **Forge Network & Runtime Disposal (`port/forge/src/forge_network.c`, `forge_monitor_hud.c`, `forge_runtime_tags.c`):** Reset `player_monitor_avatar[]` on session reset, enforced 128-player host validation on `!FT:`, expanded `!FT:`/`!FM:` relay buffers (`96` B), validated inbound `!FH:`/`!FM:` coordinates, freed Monitor visor HUD RGBA/GL resources in `forge_runtime_on_map_unload()`, and eliminated remaining implicit declarations.
- **OCEM/Armor Cache, Firefight & Bounds Polish (`ocem_pbr.c`, `faber_armor.c`, `firefight_stats.c`, `firefight_spawner.c`, `cache_file_formats.c`, `map_share.c`, `menu_tags.c`, `network_objects.c`, `network_coop.c`, `forge_3d_mode.c`, `forge_cache_builder.c`):** Added D3D8 device/scenario invalidation for PBR/visor caches, routed standalone `firefight_stats_reset_career()` through `fl_loader_submit_stats()`, closed the loopback socket cleanly on stop, cleared `g_friendly_units[]` on unload, guarded grenade/controller array bounds, and resolved all remaining strict compiler warnings.
- **Comment Hygiene (`antislop-code`):** Cleaned decorative `===` banners and numbered/step narration across 21 FaberCE modules with zero non-comment token changes verified by C-lexer hashing.
- **Frozen Lite SDK Sync (`port/faberlite_sdk/faber_lite_loader.c`):** Synced verbatim with `FaberSuite` (ABI v1 unchanged: frees `s_dll` on failed `init` and reads `HALO_FABERLIVE_SIGNED_IN` / `account_session.txt` in hub mode).

## FaberCE v3.14.1

### OCEM v2 OTEX Lightmap Slot 6 & Mantle CS 2026.18-beta.41 Pipeline Alignment
- **OTEX Lightmap Slot 6 (`ocem_tag_ext.h`, `ocem_pbr.{h,c}`):** Added `OCEM_PBR_FLAG_HAS_LIGHTMAP` (`1UL << 6`) and `OCEM_PBR_TEX_LIGHTMAP` (`6U`), cleaned duplicate `ocem_pbr_override_texture_stage()` declarations, and updated `ocem_pbr_apply_environment_lightmap()` to explicitly incorporate `ao_strength` and `normal_scale`.
- **Environment Rasterizer Lightmap Passes (`source/rasterizer/xbox/rasterizer_xbox_environment.c`):** Bound `OCEM_PBR_TEX_LIGHTMAP` across Diffuse Lightmap (Stage 2), Specular Lightmap (Stage 1), and Reflection Lightmap Mask (Stage 0) passes with automatic per-shader stage restore via `s_ocem_active_lightmap_bitmap` so mixed PBR and standard shaders render cleanly without state leakage.
- **Profile Markers & Self-Test (`port/linux/include/ocem_profile.h`, `port/tools/ocem_verify_test.c`, `tools/test_ocem_support.py`):** Aligned `OCEM_BUILD_TAG` to `"FaberCE OCEMU (Unleashed PC UNLIMITED)"` / `"FaberCE OCEM (Unleashed Universal)"` while retaining all Mantle CS binary detection markers, and extended `ocem_verify_test.c` to round-trip and evaluate `OCEM_PBR_FLAG_HAS_LIGHTMAP`, `OCEM_PBR_TEX_LIGHTMAP`, and all 17 `OCEM_PBR_SCALAR_*` indices.

## FaberCE v3.14.0

### Halo 3-Style Monitor Optical Visor HUD, Sentinel Avatar Switcher & Co-Op Sync (OpenForge v1.26.1 Parity)
- **Optical Visor HUD Overlay (`tools/generate_monitor_hud_assets.py`, `port/forge/src/forge_monitor_hud.c`, `source/render/render.c`):** Added clean-room 1920x1080 RGBA dual-arc optical lens overlays (`monitor_hud_blue.png` and `monitor_hud_yellow.png` at radii `0.540` / `0.590` / `0.666`, with procedural `512x288` fallback) rendered strictly behind HUD & Forge menus in Monitor mode, auto-tinted Cyan-Blue for 343 Guilty Spark and Amber-Yellow for Forerunner Sentinel with `AUTO | BLUE | YELLOW | OFF` override (`forge.monitor_hud_overlay` / `HALO_FORGE_MONITOR_HUD`).
- **Monitor Unit HUD & Counter Placement (`source/interface/hud_unit.c`, `port/forge/src/forge_3d_mode.c`):** Hid stock top-right unit HUD frame, shield meter, and health meter while Monitor mode is active (preserving radar), and moved the Forge Counter box cleanly to `window_y0 + 10`.
- **343 Guilty Spark vs. Forerunner Sentinel Avatar Switcher & Donor Extraction (`port/forge/src/forge_runtime_tags.c`, `port/forge/src/forge_3d_mode.c`):** Exposed `_forge_avatar_guilty_spark` (`0`) and `_forge_avatar_sentinel` (`1`) in `[F3]` Forge Map Options (`MONITOR APPEARANCE` + docked `LIVE 3D PREVIEW` card) and the dedicated two-column `FORGE MONITOR AVATAR` gallery modal (`_forge_modal_monitor_avatar`) with a spinning 3D turntable (`draw_ce_pause_box_with_viewport`); extracts `characters\sentinel\sentinel` on demand from the user's own campaign maps (`c20.map`, `c40.map`, `d20.map`, `d40.map`, `c10.map`) with automatic 343 Guilty Spark fallback when campaign maps are absent.
- **Zero-Tag-Edit Sentinel Energy Shield Hiding (`draw_native_object_model_at()`):** Cleared `function_values[0] = 0.0f` when rendering Forerunner Sentinel in world or preview (`is_monitor >= 2 || (s_model_look.active && s_model_look.hide_plasma_shield)`), while keeping FaberCE's `[F6]` Master Chief scale-reference avatar isolated on `is_monitor == -1`.
- **2-Player Co-Op Monitor Avatar Sync (`port/forge/src/forge_network.c`):** Added per-player `player_monitor_avatar[128]` and backwards-compatible optional 8th field `:<avatar_id>` on `!FT:` monitor packets (broadcast, relay, late-join sync, and remote peer Monitor rendering).

## FaberCE v3.13.1

### Custom 3D Forge Markers Restored & Crisp Forge Menu Typography
- **Custom 3D Forge Markers (`forge_marker_ftags_embed.h`, `Faber_data/cached_tags/markers/*.ftag`, `port/forge/assets/cached_tags/markers/*.ftag`, `forge_runtime_tags.c`):** Restored the project owner's original custom-made 3D `.ftag` markers (`player_spawn`, `teleporter_origin`/`destination`, `race_marker`, `oddball_marker`, `ctf_flag_marker`, `koth_marker`, and `koth_beam` + aliases) replacing the accidental v3.1.0 procedural primitives, and updated `ensure_objective_marker_meshes_loaded()` (`extract_embedded_marker_ftag_file()` / `is_legacy_procedural_marker_size()`) so existing v3.1.0–v3.12.0 installs auto-upgrade stale procedural `.ftag` files cleanly on launch without overwriting user-customized markers.
- **Crisp TrueType Forge Menu Fonts (`source/rasterizer/rasterizer_text.c`, `port/linux/src/text_hires.c`, `port/assets/fonts/fonts.json`):** Added `hires_text_quantize_scale()` (`1/8`-step quantization from `0.375x` to `4.0x`) and lowered the `text_hires_font()` oversample floor from `1.0f` to `0.25f` (with expanded `32`/`64` glyph font caches and `ui\gamespy`/`ui\terminal` TrueType mappings), eliminating non-mipmapped downscale pixelation across `0.75x`/`0.375x` Forge HUD & modal menus.

## FaberCE v3.13.0

### Full OCEM v1/v2 (`.ocem` / `.ocemu`) Engine & Forge Parity
- **Subheader Integrity & Streaming BLAKE2b (`ocem_codecs.{h,c}`, `ocem_cache.c`, `cache_file_formats.c`):** Added `header_crc32` (IEEE CRC-32 over `0x070..0x0C7`) and `total_file_bytes` checks in `ocem_probe_header()` and `cache_file_identify_custom_edition()`, added `O(1)` RAM streaming `ocem_blake2b_stream_*` helpers, and gated Chimera Zlib fallback to `PC UNLIMITED`.
- **Virtual Header & Large `PC UNLIMITED` Fixes (`custom_edition_cache.c`):** Fixed `RAW`-codec virtualized `TAG_META` serving in `custom_edition_file_open_mode()`, lifted `COMBINED_DECODED_OFFSET` virtual-size clamping on OCEM maps up to `CUSTOM_EDITION_CACHE_FILE_MAXIMUM_BYTES`, and kept `custom_edition_ocem_read` active for all OCEM containers.
- **Pool & HaloScript Macro Wiring (`halo_port_capacity.h`, `source/hs/hs.c`):** Wired `HALO_PORT_MAXIMUM_OBJECTS_PER_MAP` and related pool macros cleanly to `OCEM_MAX_*` (retaining `8192` default for OpenCE v45 MP/save parity while enabling `16384` cleanly under `OCEM_EXTENDED_POOLS_UNLEASHED`), and wired `source/hs/hs.c` directly to `OCEM_MAX_HS_SYNTAX_NODES` / `OCEM_MAX_HS_SCRIPTS`.
- **Forge `.ocem` / `.ocemu` Discovery, Donor Loader & Lossless Streaming Exporter (`forge_hooks.c`, `forge_runtime_tags.c`, `forge_cache_builder.c`):** Added `.ocemu` -> `.ocem` -> `.map` resolution across Forge's Edit Maps menu, custom-map redirector, base-map resolver, and Add Tags donor browser; added OCEM-aware `forge_source_map_open()`, `OBVH` blueprint wireframe extraction for stripped BSPs, OCEM-aware `cb_verify_ce_structure_bsps_ex()`, and `cb_write_ocem_repacked_file()` streaming `.ocem`/`.ocemu` round-trip repacking with byte-for-byte preservation of `BSP_META`/`OMSH`/`OBVH`/`OTEX`/`OAUD`/`STOCK_DEDUP`/`OMDL`/`OEXT`, fresh `blake2b_64`/`content_blake2b`/`header_crc32`, and `'FLG1'` metadata.
- **`SHADER_PBR` Texture Overrides, `HI_RES_LM_UV` & Stripped `OBVH` (`ocem_pbr.{h,c}`, `rasterizer_xbox_{models,environment}.c`, `ocem_mesh.c`, `ocem_cache.c`, `ocem_bvh.c`):** Bound `SHADER_PBR.otex_page_ids[8]` to lazy D3D8 swizzled `A8R8G8B8` textures across model and environment shader stages, added 24-byte `OCEM_FLAG_HI_RES_LM_UV` lightmap UV unpacking in `ocem_mesh_unpack_bsp()`, and enabled stripped `OBVH` binding when `collision_bsp.count == 0`.

## FaberCE v3.12.0

### OpenCE 1.0.9 (`build-567`) Tier 1 & Network Protocol v45 Sync
- **Network Protocol v45 Cross-Play (`halo_port_limits.h`, `ocem_profile.h`, `network_format.txt`, `port_config.c`, `NETCODE.md`, `p2p_lobby.c`, `network_server_manager.{h,c}`, `network_server_message_handler.c`, `network_client_manager.c`):** Bumped `HALO_PORT_NETWORK_VERSION` (`44` -> `45`) with `HALO_PORT_ADVERTISED_CAPABILITIES_FLAG` (`0x08`) and `HALO_PORT_JOIN_VERSION()` capability negotiation while maintaining `43`–`45` backwards compatibility (preserving `FORGE_NETWORK_VERSION` `0x4631` and `OCEM_FABER_LOBBY_NETWORK_VERSION` `144`). Guarded bit `0x08` across both advertisement and client parsing (`!forge_network_version_is_isolated()` and `network_game_client_entry_is_modded()`) so `HALO_PORT_ADVERTISED_CAPABILITIES_FLAG` never collides with FaberCE's `HALO_PORT_ADVERTISED_SKULLS_FLAG` (`0x08`). Updated `p2p_set_game_listing` to pass authoritative map version (`network_game_server_advertised_version`) and fallback to `HALO_PORT_NETWORK_VERSION_OLDEST_MCC`.
- **P2P Browser Refresh Cleanup (`p2p_internal.h`, `p2p_lobby.c`, `p2p_signal.c`, `tools/p2p_lobby_check.c`):** Added `p2p_lobby_query_sent()` / `REFRESH_WAIT` so pressing Refresh drops silent/unreachable P2P hosts that do not republish within `REFRESH_WAIT`, while keeping master-server listings intact.
- **Energy Sword Glow Pools & Campaign Save Protection (`halo_port_capacity.h`, `ocem_profile.h`, `glow.c`, `rasterizer.h`, `render_sprite.c`, `game_state_xbox.c`):** Raised `HALO_PORT_GAME_STATE_CPU_SIZE` / `OCEM_GAME_STATE_CPU_SIZE` (`0x13C0000` -> `0x15C0000`), added `HALO_PORT_MAXIMUM_GLOWS` (`256`) and `HALO_PORT_MAXIMUM_GLOW_PARTICLES` (`16384`), widened `RASTERIZER_MAXIMUM_DYNAMIC_UNLIT_VERTICES` (while preserving `OCEM_MAX_DYNAMIC_TRIANGLES`), widened `vertex_index` in `build_sprite` to `long`, and prevented read-only `savegame.bin` probes from resizing or deleting checkpoints created by other builds.
- **UI & Gameplay Fixes (`custom_edition_menu_session.inl`, `menu_functions.c`, `menu_tags.c`, `ui_widget.c`, `tools/port_settings.py`, `port/assets/menus/ce/*.xml`, `network_server_manager.c`, `models.{h,c}`, `rasterizer_xbox_models.c`, `rasterizer_transparent_geometry.c`, `render.{h,c}`, `render_objects.c`, `render_particles.c`, `render_sprite.{h,c}`, `cheats.{h,c}`, `game.c`, `hs.c`):**
  - Preserved Custom Edition Restart Game map version, overrides, and variant options cleanly.
  - Marked deleted `ui_mouse_targets` as `_ui_mouse_target_deleted` until the next render so pending clicks never pass through to widgets behind closed screens.
  - Added `port settings keep` (`kept_index` + `ui_widget_port_going_back()`) so unsaved settings edits persist when returning from sub-pages.
  - Shared `network_game_server_balance_teams_step()` to rebalance teams when players are held for map downloads (preserving `!network_game_server_is_pve(server)`).
  - Fixed ejected shell casings drawing in front of first-person Spartan legs (`_render_model_first_person_legs_bit = 5` to preserve FaberCE's bit `4` `_render_model_menu_bit` / `RENDER_MODEL_MENU_FLAG`).
  - Preserved client map script cheat rules across frames and restored `rider_ejection` on map unload for all maps.

## FaberCE v3.11.0

### One-Shot Tag-Test Boot Guard, FaberOnlineLite v5.1.0 Sync, OCEM v2 `SHADER_PBR`, & Housekeeping
- **One-Shot Tag-Test `init.txt` Fix (`source/main/console.c`, `build/windows/init.txt`):** Removed stale `map_name custom_maps\_opence_tt_855536` from the shipped runtime `init.txt` and updated `console_startup()` so transient tag-test commands (`_opence_tt_*` / `_opence_tag_test*`) are consumed/stripped from `init.txt` automatically (and skipped cleanly if the target map is missing or `HALO_BOOT_MAP` is set), preventing subsequent normal launches from re-loading the last tag-tested map.
- **`FaberOnlineLite.dll` v5.1.0 Sync (`port/faberlite_sdk/bin/x86/FaberOnlineLite.dll`):** Synced the bundled 32-bit `FaberOnlineLite.dll` (`681,472` bytes, SHA-256 `2CEE7DEB40B47DA57119BA6536D0EEDDFE236ECBA6D44769E1D6C618CA8B4872`) from FaberOnline v5.1.0 with live `faber_lite_fetch_lobby_armor`, `faber_lite_set_local_armor`, and `faber_lite_get_extra_cosmetic` exports.
- **OCEM v2 `SHADER_PBR` (`0x0001`) Rendering Pass (`port/linux/game/ocem_pbr.{h,c}`, `ocem_tag_ext.h`, `cache_file_formats.{h,c}`, `custom_edition_cache.c`, `ocem_cache.c`, `source/rasterizer/xbox/rasterizer_xbox_{models,environment}.c`):** Wired OEXT `SHADER_PBR` sidecar material parameters (roughness, metallic, AO, base tint, emissive RGB + intensity, F0 perpendicular/parallel reflectance, and specular color) into model (`soso`) and environment (`senv` lightmap/specular/reflection) shader passes via O(log K) pointer lookup without mutating tag memory or affecting non-PBR maps.
- **Housekeeping (`README.md`, `halostats-web`):** Updated `README.md` for `v3.11.0` cosmetics/feature counts (196 Emblems, 141+ streamed Nameplates, Season 2/3 Visors/FX/Skins, Spartan-II & Elite sync, `[Alt+F1]` overlay, and OCEM v2 `SHADER_PBR`) and retired the legacy `halostats-web` directory (superseded by `FaberOnline/web/faberlive/`).

## FaberCE v3.10.0

### FaberOnline v5.1.0 Spartan-II vs. Sangheili Elite Biped Sync & Shared Cosmetics
- **Lite SDK Armor Export Sync (`port/faberlite_sdk/faber_lite_loader.{h,c}`):** Synced frozen ABI v1 loader shim with optional `GetProcAddress` resolution for `faber_lite_fetch_lobby_armor` (`fl_loader_fetch_lobby_armor`) and `faber_lite_set_local_armor` (`fl_loader_set_local_armor`), reading local `ARMOR:<14 ints>` / `armor_line` updates live on `on_cosmetics_updated` and from `%LOCALAPPDATA%\FaberOnline\cosmetics.txt` cleanly outside `render_frame()`.
- **Team vs. FFA Armor Colors & Shared Elite Donor Extraction (`port/linux/game/faber_armor.c`):** Preserved authoritative Red/Blue primary colors (`out_color_scratch[0]`) in Team Slayer / CTF / Team Oddball / Team King (`game_engine_has_teams() && !firefight_active()`) while applying custom secondary (`[1]`), visor (`[2]`), and Sangheili Elite render-time biped swap + 19->26 bone remapping; allowed full custom primary/secondary/visor colors in FFA/Forge/Co-op/Firefight. Added `HALO_FORGE_SHARED_ROOT` shared `extracted_v1.flag` + `HALO_DATA_ROOT` donor probing (`b40.map`–`c40.map`) and mid-session Elite model pre-resolution in `faber_armor_load_profile_line()`.
- **Guest & Standalone MP Peer Biped Sync (`port/linux/game/faber_social.c`, `source/main/main.c`):** Added non-blocking background `fl_loader_fetch_lobby_armor()` polling (`faber_social_poll_lobby_armor()`) on lobby roster changes so signed-out/guest standalone clients also render peers' Spartans and Sangheili Elites reliably alongside `action=poll` `lobby_cosmetics[]`.

## FaberCE v3.9.0

### Full OCEM / OCEMU Map Format & Mantle CS Playtest Bridge Integration
- **OCEM v1/v2 Container & Chimera Zstd/Zlib Support (`port/linux/game/ocem_*`, `port/linux/src/ocem_*`, `custom_edition_*`, `source/`):** Added complete `.ocem` (Universal) and `.ocemu` (Unleashed PC UNLIMITED) map discovery, validation, GPU static BSP mesh rendering (`OMSH` + D3D8 sentinel bypass), 1:1 quantized BVH2 collision (`OBVH` replacing proxy BSPs), BC1–BC7/RGBA embedded texture pages (`OTEX`), Opus/PCM16/OggS embedded audio pages (`OAUD`), BLAKE2b stock deduplication (`STOCK_DEDUP`), skinned model geometry (`OMDL`), visual/sim tag extensions (`OEXT` `SHADER_PBR` + `MODEL_RIG`), stripped BSP metadata (`BSP_META`), and transparent Chimera Zstd/Zlib `.map` decompression (`0x861A0261`).
- **Map Resolution Precedence & Badges (`custom_edition_cache.c`, `custom_edition_maps.c`):** Unqualified map slots (`HALO_BOOT_MAP`, `init.txt` `map_name`, and Mantle reloads) resolve `.ocemu` -> `.ocem` -> `.map` -> `.yelo`, while explicit extensions are honored directly and maps display `[OCEM]` / `[OCEM-U]` badges.
- **Dynamic OCEM Lobby Versioning (`144`):** Keeps base `HALO_PORT_NETWORK_VERSION` (`44`) and `FORGE_NETWORK_VERSION` (`0x4631`) intact while dynamically advertising `OCEM_FABER_LOBBY_NETWORK_VERSION` (`144`) for OCEM/OCEMU lobbies.
- **Mantle CS Playtest Bridge OCEM Signals (`mantle_bridge_game.c`, `ocem_cache.c`):** Advertises `"ocemSupport":true,"ocemMaxProfile":1` in `GET /mantle/capabilities`, aliases `POST /mantle/reload-map`, and logs `ocem: uploaded ` to both `debug.txt` and `stdout` / `halo.log` once `OMSH` GPU mesh and `OBVH` collision bind complete.

## FaberCE v3.8.2

### Stable Release Promotion & Main-Branch Updater Channel Fix
- **Stable `main` Release Graduation:** Promotes the full `v2.28.0`–`v3.8.1` feature set to `main` (`Latest` stable release), including `[F7]` Live UI Editor & categorized `theme.toml`, the deduplicated Xbox Tag Pack, `FaberOnlineLite.dll` v4.4.0 integration, Season 2/3 cosmetics & Mythic Armor FX, Precision Nudge, Physics modes, Weld Groups, Undo/Redo, FLG1 v2 persistence, Canvas Mode, and MP edit permissions (`FORGE_NETWORK_VERSION` `0x4631`).
- **Deterministic Channel Detection (`tools/linux_build.py`, `tools/test_faber_updater.py`):** Fixed `build_update_channel()` so explicit non-testing `GITHUB_REF` / `GITHUB_REF_NAME` refs (`main`, `v3.8.2`) deterministically compile `HALO_UPDATE_CHANNEL="stable"` instead of falling back to local branch name, and made `test_build_update_channel_detection` branch-independent so `v2.27.3` -> `v3.8.2` (`stable`) and `v3.x-testing` -> `v3.8.2` auto-updates work seamlessly.

## FaberCE v3.8.1

### Bug Sweep & Polish (Forge Ergonomics, Canvas Mode, FLG1 v2 Reload & Armor FX)
- **Keybind & Radial Wheel Conflict Fixes (`forge_3d_mode.c`):** Suppressed the Radial Category Wheel (`B`) while contextual Precision Nudge is active so `B` cleanly toggles `1°`/`5°` rotation step without opening the radial wheel; gated `cur_g` / `cur_z` and Monitor `VK_CONTROL` descent on `!ctrl_down` / `!cur_undo && !cur_redo && !cur_weld` so `Ctrl+G`, `Ctrl+Z`, and `Ctrl+Y` never trigger floor-snap, rot-snap cycle, or downward camera jerk.
- **Canvas Mode & `[F3]` Map Options Polish (`forge_3d_mode.c`, `forge_cache_builder.c`, `forge_runtime_tags.c`):** Cleared stale Undo history on `forge_clear_all_stock_objects()`; restricted `CLEAR ALL STOCK OBJECTS` row visibility/input to host/local sessions; widened `[F3]` Map Options (`396px`) so `GRAB MAX RANGE:` / `EDIT PERMISSION:` no longer crowd value arrows; zeroed stock scenario blocks when baking Canvas Mode `.map` exports; reset `clear_stock_objects` and `nudge_mode_active` on map unload.
- **FLG1 v2 Reload & Cutscene Guards (`forge_runtime_tags.c`, `firefight_hud.c`):** Normalized `OBJECT_PROPS|` and `DEFAULT_PROPS|` reload to call `forge_3d_move_instance_ext(...)` so `Fixed`/`Phased` defaults and placed vehicles stay frozen; matched `DEFAULT_EDIT|` tag paths and adopted moved default objects with full yaw/pitch/roll orientation; suppressed Mythic Armor FX billboards during `cinematic_in_progress()`.

## FaberCE v3.8.0

### Forge Placement Ergonomics, Physics, Weld Groups, Undo/Redo, Canvas Mode & MP Security
- **Precision Nudge, Physics Modes & Held Facing (`forge_3d_mode.c`, `objects.h`, `collisions.{h,c}`, `physics.c`):** Added Precision Nudge (`N` + `Tab` World/Camera axes, `H` axis lock, contextual `V`/`B` while active, directional nudges, `E`/`Q` vertical step, `Left Alt` step rotation), `Normal` / `Fixed` / `Phased` (`_object_forge_phased_bit`) physics modes, `World Locked` default held facing toggleable to `Follow Cam` via `F3` Map Options, Stamp-Place (`C`), 1.0s vehicle duplication cooldown + `forge_damp_nearby_vehicle_impulses()`, `forge_item_unbury()`, `0.5s` Hold-to-Delete + aimed delete, and player-dropped item & corpse guards (`units.c`).
- **Weld Groups, Undo/Redo & Modals (`forge_3d_mode.c`):** Added 16 Weld Groups (`Ctrl+G` link, `Shift+Ctrl+G` detach, up to 128 followers moving/rotating rigidly with parent), 128-record Transaction Undo/Redo (`Ctrl+Z` / `Ctrl+Y`), scrollable Object Properties modal (preserving Firefight triggers & tag caching), and `F3` Map Options modal (Canvas Mode `Clear Stock Objects`, Respawn Timer, MP Edit Permission, Held Facing).
- **FLG1 v2 Persistence, Canvas Pre-Spawn & Cross-Map Fixes (`forge_runtime_tags.c`, `forge_cache_builder.c`, `game.c`, `objects.c`, `game_engine.c`, `first_person_weapons.c`, `units.c`, `following_camera.c`, `vehicles.c`):** Added `FormatVersion=2`, IEEE CRC32 (`Checksum=`) with `.tmp`/`.prev` atomic rollback, `ClearStockObjects=1`, `DEFAULT_INDEX|` / `DEFAULT_PROPS|` / `OBJECT_PROPS|`, `forge_validate_map_leaf()`, `forge_validate_safe_object_tag()`, `forge_snap_to_scenario_placement_origin()`, cross-map FP root-node `0` remapping & `"ar"` grip fallback, and donor flyable aircraft (`forge_flyable_*`) while keeping 3D Magnetic Snap Points, Radial Category Wheel, Firefight (`ffsp`), AI Squads, SharedForge `.ofpack` (`!FP:<csv>`), and Xbox Tag Pack intact.
- **MP Edit Permission, Rate Limiting & Extended Property Sync (`forge_network.c`, `server_commands.c`):** Added `!FOP:` extended property sync (keeping `!FP:<csv>` SharedForge `.ofpack` guard and `FORGE_NETWORK_VERSION` `0x4631` untouched), `All Players` / `Host Only` edit permission (`sv_forge_perm [all|host]`), and per-client token-bucket rate limiting.

## FaberCE v3.7.0

### FaberOnline v4.4.0 / Season 3 ("The Silent Foundry") Sync
- **`FaberOnlineLite.dll` v4.4.0 Sync:** Updated 32-bit `FaberOnlineLite.dll` (`677,376` bytes, SHA-256 `9E82AC24347B05BB557108AAA4FC5AE9EA6E8631F0F4EC7397B602FABB039471`, ABI `1U` frozen), adding Season 3 runtime cosmetic queries for `weapon_skin`, `armor_skin`, `weapon_skins_enabled`, and `armor_skins_enabled`.
- **Weapon Skins & Armor Skins Sync Keys (`port_config.c`, `firefight_stats.c`):** Added `display.weapon_skins` (`HALO_COSMETICS_WSKINS`, default `true`) and `display.armor_skins` (`HALO_COSMETICS_ASKINS`, default `true`), plus `WSKIN_ID:<0..15>`, `ASKIN_ID:<0..15>`, `WSKIN_ENABLED:<0|1>`, and `ASKIN_ENABLED:<0|1>` parsing and non-destructive preservation alongside `VISOR_STYLE` / `FX_ID` across Hub `cosmetics.txt`, profile saves, and standalone Lite sync.
- **Client-Side Visual Skin Shader Pass (`first_person_weapons.c`, `firefight_hud.c`, `rasterizer_xbox_models.c`):** Added canonical 16-entry Weapon Skin, Armor Skin, and Visor Style tables (`firefight_cosmetics_apply_model_skin()` + `firefight_cosmetics_set_fp_hands_draw()`) modulating diffuse change-color, self-illumination, and reflection specular colors cleanly clamped to `[0.0f, 1.0f]` strictly for local player 0's FP weapon/hands, 3P Spartan, and held weapon — zero `.map` edits, zero tag-name matching, and zero `FORGE_NETWORK_VERSION` (`0x4631`) or retail OpenCE netcode changes.

## FaberCE v3.6.0

### Milestone 2B — Client-Side Mythic Armor Effects & Cosmetic Opt-Out Toggles
- **`FaberOnlineLite.dll` v4.3.0 Sync:** Updated 32-bit `FaberOnlineLite.dll` (`676,352` bytes, SHA-256 `9A006A1DDCAFA6058D3C2EF8D3BF8A89D04CC41C44B53A4B3B57B561CFBBC9B5`, ABI `1U` unchanged) querying `armor_fx`, `visor_enabled`, and `armor_fx_enabled` via `fl_loader_get_extra_cosmetic()`.
- **Cosmetic Opt-Out Toggles (`port_config.c`, `firefight_stats.c`):** Added `display.custom_visors` (`HALO_COSMETICS_VISORS`, default `true`) and `display.armor_effects` (`HALO_COSMETICS_ARMOR_FX`, default `true`), plus `FX_ID:<0..15>`, `VISOR_ENABLED:<0|1>`, and `FX_ENABLED:<0|1>` parsing and non-destructive preservation across `cosmetics.txt` / `faberce_cosmetics.txt` writes.
- **Client-Side Mythic Armor Effects (`firefight_hud.c`, `hud.c`):** Added purely visual procedural 64x64 radial-glow billboard particles around living Spartan head/spine/aura anchors (`FX_ID:0..15`, local and `lobby_cosmetics` peer synced), automatically suppressed in first-person (`dist < 0.45f`), beyond `45.0f`, during cinematics, or when occluded (`collision_test_line`). `FORGE_NETWORK_VERSION` (`0x4631`) and retail OpenCE packets remain unchanged.

## FaberCE v3.5.0

### Milestone 2 — Season 2 Cosmetics, 196 Emblems & 16 Custom Visor Styles
- **`FaberOnlineLite.dll` v4.2.0 & SDK Shim (`port/faberlite_sdk/`):** Synced verbatim `faber_lite_loader.{h,c}` and 32-bit `FaberOnlineLite.dll` (`v4.2.0`, ABI v1 frozen, `faber_lite_get_extra_cosmetic` dynamic resolver).
- **196 Emblems & Season 2 Nameplates (`np_157..np_180`):** Raised `FIREFIGHT_EMBLEM_FOREGROUND_COUNT` from `164` to `196` (`FIREFIGHT_EMBLEM_S2_START 164`), appended all 32 Season 2 emblem names (`Spartan Visor` .. `Reclaimer Crest`) in `menu_functions.c` with a new `SEASON 2 (32)` filter tab, guarded `mcc_emblem_fg[]` with a clean neutral silhouette offline fallback in `firefight_hud.c`, and raised remote peer nameplate parsing in `faber_social.c` to `FIREFIGHT_NAMEPLATE_MAX_ID` (`511`) with zero bundled PNG or `.fnp` files.
- **16 Custom Metallic Visor Styles (`VISOR_STYLE:0..15`):** Added `k_visor_styles[16]` in `faber_armor.{h,c}`, synced via `HALO_FABER_COSMETICS_FILE` / `%LOCALAPPDATA%\FaberOnline\cosmetics.txt` fallback and `fl_loader_get_extra_cosmetic("visor_style", ...)` (preserving `VISOR_STYLE:` on every in-game save in `firefight_stats.c`), plus multiplayer `lobby_cosmetics` `visor_style` sync in `faber_social.c`, Spartan helmet visor shader tinting across `render_objects.c`, `menu_chief.c`, and `rasterizer_xbox_models.c` (`stock_fallback` graceful degradation on unmodified map shaders), and scoreboard/HUD nameplate visor accent strips (`firefight_draw_visor_accent_strip`).

## FaberCE v3.4.5

### Bug Fixes & Polish
- **Datum Safety in Forge (`forge_3d_mode.c`, `forge_network.c`):** Replaced `short p_idx` + unchecked `player_get()` in raycast placement with `long p_idx` + `player_try_and_get()`, guarded `forge_format_host_spawn_packet()` with `object_try_and_get()`, and validated `object_try_and_get(obj_idx)` before `object_set_automatic_deactivation()` / `object_activate()` in `forge_client_configure_linked_object()`.
- **Embedded Build Number & Community News SemVer (`embed_assets.py`, `community.c`):** Derived `_default_faber_build_number()` automatically from `FORGE_VERSION_STRING` inside `tools/embed_assets.py` (fixing `this is build 0` and populating `Build 30405` in the About/News screens when `HALO_BUILD_NUMBER` is unset), and added SemVer `vX.Y.Z` tag parsing (`news_parse_release_build`) in `community.c`.
- **Clean Static Compiler Sweep (`bots.c`, `updater.c`):** Added explicit `extern boolean main_menu_is_active(void);` declaration in `bots.c` and marked `updater_select_asset_url()` `__attribute__((unused))` for test-only callers, leaving 0 warnings across all 26 audited FaberCE C modules under `-Wall -Wextra`.

## FaberCE v3.4.4

### Bug Fixes & Stability
- **Fixed Missing Forge Controls (`[-]`) After Visiting Other Modes/Settings:** Moved `controls_loaded` inside `struct forge_runtime_state` (removing the separate `s_controls_loaded` static), added an all-unbound corruption fallback in `forge_controls_load()`, and called `forge_controls_load()` inside `forge_runtime_init()` so `memset(&g_forge, 0, sizeof(g_forge))` can no longer wipe bindings to `[-]` after Settings or non-Forge matches.
- **Fixed Stale Forge Session Leak Into Standard Matches:** Replaced one-way `forge_detect_forge_variant()` with bidirectional `forge_sync_session_from_variant()`, reading `game_variant_global` during map load and clearing `g_forge_session_enabled` when joining or switching to non-Forge variants (plus clearing on `gamemode select theater` and `gamemode_select_list` init). Also guarded the `forge` / `forge_mode` console command with `forge_dev_commands_allowed()`.

## FaberCE v3.4.3

### Bug Fixes & Stability
- **Firefight Co-op Dead/Spectating Navpoint Crash Fix:** Guarded `unit_get_camera_position()` against `NONE`/invalid units and updated `hud_get_nav_point_render_type()` and `custom_render_nav_point()` to use `player_try_and_get()` / `object_try_and_get_and_verify_type(..., _object_mask_unit)` with a safe fallback to `render.camera.position` when a player is dead or spectating.
- **Defensive NULL Hardening:** Added `try_and_get` guards before dereferencing or deleting units/actors/objects in `network_game_server_evict_one_bot()`, Firefight spawner helpers (`spawn_single_actor_at`, `spawn_boss_vehicle_at`, `spawn_specific_enemy_vehicle_at`, `spawn_protected_resupply_item`), and bot update/roam/vehicle routines (`quit_out_of_game` and unit type checks).
- **Client Team & Trait Sync:** Preserved Firefight team assignment inside `network_player_attach_unit()` when `firefight_active()` and applied Firefight client trait/timer progression cleanly before the distributed-client early return.

### Performance & Network Improvements
- **Firefight HUD Optimization:** Cached scenario-scoped bitmap tag lookups (`ff_find_cached_ce_bitmap_tag`), navpoint arrow tag indices, and 10 Hz straggler LOS raycast checks (`s_straggler_los_cache`) in `firefight_hud.c`.
- **Compact Firefight Network State (`FFV2`) & AI Deduplication:** Switched `firefight_network.c` to variable-length `FIREFIGHT_NET_V2_MAGIC` packets with quantized elapsed/countdown timers so `distributed_checksum()` stays quiet, and eliminated redundant UDP biped sync for host-driven AI actors (`network_actors_host_drives_biped`).
- **PvE Bot & Firefight AI CPU Reduction:** Serialized synchronous bot navmesh queries (`last_sync_search_tick`), widened roam goal / aggro / vehicle cleanup cadences, capped PvE `bots_find_target()` LOS checks per tick, avoided duplicate path updates via `refreshed_this_tick`, and scoped distant non-player Firefight perception refreshes.

## FaberCE v3.4.2
- **Fixed Booting into Xbox UI (`port/linux/game/menu_tags.c`):** Registered `"port ui theme sync"` inside `port_function_names[]` so `ce/main_menu.settings_select.player_setup.player_profile_edit.ui.xml` validates cleanly and standalone FaberCE always loads PC menus instead of falling back to stock Xbox UI.
- **Permanent Menu XML Function Registration Audit (`tools/test_v340_polish.py`):** Added automated validation verifying every `run=` and `input=` handler across all `port/assets/menus/ce/*.xml` screens is registered in `menu_tags.c` or stock engine tables.

## FaberCE v3.4.1
- **Hologram Post-Morph Assembly Lock (`loading_hologram_gl.c`):** Added `morph_completed` tracking so a fast local map that finishes morphing from Ring to BSP stays locked at `assemble = 1.0f` instead of snapping backwards along the elapsed-time curve.
- **`[F7]` Live UI Editor Undo & Bottom Status Bar Polish (`ui_live_editor.c`):** Updated `ed_undo_pop()` to shift container children back by `(u.x_off - prev_x, u.y_off - prev_y)` on `Ctrl+Z`, raised `ed_draw_text_scaled()` minimum scale to `0.54f`, removed the `+ 24` clip-rect overflow, added `L"..."` ellipsis truncation, and tightened bottom status bar buttons for 4:3 displays.
- **Theme Sync TOML Header Guard & No-Op Override Compaction (`ui_theme.c`):** Added `find_toml_section_header()` so `[bitmaps]` lookup ignores comments, reloaded `menus/overrides.xml` before `ui_theme_sync_repair_active()`, and compacted empty `<override>` rows left after clearing accidental `hidden="true"` flags.
- **Skulls Showcase Title Scaling (`menu_functions.c`):** Added `menu_draw_unicode_text_scaled_centered()` so long skull names (such as `GRUNT BIRTHDAY PARTY`) scale cleanly inside the `218px` top-right showcase pedestal without wrapping or clipping.
- **Compiler Warning Cleanups (`menu_chief.c`, `menu_functions.c`, `loading_hologram.c`, `ui_widget.c`):** Added explicit prototypes for `cache_files_tag_instances`, `ui_widget_live_set_preview_png`, and `ui_widget_live_clear_preview_png`, removed the unused `magic` local in `loading_hologram.c`, and removed unused `ui_widget_live_find_preview()`.

## FaberCE v3.4.0
- **Settings Preview Icons (`tools/generate_menu_placeholders.py`, `bitmaps.xml`, `ui_widget_game_data_input_functions.c`):** Fixed cropped Controls/Mouse/Audio/Video/Network/About preview icons centered cleanly inside Halo's `279x202` crop box and added dedicated `profile_options__9..11` icons for **Gameplay**, **User Interface**, and **Social** (with safe fallback on older 9-frame custom themes).
- **Option B Holographic Skulls (`tools/generate_skull_variants.py`, `skulls.c`, `menu_functions.c`, `ui_theme.c`):** Preserved existing sleek translucent holographic skulls as the OFF base, generated companion glowing lit-eye `icons_on` (`96x96`) and `large`/`large_on` (`256x256` HD) variants with per-skull socket/tint alignment (`Anger`, `Bandanna`, `Blind`, `Envy`, `Eye Patch`, `Give & Take`, `Outbreak`, `Protected`), wired lit-eye indicators cleanly into the Skulls menu grid + `226x120` top-right HD showcase pedestal and HUD (`skulls_hud_draw`), and organized exported skulls into `04_medals_skulls_and_icons/skulls/{icons_off,icons_on,large_off,large_on,hud_overlays}/` + `SKULL_LIST.txt`.
- **Fixed Missing Elite Energy Sword Plasma Blade (`port/linux/game/menu_chief.c`):** Wrapped showcase model rendering inside `rasterizer_transparent_geometry_begin()` / `draw(TRUE/FALSE)` / `stop()` in `menu_chief_draw_loadout()` so queued `schi`/`scex` transparent parts (Elite Energy Sword plasma blades, AR display) render on character showcase menus.
- **Hardened `[F7]` Live UI Editor, Theme Overrides & 1-Click `SYNC / REPAIR THEME` (`ui_widget.c`, `menu_files.c`, `ui_theme.{h,c}`, `ui_live_editor.c`, `menu_functions.c`, `player_profile_edit.ui.xml`):** Stopped moves/resizes from stamping `hidden="true"` onto shared list items (`ui_widget_live_set_theme_hidden`, `ed_record_menu_edit_ex`), prevented position-only drags from tripping `fit_bounds`, shifted live container children during drag, isolated malformed `<override>` elements so one bad override never drops an entire theme, added XML attribute escaping & coordinate/size clamping, cleaned `[F7]` toolbar/status bar typography with scaled non-clipping Halo-blue glass buttons and `UNHIDE` / `SYNC` actions, and added non-destructive 1-click **Sync / Repair Active Theme** in **Settings -> User Interface**.
- **Smooth Download-to-BSP Hologram Morph & Sequential Multi-BSP Assembly (`loading_hologram.{h,c}`, `loading_hologram_gl.c`):** Preserved continuous GL clock and rotation across Download-to-BSP handoff with anti-whiteout point-size capping and mid-morph attenuation (eliminating flash/pop/spin jumps), and upgraded `.holo` cache to v4 to construct multi-BSP campaign levels sequentially (`BSP 1 -> BSP 2 -> ...`).

## FaberCE v3.3.0
- **Fixed Multiplayer Submenu Crash (`port/linux/game/menu_functions.c`):** Initialized `faber_tag = NONE` and `faber_bmp = NULL` in `menu_functions_post_render()` and guarded `if (on_root_main_menu && faber_bmp)` so entering Multiplayer or any non-root menu screen never dereferences uninitialized stack memory inside `draw_bitmap_in_rect()`.
- **Per-Frame Sequence Bitmap Overrides & Live Preview (`halo_menus.h`, `menu_files.c`, `menu_tags.c`, `ui_widget.c`, `ui_theme.c`, `ui_live_editor.c`):** Added per-frame `fit_bounds` (`struct halo_menu_frame.fit_bounds` + `ui_widget_fit_bounds_bitmap_mark()`), per-frame `ui_widget_live_set_preview_png_frame()` / `ui_widget_live_clear_preview_png_frame()`, and `ui_theme_menu_bitmap_edit_*()` so importing/exporting/undoing a PNG on one option frame of a multi-frame sequence bitmap (`profile_options`, `gametype_options`, `mp_options`, map previews) updates only that `<override bitmap="..." frame="..."/>` without breaking or stretching sibling frames, with `[F N/M]` shown in the `[F7]` status bar.
- **Unblocked Map Preview Resizing & Studio Map Card Discovery (`ui_live_editor.c`, `tools/ui_theme_studio/server.py`, `app.js`):** Relocated the `[F7]` Map Card panel to the bottom-left (`ed_mc_panel_rect`) with a Toolbar Row 2 `HIDE CARD` / `MAP CARD` toggle (`_ed_act_mc_toggle`), auto-routed `IMPORT PNG` on active map preview widgets to per-map `map_card:<id>` storage, and exposed `description` + `all_widgets` in UI Theme Studio so `extended_description` map preview panels (`replay_level_right_pic`) appear and resize cleanly.
- **Fixed First-Grab Object Snapping & Parent Offsets (`ui_live_editor.c`, `ui_widget.c`, `tools/ui_theme_studio/server.py`, `app.js`):** Consumed the click-down frame immediately when starting a drag in `ui_live_editor_pointer()`, passed `abs_x, abs_y` into `extended_description` recursion, subtracted immediate `parent->horizontal_offset`/`vertical_offset` when recording `menus/overrides.xml`, stopped stamping `has_width`/`has_height` when only moving/hiding widgets, synced `ov.x`/`ov.y` in UI Theme Studio (`Offset X`/`Y` inputs + drag positioning), and registered relative-offset overlays (`menu_nameplate`, `faber_logo`, `profile_edit_header`) in Studio.
- **Offline-Cached Nameplates (`port/linux/game/firefight_hud.c`):** Removed the redundant `&& fl_loader_is_signed_in()` check in `ff_resolve_cosmetic_nameplate_png()` so previously streamed nameplate PNGs in `%LOCALAPPDATA%\FaberOnline\cosmetics_cache\` still render when playing offline.

## FaberCE v3.2.0
- **Testing-Branch Launch Auto-Update Channel (`updater.c`, `port_config.c`, `tools/linux_build.py`):** Added `update.channel` (`HALO_UPDATE_CHANNEL`), defaulting cleanly to `"testing"` on testing-branch builds and `"stable"` on `main`/official releases. Updated `parse_release_version_number()` to recognize SemVer pre-release tags such as `v3.2.0-testing`, added bounded JSON array parsing in `updater_parse_release_json()` to scan `/releases?per_page=15` on the testing channel (skipping drafts and releases without `FaberCE-windows-release.zip` and selecting the highest matching SemVer build while keeping stable builds strictly on `/releases/latest`), and added `FaberOnlineLite.dll.old` cleanup across updates.

## FaberCE v3.1.4
- **Fixed Master Chief Jumping Left When Entering Edit Profile (`menu_chief.c`):** Kept `look_y = kit->centre.y` consistently across `Select Profile`, `Edit Profile`, and `Change Colour` inside `menu_chief_draw_loadout()` instead of snapping `look_y` to `0.0f` when `controlled` is true.
- **Editable, Hideable & PNG-Swappable `Edit Profile` Header (`menu_functions.c`, `ui_live_editor.c`):** Converted the C-drawn `EDIT PROFILE` / `CUSTOMISE EMBLEM` / `CHANGE COLOUR` header into a tracked `profile_edit_header` menu overlay supporting `[F7]` click selection, dragging, resizing, color tinting, hiding/unhiding (`[HIDDEN]`), and `IMPORT PNG` / `EXPORT PNG`.
- **`[F7]` Dockable Toolbar (`BAR v` / `BAR ^`) & Visible-First Hit-Testing (`ui_live_editor.c`):** Added a `BAR v` / `BAR ^` dock toggle so users can move the `[F7]` toolbar cleanly to the bottom above the status bar whenever editing screen headers, prevented blank toolbar clicks from selecting elements underneath, and prioritized visible non-root widgets over hidden overlays (`overlay_small`) when clicking in `[F7]` mode.

## FaberCE v3.1.3
- **Fixed Off-Center / Clipped Settings & Multiplayer Option Icons (`tools/generate_menu_placeholders.py`):** Re-rendered all 13 `profile_options__*`, `gametype_options__*`, and `mp_options__*` clean-room icons onto transparent `1024x512` (2×) canvases centered inside Halo's 1:1 top-left widget crop bounds (`279x202`, `284x208`, `307x244`) so icons and captions sit cleanly inside the Settings/Multiplayer description panel with zero right/bottom clipping.
- **Restored Skull Option Button Frames (`port/assets/menus/ce/port/skulls/option__0..1.png`):** Restored the `640x128` pill button frames and removed `option__0`/`option__1` from the 96×96 skull icon generator (`tools/generate_original_medals_skulls.py`).
- **Portable `FaberOnlineLite.dll` v4.0.0 Sync:** Updated bundled `FaberOnlineLite.dll` to FaberSuite's portable x86-64 SSE build (SHA-256 `C31D548437AF8BD33C21B2A9C910E6BB5ADB740E4BD2DE99806B770DB22F86C2`).

## FaberCE v3.1.2
- **1-Click Startup Join Reliability & Status Pill (`xnet.c`, `menu_functions.c`, `ui_widget.c`):** Added DNS hostname resolution fallback in `xnet_set_direct_join_target()` via `posix_resolve_ipv4()`, added response-source tracking (`xnet_direct_join_target_responded()`) in `halo_ws_recvfrom()` / `delayed_receive_locked()` so NAT fallback cannot latch onto unrelated LAN lobbies, aborted invite joins immediately when `network.online` is false, added `[ESC]` cancellation while searching, and rendered a Halo-CE glass connecting status pill (`menu_functions_startup_join_draw()`).
- **Theme Engine, Map Card Editor & Studio Hardening (`ui_theme.c`, `ui_live_editor.c`, `faber_migrator.c`, `tools/ui_theme_studio/server.py`):** Clamped `ui_theme_menu_edits_save_xml()` buffer offsets safely via `xml_buf_appendf()`, escaped `\t` and ASCII control characters in `sb_append_toml_escaped()`, snapshotted `backup_last_good/map_cards.toml` before saving `map_cards.toml`, added auto-scrolling tail caret display when editing long Map Card descriptions, verified cross-volume file deletions in `faber_migrator.c` (clearing read-only attributes on retry), and hardened `import_theme_zip()` with `Path.is_relative_to`, 128 MB / 2,000-entry decompression caps, and atomic rollback on invalid/corrupt ZIPs.
- **Compiler Diagnostic Cleanup (`ui_live_editor.c`, `forge_runtime_tags.c`, `forge_xbox_pack.{h,c}`):** Resolved missing header includes, const-cast, unused variable, comment formatting, and unused local typedef warnings.

## FaberCE v3.1.1
- **`FaberOnlineLite.dll` v4.0.0 Sync:** Updated bundled `FaberOnlineLite.dll` to v4.0.0 (frozen ABI v1 `faber_lite_query_api`, SHA-256 `F7141A28251E138487DD652C7403AC78900822125166E2E0076AD41E53696081`) synced with FaberOnline v4.0.0.
- **1-Click Startup Join (`HALO_JOIN_ADDR` / `HALO_JOIN_INVITE`):** Added automatic startup join support (`menu_functions_startup_join_update()`, `p2p_join_invite_target_id()`, `xnet_set_direct_join_target()`) supporting both direct IPv4 / `ip:port` unicast discovery mirroring and P2P invite tokens (`halo://join/...` routed via `HALO_JOIN_ADDR` or bare codes via `HALO_JOIN_INVITE`), joining cleanly into `LOBBY_NAME` / `PREVIEW_NAME` with `!FP:<csv>` SharedForge `.ofpack` guard preserved and zero impact on normal boot when unset.

## FaberCE v3.1.0
- **Clean-Room Asset Replacement & Provenance Manifest (`ASSET_PROVENANCE.json`):** Replaced the app icon (`tools/app_icon.py`), all 13 `NON_HANDDRAWN.md` menu placeholder frames, all 38 Firefight medals and 45 cyber-skulls (`tools/generate_original_medals_skulls.py`), 4 synthesized audio clips (`grunt_birthday_party.wav`, `skull_sfx1..3.wav`), slim fallback emblem masks & procedural rank sheets, and all 17 Forge 3D `.ftag` markers (`tools/generate_procedural_markers.py`, both `Faber_data/cached_tags/markers/` and `port/forge/assets/cached_tags/markers/`) with 100% clean-room original assets while keeping OpenCE's high-res main menu `halo_logo__0.png`.
- **Main-Menu-Only `FABER` Chrome Badge (`menu_functions.c`):** Restricted the top-right `FABER` corner badge so it displays strictly on the root Main Menu and hides cleanly across submenus.
- **Per-Map Card Editor & Companion Studio Upgrade (`map_cards.toml`, `ui_theme.{h,c}`, `menu_functions.c`, `ui_widget.c`, `ui_live_editor.c`, `tools/ui_theme_studio/`):** Added canonical map-ID-bound `map_cards.toml` overrides for Display Name, Description, and Preview Picture across Campaign, Multiplayer, and Custom Edition maps (persisting safely even when lists reorder); added the docked in-game `[F7]` `MAP CARD` editor with live preview & keyboard typing, `[HIDDEN]` quick-jump, `[REVERT]` 1-click rolling `backup_last_good/` recovery, `THEMING_GUIDE.md`, and upgraded Companion Studio with `Maps & Cards`, `Modder Guide`, `Restore Backup`, and ZIP export/import.
- **`FaberOnlineLite.dll` v3.3.0 Sync:** Updated bundled `FaberOnlineLite.dll` (`v3.3.0`, ABI v1) synced with FaberOnline's clean-room centralized cosmetics & cache invalidation.

## FaberCE v3.0.1
- **Centralized Lite Cosmetics Cleanup & `FaberOnlineLite.dll` v3.2.0:** Updated bundled `FaberOnlineLite.dll` (`v3.2.0`, ABI v1, with strict PNG validation across all 141 hosted nameplates on `halostats.cc/nameplates/`), stripped 76,184 lines of legacy embedded `mcc_nameplate_art`, `mcc_extra_nameplate_art`, and `mcc_weapon_mask` blobs from `port/linux/game/mcc_emblem_nameplate_data.h`, and removed legacy `Faber_data/cosmetics/nameplates/*.fnp` assets + `ff_load_external_fnp()` fallback bloat.
- **Strict Hub / Lite Cosmetics Routing & Live Overlay Refresh (`firefight_hud.c`, `firefight_stats.c`, `sdl_platform.c`):** Routed scoreboard & HUD nameplates strictly through `HALO_FABER_COSMETICS_DIR` (`%s/nameplates/np_%02d.png` & flat `%s/np_%02d.png`) when Hub-managed, or signed-in `FaberOnlineLite.dll` on-demand streaming (`fl_loader_get_cosmetic_png()`) standalone, rendering a clean neutral local frame when offline or signed out. Decoded centralized `emblems_{fg,bg}_atlas.png` sheets with offline mask fallback, and wired `on_cosmetics_updated` cleanly via atomic render-thread invalidation (`firefight_hud_invalidate_cosmetics_cache()`, `firefight_stats_on_cosmetics_updated()`) so newly equipped PNGs and emblems appear immediately.

## FaberCE v3.0.0
- **FaberOnline Lite SDK Integration (`port/faberlite_sdk/`, `FaberOnlineLite.dll` ABI v1):** Replaced embedded WebView2 (`win32_webview.c` + `WebView2Loader.dll`) with FaberOnline's frozen `faber_lite_loader.{h,c}` shim and optional `FaberOnlineLite.dll` (`%LOCALAPPDATA%\FaberOnline\runtime\FaberOnlineLite.dll` or `<exe_dir>\FaberOnlineLite.dll`). Standalone installs work 100% locally offline with zero login nags, zero stalls, and zero background `halostats.cc` traffic when signed out; when launched under `FaberOnline.exe` (`HALO_FABERLIVE_OVERLAY=1`), `FaberOnlineLite.dll` stays dormant, duplicate corner nameplates & Emblem/Model profile subrows hide cleanly, and overlay hotkeys (`[Alt+F1]` / `[Shift+Tab]`) signal `Local\FaberOnline_OverlayGuide_<pid>` / `Local\FaberOnline_OverlayToggle_<pid>`.
- **Direct Standalone Boot (While Preserving `.yelo` & v2.28–v2.30.0 Features):** Removed the 3-card Launchpad/SPV3 mode switcher (`spv3_extractor.{h,c}`, `main_menu.launchpad.xml`) and OpenForge handoff bridge (`forge_item_map_studio`, `handoff.txt`, `exit(42)`). Standalone `FaberCE.exe` boots straight into FaberCE, shows `"F9: FABERONLINE"` only when `HALO_EXTERNAL_LAUNCHPAD=1`, keeps `F10` reserved strictly for screenshots, and preserves all OpenSauce `.yelo` support (`yelo_maps.c`, `spv3_coop.c`, `ce_lua.c`), v2.30.0 deduplicated binary `FXBP` Xbox Tag Pack, `[F7]` Live UI Editor, Edit Profile fixes, and scrollable Credits.
- **SharedForge `.ofpack` Support & MP Asset Guard (`port/shared_forge/`, `forge_runtime_tags.c`, `forge_network.c`, `forge_hooks.c`):** Added dual-path SharedForge vault resolution (`HALO_FORGE_SHARED_ROOT` / `../SharedForge` -> standalone `Faber_data/{packs,cached_tags,custom_tags}`), Zstandard-compressed `.ofpack` tag loading (`source_cache_id == 3`), `!FP:<csv>` multiplayer asset guard manifest broadcasts, solo campaign exclusion in MP Forge (`scenario_type == 0`), and `custom_maps` fallback lookup.
- **Scoreboard Nameplates, Profile Persistence, `O_BINARY` Fixes & Updater Gate (`game_engine.c`, `player_profile.{h,c}`, `player_ui.c`, `saved_game_files.c`, `xbox_files.c`, `xiso.{h,c}`, `updater.c`, `win32_posix.c`):** Added local-player nameplate backdrop + emblem + rank rendering in scoreboards, `player_profile_save_synchronous()` & `player_ui_sync_faberlive_profile()`, strict standalone map precedence (`HALO_DATA_ROOT` -> `<exe_dir>\maps\` -> `./maps` -> `GAME MAPS\` -> `assets/`), `O_BINARY` / `has_xbox_ui_map()` / `--forge-menu`, and `HALO_DISABLE_SELF_UPDATE=1` self-updater suppression.
- **Non-Destructive Directory Auto-Migrator (`port/linux/src/faber_migrator.{h,c}`):** Added boot-time `v1` -> `v2` layout migration (`Faber_data/layout_version.txt`, `Faber_data/migration_v2.log`) using atomic `MoveFileExA` + copy/size-verify/delete fallback, `DEDUP` for identical files, `*.pre_v2.bak` collision backups, strict protection of user `maps/`, `custom_maps/`, `mcc_maps/`, `saves/`, `config.toml`, and `HALO_DATA_ROOT`.
- **Streamed Cosmetics & Retired `halostats-web`:** Removed the 101+ bundled nameplate pack from release archives (cosmetics stream on demand into `%LOCALAPPDATA%\FaberOnline\cosmetics_cache\`) and deprecated `halostats-web/` in favor of `FaberOnline/web/faberlive/`.

## FaberCE v2.30.0
- **Deduplicated Compressed Binary Xbox Tag Pack (`forge_xbox_pack.c`, `forge_xbox_pack.h`, `forge_runtime_tags.c`):** Replaced the 2.81 GiB uncompressed duplicate Xbox donor cache (`Faber_data/cached_tags/xbox_cache/*.map`) with a globally deduplicated, indexed binary pack (`Faber_data/cached_tags/xbox_pack.idx` + `Faber_data/cached_tags/xbox_pack.bin`, ~200 MB — saving ~2.6+ GB of disk space). Packs every unique Forge/Firefight/Armor root tag and its transitive dependency closure once into self-contained zlib-level-1 mini-buffers, deduplicates bitmap pixel slices (zlib-1 compressed) and native Xbox ADPCM sound permutations (stored raw for zero-CPU audio loading) by `(FNV-1a-64, SHA-256, raw_size)`, and automatically cleans up legacy `xbox_cache/*.map` files after building/validating the pack.
- **Instant Xbox Pack Runtime Loading & 3D Spawn Palette Preview (`forge_runtime_tags.c`, `updater.c`, `loading_hologram.c`, `forge_hooks.c`):** Added O(1) pack index lookups + persistent binary stream reads (`load_native_xbox_tag_from_pack()`, `forge_preview_load_from_xbox_pack()`) so Forge tag previews and live tag spawning run faster without touching 150 MB `.map` files, switched ad-hoc donor decompression in `ensure_xbox_map_decompressed_cache()` to OpenCE's single rolling scratch file `z:\cache_donor.map`, fixed a mixed CRT `calloc` vs Halo `debug_free` crash in `loading_hologram_cache_begin()` (`loading_hologram.c`), guarded early `forge` console init before a scenario is loaded (`forge_hooks.c`), updated `forge_reset_stock_tags_only()` to rebuild the pack cleanly, and excluded `Faber_data/cached_tags/xbox_pack.*` from auto-updater overwrites (`updater.c`).

## FaberCE v2.29.0
- **Exhaustive Source Code & Transitive Attribution Audit (`CREDITS.MD`, `AUTHORS.md`, `tools/windows_build.py`):** Audited all inherited engine codebases, forks, shaders, SDKs, build tools, fonts, audio, and all 22 `port/third_party/` libraries — tracing direct and transitive upstream chains (`Bungie Studios / hcex` -> `OpenCE`, `Gearbox Software` Halo PC/CE, `GulchCE / chestahh` shadows/lighting/MCC/UI, `OpenH1 / g0atbutt` audio DSP, `Chimera & Invader / SnowyMouse`, `OpenSauce / Kornman00`, DualSense 4-hop chain through `PeterRichardsonGolf` -> `chestahh` -> `Nielk1` -> `SDL3`, `WebView2`, `Lua 5.4.9`, `SMAA`, `GT7`, `FXAA / Lottes`, `Lucide` <- `Feather Icons / Cole Bemis`, `OpenCE-Regular` <- `Newtown / Roger White`, `Overpass`, `Gamepad Asset Pack / AL2009man`, `Kenney Input Prompts`, `Rose on Toast`, named OpenCE PR contributors, and `Mota-lev / SutlabSol` FaberCE additions). Staged missing MIT/acknowledgment notice files (`gt7_tone_mapping`, `kcp`, `musl-math`, `qrcodegen`, `smaa`, `stb`, `stb_vorbis`, `tomlc17`, `Newtown`, `Kenney`) into Windows builds.
- **In-Game Scrollable Credits & Attribution Viewer (`faber_credits.c`, `faber_credits.h`, `Settings -> ABOUT`, Launchpad `CREDITS`, console `credits`):** Added a Halo CE glass-styled scrollable Credits overlay featuring automatic scrolling, mouse-wheel & scrollbar-thumb dragging, keyboard (`Up`/`Down`/`W`/`S`/`PgUp`/`PgDn`/`Space`/`Esc`) and gamepad (`D-Pad`/`Left Stick`/`A`/`B`) controls, edge-faded clipped typography, and clickable `PAUSE`/`TOP`/`X` controls accessible from Launchpad **`CREDITS`**, **Settings -> `ABOUT`**, and the **`credits`** console command.

## FaberCE v2.28.3
- **Fixed `Edit Profile -> OK` Toggling Character Model Instead of Saving & Exiting (`menu_functions.c`):** Stopped `profile_choose()` in `PROFILE_STEP_EDIT_MENU` from falling back to `profile_list.edit_row` when the bottom `OK` button is focused (`focused_row(list) == NONE`), and wired `row == NONE` to save and sync the profile (`player_profile_save`, `player_ui_set_active_player_profile`, emblem & armor loadout sync, `profile_list_read(TRUE)`) and return cleanly to `PROFILE_STEP_SELECT`.

## FaberCE v2.28.2
- **Fixed Hidden Menu Items Disappearing Permanently After Save & Reopen (`halo_menus.h`, `menu_files.c`, `menu_tags.c`, `ui_widget.c`, `ui_live_editor.c`):** Stopped `menu_files.c` `apply_overrides()` from teleporting `hidden="true"` widgets and child slots to `(-2000, -2000)` (which moved them off-screen and overwrote their saved coordinates on subsequent edits). Added real `halo_menu_widget.hidden` -> `ui_widget_theme_hidden_mark()` -> `widget->visible = FALSE` runtime initialization while keeping original widget coordinates intact, rendered translucent crimson `[HIDDEN]` ghost boxes in `[F7]` UI Forge Mode so hidden widgets remain visible and selectable after saving/reloading, and updated the toggle button to show **`SHOW ITEM`** (highlighted gold) vs **`HIDE ITEM`**.

## FaberCE v2.28.1
- **Live `[F7]` PNG Preview Without Saving + Native `IMPORT PNG` / `EXPORT PNG` (`ui_live_editor.c`, `ui_widget.c`, `menu_files.c`, `menu_functions.c`, `sdl_platform.c`):** Importing a PNG into any menu widget or `faber_logo` now decodes and previews it live on screen immediately from memory (`halo_menus_art_register_bytes()`, `ui_widget_live_set_preview_png()`) without touching disk until you click `SAVE XML`, and works cleanly with `UNDO`/`Ctrl+Z`. Replaced the cramped `PNG` button with dedicated `IMPORT PNG` and `EXPORT PNG` actions (saving the currently displayed UI/menu artwork via `SDL_ShowSaveFileDialog`).
- **Unsaved-Changes Close Warning Modal (`ui_live_editor.c`):** Closing `[F7]` UI Forge Mode (via `DONE [F7]`, `[F7]`, or `[ESC]`) while un-saved edits or imported PNG previews exist now opens a centered confirmation dialog (`SAVE & EXIT`, `DISCARD`, `CANCEL`) so changes are never silently kept or lost.
- **Spacious 2-Row Editor Toolbar, Widescreen Wing Editing & Independent Backdrops (`ui_live_editor.c`, `ui_widget.c`):** Expanded the `[F7]` menu toolbar into two readable, hover-highlighted rows with non-squashed buttons and 4:3 safe-frame guides on widescreen, widened root `render_ui_widgets` clipping across widescreen side wings (`[-ui_extra, +ui_extra]`) so dragged text never disappears outside the center 640px area, exposed Settings `extended_description` panels (`profile_edit_extended_description`, help text, preview bitmaps) for live editing, and allowed dragging/resizing the root blue gradient backdrop independently of child widgets.
- **Map-Frame Bitmap Injection Fix (`menu_files.c`):** Ensured `menu_frame_ensure_png_dims()` populates valid PNG IHDR dimensions whenever a theme override injects a custom PNG onto a `map="..."` frame that originally omitted `width`/`height`.

## FaberCE v2.28.0
- **Categorized Editable Starter Theme Pack & `theme.toml` Asset Map (`ui_theme.c`, `menu_files.c`, `hud_hires.c`, `firefight_hud.c`, `forge_3d_mode.c`, `text_hires.c`, `sdl_platform.c`, `windows_build.py`):** Upgraded `EXPORT STARTER THEME PACK` and `CREATE NEW THEME` into a complete categorized art & typography kit (`01_logos_and_headers/`, `02_buttons_and_panels/`, `03_menu_screens_and_maps/`, `04_medals_skulls_and_icons/`, `05_hud/`, `06_social_drawer/`, `07_forge_ui/`, `08_fonts_and_cursor/`) mapped via documented `[bitmaps]`, `[titles]`, `[hud]`, `[social]`, `[forge]`, `[fonts]`, and `[cursor]` sections in `theme.toml` — without dumping raw `menus/ce/*.xml` copies so themes stay safe across FaberCE updates.
- **Automatic Legacy Theme Compatibility & Multi-Stage Safe Fallback (`menu_files.c`, `menu_tags.c`):** Changed stale/loose `ce/bitmaps.xml` and `ce/strings.xml` handling from full replacement to additive merge onto built-in PC menus, skipped byte-identical starter PNG overrides so `MAP STYLE` custom `ui.map` artwork is preserved, and added a 3-attempt recovery loop (`halo_menus_load_safe_fallback()`) so malformed or outdated theme XML falls back cleanly to embedded PC/Launchpad menus instead of dropping to Original Xbox.
- **`[F7]` Live UI Forge `ALIGN`, `SNAP`, & 64-Step `UNDO` (`ui_live_editor.c`, `ui_widget.c`, `ui_theme.c`, `sdl_platform.c`):** Added `ALIGN` (cycles `left` / `center` / `right` text justification saved to `menus/overrides.xml`), horizontal `SNAP` (Left / Center / Right screen snap), and 64-step `UNDO` (`Ctrl+Z` + toolbar `UNDO` button).
- **Theme Studio `01_`..`08_` & Manifest Preservation (`tools/ui_theme_studio/server.py`):** Expanded allowed upload categories to `01_logos_and_headers`..`08_fonts_and_cursor`, preserved `[cursor]`/`[fonts]`/`[bitmaps]`/`[titles]`/`[hud]`/`[social]`/`[forge]` `theme.toml` sections across metadata saves and clones, removed raw `ce/*.xml` dumps on default clones, and added `align`, `05_hud/hud_layout.xml`, and `08_fonts_and_cursor/fonts.json` support.
- **Settings Label Rename (`port_settings.py`, `main_menu.settings_select.player_setup.player_profile_edit*.xml`, `header_ui.png`):** Renamed the Settings menu row and banner from `UI` to `USER INTERFACE`.

## FaberCE v2.27.3
- **Fixed Original Xbox Launch Auto-Swapping Back to FaberCE (`menu_switch.c`):** Fixed `menu_switch_pc_for_map()` setting `read_at = config_changes()` before reading `menu_tags_pc_chosen()`, and updated `menu_switch_update()` to check whether `display.menus` itself actually changed (`chosen != prev_chosen`) so unrelated startup config updates (such as loading a player profile on boot) no longer cause Original Xbox mode to immediately switch back to PC/FaberCE menus.

## FaberCE v2.27.2
- **Fixed WebView2 Guide Blade Tab Routing (`win32_webview.c`):** Stopped `build_guide_script()` from returning early before routing on subsequent tab clicks / `NavigationCompleted`, added reliable view-activation polling against both legacy and updated HaloStats.cc builds (plus Service Record row lookup for `?player=`), and added instant zero-reload same-origin tab switching via `history.replaceState` + `window.__faberRoute`.
- **Self-Updater Defense-in-Depth (`updater.c`):** Added `Faber_data/cosmetics/` and `spv3/` to the preserved upgrade exclusions alongside `config.toml`, `saves/`, `Faber_data/saves/`, `Faber_data/themes/`, `Faber_data/webview_cache/`, and `Faber_data/hologram_cache/`.
- **HaloStats.cc Halo CE UI Restyle, FaberCE Showcase Page & Native Query Router (`halostats-web/`):** Restyled HaloStats.cc to match FaberCE's dark navy & `#2896FF` beveled Halo CE Social/Escape aesthetic, added `window.__halostatsRoute` / `?view=` / `?player=` deep-linking, and added the dedicated **FaberCE** download & feature showcase page (`viewFaberCE`).

## FaberCE v2.27.1
- **Nameplate Display & Corner Controls Moved to `Settings -> Social` (`port_settings.py`, `menu_functions.c`):** Added `NAMEPLATE:` (`display.nameplate_enabled` ON/OFF) and `NAMEPLATE CORNER:` (`display.nameplate_corner` `TOP RIGHT` / `TOP LEFT` / `BOTTOM LEFT` / `BOTTOM RIGHT`) directly into `Settings -> Social`, and removed the duplicate `Nameplate Display:` and `Nameplate Corner:` rows from `Customise Emblem` while keeping the `Nameplate:` card picker in `Customise Emblem`.

## FaberCE v2.27.0
- **New `Settings -> Social` Menu & Opt-Out Controls (`port_config.c`, `port_settings.py`, `ce_menus.py`, `faber_social.c`, `menu_functions.c`):** Added `social.enabled` (master opt-out that cuts all `halostats.cc` social heartbeats, polls, chat sends, invites, and social overlays when OFF), independent `stats.web_sync` (`STAT TRACKING`), `social.global_chat` (`SOCIAL CHAT`), and `social.main_menu_ui` (`MAIN MENU SOCIAL UI`, hides the main-menu `CHAT` button, `SOCIAL` edge tab, feed, and nameplate while keeping social features running).
- **Removed Main-Menu `[T]` Chat Shortcut (`faber_social.c`):** Chat on the main menu is now click-only via the `CHAT` button instead of unexpectedly capturing `T` keypresses.
- **Unified Native In-Game Social Chat (`network_chat.h`, `network_chat.c`, `faber_social.c`):** Removed the separate in-game `[U] CHAT` pill, floating social feed, and docked chat box; incoming and outgoing Global (`[G]`), Clan (`[C]`), and Friends (`[F]`) messages now appear directly inside the native fading Halo CE HUD chat feed across Multiplayer, Campaign, Firefight, and Forge. Press `[U]` in-game to open native chat on `[G] Global:`, press `[Tab]` to cycle channels, or prefix `/g `, `/c `, `/f ` from any chat line.
- **Direct `Model: Spartan` / `Model: Elite Major` Toggle & Armor Color Fix (`menu_chief.c`, `faber_armor.c`, `menu_functions.c`):** Fixed Spartan armor staying gold unless Visor Tint was changed by writing `primary_color` across all four change-color channels (`colors[0..3]`, matching stock Halo CE while preserving Red/Blue team colors in team Multiplayer). Replaced the temporary Armor Hall sub-screen row in Edit Profile with a direct `Model: Spartan` / `Model: Elite Major` toggle and synced profile colors across both `Settings -> Color` and `Edit Profile -> Change Colour`.
- **Theme `fonts/fonts.json` Backslash Unescape Fix (`text_hires.c`):** Unescaped JSON `\\` sequences when reading font tag overrides so custom `.ttf` mappings such as `"ui\\large_ui"` match and apply reliably.
- **Firefight Scoring, UI Reload Crash Fix, & Theme Reset (`campaign_score.c`, `firefight.c`, `ui_widget.c`, `main.c`, `ui_theme.c`):** Bundled the fixes awarding positive points for hostile UNSC units in Firefight, scrubbing dangling widget pointers to prevent crashes when reloading themes after `[F7]` image injection, and adding 1-click **CREATE NEW THEME** / **RESET UI TO DEFAULT** controls.

## FaberCE v2.26.1
- **SPV3 Weapon Pickup Icon Alignment (`source/interface/hud_messaging.c`):** When halving unclipped `>= 128px`-wide Custom Edition / SPV3 interface pickup bitmaps (`pickup_icons_v5`) inside `render_state_bitmap()`, shift `point.y` up by `(short)(bitmap->height * bitmap_scale * 0.5f + 0.5f)` so weapon icons center cleanly on the pickup prompt line instead of sitting too low.
- **SPV3 `cheat_all_weapons` Bluescreen Crash Fix (`source/game/cheats.c`, `source/camera/dead_camera.c`):** Added `spv3_cheat_weapon_skip()` gated by `custom_edition_cache_spv3_loaded()` to skip SPV3 anti-cheat trap, dummy, vehicle, sprint, and cinematic `weap` tags (`cheat_all_weapons`, `empty_weapon_*`, `a_crash`, `\crash`, `\suicide\`, etc.), guarded null `globals`, and added `dead_camera_point_valid()` / `dead_camera_sanitize_point()` bounds checks (`±5000.f` and finite) in `dead_camera_new()` / `dead_camera_update()`.
- **Config Log-Spam Polish (`port/linux/src/port_config.c`):** Restored the `debug.show_resolution` setting entry (`HALO_SHOW_RESOLUTION`) so `source/main/main.c` no longer logs `settings: no such setting debug.show_resolution` every frame on Windows.

## FaberCE v2.26.0
- Integrated the 5-stage **3-Card Launchpad & OpenSauce / Lua / SPV3 Suite** (`OpenCE-Launcher` parity on `testing`, branded **`FABERCE`**):
  - **PR1 — 3-Card Interactive Launchpad (`launchpad_art.c`, `launchpad_pre.c`, `launchpad_mode.c`):** Added 1:1 Launchpad title selector (`1. ORIGINAL XBOX -> 2. FABERCE -> 3. HALO SPV3`) with `display.startup_screen` (`launchpad`, `xbox`, `faberce`, `opence`, `spv3`), content setup & `.iso`/SPV3 importer, `[F6]` Return-to-Launchpad (keeping `[F9]` exclusive to the FaberCE Guide Blade), and clean chrome isolation so FaberCE/SPV3 frames never bleed between modes.
  - **PR2 — Native OpenSauce (`.yelo`) Loader & Runtime (`yelo_maps.c`, `opensauce_hs.c`, `opensauce_bsp_sets.c`, `opensauce_transforms.c`, `custom_edition_cache.c`):** Added `.yelo` 64 MiB tag cache backing (scoped strictly to `.yelo` maps so FaberCE Forge `.map` exports remain 22 MB / 23 MB compatible), virtual resource extent tokens (`COMBINED_TOKEN_BASE`), 38 `os_*` HS functions, and Yelo singleplayer/multiplayer browser integration alongside FaberCE's Forge Maps.
  - **PR3 — Sandboxed Dual Lua 5.4.9 Runtime (`ce_lua.c`, `ce_lua_vmem.c`, `port/third_party/lua54`):** Embedded sandboxed Lua 5.4.9 (`LUA_COMPAT_5_3`, 16 MiB per-VM cap, 250k instruction watchdog, no filesystem/FFI escapes) and the virtual-address Chimera compatibility layer.
  - **PR4 — SPV3 Campaign Co-op, Firefight & Native Menu Wiring (`spv3_coop.c`, `spv3_maps.c`, `menu_tags.c`, `menu_functions.c`, `game_engine.c`, `mcc_loading.c`):** Added 128-player SPV3 Co-op & Firefight networking (`_distributed_message_spv3_coop = 108`, `_distributed_message_spv3_coop_request = 109`), SPV3 Noble difficulty slot & scoreboard integration, and SPV3 menu artwork/previews alongside FaberCE's holographic loading screen, Live UI Studio (`[F7]`), WebView2 Guide Blade (`[F9]`), and Social Drawer (`[F10]`).
  - **PR5 — Native SPV3 Settings & Cross-Platform GLSL Post-Processing (`xgpu_post.c`, `xgpu_spv3_post.h`, `port_config.c`, `render.c`):** Added native SPV3 settings persistence (`[spv3]` in `config.toml`: Bloom, MXAO, DoF, Motion Blur, Lens Flare/Dirt, Visor, Film Grain, CAS Sharpening, Colorblind, Gamma, G-buffer, Depth Fade) and full-screen GLSL post-processing.

## FaberCE v2.25.1
- Fixed achievement unpinning (`firefight_stats.c`, `menu_functions.c`): `firefight_stats_toggle_pinned_achievement()` now unpins an already-pinned achievement by shifting remaining pinned slots left and setting trailing slots to `NONE` (`-1`), preserves `-1` in `PINNED:` profile loading, omits `-1` slots from JSON telemetry exports, dispatches async profile sync, and adds direct **`UNPIN`** buttons on Tab 0 (`OVERVIEW`) alongside hover/click **`UNPIN`** in Tab 4 (`ACHIEVEMENTS`).
- Strengthened background black dimming (`0xF202060EUL` -> `0x7802060EUL`) behind the WebView2 Guide Blade / Leaderboards & `[F10]` Social Drawer (`firefight_hud.c`) plus injected Halo CE panel & button CSS inside `win32_webview.c`.
- Added a full-screen Social-style black cover (`0xE4020710UL`), opaque `0xF6040C18UL` panel backing, legacy XML control hiding (`service_record_update`), and consistent Halo CE `firefight_draw_social_box` / `firefight_draw_social_button` / `firefight_draw_social_pill` styling across all Service Record Dossier tabs & buttons and the Remote Player Inspection modal (`menu_functions.c`).

## FaberCE v2.25.0
- Added the **Xbox 360–Style Halo CE In-Game WebView2 Guide Blade** (`port/windows/src/win32_webview.c`, `port/linux/game/faber_guide.c`): opens https://halostats.cc directly inside the game window over Microsoft Edge WebView2 (`WebView2Loader.dll` running out-of-process to protect FaberCE's 32-bit `0x80000000` contiguous memory window) with automatic fallback to desktop browser launch (`platform_open_web_overlay()`) if the WebView2 runtime is unavailable.
- Styled the Guide Blade chrome and injected live HaloStats CSS/routing scripts (`--faber-accent`, `--faber-panel`, `--faber-bot`) with 5 tabs (`MY PROFILE`, `LEADERBOARDS`, `CHALLENGES`, `EVENTS`, `COMMS`), `[F9]` / `[Shift]+[Tab]` / `[Escape]` hotkeys, a client-safe `guide` console command, Header navigation (`<`, `R`, `WEB`, `SOCIAL`, `X`), and full-screen click-outside dismissal.
- Added **Directional Edge-to-Transparent Gradient Dimming** (`firefight_draw_edge_gradient_dim()`) paired with background input lock (`xinput_sdl.c` & `ui_widget.c`) for both the `[F10]` Social Drawer and the Faber Guide Blade, plus a **`GUIDE`** header button inside the Social Drawer and **`HALOSTATS`** WebView button on the Remote Player Inspection modal (`menu_functions.c`).
- Bundled `WebView2Loader.dll` and `WebView2-LICENSE.txt` in `FaberCE-windows-release.zip` and preserved `Faber_data/webview_cache/` across self-updates (`updater.c`).

## FaberCE v2.24.5
- Fixed Firefight scoring awarding negative ally-kill points when fighting hostile UNSC Marines/ODSTs (`campaign_score.c`, `firefight.c`, `firefight_generators.c`): added `firefight_team_is_hostile_to_players()` and `firefight_is_tracked_enemy_unit()` so hostile UNSC units convert negative campaign ally table values into positive enemy points, contribute properly to Firefight kills/medals/scaling, and can damage Firefight generators while friendly allies in Covenant waves remain penalized on betrayal.
- Fixed the crash when injecting a custom PNG (such as `main_menu/halo_logo`) via `[F7]` Live UI Forge Mode and reloading (`[F8]` / `SAVE XML` / `ui_theme_reload`) by scrubbing deleted/closed `widget_instance` pointers from `ui_mouse_targets[]` and `ui_live_editor` state (`ui_widget.c`, `ui_live_editor.c`), reordering `main_loop` so widgets/menu unload before `halo_menus_reload()` (`main.c`, plus deferring `halo_menus_reload()` while in-game), fixing `ui_mouse_scroll_row()` missing `return FALSE;`, and resetting PBO/row-length GL unpack state in `hud_hires.c`.
- Added 1-click **DEFAULT UI** / **RESET UI TO DEFAULT** and **NEW THEME** / **CREATE NEW THEME** actions (`ui_theme_reset_to_default()`, `ui_theme_create_new()`) across `[F7]` Live UI Forge Mode's bottom toolbar, `Settings -> UI`, and `ui_theme_reset` / `ui_theme_new` console commands so players can revert cleanly to default or start a fresh theme folder without losing existing saved themes.

## FaberCE v2.24.4
- Removed the Controls, Difficulty, and Current Level text readouts on the Select Profile card (`menu_functions.c`) and enlarged the 3D Spartan/Elite preview to full card size (`436, 108, 586, 396`) across both selection and editing.
- Updated the holographic loading backdrop (`loading_hologram_gl.c`) to a deeper traditional Halo blue with brighter lighter-blue dots popping clearly against it, and converted the bottom loading bar (`bake_loading_bar_assets.py`, `k_bar_frag`) to stretch full-width flush along the bottom edge with a black-to-dark-Halo-blue vertical fade and a clearly distinguishable slightly lighter dark-blue progress fill.

## FaberCE v2.24.3
- Spread Map BSP dot-matrix assembly across the full `[0.0, 1.0]` wave over ~85% of the loading duration (`3.4s` build + `0.6s` showcase on the 4-second floor) in `loading_hologram.c` and `loading_hologram_gl.c`.
- Redesigned the continuous holographic loading bar in Halo CE Pause/Objectives Menu UI styling (`#0A2649 -> #050D1C` navy backdrop, chamfered `#2896FF` outer housing, recessed dark inner gutter, and continuous Halo CE Menu Blue `#6BB8FF -> #2896FF -> #0B3980` glass fill) via `bake_loading_bar_assets.py` and `k_bar_frag`.
- Fixed missing Map Name and download status text during P2P and MCC map downloads (`map_share.c`, `mcc_share.c`, `loading_hologram_gl.c`, `text_hires.c`) by deferring label GL texture uploads out of `render_frame()`, resetting GL unpack state, moving legacy `_interface_font_terminal` checks below the hologram hook, and rendering download telemetry cleanly with `Overpass-900.ttf`.

## FaberCE v2.24.2
- Fixed tight-ink height and right-edge bounds in `text_hires_rasterize_banner()` (handling `OpenCE-Regular.ttf`'s positive `hhea.descent`) and added right-edge margin padding in `loading_hologram_gl.c` & `campaign_score.c` so bottom-right map titles and Campaign Scoring names/timers never clip.
- Fixed Campaign & Multiplayer Escape Pause Menu vertical alignment (`forge_hooks.c`) by centering the option list inside the safe interior between `pause_dialog_bkd` and `button_key_sm` rather than applying a fixed upward shift, preventing `RESUME GAME` from overlapping the top box border.
- Moved the in-game `[U] CHAT` pill (`faber_social.c`) downward from `y=70` to `y=104` (draw and click hit-test) so it sits cleanly below weapon ammo counters like the Assault Rifle magazine pips.
- Upgraded local Installation 04 Halo Ring hologram synthesis (`loading_hologram.c` v3 `.holo` cache) to decode `a10.map`'s `halo inner ring` and `halo outer ring` DXT1 bitmaps locally into outer Forerunner geometric hull plating patterns and 3D inward-rising inner mountains/continents & oceans, paired with a smooth two-stage inner-ring dive-in -> downloaded Map BSP zoom transition (`loading_hologram_gl.c`).

## FaberCE v2.24.1
- Fixed full-map BSP extraction in the Holographic Loading Screen by reading `compressed_vertex_data` (32-byte stride, matching the Halo CE/Xbox/MCC engine path) with 70% area + 30% edge/ridge sampling, switching to a clean single-direction 360° rotation (no spin-back), and setting `display.hologram_loading_seconds` default to a safer 4-second combined floor (MP/Co-Op skippable once loaded; SP/Forge full 4s).
- Styled the stepped blue loading bar and title typography closer to Halo CE using generated clean-room beveled bar assets (`port/assets/loading/`), embedded `OpenCE-Regular.ttf` (`OpenCE-OFL.txt` packaged cleanly), a tighter half-length right shelf flush with the map title, and local runtime `.holo` point-cloud caching in `Faber_data/hologram_cache/` (excluded from Git & releases).
- Integrated the Holographic screen across legacy loading, Map Downloading (`map_share.c` P2P & post-consent `mcc_share.c` Workshop/host downloads using close-up fly-arounds of Installation 04's Halo Ring extracted locally from `a10.map` + seamless transition into map loading), and Forge Xbox Tag Cache building (`BUILDING CACHE`, morphing BSP-to-BSP live as maps index).

## FaberCE v2.24.0
- Added a 3D Holographic BSP Dot-Matrix Loading Screen (OpenGL 3.3 Core / ES 3.0) across playable Campaign, Multiplayer, MCC Workshop, Custom Edition, and Forge maps, sampling geometry across all scenario BSPs on multi-BSP campaign levels and rendering an Xbox-inspired beveled blue progress bar with the map title (`display.hologram_loading`, `display.hologram_loading_seconds`, plus `hologram_preview` console command).
- Fixed custom PNG injection failures in `[F7]` Live UI Forge Mode caused by Xbox path macro translation (`platform_fopen_host`) with upfront PNG validation (`8-bit`, non-interlaced, `<= 8192px`), and added `[F7]` move/resize/tint/hide overlay editing for the main menu Nameplate (`menu_nameplate`) and Faber Logo (`faber_logo`) while keeping `social_tab` and `social_chat` fixed.
- Fixed the Sangheili Elite playable character death crash by pre-resolving Elite/SpecOps donor models on map load/loadout changes outside `render_frame()`, validating model buffers (`model_port_ready_for_render()`), persisting frame-lifetime armor color arrays, clamping bone indices, and mapping region permutations cleanly.
- Improved the `[F10]` Social drawer UX so inspecting a remote player's profile automatically minimizes the drawer and reopens it when you close the profile.

## FaberCE v2.23.1
- Fixed `[F7]`, `[F8]`, `[Escape]`, arrow nudge/resize, and `+/-` hotkeys for In-Engine Live UI Forge Mode using live SDL key polling (`platform_ui_editor_poll_keys()`), bypassing `XInputDebugGetKeystroke()` filtering while locking underlying menu/player controls during editing.
- Added 4-corner drag-to-resize handles (`TL`/`TR`/`BL`/`BR`), `Ctrl+Arrows` / `+/-` keyboard sizing, quick `BACKDROP` button, and real bitmap bound-fitting (`fit_bounds` + widescreen full-screen backdrop widening) in `ui_live_editor.c` and `ui_widget.c`.
- Added smooth 8-handle resizing without canvas rebuild mid-drag, recursive child menu layout display, and a dedicated **Backdrops & Art** tab in the Companion Visual Theme Studio (`tools/ui_theme_studio/`) for editing shared menu backdrops (`bitmaps/gradient`, `list_field`, `alert_bkd`, gamemode panels) and Unknown/Custom Map placeholders (`<override bitmap="..." frame="..." png="..."/>`).

## FaberCE v2.23.0
- Added full Client-Side UI & HUD Theme Customization (`Faber_data/themes/<id>/`) with `theme.toml`, `inherits` fallback layering, recursive menu XML/PNG `<override>` patches, `hud/hud_layout.xml` + custom HUD PNGs, `overlays/overlays.xml`, `social/*.png` + left/right social drawer alignment, `forge/forge_ui.xml`, `fonts/fonts.json` + `.ttf`, and `cursor/menu_cursor.png`.
- Added `Settings -> UI` controls (`UI THEME`, `FORCE HUD THEME`, `LIVE UI EDIT MODE [F7]`, `EXPORT STARTER THEME PACK`, `RELOAD ACTIVE THEME [F8]`) plus `ui_theme_reload`, `ui_theme_export`, and `ui_edit` console commands and external `.reload_trigger` hot reload.
- Added In-Engine Live UI Forge Mode (`[F7]` / `Shift+F7` in Forge) for interactive live dragging, resizing, recoloring, PNG swapping, element hiding, and direct XML saving across menus, HUD, overlays, and Forge.
- Added standalone Companion Visual Theme Studio (`tools/ui_theme_studio/` + `Launch_UI_Studio.bat`) staged in Windows builds and packages, protected `Faber_data/themes/` in the updater, and enabled flexible PNG color-type decoding (`png_decode_rgba_flexible`).

## FaberCE v2.22.0
- Fixed custom UI main menu maps breaking the 3D animated Spartan-II & Sangheili Elite showcase (`menu_chief.c` now checks `cache_files_loaded_scenario_type()` and loads after `mods_tags_loaded()` in `cache_files.c`).
- Deleted legacy 2D Spartan sprite fallback (`hd_spartan_data.h`, `bake_hd_spartan_asset.py`, `hd_spartan_mk5_source.jpg`, `firefight_draw_hd_spartan*`) and fixed the 5x duplicate `04. CHEST / TORSO` row bug on the Armor Hall Sangheili Elite tab (`menu_functions.c`).
- Fixed signed Chat & Heartbeat HTTP `401` errors caused by `headers[160]` truncation in `community_net.c` (expanded to `headers[1024]`), and added HTTP response status logging, error toasts, and immediate poll refresh in `faber_social.c`.
- Added Global `ONLINE` Players board (`online_players[]` in `halostats-web` + `ONLINE` tab in-game with `+ADD`) and persistent `ONLINE` / `AWAY` / `OFFLINE` presence status (`social.status` config, clickable status pill in the Social drawer, `/status` chat command, and live sync on `https://halostats.cc`).

## FaberCE v2.21.2

- **9-Slice / 3-Slice / Icon Atlas UV Fix (`firefight_hud.c`)**:
  - Replaced `draw_bitmap_in_rect()` (which ignored `bitmap_rect->x0/y0` and stamped top-left border pixels across interior slices) with direct UV-sliced `ff_draw_bitmap_uv()` (`rasterizer_psuedo_dynamic_screen_quad_draw`) in `ff_draw_9slice()`, `ff_draw_3slice()`, `ff_draw_3slice_v()`, and `firefight_draw_social_icon()`, eliminating the 3x3 blue cross-lines and doubled button caps.
- **Vertical Right-Edge `S O C I A L` Tab, Flush-Right Slide-Out Drawer & Widescreen Chat Text Fix (`bake_social_ui_assets.py`, `firefight_hud.c`, `faber_social.c`)**:
  - Baked left-rounded, flush-right Forge UI textures (`social_forge_drawer_right.png`, `social_forge_side_tab_normal.png`, `social_forge_side_tab_focus.png`) directly from the Halo CE Forge menu bitmaps.
  - Replaced the bottom-left Social button with an animated vertical center-justified `S O C I A L` slide-out handle and flush-right Social Roster drawer, while keeping `[T] CHAT` / `[U] CHAT` docked cleanly in the bottom-left corner.
  - Switched `faber_social_draw()` and `faber_social_handle_pointer()` to full-screen `[0 .. halo_screen_width()]` coordinates with explicit `clip_rect` bounds in `soc_draw_text()`, fixing the 16:9 negative-X text clipping that hid `[T] CHAT`.

## FaberCE v2.21.1

- **Forge Mode Menu Images & Fonts for Chat / Social UI (`tools/bake_social_ui_assets.py`, `firefight_hud.c`, `faber_social.c`)**:
  - Generated Chat & Social UI panels, channel tabs, pill inputs, and action buttons directly from the exact Halo CE / Forge Mode source PNGs (`objectives_left/center/right`, `pausebox_left/center/right`, `option_bkds_sm`, `text_button_background`) as crisp 9-slice and 3-slice `D3DFMT_A8R8G8B8` textures (`social_forge_*.png` & `faber_social_ui_data.h`).
  - Rebuilt [T]/[U] Chat and [F10] Social Roster rendering in `faber_social.c` to use `ui_theme_font(TRUE/FALSE)` (`ui\large_ui` / `ui\small_ui`) and `ui_theme_accent_color()` (`#2896FF`), preserving the compact panel footprint and updated pointer hitboxes.
- **Emblem Placement, Glow Removal & HD Quality Upgrade (`tools/bake_emblem_nameplate_assets.py`, `menu_functions.c`)**:
  - Switched Halo 3 emblem extraction to per-row blob seam splitting + 6x Lanczos UnsharpMask + crisp sigmoid AA, and upgraded Halo 4 extraction with per-row local background subtraction, neon chart-glow elimination, and optical centroid centering + inscribed radial scaling so all 164 multi-layer emblems sit cleanly inside beveled backgrounds.
  - Fixed `PROFILE_STEP_EMBLEM_GRID` header (`SELECT EMBLEM`), `fullscreen_glass` overlap suppression, live preview state sync, and right-card 84x84 showcase centering in `menu_functions.c`, synced 1:1 to `halostats.cc`.

## FaberCE v2.21.0

- **164 Multi-Layer Halo 3 & Halo 4 Emblems + Scrollable Emblem Picker (`tools/bake_emblem_nameplate_assets.py`, `halo_firefight.h`, `firefight_hud.c`, `firefight_stats.c`, `menu_functions.c`, `halostats-web/`)**:
  - Replaced the 32 hand-coded foreground emblems with **164 deduplicated multi-layer Halo 3 (47 unique classics) & Halo 4 (all 117 foregrounds)** extracted directly from the official Halo 3 and Halo 4 emblem sheets with primary, secondary (toggleable detail), and background alpha layers (`mcc_emblem_fg[164]` + `16x11` `1024x704` `emblems_fg_atlas.png`).
  - Expanded the in-game hardware emblem icon texture cache (`s_hw_icon_cache[128]`), unlocked all 164 Halo 3 & Halo 4 foreground emblems cleanly by default, and added a scrollable 4x5 **Visual Emblem Picker Grid** (`PROFILE_STEP_EMBLEM_GRID`) with `ALL (164)`, `HALO 3 (47)`, and `HALO 4 (117)` filter tabs plus live color/toggle previews accessible directly from Row 0 (`Emblem: <Name> >`).
  - Synchronized `halostats.cc` 1:1 with `164` emblems (`emblems_fg_atlas.png?v=2.21.0`) across the Directory, Service Records, and Header badge.

## FaberCE v2.20.2

- **Social & Multi-Channel Chat Fixes + Forge-Glass UI Redesign (`port/linux/game/faber_social.c`, `port/linux/src/port_config.c`)**:
  - Added `faber_social_is_main_menu()` (`_scenario_type_main_menu` & `cache_file_loaded_map_name()`) because Halo keeps `game_in_progress()` true on `ui.map`, fixing broken `[T]` hotkey opening, unresponsive bottom-left chat button, accidental map-browse chat triggers, and misplaced in-game tabs on the Main Menu.
  - Replaced the `F11` Global Chat conflict (SDL fullscreen toggle) with unbound **`[U]`** (`_key_u`) across menus and matches, while keeping `[T]` on menus.
  - Fixed the 16:9 107px pointer hitbox offset in `faber_social_handle_pointer()`, added single-press `Esc` / `[X]` / outside-click dismissal, and drained opening hotkeys so typing never starts with a stray `'t'`/`'u'`.
  - Redesigned the bottom-left buttons (`[T] CHAT` + `[F10] SOCIAL (N)`), open multi-channel chat panel, and Social Roster drawer using clean Forge UI translucent navy-cyan glass without double-boxed headers or bitmap icons.
- **Emblem Editor & Armor Hall Color Accuracy (`port/linux/game/menu_functions.c`)**:
  - Fixed `g_halo_color_names[18]` to match the canonical Halo CE 18-color table (`White`, `Black`, `Red`, `Blue`, `Gray`, `Yellow`, `Green`, `Pink`, `Purple`, `Cyan`, `Cobalt`, `Orange`, `Teal`, `Sage`, `Brown`, `Tan`, `Maroon`, `Salmon`) 1:1 with the renderer and `halostats.cc`, added live P/S/B color swatches in the Emblem Editor, and guarded Emblem arrow keys while typing in Social Chat.
- **GAMEMODE Menu Cleanup (`tools/port_settings.py`, `main_menu.multiplayer_type_select.xml`, `menu_tags.c`, `menu_functions.c`)**:
  - Removed `CREATION HUB` and `DEDICATED SERVER` entries, screens, assets (`header_creation_hub`, `header_dedi_server`, logos), and associated C handlers from the GAMEMODE menu while preserving `--server` CLI hosting and Forge Tag Options.

## FaberCE v2.20.1

- **Armor Hall 3D Showcase Polish (`port/linux/game/menu_chief.c`)**:
  - Fixed 16:9 / widescreen 3D preview viewport centering by shifting the render panel by `halo_screen_ui_offset_current()` and restoring the exact prior offset state.
  - Corrected SpecOps Elite donor model path (`characters\elite\elite_special\elite_special`) and calibrated full-body Sangheili camera framing.
  - Guarded `pose_blend_begin` with `pose_valid` so early rotation/weapon inputs never interpolate from uninitialized zero quaternions.
- **In-Game Social & Input Guard Sweep (`port/linux/game/faber_social.c`, `faber_social.h`, `port/forge/src/forge_hooks.c`, `port/linux/game/menu_functions.c`)**:
  - Wired `faber_social_update()` and `faber_social_draw(FALSE)` during active gameplay and fell back to `hud_get_font_index()` on multiplayer/campaign maps so `[F11]` multi-channel chat (`GLOBAL`/`CLAN`/`FRIENDS`/`IN-GAME`/`TEAM`) and `[F10]` roster render cleanly in matches.
  - Fixed the `network_chat_typing()` self-deadlock while typing in Social Chat, widened the 5-tab chat header bar to prevent tab/pill overlap, split the bottom-left status chip into Roster vs Chat click zones, and added `faber_social_handle_back()` + `faber_social_recently_closed_esc()` + typing guards so Escape and hotkeys never bleed into underlying menus or pause screens.

## FaberCE v2.20.0

- **3D Animated Armor Hall — Spartan & Sangheili Elite (`port/linux/game/menu_chief.c`, `menu_functions.c`)**:
  - Added real-time animated 3D model showcase rendering (`_render_model_menu_bit`) for both **Spartan-II** (`characters\cyborg\cyborg`) and **Sangheili Elite** (`characters\elite\elite` & `characters\elite\elite special`) with live region permutations (Minor, Major, Zealot/Commander, SpecOps, Custom), primary/secondary/visor/plasma tinting, interactive mouse-drag & right-stick rotation, held UNSC/Covenant weapons (including Energy Sword), and `[R]` / button weapon cycling.
- **Halo 3-Style Multi-Layer Emblems & 24 Synchronized Country Flags (`tools/bake_emblem_nameplate_assets.py`, `firefight_hud.c`, `firefight_stats.c`, `menu_functions.c`, `halostats-web/`)**:
  - Redesigned all 32 emblem foregrounds and 16 backgrounds with authentic Halo 3-style beveled silhouettes and a true toggleable Secondary layer, synchronized 1:1 with `halostats.cc`.
  - Fixed country flag name/image misalignment across in-game menus and `halostats.cc` and expanded country flag nameplates from 12 to **24 countries** (`np_60..np_83`).
- **Social Roster & Multi-Channel Chat Overhaul (`port/linux/game/faber_social.c`, `firefight_hud.c`, `network_chat.c`, `halostats-web/functions/api/social.js`)**:
  - Replaced legacy chrome with a sleek Halo CE / Forge translucent navy-cyan UI, fixed the `real_argb_color` red-text initializer bug, and positioned the Roster drawer cleanly below the `FABER` logo and nameplate.
  - Added filterable multi-channel chat (`GLOBAL`, `CLAN`, `FRIENDS`, plus `IN-GAME` and `TEAM` when in a match) accessible both on menus (`[T]`) and in-game (`[F11]`) with a non-intrusive fading feed preview and clan-tag room support.
- **Tag Cache 3D Preview Fixes (`port/forge/src/forge_runtime_tags.c`, `port/linux/game/tag_injector.c`)**:
  - Removed the double rest-pose bone transformation causing floating Pelican parts and misaligned Scorpion/vehicle/weapon/door sub-meshes, fixed `model_node` parent-index offset reading (`+36`), supported triangle lists & stripped-part filtering, and appended mounted `unit.weapons[]` models at their host markers so turrets and attached cannons preview intact.
- **Standalone Release Packaging (`README.md`)**:
  - Retired legacy Drop-In packaging documentation in favor of the standalone `FaberCE-windows-release.zip` distribution.

## FaberCE v2.19.0

- **HaloStats.cc v2.19.0 Positive-Progression Redesign & Zero-Account Ed25519 Auth (`halostats-web/`)**:
  - Redesigned `halostats.cc` with a clean Halo CE titanium/navy palette, 5-link single-row header, Directory with Firefight / Campaign / Social Playlists / Custom & Fun sandbox / Peer-Attested Ranked tabs, per-gametype objective columns (`CTF` captures/returns, `Oddball` hold time, `KOTH` hill time, `Race` laps), and 6-tab Full-View Service Record.
  - Removed all public K/D ratios and death counts from public API responses (`stripPublicCombatStats`) and remote inspection (`buildRemoteProfile`); authenticated profile owners can privately toggle their separated **Firefight / Social MP / Ranked MP** K/D breakdown.
  - Added deterministic Ed25519 profile keys (`ed25519:<64-hex>`), passwordless Ed25519 challenge login (`ed25519_challenge` / `ed25519_login`), monotonic `reset_epoch` protection, scoped stat reset (`reset_stats`), directory visibility (`public` / `unlisted` / `private`), and online record deletion (`delete_profile`).
- **In-Game 3-Way K/D Split, Custom/Meme Quarantine & Objective Capture (`port/linux/game/firefight_stats.c`, `menu_functions.c`)**:
  - Separated Firefight PvE K/D (`ff_*`), Social MP K/D (`mp_*`), and Ranked MP K/D (`ranked_*`) cleanly across Classic Service Record views and the Full Dossier Tab 0 (3 side-by-side color-coded cards), removing the `total_kills` fallback in Social MP.
  - Quarantined Custom/Meme/Zombies/Forge matches strictly into `g_custom_social_stats`, extracted real CTF/Oddball/KOTH/Race objective telemetry from engine `multiplayer_statistics`, honored `stats.web_sync` in `dispatch_telemetry_post_async`, and added one-click `COPY KEY` and `RESET STATS` actions to the Dossier.
- **Baked Social Menu & Dossier UI Textures (`tools/bake_social_ui_assets.py`, `firefight_hud.c`, `faber_social.c`)**:
  - Baked chamfered 9-slice titanium panel chrome, 3-slice gold/cyan brushed headers, and a 4x-supersampled 16-icon atlas into `port/linux/game/faber_social_ui_data.h` with `D3DFMT_A8R8G8B8` hardware rendering across the 248px Social Roster Drawer, Chat panel, Invite toast, Dossier, and Remote Profile modal.

## FaberCE v2.18.2

- **Upstream OpenCE Sync (`OpenCommunityEdition/OpenCE` `main` `cda675c8`, 143 commits)**:
  - Merged latest OpenCE `main` (`cda675c8`) cleanly into `testing`, bringing the Multiplayer Talking Timer & voice assets (`Rose on Toast`, CC BY 4.0), DualSense adaptive trigger & lightbar support, PC/Xbox main menu switcher (`#830`) & new-profile crash fix (`#831`), modern dynamic lighting & shadow improvements, unified Xbox ADPCM/PNG/streaming SHA-256 helpers, unified `network_host_policy`, and compressed map sharing / harness updates while preserving all FaberCE Forge, Firefight, Armor/Nameplates, and HaloStats features.

## FaberCE v2.18.1

- **Upstream OpenCE Sync (`OpenCommunityEdition/OpenCE` `main` `f31a6545`, PR #833)**:
  - Synced `testing` cleanly past Build 435 (`c6855d9c`) to latest OpenCE `main` (`f31a6545`, bringing Android `clock_gettime` vDSO syscall routing in `port/android/host/host_syscall.c`).
- **Bug Sweep & Compiler Warning Cleanup (`firefight_stats.c`, `menu_tags.c`, `menu_functions.c`, `faber_events.c`, `faber_social.c`, `faber_armor.c`, Forge modules)**:
  - Fixed a critical argument-order swap in `firefight_stats_record_multiplayer_match_end()` calling `record_recent_match_entry_ext()` where `score` (`long`) was passed into a `char const *mod_tags` parameter.
  - Fixed undefined behavior in `menu_tags.c` where `is_opence_accent_color()` (taking `char const *`) was called with `&build.map_accent_color` (`real_argb_color *`), replacing it with `is_opence_accent_rgb(r, g, b)`.
  - Added the missing `real campaign_score_difficulty_multiplier_for(short difficulty)` prototype in `campaign_score.h` so callers do not read a float return as `int` (`wasm32` & C ABI safety).
  - Increased `/api/events` buffer sizing in `faber_events.c` (`16384` -> `32768`) and validated `"events"` JSON presence before overwriting `events_cache.json`.
  - Fixed remaining missing prototypes, implicit declarations, const-discards, unused global `s_cached_cyborg_model`, and subobject brace warnings across `faber_social.c`, `faber_armor.c`, `firefight_hud.c`, `hud_hires_tags.c`, `tag_injector.c`, `custom_edition_bitmaps.c`, `forge_hooks.c`, `forge_3d_mode.c`, and `forge_runtime_tags.c`.

## FaberCE v2.18.0

- **End-to-End Anti-Spoofing & Competitive Integrity (`port/linux/game/firefight_stats.c`, `port/linux/game/faber_social.c`)**:
  - Added pure-C89 SHA-256 and HMAC-SHA256 request signing (`X-Faber-Player`, `X-Faber-Ts`, `X-Faber-Enroll`, `X-Faber-Sig`) across all `/api/stats` and `/api/social` game client POSTs (`firefight_stats_build_signed_headers`).
  - Sealed local `firefight_records.txt` save files with an HMAC-SHA256 `SIG:` line (resetting competitive stats if tampered while preserving cosmetics, and auto-migrating legacy unsigned files).
  - Enforced `session_is_tainted_for_competitive()` across Campaign, Firefight, and Multiplayer end-of-match and kill hooks when console/HaloScript cheats or Forge editing sessions are active.
  - Emitted host/client peer `match_attestation` records for ≥2-player Ranked Multiplayer matches.
- **Per-Gametype MP Tracking & Modified Gametype Telemetry (`port/linux/include/halo_firefight.h`, `port/linux/game/firefight_stats.c`)**:
  - Tracked per-gametype career stats across `slayer`, `ctf`, `oddball`, `koth`, `race`, `swat`, `infection`, and `gun_game` (`GT_STATS:`) alongside `CUSTOM_STATS:` for modified Social/Custom sessions (`Inf Nades`, `No Shields`, `Custom Loadout`, `Health %`, `Forge Session`, etc.), synced in telemetry `schema_version: 3`.
- **Expanded 96-Challenge Pool with Non-Repeating 4-Period Rotation (`port/linux/game/firefight_stats.c`)**:
  - Expanded `s_challenge_pool[]` to 96 unique Daily & Weekly challenges (16 per category bucket) with 128-bit completion bitsets and deterministic 4-period deck rotation (`select_active_challenge_indices`), syncing active challenges and lifetime totals (`g_total_challenges_completed`) to `halostats.cc`.
- **FaberCE Stats Website Overhaul (`halostats-web/`)**:
  - Restyled `halostats.cc` in the authentic Halo CE Escape-Menu aesthetic with **FaberCE** branding and `faber_logo.png`, unlocked all **72 nameplates** across Leaderboards, Service Records, Friends, Chat, and Header pills, added Social Gametype filters, Custom/Modded tables, Challenge Pool tracker, Social/Chat roster links, passwordless 6-digit code sign-in, D1 TOFU/HMAC signature verification, PBKDF2 web password hashing, and server-side achievement & Ranked attestation enforcement.

## FaberCE v2.17.1

- **Campaign Trigger Volumes, Scripts & Cinematics Fix (`port/forge/src/forge_hooks.c`)**:
  - Added `is_forge_session_widget()` so **Settings → Gameplay → Forge Settings** (`forge_settings*`, `forge_controls*`, `forge_ui_*`, `forge_selection_*`, `forge_radial_*`) no longer leaks `g_forge_session_enabled = 1`, which previously suppressed `hs_runtime_update()`, `cinematic_start()`, and `scenario_trigger_volume_test_object()` in Campaign missions such as *The Pillar of Autumn* (`a10`).
  - Cleared `g_forge_session_enabled` cleanly on `campaign menu continue` and Campaign `load_level_select_list` entry paths.
- **Dev Commands Modal & Forge HUD Polish (`port/forge/src/forge_3d_mode.c`, `port/forge/src/forge_hooks.c`)**:
  - Snapshotted keyboard/mouse state on the opening frame of the **Dev Commands (`F7`)** modal (`s_dev_modal_just_opened`) so `Enter` / click cannot misfire Row 0 on frame 1, widened the `[ENTER] RUN/TOGGLE` footer button pill (`148` → `172` px) and click rect to eliminate right-edge overflow, and reset `set_forge_hud_ui_scale(1.0f, 0.0f, 0.0f)` after drawing the Dev Commands modal and Radial Wheel.
  - Fixed `forge_request_map_preview_capture()` to use the active map name when `has_saved_map_once == 0` instead of defaulting to `forge_custom_arena`.
  - Enabled `[ / ]` Photo FOV adjustment, live camera FOV override, status toasts, and `hud_unit_set_hide_vitals()` symmetry in non-Forge local sessions, reset transient No-HUD / modal / Photo FOV state on map switch and main menu return, and guarded Forge / Dev hotkeys against `console_is_active()` and `orig_network_chat_typing()`.
- **Mantle Bridge Safety (`port/linux/game/mantle_bridge_game.c`)**:
  - Guarded `GET /mantle/capabilities` against a `NULL` `forge_version_string()` return in non-Windows builds.

## FaberCE v2.16.0

- **High-Resolution Mk V Spartan in Profile & Colour Menus**:
  - Baked the `512×1024` hardware-cached dynamically armor-tinted Mk V Spartan sprite (`port/linux/game/hd_spartan_data.h`, `firefight_draw_hd_spartan`) across **Select Profile**, **Edit Profile**, **Change Colour**, and standalone `color_edit` screens.
- **Dedicated `SELECT NAMEPLATE` Submenu & Emblem Preview Polish**:
  - Added the `PROFILE_STEP_NAMEPLATE` grid view with category filter pills (`ALL (56)`, `CORE (10)`, `PRESTIGE (6)`, `WEAPONS (40)`), a scrollable 2×5 nameplate grid, full mouse/keyboard/gamepad navigation (`menu_functions_handle_pointer`), live preview card, progress bar (`cur / target`), and full multi-line unlock instructions (`firefight_stats_nameplate_unlock_details`).
  - Widened `"LIVE EMBLEM PREVIEW"` in **Customise Emblem** to prevent right-edge `"W"` clipping.
- **Configurable Main Menu Nameplate Corners & Auto-Snapping `FABER` Logo**:
  - Added `Nameplate Display` (`display.nameplate_enabled`) and `Nameplate Corner` (`display.nameplate_corner`: `TOP RIGHT`, `TOP LEFT`, `BOTTOM LEFT`, `BOTTOM RIGHT`) in **Customise Emblem**; `FABER` sits neatly beneath the nameplate when Top-Right is active and snaps flush into the top-right corner whenever the nameplate is moved or toggled off.
- **Overhauled `SELECT PROFILE` & Bottom-Left Name Cleanup**:
  - Rendered each profile row inline with its Nameplate banner, Custom Emblem, MCC Career Rank, and Halo 3 Ranked icon (`firefight_draw_h3_ranked_icon`).
  - Removed all `main_menu/current_profile_name` bottom-left labels across menu screens (`port/assets/menus/ce/`).
- **Redesigned Scrollable `SKULLS` Menu & Deterministic 40-Skull Unlock System**:
  - Replaced the cramped text list with a scrollable 4×4 forehead-logo icon grid (`pc\skulls\icons`), category pills, top active/unlocked/score multiplier chips, and a right-hand showcase pedestal with full `EFFECT` & `"HOW TO UNLOCK"` progress readout (`campaign_score_skulls_multiplier_for_set`).
  - Enforced exact 1-to-1 unlock rules across all 40 skulls (`1 Starter + 10 50/50 Legendary Map spawns + 9 Super-Elite Carrier drops + 10 Firefight Sets + 10 Campaign/Combat Milestones`) plus the **HEADHUNTER** achievement (`_ach_skull_collector`, 50G).

## FaberCE v2.15.0

- **Full High-Resolution Custom `ui.map` Support (Xbox v5 & Custom Edition v609)**:
  - Raised the Xbox v5 main-menu cache size ceiling from 35 MB (`0x02300000`) to **128 MB (`0x08000000`)** in `source/cache/cache_files_windows.c` and `port/linux/game/ui_maps.c` with zero-initialized cache slot setup and actionable fallback logging (`source/main/main.c`) so large modded Xbox UI maps load cleanly without hitting a black screen.
  - Kept Custom Edition (v609) `ui.map` discovery uncapped (`_ui_map_kind_custom_edition`) with full support for 32-bit `A8R8G8B8` and `DXT5` textures up to `4096×4096`.
  - Added safe HD auto-scaling in `source/interface/ui_widget.c` (`>= 2×` widget bounds in both dimensions or `_bitmap_group_ui_fit_bounds_bit` opt-in) for both widget backgrounds and list/spinner headers & footers, while preserving 1:1 cropping on stock `<= 1.9×` POT-padded plates and small color swatches.
  - Preserved custom `ui.map` bitmaps & titles under `MAP STYLE` (`bitmap_prefers_map_style`, `menu_style_map_group`, `hud_hires_tags.c`) while honoring explicit PNG overrides placed in `<config>/menus/` (`halo_menus_art_is_disk_override`).
- **Source & Third-Party Attribution (`CREDITS.MD`)**:
  - Added root `CREDITS.MD` documenting 1:1 copied/adapted upstream codebases (including transitive chains through OpenCE and the Halo CE decompilation) and wired it into Windows release packaging (`tools/windows_build.py`).

## FaberCE v2.14.0

- **Attached Light Crash Fix & Tag Test Safeguard**:
  - Fixed `lights index #... is unused or changed` (`c0000005 @ 00000002`) when units with attached lights are deleted or respawned (`source/objects/object_lights.c`, `source/objects/objects.c`).
  - Skipped default bot spawning during Mantle CS Tag Test (`HALO_EDITOR_BRIDGE_PORT`) unless `HALO_BOTS` is set (`source/main/main.c`).
- **Profile, Settings & Main Menu UI Polish**:
  - Added the high-resolution Spartan character model preview (`color_right_pic`) to **Edit Profile** while keeping profile stats cleanly positioned.
  - Permanently hid legacy **Change Name** and **Change Colour** rows from **Settings** while preserving top-row rounded corners and description indices.
  - Moved the `FABER` logo off center and anchored it right-aligned beneath the top-right nameplate card (`menu_functions.c`).
- **Halo-Themed Emblems, Nameplates, Weapon Mastery & Dead-Center Alignment**:
  - Expanded Emblem Foregrounds to **32 Halo emblems**, Backgrounds to **16 beveled shapes**, and Nameplates to **56 cards** (10 Core + 6 60 FPS Animated Prestige + 40 Weapon Mastery tiers across Bronze 50 / Silver 100 / Gold 200 / Animated Platinum 500 kills).
  - Centered all 32 emblem foregrounds and all 30 MCC Career / Service Record rank icons inside their shields, and added unlock gating, live unlock progress, and persistent `WEAPON_KILLS:` telemetry.

## FaberCE v2.13.1

- **Bug Sweep & Polish**:
  - Excluded Red team players (`team_index == 1`) from Spartan living/total wipe counts in **Versus** and **AI Director** (when at least 1 Blue defender is present), allowed Versus Red Raiders to damage Firefight Generators, and authorized `!FFDIR:` network commands to Commander/host machines.
  - Enforced `[FirefightMapConfig]` channel filtering across wave, round, boss, generator-lost, and zone-entry triggers, wired `_ff_trig_cond_generator_lost` + alert audio cue on generator destruction, and reset `ff_trigger_count` cleanly before `[ForgeState]` reload.
  - Upgraded Requisition **Full Ammo & Grenades** to refill exact tag `rounds_total_maximum` / `rounds_loaded_maximum` and reset weapon heat/age, added a sliding 8-row REQ viewport supporting all 10 items (including 4 `[C]` custom weapons), added a live AI Director drop-target clearance/exclusion status bar, and guarded Firefight HUD hotkeys against pause menus, console, and in-game chat.
  - Replaced remaining hardcoded HUD blue accents with Dual-UI `ui_theme_accent_color()` / `FF_HUD_PANEL_EDGE`, added `[C]` Channel and `[P]` Value hotkeys inside the `[F8]` Firefight Builder Triggers tab, and resolved `-Wmissing-braces` and `-Wcomment` compiler warnings.

## FaberCE v2.13.0

- **Unified `Faber_data/` Storage & Loose Blam / `.ocetags` Importer (`forge_loose_tags.c`)**:
  - Consolidated runtime assets, caches, and user data under `Faber_data/` with automatic one-time migration and removal of the legacy `OpenCE Forge/` folder.
  - Added recursive loose Blam tag + `.ocetags` cache injection from `Faber_data/custom_tags/` with 3-layer dependency deduplication (Scenario / Base Cache -> `Faber_data/cached_tags/` -> Batch Dedup), resource `.map` extraction (`bitmaps.map` / `sounds.map` / `loc.map`), verified-only deletion, and 7-row **Tag Options** (**SYNC LOOSE TAGS**, **RESET LOOSE TAGS**, **RESET STOCK TAGS**, **RESET CUSTOM TAGS**).
- **Firefight Phase 2 + Sub-Modes & Forge Builder (`firefight*.c`, `forge_3d_mode.c`, `forge_cache_builder.c`)**:
  - Upgraded `game_variant_options` to v3 (`0x78`), expanded Firefight to **15 built-in profiles** (`Firefight` through `FF AI Director`), added Dual-UI HUD theming (`ui_theme_*()`), KOTH hills, Named HVT Bosses + HUD Boss Bar, 8 Dynamic Wave Twists, 6 Rotating Bonus Round styles, Kill-Streak Combo (`x1.0`–`x4.0`), 20s Straggler Rescue, 45s enemy vehicle salvage, auto `[C]` tag discovery, and a **7-Page Firefight Custom Gametype Editor**.
  - Added **Firefight Requisition** (REQ Credits + non-pausing terminal overlay + ODST Pelican & Orbital Strikes + `!FFREQ:` net sync), **Firefight Escalation** (14-tier Gun Game PvE + `[C]` Mix ladder), **Firefight Versus** (Red Raiders allied with wave AI), and **Firefight AI Director** (Threat Budget, 8-item spawn/20s Skull Trap palette, `12 wu` clearance + Exclusion Zones, `!FFDIR:` net sync).
  - Added the Forge **FIREFIGHT** radial category (`16` `'ffsp'` marker types, 9/11 sector wheels, `[F8]` 3-tab Firefight Builder Modal, dual FLG1 `[ForgeState]` persistence, and live Event Triggers).

## OpenCE : Faber v2.8.0

- **Forge UI 4-Corner Anchoring, Monitor HUD Polish & Radial Category Wheel**:
  - Added **Forge > Settings** (`forge.ui_position`, `forge.selection_mode`, `forge.radial_visibility`, `forge.radial_bind`) plus the **RADIAL WHEEL** bind row in **Settings > Controls Setup > FORGE** (`FORGE_BIND_RADIAL_HOLD`).
  - Hid Top-Right health & shield bars in 3D Monitor mode while keeping Bottom-Left motion tracker radar visible (`hud_unit_set_hide_vitals()`), moved Top-Right `FORGE` budget counter up cleanly (`y0 + 14`), and added zero-overlap 4-corner anchoring (`LEFT UPPER`, `LEFT LOWER`, `RIGHT UPPER`, `RIGHT LOWER`) across the Spawn Palette, Object Properties panel, and Radial Wheel.
  - Added Halo CE-styled 8-sector (MP) and 10-sector (SP/Firefight) radial category wheel (`tools/gen_forge_radial_assets.py` -> `port/forge/assets/ui/radial/`) with 128×128 icons, upright curved outer-arc labels, exclusive camera look-lock while held (`forge_radial_look_locked()`), and category-locked Spawn Palette opening.
- **Custom UI Asset & Corruption Fixes**:
  - Fixed Custom Edition `DeLa` linear/unswizzled copied bitmaps (`alert_bkd` / Escape-to-Quit box, `option_bkds`, `text_button_background`) in `custom_edition_bitmaps.c` and `menu_tags.c`.
  - Resolved `DeLa`-referenced renamed main menu logos (`build.map_logo_bitmap`) with aspect-fit placement across all `display.ui_style` settings, and ensured custom/map fonts render natively in `rasterizer_text.c`.
- **Mantle Editor Bridge (Protocol v1)**:
  - Added opt-in localhost-only (`127.0.0.1`) HTTP/1.1 bridge (`port/linux/src/mantle_bridge.c`, `port/linux/game/mantle_bridge_game.c`), 100% dormant unless `HALO_EDITOR_BRIDGE_PORT` (> 0) and `HALO_EDITOR_BRIDGE_TOKEN` are set, enforcing Bearer auth (`401`), `Origin` rejection (`403`), and online MP client lockout (`403 mp_remote_blocked`).
  - Implemented `HALO_BOOT_MAP` / `HALO_BOOT_SPAWN`, `GET /mantle/capabilities`, `POST /mantle/console` (up to 4096 bytes + captured output), `POST /mantle/map/reload` (in-process + pose/flycam restore), `GET/POST /mantle/camera`, live RGBA8888 GL texture hot-swap (`POST /mantle/bitmap/update`, `DELETE /mantle/bitmap/overrides` in `d3d8_gl.c`), bounds-checked `POST /mantle/tag/read` & `/tag/write` (`expectedBase64` `409`), `GET /mantle/telemetry`, and `POST /mantle/window`.

## OpenCE : Faber v2.7.1

### Bug Fixes & Polish
- Guard main-menu UI hot-reloads on `main_loop_iteration()` so changes made from an in-game pause menu stay queued until returning to the main menu, and close active UI widgets before tearing down menu tags.
- Persist the Xbox cache Slot 2 (`z:\cache002.map`) source level name (`z:\cache002.name`) across restarts so renamed Xbox UI maps never load a stale slot match and always invalidate cleanly.
- Normalize legacy/backslash/absolute/subfolder `display.ui_map` values (`ui_maps_normalize_id()`) on load and save without clobbering in-place aliasing (`raw == out`), and retry main-menu reload if saving on the UI screen with a custom UI map not yet active.
- Preserve scripted `debug.test_input` gamepad state in `forge_hooks.c:XInputGetState` when the window is unfocused or hidden.
- Isolate temporary heap CE bundle validation (`tag_validate_custom_edition_bundle_tags()`) from active global `tag_validate_globals` / `tag_validate_claims` state.
- Use weighted top-2 font selection in `menu_theme_sample()` when Map Style is active, and remove a redundant `virtual_keyboard_globals.keyboard = NULL;` assignment.

## OpenCE : Faber v2.7.0

- **Custom Xbox (`v5`) & Halo Custom Edition (`v609`) `ui.map` Selection & 2D Theming**:
  - Added strict-separated UI map discovery (`port/linux/game/ui_maps.h`, `ui_maps.c`) scanning Xbox `v5` main-menu caches from `maps/` (`DEFAULT (XBOX)`, uniquely named files such as `maps/ui_beta.map`) and Halo Custom Edition `v609` main-menu caches from `custom_maps/` (+ 1-level subfolders) and `paths.custom_edition` while rejecting OpenSauce-flag caches, wrong-folder maps, and Retail PC (`v7`) / MCC (`v13`) UI maps.
  - Registered `display.ui_map` (`""` default, `HALO_UI_MAP`) and `display.ui_style` (`"auto"` default / `"map"` / `"opence"`, `HALO_UI_STYLE`) in `port_config.c`, added **Settings > UI** (`UI MAP:`, `UI STYLE:`, live bottom path/format/missing-resource help text, `header_ui.png`), and added live main-menu hot-reload with safe Xbox Slot 2 cache replacement (`cache_files_windows.c`, `main.c`) and automatic fallback to stock `maps/ui.map` on failure.
  - Preserved 100% of OpenCE and FaberCE screens across custom Xbox and Custom Edition `ui.map` files with automatic 2D shell bitmap substitution, weighted menu accent color sampling, map font sampling / `rasterizer_text.c` High-Res Text integration, CE multiplayer gate bypass, temporary heap bundle extraction while a CE UI map is loaded (`custom_edition_cache.c`, `tag_validate.c`), and `test_ui_maps.py` regression coverage.

## OpenCE : Faber v2.6.1

- **`FaberCE.exe` Rename, Standalone Packaging & Isolated Auto-Updater**:
  - Renamed the Windows executable build output, PE `VERSIONINFO` (`port/windows/halo.rc`), and window/app title from `OpenCE - Faber.exe` / `halo.exe` to **`FaberCE.exe`** (`tools/windows_build.py`, `tools/ci_build.py`, `.github/workflows/build.yml`).
  - Updated `tools/windows_build.py` and `tools/ci_build.py` (with `--zip`) to emit a complete standalone Windows release (`FaberCE-windows-release.zip`) containing every companion OpenCE runtime file (`SDL3.dll`, `brokers.txt`, `masters.txt`, `init.txt.example`, `gametypes/*.toml`, `LICENSE.txt`, all third-party license notices including `jsmn-LICENSE.txt` and `zlib-LICENSE.txt`, `README.md`, `AUTHORS.md`) plus `FaberCE.exe` and `Faber_data/` without `halo.exe`.
  - Isolated and hardened `port/linux/src/updater.c` (`update.faber_repository` in `port_config.c`, `faber-update.partial/` staging, `faber-update-check.json`, `faber-update-old.txt` `.old` manifest cleanup, `10000`-stepped SemVer parsing in both `updater.c` and `tools/linux_build.py`, strict `FaberCE-windows-release.zip` selection skipping `-symbols`/`-debug`, mandatory `FaberCE.exe` archive gate, and protection for `halo.exe`, `config.toml`, `init.txt`, `maps/`, `custom_maps/`, `mcc_maps/`, `saves/`, `replays/`, and `Faber_data/` user data) with C/Python unit tests in `tools/test_faber_updater.py`.

## OpenCE : Faber v2.6.0

- **Map Sharing V2 In-Memory Transfer Compression**:
  - Added `network.map_share_compress` (default `true`, env `HALO_NET_MAP_SHARE_COMPRESS`) in `port_config.c` and added the `COMPRESS TRANSFERS:` toggle row to **Settings > Network Setup > Map Sharing** (`tools/port_settings.py`, `map_sharing.xml`).
  - Vendored upstream `zlib 1.3.2` deflate sources (`deflate.c`, `deflate.h`, `trees.c`, `trees.h`) into `port/third_party/zlib/` across Windows, Linux, Android, Web, and native test builds (`tools/test_zlib_deflate.py`), keeping zero edits to `source/` and zero changes to on-disk `.map` files.
  - Added **MCC Package Sharing V2** (`MCC_SHARE_OP_CAPS = 5`, `MCC_SHARE_OP_CHUNK_Z = 6`) in `mcc_share_session.h/.c` and `mcc_share.c` with 64 KiB Z-blocks (2048-byte fragments, window 8), per-block uncompressed fallback, automatic 500 ms V1 host fallback, unchanged wire struct sizes / network version `44`, strict zip-bomb/trailing-byte inflate checks, and 7 V2 regression cases + 2 negative controls in `tools/test_mcc_share.py`.
  - Added **Custom Edition (`MHS1`) P2P Map Sharing V2** (`_frame_capabilities = 10`, `_frame_block_compressed = 11`) in `port/linux/game/map_share.c` with per-tick CPU budget (at most 1 piece compressed per game frame), per-piece raw fallback, strict inflate + BLAKE2b verification, clean slot-reuse zeroing, and 6 V2 regression cases + 2 negative controls in `tools/harness/tests/test_map_share_compress.py`.

## OpenCE : Faber v2.5.3

- **Restore Vanilla OpenCE Memory & Checkpoint Compatibility**:
  - Removed Faber's 512 MB tag cache / 1 GB contiguous memory window / shifted `0xA0400000` game-state layout across `halo_port_capacity.h`, `platform.h`, `win32_memory_watch.c`, `xbox_memory.c`, `cache_files.c`, `cache_files_windows.c`, `cache_file_formats.h`, `cache_file_formats.c`, `custom_edition_cache.c`, `tag_schema.h`, `tag_schema_render.c`, `tag_validate.c`, and `tools/windows_build.py` (removing `/BASE:0x00400000` and `/DYNAMICBASE:NO`).
  - Restored vanilla OpenCE's 22 MB Xbox tag cache (`0x1600000`), 23 MB Custom Edition tag cache (`0x01700000`), 512 MB desktop contiguous window (`0x20000000` at `0x80000000`), and `HALO_PORT_GAME_STATE_BASE_ADDRESS = 0x81A00000` so baked maps and mid-mission campaign checkpoint saves remain interchangeable with vanilla OpenCE and OpenForge.
  - Replaced Forge's 512 MB BSP rebasing pass (`cb_rebase_ce_structure_bsps` / `cb_rebase_sbsp_schema_element`) with strict structure BSP bounds/overlap verification (`cb_verify_ce_structure_bsps`) inside the 23 MB Custom Edition window.

## OpenCE : Faber v2.5.2

- **Map Export & Overwrite Hardening**:
  - Blocked reserved Halo map/resource filenames (`bitmaps`, `sounds`, `loc`, `ui`, `forgeasset`, `cache*`, path traversal) and prevented Forge / Creation Hub exports from overwriting existing non-Faber `.map` files in `custom_maps/`.
  - Switched Forge map exports (`forge_cache_builder.c`) and Creation Hub map creation (`menu_functions.c`) to atomic `.tmp` writes with flush/commit before replacing the target `.map`.
  - Clamped Forge tag-instance table growth against the true lowest non-BSP base tag address, enforced strict post-rebase BSP vs. tag-data file/virtual separation checks, and added a pre-write bit-per-byte tag overlap & bounds verifier (`cb_verify_ce_export_integrity`) before disk write.

## OpenCE : Faber v2.5.1

- **Configuration & Release Fixes**:
  - Fixed Creation Hub **Live Tag Injection** and Campaign/Forge tag profile loading (`menu_functions.c`, `randomizer.c`) to use the registered `game.randomizer_tag_profile` setting instead of `randomizer.tag_profile`, eliminating every-frame missing-setting log spam and ensuring live injection toggles persist cleanly.
  - Registered missing `network.ranked` and `stats.api_url` settings in `port/linux/src/port_config.c` and updated `update.repository` default from `SutlabSol/OpenCE-Genesis` to `SutlabSol/OpenCE-Faber`.
  - Updated `README.md` with OpenCE `build-435` / Faber `v2.5.x` features and removed the old Paint Firing Range layout image (`docs/images/firing_range_layout.png`).

## OpenCE : Faber v2.5.0

- Synchronised with OpenCommunityEdition/OpenCE `build-435` (`c6855d9c`):
  - **Network Compatibility Range & Forge Isolation**: updated `HALO_PORT_NETWORK_VERSION` to `44` with `43–44` cross-play support (`HALO_PORT_NETWORK_VERSION_PLAYS`, `network.advertise_version`, `network.one_team_ends_game` / `server.one_team_ends_game`), updated `HALO_PORT_NETWORK_VERSION_PLAYS` in `forge_net_override.h` so `FORGE_NETWORK_VERSION` (`0x4631`) stays isolated to Forge sessions, and fixed server-browser public listing chat/sort parity (`P2P_LOBBY_SORT_DEDICATED`).
  - **MCC Sharing & Cross-Format Tag Injection**: enabled automatic MCC package offers under Map Sharing with local base-resource reuse while preserving bidirectional `MCC <-> Xbox / Custom Edition` Tag Injection (`tag_injector.c`, `tag_bundle.c`) and the 512 MB tag cache / 1 GB contiguous memory window.
  - **Menus & Custom Edition UI**: added in-game Choose Team support on Custom Edition maps (`pause.choose_team.xml`), Custom Edition map-authored pause/settings widget support, scrollable 9-row Server Setup menu (`server_settings_place_rows`) including Firefight scaling, Bots, and Scoring rows, and preserved PC (Custom Edition-style) UI registration (`menu_tags.c`).
  - **Co-Op, Rendering, Audio & Build**: integrated upstream co-op scripted BSP switch hold & stranded player rescue alongside Faber's BSP crossing queue, smooth vehicle-rider node interpolation (`carried_rider`), NPOT DXT Custom Edition bitmap support, expanded software mixer channel pools (`HALO_PORT_SOUND_VIRTUAL_CHANNELS` / `ACTUAL_CHANNELS`), and synchronized `OpenCE : Faber` `VERSIONINFO` resources (`port/windows/halo.rc`).

## OpenCE : Faber v2.4.2

- Menus: restored Faber's PC (Custom Edition-style) UI by registering the Controller Remapping event handlers (`port controller init`, `port controller close`, `port controller defaults`, `port controller save`, `port controller bind`, `port controller left`, `port controller right`, `port controller clear`, `port controller cancel`) and data input (`port controller update`) in `port/linux/game/menu_tags.c`.

## OpenCE : Faber v2.4.1

- Synchronised with OpenCommunityEdition/OpenCE `build-387` (`307a42ee`):
  - **Co-Op & Campaign Fixes**: co-op cutscenes play on dedicated servers with actor-watching fallback when the host camera stays at the world origin (`client_watch_cutscene`), campaign scripts can transition to the next level in a campaign via `map_name` (`main_script_map_name`), checkpoints are held while a skippable cutscene's skip checkpoint is taken, co-op nav points stop resending on dead or deleted objects and survive reverts, and AI actors are removed when a unit is marked dead without dying.
  - **First-Person Shield & Overshield Fixes**: added first-person arm shield flare (`display.viewmodel_shield`), capped final first-person shield displacement, and matched animated overshield colors to shield layers.
  - **MCC Resources, Diagnostics & Steam Workshop**: matched MCC resources by file offset when resource names are omitted from the map file, reported MCC conversion failures with their original tag paths, showed MCC map titles in public server listings and Workshop map publisher/author names in MCC map lists and lobbies, and increased host map-sharing upload rates up to 250 MB/s.

## OpenCE : Faber v2.4.0

- Synchronised with OpenCommunityEdition/OpenCE `build-359` (`1519c65f`): integrated full Halo 1 MCC (`version 13`) map support (`mcc_maps/`, Steam Workshop discovery and collections, MCC campaign manifests and mission progression, MCC package sharing, MCC HUD/glyph scaling, BC7/DXT/RGBA texture conversion, FSB4/XMA2/WAV/OGG audio decoding, and MCC script/syntax conversion) alongside all Faber systems (`FORGE_NETWORK_VERSION` `0x4630`, `HALO_PORT_NETWORK_VERSION` `43`).
- Bidirectional Cross-Format Tag Injection (MCC <-> Custom Edition <-> Xbox):
  - **Extract Tags from Any Map Format**: extended Creation Hub / Tag Injector (`tag_injector.c`, `mcc_cache.c`, `mcc_bitmaps.c`, `mcc_audio.c`, `mcc_tag_validate.c`) to discover and open Custom Edition (`custom_maps/`), Halo 1 MCC (`mcc_maps/` and Steam Workshop packages), and stock Xbox v5 (`maps/`) cache files, converting MCC models/bitmaps/sounds (`mcc_cache_bundle_open`, `mcc_bitmaps_bundle_prepare`, `mcc_audio_bundle_prepare`) and Xbox `'mode'`/swizzled-bitmap/ADPCM tags (`xbox_cache_bundle_open`) into portable `FABB` v2 tag bundles (`tag_bundle.c`) with 3D model and texture previews.
  - **Inject Tags into Any Map Format**: enabled Tag Injection, Forge Tag Vault bundles, Firing Range, and Skulls on loaded Xbox, Custom Edition, and MCC maps (`source/cache/cache_files.c`, `randomizer.c`, `tag_multiplayer.c`, `forge_runtime_tags.c`). Repaired degenerated/zeroed model tangents (`custom_edition_model_tangents_repair`), clamped out-of-range part node indices (`custom_edition_model_part_shaders_bound`), preserved Xbox/MCC multipurpose shader (`0x40`) and HUD meter (`0x20`) channel orders (`custom_edition_bitmaps.c`), forced `_bitmap_cached_bit` on injected bitmaps so `cache_file_read` routes through `tag_injector_read`, and rendered injected 480p weapon HUDs at native scale on MCC maps (`mcc_hud_draw.c`).

## OpenCE : Faber v2.3.6

- 512 MB Tag Cache Limit (Xbox & Custom Edition): raised `HALO_PORT_TAG_CACHE_SIZE` / `TAG_CACHE_SIZE` and `CUSTOM_EDITION_TAG_CACHE_BYTES` to `0x20000000` (512 MB), expanded the Xbox contiguous memory window (`PLATFORM_CONTIGUOUS_SIZE`) to 1 GB (`0x40000000`) with `HALO_PORT_GAME_STATE_BASE_ADDRESS` moved to `0xA0400000`, pinned the Windows PE image base to `0x00400000` with ASLR disabled (`/BASE:0x00400000`, `/DYNAMICBASE:NO`) so `0x40440000`–`0x60440000` remains free, added graceful 32 MB step-down reservation in `custom_edition_tag_cache_reserve()` (`halo_custom_edition_tag_cache_bytes()`), dynamically allocated the tag validation claim bitset (`tag_validate_claims`), scoped map-load `csmemset` calls to actual `tag_data_size` and BSP `file_size`, and added automatic Custom Edition structure BSP rebasing (`cb_rebase_ce_structure_bsps`) to the top of the 512 MB window on map export.
- Online Co-Op Custom Scenes, BSP Transitions & Spawning: prioritized scripted cameras (`director_camera_scripted`) over co-op spectating (`director_choose_camera_game`, `client_presentation_apply`, `coop_spectate_draw`) including custom scenes that activate `camera_control` without `cinematic_start`; hardened `client_watch_host_from_behind()` with strictly horizontal offsets, structure/scenery/machine line-of-sight collision and BSP leaf checks, and stale camera interpolation resets; queued valid host BSP trigger crossings while `players_coop_bsp_switch_ready()` waits for client synchronization, reset BSP state between games (`players_initialize_for_new_map`, `network_distributed_new_game`), and guarded failed BSP loads (`players_reconnect_to_structure_bsp`, `distributed_handle_structure_bsp`); validated co-op player placement (`players_coop_placement_valid`, `players_coop_teleport_validated`), retried safe teammate/checkpoint/ground spawn locations with a crowd-tolerant pass (`player_place_beside_teammate`, `players_coop_respawn_beside`), and discarded unplaced units (`players_coop_discard_unplaced_unit`) so failed placements retry cleanly.

## OpenCE : Faber v2.3.5

- Tag Caching & Donor Map Resolution: verified `Faber_data/cached_tags/xbox_cache/*.map` and `credits.md` on startup (`forge_ensure_local_tag_cache_built`) so decompressed Xbox donor caches are built when missing, added level-stem inference and `derelict` <-> `carousel` / `chillout` <-> `putput` stem aliases in `find_donor_map_stems_from_credits`, expanded `FORGE_MAX_DYNAMIC_TAGS` to `2048` and `FORGE_MAX_PHYS_ALLOCS` to `24576` with negative-cache eviction (`forge_evict_negative_dynamic_tag_cache`) on newly cached tags, populated stock Campaign (`a10..d40`) and Multiplayer (`beavercreek..wizard`) maps in **TAG OPTIONS -> ADD TAGS** (`forge_scan_add_tags_maps_by_kind`), and ensured **RESET STOCK TAGS** rebuilds the stock catalog.
- Forge 3D View Preview & Model Sanitization: rendered 3D Spawn Palette previews at world near-plane depth (`dist = 0.36f`) without `_render_model_first_person_bit` so world geometry never occludes preview items and transparent shaders (`schi`, `scex`, `sotr`, `sgla`, `spla`, `smet`) render properly, computed and cached true rest-pose vertex bounding spheres (`forge_get_model_true_bounds`) to center offset models in the preview, resolved `'actv'` AI Squad unit models (`+0x20u`), added a fallback 3D marker preview for model-less point lights, and sanitized runtime model LODs/regions (`sanitize_runtime_model_lod_and_regions`).

## OpenCE : Faber v2.3.4

- Self-Updater Build Number & Relaunch Fix: derived the local build number in `updater.c` directly from `FORGE_VERSION_STRING` (`forge_engine.h`) and registered `forge_engine.h` as a Ninja configure input in `tools/windows_build.py` so `HALO_BUILD_NUMBER` never lags behind `FORGE_VERSION_STRING` across incremental builds (fixing the `232` -> `233` endless update loop). Cleaned up `OpenCE - Faber.exe.old` on startup and ensured post-update relaunch starts `OpenCE - Faber.exe`.

## OpenCE : Faber v2.3.3

- Forge Dynamic Lighting & Light Fixture Lifecycle: fixed `_object_definition.attachments` runtime offset (`0x140`/`0x144`) in `patch_forge_device_and_light_tag_runtime`, kept attached `'ligh'` markers synchronized with moved objects (`lights_preprocess_scene`, `object_set_position`, `object_translate`), propagated transforms and deletions to secondary `creation_effect` dynamic-light scenery (`owner_object_index`), cleaned up `light_datum` instances (`light_delete_all_for_object`), and deleted orphaned attached particle systems (`particle_system_orphan`) and effects (`effect_update`) when objects are deleted.
- Forge Slot Reuse Cleanup: ensured `forge_3d_spawn_object_at_slot` deletes any existing live object on a reused slot before overwriting it.

## OpenCE : Faber v2.3.2

- Forge Session Continuity: prevented Forge sessions from ending when joiners leave and only one player remains (`game_engine_should_end_game`, `multiple_teams_alive`, `slayer_player_update`), disabled the 30-second dropped-item purge (`game_engine_update_purge`) and 90-second automatic vehicle home-respawn (`game_engine_update_vehicle_respawn`) in Forge sessions, and added automatic Forge variant detection (`L"Forge"` or `score_to_win == 0x3FFFFFFF`).
- Forge Map Saving & Custom Maps Discovery: resolved base map paths on joined clients and case-sensitive file systems via `platform_translate_path`, enabled `custom_edition_cache_present` and the Xbox cache decompressor (`cache_copy_initialize_read_data`) to load saved Xbox v5 `FLG1` Forge maps directly from `custom_maps/` (clamping `read_file_size` to the `FLG1` trailer offset at `+0x1E4`), and triggered `custom_edition_maps_look_again()` immediately after saving.
- Forge Map Load & Host Object Persistence: fixed a false map-transition reset on the first tick in-game (`menu_tags_loaded` / `network_chat_update`), replaced `global_scenario_get()` with `global_scenario_try_and_get()` in Forge hooks, and prevented network clients from loading local sidecar edits over the Host's authoritative state.
- Forge Multiplayer Object Sync: deterministically registered all default in-map scenery, machines, controls, and light fixtures at map load (`forge_init_map_scenario_entities`), preserved original scenario spawn/flag blocks across re-initializations, added `forge_3d_spawn_object_at_slot(forced_slot, ...)` and pending client scenery confirmation matching so Host and Client `live_idx` slots stay 1:1 aligned, and guarded `g_net_obj_live_index` with `forge_object_is_network_shared(group_tag)`.
- Forge Rejoin Spawn & Overhead Name Tags: cleared stale Monitor coordinates when a player leaves or spawns a fresh biped (`s_player_last_unit_index`) so rejoining players spawn at valid map spawn points, and locked remote Monitor players' hidden bipeds directly beneath their interpolated 3D Monitor orb (`rz - 0.65f`) on both Server and Client so overhead player name tags track smoothly without falling.
- Forge Custom Scenery LOD & Culling: enforced minimum `bounding_radius` (`1.5f`) and `render_bounding_radius` (`max(r * 4.0f, 8.0f)`), zeroed `super_low` LOD pixel cutoffs, backfilled missing `geometry_indices[0..4]` LODs across runtime cloning and cache baking, and clamped `level_of_detail_pixels` in `render_model` so custom scenery never vanishes at distance.

## OpenCE : Faber v2.3.1

- Menus: restored Faber's PC (Custom Edition-style) menus. v2.3.0 fell back to the Xbox menus because the new SERVER BROWSER settings screen (`network_setup.server_browser.xml`) was not listed in `port/assets/menus/menus.json`, so it was never embedded and the menus failed to load. The daily challenge and randomizer header art are now listed too.

## OpenCE : Faber v2.3.0

- Synchronised with OpenCommunityEdition/OpenCE Build 337 (`899219cc`) and `halo-ce-universal` Build 131 (`431e9ae2`).
- Network: updated `HALO_PORT_NETWORK_VERSION` to `41` (`FORGE_NETWORK_VERSION` `0x4629`), maintaining full cross-play and lobby wire-layout compatibility (`GAME_VARIANT_OPTIONS_OPENCE_SIZE` `0x2C`) with current OpenCE builds and servers while keeping Forge sessions isolated.
- Bots: integrated six skill levels (Recruit to Legendary) with updated combat and objective AI alongside Faber's adaptive bot scaling (`bots.scale_with_players`) and multiplayer lobby bot selector.
- Theater & Replays: integrated the new CINEMATIC replay camera, tripod free camera with zoom, D-pad scrubbing, seek bar playhead, and controller camera hints, while preserving Faber's Theater entry in the Multiplayer GAMEMODE menu and mouse-driven timeline bar.
- Profiles & Saved Games: integrated per-profile Controls Setup, Mouse Settings, and Gyro Aim storage and relocatable saved game support (`saved_game_relocate.c`).
- Menus & Gameplay: preserved all Faber features (Forge 3D Editor & runtime tag cache, Firefight, Creation Hub with Tag Editor, Tag Injector, and Firing Range, Dedicated Server Director, Ranks, Skulls, and Scoring) alongside upstream vote popups, Discord VPN verification, co-op checkpoint rewind, and rendering improvements.

## Build 131

- Saved games: a checkpoint or Save and Quit made on Android, Switch or PS5 is no longer lost between runs. The game's memory can land somewhere else each time it starts, and a save made with it elsewhere was refused; such saves now load, and so do saves made before this build. (thelinkin3000)
- Profiles: each player profile keeps its own Controls Setup, Mouse Settings and Gyro Aim, saved in its folder beside its saved games. Profiles start with the settings you had before, until you change them. In split screen on Switch and PS5, each player uses their own profile's gyro settings. (thelinkin3000)
- Profiles: on Switch and PS5, the profile settings no longer list Controls Setup and Mouse Settings, which are for keyboard and mouse; gamepads' BUTTON LAYOUT is in their place. (thelinkin3000)
- Replays: a new view, CINEMATIC, after the free camera (Y). It is the free camera with no controls: it starts behind the player and follows them, zooming in as they get farther away, and moves back behind them whenever a wall or scenery hides them for a moment, or at once as they respawn out of sight. (thelinkin3000)
- Replays: the free camera zooms in on the player you're watching about twice as far as before. (thelinkin3000)
- Replays: when a replay ends you're back in the Theater half a second later, instead of at the main menu four seconds later, and without the notice that the game's server couldn't be reached. Leaving a replay from its pause menu goes back to the Theater too. (thelinkin3000)

## Build 130

- Replays: the D-pad scrubs. A tap of left or right skips 10 seconds and taps add up; held, it slides a marker along the seek bar, and the playback catches up to it. (thelinkin3000)
- Replays: replays recorded on network versions 39 and 40 (Build 128 and earlier) play again. (thelinkin3000)
- Replays: the free camera is a tripod. It follows the player you're watching and zooms in on them until you move it. (thelinkin3000)
- Replays: D-pad Up switches the free camera between following the player and holding still, as R3 does; D-pad Down or L3 puts it back behind the player, following them. (thelinkin3000)
- Replays: with a controller, a second bar above the buttons shows the camera's controls: in the free camera, move, aim, track and follow player; in the behind view, zoom, orbit and reset. The north button in the pause menu (X on Switch, triangle on PS5) hides or shows the hints, and the choice is remembered. (thelinkin3000)
- Replays: on a touchscreen, the buttons sit in two rows and are pressed where they are drawn; they used to answer below themselves, near the seek bar. New UP, DOWN and PLAYER buttons on the right raise and lower the free camera and put it behind the player. (thelinkin3000)
- Replays: skipping ahead in a foggy part of a level (Chill Out) no longer crashes the game. (thelinkin3000)
- Replays: a recording shorter than 15 seconds is deleted as the game ends; the limit was 5 seconds. (thelinkin3000)
- Theater: deleting a replay works; it always said the replay could not be deleted. Short recordings are now really deleted, and replays uploaded from the replay page are kept. (thelinkin3000)
- Theater: on Switch and PS5, Y (square on PS5) deletes the chosen replay after asking and X (triangle on PS5) turns RECORD on or off; the bottom bar shows button hints, with RECORD showing ON or OFF. (thelinkin3000)
- Theater: the replay list no longer reads the SD card every frame, which kept the CPU busy while the screen was open. (thelinkin3000)
- Server browser: on Switch and PS5, X (triangle on PS5) refreshes, Y (square on PS5) opens the filters and the shoulder buttons change between all, dedicated and P2P games, from any row; the bottom bar shows button hints. (thelinkin3000)
- Server browser: the D-pad sorts the list. Left and right highlight a column; up sorts it A to Z or fewest first, as the column's arrow shows, and down sorts it the other way. The left stick still moves through the servers. (thelinkin3000)
- Mods: on Switch and PS5, A saves, X (triangle on PS5) turns the selected mod on or off, the shoulder buttons move it up or down and B cancels; the bottom bar shows button hints. (thelinkin3000)
- Select Profile: on Switch and PS5 the bottom bar shows button hints for SELECT, CREATE NEW, DELETE and BACK. (thelinkin3000)

Thanks to puginatux for helping design and test Theater mode.

## Build 129

- Network: this build plays with current OpenCE builds and servers (network version 41); it no longer plays with Build 128 or older. (thelinkin3000)
- Bots: six skill levels, from Recruit to Legendary, in the overlay menu's Difficulty and bots.skill; easy, normal, heroic and legendary keep their numbers. Each level now fights as a player of that level does: how soon it reacts, where it aims, how it paces the pistol and zooms the sniper, its blows, grenades, strafes, halts, jumps and crouches, when it retreats or closes in. Bots holding the hill, a flag or ball, or a vantage point stay put, and Infection zombies fight as before. (PeterRichardsonGolf's levels, ported to our bots by thelinkin3000)

### From OpenCE

- Votes: vote popups, end-of-game and map votes (with the map's picture), AFK kicks and co-op loading zone majorities; vote with the D-pad's left and right, and a host can set the share of votes needed. (MrBruh)
- Dedicated servers can refuse VPN addresses unless the player shows a Discord account linked under Settings > Network Setup > DISCORD ACCOUNT. (MrBruh)
- The host's notices show to the players whatever game.console_log says. (MrBruh)
- Co-op: a network checkpoint saves once one player is safe, a dedicated co-op game gets its settings, a public dedicated server counts as public for team wipes, hosts can choose to rewind to a checkpoint after a team wipe, and clients get the level's surfaces back after a revert. (MrBruh, Steve Rice)
- Players turn with their aim in every network game, and while in the air, whatever their own setting, so shots go where everyone sees them aimed. (MrBruh, Constantine Luke Matthew Bubar)
- Custom Edition maps with map protection load. (hispanorum)
- Split screen: ADD PLAYER is the Xbox's SELECT PROFILE screen, four players at once; quarter-screen menus are centred, and the pause menu's box and dim fit each player's screen. Custom Edition maps' own pause screens are laid out as the Xbox's. (bnunu)
- Text chat: half its size, scrolls back while you type, and stays in place when you die. (bnunu)
- Lobby: START NOW starts the match at once, and a dedicated server's director runs its countdown. (medic-code)
- Server browser: listings it cannot show no longer take queue places, and a host is not timed again right after a probe. (bnunu, medic-code)
- Android: the keyboard comes up when you type a name on the touchscreen. (Guven)
- Android: the carnage report has CONTINUE and LEAVE buttons on the touchscreen, and shows its A and B prompt with a controller connected. (Guven)
- Android (OpenGL): models and level geometry are drawn from GPU buffers of their own and uploads go into pooled buffers, which fixes long spikes on Snapdragon phones; the fixes are chosen by the phone's GPU family. (TwistedFlog, chestahh)
- Android: FRAME RATE LIMIT in Video Setup. SHOW FRAMES in Graphics draws the frame rate at the bottom right of a game, on every platform. (Kenneth Mosquera)
- Android: TONE CURVE in Extra Effects picks HDR's curve, Gran Turismo 7's among them. (bnunu)
- The high-res HUD's reticles and sniper zoom artwork are corrected. (chestahh)
- Particles are drawn only once their tick's update has run, and widescreen cinematics keep their video margins black. (Steve Rice)
- Collision tests skip the objects a shot's line misses on a cache of their bounds, and the high-res texture lookups go through a filter: less work each frame. (hkmodd)
- Mods can say their multipurpose maps are in the Xbox's channel order. (bnunu)
- display.stats_log writes a line a second to the log (frame rate, game mode, map, GPU and resolution) for bug reports. (JoshRob297)
- The debug camera's controller fly cam is kept, and it saves and loads the player's camera. (Guven, hispanorum)

## Build 128

- Gamepads: BUTTON LAYOUT, under Settings > Gamepads, has the button and stick layouts on a screen of their own, with a picture of your controller below them showing what each button does in the layout chosen. It changes as you pick another layout: the Xbox controller on PC, Android and the web, the DualSense on the PS5, the Pro Controller on the Switch, tinted blue as the original Xbox's pictures of its controller were. (thelinkin3000)
- Gamepads: Edit Profile's picture of Gamepads is your platform's controller, for every layout; the port's own layouts (Boxer to Recon) had no picture of their own. (thelinkin3000)
- Switch: the game no longer fails to start now and then with "cannot load the game image". (thelinkin3000)
- News: the main menu's NEWS shows the build's release notes from GitHub; on the Switch it said "No news in this build". (thelinkin3000)
- Voice chat: a controller's D-pad Down talks while held in a game, as D-pad Up opens the text chat; push to talk had no controller button unless you bound one. (thelinkin3000)
- Replays: skipping ahead with the d-pad's right holds the picture where you pressed it, not a dimmed frame with SKIPPING, and goes ten seconds on; the seek bar's playhead glows while it skips, with a mark where it is going. (thelinkin3000)
- Credits: AL2009man's Gamepad Asset Pack (MIT), the controller pictures; its license comes with each release. (thelinkin3000)

## Build 127

- Replays: you can watch through any player's eyes, not only your own; in a replay you recorded as a client, the other players' aim is smoothed between the host's updates and the top line says EYES (SMOOTHED). (thelinkin3000)
- Replays: the view through a player's eyes turns smoothly between the game's ticks and glides over the host's corrections instead of jumping. (thelinkin3000)
- Replays: the d-pad's right skips to the next 10-second mark at 50 times speed, holding a dimmed frame with SKIPPING and pausing the sound until it gets there, then plays on at normal speed. (thelinkin3000)
- Replays: a seek bar at the bottom of the screen shows where the replay is, with the time on its left and the replay's length on its right. (thelinkin3000)
- Replays: the free camera moves slowly with a slight tilt of the left stick, speeds up and stops smoothly, and the Switch's ZL and ZR raise and lower it in small steps when tapped. (thelinkin3000)
- Replays: the free camera no longer flickers into a wall when it flies against one. (thelinkin3000)
- Replays: L slows a replay down even when it is bound to push-to-talk. (thelinkin3000)
- Theater: RECORD says ON when replays are being recorded; it always said OFF. (thelinkin3000)
- Android (Vulkan) and Switch: a light's glow no longer shows or hides with another light's visibility. (thelinkin3000)

### From OpenCE

- Vehicles' headlights light again with Smooth Motion on: the Warthog's, the Ghost's and the Scorpion's went dark while their guns were idle. (Alastair)
- Parts of a level no longer flash out of view where a portal's corner lies on the view's edge. (PeterRichardsonGolf)
- Split screen: each player's window keeps its own fog. (PeterRichardsonGolf)
- The updater refuses a release with more files than it can install, instead of installing it partly. (PeterRichardsonGolf)

## Build 126

- Hotfix: Android: the touch controls' General settings scroll, so every one of them can be reached in portrait or on a short screen; the last ones were cut off, with no way to scroll to them. (thelinkin3000)
- Theater, below Multiplayer in the main menu: your replays, newest first, a row each with its map, when it was played and how long it lasted; A watches one, and RECORD, DELETE (press it twice) and BACK are under the list. Android also has EXPORT, which copies the replays out through the system's folder picker. (thelinkin3000)
- Replays: turn on RECORD in the Theater, or Record Replays in the overlay's System folder (network.record_replays), and every network game you play is recorded whole, from its first tick. A host records what everyone sees; a client records what its host sends it and its own input. Recordings under 5 seconds are not kept, and the newest 30 are (network.replays_kept, 0 keeps them all). (thelinkin3000)
- Watching a replay: Y changes the view, behind the player, through their eyes (with their arms and weapon), or a free camera. A watches the next player, X the one before. The free camera flies with the sticks and triggers, slides along walls, and follows the player until you move it; behind the player, the right stick orbits round them (R3 turns back with them) and the left stick zooms. (thelinkin3000)
- Watching a replay: the shoulder buttons play it faster (2, 4, 8 times) or slower (half, quarter, paused); the d-pad's left goes back to the last 10-second mark and its right on to the next; Back held shows the scores; B hides the text on the screen; Start pauses, and B in the pause menu leaves. A bar at the bottom shows the buttons as your controller's own: the Xbox's, the Switch's or the PS5's. (thelinkin3000)
- Watching a replay: you hear the game where the camera is, the announcer speaks to the player you are watching, and effects and particles are drawn as in the game. (thelinkin3000)
- Switch and PS5: while the Theater is open, a page on the local network (its QR code and address are in the Theater) lists the replays to download and takes replays uploaded from a phone or a computer; network.link_page = false turns it off, with Direct Link's. (thelinkin3000)
- A host can send every client every player on every tick, and every damage event, for the most detailed recordings and spectating (network.full_detail_to_clients, off by default). (thelinkin3000)
- Android: buttons at the edges of the screen, where the navigation bar is, press again: Android keeps its swipe areas there while the bars are hidden. Only a swipe that starts on no button is still left to Android. (thelinkin3000)
- Android: the cheat menu opens with three fingers or four, set in the touch controls' Options, General. (thelinkin3000)
- Android: Held buttons don't aim (Options, General; off by default): a finger that slides from a button holds it without turning the view. (thelinkin3000)
- Android: Edit buttons layout moves the Options button too, and its Save, Import and Export are in the middle of the screen. Reset puts Options back in its corner. (thelinkin3000)
- The server browser lists the games with the most players first; dedicated servers come first only when you choose to sort by them (network.browser_sort). (thelinkin3000)

### From OpenCE

- King of the Hill: MULTI-HILL (OFF, 2 to 5) puts that many hills in play at once, each with its own boundary and crown; standing on any of them scores, and with Moving Hill they all move together each minute. (s3anyboy)
- Capture the Flag: Kills Score adds a point for each kill (a team kill takes one away), with Kills per Capture setting what a capture is worth; it replaces the CTF/Slayer gametype. (s3anyboy)
- FORCE TEAM SPAWNS in Teamplay Options: in team games other than Capture the Flag, players spawn only at their own team's Capture the Flag spawn points, where the map has them. (s3anyboy)
- Co-op: a dead player always sees the cutscene while the level's scripts hold the camera, even when spectating a teammate in an AI-flown Pelican. (s3anyboy)
- A host checks a shot's line of sight from where it left when that is not the camera (a VR player's hand), as far as a hand can reach; network.fire_origins = false checks from the camera only. (Stefan Maier)
- Weapon lights, markers and scope ticks move with the picture between the game's ticks, another player's aim too, and the plasma pistol's charge meter does as well. (justinfilip)
- On a client, a vehicle nobody is driving moves smoothly from one of the host's updates to the next. (justinfilip, bnunu)
- Objects keep their lighting when more lights are on the screen than the renderer has room for. (Antimomentum)
- MATCH TIMER moved from Video Setup's Graphics to the Multiplayer HUD. (medic-code)
- The console no longer prints its messages on the screen by default (game.console_log = "important" brings back bans, cheaters and refused commands). (justinfilip)
- Settings screens: after backing out of a screen, the d-pad and the keys change the setting you return to again, not only the mouse. (bnunu)
- Dedicated servers: a setting too long for the web API to read is refused instead of being saved as empty, which could clear a pasted server password. (Alastair)

## Build 125

- Theater, below Multiplayer in the main menu: your replays, newest first, a row each with its map, when it was played and how long it lasted; A watches one, and RECORD, DELETE (press it twice) and BACK are under the list. Android also has EXPORT, which copies the replays out through the system's folder picker. (thelinkin3000)
- Replays: turn on RECORD in the Theater, or Record Replays in the overlay's System folder (network.record_replays), and every network game you play is recorded whole, from its first tick. A host records what everyone sees; a client records what its host sends it and its own input. Recordings under 5 seconds are not kept, and the newest 30 are (network.replays_kept, 0 keeps them all). (thelinkin3000)
- Watching a replay: Y changes the view, behind the player, through their eyes (with their arms and weapon), or a free camera. A watches the next player, X the one before. The free camera flies with the sticks and triggers, slides along walls, and follows the player until you move it; behind the player, the right stick orbits round them (R3 turns back with them) and the left stick zooms. (thelinkin3000)
- Watching a replay: the shoulder buttons play it faster (2, 4, 8 times) or slower (half, quarter, paused); the d-pad's left goes back to the last 10-second mark and its right on to the next; Back held shows the scores; B hides the text on the screen; Start pauses, and B in the pause menu leaves. A bar at the bottom shows the buttons as your controller's own: the Xbox's, the Switch's or the PS5's. (thelinkin3000)
- Watching a replay: you hear the game where the camera is, the announcer speaks to the player you are watching, and effects and particles are drawn as in the game. (thelinkin3000)
- Switch and PS5: while the Theater is open, a page on the local network (its QR code and address are in the Theater) lists the replays to download and takes replays uploaded from a phone or a computer; network.link_page = false turns it off, with Direct Link's. (thelinkin3000)
- A host can send every client every player on every tick, and every damage event, for the most detailed recordings and spectating (network.full_detail_to_clients, off by default). (thelinkin3000)
- Android: buttons at the edges of the screen, where the navigation bar is, press again: Android keeps its swipe areas there while the bars are hidden. Only a swipe that starts on no button is still left to Android. (thelinkin3000)
- Android: the cheat menu opens with three fingers or four, set in the touch controls' Options, General. (thelinkin3000)
- Android: Held buttons don't aim (Options, General; off by default): a finger that slides from a button holds it without turning the view. (thelinkin3000)
- Android: Edit buttons layout moves the Options button too, and its Save, Import and Export are in the middle of the screen. Reset puts Options back in its corner. (thelinkin3000)
- The server browser lists the games with the most players first; dedicated servers come first only when you choose to sort by them (network.browser_sort). (thelinkin3000)

### From OpenCE

- King of the Hill: MULTI-HILL (OFF, 2 to 5) puts that many hills in play at once, each with its own boundary and crown; standing on any of them scores, and with Moving Hill they all move together each minute. (s3anyboy)
- Capture the Flag: Kills Score adds a point for each kill (a team kill takes one away), with Kills per Capture setting what a capture is worth; it replaces the CTF/Slayer gametype. (s3anyboy)
- FORCE TEAM SPAWNS in Teamplay Options: in team games other than Capture the Flag, players spawn only at their own team's Capture the Flag spawn points, where the map has them. (s3anyboy)
- Co-op: a dead player always sees the cutscene while the level's scripts hold the camera, even when spectating a teammate in an AI-flown Pelican. (s3anyboy)
- A host checks a shot's line of sight from where it left when that is not the camera (a VR player's hand), as far as a hand can reach; network.fire_origins = false checks from the camera only. (Stefan Maier)
- Weapon lights, markers and scope ticks move with the picture between the game's ticks, another player's aim too, and the plasma pistol's charge meter does as well. (justinfilip)
- On a client, a vehicle nobody is driving moves smoothly from one of the host's updates to the next. (justinfilip, bnunu)
- Objects keep their lighting when more lights are on the screen than the renderer has room for. (Antimomentum)
- MATCH TIMER moved from Video Setup's Graphics to the Multiplayer HUD. (medic-code)
- The console no longer prints its messages on the screen by default (game.console_log = "important" brings back bans, cheaters and refused commands). (justinfilip)
- Settings screens: after backing out of a screen, the d-pad and the keys change the setting you return to again, not only the mouse. (bnunu)
- Dedicated servers: a setting too long for the web API to read is refused instead of being saved as empty, which could clear a pasted server password. (Alastair)

## Build 124

- The OpenCE overlay, on the Switch, the PS5 and Android: hold L and R (L1 and R1) and press the d-pad's down, or on Android tap the screen with three fingers, for a panel at the left of the screen with cheats, bots, the game's speed, the HUD, the camera and the renderer's switches, in the menus and in a game. While it is open the game gets none of your input, but it is not paused; game.overlay_menu = false stops the buttons from opening it. Its first entries are hardran3's OpenCE-Ultrahand and HaloDrones packages'. (thelinkin3000)
- The overlay's Bots folder adds and drops bots in a game in progress (on either team), and sets their difficulty, whether they take vehicles and their routes, at once. (thelinkin3000)
- Entries of your own in the overlay: a .toml file each (a command, a toggle or a choice) in the overlay folder beside maps/, its folders the overlay's folders, one of a built-in folder's name adding to it; a file that is not a whole entry shows in red. The README's "The OpenCE overlay" says how. (thelinkin3000)
- No cheats in multiplayer unless you are the host: in a game someone else hosts, the overlay refuses its cheats, as the console does. (thelinkin3000)
- Switch and PS5: display.xbox_buttons = true draws the Xbox controller's buttons in the menus, the game's prompts and the text instead of the console's own (the overlay's System folder has it too; it applies at the next restart). (thelinkin3000)
- Switch: the overlay replaces the Ultrahand overlay's command file: the game no longer reads /switch/.packages/halo/overlay/command.txt nor writes its result and flags there, and game.overlay_commands is gone. (thelinkin3000)

## Build 123

- Main menu: the X button (Y on the Switch, Square on the PS5), or a tap on NEWS, opens the news: this release's notes in a window that scrolls. (thelinkin3000)
- PS5: Join Game > Direct Link shows a QR code: scan it with a phone (or open the address under it) and paste an invite link there, and the PS5 joins its game. The page is served on the local network only while Direct Link is open (network.link_page). (thelinkin3000)
- PS5: Server Setup's invite row opens the game's invite link as a QR code, for a phone to read; B closes it. (thelinkin3000)
- Bots drive and ride vehicles: a bot whose goal is far off takes an empty Warthog, Ghost or Scorpion, rides as a Warthog's gunner when a teammate drives, backs off when stuck, and mans turrets near an enemy (bots.vehicles). (thelinkin3000, from BirchWoodGod's halo-ce-vita)
- Bots go for health packs when hurt, and for an overshield or camouflage nearby. (thelinkin3000, from BirchWoodGod's halo-ce-vita)
- Bots hold vantage points: a bot with a sniper rifle or a rocket launcher (or a pistol in Slayer) holds a place overlooking the map a while, and leaves it when an enemy comes near, it runs low on ammunition, it is hurt, or its flag needs it. (thelinkin3000, from BirchWoodGod's halo-ce-vita)
- Bots find their way better: through teleporters when a goal cannot be walked to, through them as shortcuts when they save a long walk, and up ladders. (thelinkin3000, from BirchWoodGod's halo-ce-vita)
- Bots can spread over a map's side lanes instead of all going down the middle (bots.routes: direct, lanes or mixed). (thelinkin3000, from BirchWoodGod's halo-ce-vita)
- Switch and PS5: the server browser lists the master servers' dedicated servers, as the other platforms do. (thelinkin3000)

### From OpenCE

- Network version 39: this build plays with OpenCE 39 and later, not with Build 122 or older.
- The server browser has a DEDICATED tab for the master servers' dedicated servers, and opens on ALL GAMES, dedicated servers first.
- The server browser asks the official master server, master.opencommunityedition.com, when masters.txt names none.
- A server that refuses a player's name says so: "The host refused: your player name".
- Fishsticks and Recon controller layouts.
- The host refuses a reported hit with no line of sight to the target.
- Gun Game: the plasma rifle and plasma pistol can fire.
- A client keeps its inventory until its weapons have arrived, so it no longer spawns empty-handed.

## Build 122

- Switch: Join Game > Direct Link shows a QR code: scan it with a phone (or open the address under it) and paste an invite link there, and the Switch joins its game. The page is served on the local network only while Direct Link is open (network.link_page). (thelinkin3000)
- Switch: Server Setup's invite row opens the game's invite link as a QR code, for a phone to read; B closes it. (thelinkin3000)
- Bots play Capture the Flag, by Quake III Arena's bots' rules: defenders and attackers, carriers run home, the team's flag is chased and returned. (thelinkin3000)
- Bots play King of the Hill, fixed or moving: they take the hill and hold it, and fight whoever stands on it first. (thelinkin3000)
- Bots in Infection hunt as zombies and hold together as humans; in SWAT they aim for the head. (thelinkin3000)
- Bots aim at the head with the pistol and the sniper rifle once shields are down, and at the feet with rockets and the fuel rod: legendary always, easy seldom. (thelinkin3000)
- Bots can join private internet games (hosted, not listed in the server browser), as well as split screen and system link ones. (thelinkin3000)
- Switch: on the carnage report, A picks the next game and B quits, as in the menus. (thelinkin3000)

## Build 121

- Bots can join and leave a Slayer game in progress, one at a time, from the console or the Switch's overlay: add_bot and drop_bot in free for all, add_bot_red, add_bot_blue, drop_bot_red and drop_bot_blue in team games. Only the host adds and drops them. (thelinkin3000)
- Bots play in system link games too, not only split screen: the host plays them and the other machines see them as any player (bots.count fills the lobby, and the commands above work in game). Not in games hosted for internet play. (thelinkin3000)
- Switch: pressing + and − together (or Home and +) no longer quits the game at once, mid-match. (thelinkin3000)

## Build 120

- Switch: in the menus, the button marked A (on the right) chooses and B (at the bottom) goes back, as in the console's own menus; in a game the buttons are as before. controls.nintendo_menu_buttons = false in config.toml brings back the Xbox layout in the menus. (thelinkin3000)
- Switch and PS5: the controller buttons on screen are the console's own, from Kenney's Input Prompts: the menus' buttons, the "Press (A)" icons in text and the game's prompts, with the shoulders, triggers and sticks. (thelinkin3000)
- Switch: the Ultrahand overlay (hardran3's OpenCE-Ultrahand package) works only with the package installed, and the main menu says "Ultrahand Overlay present and enabled". Its command file is now /switch/.packages/halo/overlay/command.txt, and the game keeps an empty file in that folder's flags for each true/false command that is on (cheat_infinite_ammo.flag, display.vsync.flag), so the overlay can show its toggles' state. (thelinkin3000)

## Build 119

- Switch: with a mod of high-resolution textures (Uncompressed Textures, say), textures the game lets go of are kept in the console's memory outside the game's own, 512 MB of them, and read back from there instead of the SD card: most of the hitches in busy matches with the mod. Blood Gulch and Battle Creek with 63 bots went from 53.9 and 48.6 to 59.3 and 53.8 frames a second. (thelinkin3000)
- Switch: Custom Edition maps' textures are kept there too. (thelinkin3000)
- Switch: Custom Edition maps load faster: Lumoria A from 79 to 50 seconds. (thelinkin3000)
- Mods' files stay open between reads and are no longer checked for changes at each read, so their textures load without hitching. (thelinkin3000)
- The sound mixer lets the game in between voices, rather than holding it off for a whole mix, which removed stutters in busy fights: Chill Out stays at 60 frames a second on the Switch. (thelinkin3000)
- Switch: no more "Restart to get a 512 MB memory window" message at startup: the texture memory above makes up for the smaller window. (thelinkin3000)
- Switch: an Ultrahand overlay can control the game: a console command or a "config <setting> <value>" line written to switch/halo/overlay/command.txt is run within a second (game.overlay_commands, on by default). (thelinkin3000)

### From OpenCE

- Network version 38: this build plays online only with other builds of this version or newer. (MrBruh)
- The server browser names OpenCE gametypes (SWAT, HC CTF), for LAN and internet games. (MrBruh)
- A host can leave the shield effects to each player's own setting (SHIELD EFFECTS: PLAYERS' OWN); they stay the host's by default. (MrBruh)

## Build 118

- The game no longer stays on a black screen at startup with interpolation turned off (Video Setup, or display.interpolation in config.toml): its loading screen waited for a vertical blank that had not started yet. Seen on the Switch; the fix is in every renderer. (thelinkin3000)

## Build 117

- Switch: 64-player matches run much faster: Damnation from 44 to about 60 frames a second, Chill Out from 38 to about 59, Blood Gulch from 51 to 60, with far fewer stutters (Chill Out's frames over 33 ms from 90 to 5 in a 45-second fight). (thelinkin3000)
- Android: busy matches are faster too: Chill Out with 64 players from 92 to 109 frames a second on a Galaxy Z Fold. (thelinkin3000)
- Particles that are not attached to anything (sparks, casings, debris) move 30 times a second, as on the Xbox, drawn smoothly between their steps, and those off the screen less often: their collision tests were the largest cost of a big firefight on every platform. debug.original_particles moves them every frame. (thelinkin3000)
- At most 4096 particles are alive at once (2048 on the Switch), the oldest making way for the new ones, so fresh impacts always have their sparks; the Xbox's limit was 1024. display.particle_limit sets it, 0 for the full 8192. (thelinkin3000)
- The 8 biggest dynamic lights on the screen (muzzle flashes, plasma, explosions) light the level, and the 2 biggest add their shine to it, the first-person weapon's first; every light still lights the players and objects near it. display.dynamic_light_limit and display.specular_light_limit set them, 0 for every light as on the Xbox. (thelinkin3000)
- Switch: online and local games ask the console's network service far less often: the game no longer waits on it once or twice a frame to learn there is nothing to read. (thelinkin3000)
- The game no longer waits for the sound mixer every frame, nor for long when a sound starts or stops, which made busy fights hitch. (thelinkin3000)
- A bullet's mark on a wall no longer costs a check of every mark in the game, which only debug builds now make. (thelinkin3000)
- Player names over heads test their line of sight once a tick, and only for players in range and on the screen. (thelinkin3000)
- Switch: Custom Edition maps no longer fail to load now and then at startup ("Custom Edition's tag cache range is taken"). (thelinkin3000)

## Build 116

- Android: anti-aliasing (MSAA) costs much less on phones whose driver can keep the samples in the GPU's own tile memory (Adreno, Mali): with MSAA 4x, busy multiplayer maps run about 15% faster (Damnation 85 → 97 frames a second, Chill Out 64 → 73, with 64 players on a Galaxy Z Fold). debug.original_multisample turns it off. (thelinkin3000)
- Android and PS5: lens flares and the sun's glow no longer stall the GPU under Vulkan: the opening of The Pillar of Autumn, which ran at about 10 frames a second on a Galaxy Z Fold, now runs at 120. (thelinkin3000)
- Android: the frame breaks off less often under Vulkan, each break costing a phone's GPU about a millisecond: the sun's glow and the water's ripples are made at the end of the frame, screen clears come free with the next drawing, and a shadow map is made readable as soon as it is drawn. (thelinkin3000)
- Android and PS5: the GPU savings of Build 114 (shadows and lights drawn only where they change the screen) now fully take effect; a missing setting had left part of them off. (thelinkin3000)
- Android: the high-res HUD is prepared while a map loads, as on the Switch, instead of during play. (thelinkin3000)
- The steam from the cryo tube at the start of the campaign, and other blurs drawn on a small copy of the screen, are smooth again instead of blocky. (thelinkin3000)
- Up to 63 bots in a local game. (thelinkin3000)
- A built-in benchmark on every platform: debug.benchmark = "standard" in config.toml plays five campaign levels and four multiplayer maps with 63 bots, and writes the frame rates to benchmark.txt. (thelinkin3000)
- Android: debug.profile_run = true records a profile of each run (CPU, GPU time, logs, benchmark) into its own folder in Download/halo_profiles, ready to send with a report. (thelinkin3000)

### From OpenCE

- Network version 36: this build plays online only with other builds of this version or newer. (bnunu)
- New gametypes: SWAT, Infection, Gun Game and Hardcore, in Select Gametype's OPENCE bank, and an OPENCE OPTIONS screen in the gametype editor. (MrBruh)
- In network games, the shield effects are the host's choice. (bnunu)
- Co-op: the host can make the players' AI allies immune to their fire. (Guven)
- Co-op: clients break, and see broken, the map's scenery shields as the host does, and their tripmine hits and explosions count on the host. (Guven)
- Co-op: a client taken by a teleport lands with their feet on the floor. (Jonas Volman)
- Custom Edition HUDs: replacements, ammo counters, meters and prompts are drawn right, with or without the high-res HUD (OpenGL renderers). (chestahh)
- Android, OpenGL ES: no more stretched or missing geometry on affected phones, and Custom Edition maps keep their textures. (chestahh)
- Android, OpenGL ES: phones without DXT1 texture support get those textures as ASTC. (Jonas Volman)
- The PC vehicle set shows its name and help instead of <missing string>. (bnunu)

## Build 115

- Switch: a console whose clock is wrong is told so at the start and in the server browser, with how far off it is: the server browser shows no internet games while the clock is more than an hour off, which homebrew consoles that never reach Nintendo often are. (thelinkin3000)
- The server browser says how many games it hears but does not show, and why: on a newer or test version, or with a wrong clock. (thelinkin3000)
- The maps and Custom Edition maps can be read from other folders: game.maps.path and game.custom_maps.path in config.toml. On the Switch, a maps folder named there without the maps stops the game at the start with an error. (thelinkin3000)
- The map lists open much faster with many Custom Edition maps, and opened again, they only look at the maps that are new or changed. (thelinkin3000)
- Switch: a start that cleans up a large shader cache takes a fraction of a second instead of half a minute. (thelinkin3000)

## Build 114

- Switch: shaders compile on two threads, about three times as fast: a new console compiles the shared shaders in the background in a fraction of the time, and the menus stay at 60 frames a second meanwhile. (thelinkin3000)
- Switch: a new console's first start waits about 3 seconds, not 30, before the menus. (thelinkin3000)
- Switch: a level's first 10 seconds wait for its shaders instead of drawing the world a piece at a time; the first frames may hitch briefly, but every frame is whole. (thelinkin3000)
- Switch: a faster start: the console's own shader list no longer holds the shaders the shared list has, so fewer are loaded before the menus. (thelinkin3000)
- Switch: new shared shader keys, the campaign's and the stock multiplayer maps', so a new console compiles only what those maps need from its first start. (puginatux)
- Android and PS5: shadows, dynamic lights, the sniper and pistol zoom's blur and cutscene blurs cost the GPU much less under Vulkan, as they already did on the Switch: shadows and lights are drawn only where they change the screen, and the blurs on a small copy of it. (thelinkin3000)
- PS5: clicking the touch pad is Back, which the pad had none of (the scores in a match, Back in the menus). (thelinkin3000)

### From OpenCE

- Co-op: the Pillar of Autumn no longer softlocks. (eltanschauung)
- Co-op: the gravity lift on The Silent Cartographer takes every player, not only the first two. (eltanschauung)
- A little less work per frame: the high-res HUD setting is read once per change instead of at every texture. (bnunu)

## Build 113

- Switch: hosting an internet game works: the console ran out of room for network connections and refused its own player's. (thelinkin3000)
- Switch: UPnP port forwarding for internet play, as on the other platforms: a router with UPnP on forwards the console's port, so players behind strict networks can reach a game it hosts. (thelinkin3000)
- Switch: hosts up to 48 players. A LAN game held 48 players at a steady 60 frames a second (it took 22 before, and stuttered with many players): the console's network work is now done in batches and off the game's thread. Server Setup's MAX PLAYERS goes up to 48 on the Switch. (thelinkin3000)
- The gametype list in Create Game and in Settings > Gametypes no longer reads the gametypes' names from the card every frame, which held it under 20 frames a second on the Switch. (thelinkin3000)

## Build 112

- Switch: creating a LAN game after opening the server browser works again: leaving the browser now closes its connections to the internet play servers, which had used up the console's room for network connections. (thelinkin3000)
- Switch: the Mods menu keeps which mods are on and off after the game restarts. Every save after the first had failed, because the console would not replace the old file (profile saves were affected the same way). (thelinkin3000)
- The gametype list in Create Game and in Settings > Gametypes no longer reads the chosen gametype from the card every frame, which kept the Switch busy for as long as the screen was open. (thelinkin3000)

## Build 111

- Switch and PS5: the main menu has no QUIT: the console's own Home or PS button leaves the game. (thelinkin3000)
- PS5: each build has its own version number on the console, so stores and the console can tell that a newer build is an update. (thelinkin3000)

## Build 110

- Switch and Android: Halo's loading screen draws, the light sweeping over the Xbox's picture with its glowing trail; maps extracted by earlier builds get the picture from the disc image at the next start (on every platform). (thelinkin3000)
- Switch: the first seconds after starting no longer freeze or cut the music, and the menus appear whole once their shaders are ready, behind the loading screen. (thelinkin3000)
- Switch: when it looks for an update, the Switch also downloads the shaders of the campaign and of every multiplayer map (the shared shader keys), so a console compiles them in the background from its first start instead of as each map is first played. (thelinkin3000)
- Switch: a map's load waits for its shaders under the loading screen, ten seconds at most, so a level's first moments are drawn whole; the loading screen's light now sweeps across the whole wait. Going back to the menus after a level no longer waits four seconds. (thelinkin3000)
- Switch, Android and PS5: maps load sooner: the map is read from the card while it is unpacked (a campaign level about two seconds sooner on the Switch). (thelinkin3000)
- Android and PS5: no more objects missing for the first frames of a map or a new effect: shaders compile on all the cores but two, and a draw whose shader is not ready compiles it itself, for up to a frame's time each frame. (thelinkin3000)

## Build 109

- Switch: fixes a freeze in The Library's opening cutscene, and pauses of a few seconds while loading: a part of a frame the game waited for was never sent to the GPU. (thelinkin3000)
- Switch: no more drops to 25 frames a second where The Library's Sentinels fire their beams behind the crystal: the game waited for the GPU in the middle of each frame. (thelinkin3000)
- Switch: steady 60 frames a second. Frames were started in bursts and then held back, which dropped frames even with the CPU and GPU at 40%; each frame now starts one refresh after the last. (thelinkin3000)
- Switch: no more hitch the first time a high-res HUD element shows (the damage arrows, the meters, the scopes): the console decodes them as the map loads. (thelinkin3000)
- Switch: Dynamic Resolution in Video Setup drops one step while the GPU falls behind; Resolution Limit is 720 by default; fewer large particles at once and a cheaper zoom keep heavy scenes at 60. (thelinkin3000)
- Android: Maximum Resolution in Video Setup, the screen's own by default, down to 480; Vulkan draws cost less; the restart notice in Video Setup no longer covers FOV and Viewmodels. (thelinkin3000)
- Switch and Android: the high-res button prompts draw. (thelinkin3000)

### From OpenCE

- Network version 32: plays only with builds of the same version.
- OpenCE is now under the AGPL 3.0 or later. (MrBruh)
- Bots in local Slayer games. (BirchWoodGod)
- A latency meter for network games. (BirchWoodGod)
- HDR. (hkmodd)
- Model Detail in the Graphics settings. (Paul Hontz)
- Anisotropic filtering. (Paul Hontz)
- 5.1 surround on desktop. (frankyfife)
- A third-person view for Warthog and Scorpion passengers. (biu788)
- A match clock on the multiplayer HUD. (medic-code)
- Video Setup's Extra Effects screen. (jcompto95-tech)
- An overshield effect. (jcompto95-tech)
- Extra weapons, pickups and vehicles for co-op hosts. (eltanschauung)
- Host aim assist options. (eltanschauung)
- Friendly fire chosen by each co-op player. (Jonas Volman)
- The Bumper Jumper button layout. (Ari Wilson)
- Halo's loading screen. (FractumSeraph)
- The PC menus in a Custom Edition's language. (hkmodd)
- Culling of the level's hidden triangles. (Mootjuh)

## Build 108

- Switch: fixes a freeze in The Library's opening cutscene, and pauses of a few seconds while loading: a part of a frame the game waited for was never sent to the GPU. (thelinkin3000)
- Switch: steady 60 frames a second. Frames were started in bursts and then held back, which dropped frames even with the CPU and GPU at 40%; each frame now starts one refresh after the last. (thelinkin3000)
- Switch: no more hitch the first time a high-res HUD element shows (the damage arrows, the meters, the scopes): the console decodes them as the map loads. (thelinkin3000)
- Switch: Dynamic Resolution in Video Setup drops one step while the GPU falls behind; Resolution Limit is 720 by default; fewer large particles at once and a cheaper zoom keep heavy scenes at 60. (thelinkin3000)
- Android: Maximum Resolution in Video Setup, the screen's own by default, down to 480; Vulkan draws cost less; the restart notice in Video Setup no longer covers FOV and Viewmodels. (thelinkin3000)
- Switch and Android: the high-res button prompts draw. (thelinkin3000)

### From OpenCE

- Network version 32: plays only with builds of the same version.
- OpenCE is now under the AGPL 3.0 or later. (MrBruh)
- Bots in local Slayer games. (BirchWoodGod)
- A latency meter for network games. (BirchWoodGod)
- HDR. (hkmodd)
- Model Detail in the Graphics settings. (Paul Hontz)
- Anisotropic filtering. (Paul Hontz)
- 5.1 surround on desktop. (frankyfife)
- A third-person view for Warthog and Scorpion passengers. (biu788)
- A match clock on the multiplayer HUD. (medic-code)
- Video Setup's Extra Effects screen. (jcompto95-tech)
- An overshield effect. (jcompto95-tech)
- Extra weapons, pickups and vehicles for co-op hosts. (eltanschauung)
- Host aim assist options. (eltanschauung)
- Friendly fire chosen by each co-op player. (Jonas Volman)
- The Bumper Jumper button layout. (Ari Wilson)
- Halo's loading screen. (FractumSeraph)
- The PC menus in a Custom Edition's language. (hkmodd)
- Culling of the level's hidden triangles. (Mootjuh)

## Build 107

- Switch: steady 60 frames a second. Frames were started in bursts and then held back, which dropped frames even with the CPU and GPU at 40%; each frame now starts one refresh after the last. (thelinkin3000)
- Switch: no more hitch the first time a high-res HUD element shows (the damage arrows, the meters, the scopes): the console decodes them as the map loads. (thelinkin3000)
- Switch: Dynamic Resolution in Video Setup drops one step while the GPU falls behind; Resolution Limit is 720 by default; fewer large particles at once and a cheaper zoom keep heavy scenes at 60. (thelinkin3000)
- Android: Maximum Resolution in Video Setup, the screen's own by default, down to 480; Vulkan draws cost less; the restart notice in Video Setup no longer covers FOV and Viewmodels. (thelinkin3000)
- Switch and Android: the high-res button prompts draw. (thelinkin3000)

### From OpenCE

- Network version 32: plays only with builds of the same version.
- OpenCE is now under the AGPL 3.0 or later. (MrBruh)
- Bots in local Slayer games. (BirchWoodGod)
- A latency meter for network games. (BirchWoodGod)
- HDR. (hkmodd)
- Model Detail in the Graphics settings. (Paul Hontz)
- Anisotropic filtering. (Paul Hontz)
- 5.1 surround on desktop. (frankyfife)
- A third-person view for Warthog and Scorpion passengers. (biu788)
- A match clock on the multiplayer HUD. (medic-code)
- Video Setup's Extra Effects screen. (jcompto95-tech)
- An overshield effect. (jcompto95-tech)
- Extra weapons, pickups and vehicles for co-op hosts. (eltanschauung)
- Host aim assist options. (eltanschauung)
- Friendly fire chosen by each co-op player. (Jonas Volman)
- The Bumper Jumper button layout. (Ari Wilson)
- Halo's loading screen. (FractumSeraph)
- The PC menus in a Custom Edition's language. (hkmodd)
- Culling of the level's hidden triangles. (Mootjuh)

## Build 106

- PS5: fixes a bug with the updater. It installed a new release's files
  without the permission to run them, so the game did not start again
  after an update; it now installs them as FTP does. Build 105's updater
  still has the bug: on Build 105, install this build by hand, once: over
  FTP, delete the PPSA99500 folder in /data/homebrew, then copy this
  build's in its place (copying over the old files keeps the ones an
  update wrote unable to run). Your saves and settings, in /data/halo,
  stay. Updates after it install themselves. (thelinkin3000)
- The README opens with a trailer: the game on the Nintendo Switch
  (puginatux's video).

## Build 105

- PS5: the game as a homebrew title for a jailbroken PS5 (system software
  13.60 or lower, with ShadowMountPlus and an FTP server):
  halo-ps5-release.zip, whose PPSA99500 folder goes in /data/homebrew and
  the disc image in /data/halo. Up to native 4K at 120 frames a second on
  a TV that takes it, split screen with a second pad, aiming with the
  DualSense's gyroscope, voice chat through the pad's microphone, and
  system link and internet play with every other build. It draws with the
  Android port's Vulkan renderer on RADV, and updates itself from the
  releases while you play. The first visit to each place on a new install
  can stutter while its shaders are made. (thelinkin3000)

## Build 104

- Switch and Android (Vulkan): Custom Edition maps and mods draw their
  armor, visors and HUD meters as on PC. Halo PC keeps a multipurpose
  map's masks in other channels than the Xbox, and these renderers read
  them in the Xbox's order: a modded cyborg's visor did not reflect, and
  team colors and glow came out wrong. (thelinkin3000)
- From OpenCE: a text chat for network games: T to everyone and Y to the
  team on a keyboard, D-pad Up opens an on-screen keyboard for a
  controller, Tab sends to everyone, the team or the vehicle; the host can
  turn it off and mute players, players can mute one another from the
  scoreboard, and Network Setup's new MULTIPLAYER HUD page holds its
  settings (Jonas Volman, MrBruh). Streamer mode, on Network Setup's
  STREAMER MODE page, hides slurs, swearing and insults in other players'
  names and text, and in maps and mods (MrBruh). A host shares maps at up
  to 20 MB/s, and a player helping it at up to 10 MB/s (MrBruh).

## Build 103

- A level no longer shows a frame of itself before its intro's fade and
  cinematic: with interpolation, no frame of a map is drawn before its
  first tick. (thelinkin3000)
- Switch: a level started in the first seconds after launch waits under
  the loading screen for its shaders, as later ones do, instead of starting
  with draws missing for a second or two (the intro's fade and letterbox
  bars among them). (thelinkin3000)
- From OpenCE: mods can replace a map's models whose nodes, markers and
  regions match (MrBruh); Audio Setup's new SOUND PROCESSING screen holds
  Reverb and the resampler, SINC (the default) or LINEAR, which is brighter
  (audio.resampler), and turning reverb off no longer muffles every sound
  (WhiteBulL, MrBruh).

## Build 102

- Switch: the game's GPU commands are handed to the GPU on a thread of
  their own, so the game goes on with the next frame meanwhile; a full
  40-player match ran without a fault. debug.render_thread in config.toml
  turns it off. (thelinkin3000)
- Switch: cutscene blurs (Pillar of Autumn, Two Betrayals) are drawn on a
  small copy of the screen, as the zoom's are: from 18-39 ms of the GPU's
  frame to about 2.6 ms. (thelinkin3000)
- Switch: dynamic lights (the flashlight, explosions, plasma) are drawn
  only within their reach, and object shadows only within their box on
  the screen: shadows cost about half as much, lights about a tenth less.
  (thelinkin3000)
- Switch: transparent draws (particles, decals, glass) skip the pixels
  their blend leaves as they were. (thelinkin3000)
- Object shadows are limited to the largest 16 on screen
  (display.shadow_limit), the others fading out, for crowded games.
  (thelinkin3000)
- Crowded games spend less time on bodies settling onto the ground: their
  collision tests pass by objects they cannot hit before looking them up.
  (thelinkin3000)
- Switch: draws given a vertex at a time send only what each vertex sets:
  a decal's vertices are a fifth of the data they were. (thelinkin3000)
- Switch: 900p is a choice of Video Setup's resolution. (thelinkin3000)
- New Game starts the level from its beginning, not from the profile's
  last checkpoint. (thelinkin3000)
- Settings > Gameplay: how players' and the AI's bodies fall (the death
  animations, or a ragdoll), and the main menu's background keeps playing
  on the settings screens. (WataNoge)
- Settings > Gameplay > Terminal output: the game's messages at the bottom
  left are shown in the main menu only by default, or never, or always
  (game.terminal_output). (thelinkin3000)
- From OpenCE: client-side mods, with a Mods menu, load order and checks
  for mods that cannot be played together (MrBruh); the complete
  high-resolution Xbox HUD, with Classic, Gems and Menu Gems button
  styles, the pause menu's artwork and timer digits restored, and HUD and
  text settings applied without reloading the map (chestahh); a vehicle
  nobody drives follows the host's positions, and screen fog stays on the
  canopy at a wider field of view (justinfilip); voice chat drops damaged
  packets (Paul Hontz).

Thanks to puginatux for testing the performance work so thoroughly: the
profiles of cutscenes, flashlights, snow, explosions and crowded matches
they recorded showed where each of these improvements was needed, and
proved each one.

Network version 29

## Build 101

- Switch: the maps the game plays are kept unpacked in memory instead of
  in cache files on the SD card: maps load in a second or two, the game no
  longer writes some 730 MB of cache files to the card, or a map to it each
  time a cache file takes a new one, and the old cache files are deleted.
  (thelinkin3000)
- Switch: zooming in keeps the middle of the view sharp, where you aim; the
  blur stays at the edges. (thelinkin3000)
- Switch: gyroscope aiming turns 50% further at every sensitivity.
  (thelinkin3000)

Network version 29

## Build 100

- Switch: zooming in costs about 3.7 ms less of the GPU's frame at 720p:
  the zoom's blur is drawn on a small copy of the screen and blended over
  it once, with the same look. debug.original_zoom in config.toml draws it
  as before. (thelinkin3000)

Network version 29

## Build 99

- Switch: crowded games no longer freeze the picture with a GPU fault.
  deko3d wrote a few words past the end of a piece of command memory, and
  the next command overwrote them before the GPU read them. (thelinkin3000)
- Switch: the level is drawn about a quarter faster: the pixel shaders
  leave out the clamps their values cannot need, with the same picture.
  (thelinkin3000)
- Switch: shadows cast on the level cost about half as much on the GPU,
  each one shaded only over its own map. (thelinkin3000)
- Switch: drawing into a render target waits for the GPU only when that
  target was sampled, not after every shadow. (thelinkin3000)
- Switch: the shader cache drops the shaders of earlier versions, which
  could fill it and leave the game drawing nothing. (thelinkin3000)
- Switch: GPU diagnostics for bug reports, all off unless set in
  config.toml's [debug]: gpu_trace (the last commands before a GPU fault),
  gpu_profile and gpu_capture (where the GPU's time goes). (thelinkin3000)

Network version 29

## Build 97

- Custom Edition maps keep their own names; a game names its map's
  version, which a client finds its copy by, and maps an earlier build
  renamed get their names back. A download beside another version of its
  name is listed as "(2)". (MrBruh)
- Map sharing and Custom Edition map loading are hardened against damaged
  or hostile files. (MrBruh)
- custom_maps subfolders work with the above: a client in a network game
  finds its copy of the game's map in a subfolder too. (thelinkin3000)

Network version 29

## Build 96

- Switch: the program's main thread sleeps instead of spinning on the
  game's core, which kept the CPU busy for nothing. (nx-mod)
- Network games catch up at most 4 ticks a frame, so one slow frame no
  longer snowballs into frames of several seconds. (nx-mod)

Network version 28

## Build 95

- Switch: a GPU fault no longer ends the game; it is logged and the
  picture stops. (thelinkin3000)
- Android and Switch: text that starts with an underscore keeps it, so
  shared Custom Edition maps are named once, not again at every start.
  (thelinkin3000)
- A config.toml line that cannot be read is set aside, instead of every
  setting going back to its default. (thelinkin3000)
- Switch: CPU clock in Video Setup, Performance: 1.7 GHz (default), 1 GHz
  or stock. (thelinkin3000)
- Switch: Resolution Limit in Video Setup: 480p (default), 720p or 1080p,
  shown at 720p in handheld and 1080p docked. (thelinkin3000)

Network version 28

## Build 94

- Bodies in multiplayer fall as ragdolls: game.ragdoll "woody" (default),
  "halo2" or "none". A host keeps stock body physics, so it plays with
  builds without ragdolls. (thelinkin3000)
- Gyro aim on the Switch's controllers, in a profile's Gamepads, Gyro Aim.
  (WataNoge)
- Gyro aim ONLY ON ZOOM, and the phone's gyroscope set in Gyro Aim on
  Android. (thelinkin3000)
- custom_maps subfolders, listed under singleplayer or multiplayer.
  (WataNoge)
- Split screen on the Switch: each view's map, clears and pause menu drawn
  correctly. (WataNoge, thelinkin3000)
- A lobby with everyone on one machine starts, and START NOW works.
  (WataNoge)
- Switch settings are saved to the SD card when the game exits. (WataNoge)
- Fixes to profile editing in the pause menu and Back after a game.
  (WataNoge)

Network version 28
