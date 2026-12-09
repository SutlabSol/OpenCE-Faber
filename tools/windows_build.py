"""Ninja rules for the native Windows build (``ninja windows``).

Like the Linux build (tools/linux_build.py), it compiles the game sources
with clang for 32-bit x86 Windows (i686-pc-windows-msvc), adds the platform layer shared with
Linux (``port/linux/src``) and the Windows parts in ``port/windows``, and
links ``build/windows/FaberCE.exe`` with lld. It is generated when
configure.py runs on Windows, or with configure.py --windows-cross, which
cross-compiles it from Linux (tools/windows_cross_build.py) against the
MSVC toolchain of --windows-vctools-dir and --windows-sdk-dir. See
port/windows/README.md for the design.
"""

import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import urllib.request
import zipfile
from pathlib import Path
from typing import Any, Dict, List, Optional

from .linux_build import (EXPAT_SOURCES as LINUX_EXPAT_SOURCES, GAME_BASE_FLAGS, LINUX_PROFILE, MBEDTLS_DIR,
                          MINIUPNPC_DIR, OPTIMISATION, PLATFORM_WARNING_FLAGS, THIRD_PARTY_INCLUDES, WINDOWS_PROFILE,
                          XDK_INCLUDE, ZLIB_DIR, _default_faber_build_number, build_repository,
                          common_third_party_objects, compile_launcher, configuration_defines,
                          game_defines_and_includes, game_sources, lto_mode, march_flag, mbedtls_sources,
                          miniupnpc_sources, pgo_mode, pgo_profile, profile_use_flags, quote_path, updater_defines,
                          xdk_headers)
from .embed_assets import hud_assets_build, hud_configure_inputs, server_ui_build
from .ninja_syntax import Writer
from .server_ui_embed import inputs as server_ui_configure_inputs
from . import talking_timer_pack
from .windows_cross_build import cross_toolchain_prefix

LINUX_DIR = Path("port/linux")
PORT_DIR = Path("port/windows")
FORGE_DIR = Path("port/forge")
PORT_CONFIG = PORT_DIR / "port.json"
BUILD = Path("build/windows")

FORGE_OBJCOPY_REDEFINES: Dict[str, List[str]] = {
    "port/linux/game/menu_functions.c": [
        "--redefine-sym", "_pc_menu_event_function_invoke=_orig_pc_menu_event_function_invoke",
        "--redefine-sym", "_pc_menu_game_data_function_invoke=_orig_pc_menu_game_data_function_invoke",
        "--redefine-sym", "_custom_edition_maps_count=_forge_menu_custom_edition_maps_count",
        "--redefine-sym", "_custom_edition_maps_display_index_of=_forge_menu_custom_edition_maps_display_index_of",
        "--redefine-sym", "_custom_edition_maps_look_again=_forge_menu_custom_edition_maps_look_again",
        "--redefine-sym", "_ui_widget_port_multiplayer_maps=_forge_menu_multiplayer_maps",
        "--redefine-sym", "_ui_widget_port_multiplayer_map_choose=_forge_menu_multiplayer_map_choose",
        "--redefine-sym", "_player_profile_get=_forge_player_profile_get",
    ],
    "port/linux/game/network_chat.c": [
        "--redefine-sym", "_network_chat_update=_orig_network_chat_update",
        "--redefine-sym", "_network_chat_draw=_orig_network_chat_draw",
        "--redefine-sym", "_network_chat_typing=_orig_network_chat_typing",
        "--redefine-sym", "_network_chat_handle_up=_orig_network_chat_handle_up",
        "--redefine-sym", "_network_chat_handle_down=_orig_network_chat_handle_down",
    ],
    "port/linux/game/network_objects.c": [
        "--redefine-sym", "_network_objects_handle_changes=_orig_network_objects_handle_changes",
    ],
    "source/camera/director.c": [
        "--redefine-sym", "_director_update=_orig_director_update",
        "--redefine-sym", "_director_get_perspective=_orig_director_get_perspective",
    ],
    "port/linux/game/render_interpolation.c": [
        "--redefine-sym", "_render_interpolation_camera=_orig_render_interpolation_camera",
    ],
    "source/main/main.c": [
        "--redefine-sym", "_main_framerate_render=_orig_main_framerate_render",
    ],
    "source/interface/first_person_weapons.c": [
        "--redefine-sym", "_first_person_weapon_draw=_orig_first_person_weapon_draw",
    ],
    "source/interface/hud_draw.c": [
        "--redefine-sym", "_hud_draw_bitmap_direct=_orig_hud_draw_bitmap_direct",
        "--redefine-sym", "_hud_draw_numbers=_orig_hud_draw_numbers",
        "--redefine-sym", "_real_argb_color_to_pixel32=_orig_real_argb_color_to_pixel32",
    ],
    "source/interface/hud_weapon.c": [
        "--redefine-sym", "_hud_render_weapon_interface=_orig_hud_render_weapon_interface",
    ],
    "source/hs/hs.c": [
        "--redefine-sym", "_hs_compile_and_evaluate=_orig_hs_compile_and_evaluate",
    ],
    "source/hs/hs_runtime.c": [
        "--redefine-sym", "_hs_runtime_update=_orig_hs_runtime_update",
    ],
    "port/linux/game/mod_sounds.c": [
        "--redefine-sym", "_mod_sounds_read=_orig_mod_sounds_read",
    ],
    "port/linux/src/sdl_platform.c": [
        "--redefine-sym", "_platform_next_keystroke=_orig_platform_next_keystroke",
        "--redefine-sym", "_platform_ui_pointer_read=_orig_platform_ui_pointer_read",
        "--redefine-sym", "_platform_input_read=_orig_platform_input_read",
    ],
    "port/linux/src/xinput_sdl.c": [
        "--redefine-sym", "_XInputGetState@8=_orig_XInputGetState@8",
    ],
    "source/cutscene/cinematics.c": [
        "--redefine-sym", "_cinematic_start=_orig_cinematic_start",
    ],
    "source/scenario/scenario.c": [
        "--redefine-sym", "_scenario_trigger_volume_test_object=_orig_scenario_trigger_volume_test_object",
    ],
    "source/models/models.c": [
        "--redefine-sym", "_render_model=_orig_render_model",
    ],
    "source/game/game_engine.c": [
        "--redefine-sym", "_game_engine_post_rasterize_objects=_orig_game_engine_post_rasterize_objects",
        "--redefine-sym", "_game_engine_remap_object_definition=_orig_game_engine_remap_object_definition",
    ],
    "port/linux/game/menu_tags.c": [
        "--redefine-sym", "_menu_tags_loaded=_orig_menu_tags_loaded",
        "--redefine-sym", "_menu_tags_unloaded=_orig_menu_tags_unloaded",
    ],
    "port/linux/game/custom_edition_cache.c": [
        "--redefine-sym", "_file_reference_create_from_path=_forge_ce_file_reference_create_from_path",
        "--redefine-sym", "_halo_windows_fopen=_forge_ce_fopen",
        "--redefine-sym", "_halo_xbox_fopen=_forge_ce_fopen",
        "--redefine-sym", "_fopen=_forge_ce_fopen",
        "--redefine-sym", "_halo_xbox_FindFirstFileA@8=_forge_ce_FindFirstFileA@8",
        "--redefine-sym", "_halo_xbox_FindNextFileA@8=_forge_ce_FindNextFileA@8",
        "--redefine-sym", "_halo_xbox_CloseHandle@4=_forge_ce_CloseHandle@4",
    ],
    "port/linux/game/custom_edition_maps.c": [
        "--redefine-sym", "_file_reference_create_from_path=_forge_ce_file_reference_create_from_path",
        "--redefine-sym", "_halo_windows_fopen=_forge_ce_fopen",
        "--redefine-sym", "_halo_xbox_fopen=_forge_ce_fopen",
        "--redefine-sym", "_fopen=_forge_ce_fopen",
        "--redefine-sym", "_halo_xbox_FindFirstFileA@8=_forge_ce_FindFirstFileA@8",
        "--redefine-sym", "_halo_xbox_FindNextFileA@8=_forge_ce_FindNextFileA@8",
        "--redefine-sym", "_halo_xbox_CloseHandle@4=_forge_ce_CloseHandle@4",
        "--redefine-sym", "_fread=_forge_ce_fread",
        "--redefine-sym", "_fseek=_forge_ce_fseek",
        "--redefine-sym", "_ftell=_forge_ce_ftell",
        "--redefine-sym", "_fclose=_forge_ce_fclose",
    ],
    "port/linux/game/map_share_files.c": [
        "--redefine-sym", "_file_reference_create_from_path=_forge_ce_file_reference_create_from_path",
        "--redefine-sym", "_halo_windows_fopen=_forge_ce_fopen",
        "--redefine-sym", "_halo_xbox_fopen=_forge_ce_fopen",
        "--redefine-sym", "_fopen=_forge_ce_fopen",
        "--redefine-sym", "_halo_xbox_FindFirstFileA@8=_forge_ce_FindFirstFileA@8",
        "--redefine-sym", "_halo_xbox_FindNextFileA@8=_forge_ce_FindNextFileA@8",
        "--redefine-sym", "_halo_xbox_CloseHandle@4=_forge_ce_CloseHandle@4",
    ],
}

