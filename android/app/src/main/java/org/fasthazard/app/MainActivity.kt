package org.fasthazard.app

import android.annotation.SuppressLint
import android.content.Intent
import android.graphics.Typeface
import android.net.Uri
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.util.Base64
import android.util.Log
import android.widget.Toast
import android.view.Gravity
import android.view.KeyEvent
import android.view.View
import android.view.ViewGroup
import android.webkit.ConsoleMessage
import android.webkit.JavascriptInterface
import android.webkit.RenderProcessGoneDetail
import android.webkit.WebResourceError
import android.widget.FrameLayout
import android.widget.ScrollView
import android.widget.TextView
import android.webkit.ValueCallback
import android.webkit.WebChromeClient
import android.webkit.WebResourceRequest
import android.webkit.WebResourceResponse
import android.webkit.WebView
import android.webkit.WebViewClient
import androidx.activity.ComponentActivity
import androidx.credentials.CreatePasswordRequest
import androidx.credentials.CredentialManager
import androidx.credentials.GetCredentialRequest
import androidx.credentials.GetPasswordOption
import androidx.credentials.PasswordCredential
import androidx.credentials.exceptions.CreateCredentialCancellationException
import androidx.credentials.exceptions.CreateCredentialException
import androidx.credentials.exceptions.GetCredentialCancellationException
import androidx.credentials.exceptions.GetCredentialException
import androidx.credentials.exceptions.NoCredentialException
import androidx.lifecycle.lifecycleScope
import androidx.webkit.JavaScriptReplyProxy
import kotlinx.coroutines.launch
import org.json.JSONObject
import androidx.activity.OnBackPressedCallback
import androidx.activity.result.contract.ActivityResultContracts
import androidx.core.view.ViewCompat
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.webkit.WebViewAssetLoader
import androidx.webkit.WebViewCompat
import androidx.webkit.WebViewFeature

/**
 * FastHazard for Android: the web build of the application (wasm/app) in a WebView.
 *
 * The page is served from the assets of the APK on https://appassets.androidplatform.net (WebViewAssetLoader), so it
 * is a secure origin like the web version. The program runs threads (WebAssembly with shared memory), which needs a
 * cross-origin isolated page: the page is sent with the headers of an isolated page, and the origin is on the
 * cross-origin isolated allowlist of the WebView (Android System WebView 153 or newer). On an older WebView the page
 * says so. The program reaches the data services of FastHazard and other open data over https, as the web version.
 */
class MainActivity : ComponentActivity() {

    companion object {
        const val HOST = "appassets.androidplatform.net"
        const val ORIGIN = "https://$HOST"
        // the requests of the program to other sites come here (wasm/app/index.html, fhWebRoute)
        const val RELAY = "/__fhproxy"
    }

    private lateinit var web: WebView
    private var filePick: ValueCallback<Array<Uri>>? = null
    // the remembered session of the account (Android Keystore) and the password manager of the device (wasm/app/secure.js)
    private val secrets by lazy { SecretStore(this) }
    private val credentials by lazy { CredentialManager.create(this) }
    // a fasthazard:// link the app was opened with, for the page once it has loaded (wasm/app/links.js)
    private var pendingLink: String? = null
    private var pageLoaded = false

    // the start of the program, shown by the app itself: what the page said, what failed, and whether the page still
    // answers. A page whose program hangs can not show anything (its thread is busy), the app can. Hidden once the
    // program runs (the page calls FastHazardAndroid.started()), and shown again when the page stops answering later.
    private lateinit var logText: TextView
    private lateinit var logPanel: ScrollView
    private val log = ArrayDeque<String>()
    private val ui = Handler(Looper.getMainLooper())
    private val t0 = SystemClock.elapsedRealtime()
    @Volatile private var started = false
    // the program drew its first frame (it prints "Frame 1: drawn", app/fh/app.cpp)
    @Volatile private var drawn = false
    private var lastAnswer = SystemClock.elapsedRealtime()

    private fun note(line: String) {
        Log.i("FastHazard", line)
        if (line.contains("Frame 1: drawn")) drawn = true
        ui.post {
            val s = (SystemClock.elapsedRealtime() - t0) / 1000.0
            log.addLast(String.format("%6.1f s  %s", s, line))
            while (log.size > 200) log.removeFirst()
            logText.text = log.joinToString("\n")
            logPanel.post { logPanel.fullScroll(View.FOCUS_DOWN) }
        }
    }

