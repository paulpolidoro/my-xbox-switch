#ifdef __SWITCH__
#include "main_activity.h"
#include "stream_loading_activity.h"
#include "stream_settings_activity.h"
#include "ui_style.h"
#include "poster_loader.h"
#include "grid_navigation.h"
#include "../diagnostics.h"
#include "../platform/network_worker.h"
#include <utility>
#include <vector>
#include <string>

namespace lunar::ui {

namespace {

std::string streamStateText(app::StreamState state, const std::string& info) {
    if (!info.empty()) return info;
    switch (state) {
        case app::StreamState::Authenticating:
            return brls::getStr("lunarnx/main/authenticating");
        case app::StreamState::Connecting:
            return brls::getStr("lunarnx/main/connecting");
        case app::StreamState::Streaming:
            return brls::getStr("lunarnx/common/streaming");
        case app::StreamState::Disconnected:
            return brls::getStr("lunarnx/common/disconnected");
        case app::StreamState::Error:
            return brls::getStr("lunarnx/common/connection_failed");
        case app::StreamState::Idle:
        default: return "";
    }
}

} // namespace

MainActivity::MainActivity(std::shared_ptr<app::StreamController> ctrl) : ctrl_(std::move(ctrl)) {
    applyStreamSettings(loadStreamSettings());
}

MainActivity::~MainActivity() {
    alive_->store(false);
    PosterLoader::instance().beginBatch();
    if (connecting_->load()) {
        auto ctrl = ctrl_;
        lunar::platform::startNetworkWorker("stop-stream", [ctrl]() {
            ctrl->stopStream(false);
        });
    }
}

void MainActivity::applyStreamSettings(const StreamSettingsSnapshot& settings) {
    stream_width_ = settings.width;
    stream_height_ = settings.height;
    stream_bitrate_kbps_ = settings.bitrate_kbps;
    preferred_xbox_ip_ = settings.preferred_xbox_ip;
    preferred_game_language_ = settings.preferred_game_language;
    video_backend_ = settings.video_backend;
    post_process_mode_ = settings.post_process_mode;
    dithering_enabled_ = settings.dithering_enabled;
    vibration_enabled_ = settings.vibration_enabled;
    rumble_strength_percent_ = settings.rumble_strength_percent;
    ctrl_->setPreferredConsoleIp(preferred_xbox_ip_);
    ctrl_->setDefaultVideoBackend(video_backend_);
    ctrl_->setRumbleEnabled(vibration_enabled_);
    ctrl_->setRumbleStrengthPercent(rumble_strength_percent_);
    ctrl_->setPreferredGameLanguage(
        resolvePreferredGameLanguage(preferred_game_language_));
}

brls::View* MainActivity::createContentView() {
    lunar::diagnosticLog("ui-main", "MainActivity create has_credentials=%s consoles=%zu",
                         ctrl_->hasCredentials() ? "true" : "false",
                         ctrl_->getConsoles().size());

    const auto& p = uiPalette();

    auto* workspace = new brls::Box(brls::Axis::ROW);
    workspace->setBackgroundColor(p.background);
    workspace->registerAction(brls::getStr("lunarnx/common/back"),
        brls::ControllerButton::BUTTON_B,
        [](brls::View*) -> bool {
            brls::Application::quit();
            return true;
        });

    auto* sidebar = new brls::Box(brls::Axis::COLUMN);
    sidebar->setWidth(250);
    sidebar->setPadding(24, 18, 24, 18);
    sidebar->setBackgroundColor(p.surface);

    auto* settings_btn = makeSidebarButton(
        brls::getStr("lunarnx/common/settings"), false, UiIcon::Settings);
    settings_btn->registerClickAction([this](brls::View*) -> bool {
        openStreamSettings();
        return true;
    });
    sidebar->addView(settings_btn);
    auto* sign_out_btn = makeSidebarButton(brls::getStr("lunarnx/common/sign_out"),
        false, UiIcon::SignOut);
    sign_out_btn->registerClickAction([this](brls::View*) -> bool {
        confirmSignOut();
        return true;
    });
    sidebar->addView(sign_out_btn);

    auto* account = new brls::Box(brls::Axis::COLUMN);
    account->setGrow(1.0f);
    account->setJustifyContent(brls::JustifyContent::FLEX_END);
    account->addView(makeMutedLabel(brls::getStr("lunarnx/common/account"), 12));
    gamer_tag_ = new brls::Label();
    gamer_tag_->setFontSize(15);
    gamer_tag_->setTextColor(p.text);
    gamer_tag_->setSingleLine(true);
    account->addView(gamer_tag_);
    sidebar->addView(account);
    workspace->addView(sidebar);

    auto* scroll = new brls::ScrollingFrame();
    scroll->setGrow(1.0f);
    scroll->setBackgroundColor(p.background);
    scroll->setScrollingBehavior(brls::ScrollingBehavior::CENTERED);
    auto* root = new brls::Box(brls::Axis::COLUMN);
    root->setPadding(24, 42, 32, 42);
    root->setBackgroundColor(p.background);
    scroll->setContentView(root);
    workspace->addView(scroll);

    const bool can_use_console_api = ctrl_->hasCredentials();
    if (ctrl_->isMockMode()) {
        gamer_tag_->setText(brls::getStr("lunarnx/common/mock_mode"));
    } else if (can_use_console_api) {
        std::string gamertag = ctrl_->getGamertag();
        gamer_tag_->setText(gamertag.empty()
            ? brls::getStr("lunarnx/common/signed_in_microsoft")
            : gamertag);
    } else {
        gamer_tag_->setText(brls::getStr("lunarnx/common/not_signed_in"));
    }

    auto* content_header = new brls::Box(brls::Axis::ROW);
    content_header->setHeight(68);
    content_header->setAlignItems(brls::AlignItems::CENTER);
    auto* content_labels = new brls::Box(brls::Axis::COLUMN);
    content_labels->setGrow(1.0f);
    content_title_ = new brls::Label();
    content_title_->setFontSize(25);
    content_title_->setTextColor(p.text);
    content_title_->setText(brls::getStr("lunarnx/common/remote_play"));
    content_labels->addView(content_title_);
    content_subtitle_ = makeMutedLabel(brls::getStr("lunarnx/main/remote_section"), 13);
    content_labels->addView(content_subtitle_);
    content_header->addView(content_labels);

    auto* refreshBtn = new brls::Button();
    refresh_btn_ = refreshBtn;
    stylePrimaryButton(refreshBtn);
    refreshBtn->setText(brls::getStr("lunarnx/main/find_xbox"));
    refreshBtn->registerClickAction([this](brls::View*) -> bool {
        refreshCurrentSource();
        return true;
    });
    content_header->addView(refreshBtn);
    root->addView(content_header);

    console_list_ = new brls::Box(brls::Axis::COLUMN);
    console_list_->setMarginBottom(18);
    root->addView(console_list_);

    if (!ctrl_->getConsoles().empty()) {
        refreshConsoles();
    } else {
        setConsoleListMessage(ctrl_->hasCredentials()
            ? brls::getStr("lunarnx/main/press_find_xbox")
            : brls::getStr("lunarnx/main/sign_in_then_xbox"));
    }

    status_ = new brls::Label();
    status_->setText("");
    status_->setFontSize(13);
    status_->setTextColor(p.text_muted);
    status_->setHeight(34);
    status_->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    status_->setVerticalAlign(brls::VerticalAlign::CENTER);
    root->addView(status_);
    installStateCallback();

    if (ctrl_->isMockMode()) {
        lunar::diagnosticLog("ui-main",
                             "Mock mode ready consoles=%zu (auto-connect disabled)",
                             ctrl_->getConsoles().size());
        if (status_) {
            status_->setText(brls::getStr("lunarnx/main/mock_ready"));
        }
    } else if (can_use_console_api && ctrl_->getConsoles().empty()) {
        refreshCurrentSource();
    }
    return makeAppFrame(brls::getStr("lunarnx/common/app_name"), workspace);
}

void MainActivity::onResume() {
    installStateCallback();
}

void MainActivity::installStateCallback() {
    auto alive = alive_;
    auto* status = status_;
    ctrl_->setStateCallback([alive, status](app::StreamState state,
                                            const std::string& info) {
        brls::sync([alive, status, text = streamStateText(state, info)]() {
            if (!alive->load() || !status) return;
            status->setText(text);
        });
    });
}

void MainActivity::openStreamSettings() {
    StreamSettingsSnapshot snapshot;
    snapshot.width = stream_width_;
    snapshot.height = stream_height_;
    snapshot.bitrate_kbps = stream_bitrate_kbps_;
    snapshot.preferred_xbox_ip = preferred_xbox_ip_;
    snapshot.swap_face_buttons = loadStreamSettings().swap_face_buttons;
    snapshot.preferred_game_language = preferred_game_language_;
    snapshot.video_backend = video_backend_;
    snapshot.post_process_mode = post_process_mode_;
    snapshot.dithering_enabled = dithering_enabled_;
    snapshot.vibration_enabled = vibration_enabled_;
    snapshot.rumble_strength_percent = rumble_strength_percent_;

    auto alive = alive_;
    brls::Application::pushActivity(
        new StreamSettingsActivity(
            ctrl_, snapshot,
            [this, alive](const StreamSettingsSnapshot& updated) {
                if (!alive->load()) return;
                applyStreamSettings(updated);
                if (status_) {
                    status_->setText(brls::getStr(
                        "lunarnx/main/settings_ready",
                        stream_height_,
                        stream::videoBackendOverlayName(video_backend_)));
                }
            }),
        brls::TransitionAnimation::NONE);
}

void MainActivity::refreshCurrentSource() {
    if (fetching_consoles_->load()) return;

    lunar::diagnosticLog(
        "ui-main", "Find My Xbox click has_credentials=%s mock=%s fetching=%s",
        ctrl_->hasCredentials() ? "true" : "false",
        ctrl_->isMockMode() ? "true" : "false",
        fetching_consoles_->load() ? "true" : "false");
    if (!ctrl_->hasCredentials()) {
        if (status_) status_->setText(brls::getStr("lunarnx/main/sign_in_xbox"));
        return;
    }
    if (fetching_consoles_->exchange(true)) return;

    if (status_) status_->setText(brls::getStr("lunarnx/main/looking_consoles"));
    setFetchControlsEnabled(false);
    setListLoading(brls::getStr("lunarnx/main/searching_consoles"),
                   brls::getStr("lunarnx/main/console_fetch_detail"));

    auto alive = alive_;
    auto ctrl = ctrl_;
    auto fetching = fetching_consoles_;
    auto* self = this;
    bool started = lunar::platform::startNetworkWorker(
        "find-xbox", [alive, ctrl, fetching, self]() {
            bool ok = ctrl->fetchConsoles();
            std::string error = ctrl->getConsoleFetchError();
            lunar::diagnosticLog("ui-main", "Find My Xbox worker done ok=%s error=%s",
                                 ok ? "true" : "false", error.c_str());
            brls::sync([self, alive, fetching, ok, error = std::move(error)]() {
                fetching->store(false);
                if (!alive->load()) return;
                self->setFetchControlsEnabled(true);
                if (ok) {
                    self->refreshConsoles();
                } else {
                    if (self->status_) {
                        self->status_->setText(
                            brls::getStr("lunarnx/main/load_consoles_failed"));
                    }
                    self->setConsoleListMessage(
                        error.empty()
                            ? brls::getStr("lunarnx/main/consoles_empty")
                            : error);
                }
            });
        });
    if (!started) {
        fetching_consoles_->store(false);
        setFetchControlsEnabled(true);
        if (status_) {
            status_->setText(brls::getStr("lunarnx/main/console_request_failed"));
        }
        setConsoleListMessage(brls::getStr("lunarnx/main/network_worker_failed"));
    }
}

void MainActivity::startConsoleStream(const std::string& server_id,
                                      const std::string& console_name) {
    if (!status_) return;
    if (connecting_->exchange(true)) {
        lunar::diagnosticLog("ui-main", "Connect ignored: startup already active");
        return;
    }
    const auto stream_state = ctrl_->getState();
    if (stream_state == app::StreamState::Connecting ||
        stream_state == app::StreamState::Streaming) {
        connecting_->store(false);
        lunar::diagnosticLog("ui-main", "Connect ignored state=%d connecting=%s",
                             static_cast<int>(stream_state),
                             connecting_->load() ? "true" : "false");
        return;
    }

    PosterLoader::instance().beginBatch();

    lunar::diagnosticLog("ui-main", "Connect begin server=%s name=%s",
                         server_id.c_str(), console_name.c_str());
    status_->setText(brls::getStr("lunarnx/main/connecting_to", console_name));

    StreamLaunchRequest request;
    request.target = StreamLaunchTarget::HomeConsole;
    request.target_id = server_id;
    request.display_name = console_name;
    request.width = stream_width_;
    request.height = stream_height_;
    request.bitrate_kbps = stream_bitrate_kbps_;
    request.options.video_backend = video_backend_;
    request.options.post_process_mode = post_process_mode_;
    request.options.dithering_enabled = dithering_enabled_;

    auto alive = alive_;
    auto connecting = connecting_;
    auto* status = status_;
    auto completion = [alive, connecting, status, console_name](
                          StreamLaunchResult result, const std::string& detail) {
        connecting->store(false);
        if (!alive->load() || !status) return;
        if (result == StreamLaunchResult::Started) {
            status->setText(brls::getStr("lunarnx/main/streaming_title", console_name));
        } else if (result == StreamLaunchResult::Cancelled) {
            status->setText(brls::getStr("lunarnx/main/startup_cancelled"));
        } else {
            status->setText(detail.empty()
                ? brls::getStr("lunarnx/main/console_connection_failed", console_name)
                : brls::getStr("lunarnx/main/console_retry_detail", detail));
        }
    };

    brls::Application::pushActivity(
        new StreamLoadingActivity(ctrl_, std::move(request), std::move(completion)),
        brls::TransitionAnimation::NONE);
}

void MainActivity::refreshConsoles() {
    if (!console_list_) return;
    const auto& p = uiPalette();
    console_list_->setVisibility(brls::Visibility::VISIBLE);
    PosterLoader::instance().beginBatch();
    prepareConsoleListForReplacement(refresh_btn_);

    auto consoles = ctrl_->getConsoles();
    if (consoles.empty()) {
        setConsoleListMessage(ctrl_->getConsoleFetchError().empty()
            ? brls::getStr("lunarnx/main/no_consoles")
            : ctrl_->getConsoleFetchError());
        return;
    }

    if (status_) {
        status_->setText(brls::getStr("lunarnx/main/consoles_found",
                                      consoles.size()));
    }

    std::vector<std::vector<brls::View*>> navigation_rows;
    if (refresh_btn_) navigation_rows.push_back({refresh_btn_});
    for (auto& c : consoles) {
        bool on = c.power_state == "On";
        bool can_connect = on || c.power_state == "ConnectedStandby";

        auto* item = makeUiCard(brls::Axis::ROW);
        item->setHeight(92);
        item->setPadding(8, 16, 8, 16);
        item->setMarginBottom(12);
        item->setAlignItems(brls::AlignItems::CENTER);
        item->setFocusable(can_connect);
        item->setHighlightCornerRadius(10);
        auto* glyph = new ConsoleGlyphView(c.console_type, can_connect);
        glyph->setWidth(82);
        glyph->setHeight(72);
        item->addView(glyph);

        auto* details = new brls::Box(brls::Axis::COLUMN);
        details->setGrow(1.0f);
        details->setPadding(6, 16, 6, 16);

        auto* name = new brls::Label();
        name->setText(c.name.empty()
            ? brls::getStr("lunarnx/main/xbox_console")
            : c.name);
        name->setFontSize(20);
        name->setTextColor(p.text);
        name->setSingleLine(true);
        name->setVerticalAlign(brls::VerticalAlign::CENTER);
        details->addView(name);

        auto* meta = makeMutedLabel(
                (c.console_type.empty() ? "Xbox" : c.console_type) +
                "  /  " +
                (on ? brls::getStr("lunarnx/common/ready")
                    : (can_connect ? brls::getStr("lunarnx/common/standby")
                                   : brls::getStr("lunarnx/common/offline"))),
            14);
        meta->setHeight(28);
        meta->setVerticalAlign(brls::VerticalAlign::CENTER);
        details->addView(meta);

        item->addView(details);

        std::string server_id = c.id;
        std::string console_name = c.name.empty()
            ? brls::getStr("lunarnx/main/xbox_console")
            : c.name;
        if (can_connect) {
            item->registerClickAction(
                [this, server_id, console_name](brls::View*) -> bool {
                    startConsoleStream(server_id, console_name);
                    return true;
                });
        }

        console_list_->addView(item);
        if (can_connect) navigation_rows.push_back({item});
    }
    wireVerticalGridNavigation(navigation_rows);
}

void MainActivity::setConsoleListMessage(const std::string& message) {
    if (!console_list_) return;
    console_list_->setVisibility(brls::Visibility::VISIBLE);
    PosterLoader::instance().beginBatch();
    prepareConsoleListForReplacement(refresh_btn_);

    const auto& p = uiPalette();
    auto* card = makeUiCard(brls::Axis::COLUMN);
    card->setHeight(148);
    card->setJustifyContent(brls::JustifyContent::CENTER);
    card->setAlignItems(brls::AlignItems::CENTER);

    auto* eyebrow = new brls::Label();
    eyebrow->setText(brls::getStr("lunarnx/main/remote_section"));
    eyebrow->setFontSize(12);
    eyebrow->setTextColor(p.accent);
    eyebrow->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    card->addView(eyebrow);

    auto* label = new brls::Label();
    label->setText(message);
    label->setFontSize(14);
    label->setTextColor(p.text_muted);
    label->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    card->addView(label);
    console_list_->addView(card);
}

void MainActivity::setListLoading(const std::string& title,
                                  const std::string& detail) {
    if (!console_list_) return;
    console_list_->setVisibility(brls::Visibility::VISIBLE);
    PosterLoader::instance().beginBatch();
    prepareConsoleListForReplacement(refresh_btn_);

    const auto& p = uiPalette();
    auto* card = makeUiCard(brls::Axis::ROW);
    card->setHeight(168);
    card->setPadding(24, 30, 24, 30);
    card->setAlignItems(brls::AlignItems::CENTER);

    auto* spinner = new brls::ProgressSpinner();
    spinner->setWidth(76);
    spinner->setHeight(76);
    card->addView(spinner);

    auto* copy = new brls::Box(brls::Axis::COLUMN);
    copy->setGrow(1.0f);
    copy->setPadding(8, 0, 8, 28);

    auto* eyebrow = new brls::Label();
    eyebrow->setText(brls::getStr("lunarnx/main/remote_section"));
    eyebrow->setFontSize(12);
    eyebrow->setTextColor(p.accent);
    copy->addView(eyebrow);

    auto* title_label = new brls::Label();
    title_label->setText(title);
    title_label->setFontSize(20);
    title_label->setTextColor(p.text);
    copy->addView(title_label);

    auto* detail_label = new brls::Label();
    detail_label->setText(detail);
    detail_label->setFontSize(13);
    detail_label->setTextColor(p.text_muted);
    copy->addView(detail_label);

    card->addView(copy);
    console_list_->addView(card);
}

void MainActivity::setFetchControlsEnabled(bool enabled) {
    const auto state = enabled
        ? brls::ButtonState::ENABLED
        : brls::ButtonState::DISABLED;
    if (refresh_btn_) refresh_btn_->setState(state);
}

void MainActivity::prepareConsoleListForReplacement(brls::View* preferred_focus) {
    if (!console_list_) return;

    if (console_list_->isChildFocused()) {
        brls::View* stable_focus = preferred_focus ? preferred_focus : refresh_btn_;
        if (stable_focus) brls::Application::giveFocus(stable_focus);
    }

    wireVerticalGridNavigation({{refresh_btn_}});
    console_list_->clearViews();
}

void MainActivity::confirmSignOut() {
    auto* dialog = new brls::Dialog(
        brls::getStr("lunarnx/common/sign_out_confirm_message"));
    dialog->addButton(brls::getStr("lunarnx/common/cancel"), []() {});
    dialog->addButton(brls::getStr("lunarnx/common/sign_out"),
        [this]() { resetToAuthActivity(); });
    dialog->open();
}

void MainActivity::resetToAuthActivity() {
    if (signout_running_.exchange(true)) return;
    alive_->store(false);
    if (status_) status_->setText(brls::getStr("lunarnx/main/signing_out"));

    auto ctrl = ctrl_;
    bool started = lunar::platform::startNetworkWorker("sign-out", [ctrl]() {
        ctrl->signOut();
        brls::sync([]() {
            brls::Application::popActivity(brls::TransitionAnimation::NONE);
        });
    });
    if (!started) {
        signout_running_ = false;
        if (status_) {
            status_->setText(brls::getStr("lunarnx/main/sign_out_worker_failed"));
        }
    }
}

} // namespace lunar::ui
#endif