# (as tools/android_build.py's SDL_TAG and tools/linux_sysroot.py's SDL_VERSION)
SDL_VERSION = "3.4.16"
SDL_URL = (
    f"https://github.com/libsdl-org/SDL/releases/download/release-{SDL_VERSION}/"
    f"SDL3-devel-{SDL_VERSION}-VC.zip"
)
# (its SHA-256 when it was pinned: the DLL ships in the builds)
SDL_SHA256 = "1a784cb2a5c64d56fe7a62090fe9d242d9865f235e4ea9678f1a6ba4e693e7de"
THIRD_PARTY = BUILD / "third_party"
SDL_DIR = THIRD_PARTY / f"SDL3-{SDL_VERSION}"
WEBVIEW2_VERSION = "1.0.4370.26"
WEBVIEW2_URL = (
    f"https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/{WEBVIEW2_VERSION}/"
    f"microsoft.web.webview2.{WEBVIEW2_VERSION}.nupkg"
)
WEBVIEW2_SHA256 = "1c0dacac84b70109b3fd42f90c53a0ba942abc3a87590d7a4e0ccd86e4a06cf4"
WEBVIEW2_DIR = THIRD_PARTY / f"WebView2-{WEBVIEW2_VERSION}"

# Expat adds rand_s entropy on Windows.
EXPAT_SOURCES = (*LINUX_EXPAT_SOURCES, "random_rand_s.c")

# Flags shared by every unit. The Microsoft target gives the game the ABI it
# was written against natively: 16-bit wchar_t, MSVC structure layout,
# __declspec, calling conventions and COMDAT inline functions.
#  - 32-bit time_t, as in the Xbox's C runtime (the same on both sides of the
#    platform layer, which share struct timespec),
#  - tentative definitions shared between units (-fcommon),
#  - no optimisations that assume the absence of MSVC-tolerated UB,
#  - EBP frames (MSVC /Oy-): get_return_eip and the stack walker follow the
#    frame chain.

WINDOWS_ABI_FLAGS = [
    "--target=i686-pc-windows-msvc",
    "-fms-extensions",
    "-fcommon",
    "-fno-strict-aliasing",
    "-fwrapv",
    "-fno-delete-null-pointer-checks",
    "-fno-omit-frame-pointer",
    # the same floating point results on every port (every machine in a
    # system link game simulates it from the same inputs): no
    # fused multiply-adds (port/include/halo_math.h)
    "-ffp-contract=off",
    OPTIMISATION,
    "-g",
    "-gcodeview",
    "-D_USE_32BIT_TIME_T",
    "-D_CRT_SECURE_NO_WARNINGS",
    "-D_CRT_NONSTDC_NO_WARNINGS",
    "-D_WINSOCK_DEPRECATED_NO_WARNINGS",
    # the MSVC 7 signatures the game uses: swprintf without a buffer size,
    # two-argument wcstok
    "-D_CRT_NON_CONFORMING_SWPRINTFS",
    "-D_CRT_NON_CONFORMING_WCSTOK",
]

GAME_FLAGS = list(GAME_BASE_FLAGS)

PLATFORM_FLAGS = [
    "-std=gnu11",
    "-DHALO_LINUX_PLATFORM_LAYER",
    *PLATFORM_WARNING_FLAGS,
    "-Wno-microsoft-enum-forward-reference",
    "-Wno-language-extension-token",
]

# port/windows/src/win32_*.c talk to Windows only: they see the Windows SDK
# instead of the Xbox SDK (the two define the same names differently).
WIN32_FLAGS = [
    "-std=gnu11",
    "-DWIN32_LEAN_AND_MEAN",
    "-DNOMINMAX",
    "-D_WIN32_WINNT=0x0A00",
    "-Wall",
]


