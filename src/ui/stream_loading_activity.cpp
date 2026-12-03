#ifdef __SWITCH__
#include "stream_loading_activity.h"

#include "stream_settings_activity.h"
#include "stream_view.h"
#include "ui_style.h"
#include "../diagnostics.h"
#include "../platform/network_worker.h"

#include <exception>
#include <utility>

namespace lunar::ui {
namespace {

constexpr size_t kConnectStreamStackSize = 8 * 1024 * 1024;

std::string stateText(app::StreamState state, const std::string& info) {
    if (!info.empty()) return info;
    switch (state) {
        case app::StreamState::Authenticating:
            return brls::getStr("lunarnx/loading/refreshing_credentials");
        case app::StreamState::Connecting:
            return brls::getStr("lunarnx/loading/negotiating");
        case app::StreamState::Streaming:
            return brls::getStr("lunarnx/loading/stream_ready");
        case app::StreamState::Disconnected:
            return brls::getStr("lunarnx/loading/startup_stopped");
        case app::StreamState::Error:
            return brls::getStr("lunarnx/common/connection_failed");
        case app::StreamState::Idle:
        default:
            return brls::getStr("lunarnx/loading/preparing_session");
    }
}

class ConnectionLoadingBar : public brls::View {
public:
    ConnectionLoadingBar() {
        setWidth(460);
        setHeight(12);
        setFocusable(false);
        setHideHighlight(true);
        setMarginTop(22);
    }

    void willAppear(bool resetState) override {
        (void)resetState;
        restartAnimation();
    }

    void willDisappear(bool resetState) override {
        (void)resetState;
        progress_.stop();
    }

    void draw(NVGcontext* vg, float x, float y, float width, float height,
              brls::Style style, brls::FrameContext* ctx) override {
        (void)style;
        (void)ctx;
        const auto& palette = uiPalette();
        const float radius = height * 0.5f;
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, width, height, radius);
        nvgFillColor(vg, nvgRGBA(255, 255, 255, 36));
        nvgFill(vg);

        const float travel = progress_.getValue();
        const float segment = width * 0.34f;
        const float segment_x = x - segment + (width + segment) * travel;
        nvgSave(vg);
        nvgScissor(vg, x, y, width, height);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, segment_x, y, segment, height, radius);
        nvgFillColor(vg, palette.accent);
        nvgFill(vg);
        nvgResetScissor(vg);
        nvgRestore(vg);
    }

private:
    brls::Animatable progress_{0.0f};

    void restartAnimation() {
        progress_.reset(0.0f);
        progress_.stop();
        progress_.setEndCallback([this](bool done) {
            if (done) restartAnimation();
        });
        progress_.addStep(1.0f, 1300, brls::EasingFunction::linear);
        progress_.start();
    }
};

brls::Visibility shownWhen(bool shown) {
    return shown ? brls::Visibility::VISIBLE : brls::Visibility::GONE;
}

} // namespace

struct StreamLoadingActivity::CancelContext {
    ConnectionCancelState state;
    std::atomic<bool> alive{true};
    std::atomic<bool> finished{false};
    CompletionCallback completion;
    std::string cancel_detail;
    std::string target_id;
};

StreamLoadingActivity::StreamLoadingActivity(
    std::shared_ptr<app::StreamController> ctrl,
    StreamLaunchRequest request,
    CompletionCallback completion)
    : ctrl_(std::move(ctrl)),
      request_(std::move(request)),
      cancel_context_(std::make_shared<CancelContext>()) {
    connection_debug_ = loadStreamSettings().connection_debug;
    cancel_context_->completion = std::move(completion);
    cancel_context_->cancel_detail =
        brls::getStr("lunarnx/main/startup_cancelled");
    cancel_context_->target_id = request_.target_id;
}

StreamLoadingActivity::~StreamLoadingActivity() {
    cancel_context_->alive = false;
}

