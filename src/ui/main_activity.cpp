#ifdef __SWITCH__
#include "main_activity.h"
#include "cloud_game_card.h"
#include "cloud_library_model.h"
#include "stream_loading_activity.h"
#include "stream_settings_activity.h"
#include "ui_style.h"
#include "poster_loader.h"
#include "grid_navigation.h"
#include "../diagnostics.h"
#include "../platform/network_worker.h"
#include <algorithm>
#include <cctype>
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

std::string trimCopy(std::string value) {
    while (!value.empty() &&
           std::isspace(static_cast<unsigned char>(value.front()))) {
        value.erase(value.begin());
    }
    while (!value.empty() &&
           std::isspace(static_cast<unsigned char>(value.back()))) {
        value.pop_back();
    }
    return value;
}

bool cloudTitleIsNew(const api::CloudTitle& title,
                     const std::vector<api::CloudTitle>& newly) {
    for (const auto& item : newly) {
        if (!title.product_id.empty() && item.product_id == title.product_id) {
            return true;
        }
        if (!title.title_id.empty() && item.title_id == title.title_id) {
            return true;
        }
    }
    return false;
}

constexpr size_t kCloudColumns = 4;
constexpr size_t kCloudPageSize = 16;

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
    workspace->registerAction(brls::getStr("lunarnx/common/exit"),
        brls::ControllerButton::BUTTON_B,
        [this](brls::View*) -> bool {
            if (section_ == HomeSection::Cloud && !cloud_search_query_.empty()) {
                cloud_search_query_.clear();
                cloud_visible_limit_ = kCloudPageSize;
                updateSectionChrome();
                rebuildCloudList();
                return true;
            }
            brls::Application::quit();
            return true;
        });
    workspace->registerAction(brls::getStr("lunarnx/main/search_library"),
        brls::ControllerButton::BUTTON_Y,
        [this](brls::View*) -> bool {
            if (section_ != HomeSection::Cloud) return false;
            promptCloudSearch();
            return true;
        }, true);

    auto* sidebar = new brls::Box(brls::Axis::COLUMN);
    sidebar->setWidth(250);
    sidebar->setPadding(24, 18, 24, 18);
    sidebar->setBackgroundColor(p.surface);

    source_my_xbox_ = makeSidebarButton(
        brls::getStr("lunarnx/main/nav_my_xbox"), true, UiIcon::Console);
    source_my_xbox_->registerClickAction([this](brls::View*) -> bool {
        setHomeSection(HomeSection::MyXbox);
        return true;
    });
    sidebar->addView(source_my_xbox_);
    source_cloud_ = makeSidebarButton(
        brls::getStr("lunarnx/common/xcloud"), false, UiIcon::Cloud);
    source_cloud_->registerClickAction([this](brls::View*) -> bool {
        setHomeSection(HomeSection::Cloud);
        return true;
    });
    sidebar->addView(source_cloud_);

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
    plan_label_ = makeMutedLabel("", 12);
    plan_label_->setSingleLine(true);
    plan_label_->setWidth(214);
    plan_label_->setHeight(16);
    plan_label_->setMarginTop(2);
    plan_label_->setVisibility(brls::Visibility::GONE);
    account->addView(plan_label_);
    sidebar->addView(account);
    workspace->addView(sidebar);

    content_scroll_ = new brls::ScrollingFrame();
    content_scroll_->setGrow(1.0f);
    content_scroll_->setBackgroundColor(p.background);
    content_scroll_->setScrollingBehavior(brls::ScrollingBehavior::CENTERED);
    auto* root = new brls::Box(brls::Axis::COLUMN);
    root->setPadding(24, 42, 32, 42);
    root->setBackgroundColor(p.background);
    content_scroll_->setContentView(root);
    workspace->addView(content_scroll_);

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
    if (can_use_console_api && !ctrl_->isMockMode()) {
        auto alive = alive_;
        auto ctrl = ctrl_;
        auto* plan_label = plan_label_;
        lunar::platform::startNetworkWorker(
            "subscription-plan", [alive, ctrl, plan_label]() {
                const std::string plan = ctrl->fetchActiveSubscriptionName();
                brls::sync([alive, plan_label, plan]() {
                    if (!alive->load() || !plan_label || plan.empty()) return;
                    plan_label->setText(plan);
                    plan_label->setVisibility(brls::Visibility::VISIBLE);
                });
            });
    }

    auto* content_header = new brls::Box(brls::Axis::ROW);
    content_header->setHeight(68);
    content_header->setAlignItems(brls::AlignItems::CENTER);
    auto* content_labels = new brls::Box(brls::Axis::COLUMN);
    content_labels->setGrow(1.0f);
    content_title_ = new brls::Label();
    content_title_->setFontSize(25);
    content_title_->setTextColor(p.text);
    content_labels->addView(content_title_);
    content_subtitle_ = makeMutedLabel("", 13);
    content_labels->addView(content_subtitle_);
    content_header->addView(content_labels);

    cloud_search_btn_ = new brls::Button();
    styleSecondaryButton(cloud_search_btn_);
    cloud_search_btn_->setWidth(320);
    cloud_search_btn_->setMarginRight(12);
    cloud_search_btn_->setVisibility(brls::Visibility::GONE);
    cloud_search_btn_->registerClickAction([this](brls::View*) -> bool {
        promptCloudSearch();
        return true;
    });
    content_header->addView(cloud_search_btn_);

    auto* refreshBtn = new brls::Button();
    refresh_btn_ = refreshBtn;
    stylePrimaryButton(refreshBtn);
    refreshBtn->registerClickAction([this](brls::View*) -> bool {
        refreshCurrentSource();
        return true;
    });
    content_header->addView(refreshBtn);
    root->addView(content_header);
    updateSectionChrome();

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
    // The in-stream menu edits config.json without a completion callback.
    applyStreamSettings(loadStreamSettings());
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
    auto alive = alive_;
    brls::Application::pushActivity(
        new StreamSettingsActivity(
            ctrl_, loadStreamSettings(),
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

const char* MainActivity::sectionEyebrowKey() const {
    return section_ == HomeSection::Cloud
        ? "lunarnx/main/cloud_section"
        : "lunarnx/main/remote_section";
}

void MainActivity::highlightHomeSection() {
    if (source_my_xbox_) {
        setSidebarButtonActive(source_my_xbox_, section_ == HomeSection::MyXbox);
    }
    if (source_cloud_) {
        setSidebarButtonActive(source_cloud_, section_ == HomeSection::Cloud);
    }
}

void MainActivity::updateSectionChrome() {
    highlightHomeSection();
    const bool cloud = section_ == HomeSection::Cloud;
    if (content_title_) {
        content_title_->setText(brls::getStr(cloud
            ? "lunarnx/common/xcloud"
            : "lunarnx/main/nav_my_xbox"));
    }
    if (content_subtitle_) {
        content_subtitle_->setText(brls::getStr(cloud
            ? "lunarnx/main/cloud_subtitle"
            : "lunarnx/main/console_subtitle"));
    }
    if (refresh_btn_) {
        refresh_btn_->setText(brls::getStr(cloud
            ? "lunarnx/main/refresh_library"
            : "lunarnx/main/find_xbox"));
    }
    if (cloud_search_btn_) {
        cloud_search_btn_->setVisibility(cloud
            ? brls::Visibility::VISIBLE
            : brls::Visibility::GONE);
        cloud_search_btn_->setText(cloud_search_query_.empty()
            ? brls::getStr("lunarnx/main/search_library")
            : brls::getStr("lunarnx/main/search_query", cloud_search_query_));
    }
}

void MainActivity::setHomeSection(HomeSection section) {
    if (section_ == section) return;
    section_ = section;
    updateSectionChrome();
    if (!console_list_) return;

    if (section == HomeSection::Cloud) {
        lunar::diagnosticLog("ui-main", "xCloud section selected");
        if (!ctrl_->getCloudTitles().empty()) {
            refreshCloudTitles();
            return;
        }
        if (ctrl_->restoreCloudTitlesFromCache()) {
            refreshCloudTitles();
            if (status_) {
                status_->setText(brls::getStr("lunarnx/main/cloud_cache_loaded"));
            }
            return;
        }
        refreshCurrentSource();
        return;
    }

    if (!ctrl_->getConsoles().empty()) {
        refreshConsoles();
    } else if (fetching_consoles_->load()) {
        setListLoading(brls::getStr("lunarnx/main/searching_consoles"),
                       brls::getStr("lunarnx/main/console_fetch_detail"));
    } else {
        setConsoleListMessage(ctrl_->hasCredentials()
            ? brls::getStr("lunarnx/main/press_find_xbox")
            : brls::getStr("lunarnx/main/sign_in_then_xbox"));
    }
}

void MainActivity::refreshCurrentSource() {
    if (section_ == HomeSection::Cloud) {
        if (fetching_cloud_->load()) return;
        lunar::diagnosticLog(
            "ui-main", "Refresh xCloud has_credentials=%s cloud=%s",
            ctrl_->hasCredentials() ? "true" : "false",
            ctrl_->hasCloudAccess() ? "true" : "false");
        if (!ctrl_->hasCredentials()) {
            if (status_) status_->setText(brls::getStr("lunarnx/main/sign_in_cloud"));
            setConsoleListMessage(brls::getStr("lunarnx/main/sign_in_cloud"));
            return;
        }
        if (fetching_cloud_->exchange(true)) return;

        if (status_) status_->setText(brls::getStr("lunarnx/main/loading_cloud"));
        setFetchControlsEnabled(false);
        setListLoading(
            ctrl_->hasCloudAccess()
                ? brls::getStr("lunarnx/main/loading_cloud_library")
                : brls::getStr("lunarnx/main/refreshing_cloud_access"),
            brls::getStr("lunarnx/main/cloud_fetch_detail"));

        auto alive = alive_;
        auto ctrl = ctrl_;
        auto fetching = fetching_cloud_;
        auto* self = this;
        const bool started = lunar::platform::startNetworkWorker(
            "find-xcloud", [alive, ctrl, fetching, self]() {
                const bool ok = ctrl->fetchCloudTitles(true);
                std::string error = ctrl->getCloudTitleFetchError();
                const bool used_cached_fallback = ok && !error.empty();
                const bool restored_cache = !ok && ctrl->restoreCloudTitlesFromCache();
                brls::sync([self, alive, fetching, ok, used_cached_fallback,
                            restored_cache, error = std::move(error)]() {
                    fetching->store(false);
                    if (!alive->load()) return;
                    self->setFetchControlsEnabled(true);
                    if (self->section_ != HomeSection::Cloud) return;
                    if (ok || restored_cache) {
                        self->refreshCloudTitles();
                        if ((used_cached_fallback || restored_cache) && self->status_) {
                            self->status_->setText(brls::getStr(
                                "lunarnx/main/cloud_cache_refresh_failed"));
                        }
                    } else {
                        if (self->status_) {
                            self->status_->setText(
                                brls::getStr("lunarnx/main/load_cloud_failed"));
                        }
                        self->setConsoleListMessage(error.empty()
                            ? brls::getStr("lunarnx/main/cloud_entitlement_failed")
                            : error);
                    }
                });
            });
        if (!started) {
            fetching_cloud_->store(false);
            setFetchControlsEnabled(true);
            if (status_) {
                status_->setText(brls::getStr("lunarnx/main/cloud_request_failed"));
            }
            setConsoleListMessage(brls::getStr("lunarnx/main/network_worker_failed"));
        }
        return;
    }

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
                if (self->section_ != HomeSection::MyXbox) return;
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

void MainActivity::startCloudTitleStream(const std::string& title_id,
                                         const std::string& title_name) {
    if (!status_) return;
    if (connecting_->exchange(true)) {
        lunar::diagnosticLog("ui-main", "xCloud play ignored: startup already active");
        return;
    }
    const auto stream_state = ctrl_->getState();
    if (stream_state == app::StreamState::Connecting ||
        stream_state == app::StreamState::Streaming) {
        connecting_->store(false);
        return;
    }

    PosterLoader::instance().beginBatch();
    lunar::diagnosticLog("ui-main", "xCloud begin title=%s name=%s",
                         title_id.c_str(), title_name.c_str());
    status_->setText(brls::getStr("lunarnx/main/starting_xcloud", title_name));

    StreamLaunchRequest request;
    request.target = StreamLaunchTarget::CloudTitle;
    request.target_id = title_id;
    request.display_name = title_name;
    request.width = stream_width_;
    request.height = stream_height_;
    request.bitrate_kbps = stream_bitrate_kbps_;
    request.options.video_backend = video_backend_;
    request.options.post_process_mode = post_process_mode_;
    request.options.dithering_enabled = dithering_enabled_;

    auto alive = alive_;
    auto connecting = connecting_;
    auto* status = status_;
    auto completion = [alive, connecting, status, title_name](
                          StreamLaunchResult result, const std::string& detail) {
        connecting->store(false);
        if (!alive->load() || !status) return;
        if (result == StreamLaunchResult::Started) {
            status->setText(brls::getStr("lunarnx/main/streaming_title", title_name));
        } else if (result == StreamLaunchResult::Cancelled) {
            status->setText(brls::getStr("lunarnx/main/xcloud_cancelled"));
        } else {
            status->setText(detail.empty()
                ? brls::getStr("lunarnx/main/xcloud_failed", title_name)
                : brls::getStr("lunarnx/main/retry_detail", detail));
        }
    };

    brls::Application::pushActivity(
        new StreamLoadingActivity(ctrl_, std::move(request), std::move(completion)),
        brls::TransitionAnimation::NONE);
}

void MainActivity::refreshCloudTitles() {
    if (!console_list_ || section_ != HomeSection::Cloud) return;
    if (ctrl_->getCloudTitles().empty()) {
        setConsoleListMessage(ctrl_->getCloudTitleFetchError().empty()
            ? brls::getStr("lunarnx/main/no_cloud_found")
            : ctrl_->getCloudTitleFetchError());
        return;
    }
    rebuildCloudList();
}

void MainActivity::rebuildCloudList(size_t preserved_card_index) {
    if (!console_list_ || section_ != HomeSection::Cloud) return;

    const bool preserve_scroll =
        preserved_card_index != static_cast<size_t>(-1) && content_scroll_;
    const float saved_offset = preserve_scroll
        ? content_scroll_->getContentOffsetY()
        : 0.0f;
    // Moving focus to the search button recenters a CENTERED frame at the
    // top. Load-more keeps the current offset and only restores that mode
    // after the previous page's last card has focus again.
    if (preserve_scroll) {
        content_scroll_->setScrollingBehavior(brls::ScrollingBehavior::NATURAL);
    }

    cloud_poster_batch_ = PosterLoader::instance().beginBatch();
    prepareConsoleListForReplacement(
        cloud_search_btn_ ? cloud_search_btn_ : refresh_btn_);

    const auto newly = ctrl_->getNewCloudTitles();
    auto view_model = buildCloudLibraryViewModel(
        ctrl_->getCloudTitles(),
        ctrl_->getRecentCloudTitles(),
        newly,
        cloud_search_query_,
        CloudLibraryFilter::All,
        CloudLibrarySort::Title,
        cloud_visible_limit_);
    if (status_) {
        status_->setText(brls::getStr(
            cloud_search_query_.empty()
                ? "lunarnx/main/library_count"
                : "lunarnx/main/search_count",
            view_model.total_matches));
    }
    if (view_model.items.empty()) {
        setConsoleListMessage(cloud_search_query_.empty()
            ? brls::getStr("lunarnx/main/no_cloud_titles")
            : brls::getStr("lunarnx/main/no_search_matches", cloud_search_query_));
        if (preserve_scroll) {
            content_scroll_->setContentOffsetY(saved_offset, false);
            content_scroll_->setScrollingBehavior(brls::ScrollingBehavior::CENTERED);
        }
        return;
    }

    std::vector<std::vector<brls::View*>> navigation_rows;
    if (refresh_btn_ || cloud_search_btn_) {
        navigation_rows.push_back({cloud_search_btn_, refresh_btn_});
    }

    std::vector<brls::View*> cards;
    brls::Box* row = nullptr;
    std::vector<brls::View*> navigation_row;
    for (size_t index = 0; index < view_model.items.size(); ++index) {
        if (index % kCloudColumns == 0) {
            if (row) {
                console_list_->addView(row);
                navigation_rows.push_back(std::move(navigation_row));
                navigation_row.clear();
            }
            row = new brls::Box(brls::Axis::ROW);
            row->setAlignItems(brls::AlignItems::FLEX_START);
        }
        const auto& title = view_model.items[index];
        auto* card = new CloudGameCard(
            title,
            cloudTitleIsNew(title, newly),
            cloud_poster_batch_,
            [this](const api::CloudTitle& selected) {
                startCloudTitleStream(
                    selected.title_id,
                    selected.name.empty() ? selected.title_id : selected.name);
            });
        row->addView(card);
        navigation_row.push_back(card);
        cards.push_back(card);
    }
    if (row) {
        console_list_->addView(row);
        navigation_rows.push_back(std::move(navigation_row));
    }

    if (view_model.total_matches > view_model.items.size()) {
        auto* more = new brls::Button();
        styleSecondaryButton(more);
        more->setWidth(420);
        more->setMarginTop(8);
        more->setText(brls::getStr(
            "lunarnx/main/show_more_games",
            view_model.total_matches - view_model.items.size()));
        const size_t anchor = view_model.items.empty()
            ? 0
            : view_model.items.size() - 1;
        more->registerClickAction([this, anchor](brls::View*) -> bool {
            cloud_visible_limit_ += kCloudPageSize;
            rebuildCloudList(anchor);
            return true;
        });
        console_list_->addView(more);
        navigation_rows.push_back({more});
    }
    wireVerticalGridNavigation(navigation_rows);
    if (preserve_scroll && !cards.empty()) {
        const size_t index = std::min(preserved_card_index, cards.size() - 1);
        brls::Application::giveFocus(cards[index]);
        content_scroll_->setContentOffsetY(saved_offset, false);
        content_scroll_->setScrollingBehavior(brls::ScrollingBehavior::CENTERED);
    }
}

void MainActivity::promptCloudSearch() {
    if (section_ != HomeSection::Cloud) {
        if (status_) status_->setText(brls::getStr("lunarnx/main/switch_to_xcloud"));
        return;
    }
    auto alive = alive_;
    brls::Application::getImeManager()->openForText(
        [this, alive](const std::string& text) {
            if (!alive->load()) return;
            cloud_search_query_ = trimCopy(text);
            cloud_visible_limit_ = kCloudPageSize;
            updateSectionChrome();
            if (section_ == HomeSection::Cloud) refreshCloudTitles();
        },
        brls::getStr("lunarnx/main/search_ime_title"),
        brls::getStr("lunarnx/main/search_ime_hint"),
        64,
        cloud_search_query_,
        0);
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
    eyebrow->setText(brls::getStr(sectionEyebrowKey()));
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
    eyebrow->setText(brls::getStr(sectionEyebrowKey()));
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
    const bool allow = enabled &&
        !fetching_consoles_->load() &&
        !fetching_cloud_->load();
    const auto state = allow
        ? brls::ButtonState::ENABLED
        : brls::ButtonState::DISABLED;
    if (refresh_btn_) refresh_btn_->setState(state);
    if (cloud_search_btn_) cloud_search_btn_->setState(state);
}

void MainActivity::prepareConsoleListForReplacement(brls::View* preferred_focus) {
    if (!console_list_) return;

    if (console_list_->isChildFocused()) {
        brls::View* stable_focus = preferred_focus ? preferred_focus : refresh_btn_;
        if (stable_focus) brls::Application::giveFocus(stable_focus);
    }

    wireVerticalGridNavigation({{cloud_search_btn_, refresh_btn_}});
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
    // Opening another activity before the pop below would make it close the
    // wrong screen.
    brls::Application::blockInputs();

    auto ctrl = ctrl_;
    bool started = lunar::platform::startNetworkWorker("sign-out", [ctrl]() {
        ctrl->signOut();
        brls::sync([]() {
            brls::Application::unblockInputs();
            brls::Application::popActivity(brls::TransitionAnimation::NONE);
        });
    });
    if (!started) {
        brls::Application::unblockInputs();
        alive_->store(true);
        signout_running_ = false;
        if (status_) {
            status_->setText(brls::getStr("lunarnx/main/sign_out_worker_failed"));
        }
    }
}

} // namespace lunar::ui
#endif
