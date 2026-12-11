package com.chavin.lector

import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Rect
import android.graphics.Typeface

/**
 * Genera el atlas de glifos (solo para rasterizar la tipografia una vez al iniciar).
 * El campo de distancia con signo (SDF) se calcula en C++ y el texto se dibuja siempre en la GPU.
 */
object FontAtlas {
    @Volatile var ready = false

    fun build() {
        val set = sortedSetOf<Int>()
        for (c in 32..126) set.add(c)
        for (c in 160..383) set.add(c)
        for (c in 0x391..0x3C9) if (c != 0x3A2) set.add(c)
        for (c in 0x410..0x44F) set.add(c)
        for (c in intArrayOf(0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2026, 0x2032, 0x2033,
            0x20AC, 0x2122, 0x2205, 0x2220, 0x2248, 0x2264, 0x2265)) set.add(c)
        val cps = set.toIntArray()
        val n = cps.size
        val cell = 64; val pad = 10; val baseline = 46; val fontPx = 40f
        val cols = 24
        val rows = (n + cols - 1) / cols
        val w = cols * cell; val h = rows * cell

        val bmp = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
        val canvas = Canvas(bmp)
        val paint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            typeface = Typeface.SANS_SERIF; textSize = fontPx; color = Color.WHITE
        }
        val adv = FloatArray(n)
        for (i in 0 until n) {
            val x = (i % cols) * cell; val y = (i / cols) * cell
            val s = String(Character.toChars(cps[i]))
            canvas.save()
            canvas.clipRect(x, y, x + cell, y + cell)
            canvas.drawText(s, (x + pad).toFloat(), (y + baseline).toFloat(), paint)
            canvas.restore()
            adv[i] = paint.measureText(s) / fontPx
        }
        val bounds = Rect()
        paint.getTextBounds("H", 0, 1, bounds)
        val capH = (-bounds.top).toFloat() / fontPx

        val px = IntArray(w * h)
        bmp.getPixels(px, 0, w, 0, 0, w, h)
        bmp.recycle()
        val alpha = ByteArray(w * h)
        for (i in px.indices) alpha[i] = (px[i] ushr 24).toByte()
        NativeLib.nativeSetFont(alpha, w, h, cell, pad, baseline, fontPx, capH, cols, cps, adv)
        ready = true
    }
}
