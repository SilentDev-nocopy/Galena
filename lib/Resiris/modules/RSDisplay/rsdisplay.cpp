#include "modules/RSDisplay/rsdisplay.hpp"

#include "System/platform.hpp"

#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#if defined(ARDUINO)
#include <Arduino.h>
#elif defined(_WIN32)
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace resiris {

namespace {

void require_count(const std::vector<Value>& args, std::size_t count) {
    if (args.size() != count) {
        throw ModuleSignatureError{};
    }
}

#if !defined(ARDUINO)

using Int = resiris::Int;

Int int_arg(const Value& value) {
    if (value.type != Value::Type::Int) {
        throw ModuleSignatureError{};
    }
    return value.int_value;
}

std::string string_arg(const Value& value) {
    if (value.type != Value::Type::String) {
        throw ModuleSignatureError{};
    }
    return value.string_value;
}

void require_positive(Int value, const char* name, const std::string& fn) {
    if (value < 1) {
        throw ModuleError("RSDisplay." + fn + ": " + name + " must be at least 1");
    }
}

void require_nonnegative(Int value, const char* name, const std::string& fn) {
    if (value < 0) {
        throw ModuleError("RSDisplay." + fn + ": " + name + " must be non-negative");
    }
}

void require_color(Int red, Int green, Int blue, const std::string& fn) {
    if (red < 0 || red > 255 || green < 0 || green > 255 || blue < 0 || blue > 255) {
        throw ModuleError("RSDisplay." + fn +
                          ": color components must be in the 0..255 range");
    }
}

// Matches rsdisplay_backend.py's escaping exactly, so strings with spaces,
// tabs, newlines or backslashes travel over the line protocol unchanged.
std::string encode_text(const std::string& text) {
    if (text.empty()) {
        return "\\e";
    }
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case ' ': out += "\\s"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out += c; break;
        }
    }
    return out;
}

std::string decode_text(const std::string& token) {
    if (token == "\\e") {
        return "";
    }
    std::string out;
    out.reserve(token.size());
    for (std::size_t i = 0; i < token.size(); ++i) {
        if (token[i] == '\\' && i + 1 < token.size()) {
            const char next = token[i + 1];
            switch (next) {
                case '\\': out += '\\'; break;
                case 's': out += ' '; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                default: out += next; break;
            }
            ++i;
        } else {
            out += token[i];
        }
    }
    return out;
}

struct Response {
    std::string kind;
    std::string payload;
};

std::string dir_part(const std::string& path) {
    const auto slash = path.find_last_of("/\\");
    if (slash == std::string::npos) {
        return "";
    }
    return path.substr(0, slash);
}

std::string join_path(const std::string& dir, const std::string& rest) {
    if (dir.empty()) {
        return rest;
    }
    const char last = dir.back();
    if (last == '/' || last == '\\') {
        return dir + rest;
    }
    return dir + "/" + rest;
}

bool file_exists(const std::string& path) {
    if (path.empty()) {
        return false;
    }
    return static_cast<bool>(std::ifstream(path, std::ios::binary));
}

std::string executable_dir() {
#if defined(_WIN32)
    char buffer[MAX_PATH];
    const DWORD length = GetModuleFileNameA(nullptr, buffer, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        return "";
    }
    return dir_part(std::string(buffer, length));
#elif defined(__linux__)
    char buffer[4096];
    const ssize_t length = ::readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
    if (length <= 0) {
        return "";
    }
    buffer[length] = '\0';
    return dir_part(std::string(buffer));
#else
    return "";
#endif
}