    // every 5 s: does the page answer? (a question to its main thread; no answer: that thread is stuck)
    private val heartbeat = object : Runnable {
        override fun run() {
            val asked = SystemClock.elapsedRealtime()
            web.evaluateJavascript("(function(){var s=document.getElementById('what');return (s?s.textContent:'')+' | isolated '+(self.crossOriginIsolated===true)+' | threads '+(navigator.hardwareConcurrency||0);})()") { v ->
                lastAnswer = SystemClock.elapsedRealtime()
                // (while the program runs the answers are only counted, not written)
                if (!started) note("page: ${v.trim('"')} (answered in ${lastAnswer - asked} ms)")
            }
            ui.postDelayed({
                if (SystemClock.elapsedRealtime() - lastAnswer > 9000) {
                    note("the page does not answer: its main thread is stuck (in the program or the browser)")
                    logPanel.visibility = View.VISIBLE
                }
            }, 4500)
            ui.postDelayed(this, 5000)
        }
    }

    // files the program saves (window.fhDownload of the page sends them in pieces): kept in the cache until Android's
    // "save as" says where; one at a time, the others wait
    private class Saving(val name: String, val mime: String, val file: java.io.File)
    private val savings = java.util.concurrent.ConcurrentHashMap<Int, Saving>()
    private val saveQueue = java.util.ArrayDeque<Saving>()
    private var saveNow: Saving? = null
    private var saveIds = 0
    private val saveAs = registerForActivityResult(ActivityResultContracts.CreateDocument("application/octet-stream")) { uri ->
        val s = saveNow
        saveNow = null
        if (s != null) {
            if (uri != null) {
                try {
                    contentResolver.openOutputStream(uri)?.use { out -> s.file.inputStream().use { it.copyTo(out) } }
                    Toast.makeText(this, "Saved ${s.name}", Toast.LENGTH_SHORT).show()
                } catch (e: Exception) {
                    note("could not save ${s.name}: ${e.message}")
                    Toast.makeText(this, "Could not save ${s.name}", Toast.LENGTH_LONG).show()
                }
            }
            s.file.delete()
        }
        nextSave()
    }

    private fun nextSave() {
        if (saveNow != null) return
        val s = saveQueue.pollFirst() ?: return
        saveNow = s
        saveAs.launch(s.name)
    }

    // the Back key and gesture: first to the program (wasm/app/back.js: it closes what is open, a map tool, a menu, a
    // panel, the page before it); with nothing open the app closes on a second press within 2 seconds
    private var backAt = 0L

    // <input type="file"> of the page: the documents picker of Android
    private val pickFiles = registerForActivityResult(ActivityResultContracts.GetMultipleContents()) { uris ->
        filePick?.onReceiveValue(uris.toTypedArray())
        filePick = null
    }

    @SuppressLint("SetJavaScriptEnabled")
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        // a debug build: the page can be inspected from Chrome on the computer (chrome://inspect, with USB debugging)
        if (applicationInfo.flags and android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE != 0) WebView.setWebContentsDebuggingEnabled(true)
        web = WebView(this)
        logText = TextView(this).apply {
            setTextColor(0xFFE8EEF5.toInt())
            textSize = 10f
            typeface = Typeface.MONOSPACE
            setPadding(24, 16, 24, 16)
            setTextIsSelectable(true)
        }
        logPanel = ScrollView(this).apply {
            setBackgroundColor(0xE6081830.toInt())
            addView(logText)
            visibility = View.GONE
        }
        val root = FrameLayout(this)
        root.addView(web, FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT))
        root.addView(logPanel, FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, (resources.displayMetrics.heightPixels * 0.4).toInt(), Gravity.BOTTOM))
        setContentView(root)
        // Android 15 and later draw the app behind the status bar, the navigation bar and the camera (edge to edge):
        // the page gets the room between them, and above the keyboard when it is open (else it covers what is typed)
        root.setBackgroundColor(0xFFF1F5F9.toInt())     // (the background of the light theme, visualization/ui/fhui.cpp)
        WindowCompat.getInsetsController(window, root).isAppearanceLightStatusBars = true
        ViewCompat.setOnApplyWindowInsetsListener(root) { v, insets ->
            val bars = insets.getInsets(WindowInsetsCompat.Type.systemBars() or WindowInsetsCompat.Type.displayCutout())
            val ime = insets.getInsets(WindowInsetsCompat.Type.ime())
            v.setPadding(bars.left, bars.top, bars.right, maxOf(bars.bottom, ime.bottom))
            WindowInsetsCompat.CONSUMED
        }
        note("FastHazard ${packageManager.getPackageInfo(packageName, 0).versionName}; WebView " +
             (WebViewCompat.getCurrentWebViewPackage(this)?.let { "${it.packageName} ${it.versionName}" } ?: "unknown") +
             "; Android ${android.os.Build.VERSION.RELEASE}; ${Runtime.getRuntime().availableProcessors()} cores")
        // the panel comes up when the program has not started after 20 s
        ui.postDelayed({ if (!started) logPanel.visibility = View.VISIBLE }, 20000)
        ui.postDelayed(heartbeat, 5000)
        web.addJavascriptInterface(object {
            @JavascriptInterface fun started() {
                started = true
                ui.post { logPanel.visibility = View.GONE }
                // a page that answers but whose program draws nothing: the panel comes back when the first frame is
                // not drawn 15 s after the start
                ui.postDelayed({
                    if (!drawn) {
                        note("the first frame is not drawn 15 s after the start")
                        logPanel.visibility = View.VISIBLE
                    }
                }, 15000)
            }
            @JavascriptInterface fun log(line: String) = note(line)
            // the keyboard for a text field of the program (wasm/app/touch.js): the page has given its hidden field the
            // focus during the tap; a WebView does not always open the keyboard by itself for a field focused by a script
            @JavascriptInterface fun keyboard(show: Boolean) {
                ui.post {
                    val ime = WindowCompat.getInsetsController(window, web)
                    if (show) {
                        web.requestFocus()
                        ime.show(WindowInsetsCompat.Type.ime())
                    } else {
                        ime.hide(WindowInsetsCompat.Type.ime())
                    }
                }
            }
            @JavascriptInterface fun saveBegin(name: String, mime: String): Int {
                val id = synchronized(savings) { ++saveIds }
                val dir = java.io.File(cacheDir, "saving").apply { mkdirs() }
                val safe = name.replace(Regex("[^A-Za-z0-9._ -]"), "_").ifEmpty { "fasthazard" }
                savings[id] = Saving(safe, mime, java.io.File(dir, "$id-$safe").apply { delete() })
                return id
            }
            @JavascriptInterface fun saveChunk(id: Int, base64: String) {
                val s = savings[id] ?: return
                java.io.FileOutputStream(s.file, true).use { it.write(Base64.decode(base64, Base64.DEFAULT)) }
            }
            @JavascriptInterface fun saveEnd(id: Int) {
                val s = savings.remove(id) ?: return
                ui.post { saveQueue.addLast(s); nextSave() }
            }
        }, "FastHazardAndroid")

        // the secrets and the saved sign-ins (wasm/app/secure.js): a message channel for the page of the APK alone (its
        // origin, its main frame), so no other page can ask for them
        if (WebViewFeature.isFeatureSupported(WebViewFeature.WEB_MESSAGE_LISTENER)) {
            WebViewCompat.addWebMessageListener(web, "FastHazardSecure", setOf(ORIGIN)) { _, message, origin, mainFrame, reply ->
                if (mainFrame && origin.toString().trimEnd('/') == ORIGIN) secureMessage(message.data, reply)
            }
        } else {
            note("secure messages: not supported by this WebView (the session is kept by the page)")
        }

        // the page may use SharedArrayBuffer (only this origin: the page of the APK itself)
        if (WebViewFeature.isFeatureSupported(WebViewFeature.MULTI_PROFILE) &&
            WebViewFeature.isFeatureSupported(WebViewFeature.CROSS_ORIGIN_ISOLATED_ALLOWLIST)) {
            WebViewCompat.getProfile(web).setCrossOriginIsolatedAllowlist(setOf(ORIGIN))
            note("cross-origin isolated allowlist: set")
        } else {
            note("cross-origin isolated allowlist: not supported by this WebView")
        }

        val loader = WebViewAssetLoader.Builder()
            .setDomain(HOST)
            .addPathHandler("/", IsolatedAssets(this))
            .build()

        web.settings.apply {
            javaScriptEnabled = true
            domStorageEnabled = true
            // nothing of the device is read by the page except what the user picks
            allowFileAccess = false
            allowContentAccess = false
            mediaPlaybackRequiresUserGesture = true
            // (index.html: no service worker, and a message when the WebView can not run threads)
            userAgentString = "$userAgentString FastHazardAndroid/${packageManager.getPackageInfo(packageName, 0).versionName}"
        }

        web.webViewClient = object : WebViewClient() {
            override fun shouldInterceptRequest(view: WebView, request: WebResourceRequest): WebResourceResponse? =
                when {
                    request.url.host != HOST -> null
                    request.url.path == RELAY -> relay(request)
                    else -> loader.shouldInterceptRequest(request.url)
                }

            override fun onPageFinished(view: WebView, url: String) {
                pageLoaded = true
                pendingLink?.let { giveLink(it) }
                pendingLink = null
            }

            override fun onReceivedError(view: WebView, request: WebResourceRequest, error: WebResourceError) {
                note("failed: ${request.url} (${error.description})")
            }

            override fun onReceivedHttpError(view: WebView, request: WebResourceRequest, response: WebResourceResponse) {
                note("HTTP ${response.statusCode}: ${request.url}")
            }

            // the process of the page stopped (a crash, or Android took its memory): say so, and start again
            override fun onRenderProcessGone(view: WebView, detail: RenderProcessGoneDetail): Boolean {
                note(if (detail.didCrash()) "the page's process crashed" else "Android stopped the page's process (memory)")
                ui.post { logPanel.visibility = View.VISIBLE }
                return true
            }

            // links to other sites (documentation, the account website) open in the browser
            override fun shouldOverrideUrlLoading(view: WebView, request: WebResourceRequest): Boolean {
                if (request.url.host == HOST) return false
                startActivity(Intent.createChooser(Intent(Intent.ACTION_VIEW, request.url), getString(R.string.open_with)))
                return true
            }
        }

        web.webChromeClient = object : WebChromeClient() {
            // the console of the page in the log of Android (adb logcat -s FastHazard); a debug build can also be
            // inspected from Chrome on a computer (chrome://inspect, with USB debugging on)
            override fun onConsoleMessage(m: ConsoleMessage): Boolean {
                val src = m.sourceId().substringAfterLast('/')
                val text = "${m.message()}" + (if (src.isNotEmpty()) " ($src:${m.lineNumber()})" else "")
                when (m.messageLevel()) {
                    ConsoleMessage.MessageLevel.ERROR -> note("error: $text")
                    ConsoleMessage.MessageLevel.WARNING -> note("warning: $text")
                    // (also once the program runs: the panel shows them when the page stops answering)
                    else -> note(text)
                }
                return true
            }

            override fun onShowFileChooser(view: WebView, callback: ValueCallback<Array<Uri>>, params: FileChooserParams): Boolean {
                filePick?.onReceiveValue(null)
                filePick = callback
                pickFiles.launch("*/*")
                return true
            }
        }

        onBackPressedDispatcher.addCallback(this, object : OnBackPressedCallback(true) {
            override fun handleOnBackPressed() {
                if (!started) { finish(); return }
                web.evaluateJavascript("window.fhBack ? window.fhBack() : 0") { closed ->
                    if (closed == "1") return@evaluateJavascript
                    val now = SystemClock.elapsedRealtime()
                    if (now - backAt < 2000) { finish(); return@evaluateJavascript }
                    backAt = now
                    Toast.makeText(this@MainActivity, "Press back again to close FastHazard", Toast.LENGTH_SHORT).show()
                }
            }
        })

        if (savedInstanceState == null) pendingLink = linkOf(intent)
        if (savedInstanceState == null) web.loadUrl("$ORIGIN/index.html") else web.restoreState(savedInstanceState)
    }

    // The requests of the program to other sites (map tiles, data, services, signing in): the page asks them on its own
    // site, $RELAY?u=<address> (wasm/fhwebnet.cpp, as wasm/app/index.html says), and the app makes them itself. A page
    // may only read the answers of servers that allow pages (CORS), many do not; the app is no page. The body of a
    // request (a POST) comes in the header X-FH-Body, in base64: Android does not show the app bodies. The answer goes
    // back as it came, with the address after the redirects in X-FH-URL; a server that can not be reached, as a 502.
    private val failedHosts = java.util.Collections.synchronizedSet(HashSet<String>())

    private fun relay(request: WebResourceRequest): WebResourceResponse {
        fun answer(status: Int, reason: String, text: String) =
            WebResourceResponse("text/plain", "utf-8", status, reason, emptyMap(), text.byteInputStream())
        val target = request.url.getQueryParameter("u")
            ?: return answer(400, "Bad Request", "$RELAY needs u=<address>")
        if (!target.startsWith("https://") && !target.startsWith("http://"))
            return answer(400, "Bad Request", "only http and https: $target")
        val host = Uri.parse(target).host ?: ""
        return try {
            val c = java.net.URL(target).openConnection() as java.net.HttpURLConnection
            c.requestMethod = request.method
            c.instanceFollowRedirects = true
            c.connectTimeout = 15000
            c.readTimeout = 60000
            var body: ByteArray? = null
            for ((k, v) in request.requestHeaders) {
                when {
                    k.equals("X-FH-Body", true) -> body = Base64.decode(v, Base64.DEFAULT)
                    // (not passed on: those of the page itself; Accept-Encoding, as HttpURLConnection asks for gzip and
                    // unpacks it only when it is not set; If-..., as a 304 can not be given to WebView)
                    k.equals("Origin", true) || k.equals("Referer", true) || k.startsWith("Sec-", true) ||
                        k.equals("Accept-Encoding", true) || k.equals("Content-Length", true) || k.startsWith("If-", true) -> {}
                    else -> c.setRequestProperty(k, v)
                }
            }
            body?.let { b ->
                c.doOutput = true
                c.setFixedLengthStreamingMode(b.size)
                c.outputStream.use { it.write(b) }
            }
            val code = c.responseCode
            // (the redirects were followed: a 3xx left is one WebView can not take)
            if (code in 300..399) return answer(502, "Bad Gateway", "$target answered $code")
            if (code >= 400 && failedHosts.add("$host $code")) note("HTTP $code: $target")
            val headers = HashMap<String, String>()
            for ((k, v) in c.headerFields) {
                // (the body comes unpacked when HttpURLConnection asked for gzip itself: its length and encoding no more)
                if (k == null || v.isNullOrEmpty() || k.equals("Content-Encoding", true) ||
                    k.equals("Content-Length", true) || k.equals("Transfer-Encoding", true)) continue
                headers[k] = v.joinToString(", ")
            }
            headers["X-FH-URL"] = c.url.toString()
            val type = c.contentType ?: "application/octet-stream"
            val stream = (if (code >= 400) c.errorStream else c.inputStream) ?: java.io.ByteArrayInputStream(ByteArray(0))
            WebResourceResponse(type.substringBefore(';').trim(), type.substringAfter("charset=", "").trim().ifEmpty { null },
                code, c.responseMessage?.ifEmpty { null } ?: "Status $code", headers, stream)
        } catch (e: Exception) {
            // (no network, a name that does not resolve, a timeout)
            if (failedHosts.add(host)) note("could not reach $host: ${e.javaClass.simpleName} ${e.message ?: ""}")
            answer(502, "Bad Gateway", "could not reach $host: ${e.message ?: e.javaClass.simpleName}")
        }
    }

    // the app is open already and gets a link (launchMode singleTask)
    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        val link = linkOf(intent) ?: return
        if (pageLoaded) giveLink(link) else pendingLink = link
    }

    // a link of the website for the program: fasthazard://open?..., at most 100 kB (the program checks it again)
    private fun linkOf(i: Intent?): String? {
        if (i?.action != Intent.ACTION_VIEW) return null
        val uri = i.data ?: return null
        if (uri.scheme != "fasthazard") return null
        return uri.toString().takeIf { it.length <= 100000 }
    }

    // to the page, as a quoted string of JavaScript (wasm/app/links.js waits for the program)
    private fun giveLink(link: String) {
        web.evaluateJavascript("window.fhOpenLink && window.fhOpenLink(${JSONObject.quote(link)})", null)
    }

    // a message of the page on its secure channel (secure.js): {op, seq, ...}; the answer carries the same seq
    private fun secureMessage(text: String?, reply: JavaScriptReplyProxy) {
        val m = try { JSONObject(text ?: return) } catch (e: Exception) { return }
        val seq = m.optInt("seq", 0)
        fun answer(o: JSONObject) = reply.postMessage(o.put("seq", seq).toString())
        when (m.optString("op")) {
            "secrets" -> answer(JSONObject().put("secrets", JSONObject(secrets.all())))
            "secret-store" -> secrets.put(m.optString("name"), m.optString("value"))
            "secret-erase" -> secrets.remove(m.optString("name"))
            // a saved sign-in: the password manager of the device shows its own choice (or nothing when it has none)
            "password-get" -> lifecycleScope.launch {
                try {
                    val r = credentials.getCredential(this@MainActivity, GetCredentialRequest(listOf(GetPasswordOption())))
                    val c = r.credential
                    if (c is PasswordCredential) answer(JSONObject().put("id", c.id).put("password", c.password))
                    else answer(JSONObject())
                } catch (e: NoCredentialException) {
                    answer(JSONObject())
                } catch (e: GetCredentialCancellationException) {
                    answer(JSONObject())
                } catch (e: GetCredentialException) {
                    answer(JSONObject().put("error", e.errorMessage?.toString() ?: e.type))
                }
            }
            // after a sign-in: the password manager asks the user whether to save it
            "password-save" -> lifecycleScope.launch {
                try {
                    credentials.createCredential(this@MainActivity, CreatePasswordRequest(m.optString("id"), m.optString("password")))
                    answer(JSONObject())
                } catch (e: CreateCredentialCancellationException) {
                    answer(JSONObject())
                } catch (e: CreateCredentialException) {
                    answer(JSONObject().put("error", e.errorMessage?.toString() ?: e.type))
                }
            }
        }
    }

    override fun onSaveInstanceState(outState: Bundle) {
        super.onSaveInstanceState(outState)
        web.saveState(outState)
    }

    override fun onPause() {
        super.onPause()
        web.onPause()
    }

    override fun onResume() {
        super.onResume()
        web.onResume()
    }

    override fun onDestroy() {
        ui.removeCallbacksAndMessages(null)
        web.destroy()
        super.onDestroy()
    }

    // the start log at any time: the volume-down key shows and hides it
    override fun onKeyDown(keyCode: Int, event: KeyEvent?): Boolean {
        if (keyCode == KeyEvent.KEYCODE_VOLUME_DOWN) {
            logPanel.visibility = if (logPanel.visibility == View.VISIBLE) View.GONE else View.VISIBLE
            return true
        }
        return super.onKeyDown(keyCode, event)
    }
}

/**
 * The files of the web build from the assets, with the headers of a cross-origin isolated page and the types the
 * page needs (application/wasm for the streaming compile of the program).
 */
class IsolatedAssets(activity: ComponentActivity) : WebViewAssetLoader.PathHandler {
    private val assets = WebViewAssetLoader.AssetsPathHandler(activity)

    override fun handle(path: String): WebResourceResponse? {
        val file = if (path.isEmpty() || path.endsWith("/")) path + "index.html" else path
        val r = assets.handle(file) ?: return null
        when {
            file.endsWith(".wasm") -> r.mimeType = "application/wasm"
            file.endsWith(".js") || file.endsWith(".mjs") -> r.mimeType = "text/javascript"
            file.endsWith(".data") -> r.mimeType = "application/octet-stream"
        }
        r.responseHeaders = mapOf(
            "Document-Isolation-Policy" to "isolate-and-require-corp",
            "Cross-Origin-Opener-Policy" to "same-origin",
            "Cross-Origin-Embedder-Policy" to "require-corp",
            "Cross-Origin-Resource-Policy" to "same-origin",
            "Cache-Control" to "no-cache",
        )
        return r
    }
}
