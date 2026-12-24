package org.windroid.arm.graphics

import android.content.Context
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.SurfaceHolder
import android.view.SurfaceView
import org.windroid.arm.nativecore.NativeBridge
import java.util.concurrent.Executors
import java.util.concurrent.ScheduledFuture
import java.util.concurrent.TimeUnit

/**
 * Manages a SurfaceView bound to the C++20 M0 Vulkan renderer and forwards pointer/touch/key events
 * into the native InputEventQueue. Renders only when attached and visible.
 */
class VulkanSurfaceHost(
    context: Context,
    private val onStatusChange: (String) -> Unit
) : SurfaceView(context), SurfaceHolder.Callback {

    private val renderExecutor = Executors.newSingleThreadScheduledExecutor()
    @Volatile
    private var renderTask: ScheduledFuture<*>? = null
    @Volatile
    private var surfaceReady = false

    init {
        holder.addCallback(this)
        isFocusable = true
        isFocusableInTouchMode = true
    }

    override fun surfaceCreated(holder: SurfaceHolder) {
        if (!NativeBridge.isLoaded) {
            onStatusChange("Native library unavailable: ${NativeBridge.loadError}")
            return
        }
        val surface = holder.surface
        val w = width.coerceAtLeast(1)
        val h = height.coerceAtLeast(1)
        renderExecutor.execute {
            val initRes = NativeBridge.nativeInitGraphics(false)
            if (initRes != "OK") {
                onStatusChange("Vulkan init failed: $initRes")
                return@execute
            }
            val attRes = NativeBridge.nativeAttachSurface(surface, w, h)
            if (attRes != "OK") {
                onStatusChange("Surface attach failed: $attRes")
                return@execute
            }
            surfaceReady = true
            onStatusChange("M0 Vulkan surface active (${w}x${h}) — diagnostic host output only.")
            startRenderLoop()
        }
    }

    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
        if (!NativeBridge.isLoaded || !surfaceReady) return
        renderExecutor.execute {
            NativeBridge.nativeResizeSurface(width.coerceAtLeast(1), height.coerceAtLeast(1))
        }
    }

    override fun surfaceDestroyed(holder: SurfaceHolder) {
        stopRenderLoop()
        surfaceReady = false
        if (NativeBridge.isLoaded) {
            renderExecutor.execute {
                NativeBridge.nativeDetachSurface()
            }
        }
        onStatusChange("Vulkan surface detached cleanly.")
    }

    private fun startRenderLoop() {
        stopRenderLoop()
        renderTask = renderExecutor.scheduleAtFixedRate({
            if (surfaceReady && NativeBridge.isLoaded) {
                val res = NativeBridge.nativeRenderFrame()
                if (res != "OK") {
                    stopRenderLoop()
                    onStatusChange("Render paused after error: $res")
                }
            }
        }, 0L, 33L, TimeUnit.MILLISECONDS) // ~30 Hz diagnostic pacing to save battery/thermals.
    }

    private fun stopRenderLoop() {
        renderTask?.cancel(false)
        renderTask = null
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        if (NativeBridge.isLoaded && width > 0 && height > 0) {
            val nx = (event.x / width.toFloat()).coerceIn(0f, 1f)
            val ny = (event.y / height.toFloat()).coerceIn(0f, 1f)
            val type = when (event.actionMasked) {
                MotionEvent.ACTION_DOWN -> 6 // TOUCH_DOWN
                MotionEvent.ACTION_MOVE -> 7 // TOUCH_MOVE
                MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> 8 // TOUCH_UP
                else -> return super.onTouchEvent(event)
            }
            NativeBridge.nativePushInput(type, event.getPointerId(event.actionIndex), nx, ny, 0, System.currentTimeMillis())
        }
        return true
    }

    override fun onKeyDown(keyCode: Int, event: KeyEvent): Boolean {
        if (NativeBridge.isLoaded) {
            NativeBridge.nativePushInput(0, keyCode, 0f, 0f, event.metaState, System.currentTimeMillis())
        }
        return super.onKeyDown(keyCode, event)
    }

    override fun onKeyUp(keyCode: Int, event: KeyEvent): Boolean {
        if (NativeBridge.isLoaded) {
            NativeBridge.nativePushInput(1, keyCode, 0f, 0f, event.metaState, System.currentTimeMillis())
        }
        return super.onKeyUp(keyCode, event)
    }

    fun release() {
        stopRenderLoop()
        surfaceReady = false
        renderExecutor.execute {
            if (NativeBridge.isLoaded) {
                NativeBridge.nativeShutdownGraphics()
            }
        }
        renderExecutor.shutdown()
    }
}
