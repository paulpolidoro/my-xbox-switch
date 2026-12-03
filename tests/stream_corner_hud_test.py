#!/usr/bin/env python3
import json
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def require(condition: bool, message: str) -> None:
    if not condition:
        raise SystemExit(f"FAIL: {message}")


def main() -> None:
    view = (ROOT / "src/ui/stream_view.cpp").read_text()
    settings = (ROOT / "src/ui/stream_settings_activity.cpp").read_text()
    hud = (ROOT / "src/ui/stream_hud.cpp").read_text()
    session = (ROOT / "src/app/xbox_stream_session.cpp").read_text()
    estimator = (ROOT / "src/webrtc/network_path_estimator.h").read_text()
    portuguese = json.loads(
        (ROOT / "romfs/i18n/pt-BR/lunarnx.json").read_text())

    require("showExitHintIfNeeded" in view and
            'brls::getStr("lunarnx/stream/exit_hint")' in view,
            "the exit toast must appear when the stream picture opens")
    require("quality_hud_->setDetachedPosition(18, 16)" in view and
            "ORIGINAL_WINDOW_WIDTH - 18 - 112, 16" in view,
            "quality stays top-left and FPS stays top-right")
    require("show_connection_quality" in settings and
            "show_stream_fps" in settings,
            "both indicators must be settings toggles")
    require("nvgRoundedRect" in hud and "bar_heights[4]" in hud,
            "connection quality must draw four signal bars")
    require('brls::getStr("lunarnx/stream/fps_readout"' in hud,
            "the FPS readout must use the console frame counter text")
    require("connectionQualityBars" in estimator and
            "setConnectionQualityBars" in session,
            "the antenna must follow the live network-path window")
    require(portuguese["stream"]["exit_hint"] ==
            "Pressiona + e - para sair",
            "the Portuguese exit toast must use the requested wording")
    require(portuguese["settings"]["show_connection_quality"] ==
            "Exibir qualidade da conexão" and
            portuguese["settings"]["show_stream_fps"] == "Exibir FPS",
            "the Portuguese settings labels must match the requested options")

    print("stream corner HUD tests passed")


if __name__ == "__main__":
    main()