def _load_config() -> Dict[str, Any]:
    with open(PORT_CONFIG, "r", encoding="utf-8") as f:
        return json.load(f)


def windows_configure_inputs() -> List[Path]:
    """Files whose change must re-run configure.py."""
    return [
        Path(__file__),
        Path(__file__).with_name("windows_cross_build.py"),
        PORT_CONFIG,
        # (copied into build/windows by windows_resources)
        PORT_DIR / "halo.rc",
        PORT_DIR / "src",
        FORGE_DIR / "include" / "forge_engine.h",
        FORGE_DIR / "src",
        LINUX_DIR / "src",
        LINUX_DIR / "game",
        *hud_configure_inputs(),
        *server_ui_configure_inputs(),
    ]


def fetch_sdl() -> None:
    """Downloads SDL3's Visual C++ development package (headers, import
    library and DLL) once."""
    if (SDL_DIR / "lib" / "x86" / "SDL3.lib").is_file():
        return
    THIRD_PARTY.mkdir(parents=True, exist_ok=True)
    archive = THIRD_PARTY / f"SDL3-devel-{SDL_VERSION}-VC.zip"
    print(f"Downloading {SDL_URL}")
    with urllib.request.urlopen(SDL_URL) as response, open(archive, "wb") as f:
        shutil.copyfileobj(response, f)
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    if digest != SDL_SHA256:
        archive.unlink()
        raise SystemExit(f"{SDL_URL}: SHA-256 {digest}, not the pinned {SDL_SHA256}")
    with zipfile.ZipFile(archive) as z:
        z.extractall(THIRD_PARTY)
    archive.unlink()


def fetch_webview2() -> None:
    """Downloads Microsoft Edge WebView2 SDK (WebView2.h + x86 WebView2Loader.dll + LICENSE) once."""
    needed = (
        "LICENSE.txt",
        "build/native/include/WebView2.h",
        "build/native/x86/WebView2Loader.dll",
    )
    if all((WEBVIEW2_DIR / p).is_file() for p in needed):
        return
    THIRD_PARTY.mkdir(parents=True, exist_ok=True)
    archive = THIRD_PARTY / f"Microsoft.Web.WebView2.{WEBVIEW2_VERSION}.nupkg"
    print(f"Downloading {WEBVIEW2_URL}")
    with urllib.request.urlopen(WEBVIEW2_URL) as response, open(archive, "wb") as f:
        shutil.copyfileobj(response, f)
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    if digest != WEBVIEW2_SHA256:
        archive.unlink()
        raise SystemExit(f"{WEBVIEW2_URL}: SHA-256 {digest}, not the pinned {WEBVIEW2_SHA256}")
    WEBVIEW2_DIR.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(archive) as z:
        for member in needed:
            target = WEBVIEW2_DIR / member
            target.parent.mkdir(parents=True, exist_ok=True)
            with z.open(member) as src, open(target, "wb") as dst:
                shutil.copyfileobj(src, dst)
    archive.unlink()


# The runtime of instrumented builds (-fprofile-generate), which LLVM for
# Windows ships only for x86-64: its C sources, from the LLVM release of the
# compiler that uses them, built for the 32-bit game.
PROFILE_RUNTIME_SOURCES = [
    "InstrProfiling.c", "InstrProfilingBuffer.c", "InstrProfilingFile.c", "InstrProfilingInternal.c",
    "InstrProfilingMerge.c", "InstrProfilingMergeFile.c", "InstrProfilingNameVar.c",
    "InstrProfilingPlatformWindows.c", "InstrProfilingUtil.c", "InstrProfilingValue.c",
    "InstrProfilingVersionVar.c", "InstrProfilingWriter.c", "WindowsMMap.c",
]
PROFILE_RUNTIME_HEADERS = [
    "lib/profile/InstrProfiling.h", "lib/profile/InstrProfilingInternal.h", "lib/profile/InstrProfilingPort.h",
    "lib/profile/InstrProfilingUtil.h", "lib/profile/WindowsMMap.h", "include/profile/InstrProfData.inc",
    "include/profile/instr_prof_interface.h", "include/profile/MIBEntryDef.inc", "include/profile/MemProfData.inc",
]


def windows_resources() -> Path:
    """port/windows/halo.rc with OpenCE : Faber's SemVer from forge_engine.h
    and build number (HALO_BUILD_NUMBER, or derived from FORGE_VERSION_STRING)
    written into build/windows (only when it changes): llvm-rc runs with
    /no-preprocess, so placeholders are expanded here."""
    number = os.environ.get("HALO_BUILD_NUMBER", "") or _default_faber_build_number()
    if not number.isdigit():
        number = _default_faber_build_number()
    major, minor, patch, version = "1", "0", "0", "1.0.0"
    hdr = FORGE_DIR / "include" / "forge_engine.h"
    if hdr.is_file():
        m = re.search(r'#define\s+FORGE_VERSION_STRING\s+"(\d+)\.(\d+)\.(\d+)"',
                      hdr.read_text(encoding="utf-8", errors="ignore"))
        if m:
            major, minor, patch = m.group(1), m.group(2), m.group(3)
            version = f"{major}.{minor}.{patch}"
    text = (PORT_DIR / "halo.rc").read_text(encoding="utf-8")
    for placeholder, value in (
        ("@FABER_MAJOR@", major),
        ("@FABER_MINOR@", minor),
        ("@FABER_PATCH@", patch),
        ("@FABER_VERSION@", version),
        ("@BUILD_NUMBER@", number),
    ):
        text = text.replace(placeholder, value)
    path = BUILD / "halo.rc"
    if not path.is_file() or path.read_text(encoding="utf-8") != text:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")
    return path


def windows_rc(cc: str) -> str:
    """LLVM's resource compiler of the clang named cc: beside it, where cc is
    a path, else the one on the PATH"""
    path = Path(cc)
    if path.parent == Path("."):
        return "llvm-rc"
    return str(path.with_name("llvm-rc" + path.suffix))


def windows_objcopy(cc: str) -> str:
    """LLVM's objcopy beside the clang named cc, else the one on the PATH"""
    path = Path(cc)
    if path.parent == Path("."):
        return "llvm-objcopy"
    return str(path.with_name("llvm-objcopy" + path.suffix))


