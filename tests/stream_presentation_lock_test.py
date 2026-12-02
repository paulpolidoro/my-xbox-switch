#!/usr/bin/env python3
"""Exercise production presentation lock acquisition against a GPU-owning UI.

Compile the PS presentation method and the media presentation prologue verbatim
with lightweight media stubs. The renderer is outside this test: the regression
occurs before it is reached, while shutdown waits for the UI's GPU mutex.
"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def method(source, signature):
    start = source.index(signature)
    brace = source.index("{", start)
    depth = 1
    end = brace + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


view = (ROOT / "src/ui/stream_view.cpp").read_text()
hardware_view = method(view, "class HardwareVideoView") + ";"
source = r'''
#include <atomic>
#include <cassert>
#include <memory>
struct NVGcontext {};
namespace brls {
struct Style {};
struct FrameContext {};
struct View {
    virtual ~View() = default;
    virtual void draw(NVGcontext*, float, float, float, float,
                      Style, FrameContext*) = 0;
};
}
namespace app {
struct IStreamRuntime {
    unsigned presented = 0;
    void presentVideoFrame() { ++presented; }
};
}
''' + hardware_view + r'''
int main() {
    auto runtime = std::make_shared<app::IStreamRuntime>();
    auto terminal_stop = std::make_shared<std::atomic<bool>>(false);
    HardwareVideoView view(runtime, terminal_stop);
    view.draw(nullptr, 0, 0, 0, 0, {}, nullptr);
    assert(runtime->presented == 1);
    terminal_stop->store(true);
    view.draw(nullptr, 0, 0, 0, 0, {}, nullptr);
    assert(runtime->presented == 1);
}
'''
with tempfile.TemporaryDirectory(prefix="lunarnx-presentation-lock-") as temp:
    cpp = Path(temp) / "test.cpp"
    binary = Path(temp) / "test"
    cpp.write_text(source)
    command = [os.environ.get("CXX", "c++"), "-std=c++17", "-pthread"]
    if sys.platform == "darwin":
        sdk = Path(subprocess.check_output(
            ["xcrun", "--sdk", "macosx", "--show-sdk-path"], text=True).strip())
        command += ["-isysroot", str(sdk)]
        # Prefer the compiler's own libc++. Some Command Line Tools installs
        # omit its search path; only then use headers from the SAME SDK.
        probe = subprocess.run(
            command + ["-x", "c++", "-fsyntax-only", "-"],
            input="#include <mutex>\n", text=True, capture_output=True)
        libcxx = sdk / "usr/include/c++/v1"
        if probe.returncode != 0 and libcxx.exists():
            command += ["-isystem", str(libcxx)]
    subprocess.run(command + [str(cpp), "-o", str(binary)], check=True)
    try:
        subprocess.run([str(binary)], check=True, timeout=5)
    except subprocess.TimeoutExpired:
        raise SystemExit("FAIL: presentation deadlocked with GPU-waiting shutdown")
print("Presentation shutdown lock regression passed")
