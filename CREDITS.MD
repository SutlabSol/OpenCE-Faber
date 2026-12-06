# Source Code & Asset Credits (`CREDITS.MD`)

This document lists **only** source code, data tables, fonts, and third-party assets in **OpenCE : Faber (`FaberCE`)** that were copied verbatim (1:1) or directly adapted from upstream codebases — including **transitive upstream sources** inherited through **OpenCE** and the original **Halo: Combat Evolved** engine decompilation.

Original FaberCE systems and format loaders written from scratch using public schemas or documentation (such as Halo CE / Halo PC / MCC format readers, runtime tag injectors, Forge 3D mode, Firefight, bots, and UI overlays) are not listed here.

> Notice: If any direct GitHub profile link for individual community artists below is marked *Link TBD*, maintainers can populate it prior to a public source tag.

---

## 1. Direct Base Project & Transitive Engine Ancestry

| Component / Path | Origin & Transitive Chain | Author(s) | License | Upstream Link |
| --- | --- | --- | --- | --- |
| Base fork (`source/`, `port/`, `tools/`) | Direct upstream fork base of FaberCE | OpenCE Contributors | AGPL-3.0-or-later | <https://github.com/OpenCommunityEdition/OpenCE> |
| Core Halo Xbox Engine (`source/`) | Transitive via OpenCE (`hcex` Xbox decompilation base) | Halo / OpenCE Contributors | AGPL-3.0-or-later | <https://github.com/OpenCommunityEdition/OpenCE> |
| `libtiff` (`source/bitmaps/libtiff/`) | Transitive: embedded in original Halo Xbox codebase (`hcex`) via OpenCE | Sam Leffler / Silicon Graphics | libtiff License | <https://gitlab.com/libtiff/libtiff> |
| `zlib 1.1.3` (`source/memory/zlib/`) | Transitive: embedded in original Halo Xbox codebase (`hcex`) via OpenCE | Jean-loup Gailly, Mark Adler | zlib License | <https://zlib.net/> |
| Xbox Audio Mixer & DSP (`port/linux/src/dsound_sdl.c`, `dsound_xbox_types.h`, `dsound_xbox_hrtf.inl`, `dsound_xbox_reverb.inl`, `dsound_xbox_lfe.inl`, `tools/harness/tests/` audio fixtures) | Directly adapted from `OpenH1/OpenH1` commit `6750db5a6c9716857bd1e63d9ec188a20c49f1d3` (transitive via OpenCE) | OpenH1 Contributors (incl. `g0atbutt`) | AGPL-3.0-or-later | <https://github.com/OpenH1/OpenH1> |
| CE Map Hacks Table (`port/linux/game/custom_edition_behaviours.inc`) | Generated from Chimera `src/chimera/fix/map_hacks/map_hacks_config.json` (transitive via OpenCE) | SnowyMouse / Chimera Contributors | GPL-3.0-only | <https://github.com/SnowyMouse/chimera> |

---

## 2. Vendored Third-Party Libraries (`port/third_party/`, 1:1 Copies via OpenCE)

