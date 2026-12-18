#include <aquamarine/backend/Android.hpp>
#include <aquamarine/allocator/SHM.hpp>
#include <hypr_android_bridge.h>

#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>
#include <cstdio>
#include <drm_fourcc.h>

using namespace Aquamarine;

namespace {
    uint64_t nowMonotonicNs() {
        timespec ts{};
        clock_gettime(CLOCK_MONOTONIC, &ts);
        return static_cast<uint64_t>(ts.tv_sec) * 1000000000ULL + static_cast<uint64_t>(ts.tv_nsec);
    }

    int targetRefreshHz() {
        const char* env = getenv("HYPR_ANDROID_HZ");
        if (env && *env) {
            int hz = atoi(env);
            if (hz >= 30 && hz <= 240)
                return hz;
        }
        return 90;
    }
}

// --- Input Devices ---

CAndroidPointer::CAndroidPointer(SP<CAndroidBackend> backend) : m_pBackend(backend) {}
const std::string& CAndroidPointer::getName() {
    return m_sName;
}

CAndroidKeyboard::CAndroidKeyboard(SP<CAndroidBackend> backend) : m_pBackend(backend) {}
const std::string& CAndroidKeyboard::getName() {
    return m_sName;
}

CAndroidTouch::CAndroidTouch(SP<CAndroidBackend> backend) : m_pBackend(backend) {}
const std::string& CAndroidTouch::getName() {
    return m_sName;
}

// --- CAndroidOutput ---

CAndroidOutput::CAndroidOutput(SP<CAndroidBackend> backend, const std::string& name) : m_pBackend(backend) {
    this->name       = name.empty() ? "ANDROID-1" : name;
    const int prefHz = targetRefreshHz();

    auto modePref         = Hyprutils::Memory::makeShared<SOutputMode>();
    modePref->pixelSize   = m_vSize;
    modePref->refreshRate = prefHz * 1000;
    modePref->preferred   = true;
    modes.emplace_back(modePref);

    const int altHz = (prefHz == 90) ? 60 : 90;
    auto      modeAlt = Hyprutils::Memory::makeShared<SOutputMode>();
    modeAlt->pixelSize   = m_vSize;
    modeAlt->refreshRate = altHz * 1000;
    modeAlt->preferred   = false;
    modes.emplace_back(modeAlt);

    state->setMode(modePref);
    state->setEnabled(true);
}

CAndroidOutput::~CAndroidOutput() {
    detachNativeWindow();
}

Hyprutils::Memory::CSharedPointer<IBackendImplementation> CAndroidOutput::getBackend() {
    return m_pBackend;
}

std::vector<SDRMFormat> CAndroidOutput::getRenderFormats() {
    return m_pBackend ? m_pBackend->getRenderFormats() : std::vector<SDRMFormat>{};
}

bool CAndroidOutput::pendingPageFlip() {
    return false;
}

bool CAndroidOutput::pendingIdleFrame() {
    return false;
}

void CAndroidOutput::scheduleFrame(const scheduleFrameReason reason) {
    (void)reason;
    needsFrame = true;
    if (m_bFrameScheduled || !m_pBackend || m_eglSurface == EGL_NO_SURFACE)
        return;

    m_bFrameScheduled = true;
    if (m_pNativeWindow != nullptr) {
        // Live ANativeWindow uses eglSwapInterval(1) so SurfaceFlinger VSync paces
        // eglSwapBuffers directly. Wake immediately instead of fighting a free-running timer.
        m_pBackend->armFrameTimer(1);
    } else {
        // Headless pbuffer has no VSync in eglSwapBuffers; pace to target Hz from last commit.
        const uint64_t kFramePeriodNs = 1000000000ULL / static_cast<uint64_t>(targetRefreshHz());
        const uint64_t     now            = nowMonotonicNs();
        const uint64_t     elapsed        = (m_uLastCommitNs > 0 && now >= m_uLastCommitNs) ? (now - m_uLastCommitNs) : kFramePeriodNs;
        const uint64_t     delayNs        = (elapsed < kFramePeriodNs) ? (kFramePeriodNs - elapsed) : 1ULL;
        m_pBackend->armFrameTimer(delayNs);
    }
}

