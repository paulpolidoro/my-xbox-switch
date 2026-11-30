#!/usr/bin/env python3
from pathlib import Path


def require(condition, message):
    if not condition:
        raise SystemExit(f"FAIL: {message}")


def main():
    platform = Path("src/ui/platform_activity.cpp").read_text()
    ps = Path("src/ui/ps_activity.cpp").read_text()
    xbox = Path("src/ui/main_activity.cpp").read_text()

    require(Path("romfs/img/platform/xbox.png").is_file() and
            Path("romfs/img/platform/playstation.png").is_file() and
            Path("res/platform/xbox.svg").is_file() and
            Path("res/platform/playstation.svg").is_file(),
            "platform logo sources and runtime images must be packaged")

    require("makePlatformTile" in platform and
            "tile->setFocusable" not in platform and
            "tile->registerClickAction" in platform and
            'img/platform/xbox.png' in platform and
            'img/platform/playstation.png' in platform and
            "setImageFromRes" in platform,
            "platform selection must use whole-focus branded platform tiles")
    require("makeAppFrame" in platform and
            "workspace->setPadding(28, 48, 24, 48)" in platform and
            "makeSidebarButton" not in platform,
            "platform selection must use the centered sidebar-free Stitch layout")
    require("BUTTON_X" in platform and "BUTTON_Y" in platform,
            "settings and About must remain reachable through controller actions")
    require("new StreamSettingsActivity(nullptr, loadStreamSettings(), {}," in platform and
            "StreamSettingsScope::Global" in platform,
            "platform selection must expose global settings without constructing a controller")
    require("savedFileExists(lunar::get_token_path())" in platform and
            "savedFileExists(lunar::get_ps_credentials_path())" in platform and
            "savedFileExists(lunar::get_psn_token_path())" in platform,
            "platform tiles must show conservative saved-account readiness without networking")
    require("content_title_ = new brls::Label()" not in ps and
            "content_subtitle_ = makeMutedLabel" not in ps,
            "PS source pages must not duplicate their section headings")

    create = xbox.split("brls::View* MainActivity::createContentView()", 1)[1]
    create_fn = create.split("void MainActivity::onResume()", 1)[0]
    require("BUTTON_B" in create_fn and "Application::quit" in create_fn,
            "Xbox B action must exit the app from the home screen")
    require("resetToAuthActivity" in xbox and "confirmSignOut" in xbox,
            "sign-out remains available from the dedicated sidebar action")
    require("exit_navigation_ready_at_" in platform and
            "now < exit_navigation_ready_at_" in platform,
            "platform exit must ignore a held Back input after a child activity closes")

    require("openBrowserDiagnostic" not in platform and
            "https://www.baidu.com" not in platform and
            "new DevToolsActivity" not in platform and
            "new AboutActivity" in platform and
            "lunarnx/common/about" in platform,
            "platform home must keep About available without a development-tools tile")

    print("Platform navigation UI tests passed")


if __name__ == "__main__":
    main()