| Library / Directory | Description | Author(s) | License | Upstream Link |
| --- | --- | --- | --- | --- |
| `bcdec` (`port/third_party/bcdec/`) | Block Compression texture decoder (`bcdec.h`, commit `80859ed`) | iOrange | MIT / Unlicense | <https://github.com/iOrange/bcdec> |
| `english-words` (`port/third_party/english-words/`) | 370,105 English word list | dwyl & Contributors | Unlicense | <https://github.com/dwyl/english-words> |
| `expat` (`port/third_party/expat/`) | Streaming XML parser (`xmlparse.c`, `xmlrole.c`, `xmltok.c`) | James Clark, Sebastian Pipping & Contributors | MIT | <https://github.com/libexpat/libexpat> |
| `gt7_tone_mapping` (`port/third_party/gt7_tone_mapping/`) | Gran Turismo 7 tone mapping operator sample (`gt7_tone_mapping.cpp`) | Polyphony Digital | MIT | <https://blog.selfshadow.com/publications/s2025-shading-course/pdi/supplemental/gt7_tone_mapping.cpp> |
| `jsmn` (`port/third_party/jsmn/`) | Minimal C JSON tokenizer (`jsmn.h`) | Serge Zaitsev | MIT | <https://github.com/zserge/jsmn> |
| `kcp` (`port/third_party/kcp/`) | Reliable ARQ protocol (`ikcp.c`, `ikcp.h`) | Lin Wei (`skywind3000`) | MIT | <https://github.com/skywind3000/kcp> |
| `lzma` (`port/third_party/lzma/`) | 7-Zip LZMA decoder (`LzmaDec.c` & headers) | Igor Pavlov | Public Domain | <https://github.com/ip7z/7zip> |
| `mbedtls` (`port/third_party/mbedtls/`) | TLS / DTLS library in C | Mbed TLS Contributors | Apache-2.0 OR GPL-2.0-or-later | <https://github.com/Mbed-TLS/mbedtls> |
| `miniupnpc` (`port/third_party/miniupnpc/`) | UPnP IGD client library | Thomas Bernard | BSD-3-Clause | <https://github.com/miniupnp/miniupnp> |
| `monocypher` (`port/third_party/monocypher/`) | Cryptographic signatures library | Loup Vaillant, Michael Savage, Fabio Scotoni | CC0-1.0 OR BSD-2-Clause | <https://github.com/LoupVaillant/Monocypher> |
| `musl-math` (`port/third_party/musl-math/`) | Deterministic floating-point math routines (from musl libc) | musl libc Contributors | MIT | <https://musl.libc.org/> |
| `nanosvg` (`port/third_party/nanosvg/`) | Single-header SVG parser/rasterizer (`commit 239e102`) | Mikko Mononen | zlib License | <https://github.com/memononen/nanosvg> |
| `opus` (`port/third_party/opus/`) | Interactive speech & audio codec | Xiph.Org, Jean-Marc Valin, Timothy B. Terriberry, Gregory Maxwell & Contributors | BSD-3-Clause | <https://github.com/xiph/opus> |
| `qrcodegen` (`port/third_party/qrcodegen/`) | QR Code generator in C | Project Nayuki | MIT | <https://github.com/nayuki/QR-Code-generator> |
| `smaa` (`port/third_party/smaa/`) | Enhanced Subpixel Morphological Antialiasing (`SMAA.hlsl` & LUTs) | Jorge Jimenez, Jose I. Echevarria, Belen Masia, Fernando Navarro, Diego Gutierrez | MIT | <https://github.com/iryoku/smaa> |
| `stb` (`port/third_party/stb/`) | `stb_truetype.h` TrueType font rasterizer | Sean Barrett (RAD Game Tools) | Public Domain OR MIT | <https://github.com/nothings/stb> |
| `stb_vorbis` (`port/third_party/stb_vorbis/`) | `stb_vorbis.c` Ogg Vorbis audio decoder | Sean Barrett & Contributors | Public Domain OR MIT | <https://github.com/nothings/stb> |
| `tomlc17` (`port/third_party/tomlc17/`) | TOML v1.1 parser (`R260821`, commit `e0e8868`) | CK Tan | MIT | <https://github.com/cktan/tomlc17> |
| `zlib` (`port/third_party/zlib/`) | `zlib 1.3.2` compression library | Jean-loup Gailly, Mark Adler | zlib License | <https://github.com/madler/zlib> |
| `zstd` (`port/third_party/zstd/`) | `Zstandard 1.5.7` decompressor (`lib/common`, `lib/decompress`) | Meta Platforms, Inc. | BSD-3-Clause | <https://github.com/facebook/zstd> |

---

## 3. Vendored Build Tooling & Runtime Libraries (Transitive via OpenCE)

| Component / Path | Origin | Author(s) | License | Upstream Link |
| --- | --- | --- | --- | --- |
| SDL3 runtime & SDK (`SDL3.dll` / `tools/windows_build.py`, `tools/linux_sysroot.py`) | Downloaded/vendored unmodified upstream SDL3 binaries & source | Sam Lantinga & SDL Contributors | zlib License | <https://github.com/libsdl-org/SDL> |
| `tools/ninja_syntax.py` | Copied 1:1 from upstream Ninja build system | Google Inc. | Apache-2.0 | <https://github.com/ninja-build/ninja> |
| `port/web/halo_sdl3.py` | Copied/derived from Emscripten ports script | The Emscripten Authors | MIT / NCSA | <https://github.com/emscripten-core/emscripten> |

---

## 4. Vendored Fonts, Icons, Wordlists & Community Art (Transitive via OpenCE)

| Component / Path | Origin & Transitive Chain | Author(s) | License | Upstream Link |
| --- | --- | --- | --- | --- |
| `Overpass` (`port/assets/fonts/Overpass-*.ttf`) | Red Hat Highway Gothic typeface | Red Hat, Delve Withrington | SIL OFL 1.1 | <https://github.com/RedHatOfficial/Overpass> |
| `Newtown` (`port/assets/fonts/Newtown-Regular.ttf`, outlines of `OpenCE-Regular.ttf`) | Original 1994 typeface (`NEWTOW__.TTF` v1.00) | Roger White | Public Domain | *(Original site archived; see `port/assets/fonts/Newtown-LICENSE.txt`)* |
| `Lucide` Icons (`port/assets/icons/lucide/`) | `volume-2`, `volume-x`, `triangle-alert`, `circle-x` (v1.53.0) | Lucide Icons & Contributors | ISC | <https://github.com/lucide-icons/lucide> |
| `Gamepad Asset Pack` (`port/assets/menus/controllers/`) | Prompt/controller glyph artwork | Al. Lopez | MIT | *(See `Gamepad-Asset-Pack-LICENSE.txt` — Link TBD)* |
| Surge AI Profanity List (`port/assets/text_filter/`, source for `text_filter_terms.inc`) | Originally published by Surge AI; mirrored dataset | Surge AI | MIT | <https://huggingface.co/datasets/mmathys/profanity> |
| Community Menu/HUD/Icon/Shader Assets (`AUTHORS.md`) | Contributed to OpenCE (`port/assets/icon`, `buttons`, `hud`, `cursor`, `keys.dkk`) | ORION, saulob, MrBruh (ref. photos: Aerocatia), pugzysixtyfour, puginatux | OpenCE Project | <https://github.com/OpenCommunityEdition/OpenCE/blob/main/AUTHORS.md> |