def clang_release(cc: str) -> Optional[str]:
    """the release (22.1.0) of the clang named cc, or None"""
    try:
        output = subprocess.run([cc, "--version"], capture_output=True, text=True, check=False).stdout
    except OSError:
        return None
    match = re.search(r"clang version (\d+\.\d+\.\d+)", output)
    return match.group(1) if match else None


def fetch_profile_runtime(release: str) -> Path:
    """Downloads compiler-rt's profile runtime sources for this release once;
    returns their directory (with lib/profile and include/profile)."""
    root = THIRD_PARTY / f"compiler-rt-profile-{release}"
    files = [f"lib/profile/{name}" for name in PROFILE_RUNTIME_SOURCES] + PROFILE_RUNTIME_HEADERS
    for name in files:
        target = root / name
        if target.is_file():
            continue
        url = f"https://raw.githubusercontent.com/llvm/llvm-project/llvmorg-{release}/compiler-rt/{name}"
        print(f"Downloading {url}")
        target.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(url) as response:
            data = response.read()
        target.write_bytes(data)
    return root


# a C __inline function with external linkage, defined in a .c file
EXPORTED_INLINE = re.compile(
    r"^(?!\s*static\b)[^;{}()\n]*\b(?:__inline|_inline|__forceinline)\b[^;{}()]*?"
    r"\b([A-Za-z_]\w*)\s*\([^;{}]*\)\s*\{",
    re.M,
)
COMMENT = re.compile(r"/\*.*?\*/|//[^\n]*", re.S)


def inline_export_wrapper(source: Path) -> Path:
    """MSVC emits a C __inline function with external linkage wherever a
    call to it is not inlined, and other units may call it through a
    prototype; clang can inline every call in the defining unit, leaving no
    copy. A unit that defines such a function is compiled through a
    generated wrapper that includes it and takes the functions' addresses,
    which makes clang emit them (as COMDATs). Returns the file to compile."""
    if source.suffix != ".c" or not str(source).replace(os.sep, "/").startswith("source/"):
        return source
    names = EXPORTED_INLINE.findall(COMMENT.sub("", source.read_text(encoding="utf-8", errors="replace")))
    if not names:
        return source
    wrapper = BUILD / "inline_exports" / source
    text = (
        "/* generated by tools/windows_build.py: see inline_export_wrapper */\n"
        f'#include "{source.resolve().as_posix()}"\n'
        "static void *const halo_windows_inline_exports[] __attribute__((used)) = {\n"
        + "".join(f"\t(void *){name},\n" for name in names)
        + "};\n"
    )
    wrapper.parent.mkdir(parents=True, exist_ok=True)
    if not wrapper.is_file() or wrapper.read_text(encoding="utf-8") != text:
        wrapper.write_text(text, encoding="utf-8")
    return wrapper


