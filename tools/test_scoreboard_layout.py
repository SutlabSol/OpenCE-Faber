"""Regression tests for in-game scoreboard and PGCR non-overlapping layout (v3.16.2)."""

from pathlib import Path
import re


ROOT = Path(__file__).resolve().parent.parent
GAME_ENGINE_C = ROOT / "source" / "game" / "game_engine.c"
FIREFIGHT_HUD_C = ROOT / "port" / "linux" / "game" / "firefight_hud.c"


def _eval_c_int_consts(src: str) -> dict[str, int]:
    """Extract and evaluate integer enum constants from game_engine.c."""
    m = re.search(
        r"enum\s*\{\s*/\*\s*port:\s*dedicated badge lane.*?\};",
        src,
        re.DOTALL,
    )
    assert m, "Could not locate scoreboard enum block in source/game/game_engine.c"
    block = re.sub(r"/\*.*?\*/", "", m.group(0), flags=re.DOTALL)

    env: dict[str, int] = {}
    for assign in re.finditer(r"([A-Z0-9_]+)\s*=\s*([^,;]+)", block):
        name = assign.group(1)
        expr = re.sub(r"\s+", " ", assign.group(2)).strip()
        env[name] = int(eval(expr, {"__builtins__": {}}, env))

    m2 = re.search(
        r"enum\s*\{\s*SCOREBOARD_CAMPAIGN_PLACE_WIDTH\s*=.*?\};",
        src,
        re.DOTALL,
    )
    assert m2, "Could not locate campaign multiplier enum block in source/game/game_engine.c"
    block2 = re.sub(r"/\*.*?\*/", "", m2.group(0), flags=re.DOTALL)
    for assign in re.finditer(r"([A-Z0-9_]+)\s*=\s*([^,;]+)", block2):
        name, expr = assign.group(1), assign.group(2).strip()
        env[name] = int(eval(expr, {"__builtins__": {}}, env))

    scale_m = re.search(r"#define\s+SCOREBOARD_SCALE\s+([0-9.]+)f", src)
    assert scale_m, "Could not locate SCOREBOARD_SCALE"
    env["SCOREBOARD_SCALE"] = float(scale_m.group(1))
    return env


