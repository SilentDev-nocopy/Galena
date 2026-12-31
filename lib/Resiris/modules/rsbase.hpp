#pragma once

#include <vector>

#include "System/module.hpp"

namespace resiris {

// A timer handle is module-owned state. The interpreter is the time source:
// it injects `now` before every object method call and fires `fire_callback`
// (a Resiris function name) once after the call that set it.
struct TimerState : FrameAwareState {
    bool running = false;
    double start = 0.0;
    double duration = 0.0;
    std::optional<std::string> callback;
    bool fired = false;
    bool freed = false;
};

// Ordered, indexable list of scalar Resiris values.
struct ListState : FrameAwareState {
    std::vector<Value> items;
};

// Insertion-ordered dictionary of scalar keys to scalar values. Key identity is
// strict (type, value): 1 (int), 1.0 (float), true (bool) and "1" (string) are
// distinct keys.
struct DictState : FrameAwareState {
    struct Entry {
        Value key;
        Value value;
    };

    std::vector<Entry> entries;
};

class RsBaseModule : public Module {
public:
    ModuleTarget target() const override { return ModuleTarget::EspAndPc; }

    std::string module_name() const override { return "RSBase"; }

    std::vector<std::string> function_names() const override {
        return {"await", "set_timer", "on_timeout", "reset_timer",
                "stop_timer", "free_timer", "process",
                "list", "push", "get", "get_last", "set", "insert",
                "remove", "remove_last", "size", "clear", "has", "index_of",
                "dict", "keys"};
    }

    std::map<std::string, std::string> variables() const override { return {}; }

    Value call_function(const std::string& fn, const std::vector<Value>& args) override;
    Value call_object_method(const std::string& fn, const std::shared_ptr<FrameAwareState>& handle,
                             const std::vector<Value>& args) override;
    Value get_constant(const std::string& name) const override;
};

} // namespace resiris