def generate_windows_build(n: Writer, sln: Any) -> None:
    if (sys.platform != "win32" and not getattr(sln, "windows_cross", False)) or not PORT_CONFIG.is_file():
        return
    try:
        fetch_sdl()
        fetch_webview2()
    except OSError as error:
        print(f"Windows build disabled: cannot fetch SDK dependencies ({error})", file=sys.stderr)
        return
    linux_config: Dict[str, Any] = json.loads((LINUX_DIR / "port.json").read_text(encoding="utf-8"))
    config = _load_config()

    tags_header = BUILD / "halo_msvc_tags.h"
    obj_dir = BUILD / "obj"
    output = BUILD / "FaberCE.exe"
    sdl_dll = BUILD / "SDL3.dll"
    webview2_dll = BUILD / "WebView2Loader.dll"
    webview2_lic = BUILD / "WebView2-LICENSE.txt"
    cc = getattr(sln, "windows_cc", None) or "clang"
    prefix_header = PORT_DIR / "include" / "halo_windows_prefix.h"
    crt_include = PORT_DIR / "include" / "crt"
    posix_include = PORT_DIR / "include" / "posix"

    # setup cross compilation if we're not on Windows
    cross_prefix = cross_toolchain_prefix(sln) if sys.platform != "win32" else ""

    n.comment("Native Windows build (ninja windows)")
    n.variable("windows_cc", cc)
    # MSVC gives struct tags first named in a prototype file scope; clang
    # does not (the Linux build's generator also writes these declarations)
    n.rule(
        name="windows_msvc_tags",
        command="$python tools/linux_msvc_semantics.py --output $out --tags source",
        description="WINDOWS MSVC TAGS $out",
        restat=True,
    )
    game_headers = sorted(p for p in Path("source").rglob("*") if p.suffix in (".c", ".h"))
    n.build(outputs=tags_header, rule="windows_msvc_tags",
            implicit=[Path("tools/linux_msvc_semantics.py"), *game_headers])
    n.rule(
        name="windows_cc",
        command=f"{cross_prefix}{compile_launcher(sln)}$windows_cc -MMD -MF $out.d $cflags -c $in -o $out",
        description="WINDOWS CC $out",
        depfile="$out.d",
        deps="gcc",
    )
    n.variable("windows_objcopy", windows_objcopy(cc))
    redefine_cmd = (
        f"{cross_prefix}{compile_launcher(sln)}$windows_cc -MMD -MF $out.d $cflags -c $in -o $out "
        "&& $windows_objcopy $redefines $out"
    )
    if sys.platform == "win32":
        redefine_cmd = f'cmd /c "{redefine_cmd}"'
    n.rule(
        name="windows_cc_redefine",
        command=redefine_cmd,
        description="WINDOWS CC+WRAP $out",
        depfile="$out.d",
        deps="gcc",
    )
    # ninja quotes the response file's paths for the shell that runs the
    # rule: Windows quoting on Windows, POSIX quoting elsewhere
    rsp_quoting = "windows" if sys.platform == "win32" else "posix"
    n.rule(
        name="windows_link",
        command=f"{cross_prefix}$windows_cc $ldflags -o $out --rsp-quoting={rsp_quoting} @$out.rsp $libs",
        description="WINDOWS LINK $out",
        rspfile="$out.rsp",
        rspfile_content="$in_newline",
    )
    # the executable's resources (port/windows/halo.rc: its icon and version
    # information, with the build's number written in: windows_resources),
    # compiled by LLVM's resource compiler, beside the clang that builds the
    # game; the icon is found through /I, as the copy is in build/windows
    n.variable("windows_rc", windows_rc(cc))
    n.rule(
        name="windows_rc",
        command=f"$windows_rc /no-preprocess /I {quote_path(PORT_DIR)} /FO $out $in",
        description="WINDOWS RC $out",
    )
    resources = BUILD / "halo.res"
    n.build(outputs=resources, rule="windows_rc", inputs=windows_resources(),
            implicit=[PORT_DIR / "opence-icon.ico"])
    n.rule(
        name="windows_copy",
        command="$python -c \"import shutil,sys; shutil.copyfile(sys.argv[1], sys.argv[2])\" $in $out",
        description="WINDOWS COPY $out",
    )

    # the high-res HUD's textures (port/assets/hud; port/linux/src/hud_hires.c)
    embedded_assets = (
        hud_assets_build(n, "windows", BUILD / "generated" / "hud_hires_assets.c")
        + server_ui_build(n, "windows", BUILD / "generated" / "server_ui_assets.c")
    )

    # (a debug build checks its stack frames (/GS), and stops at the first
    # one overrun, as at the first failed assertion; a release build does
    # not, so that an overrun nobody has met cannot end a game)
    abi = " ".join(WINDOWS_ABI_FLAGS + [march_flag(sln)] + configuration_defines(sln)
                   + ([] if getattr(sln, "port_release", False) else ["-fstack-protector-strong"]))
    sdl_include = SDL_DIR / "include"
    libs = " ".join(
        [quote_path(SDL_DIR / "lib" / "x86" / "SDL3.lib"), "-ldelayimp"]
        + [f"-l{lib}" for lib in config.get("libraries", [])]
    )
    base_ldflags = [
        "--target=i686-pc-windows-msvc",
        "-fuse-ld=lld",
        "-g",
        # Reserve the MCC tag window before SDL's ASLR placement, and let
        # windows_startup() (win32_posix.c) register <exe_dir>\Faber_data via
        # SetDllDirectoryA before SDL3.dll is resolved.
        "-Wl,/DELAYLOAD:SDL3.dll",
        "-ldelayimp",
        # the Xbox memory window is at 0x80000000, in the upper half of the
        # 32-bit address space
        "-Wl,/LARGEADDRESSAWARE",
        "-Wl,/STACK:0x800000",
    ]
    if getattr(sln, "port_release", False):
        # no console window (the port's log goes to halo.log instead,
        # win32_posix.c): under Wine (Proton, gamescope) the console window
        # can hide the game's window
        base_ldflags += ["-Wl,/SUBSYSTEM:WINDOWS", "-Wl,/ENTRY:mainCRTStartup"]
    else:
        base_ldflags += ["-Wl,/SUBSYSTEM:CONSOLE"]

    def emit(obj_dir: Path, output: Path, extra_cflags: List[str], extra_ldflags: List[str],
             extra_objects: List[Path], implicit_inputs: List[Path]) -> None:
        """the objects and the executable, with the given extra flags"""
        extra = " ".join(extra_cflags)
        extra_no_lto = " ".join(f for f in extra_cflags if not f.startswith("-flto"))
        objects: List[Path] = []

        def add_object(source: Path, cflags: str) -> None:
            obj = obj_dir / source.with_suffix(".o")
            objects.append(obj)
            compiled = inline_export_wrapper(source)
            redefines = FORGE_OBJCOPY_REDEFINES.get(source.as_posix())
            if redefines:
                n.build(
                    outputs=obj,
                    rule="windows_cc_redefine",
                    inputs=compiled,
                    implicit=[*xdk_headers(), prefix_header, tags_header, source, *implicit_inputs],
                    variables={"cflags": f"{cflags} {extra_no_lto}", "redefines": " ".join(redefines)},
                )
            else:
                n.build(
                    outputs=obj,
                    rule="windows_cc",
                    inputs=compiled,
                    implicit=[*xdk_headers(), prefix_header, tags_header, source, *implicit_inputs],
                    variables={"cflags": f"{cflags} {extra}"},
                )

        game_cflags = " ".join([
            abi,
            " ".join(GAME_FLAGS),
            f"-include {prefix_header}",
            f"-include {tags_header}",
            f"-I{crt_include}",
            f"-I{PORT_DIR / 'include'}",
            # the shared port headers (halo_port_window.h and the capacity
            # limits they build on) are reached by a quoted include, as below
            # for the platform sources: -I would shadow the Windows SDK's own
            # headers of the same names. The game's own units include the
            # port's headers (halo_keyboard.h, halo_menus.h), but not the
            # Linux build's C runtime wrappers next to them, which is why the
            # whole directory is offered rather than the individual headers
            f"-iquote {LINUX_DIR / 'include'}",
            # the headers of the port's own game units (port/linux/game), for
            # the game sources that call them
            f"-iquote {Path(linux_config['game_sources'])}",
            game_defines_and_includes(linux_config),
            # the Xbox SDK declarations (port/include/xdk) come before the
            # Windows SDK, which has headers of the same names
            f"-I{XDK_INCLUDE}",
        ])
        forge_net_override = FORGE_DIR / "include" / "forge_net_override.h"
        for source in game_sources(linux_config):
            # The halt screen and version command identify this native build.
            flags = game_cflags
            src_posix = source.as_posix()
            if src_posix == "source/main/main.c":
                flags += " " + updater_defines(getattr(sln, "port_release", False))
            if src_posix in ("source/cseries/cseries.c", "source/cseries/cseries_windows.c"):
                flags += " -DHALO_RELEASE"
            if src_posix in (
                "source/networking/network_server_message_handler.c",
                "source/networking/network_client_manager.c",
            ):
                flags += f" -include {forge_net_override}"
            add_object(source, flags)
        # the port's own game units (port/linux/game) also reach its POSIX
        # shims (port/windows/include/posix), after the game's headers
        port_game_cflags = f"{game_cflags} -idirafter {posix_include}"
        for source in sorted(Path(linux_config["game_sources"]).glob("*.c")):
            flags = port_game_cflags
            if source.name == "menu_functions.c":
                flags += f" -include {forge_net_override}"
            add_object(source, flags)
        forge_cflags = f"{game_cflags} -I{FORGE_DIR / 'include'} -I{ZLIB_DIR} -DHALO_RELEASE"
        for source in sorted((FORGE_DIR / "src").glob("*.c")):
            add_object(source, forge_cflags)

        linux_platform = Path(linux_config["platform_sources"])
        platform_cflags = " ".join([
            abi,
            " ".join(PLATFORM_FLAGS),
            f"-include {prefix_header}",
            f"-I{posix_include}",
            f"-I{crt_include}",
            f"-I{linux_platform}",
            f"-I{PORT_DIR / 'include'}",
            *THIRD_PARTY_INCLUDES,
            # halo_linux_winsock_names.h, but not the Linux build's C runtime
            # wrappers next to it
            f"-iquote {LINUX_DIR / 'include'}",
            "-Isource -Isource/cseries",
            f"-I{quote_path(sdl_include)}",
            f"-I{XDK_INCLUDE}",
        ])
        webview2_include = WEBVIEW2_DIR / "build" / "native" / "include"
        win32_cflags = " ".join([
            abi,
            " ".join(WIN32_FLAGS),
            f"-I{posix_include}",
            f"-I{linux_platform}",
            f"-I{quote_path(sdl_include)}",
            f"-I{quote_path(webview2_include)}",
        ])
        replaced = set(config.get("replaced_platform_sources", []))
        mbedtls_include = f"-I{MBEDTLS_DIR / 'include'}"
        for source in sorted(linux_platform.glob("*.c")):
            if source.name in replaced:
                continue
            if source.name in ("posix_mcc_preview.c", "posix_mcc_share.c"):
                add_object(source, win32_cflags)
            elif source.name == "posix_dtls.c":
                # (Mbed TLS sees the Windows SDK, as the win32_*.c do)
                add_object(source, f"{win32_cflags} {mbedtls_include}")
            elif source.name in ("updater.c", "server_mode.c"):
                add_object(source, f"{platform_cflags} {updater_defines(getattr(sln, 'port_release', False))}")
            elif source.name == "p2p_lobby.c":
                add_object(source, f"{platform_cflags} -include {forge_net_override}")
            else:
                add_object(source, platform_cflags)
        miniupnpc_include = f"-I{MINIUPNPC_DIR / 'include'} -DMINIUPNP_STATICLIB"
        for source in sorted((PORT_DIR / "src").glob("*.c")):
            if source.name == "win32_upnp.c":
                add_object(source, f"{win32_cflags} {miniupnpc_include}")
            elif source.name == "win32_crash.c":
                # the build's number and configuration name its crash reports
                add_object(source, f"{win32_cflags} {updater_defines(getattr(sln, 'port_release', False))}")
            else:
                add_object(source, win32_cflags if source.name.startswith("win32_") else platform_cflags)
        # internet play's UPnP (port/third_party/miniupnpc), on Winsock, as
        # its own build has it
        for source in miniupnpc_sources():
            add_object(source, " ".join([abi, *WIN32_FLAGS, miniupnpc_include, f"-I{MINIUPNPC_DIR / 'src'}",
                                         "-D_CRT_SECURE_NO_WARNINGS", "-D_WINSOCK_DEPRECATED_NO_WARNINGS", "-w"]))
        for source in embedded_assets:
            add_object(source, platform_cflags)
        # internet play's DTLS with browsers (port/third_party/mbedtls;
        # posix_dtls.c), on the Windows SDK (its entropy is BCryptGenRandom)
        for source in mbedtls_sources():
            add_object(source, " ".join([abi, *WIN32_FLAGS, mbedtls_include, f"-I{MBEDTLS_DIR / 'library'}",
                                         "-D_CRT_SECURE_NO_WARNINGS", "-w"]))
        for source, cflags in common_third_party_objects(abi, EXPAT_SOURCES):
            add_object(source, cflags)

        n.build(
            outputs=output,
            rule="windows_link",
            inputs=objects + extra_objects + [resources],
            variables={"ldflags": " ".join(base_ldflags + extra_ldflags), "libs": libs},
        )

    # Profile-guided optimisation: with the committed Windows profile (or
    # the Linux one, which matches most of the game), or with --pgo=train
    # one that an instrumented build records while playing
    # (tools/pgo_train.py). A profile is trained once: code changed since
    # simply goes without, and deleting it trains a new one.
    profile = pgo_profile(sln, WINDOWS_PROFILE, [LINUX_PROFILE], cc)
    if pgo_mode(sln) == "train" and profile == WINDOWS_PROFILE:
        release = clang_release(cc)
        if not release:
            sys.exit(f"cannot tell the release of {cc}, whose profile runtime the instrumented build needs")
        runtime = fetch_profile_runtime(release)
        runtime_cflags = " ".join([
            "--target=i686-pc-windows-msvc", OPTIMISATION, "-g", "-gcodeview", "-w",
            "-D_CRT_SECURE_NO_WARNINGS", "-DCOMPILER_RT_HAS_ATOMICS=1",
            f"-I{quote_path(runtime / 'include')}", f"-I{quote_path(runtime / 'lib' / 'profile')}",
        ])
        generate_dir = BUILD / "pgo-generate"
        runtime_objects: List[Path] = []
        for name in PROFILE_RUNTIME_SOURCES:
            obj = generate_dir / "profile_runtime" / name.replace(".c", ".o")
            n.build(outputs=obj, rule="windows_cc", inputs=runtime / "lib" / "profile" / name,
                    variables={"cflags": runtime_cflags})
            runtime_objects.append(obj)
        # the runtime's start-up, which LLVM writes in C++
        obj = generate_dir / "profile_runtime" / "halo_profile_runtime.o"
        n.build(outputs=obj, rule="windows_cc", inputs=PORT_DIR / "pgo" / "halo_profile_runtime.c",
                variables={"cflags": runtime_cflags})
        runtime_objects.append(obj)
        instrumented = generate_dir / "FaberCE.exe"
        instrumented_dll = generate_dir / "SDL3.dll"
        # instrumented objects ask for LLVM's own runtime library, which
        # these objects replace
        emit(generate_dir / "obj", instrumented, ["-fprofile-generate"],
             ["-Wl,/NODEFAULTLIB:clang_rt.profile.lib"], runtime_objects, [])
        n.build(outputs=instrumented_dll, rule="windows_copy", inputs=SDL_DIR / "lib" / "x86" / "SDL3.dll")
        n.rule(
            name="windows_pgo_train",
            command="$python tools/pgo_train.py --binary $binary --work $work --output $out",
            description="WINDOWS PGO TRAINING: playing levels in the instrumented build",
            pool="console",
        )
        n.build(
            outputs=profile,
            rule="windows_pgo_train",
            order_only=[instrumented, instrumented_dll],
            variables={"binary": str(instrumented), "work": str(sln.build_dir / "pgo" / "windows")},
        )

    # link-time optimisation (configure.py --lto)
    lto = lto_mode(sln)
    lto_cflags = [] if lto == "off" else ["-flto=thin" if lto == "thin" else "-flto=full"]
    emit(obj_dir, output, lto_cflags + profile_use_flags(profile),
         lto_cflags + [OPTIMISATION] if lto_cflags else [], [], [profile] if profile else [])
    n.build(outputs=sdl_dll, rule="windows_copy", inputs=SDL_DIR / "lib" / "x86" / "SDL3.dll")
    n.build(outputs=webview2_dll, rule="windows_copy", inputs=WEBVIEW2_DIR / "build" / "native" / "x86" / "WebView2Loader.dll")
    n.build(outputs=webview2_lic, rule="windows_copy", inputs=WEBVIEW2_DIR / "LICENSE.txt")
    # internet play's MQTT brokers and Custom Edition master servers, files
    # beside the game (network.brokers_file, network.masters_file)
    brokers = BUILD / "brokers.txt"
    n.build(outputs=brokers, rule="windows_copy", inputs=Path("port/assets/network/brokers.txt"))
    masters = BUILD / "masters.txt"
    n.build(outputs=masters, rule="windows_copy", inputs=Path("port/assets/network/masters.txt"))
    timer = talking_timer_pack.build(n, "windows", BUILD)
    # FaberCE standalone Windows package (FaberCE.exe + SDL3.dll + Faber_data/ +
    # OpenCE companion configs/gametypes/licenses; never ships stock halo.exe).
    faber_data = BUILD / "Faber_data"
    faber_marker = faber_data / "credits.md"
    n.rule(
        name="windows_faber_package",
        command="$python -m tools.windows_build --stage-package",
        description="WINDOWS FABER PACKAGE build/windows/FaberCE.exe + Faber_data/ + standalone files",
    )
    n.build(outputs=faber_marker, rule="windows_faber_package", inputs=[output, sdl_dll, webview2_dll, webview2_lic, brokers, masters, timer])
    n.build(outputs="windows", rule="phony", inputs=[output, sdl_dll, webview2_dll, webview2_lic, brokers, masters, timer, faber_marker])
    n.newline()


