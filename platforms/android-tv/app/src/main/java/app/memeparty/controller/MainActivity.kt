package app.memeparty.controller

import android.annotation.SuppressLint
import android.app.Activity
import android.app.AlertDialog
import android.app.UiModeManager
import android.content.Context
import android.content.res.Configuration
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.graphics.drawable.StateListDrawable
import android.os.Bundle
import android.util.Log
import android.text.InputType
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.view.WindowManager
import android.view.inputmethod.EditorInfo
import android.webkit.WebResourceError
import android.webkit.WebResourceRequest
import android.webkit.WebView
import android.webkit.WebViewClient
import android.widget.Button
import android.widget.EditText
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.TextView
import android.widget.Toast
import com.chaquo.python.Python
import com.chaquo.python.android.AndroidPlatform
import java.io.File
import java.net.InetSocketAddress
import java.net.Socket
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.InetAddress
import java.net.SocketTimeoutException

/**
 * «Мем-Пати» для Android: одно приложение для телефона и для Android TV.
 *  - телефон:  открывает /play (контроллер игрока);
 *  - Android TV: открывает / (большой экран), управление — кнопками пульта.
 * Адрес сервера (его печатает server.py) находится автоматически по UDP-запросу в локальной сети
 * или вводится вручную. Вся игра живёт на сервере, приложение — оболочка вокруг WebView.
 */
class MainActivity : Activity() {
    private companion object {
        val BG = Color.parseColor("#140A2B")
        val FIELD = Color.parseColor("#2D1A57")
        val YELLOW = Color.parseColor("#FFD23F")
        val INK = Color.parseColor("#1A0B33")
        val WHITE = Color.parseColor("#FFF7E6")
        val DIM = Color.parseColor("#B9A8D9")
        val ADDRESS = Regex("^[A-Za-z0-9.\\-]+:\\d{1,5}$")
        const val DISCOVERY_PORT = 48080
        const val LOCAL = "127.0.0.1:8080"   // адрес встроенного сервера
        @Volatile var serverStarted = false
    }

