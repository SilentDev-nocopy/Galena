#pragma once

#include <memory>
#include <string>
#include <vector>

#include "System/module.hpp"

namespace resiris {

// State behind an RSDisplay window handle. On PC it owns the Python+Tk backend
// process; on ESP32 no display hardware is configured yet, so display methods
// raise a ModuleError until the device backend is written.
struct DisplayState : FrameAwareState {
    bool initialized = false;
    bool open = false;

#if !defined(ARDUINO)
    // Defined only in rsdisplay.cpp, so no OS headers leak into this header.
    struct Process;
    std::unique_ptr<Process> process;
    ~DisplayState();
#endif
};

class RsDisplayModule : public Module {
public:
    ModuleTarget target() const override { return ModuleTarget::EspAndPc; }

    std::string module_name() const override { return "RSDisplay"; }

    std::vector<std::string> function_names() const override {
        return {"create_window",
                "init_window", "process", "is_window_open", "close_window",
                "set_window_title", "get_window_title", "set_window_size",
                "get_window_width", "get_window_height",
                "clear_window", "draw_pixel", "draw_line", "draw_rectangle",
                "fill_rectangle", "draw_text"};
    }

    std::map<std::string, std::string> variables() const override { return {}; }

    Value call_function(const std::string& fn, const std::vector<Value>& args) override;
    Value call_object_method(const std::string& fn, const std::shared_ptr<FrameAwareState>& handle,
                             const std::vector<Value>& args) override;
    Value get_constant(const std::string& name) const override;
};

} // namespace resiris