WINDOWS_COMPANION_FILES = (
    ("port/assets/network/brokers.txt", "brokers.txt"),
    ("port/assets/network/masters.txt", "masters.txt"),
    ("deploy/init.txt.example", "init.txt.example"),
    ("deploy/gametypes/btb_slayer.toml", "gametypes/btb_slayer.toml"),
    ("deploy/gametypes/ctf_classic.toml", "gametypes/ctf_classic.toml"),
    ("deploy/gametypes/king_moving.toml", "gametypes/king_moving.toml"),
    ("deploy/gametypes/lone_wolves.toml", "gametypes/lone_wolves.toml"),
    ("LICENSE", "LICENSE.txt"),
    ("port/third_party/bcdec/LICENSE", "bcdec-LICENSE.txt"),
    ("port/third_party/dualsense/TriggerEffectGenerator-LICENSE.txt", "dualsense-TriggerEffectGenerator-LICENSE.txt"),
    ("port/third_party/dualsense/SDL-LICENSE.txt", "dualsense-SDL-LICENSE.txt"),
    ("port/third_party/expat/COPYING", "expat-COPYING.txt"),
    ("port/third_party/jsmn/LICENSE", "jsmn-LICENSE.txt"),
    ("port/third_party/lua54/LICENSE", "lua54-LICENSE.txt"),
    ("port/assets/icons/lucide/LICENSE", "lucide-LICENSE.txt"),
    ("port/third_party/mbedtls/LICENSE", "mbedtls-LICENSE.txt"),
    ("port/third_party/miniupnpc/LICENSE", "miniupnpc-LICENSE.txt"),
    ("port/third_party/opus/COPYING", "opus-COPYING.txt"),
    ("port/assets/fonts/OpenCE-OFL.txt", "OpenCE-OFL.txt"),
    ("port/assets/fonts/Overpass-OFL.txt", "Overpass-OFL.txt"),
    ("port/assets/menus/controllers/Gamepad-Asset-Pack-LICENSE.txt", "Gamepad-Asset-Pack-LICENSE.txt"),
    ("port/assets/sound/talking_timer/LICENSE", "talking-timer-voice-LICENSE.txt"),
    ("port/third_party/zlib/LICENSE", "zlib-LICENSE.txt"),
    ("port/third_party/gt7_tone_mapping/LICENSE", "gt7-tone-mapping-LICENSE.txt"),
    ("port/third_party/kcp/LICENSE", "kcp-LICENSE.txt"),
    ("port/third_party/musl-math/COPYRIGHT", "musl-math-COPYRIGHT.txt"),
    ("port/third_party/qrcodegen/LICENSE", "qrcodegen-LICENSE.txt"),
    ("port/third_party/smaa/LICENSE", "smaa-LICENSE.txt"),
    ("port/third_party/stb/LICENSE", "stb-LICENSE.txt"),
    ("port/third_party/stb_vorbis/LICENSE", "stb-vorbis-LICENSE.txt"),
    ("port/third_party/tomlc17/LICENSE", "tomlc17-LICENSE.txt"),
    ("port/assets/fonts/Newtown-LICENSE.txt", "Newtown-LICENSE.txt"),
    ("port/assets/buttons/platforms/Kenney-LICENSE.txt", "Kenney-LICENSE.txt"),
    ("CHANGELOG.md", "CHANGELOG.md"),
    ("README.md", "README.md"),
    ("AUTHORS.md", "AUTHORS.md"),
    ("CREDITS.MD", "CREDITS.MD"),
)


