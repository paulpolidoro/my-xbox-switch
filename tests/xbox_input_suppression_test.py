#!/usr/bin/env python3
from pathlib import Path
import re


source = Path("src/app/xbox_stream_session.cpp").read_text()


def require(condition: bool, message: str) -> None:
    if not condition:
        raise SystemExit(f"FAIL: {message}")


sample = re.search(
    r"void XboxStreamSession::sampleInput\(.*?\n\}\n", source, re.DOTALL)
require(sample is not None, "Xbox input sampling must stay in sampleInput")
body = sample.group(0)
route = body.find("gamepad_state = input_router_.route(gamepad_state);")
publish = body.find("input_accumulator_.publish(gamepad_state")
require(route >= 0 and publish > route,
        "Xbox must apply input ownership before publishing the sampled state")
require("xinput_.encode(input_snapshot->state)" in source,
        "Xbox packets must be encoded from the routed input snapshot")
require("input_suppressed" not in source,
        "Xbox must not retain a second boolean suppression path")

print("Xbox input ownership test passed")
