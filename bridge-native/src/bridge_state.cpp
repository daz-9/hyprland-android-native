#include "hypr_android_bridge.h"

#include <android/native_window.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <string>
#include <thread>
#include <vector>
#include <algorithm>
#include <chrono>
#include <linux/input-event-codes.h>

namespace {

struct BridgeState {
    std::mutex              mtx;
    std::condition_variable cv;
    ANativeWindow*          window = nullptr;
    int32_t                 width  = 0;
    int32_t                 height = 0;
    int                     efd    = -1;
    std::deque<hypr_bridge_event_t> queue;

    BridgeState() {
        efd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    }

    ~BridgeState() {
        if (window) {
            ANativeWindow_release(window);
            window = nullptr;
        }
        if (efd >= 0) {
            close(efd);
            efd = -1;
        }
    }

    void signalFD() {
        if (efd >= 0) {
            uint64_t val = 1;
            ssize_t _    = write(efd, &val, sizeof(val));
            (void)_;
        }
    }
};

BridgeState& state() {
    static BridgeState s;
    return s;
}

constexpr uint32_t kMaxClipBytes = 4 * 1024 * 1024; // 4 MiB safety cap

struct ClipServer {
    std::mutex       mtx;
    bool             started = false;
    std::vector<int> clients;
    std::string      lastFromAndroid;
};

ClipServer& clipState() {
    static ClipServer cs;
    return cs;
}

bool writeAll(int fd, const void* buf, size_t n) {
    const auto* p = static_cast<const uint8_t*>(buf);
    while (n > 0) {
        ssize_t w = send(fd, p, n, MSG_NOSIGNAL);
        if (w <= 0)
            return false;
        p += w;
        n -= static_cast<size_t>(w);
    }
    return true;
}

bool readAll(int fd, void* buf, size_t n) {
    auto* p = static_cast<uint8_t*>(buf);
    while (n > 0) {
        ssize_t r = recv(fd, p, n, 0);
        if (r <= 0)
            return false;
        p += r;
        n -= static_cast<size_t>(r);
    }
    return true;
}

bool sendFrame(int fd, const std::string& text) {
    if (text.size() > kMaxClipBytes)
        return false;
    uint32_t len = static_cast<uint32_t>(text.size());
    uint8_t hdr[4] = {
        static_cast<uint8_t>(len & 0xFF),
        static_cast<uint8_t>((len >> 8) & 0xFF),
        static_cast<uint8_t>((len >> 16) & 0xFF),
        static_cast<uint8_t>((len >> 24) & 0xFF),
    };
    return writeAll(fd, hdr, sizeof(hdr)) && (len == 0 || writeAll(fd, text.data(), len));
}

void broadcastToClients(const std::string& text) {
    auto& cs = clipState();
    std::lock_guard<std::mutex> lock(cs.mtx);
    cs.lastFromAndroid = text;
    std::vector<int> alive;
    alive.reserve(cs.clients.size());
    for (int cfd : cs.clients) {
        if (sendFrame(cfd, text)) {
            alive.push_back(cfd);
        } else {
            close(cfd);
        }
    }
    cs.clients.swap(alive);
}

void handleClipClient(int cfd) {
    // Replay the latest Android clipboard text to newly connected clients.
    {
        auto& cs = clipState();
        std::lock_guard<std::mutex> lock(cs.mtx);
        if (!cs.lastFromAndroid.empty()) {
            if (!sendFrame(cfd, cs.lastFromAndroid)) {
                close(cfd);
                return;
            }
        }
        cs.clients.push_back(cfd);
    }

    uint8_t hdr[4];
    std::string payload;
    while (readAll(cfd, hdr, sizeof(hdr))) {
        uint32_t len = static_cast<uint32_t>(hdr[0]) |
                       (static_cast<uint32_t>(hdr[1]) << 8) |
                       (static_cast<uint32_t>(hdr[2]) << 16) |
                       (static_cast<uint32_t>(hdr[3]) << 24);
        if (len > kMaxClipBytes)
            break;
        payload.resize(len);
        if (len > 0 && !readAll(cfd, payload.data(), len))
            break;
        if (!payload.empty())
            hypr_bridge_set_android_clipboard(payload.c_str());
    }

    {
        auto& cs = clipState();
        std::lock_guard<std::mutex> lock(cs.mtx);
        auto it = std::find(cs.clients.begin(), cs.clients.end(), cfd);
        if (it != cs.clients.end())
            cs.clients.erase(it);
    }
    close(cfd);
}

void runClipServer() {
    const char* rt = std::getenv("XDG_RUNTIME_DIR");
    if (!rt || !*rt)
        return;

    std::string sockPath = std::string(rt) + "/hypr-clipboard.sock";
    if (sockPath.size() >= sizeof(sockaddr_un::sun_path)) {
        fprintf(stderr, "[hypr-bridge] clipboard socket path too long: %s\n", sockPath.c_str());
        return;
    }

    unlink(sockPath.c_str());
    int sfd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (sfd < 0)
        return;

    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, sockPath.c_str(), sizeof(addr.sun_path) - 1);