brls::View* StreamLoadingActivity::createContentView() {
    const bool cloud = request_.target == StreamLaunchTarget::CloudTitle;
    const auto& p = uiPalette();

    auto* root = new brls::Box(brls::Axis::COLUMN);
    root->setWidth(brls::Application::ORIGINAL_WINDOW_WIDTH);
    root->setHeight(brls::Application::ORIGINAL_WINDOW_HEIGHT);
    root->setPadding(30, 48, 24, 48);
    root->setBackgroundColor(nvgRGB(16, 16, 16));
    root->setFocusable(true);
    root->setHideHighlight(true);

    // The destination page owns focus, so repeated A presses cannot reach the
    // Play button on MainActivity while startup is in progress.
    root->registerClickAction([this](brls::View*) -> bool {
        if (failure_pending_->load()) acknowledgeFailure();
        return true;
    });
    root->registerAction(brls::getStr("lunarnx/loading/cancel_action"),
        brls::ControllerButton::BUTTON_B,
        [this](brls::View*) -> bool {
            if (failure_pending_->load()) acknowledgeFailure();
            else requestCancel();
            return true;
        });
    auto acknowledge_error = [this](brls::View*) -> bool {
        if (!failure_pending_->load()) return false;
        acknowledgeFailure();
        return true;
    };
    for (auto button : {
             brls::ControllerButton::BUTTON_X,
             brls::ControllerButton::BUTTON_Y,
             brls::ControllerButton::BUTTON_START,
             brls::ControllerButton::BUTTON_BACK,
             brls::ControllerButton::BUTTON_LB,
             brls::ControllerButton::BUTTON_RB,
             brls::ControllerButton::BUTTON_LT,
             brls::ControllerButton::BUTTON_RT,
             brls::ControllerButton::BUTTON_LSB,
             brls::ControllerButton::BUTTON_RSB,
             brls::ControllerButton::BUTTON_UP,
             brls::ControllerButton::BUTTON_RIGHT,
             brls::ControllerButton::BUTTON_DOWN,
             brls::ControllerButton::BUTTON_LEFT,
             brls::ControllerButton::BUTTON_NAV_UP,
             brls::ControllerButton::BUTTON_NAV_RIGHT,
             brls::ControllerButton::BUTTON_NAV_DOWN,
             brls::ControllerButton::BUTTON_NAV_LEFT,
         }) {
        root->registerAction("", button, acknowledge_error, true);
    }

    auto* header = new brls::Box(brls::Axis::ROW);
    header->setHeight(58);
    header->setAlignItems(brls::AlignItems::CENTER);

    auto* brand = new brls::Label();
    brand->setText(brls::getStr("lunarnx/common/app_name"));
    brand->setFontSize(26);
    brand->setTextColor(p.accent);
    brand->setVerticalAlign(brls::VerticalAlign::CENTER);
    header->addView(brand);

    auto* product = new brls::Label();
    product->setText(cloud
        ? brls::getStr("lunarnx/common/xbox_cloud_gaming")
        : brls::getStr("lunarnx/common/xbox_remote_play"));
    product->setFontSize(15);
    product->setTextColor(p.text_muted);
    product->setHorizontalAlign(brls::HorizontalAlign::RIGHT);
    product->setVerticalAlign(brls::VerticalAlign::CENTER);
    product->setGrow(1.0f);
    header->addView(product);
    root->addView(header);

    auto* stage = new brls::Box(brls::Axis::COLUMN);
    stage->setGrow(1.0f);
    stage->setJustifyContent(brls::JustifyContent::CENTER);
    stage->setAlignItems(brls::AlignItems::CENTER);

    loading_card_ = new brls::Box(brls::Axis::COLUMN);
    loading_card_->setWidth(780);
    loading_card_->setPadding(34, 46, 30, 46);
    loading_card_->setBackgroundColor(p.card);
    loading_card_->setBorderThickness(1);
    loading_card_->setBorderColor(p.border);
    loading_card_->setCornerRadius(8);
    loading_card_->setAlignItems(brls::AlignItems::CENTER);
    loading_card_->setJustifyContent(brls::JustifyContent::CENTER);
    loading_card_->setHeight(connection_debug_ ? 430 : 220);
    const auto step_visibility = shownWhen(connection_debug_);
    const auto simple_visibility = shownWhen(!connection_debug_);

    auto* eyebrow = new brls::Label();
    eyebrow->setText(brls::getStr("lunarnx/loading/starting"));
    eyebrow->setFontSize(14);
    eyebrow->setTextColor(p.accent);
    eyebrow->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    eyebrow->setVisibility(step_visibility);
    loading_card_->addView(eyebrow);

    auto* title = new brls::Label();
    title->setWidth(688);
    title->setHeight(52);
    title->setText(cloud
        ? brls::getStr("lunarnx/loading/launching", request_.display_name)
        : brls::getStr("lunarnx/loading/connecting_to", request_.display_name));
    title->setFontSize(30);
    title->setTextColor(p.text);
    title->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    title->setVerticalAlign(brls::VerticalAlign::CENTER);
    title->setVisibility(step_visibility);
    loading_card_->addView(title);

    auto* target = new brls::Label();
    target->setWidth(688);
    target->setHeight(30);
    target->setText(cloud
        ? brls::getStr("lunarnx/loading/creating_cloud")
        : brls::getStr("lunarnx/loading/waking_xbox"));
    target->setFontSize(16);
    target->setTextColor(p.text_muted);
    target->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    target->setVerticalAlign(brls::VerticalAlign::CENTER);
    target->setVisibility(step_visibility);
    loading_card_->addView(target);

    auto* spinner = new brls::ProgressSpinner(brls::ProgressSpinnerSize::LARGE);
    spinner->setWidth(88);
    spinner->setHeight(88);
    spinner->setVisibility(step_visibility);
    loading_card_->addView(spinner);

    status_ = new brls::Label();
    status_->setWidth(688);
    status_->setHeight(48);
    status_->setText(cloud
        ? brls::getStr("lunarnx/loading/preparing_cloud")
        : brls::getStr("lunarnx/loading/preparing_remote"));
    status_->setFontSize(19);
    status_->setTextColor(p.text);
    status_->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    status_->setVerticalAlign(brls::VerticalAlign::CENTER);
    status_->setVisibility(step_visibility);
    loading_card_->addView(status_);

    detail_ = new brls::Label();
    detail_->setWidth(688);
    detail_->setHeight(44);
    detail_->setText(brls::getStr("lunarnx/loading/pipeline"));
    detail_->setFontSize(14);
    detail_->setTextColor(p.accent);
    detail_->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    detail_->setVerticalAlign(brls::VerticalAlign::CENTER);
    detail_->setVisibility(step_visibility);
    loading_card_->addView(detail_);

    auto* wait_hint = new brls::Label();
    wait_hint->setWidth(688);
    wait_hint->setText(brls::getStr("lunarnx/loading/first_connection"));
    wait_hint->setFontSize(13);
    wait_hint->setTextColor(p.text_muted);
    wait_hint->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    wait_hint->setVisibility(step_visibility);
    loading_card_->addView(wait_hint);

    simple_status_ = new brls::Label();
    simple_status_->setWidth(688);
    simple_status_->setHeight(64);
    simple_status_->setText(cloud
        ? brls::getStr("lunarnx/loading/connecting_cloud")
        : brls::getStr("lunarnx/loading/connecting_console"));
    simple_status_->setFontSize(28);
    simple_status_->setTextColor(p.text);
    simple_status_->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    simple_status_->setVerticalAlign(brls::VerticalAlign::CENTER);
    simple_status_->setVisibility(simple_visibility);
    loading_card_->addView(simple_status_);

    auto* loading_bar = new ConnectionLoadingBar();
    loading_bar->setVisibility(simple_visibility);
    loading_card_->addView(loading_bar);

    error_card_ = new brls::Box(brls::Axis::COLUMN);
    error_card_->setWidth(780);
    error_card_->setHeight(390);
    error_card_->setPadding(30, 54, 30, 54);
    error_card_->setBackgroundColor(p.card);
    error_card_->setBorderThickness(1);
    error_card_->setBorderColor(p.border);
    error_card_->setCornerRadius(8);
    error_card_->setAlignItems(brls::AlignItems::CENTER);
    error_card_->setVisibility(brls::Visibility::GONE);

    auto* error_eyebrow = new brls::Label();
    error_eyebrow->setText(brls::getStr("lunarnx/loading/error_eyebrow"));
    error_eyebrow->setFontSize(14);
    error_eyebrow->setTextColor(p.error);
    error_eyebrow->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    error_card_->addView(error_eyebrow);

    auto* error_mark = new brls::Label();
    error_mark->setWidth(66);
    error_mark->setHeight(66);
    error_mark->setText("!");
    error_mark->setFontSize(32);
    error_mark->setTextColor(p.error);
    error_mark->setBackgroundColor(p.surface_alt);
    error_mark->setCornerRadius(4);
    error_mark->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    error_mark->setVerticalAlign(brls::VerticalAlign::CENTER);
    error_card_->addView(error_mark);

    auto* error_title = new brls::Label();
    error_title->setWidth(672);
    error_title->setHeight(54);
    error_title->setText(brls::getStr("lunarnx/loading/error_title"));
    error_title->setFontSize(28);
    error_title->setTextColor(p.text);
    error_title->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    error_title->setVerticalAlign(brls::VerticalAlign::CENTER);
    error_card_->addView(error_title);

    error_detail_ = new brls::Label();
    error_detail_->setWidth(672);
    error_detail_->setHeight(104);
    error_detail_->setFontSize(15);
    error_detail_->setTextColor(p.text_muted);
    error_detail_->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    error_detail_->setVerticalAlign(brls::VerticalAlign::CENTER);
    error_card_->addView(error_detail_);

    auto* error_hint = new brls::Label();
    error_hint->setWidth(672);
    error_hint->setText(brls::getStr("lunarnx/loading/error_hint"));
    error_hint->setFontSize(14);
    error_hint->setTextColor(p.accent);
    error_hint->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    error_card_->addView(error_hint);

    stage->addView(loading_card_);
    stage->addView(error_card_);
    root->addView(stage);

    footer_ = new brls::Label();
    footer_->setHeight(34);
    footer_->setText(brls::getStr("lunarnx/loading/footer_cancel"));
    footer_->setFontSize(14);
    footer_->setTextColor(p.text_muted);
    footer_->setHorizontalAlign(brls::HorizontalAlign::RIGHT);
    footer_->setVerticalAlign(brls::VerticalAlign::CENTER);
    root->addView(footer_);

    return root;
}