def test_scoreboard_badge_lanes_never_overlap_place_or_name():
    src = GAME_ENGINE_C.read_text(encoding="utf-8")
    c = _eval_c_int_consts(src)
    scale = c["SCOREBOARD_SCALE"]
    inset = c["SCOREBOARD_ROW_INSET_X"]

    # Mode tuples: (mode_name, place_w, badges_w, name_w, score_w, ping_w, col_w, badge_count, has_place_text)
    modes = [
        (
            "standard_mp",
            c["SCOREBOARD_PLACE_WIDTH"],
            c["SCOREBOARD_BADGES_WIDTH"],
            c["SCOREBOARD_NAME_WIDTH"],
            c["SCOREBOARD_SCORE_WIDTH"],
            c["SCOREBOARD_PING_WIDTH"],
            c["SCOREBOARD_COLUMN_WIDTH"],
            2,
            True,
        ),
        (
            "ranked_mp",
            c["SCOREBOARD_PLACE_WIDTH"],
            c["SCOREBOARD_RANKED_BADGES_WIDTH"],
            c["SCOREBOARD_NAME_WIDTH"],
            c["SCOREBOARD_SCORE_WIDTH"],
            c["SCOREBOARD_PING_WIDTH"],
            c["SCOREBOARD_RANKED_COLUMN_WIDTH"],
            3,
            True,
        ),
        (
            "spv3_coop",
            c["SCOREBOARD_PLACE_WIDTH"],
            c["SCOREBOARD_BADGES_WIDTH"],
            c["SCOREBOARD_COOP_NAME_WIDTH"],
            3 * c["SCOREBOARD_COOP_STAT_WIDTH"],
            c["SCOREBOARD_COOP_PING_WIDTH"],
            c["SCOREBOARD_COOP_COLUMN_WIDTH"],
            2,
            True,
        ),
        (
            "firefight",
            0,
            c["SCOREBOARD_FIREFIGHT_RANK_WIDTH"],
            c["SCOREBOARD_FIREFIGHT_NAME_WIDTH"],
            c["SCOREBOARD_FIREFIGHT_SCORE_WIDTH"] + 3 * c["SCOREBOARD_FIREFIGHT_STAT_WIDTH"],
            c["SCOREBOARD_FIREFIGHT_PING_WIDTH"],
            c["SCOREBOARD_FIREFIGHT_COLUMN_WIDTH"],
            2,
            False,
        ),
        (
            "campaign_score_solo",
            0,
            c["SCOREBOARD_BADGES_WIDTH"],
            c["SCOREBOARD_COLUMN_WIDTH"]
            - c["SCOREBOARD_PING_WIDTH"]
            - c["SCOREBOARD_BADGES_WIDTH"]
            - c["SCOREBOARD_CAMPAIGN_SCORE_WIDTH"],
            c["SCOREBOARD_CAMPAIGN_SCORE_WIDTH"],
            c["SCOREBOARD_PING_WIDTH"],
            c["SCOREBOARD_COLUMN_WIDTH"],
            2,
            False,
        ),
        (
            "campaign_score_coop",
            c["SCOREBOARD_CAMPAIGN_PLACE_WIDTH"],
            c["SCOREBOARD_BADGES_WIDTH"],
            c["SCOREBOARD_COLUMN_WIDTH"]
            - c["SCOREBOARD_PING_WIDTH"]
            - c["SCOREBOARD_CAMPAIGN_PLACE_WIDTH"]
            - c["SCOREBOARD_BADGES_WIDTH"]
            - c["SCOREBOARD_CAMPAIGN_SCORE_WIDTH"],
            c["SCOREBOARD_CAMPAIGN_SCORE_WIDTH"],
            c["SCOREBOARD_PING_WIDTH"],
            c["SCOREBOARD_COLUMN_WIDTH"],
            2,
            True,
        ),
        (
            "plain_coop_campaign",
            0,
            c["SCOREBOARD_BADGES_WIDTH"],
            c["SCOREBOARD_COLUMN_WIDTH"]
            - c["SCOREBOARD_PING_WIDTH"]
            - c["SCOREBOARD_BADGES_WIDTH"]
            - c["SCOREBOARD_SCORE_WIDTH"],
            c["SCOREBOARD_SCORE_WIDTH"],
            c["SCOREBOARD_PING_WIDTH"],
            c["SCOREBOARD_COLUMN_WIDTH"],
            2,
            False,
        ),
    ]

    row_left_unscaled = 100
    for (
        mode,
        place_w,
        badges_w,
        name_w,
        score_w,
        ping_w,
        col_w,
        badge_count,
        has_place_text,
    ) in modes:
        assert place_w + badges_w + name_w + score_w + ping_w == col_w, mode

        # Match C short truncation semantics from game_engine.c
        text_x0 = int(row_left_unscaled * scale)
        row_rect_x0 = text_x0 - inset
        row_rect_x1 = text_x0 + int(col_w * scale) + inset
        left_accent_x1 = row_rect_x0 + 4
        right_visor_x0 = row_rect_x1 - 5

        assert left_accent_x1 < text_x0, f"{mode}: nameplate accent bar overlaps row text start"

        ping_x0 = text_x0 + int((col_w - ping_w) * scale)
        ping_col_px = text_x0 + int(col_w * scale) - ping_x0
        assert ping_col_px >= 38, f"{mode}: ping column too narrow ({ping_col_px}px) for '999+'"
        assert right_visor_x0 > text_x0 + int(col_w * scale), (
            f"{mode}: visor strip overlaps right edge of ping column"
        )

        place_end_x = int((row_left_unscaled + place_w) * scale)
        name_x = int((row_left_unscaled + place_w + badges_w) * scale)

        for ic_sz in range(10, 15):
            if badge_count == 3:
                h3_x = name_x - ic_sz - 4
                rk_x = h3_x - ic_sz - 2
                em_x = rk_x - ic_sz - 2
                assert em_x + ic_sz < rk_x < rk_x + ic_sz < h3_x < h3_x + ic_sz < name_x, mode
                first_badge_x = em_x
            else:
                rk_x = name_x - ic_sz - 4
                em_x = rk_x - ic_sz - 2
                assert em_x + ic_sz < rk_x < rk_x + ic_sz < name_x, mode
                first_badge_x = em_x

            assert first_badge_x > left_accent_x1, (
                f"{mode} (ic={ic_sz}): leftmost badge collides with left accent bar"
            )
            if has_place_text:
                assert first_badge_x >= place_end_x, (
                    f"{mode} (ic={ic_sz}): leftmost badge {first_badge_x} overlaps place end {place_end_x}"
                )


