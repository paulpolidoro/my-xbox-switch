#include "src/input/home_button_gesture.h"

#include <cstdlib>
#include <iostream>

namespace {

using lunar::input::HomeButtonGesture;
using lunar::input::HomeButtonGestureState;
using lunar::input::advanceHomeButtonGesture;
using lunar::input::kStreamHomeLongPress;

int failures = 0;

void expect(HomeButtonGesture actual, HomeButtonGesture expected, const char* step) {
    if (actual == expected) return;
    std::cerr << "FAIL " << step << " actual=" << static_cast<int>(actual)
              << " expected=" << static_cast<int>(expected) << "\n";
    ++failures;
}

void testShortPressSendsGuideOnRelease() {
    HomeButtonGestureState state;
    expect(advanceHomeButtonGesture(state, true, true, std::chrono::milliseconds(0)),
           HomeButtonGesture::None, "short down");
    expect(advanceHomeButtonGesture(state, true, true, std::chrono::milliseconds(120)),
           HomeButtonGesture::None, "short hold");
    expect(advanceHomeButtonGesture(state, false, true, std::chrono::milliseconds(0)),
           HomeButtonGesture::GuidePress, "short release");
    if (state.was_down) {
        std::cerr << "FAIL short release clears hold\n";
        ++failures;
    }
}

void testLongPressOpensSystemMenuOnce() {
    HomeButtonGestureState state;
    expect(advanceHomeButtonGesture(state, true, true, std::chrono::milliseconds(0)),
           HomeButtonGesture::None, "long down");
    expect(advanceHomeButtonGesture(state, true, true, kStreamHomeLongPress - std::chrono::milliseconds(1)),
           HomeButtonGesture::None, "just before long press");
    expect(advanceHomeButtonGesture(state, true, true, kStreamHomeLongPress),
           HomeButtonGesture::SystemMenu, "long press threshold");
    expect(advanceHomeButtonGesture(state, true, true, kStreamHomeLongPress + std::chrono::milliseconds(200)),
           HomeButtonGesture::None, "long press does not repeat");
    expect(advanceHomeButtonGesture(state, false, true, std::chrono::milliseconds(0)),
           HomeButtonGesture::None, "long press release is not Guide");
}

void testUnarmedPressIsIgnored() {
    HomeButtonGestureState state;
    expect(advanceHomeButtonGesture(state, true, false, std::chrono::milliseconds(0)),
           HomeButtonGesture::None, "unarmed down");
    expect(advanceHomeButtonGesture(state, true, false, kStreamHomeLongPress),
           HomeButtonGesture::None, "unarmed long hold");
    expect(advanceHomeButtonGesture(state, false, true, std::chrono::milliseconds(0)),
           HomeButtonGesture::None, "release after arming does not emit the ignored press");
}

void testShortPressWorksAfterLongPress() {
    HomeButtonGestureState state;
    advanceHomeButtonGesture(state, true, true, std::chrono::milliseconds(0));
    advanceHomeButtonGesture(state, true, true, kStreamHomeLongPress);
    advanceHomeButtonGesture(state, false, true, std::chrono::milliseconds(0));
    expect(advanceHomeButtonGesture(state, true, true, std::chrono::milliseconds(0)),
           HomeButtonGesture::None, "next down");
    expect(advanceHomeButtonGesture(state, false, true, std::chrono::milliseconds(0)),
           HomeButtonGesture::GuidePress, "next short release");
}

} // namespace

int main() {
    testShortPressSendsGuideOnRelease();
    testLongPressOpensSystemMenuOnce();
    testUnarmedPressIsIgnored();
    testShortPressWorksAfterLongPress();
    if (failures != 0) {
        std::cerr << failures << " home button gesture checks failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "Home button gesture tests passed\n";
    return EXIT_SUCCESS;
}
