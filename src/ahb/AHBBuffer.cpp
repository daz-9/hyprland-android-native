#include "AHBBuffer.hpp"

#include "protocols/types/Buffer.hpp"
#include "protocols/types/WLBuffer.hpp"
#include "render/OpenGL.hpp"
#include "render/gl/GLTexture.hpp"
#include "helpers/Format.hpp"
#include "debug/log/Logger.hpp"

#include "zwp-ahb-buffer-v1-server-protocol.h"

#include <dlfcn.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <unistd.h>
#include <mutex>
#include <unordered_map>
#include <vector>

#ifndef EGL_NATIVE_BUFFER_ANDROID
#define EGL_NATIVE_BUFFER_ANDROID 0x3140
#endif
#ifndef EGL_SYNC_NATIVE_FENCE_ANDROID
#define EGL_SYNC_NATIVE_FENCE_ANDROID 0x3144
#endif
#ifndef EGL_SYNC_NATIVE_FENCE_FD_ANDROID
#define EGL_SYNC_NATIVE_FENCE_FD_ANDROID 0x3145
#endif

namespace {

using PFN_AHB_recvHandle = int (*)(int socketFd, void** outBuffer);
using PFN_AHB_release    = void (*)(void* buffer);
using PFN_eglGetNativeClientBufferANDROID = EGLClientBuffer (*)(const void* buffer);

struct AHBApi {
    void*                             lib        = nullptr;
    PFN_AHB_recvHandle                recvHandle = nullptr;
    PFN_AHB_release                   release    = nullptr;
    PFN_eglGetNativeClientBufferANDROID getClientBuf = nullptr;
    bool                              tried      = false;
};

AHBApi& ahbApi() {
    static AHBApi api;
    if (!api.tried) {
        api.tried = true;
        api.lib   = dlopen("/system/lib64/libandroid.so", RTLD_NOW | RTLD_GLOBAL);
        if (!api.lib)
            api.lib = dlopen("libandroid.so", RTLD_NOW | RTLD_GLOBAL);
        if (api.lib) {
            api.recvHandle = reinterpret_cast<PFN_AHB_recvHandle>(dlsym(api.lib, "AHardwareBuffer_recvHandleFromUnixSocket"));
            api.release    = reinterpret_cast<PFN_AHB_release>(dlsym(api.lib, "AHardwareBuffer_release"));
        }
        api.getClientBuf = reinterpret_cast<PFN_eglGetNativeClientBufferANDROID>(eglGetProcAddress("eglGetNativeClientBufferANDROID"));
        if (!api.getClientBuf)
            api.getClientBuf = reinterpret_cast<PFN_eglGetNativeClientBufferANDROID>(dlsym(RTLD_DEFAULT, "eglGetNativeClientBufferANDROID"));
    }
    return api;
}

std::mutex       g_fenceMtx;
std::vector<int> g_pendingFences;

void queueAcquireFence(int fd) {
    if (fd < 0)
        return;
    std::lock_guard<std::mutex> lock(g_fenceMtx);
    if (g_pendingFences.size() > 64) {
        close(fd);
        return;
    }
    g_pendingFences.push_back(fd);
}

class CAHBBuffer : public IHLBuffer {
  public:
    CAHBBuffer(uint32_t id, wl_client* client, int32_t w, int32_t h, uint32_t drmFormat, void* ahb) : m_ahb(ahb), m_drmFormat(drmFormat) {
        size       = {sc<double>(w), sc<double>(h)};
        m_opaque   = NFormatUtils::isFormatOpaque(drmFormat);
        m_resource = CWLBufferResource::create(makeShared<CWlBuffer>(client, 1, id));
        if UNLIKELY (!m_resource->good())
            return;

        auto& api = ahbApi();
        auto& gl  = Render::GL::gl();
        if (!gl || !api.getClientBuf || !gl->m_proc.eglCreateImageKHR)
            return;

        gl->makeEGLCurrent();
        EGLClientBuffer cb = api.getClientBuf(m_ahb);
        if (!cb) {
            LOG(Log::ERR, "[AHBBuffer] eglGetNativeClientBufferANDROID returned NULL");
            return;
        }
        const EGLint imgAttribs[] = {EGL_IMAGE_PRESERVED_KHR, EGL_TRUE, EGL_NONE};
        EGLImageKHR  image        = gl->m_proc.eglCreateImageKHR(gl->m_eglDisplay, EGL_NO_CONTEXT, EGL_NATIVE_BUFFER_ANDROID, cb, imgAttribs);
        if (image == EGL_NO_IMAGE_KHR) {
            LOG(Log::ERR, "[AHBBuffer] eglCreateImageKHR(EGL_NATIVE_BUFFER_ANDROID) failed: 0x{:x}", eglGetError());
            return;
        }

        Aquamarine::SDMABUFAttrs attrs{};
        attrs.size   = size;
        attrs.format = drmFormat;
        m_texture    = makeShared<Render::GL::CGLTexture>(attrs, image, m_opaque);
        m_success    = m_texture && m_texture->ok();
    }

    ~CAHBBuffer() override {
        if (m_resource)
            m_resource->sendRelease();
        if (m_ahb) {
            auto& api = ahbApi();
            if (api.release)
                api.release(m_ahb);
            m_ahb = nullptr;
        }
    }