def stage_windows_companion_files(target_dir: Path, root: Path = Path(".")) -> None:
    """Copy all OpenCE-parity runtime configs, gametypes, docs, and third-party notices."""
    import shutil
    for src_rel, dst_rel in WINDOWS_COMPANION_FILES:
        src = root / src_rel
        dst = target_dir / dst_rel
        if src.is_file():
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(src, dst)
    wv_lic = root / WEBVIEW2_DIR / "LICENSE.txt"
    if wv_lic.is_file():
        shutil.copy2(wv_lic, target_dir / "WebView2-LICENSE.txt")


def _stage_social_ui_pngs(faber_data: Path, root: Path) -> None:
    """Copy clean editable Social Drawer PNG slices into Faber_data/ui/social/."""
    import shutil
    social_src = root / "port/assets/social"
    social_dst = faber_data / "ui" / "social"
    mapping = (
        ("social_forge_panel_header.png", "panel_header.png"),
        ("social_forge_panel_plain.png", "panel_plain.png"),
        ("social_forge_drawer_right.png", "drawer_right.png"),
        ("social_forge_side_tab_normal.png", "side_tab_normal.png"),
        ("social_forge_side_tab_focus.png", "side_tab_focus.png"),
        ("social_forge_pill_normal.png", "pill_normal.png"),
        ("social_forge_pill_active.png", "pill_active.png"),
        ("social_forge_btn_normal.png", "btn_normal.png"),
        ("social_forge_btn_focus.png", "btn_focus.png"),
    )
    if not social_src.is_dir():
        return
    social_dst.mkdir(parents=True, exist_ok=True)
    for src_name, dst_name in mapping:
        src = social_src / src_name
        if src.is_file():
            shutil.copy2(src, social_dst / dst_name)


