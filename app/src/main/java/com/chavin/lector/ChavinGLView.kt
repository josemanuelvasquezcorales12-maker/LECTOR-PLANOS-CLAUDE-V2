package com.chavin.lector

import android.content.Context
import android.opengl.GLSurfaceView
import android.view.GestureDetector
import android.view.MotionEvent
import android.view.ScaleGestureDetector
import android.view.VelocityTracker
import javax.microedition.khronos.egl.EGL10
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.egl.EGLDisplay
import javax.microedition.khronos.opengles.GL10

/** Visor OpenGL ES 3.0 a pantalla completa. El paneo/zoom solo modifica la camara (uniforms del shader). */
class ChavinGLView(ctx: Context) : GLSurfaceView(ctx) {

    interface Listener {
        fun onDimResult(state: Int)      // 1 = primer punto fijado, 2 = cota creada
        fun onNeedReload()
    }

    var listener: Listener? = null
    @Volatile var surfaceReady = false
    var dimTool = false
    private val aimOffsetPx = 68f * resources.displayMetrics.density

    private var lastNs = 0L
    @Volatile private var flinging = false

    /** Ejecuta en el hilo GL y redibuja. */
    fun gl(block: () -> Unit) {
        queueEvent { block() }
        requestRender()
    }

    private class MsaaChooser : EGLConfigChooser {
        override fun chooseConfig(egl: EGL10, display: EGLDisplay): EGLConfig {
            fun attempt(samples: Int, renderable: Int): EGLConfig? {
                val a = ArrayList<Int>()
                a += listOf(EGL10.EGL_RED_SIZE, 8, EGL10.EGL_GREEN_SIZE, 8, EGL10.EGL_BLUE_SIZE, 8, EGL10.EGL_ALPHA_SIZE, 8,
                    EGL10.EGL_DEPTH_SIZE, 0, EGL10.EGL_RENDERABLE_TYPE, renderable)
                if (samples > 0) a += listOf(EGL10.EGL_SAMPLE_BUFFERS, 1, EGL10.EGL_SAMPLES, samples)
                a += EGL10.EGL_NONE
                val n = IntArray(1)
                val cfg = arrayOfNulls<EGLConfig>(1)
                if (!egl.eglChooseConfig(display, a.toIntArray(), cfg, 1, n) || n[0] <= 0) return null
                return cfg[0]
            }
            val ES3 = 0x40; val ES2 = 4
            return attempt(4, ES3) ?: attempt(4, ES2) ?: attempt(0, ES3) ?: attempt(0, ES2)
                ?: throw IllegalStateException("Sin configuracion EGL compatible")
        }
    }

    private inner class Renderer : GLSurfaceView.Renderer {
        override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
            NativeLib.nativeSurfaceCreated()
            surfaceReady = true
            if (NativeLib.nativeNeedsReload()) post { listener?.onNeedReload() }
        }
        override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {
            NativeLib.nativeSurfaceChanged(width, height)
        }
        override fun onDrawFrame(gl: GL10?) {
            val now = System.nanoTime()
            if (flinging) {
                val dt = if (lastNs == 0L) 0.016 else ((now - lastNs) / 1e9).coerceIn(0.001, 0.05)
                flinging = NativeLib.nativeStep(dt)
            }
            lastNs = now
            NativeLib.nativeDraw()
            if (flinging) requestRender()
        }
    }

    // ------------------------------------------------------------------ gestos
    private val scaleDetector = ScaleGestureDetector(ctx, object : ScaleGestureDetector.SimpleOnScaleGestureListener() {
        override fun onScale(d: ScaleGestureDetector): Boolean {
            val f = d.scaleFactor; val fx = d.focusX; val fy = d.focusY
            gl { NativeLib.nativeZoom(f, fx, fy) }
            return true
        }
    })
    private val tapDetector = GestureDetector(ctx, object : GestureDetector.SimpleOnGestureListener() {
        override fun onDoubleTap(e: MotionEvent): Boolean {
            if (!dimTool) gl { NativeLib.nativeFit() }
            return true
        }
    })
    private var vt: VelocityTracker? = null
    private var lastFx = 0f; private var lastFy = 0f
    private var multi = false

    init {
        setEGLContextClientVersion(3)
        setEGLConfigChooser(MsaaChooser())
        preserveEGLContextOnPause = true
        setRenderer(Renderer())
        renderMode = RENDERMODE_WHEN_DIRTY
    }

    private fun focal(e: MotionEvent, skip: Int = -1): Pair<Float, Float> {
        var sx = 0f; var sy = 0f; var n = 0
        for (i in 0 until e.pointerCount) { if (i == skip) continue; sx += e.getX(i); sy += e.getY(i); n++ }
        return if (n == 0) Pair(lastFx, lastFy) else Pair(sx / n, sy / n)
    }

    override fun onTouchEvent(e: MotionEvent): Boolean {
        tapDetector.onTouchEvent(e)
        scaleDetector.onTouchEvent(e)
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                flinging = false
                gl { NativeLib.nativeFling(0f, 0f) }
                vt?.recycle(); vt = VelocityTracker.obtain(); vt?.addMovement(e)
                val f = focal(e); lastFx = f.first; lastFy = f.second
                multi = false
                if (dimTool) aim(e.x, e.y)
            }
            MotionEvent.ACTION_POINTER_DOWN -> {
                multi = true
                val f = focal(e); lastFx = f.first; lastFy = f.second
                if (dimTool) gl { NativeLib.nativeCrosshair(0f, 0f, false) }
            }
            MotionEvent.ACTION_POINTER_UP -> {
                val f = focal(e, e.actionIndex); lastFx = f.first; lastFy = f.second
            }
            MotionEvent.ACTION_MOVE -> {
                vt?.addMovement(e)
                if (dimTool && e.pointerCount == 1 && !multi) {
                    aim(e.x, e.y)
                } else {
                    val f = focal(e)
                    val dx = f.first - lastFx; val dy = f.second - lastFy
                    lastFx = f.first; lastFy = f.second
                    if (dx != 0f || dy != 0f) gl { NativeLib.nativePan(dx, dy) }
                }
            }
            MotionEvent.ACTION_UP -> {
                if (dimTool && !multi) {
                    gl {
                        val r = NativeLib.nativeDimCommit()
                        post { listener?.onDimResult(r) }
                    }
                } else if (!multi) {
                    vt?.computeCurrentVelocity(1000)
                    val vx = vt?.xVelocity ?: 0f; val vy = vt?.yVelocity ?: 0f
                    if (Math.hypot(vx.toDouble(), vy.toDouble()) > 250) {
                        lastNs = 0L
                        gl { NativeLib.nativeFling(vx, vy); flinging = true }
                    }
                }
                vt?.recycle(); vt = null
                multi = false
            }
            MotionEvent.ACTION_CANCEL -> { vt?.recycle(); vt = null; multi = false }
        }
        return true
    }

    private fun aim(x: Float, y: Float) {
        val ay = y - aimOffsetPx        // la mira queda por encima del dedo para no tapar el vertice
        gl { NativeLib.nativeCrosshair(x, ay, true) }
    }
}