void StreamLoadingActivity::onContentAvailable() {
    auto context = cancel_context_;
    auto* self = this;
    ctrl_->setStateCallback([context, self](app::StreamState state,
                                            const std::string& info) {
        std::string text = stateText(state, info);
        brls::sync([context, self, state, text = std::move(text)]() {
            if (!context->alive.load()) return;
            if (!self->connection_debug_ || context->state.cancelRequested()) return;
            if (self->status_) self->status_->setText(text);
            if (self->detail_ && state == app::StreamState::Streaming) {
                self->detail_->setText(brls::getStr("lunarnx/loading/opening_view"));
            }
        });
    });

    // Match page-first navigation used by streaming clients: queue connection
    // startup only after Borealis has created the destination page.
    brls::sync([context, self]() {
        if (!context->alive.load()) return;
        self->startConnection();
    });
}

void StreamLoadingActivity::startConnection() {
    auto context = cancel_context_;
    if (started_->exchange(true) || context->state.cancelRequested() ||
        context->finished.load()) {
        return;
    }

    const bool cloud = request_.target == StreamLaunchTarget::CloudTitle;
    lunar::diagnosticLog("ui-stream-start", "worker schedule type=%s target=%s",
                         cloud ? "cloud" : "home", request_.target_id.c_str());

    auto ctrl = ctrl_;
    auto request = request_;
    auto* self = this;
    context->state.markWorkerStarted();
    bool worker_started = lunar::platform::startNetworkWorker(
        cloud ? "connect-xcloud" : "connect-stream",
        [context, ctrl, request = std::move(request), self]() {
            const bool is_cloud = request.target == StreamLaunchTarget::CloudTitle;
            bool ok = false;
            std::string error;
            auto cancelled = [context]() {
                return context->state.cancelRequested();
            };
            try {
                ok = is_cloud
                    ? ctrl->startCloudStream(request.target_id,
                                             request.width,
                                             request.height,
                                             request.options,
                                             request.bitrate_kbps,
                                             cancelled)
                    : ctrl->startStream(request.target_id,
                                        request.width,
                                        request.height,
                                        request.options,
                                        request.bitrate_kbps,
                                        cancelled);
            } catch (const std::exception& e) {
                error = std::string("Unexpected connection failure: ") + e.what();
                lunar::persistentEventLog(
                    "ui-stream-start", "worker exception target=%s detail=%s",
                    request.target_id.c_str(), e.what());
            } catch (...) {
                error = "Unexpected connection failure";
                lunar::persistentEventLog(
                    "ui-stream-start", "worker unknown exception target=%s",
                    request.target_id.c_str());
            }
            if (!ok && error.empty()) error = ctrl->getLastStreamError();
            context->state.markWorkerDone();

            if (context->state.cancelRequested()) {
                if (context->state.tryClaimCleanup()) {
                    runCancelCleanup(context, ctrl);
                }
                return;
            }

            if (!context->alive.load()) {
                if (ok) {
                    lunar::platform::startNetworkWorker("stop-orphan-stream", [ctrl]() {
                        ctrl->stopStream(false);
                    });
                }
                return;
            }
            brls::sync([context, ctrl, self, ok, error = std::move(error)]() {
                if (!context->alive.load()) return;
                if (context->state.cancelRequested()) {
                    scheduleCancelCleanup(context, ctrl);
                    return;
                }
                self->handleConnectionResult(ok, error);
            });
        },
        kConnectStreamStackSize);

    if (!worker_started) {
        context->state.markWorkerStartFailed();
        handleConnectionResult(false, brls::getStr("lunarnx/loading/worker_failed"));
    }
}

