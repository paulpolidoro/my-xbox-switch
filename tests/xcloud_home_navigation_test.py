#!/usr/bin/env python3
from pathlib import Path


def require(condition: bool, message: str) -> None:
    if not condition:
        raise SystemExit(f"FAIL: {message}")


def main() -> None:
    source = Path("src/ui/main_activity.cpp").read_text()
    header = Path("src/ui/main_activity.h").read_text()
    makefile = Path("Makefile.switch").read_text()

    create = source.split("brls::View* MainActivity::createContentView()", 1)[1]
    create = create.split("void MainActivity::onResume()", 1)[0]
    sidebar_start = create.index("source_my_xbox_")
    cloud_start = create.index("source_cloud_")
    settings_start = create.index("lunarnx/common/settings")
    require(sidebar_start < cloud_start < settings_start,
            "Meu Xbox must be the first sidebar item and xCloud the second")
    require('brls::getStr("lunarnx/main/nav_my_xbox")' in create and
            'brls::getStr("lunarnx/common/xcloud")' in create,
            "sidebar labels must be Meu Xbox and xCloud")
    require("HomeSection section_ = HomeSection::MyXbox;" in header,
            "Meu Xbox must be the default home section")
    require("setHomeSection(HomeSection::Cloud)" in create and
            "promptCloudSearch" in source and
            "cloud_search_btn_" in create,
            "xCloud must expose a search field")
    require("fetchCloudTitles(true)" in source and
            "buildCloudLibraryViewModel" in source and
            "new CloudGameCard" in source and
            "StreamLaunchTarget::CloudTitle" in source,
            "xCloud must list entitled titles and start a cloud stream")
    require("FORTNITE" not in source,
            "the library must not inject titles outside the account catalog")
    require('hasEntitlement' in Path("src/api/xbox_api_client.cpp").read_text() and
            'library_scope", kEntitledLibraryScope' in
                Path("src/app/stream_controller.cpp").read_text(),
            "xCloud must keep only titles the signed-in plan can play")
    api = Path("src/api/xbox_api_client.cpp").read_text()
    controller = Path("src/app/stream_controller.cpp").read_text()
    require("plan_label_" in source and "fetchActiveSubscriptionName" in source and
            "offerName" in api and "userSubscriptions" in api and
            "getPlanNameFromCloudTitles" in controller,
            "the sidebar must show the account plan under the gamertag")
    require('console_subtitle": "Jogue no seu próprio console"' in
                Path("romfs/i18n/pt-BR/lunarnx.json").read_text() and
            'cloud_subtitle": "Jogos em nuvem"' in
                Path("romfs/i18n/pt-BR/lunarnx.json").read_text(),
            "home and xCloud subtitles must use the requested Portuguese copy")
    require("src/ui/cloud_game_card.cpp" in makefile and
            "src/ui/cloud_library_model.cpp" in makefile,
            "the Switch build must include the xCloud library UI")
    require("preserved_card_index" in source and
            "setContentOffsetY" in source and
            "ScrollingBehavior::NATURAL" in source and
            "rebuildCloudList(anchor)" in source,
            "loading more xCloud games must keep the current list position")

    print("xCloud home navigation tests passed")


if __name__ == "__main__":
    main()
