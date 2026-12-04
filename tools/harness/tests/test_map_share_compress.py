"""Custom Edition (MHS1) V2 map sharing compression (map_share.c): capability negotiation, piece-level deflate at
level 3 with per-piece raw fallback, strict inflate against zip bombs and trailing garbage, rejection of unnegotiated
compressed frames, and clean request slot reuse."""

import sys
import tempfile
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools"))
import mcc_test_support  # noqa: E402
from harness import CHECK_FAILED, build, constant, enum_with, function, mutated, read, run, structure  # noqa: E402

CASES = [
    "round-trip-compressed",
    "incompressible-fallback",
    "unnegotiated-rejected",
    "zip-bomb-rejected",
    "corrupt-and-trailing-rejected",
    "slot-reuse-after-compressed",
]

NEGATIVE_CONTROLS = {
    "unbounded-inflate": (
        ("rc == Z_STREAM_END && stream.avail_in == 0 && (unsigned long)stream.total_out == out_bytes",
         "(rc == Z_STREAM_END || rc == Z_BUF_ERROR) && (unsigned long)stream.total_out == out_bytes"),
        "inflate_piece",
        "zip-bomb-rejected",
    ),
    "unnegotiated-accepted": (
        ("!config_boolean(\"network.map_share_compress\") || !(connection->remote_codecs & MAP_SHARE_CODEC_ZLIB)",
         "0"),
        "frame_block_compressed",
        "unnegotiated-rejected",
    ),
}

FUNCTIONS = (
    "put_long",
    "get_long",
    "request_find",
    "request_remove",
    "finish_piece",
    "inflate_piece",
    "frame_capabilities",
    "frame_block",
    "frame_block_compressed",
    "serving_compress_piece",
)

_zlib_dir = tempfile.TemporaryDirectory(prefix="halo-harness-zlib-")


def _zlib_objects():
    return tuple(str(p) for p in mcc_test_support.compile_zlib(Path(_zlib_dir.name), m32=True))


def generated(fault=None, faulty_function=None):
    header = read("port/linux/game/map_share.h")
    source = read("port/linux/game/map_share.c")
    config = "#define P2P_MAP_SHARE_PORT %d\n" % constant(read("port/linux/src/p2p.h"), "P2P_MAP_SHARE_PORT")
    config += "#define P2P_PLAYER_KEY_HASH_SIZE %d\n" % constant(
        read("port/linux/src/p2p.h"), "P2P_PLAYER_KEY_HASH_SIZE")
    config += "#define HALO_PORT_MAXIMUM_NETWORK_MACHINES %d\n" % constant(
        read("port/linux/include/halo_port_limits.h"), "HALO_PORT_MAXIMUM_NETWORK_MACHINES")
    config += "#define MAP_SHARE_CODEC_ZLIB %d\n" % constant(source, "MAP_SHARE_CODEC_ZLIB")
    config += "#define MAP_SHARE_ZLEVEL %d\n" % constant(source, "MAP_SHARE_ZLEVEL")
    config += enum_with(header, "MAP_SHARE_HASH_BYTES") + "\n"
    for member in ("OFFER_TIMEOUT", "_frame_block", "_have_none", "_download_none", "_file_awaiting_hashes",
                   "_connection_connecting"):
        config += enum_with(source, member) + "\n"
    for name in ("distributed_map_share_request", "download_file", "source", "download", "request", "serving",
                 "connection", "host_machine", "map_share_globals"):
        config += structure(source, name) + "\n"
    text = ""
    for name in FUNCTIONS:
        code = function(source, name)
        if fault and name == faulty_function:
            code = mutated(code, *fault)
        text += code + "\n"
    return (("config.inc", config), ("under_test.inc", text))


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(
        build("map_share_compress", generated(), extra_sources=_zlib_objects(), extra_flags=mcc_test_support.ZLIB_FLAGS),
        case,
    )
    assert status == 0, output


@pytest.mark.parametrize("control", NEGATIVE_CONTROLS)
def test_negative_control(control):
    fault, faulty_function, case = NEGATIVE_CONTROLS[control]
    status, output = run(
        build("map_share_compress", generated(fault, faulty_function), extra_sources=_zlib_objects(),
              extra_flags=mcc_test_support.ZLIB_FLAGS),
        case,
    )
    assert status == CHECK_FAILED, f"map_share.c with a fault ({control}) passed '{case}': the test cannot see it"