std::string find_backend_script() {
    const char* env_path = std::getenv("RSDISPLAY_BACKEND");
    if (env_path != nullptr && *env_path != '\0') {
        return file_exists(env_path) ? std::string(env_path) : "";
    }

    const std::string relative = "lib/Resiris/modules/RSDisplay/rsdisplay_backend.py";
    std::vector<std::string> candidates = {
        relative,
        "rsdisplay_backend.py",
    };
    const std::string exe_dir = executable_dir();
    if (!exe_dir.empty()) {
        candidates.push_back(join_path(join_path(exe_dir, ".."), relative));
        candidates.push_back(join_path(join_path(exe_dir, "../.."), relative));
        candidates.push_back(join_path(exe_dir, relative));
        candidates.push_back(join_path(exe_dir, "rsdisplay_backend.py"));
    }
    for (const auto& candidate : candidates) {
        if (file_exists(candidate)) {
            return candidate;
        }
    }
    return "";
}

std::vector<std::vector<std::string>> python_candidates(const std::string& script) {
    std::vector<std::vector<std::string>> candidates;
    const char* env_python = std::getenv("RSDISPLAY_PYTHON");
    if (env_python != nullptr && *env_python != '\0') {
        candidates.push_back({env_python, "-u", script});
        return candidates;
    }
#if defined(_WIN32)
    candidates.push_back({"py", "-3", "-u", script});
    candidates.push_back({"python", "-u", script});
    candidates.push_back({"python3", "-u", script});
#else
    candidates.push_back({"python3", "-u", script});
    candidates.push_back({"python", "-u", script});
#endif
    return candidates;
}

std::string with_ints(const std::string& command, const std::vector<Int>& values) {
    std::string line = command;
    for (Int value : values) {
        line += " " + std::to_string(value);
    }
    return line;
}

#endif // !ARDUINO

} // namespace

#if !defined(ARDUINO)

// Cross-platform child process running rsdisplay_backend.py. The child inherits
// only its stdin/stdout pipes; stderr is left alone so Python tracebacks are
// visible without corrupting the line protocol.
struct DisplayState::Process {
#if defined(_WIN32)
    HANDLE child = nullptr;
    HANDLE stdin_handle = nullptr;
    HANDLE stdout_handle = nullptr;
#else
    pid_t child = -1;
    int stdin_fd = -1;
    int stdout_fd = -1;
#endif
    std::string buffer;

    ~Process() { stop(); }

    Process() = default;
    Process(const Process&) = delete;
    Process& operator=(const Process&) = delete;

