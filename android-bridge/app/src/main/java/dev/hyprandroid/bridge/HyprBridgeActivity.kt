package dev.hyprandroid.bridge

import android.app.Activity
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.ParcelFileDescriptor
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
import android.view.inputmethod.BaseInputConnection
import android.view.inputmethod.EditorInfo
import android.view.inputmethod.InputConnection
import android.view.inputmethod.InputMethodManager
import kotlin.math.cos
import kotlin.math.sin

class HyprBridgeActivity : Activity(), SurfaceHolder.Callback {

    companion object {
        const val EXTRA_BRIDGE_BUNDLE = "hypr_bridge_bundle"
        const val EXTRA_BRIDGE_BINDER = "hypr_bridge_binder"
        const val EXTRA_TARGET_HZ = "hypr_target_hz"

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

        // Stylus actions matching hypr_android_bridge.h
        private const val STYLUS_DOWN = 0
        private const val STYLUS_UP = 1
        private const val STYLUS_MOVE = 2
        private const val STYLUS_HOVER = 3
        private const val STYLUS_CANCEL = 4

        private const val STYLUS_TOOL_PEN = 1
        private const val STYLUS_TOOL_ERASER = 2
    }

    private inner class HyprSurfaceView(context: Context) : SurfaceView(context) {
        override fun onCheckIsTextEditor(): Boolean = true

        override fun onCreateInputConnection(outAttrs: EditorInfo): InputConnection {
            outAttrs.inputType = EditorInfo.TYPE_CLASS_TEXT or EditorInfo.TYPE_TEXT_FLAG_NO_SUGGESTIONS
            outAttrs.imeOptions = EditorInfo.IME_FLAG_NO_EXTRACT_UI or EditorInfo.IME_FLAG_NO_FULLSCREEN
            return object : BaseInputConnection(this, false) {
                override fun commitText(text: CharSequence?, newCursorPosition: Int): Boolean {
                    val s = text?.toString()
                    if (!s.isNullOrEmpty()) {
                        try {
                            bridge?.onCommitText(s)
                        } catch (_: RemoteException) {
                        }
                    }
                    return true
                }

                override fun deleteSurroundingText(beforeLength: Int, afterLength: Int): Boolean {
                    try {
                        bridge?.onDeleteSurrounding(beforeLength, afterLength)
                    } catch (_: RemoteException) {
                    }
                    return true
                }
            }
        }
    }

    private lateinit var surfaceView: SurfaceView
    private lateinit var inputMethodManager: InputMethodManager
    private var bridge: IHyprSurfaceBridge? = null
    private var lastMouseButtons: Int = 0
    private var surfaceReady = false
    private var surfaceWidth = 0
    private var surfaceHeight = 0
    private var targetHz: Float = 90f
    private val mainHandler = Handler(Looper.getMainLooper())
    private lateinit var clipboardManager: ClipboardManager
    private var lastSyncedClip: String? = null
    private var hasWindowFocus = false

    private val clipChangedListener = ClipboardManager.OnPrimaryClipChangedListener {
        if (hasWindowFocus) {
            pushAndroidClipboardIfChanged()
        }
    }

    private val callbackStub = object : IHyprBridgeCallback.Stub() {
        override fun setClipboardText(text: String?) {
            if (text == null) return
            mainHandler.post {
                if (text == lastSyncedClip) return@post
                lastSyncedClip = text
                try {
                    clipboardManager.setPrimaryClip(ClipData.newPlainText("Hyprland", text))
                } catch (_: SecurityException) {
                }
            }
        }

        override fun setClipboardData(mimeType: String?, pfd: ParcelFileDescriptor?) {
            // Close the descriptor cleanly until rich Android cache URI provider is wired.
            try {
                pfd?.close()
            } catch (_: Exception) {
            }
        }

        override fun finishActivity() {
            mainHandler.post {
                finishAndRemoveTask()
            }
        }

        override fun openUrl(url: String?) {
            if (url.isNullOrBlank()) return
            mainHandler.post {
                try {
                    val viewIntent = Intent(Intent.ACTION_VIEW, Uri.parse(url)).apply {
                        addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                    }
                    startActivity(viewIntent)
                } catch (_: Exception) {
                }
            }
        }

        override fun setTargetRefreshRate(hz: Float) {
            mainHandler.post {
                applyRefreshRate(hz)
            }
        }

        override fun setKeepScreenOn(keepOn: Boolean) {
            mainHandler.post {
                if (keepOn) {
                    window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
                } else {
                    window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
                }
            }
        }

        override fun setPointerCapture(captured: Boolean) {
            if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O) return
            mainHandler.post {
                if (captured) {
                    surfaceView.requestPointerCapture()
                } else {
                    surfaceView.releasePointerCapture()
                }
            }
        }

