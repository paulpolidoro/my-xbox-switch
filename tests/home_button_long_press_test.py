#!/usr/bin/env python3
from pathlib import Path


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


ROOT = Path(__file__).resolve().parents[1]
session = (ROOT / "src/app/xbox_stream_session.cpp").read_text()
reader = (ROOT / "src/input/gamepad_reader.cpp").read_text()
policy = (ROOT / "src/input/home_button_gesture.h").read_text()

require("kStreamHomeLongPress{800}" in policy and
        "HomeButtonGesture::GuidePress" in policy and
        "HomeButtonGesture::SystemMenu" in policy,
        "Home must distinguish a short Guide press from the Switch long press")
require("isStreamHomeButtonPressed" not in reader and
        "consumeStreamHomeButton" in reader and
        "appletPerformSystemButtonPressing" in reader and
        "AppletSystemButtonType_HomeButtonLongPressing" in reader,
        "a Home long press must request the Switch quick menu instead of staying captured")
require("appletGetFocusState() != AppletFocusState_InFocus" in reader,
        "Home presses seen while the system owns focus must not reach the Xbox")
require("g_home_hid_reliable" in reader,
        "a missed Borealis Home edge must not leave Home stuck down")
require(reader.index("appletPerformSystemButtonPressingIfInFocus") <
        reader.index("appletPerformSystemButtonPressing("),
        "the public focused quick-menu call must be tried before the debug one")
require("consumeStreamHomeButton" in session and
        "HomeButtonGesture::GuidePress" in session and
        "HomeButtonGesture::SystemMenu" in session and
        "home_guide_frames_remaining = 0" in session,
        "the Xbox input loop must send Guide only for a short Home press")
require("const bool home_down" not in session,
        "holding Home must not keep the Xbox button asserted")

print("Home button long-press tests passed")