    bool start(const std::vector<std::string>& args) {
#if defined(_WIN32)
        HANDLE in_read = nullptr;
        HANDLE in_write = nullptr;
        HANDLE out_read = nullptr;
        HANDLE out_write = nullptr;
        SECURITY_ATTRIBUTES sa{};
        sa.nLength = sizeof(sa);
        sa.bInheritHandle = TRUE;
        if (!CreatePipe(&in_read, &in_write, &sa, 0)) {
            return false;
        }
        if (!CreatePipe(&out_read, &out_write, &sa, 0)) {
            CloseHandle(in_read);
            CloseHandle(in_write);
            return false;
        }
        SetHandleInformation(in_write, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(out_read, HANDLE_FLAG_INHERIT, 0);

        std::string command_line;
        for (std::size_t i = 0; i < args.size(); ++i) {
            if (i != 0) {
                command_line += ' ';
            }
            if (args[i].find(' ') != std::string::npos ||
                args[i].find('"') != std::string::npos) {
                command_line += '"' + args[i] + '"';
            } else {
                command_line += args[i];
            }
        }
        STARTUPINFOA startup{};
        startup.cb = sizeof(startup);
        startup.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        startup.wShowWindow = SW_HIDE;
        startup.hStdInput = in_read;
        startup.hStdOutput = out_write;
        startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
        PROCESS_INFORMATION info{};
        const BOOL created = CreateProcessA(
            nullptr, &command_line[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
            nullptr, nullptr, &startup, &info);
        CloseHandle(in_read);
        CloseHandle(out_write);
        if (!created) {
            CloseHandle(in_write);
            CloseHandle(out_read);
            return false;
        }
        CloseHandle(info.hThread);
        child = info.hProcess;
        stdin_handle = in_write;
        stdout_handle = out_read;
        return true;
#else
        int to_child[2] = {-1, -1};
        int from_child[2] = {-1, -1};
        if (::pipe(to_child) != 0) {
            return false;
        }
        if (::pipe(from_child) != 0) {
            ::close(to_child[0]);
            ::close(to_child[1]);
            return false;
        }
        const pid_t pid = ::fork();
        if (pid < 0) {
            ::close(to_child[0]);
            ::close(to_child[1]);
            ::close(from_child[0]);
            ::close(from_child[1]);
            return false;
        }
        if (pid == 0) {
            ::dup2(to_child[0], STDIN_FILENO);
            ::dup2(from_child[1], STDOUT_FILENO);
            ::close(to_child[0]);
            ::close(to_child[1]);
            ::close(from_child[0]);
            ::close(from_child[1]);
            std::vector<char*> argv;
            argv.reserve(args.size() + 1);
            for (const auto& arg : args) {
                argv.push_back(const_cast<char*>(arg.c_str()));
            }
            argv.push_back(nullptr);
            ::execvp(argv[0], argv.data());
            ::_exit(127);
        }
        ::close(to_child[0]);
        ::close(from_child[1]);
        child = pid;
        stdin_fd = to_child[1];
        stdout_fd = from_child[0];
        return true;
#endif
    }

    bool write_line(const std::string& line) {
        const std::string data = line + "\n";
        std::size_t written = 0;
        while (written < data.size()) {
#if defined(_WIN32)
            DWORD done = 0;
            if (!WriteFile(stdin_handle, data.data() + written,
                           static_cast<DWORD>(data.size() - written), &done, nullptr) ||
                done == 0) {
                return false;
            }
            written += done;
#else
            const ssize_t done = ::write(stdin_fd, data.data() + written,
                                         data.size() - written);
            if (done < 0) {
                if (errno == EINTR) {
                    continue;
                }
                return false;
            }
            if (done == 0) {
                return false;
            }
            written += static_cast<std::size_t>(done);
#endif
        }
        return true;
    }

    bool read_line(std::string& line) {
        while (true) {
            const auto newline = buffer.find('\n');
            if (newline != std::string::npos) {
                line = buffer.substr(0, newline);
                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }
                buffer.erase(0, newline + 1);
                return true;
            }
#if defined(_WIN32)
            char chunk[1024];
            DWORD done = 0;
            if (!ReadFile(stdout_handle, chunk, sizeof(chunk), &done, nullptr) ||
                done == 0) {
                return false;
            }
            buffer.append(chunk, done);
#else
            char chunk[1024];
            const ssize_t done = ::read(stdout_fd, chunk, sizeof(chunk));
            if (done < 0) {
                if (errno == EINTR) {
                    continue;
                }
                return false;
            }
            if (done == 0) {
                return false;
            }
            buffer.append(chunk, static_cast<std::size_t>(done));
#endif
        }
    }

    void stop() {
#if defined(_WIN32)
        if (stdin_handle != nullptr) {
            write_line("QUIT");
        }
        if (stdin_handle != nullptr) {
            CloseHandle(stdin_handle);
            stdin_handle = nullptr;
        }
        if (child != nullptr) {
            if (WaitForSingleObject(child, 500) == WAIT_TIMEOUT) {
                TerminateProcess(child, 1);
                WaitForSingleObject(child, 500);
            }
            CloseHandle(child);
            child = nullptr;
        }
        if (stdout_handle != nullptr) {
            CloseHandle(stdout_handle);
            stdout_handle = nullptr;
        }
#else
        if (stdin_fd >= 0) {
            write_line("QUIT");
            ::close(stdin_fd);
            stdin_fd = -1;
        }
        if (child > 0) {
            int status = 0;
            pid_t done = 0;
            for (int i = 0; i < 50; ++i) {
                done = ::waitpid(child, &status, WNOHANG);
                if (done != 0) {
                    break;
                }
                resiris::sleep_seconds(0.01);
            }
            if (done == 0) {
                ::kill(child, SIGTERM);
                for (int i = 0; i < 20; ++i) {
                    done = ::waitpid(child, &status, WNOHANG);
                    if (done != 0) {
                        break;
                    }
                    resiris::sleep_seconds(0.01);
                }
            }
            if (done == 0) {
                ::kill(child, SIGKILL);
                ::waitpid(child, &status, 0);
            }
            child = -1;
        }
        if (stdout_fd >= 0) {
            ::close(stdout_fd);
            stdout_fd = -1;
        }
#endif
        buffer.clear();
    }
};

DisplayState::~DisplayState() = default;

namespace {

Response send(const std::string& fn, DisplayState& state, const std::string& command) {
    if (!state.process || !state.process->write_line(command)) {
        throw ModuleError("RSDisplay." + fn + ": display backend is not running");
    }
    std::string line;
    if (!state.process->read_line(line)) {
        throw ModuleError("RSDisplay." + fn + ": display backend stopped responding");
    }
    const auto space = line.find(' ');
    Response response;
    response.kind = (space == std::string::npos) ? line : line.substr(0, space);
    response.payload = (space == std::string::npos) ? "" : line.substr(space + 1);
    if (response.kind == "ERR") {
        throw ModuleError("RSDisplay." + fn + ": " + decode_text(response.payload));
    }
    return response;
}

void expect_ok(const Response& response, const std::string& fn) {
    if (response.kind != "OK") {
        throw ModuleError("RSDisplay." + fn + ": unexpected backend response");
    }
}

bool expect_bool(const Response& response, const std::string& fn) {
    if (response.kind != "BOOL" ||
        (response.payload != "0" && response.payload != "1")) {
        throw ModuleError("RSDisplay." + fn + ": unexpected backend response");
    }
    return response.payload == "1";
}

Int expect_int(const Response& response, const std::string& fn) {
    if (response.kind != "INT") {
        throw ModuleError("RSDisplay." + fn + ": unexpected backend response");
    }
    try {
        return std::stoll(response.payload);
    } catch (const std::exception&) {
        throw ModuleError("RSDisplay." + fn + ": unexpected backend response");
    }
}

std::string expect_string(const Response& response, const std::string& fn) {
    if (response.kind != "VAL") {
        throw ModuleError("RSDisplay." + fn + ": unexpected backend response");
    }
    return decode_text(response.payload);
}

void require_open(DisplayState& state, const std::string& fn) {
    if (!state.initialized) {
        throw ModuleError("RSDisplay." + fn + ": init_window() was not called");
    }
    if (!state.open) {
        throw ModuleError("RSDisplay." + fn + ": window is closed");
    }
}

void start_backend(DisplayState& state) {
#if !defined(_WIN32)
    // A backend that exits before its first response must produce a
    // ModuleError, not kill the interpreter with SIGPIPE.
    static bool sigpipe_ignored = false;
    if (!sigpipe_ignored) {
        std::signal(SIGPIPE, SIG_IGN);
        sigpipe_ignored = true;
    }
#endif
    const std::string script = find_backend_script();
    if (script.empty()) {
        throw ModuleError("RSDisplay.init_window: rsdisplay_backend.py not found "
                          "(set RSDISPLAY_BACKEND or run from the project root)");
    }

    std::string last_error = "no Python interpreter could be started";
    for (const auto& args : python_candidates(script)) {
        auto process = std::make_unique<DisplayState::Process>();
        if (!process->start(args)) {
            continue;
        }
        state.process = std::move(process);
        try {
            expect_bool(send("init_window", state, "IS_OPEN"), "init_window");
            return;
        } catch (const ModuleError& error) {
            const std::string message = error.what();
            const std::string prefix = "RSDisplay.init_window: ";
            last_error = message.compare(0, prefix.size(), prefix) == 0
                             ? message.substr(prefix.size())
                             : message;
            state.process.reset();
        }
    }
    throw ModuleError("RSDisplay.init_window: could not start the Tk backend: " +
                      last_error);
}

Value self_handle(const std::shared_ptr<DisplayState>& state) {
    return Value::make_module(std::make_shared<ModuleObject>("RSDisplay", state));
}

} // namespace

#endif // !ARDUINO

Value RsDisplayModule::call_function(const std::string& fn,
                                     const std::vector<Value>& args) {
    if (fn == "create_window") {
        require_count(args, 0);
        return Value::make_module(
            std::make_shared<ModuleObject>("RSDisplay", std::make_shared<DisplayState>()));
    }
    throw ModuleError("RSDisplay." + fn + ": unknown module function");
}

Value RsDisplayModule::call_object_method(const std::string& fn,
                                          const std::shared_ptr<FrameAwareState>& handle,
                                          const std::vector<Value>& args) {
#if defined(ARDUINO)
    (void)handle;
    (void)args;
    throw ModuleError("RSDisplay." + fn + ": ESP display backend is not configured");
#else
    auto state = std::dynamic_pointer_cast<DisplayState>(handle);
    if (!state) {
        throw ModuleError("RSDisplay." + fn + ": method requires a RSDisplay window handle");
    }

    if (fn == "init_window") {
        require_count(args, 3);
        const Int width = int_arg(args[0]);
        const Int height = int_arg(args[1]);
        const std::string title = string_arg(args[2]);
        require_positive(width, "width", fn);
        require_positive(height, "height", fn);
        start_backend(*state);
        try {
            expect_ok(send(fn, *state, "INIT " + std::to_string(width) + " " +
                                           std::to_string(height) + " " +
                                           encode_text(title)),
                      fn);
        } catch (...) {
            state->process.reset();
            throw;
        }
        state->initialized = true;
        state->open = true;
        return self_handle(state);
    }

    if (fn == "process") {
        require_count(args, 0);
        require_open(*state, fn);
        const bool open = expect_bool(send(fn, *state, "PROCESS"), fn);
        state->open = open;
        if (!open) {
            state->process.reset();
        }
        return Value::make_bool(open);
    }

    if (fn == "is_window_open") {
        require_count(args, 0);
        return Value::make_bool(state->initialized && state->open);
    }

    if (fn == "close_window") {
        require_count(args, 0);
        require_open(*state, fn);
        expect_ok(send(fn, *state, "CLOSE"), fn);
        state->process.reset();
        state->open = false;
        state->initialized = false;
        return self_handle(state);
    }

    if (fn == "set_window_title") {
        require_count(args, 1);
        require_open(*state, fn);
        const std::string title = string_arg(args[0]);
        expect_ok(send(fn, *state, "SET_TITLE " + encode_text(title)), fn);
        return self_handle(state);
    }

    if (fn == "get_window_title") {
        require_count(args, 0);
        require_open(*state, fn);
        return Value::make_string(expect_string(send(fn, *state, "GET_TITLE"), fn));
    }

    if (fn == "set_window_size") {
        require_count(args, 2);
        require_open(*state, fn);
        const Int width = int_arg(args[0]);
        const Int height = int_arg(args[1]);
        require_positive(width, "width", fn);
        require_positive(height, "height", fn);
        expect_ok(send(fn, *state, with_ints("SET_SIZE", {width, height})), fn);
        return self_handle(state);
    }

    if (fn == "get_window_width") {
        require_count(args, 0);
        require_open(*state, fn);
        return Value::make_int(expect_int(send(fn, *state, "GET_WIDTH"), fn));
    }

    if (fn == "get_window_height") {
        require_count(args, 0);
        require_open(*state, fn);
        return Value::make_int(expect_int(send(fn, *state, "GET_HEIGHT"), fn));
    }

    if (fn == "clear_window") {
        require_count(args, 3);
        require_open(*state, fn);
        const Int red = int_arg(args[0]);
        const Int green = int_arg(args[1]);
        const Int blue = int_arg(args[2]);
        require_color(red, green, blue, fn);
        expect_ok(send(fn, *state, with_ints("CLEAR", {red, green, blue})), fn);
        return self_handle(state);
    }

    if (fn == "draw_pixel") {
        require_count(args, 5);
        require_open(*state, fn);
        const Int x = int_arg(args[0]);
        const Int y = int_arg(args[1]);
        const Int red = int_arg(args[2]);
        const Int green = int_arg(args[3]);
        const Int blue = int_arg(args[4]);
        require_nonnegative(x, "x", fn);
        require_nonnegative(y, "y", fn);
        require_color(red, green, blue, fn);
        expect_ok(send(fn, *state, with_ints("PIXEL", {x, y, red, green, blue})), fn);
        return self_handle(state);
    }

    if (fn == "draw_line") {
        require_count(args, 7);
        require_open(*state, fn);
        const Int x1 = int_arg(args[0]);
        const Int y1 = int_arg(args[1]);
        const Int x2 = int_arg(args[2]);
        const Int y2 = int_arg(args[3]);
        const Int red = int_arg(args[4]);
        const Int green = int_arg(args[5]);
        const Int blue = int_arg(args[6]);
        require_nonnegative(x1, "x1", fn);
        require_nonnegative(y1, "y1", fn);
        require_nonnegative(x2, "x2", fn);
        require_nonnegative(y2, "y2", fn);
        require_color(red, green, blue, fn);
        expect_ok(send(fn, *state, with_ints("LINE", {x1, y1, x2, y2, red, green, blue})), fn);
        return self_handle(state);
    }

    if (fn == "draw_rectangle" || fn == "fill_rectangle") {
        require_count(args, 7);
        require_open(*state, fn);
        const Int x = int_arg(args[0]);
        const Int y = int_arg(args[1]);
        const Int width = int_arg(args[2]);
        const Int height = int_arg(args[3]);
        const Int red = int_arg(args[4]);
        const Int green = int_arg(args[5]);
        const Int blue = int_arg(args[6]);
        require_nonnegative(x, "x", fn);
        require_nonnegative(y, "y", fn);
        require_positive(width, "width", fn);
        require_positive(height, "height", fn);
        require_color(red, green, blue, fn);
        const std::string command = fn == "draw_rectangle" ? "RECT" : "FILL_RECT";
        expect_ok(send(fn, *state,
                       with_ints(command, {x, y, width, height, red, green, blue})), fn);
        return self_handle(state);
    }

    if (fn == "draw_text") {
        require_count(args, 7);
        require_open(*state, fn);
        const Int x = int_arg(args[0]);
        const Int y = int_arg(args[1]);
        const std::string text = string_arg(args[2]);
        const Int red = int_arg(args[3]);
        const Int green = int_arg(args[4]);
        const Int blue = int_arg(args[5]);
        const Int font_size = int_arg(args[6]);
        require_nonnegative(x, "x", fn);
        require_nonnegative(y, "y", fn);
        require_color(red, green, blue, fn);
        require_positive(font_size, "font_size", fn);
        expect_ok(send(fn, *state, "TEXT " + std::to_string(x) + " " +
                                       std::to_string(y) + " " + encode_text(text) + " " +
                                       std::to_string(red) + " " + std::to_string(green) +
                                       " " + std::to_string(blue) + " " +
                                       std::to_string(font_size)),
                  fn);
        return self_handle(state);
    }

    throw ModuleError("RSDisplay." + fn + ": unknown module function");
#endif
}

Value RsDisplayModule::get_constant(const std::string& name) const {
    throw ModuleError("RSDisplay." + name + ": unknown module constant");
}

} // namespace resiris