void StreamLoadingActivity::runCancelCleanup(
    const std::shared_ptr<CancelContext>& context,
    const std::shared_ptr<app::StreamController>& ctrl) noexcept {
    lunar::persistentEventLog(
        "ui-stream-start", "cancel cleanup begin target=%s",
        context->target_id.c_str());
    try {
        ctrl->stopStream(false);
    } catch (const std::exception& e) {
        lunar::persistentEventLog(
            "ui-stream-start", "cancel cleanup exception target=%s detail=%s",
            context->target_id.c_str(), e.what());
    } catch (...) {
        lunar::persistentEventLog(
            "ui-stream-start", "cancel cleanup unknown exception target=%s",
            context->target_id.c_str());
    }

    brls::sync([context]() {
        if (!context->alive.load() || context->finished.exchange(true)) return;
        lunar::persistentEventLog(
            "ui-stream-start", "cancel cleanup pop target=%s",
            context->target_id.c_str());
        if (context->completion) {
            context->completion(StreamLaunchResult::Cancelled,
                                context->cancel_detail);
        }
        brls::Application::popActivity(brls::TransitionAnimation::NONE);
    });
}

bool StreamLoadingActivity::scheduleCancelCleanup(
    const std::shared_ptr<CancelContext>& context,
    const std::shared_ptr<app::StreamController>& ctrl) {
    if (!context->state.tryClaimCleanup()) return true;

    const bool started = lunar::platform::startNetworkWorker(
        "cancel-connect", [context, ctrl]() {
            runCancelCleanup(context, ctrl);
        });
    if (!started) {
        context->state.releaseCleanupClaim();
        lunar::persistentEventLog(
            "ui-stream-start", "cancel cleanup worker failed target=%s",
            context->target_id.c_str());
        return false;
    }
    return true;
}

