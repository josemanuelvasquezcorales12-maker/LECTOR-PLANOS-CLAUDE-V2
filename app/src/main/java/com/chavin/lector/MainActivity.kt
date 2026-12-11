package com.chavin.lector

import android.app.Activity
import android.app.AlertDialog
import android.content.Context
import android.content.Intent
import android.content.SharedPreferences
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.provider.OpenableColumns
import android.text.InputType
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.view.WindowInsets
import android.view.WindowInsetsController
import android.widget.ArrayAdapter
import android.widget.Button
import android.widget.CheckBox
import android.widget.EditText
import android.widget.FrameLayout
import android.widget.HorizontalScrollView
import android.widget.LinearLayout
import android.widget.ProgressBar
import android.widget.ScrollView
import android.widget.SeekBar
import android.widget.Spinner
import android.widget.TextView
import android.widget.Toast
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.delay
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File
import java.text.DateFormat
import java.util.Date
import java.util.Locale

class MainActivity : Activity(), ChavinGLView.Listener {

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main)
    private lateinit var glView: ChavinGLView
    private lateinit var prefs: SharedPreferences
    private lateinit var recents: RecentStore

    // vistas
    private lateinit var root: FrameLayout
    private lateinit var topBar: LinearLayout
    private lateinit var bottomBar: HorizontalScrollView
    private lateinit var dimBar: LinearLayout
    private lateinit var infoText: TextView
    private lateinit var dimHint: TextView
    private lateinit var btnRecents: TextView
    private lateinit var btnLwt: TextView
    private lateinit var progressBox: LinearLayout
    private lateinit var progressBar: ProgressBar
    private lateinit var progressText: TextView
    private lateinit var restoreBtn: TextView
    private lateinit var splash: View
    private val dimModeButtons = ArrayList<TextView>()

    // estado
    private var fullscreen = false
    private var loading = false
    private var currentName = ""
    private var currentPath: String? = null
    private var layerNames: List<String> = emptyList()
    private var layerVis: BooleanArray = BooleanArray(0)
    private var loadJob: Job? = null

    // ajustes persistentes
    private var bgColor = 0xFF000000.toInt()
    private var textMode = 0                       // 0 original, 1 personalizado
    private var textColor = 0xFFFFFFFF.toInt()
    private var lwtOn = false
    private var lwtMult = 1.0f
    private var lwtSrc = 0                         // 0 nativo del plano, 1 CTB
    private val ctb = FloatArray(10) { 0.25f }     // [1..9] = ACI 1..9, [0] = resto (ACI 10..255)
    private var dimMode = 0
    private var dimUnit = 0
    private var dimScale = 0
    private var dimDec = 2
    private var dimColor = 0xFFFFD83A.toInt()

    private val unitNames = arrayOf("m", "cm", "mm", "sin unidad")
    private val unitLabels = arrayOf("m", "cm", "mm", "")
    private val scaleNames = arrayOf("1:1", "÷1000", "÷100", "×100")
    private val scaleFactors = doubleArrayOf(1.0, 0.001, 0.01, 100.0)

    private val gold = 0xFFF2B134.toInt()
    private val panel = 0xE6141414.toInt()

    private fun dp(v: Float) = (v * resources.displayMetrics.density + 0.5f).toInt()
    private fun dp(v: Int) = dp(v.toFloat())

    // ------------------------------------------------------------------ ciclo de vida
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        prefs = getSharedPreferences("chavin", Context.MODE_PRIVATE)
        recents = RecentStore(this)
        loadPrefs()

        glView = ChavinGLView(this)
        glView.listener = this
        buildUi()
        applySettings()

        // Atlas de tipografia (se rasteriza una sola vez; el texto se dibuja en GPU con SDF)
        scope.launch(Dispatchers.Default) { FontAtlas.build() }

        scope.launch {
            delay(1700)
            splash.animate().alpha(0f).setDuration(350).withEndAction { splash.visibility = View.GONE }.start()
        }
        handleIntent(intent)
    }

    override fun onNewIntent(intent: Intent?) {
        super.onNewIntent(intent)
        if (intent != null) setIntent(intent)
        handleIntent(intent)
    }

    override fun onResume() { super.onResume(); glView.onResume(); if (fullscreen) applyFullscreen(true) }
    override fun onPause() { glView.onPause(); super.onPause() }
    override fun onDestroy() { scope.cancel(); super.onDestroy() }

    override fun onBackPressed() {
        when {
            fullscreen -> setFullscreen(false)
            dimBar.visibility == View.VISIBLE -> setDimTool(false)
            else -> super.onBackPressed()
        }
    }

    override fun onNeedReload() { currentPath?.let { startLoad(it, currentName) } }

    override fun onDimResult(state: Int) {
        when (state) {
            1 -> dimHint.text = "Punto A fijado. Arrastre para ubicar B y suelte."
            2 -> dimHint.text = "Cota creada. Siga acotando o pulse Cerrar."
        }
    }

    // ------------------------------------------------------------------ preferencias
    private fun loadPrefs() {
        bgColor = prefs.getInt("bg", bgColor)
        textMode = prefs.getInt("tmode", 0); textColor = prefs.getInt("tcol", textColor)
        lwtOn = prefs.getBoolean("lwtOn", false); lwtMult = prefs.getFloat("lwtMult", 1f); lwtSrc = prefs.getInt("lwtSrc", 0)
        for (i in ctb.indices) ctb[i] = prefs.getFloat("ctb$i", 0.25f)
        dimMode = prefs.getInt("dimMode", 0); dimUnit = prefs.getInt("dimUnit", 0); dimScale = prefs.getInt("dimScale", 0)
        dimDec = prefs.getInt("dimDec", 2); dimColor = prefs.getInt("dimColor", dimColor)
    }
    private fun savePrefs() {
        val e = prefs.edit()
        e.putInt("bg", bgColor).putInt("tmode", textMode).putInt("tcol", textColor)
        e.putBoolean("lwtOn", lwtOn).putFloat("lwtMult", lwtMult).putInt("lwtSrc", lwtSrc)
        for (i in ctb.indices) e.putFloat("ctb$i", ctb[i])
        e.putInt("dimMode", dimMode).putInt("dimUnit", dimUnit).putInt("dimScale", dimScale).putInt("dimDec", dimDec).putInt("dimColor", dimColor)
        e.apply()
    }

    private fun fr(c: Int) = ((c shr 16) and 255) / 255f
    private fun fg(c: Int) = ((c shr 8) and 255) / 255f
    private fun fb(c: Int) = (c and 255) / 255f

    private fun ctbArray(): FloatArray {
        val a = FloatArray(256)
        for (i in 0 until 256) a[i] = if (i in 1..9) ctb[i] else ctb[0]
        return a
    }

    /** Envia todos los ajustes al motor (hilo GL). */
    private fun applySettings() {
        val dpi = resources.displayMetrics.xdpi.let { if (it < 100f) 160f else it }
        val bg = bgColor; val tm = textMode; val tc = textColor
        val mode = if (!lwtOn) 0 else if (lwtSrc == 0) 1 else 2
        val mult = lwtMult; val ct = ctbArray()
        val unit = unitLabels[dimUnit]; val fac = scaleFactors[dimScale]; val dec = dimDec; val dc = dimColor
        val dm = dimMode
        glView.gl {
            NativeLib.nativeSetDpi(dpi)
            NativeLib.nativeSetBackground(fr(bg), fg(bg), fb(bg))
            NativeLib.nativeSetTextColor(tm, fr(tc), fg(tc), fb(tc))
            NativeLib.nativeSetLineMode(mode, mult)
            NativeLib.nativeSetCtb(ct)
            NativeLib.nativeDimFormat(unit, fac, dec, fr(dc), fg(dc), fb(dc))
            NativeLib.nativeDimMode(dm)
        }
        if (::btnLwt.isInitialized) btnLwt.text = if (lwtOn) "LWT: ON ${"%.1f".format(Locale.US, lwtMult)}x" else "LWT: OFF"
        root.setBackgroundColor(bgColor)
    }

    // ------------------------------------------------------------------ UI
    private fun round(color: Int, r: Float = 10f, stroke: Int = 0): GradientDrawable = GradientDrawable().apply {
        setColor(color); cornerRadius = dp(r).toFloat(); if (stroke != 0) setStroke(dp(1), stroke)
    }

    private fun button(text: String, onClick: () -> Unit): TextView = TextView(this).apply {
        this.text = text; setTextColor(Color.WHITE); setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f)
        typeface = Typeface.DEFAULT_BOLD; gravity = Gravity.CENTER
        setPadding(dp(12), dp(8), dp(12), dp(8)); background = round(0xFF2B2B2B.toInt())
        isClickable = true; setOnClickListener { onClick() }
    }

    private fun buildUi() {
        root = FrameLayout(this)
        root.setBackgroundColor(bgColor)
        root.addView(glView, FrameLayout.LayoutParams(-1, -1))

        // barra superior
        topBar = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL
            setBackgroundColor(panel); setPadding(dp(10), dp(4), dp(6), dp(4))
        }
        val title = TextView(this).apply {
            text = "LECTOR PARA CHAVÍN"; setTextColor(gold); typeface = Typeface.DEFAULT_BOLD
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f); maxLines = 1
        }
        topBar.addView(title, LinearLayout.LayoutParams(0, -2, 1f))
        fun top(t: TextView): TextView { topBar.addView(t, LinearLayout.LayoutParams(-2, -2).apply { leftMargin = dp(4) }); return t }
        top(button("ABRIR") { pickFile() })
        btnRecents = top(button("RECIENTES (0)") { showRecents() })
        top(button("ENCUADRAR") { glView.gl { NativeLib.nativeFit() } })
        top(button("⛶") { setFullscreen(true) })
        root.addView(topBar, FrameLayout.LayoutParams(-1, -2, Gravity.TOP))

        infoText = TextView(this).apply {
            setTextColor(0xCCFFFFFF.toInt()); setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f)
            setPadding(dp(10), dp(2), dp(10), dp(2)); setShadowLayer(3f, 0f, 0f, Color.BLACK)
            text = "Abra un plano .dwg o .dxf"
        }
        root.addView(infoText, FrameLayout.LayoutParams(-2, -2, Gravity.TOP).apply { topMargin = dp(52) })

        // barra inferior
        bottomBar = HorizontalScrollView(this).apply { setBackgroundColor(panel); isHorizontalScrollBarEnabled = false }
        val row = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; setPadding(dp(8), dp(6), dp(8), dp(6)) }
        fun bot(t: TextView): TextView { row.addView(t, LinearLayout.LayoutParams(-2, -2).apply { rightMargin = dp(6) }); return t }
        bot(button("Texto") { showTextDialog() })
        btnLwt = bot(button("LWT: OFF") { showLwtDialog() })
        bot(button("Plumillas / CTB") { showCtbDialog() })
        bot(button("Acotar") { setDimTool(true) })
        bot(button("Fondo") { showBackgroundDialog() })
        bot(button("Capas") { showLayersDialog() })
        bottomBar.addView(row)
        root.addView(bottomBar, FrameLayout.LayoutParams(-1, -2, Gravity.BOTTOM))

        // barra de acotado
        dimBar = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL; setBackgroundColor(panel); setPadding(dp(8), dp(6), dp(8), dp(6)); visibility = View.GONE
        }
        val dimRow1 = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        val modes = arrayOf("Alineada", "Horizontal", "Vertical")
        for (i in modes.indices) {
            val b = button(modes[i]) { dimMode = i; refreshDimModes(); savePrefs(); glView.gl { NativeLib.nativeDimMode(i) } }
            dimModeButtons.add(b)
            dimRow1.addView(b, LinearLayout.LayoutParams(0, -2, 1f).apply { rightMargin = dp(4) })
        }
        dimBar.addView(dimRow1)
        val dimRow2 = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; setPadding(0, dp(6), 0, dp(4)) }
        fun d2(t: String, f: () -> Unit) { dimRow2.addView(button(t, f), LinearLayout.LayoutParams(0, -2, 1f).apply { rightMargin = dp(4) }) }
        d2("Ajustes") { showDimSettings() }
        d2("Deshacer") { glView.gl { NativeLib.nativeDimUndo() } }
        d2("Borrar todas") { glView.gl { NativeLib.nativeDimClear() } }
        d2("Cerrar") { setDimTool(false) }
        dimBar.addView(dimRow2)
        dimHint = TextView(this).apply {
            setTextColor(0xFFCCCCCC.toInt()); setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f)
            text = "Toque y arrastre: la mira queda sobre el dedo e imanta a extremos (□) y puntos medios (△). Suelte para fijar."
        }
        dimBar.addView(dimHint)
        root.addView(dimBar, FrameLayout.LayoutParams(-1, -2, Gravity.BOTTOM).apply { bottomMargin = dp(52) })
        refreshDimModes()

        // progreso
        progressBox = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL; gravity = Gravity.CENTER_HORIZONTAL; visibility = View.GONE
            background = round(0xF0181818.toInt(), 14f, 0xFF444444.toInt()); setPadding(dp(22), dp(18), dp(22), dp(16))
        }
        progressText = TextView(this).apply { setTextColor(Color.WHITE); setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f); text = "Cargando..." }
        progressBar = ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal).apply { max = 100; isIndeterminate = false }
        progressBox.addView(progressText)
        progressBox.addView(progressBar, LinearLayout.LayoutParams(dp(240), -2).apply { topMargin = dp(10) })
        progressBox.addView(button("Cancelar") { NativeLib.nativeCancel() }, LinearLayout.LayoutParams(-2, -2).apply { topMargin = dp(12) })
        root.addView(progressBox, FrameLayout.LayoutParams(-2, -2, Gravity.CENTER))

        // restaurar barras en pantalla completa
        restoreBtn = button("☰") { setFullscreen(false) }.apply { visibility = View.GONE; alpha = 0.8f }
        root.addView(restoreBtn, FrameLayout.LayoutParams(dp(44), dp(44), Gravity.TOP or Gravity.END).apply { topMargin = dp(10); rightMargin = dp(10) })

        // splash
        splash = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL; gravity = Gravity.CENTER; setBackgroundColor(0xFF0E1015.toInt())
            addView(TextView(context).apply {
                text = "LECTOR PARA CHAVÍN"; setTextColor(gold); setTextSize(TypedValue.COMPLEX_UNIT_SP, 28f)
                typeface = Typeface.DEFAULT_BOLD; gravity = Gravity.CENTER; letterSpacing = 0.08f
            })
            addView(TextView(context).apply {
                text = "Visor ultrarrápido de planos DWG / DXF · 100% offline"; setTextColor(0xFFAAAAAA.toInt())
                setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f); gravity = Gravity.CENTER; setPadding(dp(24), dp(10), dp(24), 0)
            })
            isClickable = true
        }
        root.addView(splash, FrameLayout.LayoutParams(-1, -1))
        setContentView(root)
        refreshRecentsCount()
    }

    private fun refreshDimModes() {
        for (i in dimModeButtons.indices) dimModeButtons[i].background = round(if (i == dimMode) 0xFF7A5A12.toInt() else 0xFF2B2B2B.toInt(), 10f,
            if (i == dimMode) gold else 0)
    }

    private fun refreshRecentsCount() { btnRecents.text = "RECIENTES (${recents.list().size})" }

    private fun setDimTool(on: Boolean) {
        glView.dimTool = on
        dimBar.visibility = if (on) View.VISIBLE else View.GONE
        glView.gl { NativeLib.nativeDimTool(on) }
    }

    // ------------------------------------------------------------------ pantalla completa
    private fun setFullscreen(on: Boolean) {
        fullscreen = on
        val v = if (on) View.GONE else View.VISIBLE
        topBar.visibility = v; bottomBar.visibility = v; infoText.visibility = v
        dimBar.visibility = if (!on && glView.dimTool) View.VISIBLE else View.GONE
        restoreBtn.visibility = if (on) View.VISIBLE else View.GONE
        applyFullscreen(on)
    }

    @Suppress("DEPRECATION")
    private fun applyFullscreen(on: Boolean) {
        if (Build.VERSION.SDK_INT >= 30) {
            val c = window.insetsController ?: return
            if (on) { c.hide(WindowInsets.Type.systemBars()); c.systemBarsBehavior = WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE }
            else c.show(WindowInsets.Type.systemBars())
        } else {
            window.decorView.systemUiVisibility = if (on) (View.SYSTEM_UI_FLAG_FULLSCREEN or View.SYSTEM_UI_FLAG_HIDE_NAVIGATION or
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY or View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION or
                View.SYSTEM_UI_FLAG_LAYOUT_STABLE) else View.SYSTEM_UI_FLAG_VISIBLE
        }
    }

    // ------------------------------------------------------------------ abrir archivos
    private fun handleIntent(i: Intent?) {
        if (i == null) return
        val uri: Uri? = when (i.action) {
            Intent.ACTION_VIEW -> i.data
            Intent.ACTION_SEND -> streamUri(i)
            else -> null
        }
        if (uri != null) openUri(uri)
    }

    @Suppress("DEPRECATION")
    private fun streamUri(i: Intent): Uri? = i.getParcelableExtra<Uri>(Intent.EXTRA_STREAM)

    private fun pickFile() {
        val i = Intent(Intent.ACTION_OPEN_DOCUMENT).apply { addCategory(Intent.CATEGORY_OPENABLE); type = "*/*" }
        @Suppress("DEPRECATION") startActivityForResult(i, 77)
    }

    @Deprecated("Deprecated in Java")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        @Suppress("DEPRECATION") super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == 77 && resultCode == RESULT_OK) data?.data?.let { openUri(it) }
    }

    private fun queryNameSize(uri: Uri): Pair<String, Long> {
        var name = uri.lastPathSegment?.substringAfterLast('/') ?: "plano"
        var size = -1L
        try {
            contentResolver.query(uri, null, null, null, null)?.use { c ->
                if (c.moveToFirst()) {
                    val ni = c.getColumnIndex(OpenableColumns.DISPLAY_NAME); val si = c.getColumnIndex(OpenableColumns.SIZE)
                    if (ni >= 0 && !c.isNull(ni)) name = c.getString(ni)
                    if (si >= 0 && !c.isNull(si)) size = c.getLong(si)
                }
            }
        } catch (_: Exception) { }
        return Pair(name, size)
    }

    private fun detectFormat(f: File): String = try {
        f.inputStream().use { s -> val b = ByteArray(6); val n = s.read(b); if (n >= 4 && b[0] == 'A'.code.toByte() && b[1] == 'C'.code.toByte() && b[2] == '1'.code.toByte() && b[3] == '0'.code.toByte()) "DWG" else "DXF" }
    } catch (_: Exception) { "DXF" }

    private fun openUri(uri: Uri) {
        if (loading) { Toast.makeText(this, "Ya se está cargando un plano", Toast.LENGTH_SHORT).show(); return }
        showProgress(true, "Copiando archivo...", 0)
        loading = true
        scope.launch {
            val item = withContext(Dispatchers.IO) {
                try {
                    val (name, size) = queryNameSize(uri)
                    val dup = if (size > 0) recents.findDuplicate(name, size) else null
                    if (dup != null) { recents.add(dup.name, dup.format, File(dup.path)) }
                    else {
                        val safe = name.replace(Regex("[^A-Za-z0-9._-]"), "_")
                        val dest = File(recents.dir(), "${System.currentTimeMillis()}_$safe")
                        val ins = contentResolver.openInputStream(uri) ?: throw IllegalStateException("No se pudo leer el archivo")
                        ins.use { i -> dest.outputStream().use { o -> i.copyTo(o, 1 shl 16) } }
                        recents.add(name, detectFormat(dest), dest)
                    }
                } catch (e: Exception) { null }
            }
            loading = false
            refreshRecentsCount()
            if (item == null) { showProgress(false); showError("No se pudo abrir el archivo."); return@launch }
            startLoad(item.path, item.name)
        }
    }

    private fun startLoad(path: String, name: String) {
        loading = true
        currentPath = path; currentName = name
        showProgress(true, "Preparando...", 0)
        loadJob = scope.launch {
            while (!FontAtlas.ready || !glView.surfaceReady) delay(30)
            val poll = launch {
                while (isActive) {
                    progressBar.progress = NativeLib.nativeProgress()
                    progressText.text = NativeLib.nativeStage().ifEmpty { "Cargando..." }
                    delay(80)
                }
            }
            val err = withContext(Dispatchers.IO) {
                try { NativeLib.nativeLoad(path) } catch (e: Throwable) { "Error interno: ${e.message}" } }
            poll.cancel()
            if (err != null) { loading = false; showProgress(false); showError(err); return@launch }
            progressText.text = "Subiendo geometría a la GPU..."
            glView.queueEvent {
                NativeLib.nativeUploadPending()
                val stats = NativeLib.nativeStats()
                val n = NativeLib.nativeLayerCount()
                val names = ArrayList<String>(n); val vis = BooleanArray(n)
                for (i in 0 until n) { names.add(NativeLib.nativeLayerName(i)); vis[i] = NativeLib.nativeLayerVisible(i) }
                runOnUiThread {
                    layerNames = names; layerVis = vis
                    infoText.text = "$name  ·  $stats"
                    loading = false; showProgress(false)
                }
            }
            glView.requestRender()
        }
    }

    private fun showProgress(show: Boolean, text: String = "", pct: Int = 0) {
        progressBox.visibility = if (show) View.VISIBLE else View.GONE
        if (show) { progressText.text = text; progressBar.progress = pct }
    }

    private fun showError(msg: String) {
        AlertDialog.Builder(this, android.R.style.Theme_Material_Dialog_Alert)
            .setTitle("No se pudo abrir el plano").setMessage(msg).setPositiveButton("Aceptar", null).show()
    }

    // ------------------------------------------------------------------ historial
    private fun showRecents() {
        val items = recents.list()
        val box = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(dp(14), dp(8), dp(14), dp(8)) }
        val dlg = AlertDialog.Builder(this, android.R.style.Theme_Material_Dialog_Alert).setTitle("Planos recientes (${items.size}/10)")
        var dialog: AlertDialog? = null
        if (items.isEmpty()) box.addView(TextView(this).apply { text = "Aún no hay planos recientes."; setTextColor(Color.LTGRAY) })
        val df = DateFormat.getDateTimeInstance(DateFormat.SHORT, DateFormat.SHORT)
        for (item in items) {
            val row = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL; setPadding(0, dp(6), 0, dp(6)) }
            val txt = TextView(this).apply {
                text = "${item.name}\n${item.format}  ·  ${"%.2f".format(Locale.US, item.sizeBytes / 1048576.0)} MB  ·  ${df.format(Date(item.date))}"
                setTextColor(Color.WHITE); setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f)
                setOnClickListener { dialog?.dismiss(); if (!loading) startLoad(item.path, item.name) }
            }
            row.addView(txt, LinearLayout.LayoutParams(0, -2, 1f))
            row.addView(button("✕") { recents.remove(item); refreshRecentsCount(); dialog?.dismiss(); showRecents() })
            box.addView(row)
        }
        dlg.setView(ScrollView(this).apply { addView(box) })
        if (items.isNotEmpty()) dlg.setNeutralButton("Limpiar historial") { _, _ -> recents.clear(); refreshRecentsCount() }
        dlg.setPositiveButton("Cerrar", null)
        dialog = dlg.show()
    }

    // ------------------------------------------------------------------ selector de color
    private val textPresets = listOf("Blanco" to 0xFFFFFFFF.toInt(), "Amarillo" to 0xFFFFE100.toInt(), "Cian" to 0xFF00E5FF.toInt(),
        "Verde" to 0xFF39FF14.toInt(), "Rojo" to 0xFFFF3B30.toInt(), "Naranja" to 0xFFFF9500.toInt(), "Magenta" to 0xFFFF00FF.toInt(),
        "Negro" to 0xFF000000.toInt())
    private val bgPresets = listOf("Negro AutoCAD" to 0xFF000000.toInt(), "Gris Model" to 0xFF212830.toInt(), "Blanco Paper" to 0xFFFFFFFF.toInt(),
        "Papel Crema" to 0xFFF5EEDC.toInt(), "Blueprint" to 0xFF0B3D91.toInt())

    private fun colorDialog(title: String, initial: Int, presets: List<Pair<String, Int>>, neutral: String?, onNeutral: (() -> Unit)?, onColor: (Int) -> Unit) {
        var cur = initial
        val box = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(dp(16), dp(8), dp(16), dp(4)) }
        val preview = View(this).apply { background = round(cur, 8f, 0xFF888888.toInt()) }
        box.addView(preview, LinearLayout.LayoutParams(-1, dp(36)))
        val seeks = ArrayList<SeekBar>()
        fun update(fromUser: Boolean) {
            cur = Color.rgb(seeks[0].progress, seeks[1].progress, seeks[2].progress) or 0xFF000000.toInt()
            preview.background = round(cur, 8f, 0xFF888888.toInt())
            if (fromUser) onColor(cur)
        }
        val grid = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(0, dp(8), 0, dp(4)) }
        var rowL: LinearLayout? = null
        for ((idx, p) in presets.withIndex()) {
            if (idx % 3 == 0) { rowL = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }; grid.addView(rowL) }
            val b = Button(this).apply {
                text = p.first; setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f); isAllCaps = false
                val lum = 0.299 * Color.red(p.second) + 0.587 * Color.green(p.second) + 0.114 * Color.blue(p.second)
                setTextColor(if (lum > 140) Color.BLACK else Color.WHITE); background = round(p.second, 8f, 0xFF888888.toInt())
                setOnClickListener {
                    seeks[0].progress = Color.red(p.second); seeks[1].progress = Color.green(p.second); seeks[2].progress = Color.blue(p.second)
                    update(false); cur = p.second; onColor(cur)
                }
            }
            rowL!!.addView(b, LinearLayout.LayoutParams(0, dp(40), 1f).apply { setMargins(dp(2), dp(2), dp(2), dp(2)) })
        }
        box.addView(grid)
        val labels = arrayOf("R", "G", "B"); val init = intArrayOf(Color.red(cur), Color.green(cur), Color.blue(cur))
        for (k in 0..2) {
            val r = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
            r.addView(TextView(this).apply { text = labels[k]; setTextColor(Color.WHITE) }, LinearLayout.LayoutParams(dp(20), -2))
            val sb = SeekBar(this).apply { max = 255; progress = init[k]
                setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                    override fun onProgressChanged(s: SeekBar?, p: Int, fromUser: Boolean) { if (fromUser) update(true) }
                    override fun onStartTrackingTouch(s: SeekBar?) {}
                    override fun onStopTrackingTouch(s: SeekBar?) {}
                }) }
            seeks.add(sb); r.addView(sb, LinearLayout.LayoutParams(0, -2, 1f)); box.addView(r)
        }
        val b = AlertDialog.Builder(this, android.R.style.Theme_Material_Dialog_Alert).setTitle(title).setView(ScrollView(this).apply { addView(box) })
            .setPositiveButton("Cerrar", null)
        if (neutral != null) b.setNeutralButton(neutral) { _, _ -> onNeutral?.invoke() }
        b.show()
    }

    private fun showTextDialog() {
        colorDialog("Color de textos", textColor, textPresets, "Original del plano", {
            textMode = 0; applySettings(); savePrefs()
        }) { c -> textMode = 1; textColor = c; applySettings(); savePrefs() }
    }

    private fun showBackgroundDialog() {
        colorDialog("Color de fondo", bgColor, bgPresets, null, null) { c -> bgColor = c; applySettings(); savePrefs() }
    }

    // ------------------------------------------------------------------ LWT / CTB
    private fun showLwtDialog() {
        val box = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(dp(18), dp(10), dp(18), dp(4)) }
        val sw = CheckBox(this).apply { text = "LWT activo (grosores)"; isChecked = lwtOn; setTextColor(Color.WHITE) }
        box.addView(sw)
        val multLbl = TextView(this).apply { setTextColor(Color.WHITE); setPadding(0, dp(10), 0, 0) }
        fun lbl() { multLbl.text = "Multiplicador: ${"%.1f".format(Locale.US, lwtMult)}x  (0.5x – 3.5x)" }
        lbl(); box.addView(multLbl)
        val sb = SeekBar(this).apply { max = 30; progress = Math.round((lwtMult - 0.5f) * 10f)
            setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                override fun onProgressChanged(s: SeekBar?, p: Int, u: Boolean) { lwtMult = 0.5f + p / 10f; lbl(); applySettings(); savePrefs() }
                override fun onStartTrackingTouch(s: SeekBar?) {}
                override fun onStopTrackingTouch(s: SeekBar?) {}
            }) }
        box.addView(sb)
        val src = Spinner(this)
        src.adapter = ArrayAdapter(this, android.R.layout.simple_spinner_dropdown_item, arrayOf("Grosor nativo del plano", "Tabla CTB (plumillas por color)"))
        src.setSelection(lwtSrc)
        box.addView(TextView(this).apply { text = "Origen del grosor"; setTextColor(Color.WHITE); setPadding(0, dp(10), 0, 0) })
        box.addView(src)
        box.addView(TextView(this).apply {
            text = "LWT OFF = todas las líneas a grosor mínimo uniforme (~1 px). El zoom de los INSERT nunca engrosa las líneas de sus bloques."
            setTextColor(Color.LTGRAY); setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f); setPadding(0, dp(10), 0, 0)
        })
        AlertDialog.Builder(this, android.R.style.Theme_Material_Dialog_Alert).setTitle("Grosores (LWT)").setView(box)
            .setPositiveButton("Aplicar") { _, _ -> lwtOn = sw.isChecked; lwtSrc = src.selectedItemPosition; applySettings(); savePrefs() }
            .setNegativeButton("Cancelar", null).show()
    }

    private fun showCtbDialog() {
        val box = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(dp(16), dp(8), dp(16), dp(4)) }
        box.addView(TextView(this).apply {
            text = "Grosor en mm por color ACI (se usa con LWT: ON → Tabla CTB)."; setTextColor(Color.LTGRAY); setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f)
        })
        val edits = ArrayList<EditText>()
        val names = arrayOf("ACI 10–255 (resto)", "ACI 1 · Rojo", "ACI 2 · Amarillo", "ACI 3 · Verde", "ACI 4 · Cian", "ACI 5 · Azul",
            "ACI 6 · Magenta", "ACI 7 · Blanco/Negro", "ACI 8 · Gris", "ACI 9 · Gris claro")
        val order = intArrayOf(1, 2, 3, 4, 5, 6, 7, 8, 9, 0)
        for (k in order) {
            val r = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL; setPadding(0, dp(3), 0, dp(3)) }
            val c = if (k in 1..9) aciPreview(k) else 0xFFAAAAAA.toInt()
            r.addView(View(this).apply { background = round(c, 4f) }, LinearLayout.LayoutParams(dp(18), dp(18)).apply { rightMargin = dp(10) })
            r.addView(TextView(this).apply { text = names[k]; setTextColor(Color.WHITE) }, LinearLayout.LayoutParams(0, -2, 1f))
            val e = EditText(this).apply { setText("%.2f".format(Locale.US, ctb[k])); inputType = InputType.TYPE_CLASS_NUMBER or InputType.TYPE_NUMBER_FLAG_DECIMAL
                setTextColor(Color.WHITE); minEms = 3; gravity = Gravity.END }
            edits.add(e); r.addView(e, LinearLayout.LayoutParams(dp(80), -2)); r.addView(TextView(this).apply { text = " mm"; setTextColor(Color.LTGRAY) })
            box.addView(r)
        }
        AlertDialog.Builder(this, android.R.style.Theme_Material_Dialog_Alert).setTitle("Plumillas / CTB").setView(ScrollView(this).apply { addView(box) })
            .setPositiveButton("Guardar") { _, _ ->
                for ((n, k) in order.withIndex()) edits[n].text.toString().replace(',', '.').toFloatOrNull()?.let { ctb[k] = it.coerceIn(0.01f, 5f) }
                lwtSrc = 1; lwtOn = true; applySettings(); savePrefs()
            }.setNegativeButton("Cancelar", null).show()
    }

    private fun aciPreview(i: Int): Int = when (i) {
        1 -> 0xFFFF0000.toInt(); 2 -> 0xFFFFFF00.toInt(); 3 -> 0xFF00FF00.toInt(); 4 -> 0xFF00FFFF.toInt(); 5 -> 0xFF0000FF.toInt()
        6 -> 0xFFFF00FF.toInt(); 7 -> 0xFFFFFFFF.toInt(); 8 -> 0xFF808080.toInt(); else -> 0xFFC0C0C0.toInt()
    }

    // ------------------------------------------------------------------ capas
    private fun showLayersDialog() {
        if (layerNames.isEmpty()) { Toast.makeText(this, "No hay capas cargadas", Toast.LENGTH_SHORT).show(); return }
        val box = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(dp(16), dp(8), dp(16), dp(4)) }
        val checks = ArrayList<CheckBox>()
        box.addView(TextView(this).apply {
            text = "Solo se listan las capas activas que se cargaron del plano (las apagadas/congeladas se descartaron al leer)."
            setTextColor(Color.LTGRAY); setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f)
        })
        for (i in layerNames.indices) {
            val cb = CheckBox(this).apply { text = layerNames[i]; isChecked = layerVis[i]; setTextColor(Color.WHITE)
                setOnCheckedChangeListener { _, v -> layerVis[i] = v; glView.gl { NativeLib.nativeSetLayerVisible(i, v) } } }
            checks.add(cb); box.addView(cb)
        }
        AlertDialog.Builder(this, android.R.style.Theme_Material_Dialog_Alert).setTitle("Capas (${layerNames.size})")
            .setView(ScrollView(this).apply { addView(box) })
            .setPositiveButton("Cerrar", null)
            .setNeutralButton("Todas") { _, _ -> for (c in checks) c.isChecked = true }
            .setNegativeButton("Ninguna") { _, _ -> for (c in checks) c.isChecked = false }.show()
    }

    // ------------------------------------------------------------------ ajustes de acotado
    private fun showDimSettings() {
        val box = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(dp(18), dp(10), dp(18), dp(4)) }
        fun spinner(title: String, items: Array<String>, sel: Int): Spinner {
            box.addView(TextView(this).apply { text = title; setTextColor(Color.WHITE); setPadding(0, dp(8), 0, 0) })
            val s = Spinner(this); s.adapter = ArrayAdapter(this, android.R.layout.simple_spinner_dropdown_item, items); s.setSelection(sel); box.addView(s); return s
        }
        val su = spinner("Unidad", unitNames, dimUnit)
        val ss = spinner("Escala (valor medido → real)", scaleNames, dimScale)
        val sd = spinner("Decimales", arrayOf("0", "1", "2", "3"), dimDec)
        box.addView(TextView(this).apply { text = "Color de la cota"; setTextColor(Color.WHITE); setPadding(0, dp(8), 0, dp(4)) })
        val colors = intArrayOf(0xFFFFD83A.toInt(), 0xFF00E5FF.toInt(), 0xFF39FF14.toInt(), 0xFFFF3B30.toInt(), 0xFFFFFFFF.toInt(), 0xFFFF9500.toInt())
        var chosen = dimColor
        val row = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        val swatches = ArrayList<View>()
        for (c in colors) {
            val v = View(this)
            fun paint() { for ((i, s) in swatches.withIndex()) s.background = round(colors[i], 6f, if (colors[i] == chosen) Color.WHITE else 0xFF555555.toInt()) }
            v.setOnClickListener { chosen = c; paint() }
            swatches.add(v); row.addView(v, LinearLayout.LayoutParams(0, dp(34), 1f).apply { setMargins(dp(2), 0, dp(2), 0) })
        }
        for ((i, s) in swatches.withIndex()) s.background = round(colors[i], 6f, if (colors[i] == chosen) Color.WHITE else 0xFF555555.toInt())
        box.addView(row)
        AlertDialog.Builder(this, android.R.style.Theme_Material_Dialog_Alert).setTitle("Ajustes de acotado").setView(box)
            .setPositiveButton("Aplicar") { _, _ ->
                dimUnit = su.selectedItemPosition; dimScale = ss.selectedItemPosition; dimDec = sd.selectedItemPosition; dimColor = chosen
                applySettings(); savePrefs()
            }.setNegativeButton("Cancelar", null).show()
    }
}