        override fun setSoftKeyboardVisible(visible: Boolean) {
            mainHandler.post {
                if (visible) {
                    surfaceView.requestFocus()
                    inputMethodManager.showSoftInput(surfaceView, InputMethodManager.SHOW_IMPLICIT)
                } else {
                    inputMethodManager.hideSoftInputFromWindow(surfaceView.windowToken, 0)
                }
            }
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        clipboardManager = getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
        inputMethodManager = getSystemService(Context.INPUT_METHOD_SERVICE) as InputMethodManager
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)

        surfaceView = HyprSurfaceView(this).apply {
            isFocusable = true
            isFocusableInTouchMode = true
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                defaultFocusHighlightEnabled = false
                setOnCapturedPointerListener { _, event ->
                    handleCapturedPointerEvent(event)
                }
            }
            holder.addCallback(this@HyprBridgeActivity)
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            window.decorView.defaultFocusHighlightEnabled = false
        }
        setContentView(surfaceView)
        enterImmersiveMode()
        attachBridgeFromIntent(intent)
        applyRefreshRate(intent?.getFloatExtra(EXTRA_TARGET_HZ, 90f) ?: 90f)
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        setIntent(intent)
        attachBridgeFromIntent(intent)
        applyRefreshRate(intent.getFloatExtra(EXTRA_TARGET_HZ, targetHz))
    }

    private fun applyRefreshRate(hz: Float) {
        targetHz = if (hz in 30f..240f) hz else 90f
        val disp = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) display else @Suppress("DEPRECATION") windowManager.defaultDisplay
        val attrs = window.attributes
        attrs.preferredRefreshRate = targetHz
        if (disp != null && Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
            val bestMode = disp.supportedModes.minByOrNull { kotlin.math.abs(it.refreshRate - targetHz) }
            if (bestMode != null) {
                attrs.preferredDisplayModeId = bestMode.modeId
            }
        }
        window.attributes = attrs
        applySurfaceFrameRate()
    }

    private fun applySurfaceFrameRate() {
        if (!surfaceReady) return
        val surf = surfaceView.holder.surface ?: return
        if (!surf.isValid) return
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            surf.setFrameRate(
                targetHz,
                android.view.Surface.FRAME_RATE_COMPATIBILITY_FIXED_SOURCE,
                android.view.Surface.CHANGE_FRAME_RATE_ALWAYS
            )
        } else if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            surf.setFrameRate(
                targetHz,
                android.view.Surface.FRAME_RATE_COMPATIBILITY_FIXED_SOURCE
            )
        }
    }

    override fun onResume() {
        super.onResume()
        clipboardManager.addPrimaryClipChangedListener(clipChangedListener)
    }

    override fun onPause() {
        clipboardManager.removePrimaryClipChangedListener(clipChangedListener)
        super.onPause()
    }

    private fun pushAndroidClipboardIfChanged() {
        val b = bridge ?: return
        val clip = try {
            clipboardManager.primaryClip ?: return
        } catch (_: SecurityException) {
            return
        }
        if (clip.itemCount <= 0) return
        val item = clip.getItemAt(0)

        // Rich image clipboard via ParcelFileDescriptor pipe (bypasses 1 MB Binder cap)
        val uri = item.uri
        if (uri != null) {
            val mime = contentResolver.getType(uri)
            if (mime != null && mime.startsWith("image/")) {
                Thread {
                    try {
                        val pipe = ParcelFileDescriptor.createPipe()
                        val readFd = pipe[0]
                        val writeFd = pipe[1]
                        b.onClipboardData(mime, readFd)
                        try {
                            readFd.close()
                        } catch (_: Exception) {
                        }
                        contentResolver.openInputStream(uri)?.use { input ->
                            ParcelFileDescriptor.AutoCloseOutputStream(writeFd).use { output ->
                                input.copyTo(output)
                            }
                        } ?: writeFd.close()
                    } catch (_: Exception) {
                    }
                }.start()
                return
            }
        }

        val text = item.coerceToText(this)?.toString() ?: return
        if (text.isEmpty() || text == lastSyncedClip) return
        lastSyncedClip = text
        try {
            b.onClipboardChanged(text)
        } catch (_: RemoteException) {
        }
    }

    private fun handleCapturedPointerEvent(event: MotionEvent): Boolean {
        val b = bridge ?: return false
        val timeMs = event.eventTime
        return try {
            when (event.actionMasked) {
                MotionEvent.ACTION_MOVE -> {
                    b.onPointerMotionRelative(event.x, event.y, timeMs)
                    true
                }
                MotionEvent.ACTION_SCROLL -> {
                    val vScroll = event.getAxisValue(MotionEvent.AXIS_VSCROLL)
                    val hScroll = event.getAxisValue(MotionEvent.AXIS_HSCROLL)
                    b.onPointerScroll(hScroll, vScroll, timeMs)
                    true
                }
                MotionEvent.ACTION_BUTTON_PRESS, MotionEvent.ACTION_BUTTON_RELEASE -> {
                    syncMouseButtons(b, event.buttonState, timeMs)
                    true
                }
                else -> false
            }
        } catch (_: RemoteException) {
            false
        }
    }

    private fun forwardStylusEvent(b: IHyprSurfaceBridge, event: MotionEvent, action: Int, idx: Int) {
        val tool = if (event.getToolType(idx) == MotionEvent.TOOL_TYPE_ERASER) STYLUS_TOOL_ERASER else STYLUS_TOOL_PEN
        val tiltRad = event.getAxisValue(MotionEvent.AXIS_TILT, idx).toDouble()
        val orientRad = event.getAxisValue(MotionEvent.AXIS_ORIENTATION, idx).toDouble()
        val tiltX = Math.toDegrees(tiltRad * sin(orientRad)).toFloat()
        val tiltY = Math.toDegrees(tiltRad * cos(orientRad)).toFloat()
        b.onStylusEvent(
            action,
            tool,
            event.getX(idx),
            event.getY(idx),
            event.getPressure(idx),
            tiltX,
            tiltY,
            event.buttonState,
            event.eventTime
        )
    }

    private fun attachBridgeFromIntent(intent: Intent?) {
        val bundle = intent?.getBundleExtra(EXTRA_BRIDGE_BUNDLE) ?: return
        val binder = bundle.getBinder(EXTRA_BRIDGE_BINDER) ?: return
        bridge = IHyprSurfaceBridge.Stub.asInterface(binder)
        try {
            bridge?.registerCallback(callbackStub)
        } catch (_: RemoteException) {
        }
        if (surfaceReady && surfaceWidth > 0 && surfaceHeight > 0) {
            try {
                bridge?.onSurfaceCreated(surfaceView.holder.surface, surfaceWidth, surfaceHeight)
            } catch (_: RemoteException) {
            }
        }
        if (hasWindowFocus) {
            pushAndroidClipboardIfChanged()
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
        hasWindowFocus = hasFocus
        if (hasFocus) {
            enterImmersiveMode()
            pushAndroidClipboardIfChanged()
        }
        try {
            bridge?.onFocusChanged(hasFocus)
        } catch (_: RemoteException) {
        }
    }

    override fun surfaceCreated(holder: SurfaceHolder) {
        surfaceReady = true
        applySurfaceFrameRate()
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
        applySurfaceFrameRate()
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
        val timeMs = event.eventTime
        if (event.pointerCount > 0) {
            val tt = event.getToolType(0)
            if (tt == MotionEvent.TOOL_TYPE_STYLUS || tt == MotionEvent.TOOL_TYPE_ERASER) {
                try {
                    if (event.actionMasked == MotionEvent.ACTION_HOVER_MOVE ||
                        event.actionMasked == MotionEvent.ACTION_HOVER_ENTER
                    ) {
                        forwardStylusEvent(b, event, STYLUS_HOVER, 0)
                        return true
                    }
                } catch (_: RemoteException) {
                }
            }
        }
        val isPointer = (event.source and InputDevice.SOURCE_CLASS_POINTER) != 0
        if (!isPointer) return super.onGenericMotionEvent(event)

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
        val toolType = event.getToolType(0)
        val isMouse = toolType == MotionEvent.TOOL_TYPE_MOUSE
        val isStylus = toolType == MotionEvent.TOOL_TYPE_STYLUS || toolType == MotionEvent.TOOL_TYPE_ERASER

        try {
            if (isMouse) {
                b.onPointerMotion(event.x, event.y, timeMs)
                syncMouseButtons(b, event.buttonState, timeMs)
                return true
            }
            if (isStylus) {
                val action = when (event.actionMasked) {
                    MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> STYLUS_DOWN
                    MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP -> STYLUS_UP
                    MotionEvent.ACTION_MOVE -> STYLUS_MOVE
                    MotionEvent.ACTION_CANCEL -> STYLUS_CANCEL
                    else -> return true
                }
                forwardStylusEvent(b, event, action, event.actionIndex)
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
