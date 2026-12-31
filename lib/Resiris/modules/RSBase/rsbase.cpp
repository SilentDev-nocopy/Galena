#include "modules/RSBase/rsbase.hpp"

#include <cstdlib>
#include <memory>

namespace resiris {

namespace {

double to_float(const Value& v) {
    switch (v.type) {
        case Value::Type::Int: return static_cast<double>(v.int_value);
        case Value::Type::Bool: return v.bool_value ? 1.0 : 0.0;
        case Value::Type::Float: return v.float_value;
        case Value::Type::String: {
            char* end = nullptr;
            const std::string& s = v.string_value;
            const char* cstr = s.c_str();
            double result = std::strtod(cstr, &end);
            if (end == cstr) {
                throw ModuleSignatureError();
            }
            return result;
        }
        default: throw ModuleSignatureError();
    }
}

void require_count(const std::vector<Value>& args, std::size_t count) {
    if (args.size() != count) {
        throw ModuleSignatureError();
    }
}

Value make_handle(const std::shared_ptr<FrameAwareState>& state) {
    return Value::make_module(std::make_shared<ModuleObject>("RSBase", state));
}

std::size_t require_index(const Value& v, std::size_t size, const std::string& fn) {
    if (v.type != Value::Type::Int) {
        throw ModuleSignatureError();
    }
    if (v.int_value < 0 || static_cast<std::size_t>(v.int_value) >= size) {
        throw ModuleError("RSBase." + fn + ": index out of range");
    }
    return static_cast<std::size_t>(v.int_value);
}

std::size_t require_insert_index(const Value& v, std::size_t size, const std::string& fn) {
    if (v.type != Value::Type::Int) {
        throw ModuleSignatureError();
    }
    if (v.int_value < 0 || static_cast<std::size_t>(v.int_value) > size) {
        throw ModuleError("RSBase." + fn + ": index out of range");
    }
    return static_cast<std::size_t>(v.int_value);
}

const Value& require_scalar(const std::vector<Value>& args, std::size_t index) {
    if (index >= args.size()) {
        throw ModuleSignatureError();
    }
    const Value& v = args[index];
    switch (v.type) {
        case Value::Type::Int:
        case Value::Type::Float:
        case Value::Type::String:
        case Value::Type::Bool:
            return v;
        default:
            throw ModuleSignatureError();
    }
}

// Strict key identity: (type, value) must both match. This is intentionally
// stricter than Resiris == numeric comparison (1 int != 1.0 float, true != 1).
bool dict_key_equals(const Value& a, const Value& b) {
    if (a.type != b.type) {
        return false;
    }
    switch (a.type) {
        case Value::Type::Int: return a.int_value == b.int_value;
        case Value::Type::Float: return a.float_value == b.float_value;
        case Value::Type::Bool: return a.bool_value == b.bool_value;
        case Value::Type::String: return a.string_value == b.string_value;
        default: return false;
    }
}

int find_dict_key(const DictState& dict, const Value& key) {
    for (std::size_t i = 0; i < dict.entries.size(); ++i) {
        if (dict_key_equals(dict.entries[i].key, key)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

} // namespace

Value RsBaseModule::call_function(const std::string& fn, const std::vector<Value>& args) {
    if (fn == "await") {
        require_count(args, 0);
        auto timer = std::make_shared<TimerState>();
        return make_handle(timer);
    }
    if (fn == "list") {
        require_count(args, 0);
        return make_handle(std::make_shared<ListState>());
    }
    if (fn == "dict") {
        require_count(args, 0);
        return make_handle(std::make_shared<DictState>());
    }
    throw ModuleError("RSBase." + fn + ": unknown module function");
}

Value RsBaseModule::call_object_method(const std::string& fn, const std::shared_ptr<FrameAwareState>& handle,
                                       const std::vector<Value>& args) {
    if (!handle) {
        throw ModuleError("module object handle is missing");
    }

    // Timer handle
    if (auto timer = std::dynamic_pointer_cast<TimerState>(handle)) {
        if (fn == "set_timer") {
            require_count(args, 1);
            timer->duration = to_float(args[0]);
            timer->start = timer->now;
            timer->running = true;
            timer->fired = false;
            timer->freed = false;
            return make_handle(timer);
        }
        if (fn == "on_timeout") {
            require_count(args, 1);
            if (args[0].type != Value::Type::String) {
                throw ModuleSignatureError();
            }
            timer->callback = args[0].string_value;
            return make_handle(timer);
        }
        if (fn == "reset_timer") {
            require_count(args, 0);
            timer->start = timer->now;
            timer->running = true;
            timer->fired = false;
            timer->freed = false;
            return make_handle(timer);
        }
        if (fn == "stop_timer") {
            require_count(args, 0);
            timer->running = false;
            return make_handle(timer);
        }
        if (fn == "free_timer") {
            require_count(args, 0);
            timer->running = false;
            timer->freed = true;
            return make_handle(timer);
        }
        if (fn == "process") {
            require_count(args, 0);
            if (!timer->running) {
                return Value::make_float(0.0);
            }
            double remaining = timer->start + timer->duration - timer->now;
            if (remaining > 0.0) {
                return Value::make_float(remaining);
            }
            if (!timer->fired) {
                timer->fired = true;
                if (timer->callback) {
                    timer->fire_callback = timer->callback;
                }
            }
            return Value::make_float(0.0);
        }
        throw ModuleError("RSBase." + fn + ": unknown module function");
    }

    // List handle
    if (auto list = std::dynamic_pointer_cast<ListState>(handle)) {
        if (fn == "push") {
            require_count(args, 1);
            list->items.push_back(require_scalar(args, 0));
            return make_handle(list);
        }
        if (fn == "get") {
            require_count(args, 1);
            std::size_t index = require_index(args[0], list->items.size(), fn);
            return list->items[index];
        }
        if (fn == "get_last") {
            require_count(args, 0);
            if (list->items.empty()) {
                throw ModuleError("RSBase.get_last: list is empty");
            }
            return list->items.back();
        }
        if (fn == "set") {
            require_count(args, 2);
            std::size_t index = require_index(args[0], list->items.size(), fn);
            list->items[index] = require_scalar(args, 1);
            return make_handle(list);
        }
        if (fn == "insert") {
            require_count(args, 2);
            std::size_t index = require_insert_index(args[0], list->items.size(), fn);
            list->items.insert(list->items.begin() + static_cast<std::ptrdiff_t>(index),
                               require_scalar(args, 1));
            return make_handle(list);
        }
        if (fn == "remove") {
            require_count(args, 1);
            std::size_t index = require_index(args[0], list->items.size(), fn);
            list->items.erase(list->items.begin() + static_cast<std::ptrdiff_t>(index));
            return make_handle(list);
        }
        if (fn == "remove_last") {
            require_count(args, 0);
            if (list->items.empty()) {
                throw ModuleError("RSBase.remove_last: list is empty");
            }
            list->items.pop_back();
            return make_handle(list);
        }
        if (fn == "size") {
            require_count(args, 0);
            return Value::make_int(static_cast<Int>(list->items.size()));
        }
        if (fn == "clear") {
            require_count(args, 0);
            list->items.clear();
            return make_handle(list);
        }
        if (fn == "has") {
            require_count(args, 1);
            const Value& needle = require_scalar(args, 0);
            for (const auto& item : list->items) {
                if (item == needle) {
                    return Value::make_bool(true);
                }
            }
            return Value::make_bool(false);
        }
        if (fn == "index_of") {
            require_count(args, 1);
            const Value& needle = require_scalar(args, 0);
            for (std::size_t i = 0; i < list->items.size(); ++i) {
                if (list->items[i] == needle) {
                    return Value::make_int(static_cast<Int>(i));
                }
            }
            return Value::make_int(-1);
        }
        throw ModuleError("RSBase." + fn + ": unknown module function");
    }

    // Dict handle
    if (auto dict = std::dynamic_pointer_cast<DictState>(handle)) {
        if (fn == "set") {
            require_count(args, 2);
            const Value& key = require_scalar(args, 0);
            const Value& value = require_scalar(args, 1);
            int idx = find_dict_key(*dict, key);
            if (idx >= 0) {
                dict->entries[static_cast<std::size_t>(idx)].value = value;
            } else {
                dict->entries.push_back(DictState::Entry{key, value});
            }
            return make_handle(dict);
        }
        if (fn == "get") {
            require_count(args, 1);
            const Value& key = require_scalar(args, 0);
            int idx = find_dict_key(*dict, key);
            if (idx < 0) {
                throw ModuleError("RSBase.get: key not found");
            }
            return dict->entries[static_cast<std::size_t>(idx)].value;
        }
        if (fn == "has") {
            require_count(args, 1);
            const Value& key = require_scalar(args, 0);
            return Value::make_bool(find_dict_key(*dict, key) >= 0);
        }
        if (fn == "remove") {
            require_count(args, 1);
            const Value& key = require_scalar(args, 0);
            int idx = find_dict_key(*dict, key);
            if (idx < 0) {
                throw ModuleError("RSBase.remove: key not found");
            }
            dict->entries.erase(dict->entries.begin() + idx);
            return make_handle(dict);
        }
        if (fn == "size") {
            require_count(args, 0);
            return Value::make_int(static_cast<Int>(dict->entries.size()));
        }
        if (fn == "keys") {
            require_count(args, 0);
            auto keys_list = std::make_shared<ListState>();
            keys_list->items.reserve(dict->entries.size());
            for (const auto& entry : dict->entries) {
                keys_list->items.push_back(entry.key);
            }
            return make_handle(keys_list);
        }
        if (fn == "clear") {
            require_count(args, 0);
            dict->entries.clear();
            return make_handle(dict);
        }
        throw ModuleError("RSBase." + fn + ": unknown module function");
    }

    throw ModuleError("RSBase." + fn + ": unknown module object handle");
}

Value RsBaseModule::get_constant(const std::string& name) const {
    throw ModuleError("RSBase." + name + ": unknown module constant");
}

} // namespace resiris
