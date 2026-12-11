package com.chavin.lector

/** Puente JNI hacia el motor C++ (OpenGL ES 3.0). */
object NativeLib {
    init { System.loadLibrary("chavin") }

    external fun nativeSetFont(alpha: ByteArray, w: Int, h: Int, cell: Int, pad: Int, baseline: Int,
                               fontPx: Float, capH: Float, cols: Int, cps: IntArray, adv: FloatArray)
    external fun nativeLoad(path: String): String?          // null = OK
    external fun nativeProgress(): Int
    external fun nativeStage(): String
    external fun nativeCancel()

    external fun nativeSurfaceCreated()
    external fun nativeSurfaceChanged(w: Int, h: Int)
    external fun nativeDraw()
    external fun nativeUploadPending(): Boolean
    external fun nativeNeedsReload(): Boolean
    external fun nativeStats(): String
    external fun nativeLayerCount(): Int
    external fun nativeLayerName(i: Int): String
    external fun nativeLayerVisible(i: Int): Boolean
    external fun nativeSetLayerVisible(i: Int, v: Boolean)

    external fun nativePan(dx: Float, dy: Float)
    external fun nativeZoom(f: Float, fx: Float, fy: Float)
    external fun nativeFit()
    external fun nativeFling(vx: Float, vy: Float)
    external fun nativeStep(dt: Double): Boolean
    external fun nativeSetDpi(dpi: Float)

    external fun nativeSetBackground(r: Float, g: Float, b: Float)
    external fun nativeSetTextColor(mode: Int, r: Float, g: Float, b: Float)
    external fun nativeSetLineMode(mode: Int, mult: Float)
    external fun nativeSetCtb(v: FloatArray)

    external fun nativeDimTool(on: Boolean)
    external fun nativeDimMode(m: Int)
    external fun nativeDimFormat(unit: String, factor: Double, dec: Int, r: Float, g: Float, b: Float)
    external fun nativeCrosshair(x: Float, y: Float, active: Boolean)
    external fun nativeDimCommit(): Int
    external fun nativeDimUndo()
    external fun nativeDimClear()
    external fun nativeDimCount(): Int
}
