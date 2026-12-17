#pragma once

#include "Backend.hpp"
#include "../output/Output.hpp"
#include "../input/Input.hpp"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <cstdint>
#include <hyprutils/math/Vector2D.hpp>
#include <hyprutils/memory/SharedPtr.hpp>
#include <hyprutils/memory/WeakPtr.hpp>

struct ANativeWindow;

namespace Aquamarine {

    template <typename T>
    using SP = Hyprutils::Memory::CSharedPointer<T>;

    class CAndroidBackend;

    class CAndroidPointer : public IPointer {
      public:
        CAndroidPointer(SP<CAndroidBackend> backend);
        virtual ~CAndroidPointer() = default;
        virtual const std::string& getName() override;

        SP<CAndroidBackend> m_pBackend;
        std::string         m_sName = "Android-Pointer";
    };

    class CAndroidKeyboard : public IKeyboard {
      public:
        CAndroidKeyboard(SP<CAndroidBackend> backend);
        virtual ~CAndroidKeyboard() = default;
        virtual const std::string& getName() override;

        SP<CAndroidBackend> m_pBackend;
        std::string         m_sName = "Android-Keyboard";
    };

    class CAndroidTouch : public ITouch {
      public:
        CAndroidTouch(SP<CAndroidBackend> backend);
        virtual ~CAndroidTouch() = default;
        virtual const std::string& getName() override;

        SP<CAndroidBackend> m_pBackend;
        std::string         m_sName = "Android-Touch";
    };

    class CAndroidOutput : public IOutput {
      public:
        CAndroidOutput(SP<CAndroidBackend> backend, const std::string& name);
        virtual ~CAndroidOutput();

        virtual bool                                                      commit() override;
        virtual bool                                                      test() override;
        virtual Hyprutils::Memory::CSharedPointer<IBackendImplementation> getBackend() override;
        virtual std::vector<SDRMFormat>                                   getRenderFormats() override;
        virtual void                                                      scheduleFrame(const scheduleFrameReason reason = AQ_SCHEDULE_UNKNOWN) override;
        virtual bool                                                      pendingPageFlip() override;
        virtual bool                                                      pendingIdleFrame() override;

        bool                                                              attachPbuffer(int32_t width, int32_t height);
        bool                                                              attachNativeWindow(ANativeWindow* window, int32_t width, int32_t height);
        void                                                              detachNativeWindow();

        SP<CAndroidBackend>                                               m_pBackend;
        Hyprutils::Math::Vector2D                                         m_vSize = {2560, 1600};

        ANativeWindow*                                                    m_pNativeWindow   = nullptr;
        EGLDisplay                                                        m_eglDisplay      = EGL_NO_DISPLAY;
        EGLConfig                                                         m_eglConfig       = nullptr;
        EGLSurface                                                        m_eglSurface      = EGL_NO_SURFACE;
        bool                                                              m_bFrameScheduled = false;
        uint64_t                                                          m_uLastCommitNs   = 0;
    };

    class CAndroidBackend : public IBackendImplementation {
      public:
        CAndroidBackend(SP<CBackend> backend);
        virtual ~CAndroidBackend();

        virtual eBackendType                                            type() override;
        virtual bool                                                    start() override;
        virtual std::vector<SP<SPollFD>>                                pollFDs() override;
        virtual int                                                     drmFD() override;
        virtual bool                                                    dispatchEvents() override;
        virtual uint32_t                                                capabilities() override;
        virtual void                                                    onReady() override;
        virtual std::vector<SDRMFormat>                                 getRenderFormats() override;
        virtual std::vector<SDRMFormat>                                 getCursorFormats() override;
        virtual bool                                                    createOutput(const std::string& name = "") override;
        virtual SP<IAllocator>                                          preferredAllocator() override;
        virtual std::vector<SP<IAllocator>>                             getAllocators() override;
        virtual Hyprutils::Memory::CWeakPointer<IBackendImplementation> getPrimary() override;
        virtual int                                                     drmRenderNodeFD() override;

        SP<CBackend>                                                    m_pParent;
        Hyprutils::Memory::CWeakPointer<CAndroidBackend>                self;

        std::vector<SP<CAndroidOutput>>                                 m_vOutputs;
        SP<CAndroidPointer>                                             m_pPointer;
        SP<CAndroidKeyboard>                                            m_pKeyboard;
        SP<CAndroidTouch>                                               m_pTouch;
        SP<IAllocator>                                                  m_pAllocator;

        void                                                            armFrameTimer(uint64_t delayNs);

        int                                                             m_iTimerFD      = -1;
        bool                                                            m_bRunning      = false;
        bool                                                            m_bInputEmitted = false;

        friend class CAndroidOutput;
    };
}
