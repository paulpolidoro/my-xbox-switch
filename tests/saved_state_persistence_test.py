#!/usr/bin/env python3
from pathlib import Path


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


ROOT = Path(__file__).resolve().parents[1]


def read(path: str) -> str:
    return (ROOT / path).read_text()


atomic = read("src/common/atomic_file.h")
token_store = read("src/auth/token_store.cpp")
controller = read("src/app/stream_controller.cpp")
settings = read("src/ui/stream_settings_activity.cpp")
i18n = read("src/ui/i18n.cpp")
mapping = read("src/input/button_mapping.cpp")
mapping_activity = read("src/ui/button_mapping_activity.cpp")
reader = read("src/input/gamepad_reader.cpp")
main_activity = read("src/ui/main_activity.cpp")
auth = read("src/auth/auth_manager.cpp")
loading = read("src/ui/stream_loading_activity.cpp")

require("inline bool writeFileAtomically" in atomic and
        "inline void removeFileAndBackup" in atomic,
        "saved files need one shared atomic writer")
for name, source in (("token store", token_store), ("stream settings", settings),
                     ("language", i18n), ("button mapping", mapping)):
    require("writeFileAtomically(" in source,
            f"{name} must not truncate its file when the app closes mid-write")
require('fopen((path + ".bak").c_str(), "r")' in token_store,
        "token loading must recover the backup left by an interrupted save")
require(controller.count("removeFileAndBackup(lunar::get_token_path())") == 2,
        "sign-out and expired sign-in must also delete the token backup")

require("loadSavedButtonMapping(profile)" in mapping_activity,
        "the mapping editor must not save the A/B swap into the custom mapping")
require("loadButtonMapping(mapping_profile_)" in reader,
        "stream input must still apply the A/B swap")

on_resume = main_activity[main_activity.index("void MainActivity::onResume()"):]
on_resume = on_resume[:on_resume.index("\n}\n")]
require("applyStreamSettings(loadStreamSettings())" in on_resume,
        "settings saved from the stream menu must reach the next stream")
require("lunarnx/settings/vibration" in settings,
        "settings must expose the vibration switch")

require("if (hasUsableStreamingTokens()) return true;" in auth,
        "the refresh cooldown must not fail a stream when tokens are still usable")
require("cloud_unavailable_ = !cloud_token_.valid();" in auth,
        "accounts without xCloud must not re-derive every token on each request")
require("html_body" in auth,
        "captive portal pages must not be treated as a rejected sign-in")

require("context->state.cancelRequested()" in loading and
        "request.bitrate_kbps,\n                                        cancelled)" in loading,
        "Cancel on the loading page must reach the connection attempt")

print("Saved state persistence tests passed")