bool CAndroidOutput::attachPbuffer(int32_t width, int32_t height) {
    // Headless test mode: render into an offscreen pbuffer, no Activity / no screen takeover.
    m_vSize = {static_cast<double>(width), static_cast<double>(height)};
    for (auto& m : modes)
        m->pixelSize = m_vSize;
    if (!modes.empty())
        state->setMode(modes[0]);
    m_eglDisplay = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (m_eglDisplay == EGL_NO_DISPLAY || !eglInitialize(m_eglDisplay, nullptr, nullptr)) {
        fprintf(stderr, "[CAndroidOutput] headless eglInitialize failed: 0x%x\n", eglGetError());
        return false;
    }
    const EGLint cfgAttribs[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE};
    EGLint       numCfg       = 0;
    if (!eglChooseConfig(m_eglDisplay, cfgAttribs, &m_eglConfig, 1, &numCfg) || numCfg == 0)
        return false;
    const EGLint pbAttribs[] = {EGL_WIDTH, width, EGL_HEIGHT, height, EGL_NONE};
    m_eglSurface             = eglCreatePbufferSurface(m_eglDisplay, m_eglConfig, pbAttribs);
    if (m_eglSurface == EGL_NO_SURFACE)
        return false;
    fprintf(stderr, "[CAndroidOutput] HEADLESS pbuffer EGLSurface created: %dx%d\n", width, height);
    scheduleFrame(AQ_SCHEDULE_NEW_MONITOR);
    return true;
}

bool CAndroidOutput::attachNativeWindow(ANativeWindow* window, int32_t width, int32_t height) {
    detachNativeWindow();
    if (!window)
        return false;

    m_pNativeWindow = window;
    if (width > 0 && height > 0) {
        m_vSize = {static_cast<double>(width), static_cast<double>(height)};
        for (auto& m : modes)
            m->pixelSize = m_vSize;
        if (!modes.empty())
            state->setMode(modes[0]);
    }

    if (m_eglDisplay == EGL_NO_DISPLAY) {
        m_eglDisplay = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (m_eglDisplay == EGL_NO_DISPLAY || !eglInitialize(m_eglDisplay, nullptr, nullptr)) {
            fprintf(stderr, "[CAndroidOutput] eglInitialize(EGL_DEFAULT_DISPLAY) failed: 0x%x\n", eglGetError());
            m_eglDisplay = EGL_NO_DISPLAY;
            return false;
        }
    }

    if (!m_eglConfig) {
        const EGLint cfgAttribs[] = {
            EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
            EGL_RED_SIZE, 8,
            EGL_GREEN_SIZE, 8,
            EGL_BLUE_SIZE, 8,
            EGL_ALPHA_SIZE, 8,
            EGL_NONE
        };
        EGLint numCfg = 0;
        if (!eglChooseConfig(m_eglDisplay, cfgAttribs, &m_eglConfig, 1, &numCfg) || numCfg == 0) {
            fprintf(stderr, "[CAndroidOutput] eglChooseConfig failed: 0x%x\n", eglGetError());
            return false;
        }
    }

    m_eglSurface = eglCreateWindowSurface(
        m_eglDisplay,
        m_eglConfig,
        reinterpret_cast<EGLNativeWindowType>(m_pNativeWindow),
        nullptr
    );

    if (m_eglSurface == EGL_NO_SURFACE) {
        fprintf(stderr, "[CAndroidOutput] eglCreateWindowSurface(ANativeWindow) failed: 0x%x\n", eglGetError());
        return false;
    }

    // Enable VSync-paced non-tearing swap on Android BufferQueue
    eglSwapInterval(m_eglDisplay, 1);

    fprintf(stderr, "[CAndroidOutput] ANativeWindow EGLSurface created: %dx%d dpy=%p surf=%p\n",
            width, height, m_eglDisplay, m_eglSurface);
    scheduleFrame(AQ_SCHEDULE_NEW_MONITOR);
    return true;
}

