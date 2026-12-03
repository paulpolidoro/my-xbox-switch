#pragma once
#ifdef __SWITCH__
#include <borealis.hpp>

namespace lunar::ui {

/// Antenna and four signal bars drawn over the top-left of the stream.
class ConnectionQualityHud : public brls::View {
public:
    ConnectionQualityHud();
    void setBars(int bars);
    void draw(NVGcontext* vg, float x, float y, float width, float height,
              brls::Style style, brls::FrameContext* ctx) override;

private:
    int bars_ = 0;
};

/// Console frame rate drawn over the top-right of the stream.
class StreamFpsHud : public brls::Box {
public:
    StreamFpsHud();
    void setFps(float fps);

private:
    brls::Label* label_ = nullptr;
    int shown_fps_ = -1;
};

} // namespace lunar::ui
#endif
