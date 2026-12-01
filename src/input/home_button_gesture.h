#pragma once

#include <chrono>

namespace lunar::input {

// A short Home tap is the Xbox button. Holding Home belongs to the Switch
// quick menu, so Guide is reported only when the button is released first.
inline constexpr std::chrono::milliseconds kStreamHomeLongPress{800};

enum class HomeButtonGesture {
    None,
    GuidePress,
    SystemMenu,
};

struct HomeButtonGestureState {
    bool was_down = false;
    bool long_press_sent = false;
};

inline HomeButtonGesture advanceHomeButtonGesture(
    HomeButtonGestureState& state,
    bool down,
    bool armed,
    std::chrono::milliseconds held) {
    if (!armed) {
        if (!down) {
            state.was_down = false;
            state.long_press_sent = false;
        }
        return HomeButtonGesture::None;
    }

    if (!down) {
        const bool guide = state.was_down && !state.long_press_sent;
        state.was_down = false;
        state.long_press_sent = false;
        return guide ? HomeButtonGesture::GuidePress : HomeButtonGesture::None;
    }

    if (!state.was_down) {
        state.was_down = true;
        state.long_press_sent = false;
        return HomeButtonGesture::None;
    }

    if (!state.long_press_sent && held >= kStreamHomeLongPress) {
        state.long_press_sent = true;
        return HomeButtonGesture::SystemMenu;
    }
    return HomeButtonGesture::None;
}

} // namespace lunar::input