void StreamLoadingActivity::requestCancel() {
    if (failure_pending_->load()) {
        acknowledgeFailure();
        return;
    }
    auto context = cancel_context_;
    if (context->finished.load()) return;

    if (!context->state.requestCancel()) {
        lunar::diagnosticLog(
            "ui-stream-start", "cancel repeated worker_done=%s cleanup=%s target=%s",
            context->state.workerDone() ? "true" : "false",
            context->state.cleanupClaimed() ? "true" : "false",
            request_.target_id.c_str());
        if (!scheduleCancelCleanup(context, ctrl_) && status_) {
            const std::string failed = brls::getStr("lunarnx/loading/cancel_failed");
            if (connection_debug_) status_->setText(failed);
            else if (simple_status_) simple_status_->setText(failed);
        }
        return;
    }

    lunar::diagnosticLog("ui-stream-start", "cancel requested target=%s",
                         request_.target_id.c_str());
    if (connection_debug_) {
        if (status_) status_->setText(brls::getStr("lunarnx/loading/cancelling"));
        if (detail_) detail_->setText(brls::getStr("lunarnx/loading/stopping"));
    } else if (simple_status_) {
        simple_status_->setText(brls::getStr("lunarnx/loading/cancelling"));
    }

    ctrl_->requestStop();
    if (!context->state.workerStarted()) {
        finish(StreamLaunchResult::Cancelled, context->cancel_detail);
        returnToMain();
        return;
    }

    if (!scheduleCancelCleanup(context, ctrl_)) {
        const std::string failed = brls::getStr("lunarnx/loading/cancel_failed");
        if (connection_debug_) {
            if (status_) status_->setText(failed);
        } else if (simple_status_) {
            simple_status_->setText(failed);
        }
    }
}