    private lateinit var root: FrameLayout
    private var web: WebView? = null        // большой экран (на ТВ) или контроллер (на телефоне)
    private var playWeb: WebView? = null    // игрок на самом ТВ, показывается поверх большого экрана
    private var playing = false
    private var server = ""
    private var alive = true
    private val prefs by lazy { getSharedPreferences("party", Context.MODE_PRIVATE) }
    private val isTv by lazy {
        (getSystemService(Context.UI_MODE_SERVICE) as UiModeManager).currentModeType == Configuration.UI_MODE_TYPE_TELEVISION
    }
    private fun path() = if (isTv) "/" else "/play"
    
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        root = FrameLayout(this).apply { setBackgroundColor(BG) }
        setContentView(root)
        val saved = prefs.getString("server", "") ?: ""
        when {
            saved == LOCAL -> startLocal()
            saved.isBlank() -> showSetup()
            else -> showGame(saved)
        }
    }

    private fun dp(v: Int) = (v * resources.displayMetrics.density).toInt()
    private fun sp(v: Float) = if (isTv) v * 1.5f else v

    private fun label(t: String, size: Float, color: Int, bold: Boolean = false) = TextView(this).apply {
        text = t; textSize = sp(size); setTextColor(color)
        if (bold) setTypeface(typeface, Typeface.BOLD)
        setPadding(0, 0, 0, dp(12))
    }

    /** Фон с заметной рамкой при фокусе — иначе с пультом не видно, где курсор. */
    private fun focusBg(fill: Int): StateListDrawable {
        fun shape(stroke: Int) = GradientDrawable().apply {
            setColor(fill); cornerRadius = dp(28).toFloat(); setStroke(dp(4), stroke)
        }
        return StateListDrawable().apply {
            addState(intArrayOf(android.R.attr.state_focused), shape(WHITE))
            addState(intArrayOf(), shape(Color.TRANSPARENT))
        }
    }

    /** «192.168.1.5», «http://192.168.1.5:8080/play» → «192.168.1.5:8080»; неверный адрес → null. */
    private fun normalize(raw: String): String? {
        var s = raw.trim().removePrefix("http://").removePrefix("https://")
        s = s.substringBefore('/')
        if (s.isEmpty()) return null
        if (':' !in s) s += ":8080"
        return if (ADDRESS.matches(s)) s else null
    }

    /** Рассылает «MEMEPARTY?» по локальной сети; server.py отвечает «MEMEPARTY!порт». */
    private fun discover(done: (String?) -> Unit) {
        Thread {
            var found: String? = null
            try {
                DatagramSocket().use { sock ->
                    sock.broadcast = true
                    sock.soTimeout = 1200
                    val msg = "MEMEPARTY?".toByteArray()
                    var attempt = 0
                    while (found == null && attempt < 3) {
                        attempt++
                        sock.send(DatagramPacket(msg, msg.size, InetAddress.getByName("255.255.255.255"), DISCOVERY_PORT))
                        try {
                            val buf = ByteArray(64)
                            val pkt = DatagramPacket(buf, buf.size)
                            sock.receive(pkt)
                            val reply = String(pkt.data, 0, pkt.length)
                            if (reply.startsWith("MEMEPARTY!")) {
                                found = pkt.address.hostAddress + ":" + reply.removePrefix("MEMEPARTY!").trim()
                            }
                        } catch (_: SocketTimeoutException) { /* повторим */ }
                    }
                }
            } catch (_: Exception) { /* нет сети или рассылка запрещена — останется ручной ввод */ }
            val result = found
            runOnUiThread { if (alive) done(result) }
        }.start()
    }

    private fun showSetup(auto: Boolean = false) {
        destroyWebs()
        root.removeAllViews()
        val col = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER_VERTICAL
            val pad = if (isTv) dp(96) else dp(24)
            setPadding(pad, dp(24), pad, dp(24))
        }
        col.addView(label("Мем-Пати", 36f, YELLOW, true))
        col.addView(label("Играй без компьютера: сервер запустится прямо на этом устройстве, а телефоны подключатся к нему по Wi-Fi. " +
            "Или подключись к server.py, запущенному на компьютере в той же сети.", 16f, DIM))
        val status = label("", 16f, WHITE)
        val input = EditText(this).apply {
            hint = "192.168.1.5:8080"
            setText(prefs.getString("server", ""))
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_URI
            setTextColor(WHITE); setHintTextColor(DIM); textSize = sp(20f)
            background = focusBg(FIELD); setPadding(dp(18), dp(14), dp(18), dp(14))
            imeOptions = EditorInfo.IME_ACTION_GO
            setSingleLine()
        }
        fun connect(addr: String) {
            prefs.edit().putString("server", addr).apply()
            showGame(addr)
        }
        fun go() {
            val s = normalize(input.text.toString())
            if (s == null) { input.error = "Неверный адрес"; return }
            connect(s)
        }
        fun search() {
            status.text = "Ищу сервер в сети…"
            discover { addr ->
                if (addr != null) {
                    connect(addr)
                } else {
                    status.text = "Сервер не найден. Проверь, что server.py запущен, или введи адрес вручную."
                }
            }
        }
        val local = Button(this).apply {
            text = "Запустить сервер на этом устройстве"; isAllCaps = false; textSize = sp(18f)
            setTextColor(INK); background = focusBg(YELLOW)
            setOnClickListener { prefs.edit().putString("server", LOCAL).apply(); startLocal() }
        }
        val find = Button(this).apply {
            text = "Найти сервер на компьютере"; isAllCaps = false; textSize = sp(18f)
            setTextColor(WHITE); background = focusBg(FIELD)
            setOnClickListener { search() }
        }
        val btn = Button(this).apply {
            text = "Подключиться по адресу"; isAllCaps = false; textSize = sp(18f)
            setTextColor(WHITE); background = focusBg(FIELD)
            setOnClickListener { go() }
        }
        input.setOnEditorActionListener { _, _, _ -> go(); true }
        val h = dp(if (isTv) 72 else 56)
        val wrap = ViewGroup.LayoutParams.WRAP_CONTENT
        val match = ViewGroup.LayoutParams.MATCH_PARENT
        col.addView(local, LinearLayout.LayoutParams(match, h))
        col.addView(View(this), LinearLayout.LayoutParams(1, dp(12)))
        col.addView(find, LinearLayout.LayoutParams(match, h))
        col.addView(status)
        col.addView(input, LinearLayout.LayoutParams(match, wrap))
        col.addView(View(this), LinearLayout.LayoutParams(1, dp(16)))
        col.addView(btn, LinearLayout.LayoutParams(match, h))
        root.addView(col, FrameLayout.LayoutParams(match, match))
        local.requestFocus()
        if (auto) search()
    }

    private fun errorPage(): String =
        "<html><body style='background:#140A2B;color:#FFF7E6;font-family:sans-serif;text-align:center;padding:48px 24px'>" +
        "<h1>Нет связи с сервером</h1><p style='color:#B9A8D9'>Адрес: $server<br>" +
        (if (server == LOCAL) "Встроенный сервер не отвечает — нажми «Повторить» или перезапусти приложение."
         else "Проверь, что server.py запущен, а устройство в той же сети.") + "</p>" +
        "<p><a style='display:inline-block;margin:12px;padding:16px 28px;border-radius:30px;background:#FFD23F;color:#1A0B33;" +
        "font-weight:bold;text-decoration:none' href='app://retry'>Повторить</a></p>" +
        "<p><a style='display:inline-block;margin:8px;padding:12px 22px;color:#4CC9F0' href='app://find'>Найти сервер заново</a> " +
        "<a style='display:inline-block;margin:8px;padding:12px 22px;color:#4CC9F0' href='app://change'>Сменить сервер</a></p></body></html>"

    private fun showLoading(msg: String) {
        destroyWebs()
        root.removeAllViews()
        root.addView(label(msg, 22f, WHITE), FrameLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT, Gravity.CENTER))
    }

    /** Копирует папку из assets на диск устройства (Python читает файлы игры оттуда). */
    private fun copyAssets(src: String, dst: File) {
        val list = assets.list(src) ?: return
        if (list.isEmpty()) {
            dst.parentFile?.mkdirs()
            assets.open(src).use { input -> dst.outputStream().use { out -> input.copyTo(out) } }
        } else {
            dst.mkdirs()
            for (n in list) copyAssets("$src/$n", File(dst, n))
        }
    }

    /** Запускает сервер игры (server.py через Chaquopy) в фоне и открывает большой экран, когда порт отвечает. */
    private fun startLocal() {
        showLoading("Запускаю встроенный сервер…")
        Thread {
            var error: String? = null
            try {
                if (!serverStarted) {
                    val base = File(filesDir, "party")
                    copyAssets("web", File(base, "web"))
                    copyAssets("content", File(base, "content"))
                    if (!Python.isStarted()) Python.start(AndroidPlatform(this))
                    val rootDir = base.absolutePath
                    Thread {
                        try {
                            Python.getInstance().getModule("android_main").callAttr("run", rootDir, 8080)
                        } catch (e: Throwable) {
                            Log.e("MemeParty", "сервер остановился", e)
                            serverStarted = false
                        }
                    }.apply { isDaemon = true; start() }
                    serverStarted = true
                }
                var ok = false
                var tries = 0
                while (!ok && tries < 100) {            // ждём открытия порта до ~20 секунд
                    try {
                        Socket().use { sock -> sock.connect(InetSocketAddress("127.0.0.1", 8080), 200); ok = true }
                    } catch (_: Exception) {
                        Thread.sleep(200); tries++
                    }
                }
                if (!ok) error = "Встроенный сервер не запустился (подробности в logcat, тег MemeParty)"
            } catch (e: Throwable) {
                Log.e("MemeParty", "запуск сервера не удался", e)
                error = "Ошибка запуска сервера: ${e.message}"
            }
            val err = error
            runOnUiThread {
                if (!alive) return@runOnUiThread
                if (err == null) {
                    showGame(LOCAL)
                } else {
                    prefs.edit().remove("server").apply()
                    showSetup()
                    Toast.makeText(this, err, Toast.LENGTH_LONG).show()
                }
            }
        }.start()
    }

    private fun destroyWebs() {
        web?.destroy(); web = null
        playWeb?.destroy(); playWeb = null
        playing = false
    }

    @SuppressLint("SetJavaScriptEnabled")
    private fun makeWeb(path: String): WebView {
        val w = WebView(this)
        w.setBackgroundColor(BG)
        w.settings.javaScriptEnabled = true
        w.settings.domStorageEnabled = true
        w.isFocusable = true
        w.isFocusableInTouchMode = true
        w.webViewClient = object : WebViewClient() {
            override fun shouldOverrideUrlLoading(view: WebView, request: WebResourceRequest): Boolean {
                val u = request.url
                when {
                    u.scheme == "app" && u.host == "retry" -> view.loadUrl("http://$server$path")
                    u.scheme == "app" && u.host == "find" -> showSetup(auto = true)
                    u.scheme == "app" && u.host == "change" -> showSetup()
                    u.scheme == "http" && "${u.host}:${if (u.port > 0) u.port else 80}" == server -> return false
                }
                return true   // чужие адреса не открываем
            }

            override fun onReceivedError(view: WebView, request: WebResourceRequest, error: WebResourceError) {
                if (request.isForMainFrame) {
                    view.loadDataWithBaseURL(null, errorPage(), "text/html", "UTF-8", null)
                }
            }
        }
        w.loadUrl("http://$server$path")
        return w
    }

    private fun showGame(s: String) {
        server = s
        destroyWebs()
        root.removeAllViews()
        val w = makeWeb(path())
        root.addView(w, FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT))
        web = w
        w.requestFocus()
        if (isTv) Toast.makeText(this, "Кнопка «Назад» — меню: играть с этого ТВ", Toast.LENGTH_LONG).show()
    }

    /** На ТВ: показывает/прячет окно игрока поверх большого экрана. Большой экран продолжает работать под ним. */
    private fun togglePlayer() {
        val host = web ?: return
        if (!playing) {
            val p = playWeb ?: makeWeb("/play").also {
                playWeb = it
                root.addView(it, FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT))
            }
            p.visibility = View.VISIBLE
            p.requestFocus()
            playing = true
        } else {
            playWeb?.visibility = View.GONE
            host.requestFocus()
            playing = false
        }
    }

    @Deprecated("Deprecated in Java")
    override fun onBackPressed() {
        if (web == null) { super.onBackPressed(); return }
        val items = if (isTv)
            arrayOf(if (playing) "Показать большой экран" else "Играть с этого ТВ", "Сменить сервер")
        else arrayOf("Сменить сервер")
        AlertDialog.Builder(this)
            .setItems(items) { _, i ->
                if (isTv && i == 0) togglePlayer() else showSetup()
            }
            .setNegativeButton("Отмена", null)
            .show()
    }

    override fun onResume() { super.onResume(); web?.onResume() }
    override fun onPause() { web?.onPause(); super.onPause() }
    override fun onDestroy() { alive = false; destroyWebs(); super.onDestroy() }
}