    if (bind(sfd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0 ||
        listen(sfd, 4) < 0) {
        close(sfd);
        return;
    }
    chmod(sockPath.c_str(), 0600);

    for (;;) {
        int cfd = accept(sfd, nullptr, nullptr);
        if (cfd < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        std::thread(handleClipClient, cfd).detach();
    }
    close(sfd);
    unlink(sockPath.c_str());
}

} // namespace

extern "C" {

int hypr_bridge_get_event_fd(void) {
    return state().efd;
}

ANativeWindow* hypr_bridge_wait_for_window(int timeout_ms, int32_t* out_width, int32_t* out_height) {
    auto& s = state();
    std::unique_lock<std::mutex> lock(s.mtx);
    if (!s.window && timeout_ms != 0) {
        if (timeout_ms < 0) {
            s.cv.wait(lock, [&]() { return s.window != nullptr; });
        } else {
            s.cv.wait_for(lock, std::chrono::milliseconds(timeout_ms), [&]() { return s.window != nullptr; });
        }
    }
    if (!s.window)
        return nullptr;

    ANativeWindow_acquire(s.window);
    if (out_width)
        *out_width = s.width;
    if (out_height)
        *out_height = s.height;
    return s.window;
}

ANativeWindow* hypr_bridge_acquire_window(int32_t* out_width, int32_t* out_height) {
    return hypr_bridge_wait_for_window(0, out_width, out_height);
}

void hypr_bridge_release_window(ANativeWindow* window) {
    if (window)
        ANativeWindow_release(window);
}

void hypr_bridge_push_surface(ANativeWindow* window, int32_t width, int32_t height, bool is_change) {
    auto& s = state();
    {
        std::lock_guard<std::mutex> lock(s.mtx);
        if (s.window != window) {
            if (s.window)
                ANativeWindow_release(s.window);
            s.window = window;
            if (s.window)
                ANativeWindow_acquire(s.window);
        }
        s.width  = width;
        s.height = height;

        hypr_bridge_event_t ev{};
        ev.type                = is_change ? HYPR_BRIDGE_EV_SURFACE_CHANGED : HYPR_BRIDGE_EV_SURFACE_CREATED;
        ev.data.surface.width  = width;
        ev.data.surface.height = height;
        s.queue.push_back(ev);
    }
    s.cv.notify_all();
    s.signalFD();
}

void hypr_bridge_push_surface_destroyed(void) {
    auto& s = state();
    {
        std::lock_guard<std::mutex> lock(s.mtx);
        if (s.window) {
            ANativeWindow_release(s.window);
            s.window = nullptr;
        }
        hypr_bridge_event_t ev{};
        ev.type = HYPR_BRIDGE_EV_SURFACE_DESTROYED;
        s.queue.push_back(ev);
    }
    s.signalFD();
}

void hypr_bridge_push_event(const hypr_bridge_event_t* ev) {
    if (!ev)
        return;
    auto& s = state();
    {
        std::lock_guard<std::mutex> lock(s.mtx);
        if (s.queue.size() < 4096) {
            s.queue.push_back(*ev);
        }
    }
    s.signalFD();
}

void hypr_bridge_push_clipboard(const char* text) {
    if (!text || !*text)
        return;
    broadcastToClients(text);
}

void hypr_bridge_start_clipboard_server(void) {
    auto& cs = clipState();
    std::lock_guard<std::mutex> lock(cs.mtx);
    if (cs.started)
        return;
    cs.started = true;
    std::thread(runClipServer).detach();
}

bool hypr_bridge_poll_event(hypr_bridge_event_t* out_ev) {
    if (!out_ev)
        return false;
    auto& s = state();
    std::lock_guard<std::mutex> lock(s.mtx);
    if (s.queue.empty()) {
        if (s.efd >= 0) {
            uint64_t dummy = 0;
            ssize_t _      = read(s.efd, &dummy, sizeof(dummy));
            (void)_;
        }
        return false;
    }
    *out_ev = s.queue.front();
    s.queue.pop_front();
    return true;
}

uint32_t hypr_bridge_android_key_to_evdev(int32_t android_keycode, int32_t scan_code) {
    // Hardware keyboards on Android pass the Linux evdev scanCode directly.
    if (scan_code > 0 && scan_code < 256)
        return static_cast<uint32_t>(scan_code);

    // Fallback mapping from Android AKEYCODE_* (for virtual/IME keyboards)
    switch (android_keycode) {
        case 4: return KEY_ESC;         // BACK -> ESC
        case 7: return KEY_0;
        case 8: return KEY_1;
        case 9: return KEY_2;
        case 10: return KEY_3;
        case 11: return KEY_4;
        case 12: return KEY_5;
        case 13: return KEY_6;
        case 14: return KEY_7;
        case 15: return KEY_8;
        case 16: return KEY_9;
        case 19: return KEY_UP;
        case 20: return KEY_DOWN;
        case 21: return KEY_LEFT;
        case 22: return KEY_RIGHT;
        case 29: return KEY_A;
        case 30: return KEY_B;
        case 31: return KEY_C;
        case 32: return KEY_D;
        case 33: return KEY_E;
        case 34: return KEY_F;
        case 35: return KEY_G;
        case 36: return KEY_H;
        case 37: return KEY_I;
        case 38: return KEY_J;
        case 39: return KEY_K;
        case 40: return KEY_L;
        case 41: return KEY_M;
        case 42: return KEY_N;
        case 43: return KEY_O;
        case 44: return KEY_P;
        case 45: return KEY_Q;
        case 46: return KEY_R;
        case 47: return KEY_S;
        case 48: return KEY_T;
        case 49: return KEY_U;
        case 50: return KEY_V;
        case 51: return KEY_W;
        case 52: return KEY_X;
        case 53: return KEY_Y;
        case 54: return KEY_Z;
        case 55: return KEY_COMMA;
        case 56: return KEY_DOT;
        case 57: return KEY_LEFTALT;
        case 58: return KEY_RIGHTALT;
        case 59: return KEY_LEFTSHIFT;
        case 60: return KEY_RIGHTSHIFT;
        case 61: return KEY_TAB;
        case 62: return KEY_SPACE;
        case 66: return KEY_ENTER;
        case 67: return KEY_BACKSPACE;
        case 68: return KEY_GRAVE;
        case 69: return KEY_MINUS;
        case 70: return KEY_EQUAL;
        case 71: return KEY_LEFTBRACE;
        case 72: return KEY_RIGHTBRACE;
        case 73: return KEY_BACKSLASH;
        case 74: return KEY_SEMICOLON;
        case 75: return KEY_APOSTROPHE;
        case 76: return KEY_SLASH;
        case 111: return KEY_ESC;
        case 112: return KEY_DELETE;
        case 113: return KEY_LEFTCTRL;
        case 114: return KEY_RIGHTCTRL;
        case 115: return KEY_CAPSLOCK;
        case 117: return KEY_LEFTMETA;
        case 118: return KEY_RIGHTMETA;
        case 122: return KEY_HOME;
        case 123: return KEY_END;
        case 124: return KEY_INSERT;
        case 131: return KEY_F1;
        case 132: return KEY_F2;
        case 133: return KEY_F3;
        case 134: return KEY_F4;
        case 135: return KEY_F5;
        case 136: return KEY_F6;
        case 137: return KEY_F7;
        case 138: return KEY_F8;
        case 139: return KEY_F9;
        case 140: return KEY_F10;
        case 141: return KEY_F11;
        case 142: return KEY_F12;
        default: return 0;
    }
}

} // extern "C"
