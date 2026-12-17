package dev.hyprandroid.bridge

import android.app.Activity
import android.content.Intent
import android.os.Build
import android.os.Bundle
import android.os.RemoteException
import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.View
import android.view.WindowInsets
import android.view.WindowInsetsController
import android.view.WindowManager

class HyprBridgeActivity : Activity(), SurfaceHolder.Callback {

    companion object {
        const val EXTRA_BRIDGE_BUNDLE = "hypr_bridge_bundle"
        const val EXTRA_BRIDGE_BINDER = "hypr_bridge_binder"

        // Linux input-event-codes.h mouse buttons
        private const val BTN_LEFT = 0x110
        private const val BTN_RIGHT = 0x111
        private const val BTN_MIDDLE = 0x112
        private const val BTN_SIDE = 0x113
        private const val BTN_EXTRA = 0x114

        // Touch actions matching hypr_android_bridge.h
        private const val TOUCH_DOWN = 0
        private const val TOUCH_UP = 1
        private const val TOUCH_MOVE = 2
        private const val TOUCH_CANCEL = 3
    }

    private lateinit var surfaceView: SurfaceView
    private var bridge: IHyprSurfaceBridge? = null
    private var lastMouseButtons: Int = 0
    private var surfaceReady = false
    private var surfaceWidth = 0
    private var surfaceHeight = 0

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)

        surfaceView = SurfaceView(this).apply {
            isFocusable = true
            isFocusableInTouchMode = true
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                defaultFocusHighlightEnabled = false
            }
            holder.addCallback(this@HyprBridgeActivity)
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            window.decorView.defaultFocusHighlightEnabled = false
        }
        setContentView(surfaceView)
        enterImmersiveMode()
        attachBridgeFromIntent(intent)
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        setIntent(intent)
        attachBridgeFromIntent(intent)
    }

    private fun attachBridgeFromIntent(intent: Intent?) {
        val bundle = intent?.getBundleExtra(EXTRA_BRIDGE_BUNDLE) ?: return
        val binder = bundle.getBinder(EXTRA_BRIDGE_BINDER) ?: return
        bridge = IHyprSurfaceBridge.Stub.asInterface(binder)
        if (surfaceReady && surfaceWidth > 0 && surfaceHeight > 0) {
            try {
                bridge?.onSurfaceCreated(surfaceView.holder.surface, surfaceWidth, surfaceHeight)
            } catch (_: RemoteException) {
            }
        }
    }

    private fun enterImmersiveMode() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            window.setDecorFitsSystemWindows(false)
            window.insetsController?.let { controller ->
                controller.hide(WindowInsets.Type.statusBars() or WindowInsets.Type.navigationBars())
                controller.systemBarsBehavior =
                    WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            }
        } else {
            @Suppress("DEPRECATION")
            window.decorView.systemUiVisibility = (
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                    or View.SYSTEM_UI_FLAG_FULLSCREEN
                    or View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                    or View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    or View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                )
        }
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) {
            enterImmersiveMode()
        }
        try {
            bridge?.onFocusChanged(hasFocus)
        } catch (_: RemoteException) {
        }
    }

    override fun surfaceCreated(holder: SurfaceHolder) {
        surfaceReady = true
        val frame = holder.surfaceFrame
        surfaceWidth = frame.width()
        surfaceHeight = frame.height()
        if (surfaceWidth > 0 && surfaceHeight > 0) {
            try {
                bridge?.onSurfaceCreated(holder.surface, surfaceWidth, surfaceHeight)
            } catch (_: RemoteException) {
            }
        }
    }

    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
        surfaceReady = true
        surfaceWidth = width
        surfaceHeight = height
        try {
            bridge?.onSurfaceChanged(holder.surface, width, height)
        } catch (_: RemoteException) {
        }
    }

    override fun surfaceDestroyed(holder: SurfaceHolder) {
        surfaceReady = false
        try {
            bridge?.onSurfaceDestroyed()
        } catch (_: RemoteException) {
        }
    }

    override fun onGenericMotionEvent(event: MotionEvent): Boolean {
        val b = bridge ?: return super.onGenericMotionEvent(event)
        val isPointer = (event.source and InputDevice.SOURCE_CLASS_POINTER) != 0
        if (!isPointer) return super.onGenericMotionEvent(event)

        val timeMs = event.eventTime
        try {
            when (event.actionMasked) {
                MotionEvent.ACTION_HOVER_MOVE, MotionEvent.ACTION_MOVE -> {
                    b.onPointerMotion(event.x, event.y, timeMs)
                    return true
                }
                MotionEvent.ACTION_SCROLL -> {
                    val vScroll = event.getAxisValue(MotionEvent.AXIS_VSCROLL)
                    val hScroll = event.getAxisValue(MotionEvent.AXIS_HSCROLL)
                    b.onPointerScroll(hScroll, vScroll, timeMs)
                    return true
                }
                MotionEvent.ACTION_BUTTON_PRESS, MotionEvent.ACTION_BUTTON_RELEASE -> {
                    syncMouseButtons(b, event.buttonState, timeMs)
                    return true
                }
            }
        } catch (_: RemoteException) {
        }
        return super.onGenericMotionEvent(event)
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val b = bridge ?: return super.onTouchEvent(event)
        val timeMs = event.eventTime
        val isMouse = event.getToolType(0) == MotionEvent.TOOL_TYPE_MOUSE

        try {
            if (isMouse) {
                b.onPointerMotion(event.x, event.y, timeMs)
                syncMouseButtons(b, event.buttonState, timeMs)
                return true
            }

            when (event.actionMasked) {
                MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> {
                    val idx = event.actionIndex
                    b.onTouchEvent(TOUCH_DOWN, event.getPointerId(idx), event.getX(idx), event.getY(idx), timeMs)
                }
                MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP -> {
                    val idx = event.actionIndex
                    b.onTouchEvent(TOUCH_UP, event.getPointerId(idx), event.getX(idx), event.getY(idx), timeMs)
                }
                MotionEvent.ACTION_MOVE -> {
                    for (i in 0 until event.pointerCount) {
                        b.onTouchEvent(TOUCH_MOVE, event.getPointerId(i), event.getX(i), event.getY(i), timeMs)
                    }
                }
                MotionEvent.ACTION_CANCEL -> {
                    b.onTouchEvent(TOUCH_CANCEL, -1, 0f, 0f, timeMs)
                }
            }
            return true
        } catch (_: RemoteException) {
        }
        return super.onTouchEvent(event)
    }

    private fun syncMouseButtons(b: IHyprSurfaceBridge, newState: Int, timeMs: Long) {
        val changed = newState xor lastMouseButtons
        if (changed == 0) return

        val mapping = arrayOf(
            MotionEvent.BUTTON_PRIMARY to BTN_LEFT,
            MotionEvent.BUTTON_SECONDARY to BTN_RIGHT,
            MotionEvent.BUTTON_TERTIARY to BTN_MIDDLE,
            MotionEvent.BUTTON_BACK to BTN_SIDE,
            MotionEvent.BUTTON_FORWARD to BTN_EXTRA
        )
        for ((androidBtn, linuxBtn) in mapping) {
            if ((changed and androidBtn) != 0) {
                b.onPointerButton(linuxBtn, (newState and androidBtn) != 0, timeMs)
            }
        }
        lastMouseButtons = newState
    }

    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        val b = bridge ?: return super.dispatchKeyEvent(event)
        if (event.action == KeyEvent.ACTION_DOWN || event.action == KeyEvent.ACTION_UP) {
            if (event.repeatCount > 0) {
                // Wayland/Hyprland handles key repeat natively
                return true
            }
            try {
                b.onKeyEvent(
                    event.keyCode,
                    event.scanCode,
                    event.action == KeyEvent.ACTION_DOWN,
                    event.eventTime
                )
                return true
            } catch (_: RemoteException) {
            }
        }
        return super.dispatchKeyEvent(event)
    }
}