def test_two_column_4x3_fit_and_panel_clearance():
    src = GAME_ENGINE_C.read_text(encoding="utf-8")
    c = _eval_c_int_consts(src)
    scale = c["SCOREBOARD_SCALE"]
    inset = c["SCOREBOARD_ROW_INSET_X"]

    two_col_unscaled = 2 * c["SCOREBOARD_COLUMN_WIDTH"] + c["SCOREBOARD_COLUMN_GAP"]
    assert two_col_unscaled * scale <= 640.0, "2-column standard scoreboard must fit 640x480"
    assert c["SCOREBOARD_COLUMN_GAP"] * scale > 2 * inset + 10, (
        "2-column gap must cleanly separate expanded left and right nameplate rectangles"
    )

    solo_total_left = c["SCOREBOARD_BADGES_WIDTH"] + (
        c["SCOREBOARD_COLUMN_WIDTH"]
        - c["SCOREBOARD_PING_WIDTH"]
        - c["SCOREBOARD_BADGES_WIDTH"]
        - c["SCOREBOARD_CAMPAIGN_SCORE_WIDTH"]
    )
    assert solo_total_left > c["SCOREBOARD_MULTIPLIER_TIME_LEFT"] + 35, (
        "Campaign Score Total multiplier must clear Time multiplier column"
    )


def test_no_stale_fixed_column_width_or_ranked_emblem_collision():
    src = GAME_ENGINE_C.read_text(encoding="utf-8")
    # Extract game_engine_rasterize_scoreboard body
    m = re.search(
        r"static void game_engine_rasterize_scoreboard\(.*?^static void game_engine_rasterize_in_game_score",
        src,
        re.DOTALL | re.MULTILINE,
    )
    assert m, "Could not locate game_engine_rasterize_scoreboard"
    body = m.group(0)

    # Split at row drawing loop
    loop_idx = body.find("/* each slot of the page:")
    assert loop_idx != -1
    row_loop = body[loop_idx:]
    assert "SCOREBOARD_COLUMN_WIDTH" not in row_loop, (
        "Row loop must use col_width rather than hardcoded SCOREBOARD_COLUMN_WIDTH"
    )
    assert "scoreboard_row_rectangle(&row_rect" in row_loop
    # Ensure ranked mode no longer puts emblem on the right edge of name_string
    ranked_sec = re.search(r"if \(is_ranked_mode\).*?else\s*\{", row_loop, re.DOTALL)
    assert ranked_sec, "Could not locate is_ranked_mode badge block"
    assert "scoreboard_widths.name" not in ranked_sec.group(0), (
        "Ranked mode must draw emblem in dedicated badge lane, not at right edge of Name"
    )


def test_pgcr_mvp_and_showcase_no_overlap():
    src = GAME_ENGINE_C.read_text(encoding="utf-8")
    hud_src = FIREFIGHT_HUD_C.read_text(encoding="utf-8")

    # Max rows capped at 10 (rows 8..17, bottom y = 18 * 18 = 324)
    assert "select_players_to_display(_postgame_statistic_ranking, NONE, entries, 10)" in src

    # Ranked PGCR icons must clear [MVP] badge [6..40] and Name tab [95]
    assert "(short)(46 - render.camera.viewport_bounds.x0)" in src
    assert "(short)(66 - render.camera.viewport_bounds.x0)" in src

    # Showcase panels must start below row 17 (y = 324) and end above prompt (y = 410)
    assert "real lx0 = 45.0f, ly0 = 326.0f, lx1 = 308.0f, ly1 = 406.0f;" in hud_src
    assert "real rx0 = 316.0f, ry0 = 326.0f, rx1 = 595.0f, ry1 = 406.0f;" in hud_src
