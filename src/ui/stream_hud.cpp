#ifdef __SWITCH__
#include "stream_hud.h"
#include "ui_style.h"

namespace lunar::ui {

ConnectionQualityHud::ConnectionQualityHud() {
    setWidth(86);
    setHeight(40);
    setFocusable(false);
    setHideHighlight(true);
}

void ConnectionQualityHud::setBars(int bars) {
    if (bars < 0) bars = 0;
    if (bars > 4) bars = 4;
    bars_ = bars;
}

void ConnectionQualityHud::draw(NVGcontext* vg, float x, float y,
                                float width, float height,
                                brls::Style style, brls::FrameContext* ctx) {
    (void)style;
    (void)ctx;
    const auto& palette = uiPalette();
    NVGcolor active = palette.text_muted;
    if (bars_ >= 3) active = palette.success;
    else if (bars_ == 2) active = palette.warning;
    else if (bars_ == 1) active = palette.error;
    const NVGcolor inactive = nvgRGBA(255, 255, 255, 58);
    const NVGcolor antenna = bars_ > 0 ? active : inactive;

    nvgBeginPath(vg);
    nvgRoundedRect(vg, x, y, width, height, 8.0f);
    nvgFillColor(vg, nvgRGBA(0, 0, 0, 148));
    nvgFill(vg);

    const float mast_x = x + 16.0f;
    const float mast_top = y + 8.0f;
    const float mast_bottom = y + height - 9.0f;
    nvgBeginPath(vg);
    nvgMoveTo(vg, mast_x, mast_bottom);
    nvgLineTo(vg, mast_x, mast_top + 8.0f);
    nvgMoveTo(vg, mast_x - 7.0f, mast_top + 7.0f);
    nvgLineTo(vg, mast_x, mast_top);
    nvgLineTo(vg, mast_x + 7.0f, mast_top + 7.0f);
    nvgStrokeWidth(vg, 2.0f);
    nvgStrokeColor(vg, antenna);
    nvgStroke(vg);

    nvgBeginPath(vg);
    nvgCircle(vg, mast_x, mast_bottom, 2.2f);
    nvgFillColor(vg, antenna);
    nvgFill(vg);

    const float bar_width = 6.0f;
    const float bar_gap = 3.0f;
    const float bar_base = y + height - 8.0f;
    const float bar_heights[4] = {8.0f, 12.0f, 16.0f, 21.0f};
    float bar_x = x + 30.0f;
    for (int index = 0; index < 4; ++index) {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, bar_x, bar_base - bar_heights[index],
                       bar_width, bar_heights[index], 1.5f);
        nvgFillColor(vg, index < bars_ ? active : inactive);
        nvgFill(vg);
        bar_x += bar_width + bar_gap;
    }
}

StreamFpsHud::StreamFpsHud() : Box(brls::Axis::ROW) {
    setWidth(112);
    setHeight(40);
    setFocusable(false);
    setHideHighlight(true);
    setJustifyContent(brls::JustifyContent::CENTER);
    setAlignItems(brls::AlignItems::CENTER);
    setBackgroundColor(nvgRGBA(0, 0, 0, 148));
    setCornerRadius(8.0f);

    label_ = new brls::Label();
    label_->setWidth(112);
    label_->setHeight(40);
    label_->setFontSize(16.0f);
    label_->setTextColor(nvgRGBA(255, 255, 255, 235));
    label_->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    label_->setVerticalAlign(brls::VerticalAlign::CENTER);
    label_->setSingleLine(true);
    label_->setText(brls::getStr("lunarnx/stream/fps_readout", 0.0f));
    addView(label_);
}

void StreamFpsHud::setFps(float fps) {
    if (!label_) return;
    int shown = 0;
    if (fps > 0.0f) {
        shown = static_cast<int>(fps + 0.5f);
        if (shown > 999) shown = 999;
    }
    if (shown == shown_fps_) return;
    shown_fps_ = shown;
    label_->setText(brls::getStr("lunarnx/stream/fps_readout",
                                 static_cast<float>(shown)));
}

} // namespace lunar::ui
#endif