def stage_windows_release_faber_data(target_dir: Path, root: Path = Path(".")) -> None:
    """Stage ONLY clean redistributable Faber_data assets for a release package."""
    import shutil
    faber_data = target_dir / "Faber_data"
    if faber_data.exists():
        shutil.rmtree(faber_data)
    faber_data.mkdir(parents=True, exist_ok=True)
    for sub in ("ui", "cached_tags/markers"):
        src_sub = root / "port/forge/assets" / sub
        if src_sub.is_dir():
            shutil.copytree(src_sub, faber_data / sub, dirs_exist_ok=True)
    _stage_social_ui_pngs(faber_data, root)
    (faber_data / "custom_tags").mkdir(parents=True, exist_ok=True)
    credits_src = root / "port/forge/assets/credits.md"
    if credits_src.is_file():
        shutil.copy2(credits_src, faber_data / "credits.md")
    np_src = root / "Faber_data/cosmetics/nameplates"
    if np_src.is_dir():
        np_dst = faber_data / "cosmetics/nameplates"
        np_dst.mkdir(parents=True, exist_ok=True)
        for item in sorted(np_src.glob("np_*.fnp")):
            if item.is_file():
                shutil.copy2(item, np_dst / item.name)
    armor_readme = root / "Faber_data/cosmetics/armor_packs/README.txt"
    if armor_readme.is_file():
        armor_dst = faber_data / "cosmetics/armor_packs"
        armor_dst.mkdir(parents=True, exist_ok=True)
        shutil.copy2(armor_readme, armor_dst / "README.txt")
    studio_src = root / "tools/ui_theme_studio"
    if studio_src.is_dir():
        studio_dst = faber_data / "tools/ui_theme_studio"
        studio_dst.mkdir(parents=True, exist_ok=True)
        for fname in ("server.py", "index.html", "style.css", "app.js", "Launch_UI_Studio.bat"):
            f = studio_src / fname
            if f.is_file():
                shutil.copy2(f, studio_dst / fname)
        (target_dir / "Launch_UI_Studio.bat").write_text(
            "@echo off\r\ncall \"%~dp0Faber_data\\tools\\ui_theme_studio\\Launch_UI_Studio.bat\" %*\r\n",
            encoding="utf-8",
        )
    (faber_data / "themes").mkdir(parents=True, exist_ok=True)


def stage_windows_package(root: Path = Path(".")) -> None:
    """Populate build/windows/Faber_data/, standalone companion files, and root copies."""
    import shutil
    build = root / BUILD
    faber_data = build / "Faber_data"
    faber_data.mkdir(parents=True, exist_ok=True)
    stale_opence_forge = build / "OpenCE Forge"
    if stale_opence_forge.is_dir():
        for item in stale_opence_forge.rglob("*"):
            if item.is_file():
                rel = item.relative_to(stale_opence_forge)
                dst = faber_data / rel
                if not dst.exists():
                    dst.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(item, dst)
        shutil.rmtree(stale_opence_forge, ignore_errors=True)
    for stale in (
        build / "OpenCE - Faber.exe",
        build / "OpenCE - Faber.exe.old",
        build / "OpenCE - Genesis.exe",
        build / "OpenCE - Genesis.exe.old",
        build / "FaberCE.exe.old",
        build / "halo.exe",
        build / "halo.pdb",
        root / "OpenCE - Faber.exe",
        root / "halo.exe",
    ):
        if stale.is_file():
            try:
                stale.unlink()
            except OSError:
                pass
    for sub in ("ui", "cached_tags", "custom_tags"):
        src_sub = root / "port/forge/assets" / sub
        if src_sub.is_dir():
            shutil.copytree(src_sub, faber_data / sub, dirs_exist_ok=True)
    _stage_social_ui_pngs(faber_data, root)
    (faber_data / "custom_tags").mkdir(parents=True, exist_ok=True)
    cosmetics_src = root / "Faber_data/cosmetics"
    if cosmetics_src.is_dir():
        shutil.copytree(cosmetics_src, faber_data / "cosmetics", dirs_exist_ok=True)
    credits_src = root / "port/forge/assets/credits.md"
    if credits_src.is_file():
        shutil.copy2(credits_src, faber_data / "credits.md")
    studio_src = root / "tools/ui_theme_studio"
    if studio_src.is_dir():
        studio_dst = faber_data / "tools/ui_theme_studio"
        studio_dst.mkdir(parents=True, exist_ok=True)
        for fname in ("server.py", "index.html", "style.css", "app.js", "Launch_UI_Studio.bat"):
            f = studio_src / fname
            if f.is_file():
                shutil.copy2(f, studio_dst / fname)
        (build / "Launch_UI_Studio.bat").write_text(
            "@echo off\r\ncall \"%~dp0Faber_data\\tools\\ui_theme_studio\\Launch_UI_Studio.bat\" %*\r\n",
            encoding="utf-8",
        )
    (faber_data / "themes").mkdir(parents=True, exist_ok=True)
    stage_windows_companion_files(build, root)
    exe_src = build / "FaberCE.exe"
    sdl_src = build / "SDL3.dll"
    wv_src = build / "WebView2Loader.dll"
    if exe_src.is_file():
        shutil.copyfile(exe_src, root / "FaberCE.exe")
    if sdl_src.is_file():
        shutil.copyfile(sdl_src, root / "SDL3.dll")
    if wv_src.is_file():
        shutil.copyfile(wv_src, root / "WebView2Loader.dll")


if __name__ == "__main__" and "--stage-package" in sys.argv[1:]:
    stage_windows_package()