void CAndroidOutput::detachNativeWindow() {
    if (m_eglDisplay != EGL_NO_DISPLAY && m_eglSurface != EGL_NO_SURFACE) {
        if (eglGetCurrentSurface(EGL_DRAW) == m_eglSurface) {
            eglMakeCurrent(m_eglDisplay, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        }
        eglDestroySurface(m_eglDisplay, m_eglSurface);
        m_eglSurface = EGL_NO_SURFACE;
    }
    if (m_pNativeWindow) {
        hypr_bridge_release_window(m_pNativeWindow);
        m_pNativeWindow = nullptr;
    }
}

bool CAndroidOutput::commit() {
    const auto snapshot = state->snapshot();
    state->consume(snapshot);

    if (m_eglDisplay != EGL_NO_DISPLAY && m_eglSurface != EGL_NO_SURFACE) {
        eglSwapBuffers(m_eglDisplay, m_eglSurface);
    }
    m_uLastCommitNs = nowMonotonicNs();

    if (m_pBackend) {
        m_pBackend->dispatchEvents();
    }

    // Clear before emitting commit/present so listeners can schedule the next frame cleanly.
    needsFrame        = false;
    m_bFrameScheduled = false;
    events.commit.emit();
    events.present.emit(IOutput::SPresentEvent{.presented = true});
    return true;
}

bool CAndroidOutput::test() {
    return true;
}

// --- CAndroidBackend ---

CAndroidBackend::CAndroidBackend(SP<CBackend> backend) : m_pParent(backend) {}

CAndroidBackend::~CAndroidBackend() {
    m_vOutputs.clear();
    if (m_iTimerFD >= 0) {
        close(m_iTimerFD);
        m_iTimerFD = -1;
    }
}

eBackendType CAndroidBackend::type() {
    return AQ_BACKEND_ANDROID;
}

bool CAndroidBackend::start() {
    int32_t        w   = 0;
    int32_t        h   = 0;
    const bool     headless = getenv("HYPR_ANDROID_HEADLESS") != nullptr;
    ANativeWindow* win = nullptr;
    if (headless) {
        w = getenv("HYPR_ANDROID_WIDTH") ? atoi(getenv("HYPR_ANDROID_WIDTH")) : 2560;
        h = getenv("HYPR_ANDROID_HEIGHT") ? atoi(getenv("HYPR_ANDROID_HEIGHT")) : 1600;
    } else
        win = hypr_bridge_wait_for_window(10000, &w, &h);
    if (!win && !headless) {
        fprintf(stderr, "[CAndroidBackend] Timed out waiting for ANativeWindow from HyprBridgeActivity\n");
        return false;
    }

    auto selfRef = Hyprutils::Memory::reinterpretPointerCast<CAndroidBackend>(self.lock());
    m_pAllocator = CSHMAllocator::create(m_pParent);
    m_pPointer   = Hyprutils::Memory::makeShared<CAndroidPointer>(selfRef);
    m_pKeyboard  = Hyprutils::Memory::makeShared<CAndroidKeyboard>(selfRef);
    m_pTouch     = Hyprutils::Memory::makeShared<CAndroidTouch>(selfRef);

    if (m_iTimerFD < 0) {
        m_iTimerFD = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
    }

    if (!createOutput("ANDROID-1")) {
        if (win)
            hypr_bridge_release_window(win);
        return false;
    }

    if (headless ? !m_vOutputs[0]->attachPbuffer(w, h) : !m_vOutputs[0]->attachNativeWindow(win, w, h)) {
        return false;
    }

    m_bRunning = true;
    return true;
}

void CAndroidBackend::armFrameTimer(uint64_t delayNs) {
    if (m_iTimerFD < 0)
        return;
    if (delayNs == 0)
        delayNs = 1;
    itimerspec ts{};
    ts.it_value.tv_sec  = static_cast<time_t>(delayNs / 1000000000ULL);
    ts.it_value.tv_nsec = static_cast<long>(delayNs % 1000000000ULL);
    timerfd_settime(m_iTimerFD, 0, &ts, nullptr);
}

std::vector<SP<SPollFD>> CAndroidBackend::pollFDs() {
    std::vector<SP<SPollFD>> fds;

    int efd = hypr_bridge_get_event_fd();
    if (efd >= 0) {
        auto evPoll      = Hyprutils::Memory::makeShared<SPollFD>();
        evPoll->fd       = efd;
        evPoll->onSignal = [this]() { dispatchEvents(); };
        fds.emplace_back(evPoll);
    }

    if (m_iTimerFD < 0) {
        m_iTimerFD = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
    }

    if (m_iTimerFD >= 0) {
        auto timerPoll      = Hyprutils::Memory::makeShared<SPollFD>();
        timerPoll->fd       = m_iTimerFD;
        timerPoll->onSignal = [this]() {
            uint64_t exp = 0;
            if (read(m_iTimerFD, &exp, sizeof(exp)) > 0) {
                dispatchEvents();
                if (!m_vOutputs.empty()) {
                    auto& out = m_vOutputs[0];
                    out->m_bFrameScheduled = false;
                    if (out->m_eglSurface != EGL_NO_SURFACE && out->needsFrame) {
                        out->events.frame.emit();
                    }
                }
            }
        };
        fds.emplace_back(timerPoll);

        if (!m_vOutputs.empty() && m_vOutputs[0]->needsFrame && !m_vOutputs[0]->m_bFrameScheduled) {
            m_vOutputs[0]->scheduleFrame(IOutput::AQ_SCHEDULE_NEW_MONITOR);
        }
    }

    return fds;
}

int CAndroidBackend::drmFD() {
    return -1;
}

int CAndroidBackend::drmRenderNodeFD() {
    return -1;
}

bool CAndroidBackend::dispatchEvents() {
    if (!m_bInputEmitted && m_pParent) {
        m_bInputEmitted = true;
        if (m_pPointer)
            m_pParent->events.newPointer.emit(m_pPointer);
        if (m_pKeyboard)
            m_pParent->events.newKeyboard.emit(m_pKeyboard);
        if (m_pTouch)
            m_pParent->events.newTouch.emit(m_pTouch);
    }

    static bool pressedKeys[256] = {false};

    hypr_bridge_event_t ev{};
    while (hypr_bridge_poll_event(&ev)) {
        switch (ev.type) {
            case HYPR_BRIDGE_EV_SURFACE_CREATED:
            case HYPR_BRIDGE_EV_SURFACE_CHANGED: {
                if (!m_vOutputs.empty()) {
                    int32_t        w   = 0;
                    int32_t        h   = 0;
                    ANativeWindow* win = hypr_bridge_acquire_window(&w, &h);
                    if (win) {
                        m_vOutputs[0]->attachNativeWindow(win, w, h);
                        m_vOutputs[0]->events.state.emit(IOutput::SStateEvent{.size = m_vOutputs[0]->m_vSize});
                    }
                }
                break;
            }
            case HYPR_BRIDGE_EV_SURFACE_DESTROYED: {
                if (!m_vOutputs.empty()) {
                    m_vOutputs[0]->detachNativeWindow();
                }
                break;
            }
            case HYPR_BRIDGE_EV_TOUCH: {
                if (m_pTouch && !m_vOutputs.empty()) {
                    auto   outSize = m_vOutputs[0]->m_vSize;
                    double normX   = (outSize.x > 0) ? static_cast<double>(ev.data.touch.x) / outSize.x : 0.0;
                    double normY   = (outSize.y > 0) ? static_cast<double>(ev.data.touch.y) / outSize.y : 0.0;

                    switch (ev.data.touch.action) {
                        case HYPR_BRIDGE_TOUCH_DOWN:
                            m_pTouch->events.down.emit(ITouch::SDownEvent{
                                .timeMs  = ev.time_ms,
                                .touchID = ev.data.touch.pointer_id,
                                .pos     = {normX, normY},
                            });
                            break;
                        case HYPR_BRIDGE_TOUCH_UP:
                            m_pTouch->events.up.emit(ITouch::SUpEvent{
                                .timeMs  = ev.time_ms,
                                .touchID = ev.data.touch.pointer_id,
                            });
                            break;
                        case HYPR_BRIDGE_TOUCH_MOVE:
                            m_pTouch->events.move.emit(ITouch::SMotionEvent{
                                .timeMs  = ev.time_ms,
                                .touchID = ev.data.touch.pointer_id,
                                .pos     = {normX, normY},
                            });
                            break;
                        case HYPR_BRIDGE_TOUCH_CANCEL:
                            m_pTouch->events.cancel.emit(ITouch::SCancelEvent{
                                .timeMs  = ev.time_ms,
                                .touchID = ev.data.touch.pointer_id,
                            });
                            break;
                        default: break;
                    }
                    m_pTouch->events.frame.emit();
                    m_vOutputs[0]->needsFrame = true;
                }
                break;
            }
            case HYPR_BRIDGE_EV_POINTER_MOTION: {
                if (m_pPointer && !m_vOutputs.empty()) {
                    auto   outSize = m_vOutputs[0]->m_vSize;
                    double normX   = (outSize.x > 0) ? static_cast<double>(ev.data.motion.x) / outSize.x : 0.0;
                    double normY   = (outSize.y > 0) ? static_cast<double>(ev.data.motion.y) / outSize.y : 0.0;
                    m_pPointer->events.warp.emit(IPointer::SWarpEvent{
                        .timeMs   = ev.time_ms,
                        .absolute = {normX, normY},
                        .output   = m_vOutputs[0],
                    });
                    m_pPointer->events.frame.emit();
                    m_vOutputs[0]->needsFrame = true;
                }
                break;
            }
            case HYPR_BRIDGE_EV_POINTER_BUTTON: {
                if (m_pPointer) {
                    m_pPointer->events.button.emit(IPointer::SButtonEvent{
                        .timeMs  = ev.time_ms,
                        .button  = ev.data.button.linux_button,
                        .pressed = ev.data.button.pressed,
                    });
                    m_pPointer->events.frame.emit();
                }
                break;
            }
            case HYPR_BRIDGE_EV_POINTER_SCROLL: {
                if (m_pPointer) {
                    if (ev.data.scroll.v_scroll != 0.0f) {
                        double dir = -static_cast<double>(ev.data.scroll.v_scroll);
                        m_pPointer->events.axis.emit(IPointer::SAxisEvent{
                            .timeMs   = ev.time_ms,
                            .axis     = IPointer::AQ_POINTER_AXIS_VERTICAL,
                            .source   = IPointer::AQ_POINTER_AXIS_SOURCE_WHEEL,
                            .delta    = dir * 15.0,
                            .discrete = dir,
                        });
                    }
                    if (ev.data.scroll.h_scroll != 0.0f) {
                        double dir = static_cast<double>(ev.data.scroll.h_scroll);
                        m_pPointer->events.axis.emit(IPointer::SAxisEvent{
                            .timeMs   = ev.time_ms,
                            .axis     = IPointer::AQ_POINTER_AXIS_HORIZONTAL,
                            .source   = IPointer::AQ_POINTER_AXIS_SOURCE_WHEEL,
                            .delta    = dir * 15.0,
                            .discrete = dir,
                        });
                    }
                    m_pPointer->events.frame.emit();
                }
                break;
            }
            case HYPR_BRIDGE_EV_KEY: {
                uint32_t k         = ev.data.key.evdev_keycode;
                bool     isPressed = ev.data.key.pressed;
                if (k < 256) {
                    if (isPressed && pressedKeys[k])
                        break;
                    if (!isPressed && !pressedKeys[k])
                        break;
                    pressedKeys[k] = isPressed;
                }
                if (m_pKeyboard) {
                    m_pKeyboard->events.key.emit(IKeyboard::SKeyEvent{
                        .timeMs  = ev.time_ms,
                        .key     = k,
                        .pressed = isPressed,
                    });
                }
                break;
            }
            case HYPR_BRIDGE_EV_FOCUS: {
                if (!ev.data.focus.focused && m_pKeyboard) {
                    for (uint32_t k = 0; k < 256; ++k) {
                        if (pressedKeys[k]) {
                            pressedKeys[k] = false;
                            m_pKeyboard->events.key.emit(IKeyboard::SKeyEvent{
                                .timeMs  = ev.time_ms,
                                .key     = k,
                                .pressed = false,
                            });
                        }
                    }
                }
                break;
            }
            default: break;
        }
    }

    return true;
}

uint32_t CAndroidBackend::capabilities() {
    return IBackendImplementation::AQ_BACKEND_CAPABILITY_POINTER;
}

void CAndroidBackend::onReady() {
    if (!m_vOutputs.empty() && m_pParent) {
        if (!m_vOutputs[0]->swapchain)
            m_vOutputs[0]->swapchain = CSwapchain::create(m_pAllocator, self.lock());
        m_pParent->events.newOutput.emit(m_vOutputs[0]);
    }
    // Note: newPointer / newKeyboard / newTouch are deferred to the first
    // dispatchEvents() tick so Hyprland's g_pInputManager is initialized first.
}

std::vector<SDRMFormat> CAndroidBackend::getRenderFormats() {
    return {
        {.drmFormat = DRM_FORMAT_ARGB8888, .modifiers = {DRM_FORMAT_MOD_LINEAR}},
        {.drmFormat = DRM_FORMAT_XRGB8888, .modifiers = {DRM_FORMAT_MOD_LINEAR}},
        {.drmFormat = DRM_FORMAT_ABGR8888, .modifiers = {DRM_FORMAT_MOD_LINEAR}},
        {.drmFormat = DRM_FORMAT_XBGR8888, .modifiers = {DRM_FORMAT_MOD_LINEAR}},
    };
}

std::vector<SDRMFormat> CAndroidBackend::getCursorFormats() {
    return getRenderFormats();
}

bool CAndroidBackend::createOutput(const std::string& name) {
    auto selfRef      = Hyprutils::Memory::reinterpretPointerCast<CAndroidBackend>(self.lock());
    auto output       = Hyprutils::Memory::makeShared<CAndroidOutput>(selfRef, name);
    output->swapchain = CSwapchain::create(m_pAllocator, selfRef);
    m_vOutputs.emplace_back(output);
    return true;
}

SP<IAllocator> CAndroidBackend::preferredAllocator() {
    return m_pAllocator;
}

std::vector<SP<IAllocator>> CAndroidBackend::getAllocators() {
    return {m_pAllocator};
}

Hyprutils::Memory::CWeakPointer<IBackendImplementation> CAndroidBackend::getPrimary() {
    return self;
}