    Aquamarine::eBufferCapability caps() override {
        return Aquamarine::eBufferCapability::BUFFER_CAPABILITY_DATAPTR;
    }
    Aquamarine::eBufferType type() override {
        return Aquamarine::eBufferType::BUFFER_TYPE_DMABUF;
    }
    bool isSynchronous() override {
        return false;
    }
    void update(const CRegion&) override {
        ;
    }
    Aquamarine::SDMABUFAttrs dmabuf() override {
        Aquamarine::SDMABUFAttrs attrs{};
        attrs.size   = size;
        attrs.format = m_drmFormat;
        return attrs;
    }
    std::tuple<uint8_t*, uint32_t, size_t> beginDataPtr(uint32_t) override {
        return {nullptr, 0, 0};
    }
    void endDataPtr() override {
        ;
    }
    bool good() override {
        return m_success;
    }

  public:
    CHyprSignalListener m_destroyListener;

  private:
    void*    m_ahb       = nullptr;
    uint32_t m_drmFormat = 0;
    bool     m_success   = false;
};

void handleDestroy(wl_client*, wl_resource* res) {
    wl_resource_destroy(res);
}

std::vector<SP<CAHBBuffer>> g_liveBuffers;

void handleCreateBuffer(wl_client* client, wl_resource* res, uint32_t id, int32_t width, int32_t height, uint32_t drmFormat, int32_t socketFd) {
    auto& api = ahbApi();
    void* ahb = nullptr;
    if (!api.recvHandle || api.recvHandle(socketFd, &ahb) != 0 || !ahb) {
        LOG(Log::ERR, "[AHBBuffer] AHardwareBuffer_recvHandleFromUnixSocket failed");
        close(socketFd);
        wl_resource_post_error(res, 0, "AHardwareBuffer_recvHandleFromUnixSocket failed");
        return;
    }
    close(socketFd);

    auto buf = makeShared<CAHBBuffer>(id, client, width, height, drmFormat, ahb);
    if (!buf->good()) {
        LOG(Log::ERR, "[AHBBuffer] failed to import {}x{} format=0x{:x} AHB", width, height, drmFormat);
        return;
    }
    if (buf->m_resource)
        buf->m_resource->m_buffer = buf;

    auto* raw = buf.get();
    buf->m_destroyListener = buf->events.destroy.listen([raw] {
        std::erase_if(g_liveBuffers, [raw](const SP<CAHBBuffer>& b) { return b.get() == raw; });
    });
    g_liveBuffers.push_back(std::move(buf));
}

void handleSetAcquireFence(wl_client*, wl_resource*, wl_resource*, int32_t syncFd) {
    // Takes ownership of syncFd; drained on GPU via eglWaitSyncKHR before next frame.
    queueAcquireFence(syncFd);
}

const struct zwp_ahb_buffer_manager_v1_interface g_managerImpl = {
    .destroy           = handleDestroy,
    .create_buffer     = handleCreateBuffer,
    .set_acquire_fence = handleSetAcquireFence,
};

void bindManager(wl_client* client, void*, uint32_t version, uint32_t id) {
    wl_resource* res = wl_resource_create(client, &zwp_ahb_buffer_manager_v1_interface, version, id);
    if (!res) {
        wl_client_post_no_memory(client);
        return;
    }
    wl_resource_set_implementation(res, &g_managerImpl, nullptr, nullptr);
}

wl_global* g_global = nullptr;

} // namespace

namespace AHBBuffer {

void registerGlobal(wl_display* display) {
    if (!display || g_global)
        return;
    auto& api = ahbApi();
    if (!api.recvHandle || !api.release || !api.getClientBuf) {
        LOG(Log::WARN, "[AHBBuffer] Android AHB / EGL APIs unavailable; not advertising zwp_ahb_buffer_manager_v1");
        return;
    }
    g_global = wl_global_create(display, &zwp_ahb_buffer_manager_v1_interface, 1, nullptr, bindManager);
    if (g_global)
        LOG(Log::INFO, "[AHBBuffer] Advertising zwp_ahb_buffer_manager_v1 (zero-copy PanVK Vulkan clients)");
}

void drainPendingFences() {
    std::vector<int> fds;
    {
        std::lock_guard<std::mutex> lock(g_fenceMtx);
        if (g_pendingFences.empty())
            return;
        fds.swap(g_pendingFences);
    }

    auto& gl = Render::GL::gl();
    if (!gl || !gl->m_proc.eglCreateSyncKHR || !gl->m_proc.eglWaitSyncKHR) {
        for (int fd : fds)
            close(fd);
        return;
    }

    for (int fd : fds) {
        const EGLint attrs[] = {EGL_SYNC_NATIVE_FENCE_FD_ANDROID, fd, EGL_NONE};
        EGLSyncKHR   sync    = gl->m_proc.eglCreateSyncKHR(gl->m_eglDisplay, EGL_SYNC_NATIVE_FENCE_ANDROID, attrs);
        if (sync != EGL_NO_SYNC_KHR) {
            gl->m_proc.eglWaitSyncKHR(gl->m_eglDisplay, sync, 0);
            if (gl->m_proc.eglDestroySyncKHR)
                gl->m_proc.eglDestroySyncKHR(gl->m_eglDisplay, sync);
        } else {
            close(fd);
        }
    }
}

} // namespace AHBBuffer