void StreamLoadingActivity::handleConnectionResult(
    bool ok, const std::string& error) {
    auto context = cancel_context_;
    if (context->finished.load()) return;
    if (context->state.cancelRequested()) {
        scheduleCancelCleanup(context, ctrl_);
        return;
    }

    if (!ok) {
        const std::string detail = error.empty()
            ? (request_.target == StreamLaunchTarget::CloudTitle
                   ? brls::getStr("lunarnx/loading/cloud_failed")
                   : brls::getStr("lunarnx/loading/remote_failed"))
            : error;
        lunar::diagnosticLog("ui-stream-start", "startup failed target=%s error=%s",
                             request_.target_id.c_str(), detail.c_str());
        showFailure(detail);
        return;
    }

    lunar::diagnosticLog("ui-stream-start", "startup ready target=%s",
                         request_.target_id.c_str());
    finish(StreamLaunchResult::Started, "");

    auto ctrl = ctrl_;
    auto open_stream = [ctrl]() {
        brls::Application::pushActivity(
            new StreamView(ctrl), brls::TransitionAnimation::NONE);
    };
    if (!brls::Application::popActivity(brls::TransitionAnimation::NONE,
                                        open_stream)) {
        open_stream();
    }
}

void StreamLoadingActivity::showFailure(const std::string& detail) {
    failure_detail_ = detail;
    failure_pending_->store(true);
    if (loading_card_) loading_card_->setVisibility(brls::Visibility::GONE);
    if (error_detail_) error_detail_->setText(detail);
    if (error_card_) error_card_->setVisibility(brls::Visibility::VISIBLE);
    if (footer_) footer_->setText(brls::getStr("lunarnx/loading/footer_error"));
}

void StreamLoadingActivity::acknowledgeFailure() {
    if (!failure_pending_->exchange(false)) return;
    lunar::diagnosticLog("ui-stream-start", "startup failure acknowledged target=%s",
                         request_.target_id.c_str());
    finish(StreamLaunchResult::Failed, failure_detail_);
    returnToMain();
}

void StreamLoadingActivity::finish(StreamLaunchResult result,
                                   const std::string& detail) {
    if (cancel_context_->finished.exchange(true)) return;
    if (cancel_context_->completion) cancel_context_->completion(result, detail);
}

void StreamLoadingActivity::returnToMain() {
    brls::Application::popActivity(brls::TransitionAnimation::NONE);
}

} // namespace lunar::ui
#endif
