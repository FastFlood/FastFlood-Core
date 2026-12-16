package org.fasthazard.app

import android.annotation.SuppressLint
import android.content.Intent
import android.graphics.Typeface
import android.net.Uri
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.util.Log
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
    }

    private lateinit var web: WebView
    private var filePick: ValueCallback<Array<Uri>>? = null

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

    // <input type="file"> of the page: the documents picker of Android
    private val pickFiles = registerForActivityResult(ActivityResultContracts.GetMultipleContents()) { uris ->
        filePick?.onReceiveValue(uris.toTypedArray())
        filePick = null
    }

    @SuppressLint("SetJavaScriptEnabled")
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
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
        }, "FastHazardAndroid")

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
                loader.shouldInterceptRequest(request.url)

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
                if (web.canGoBack()) web.goBack() else finish()
            }
        })

        if (savedInstanceState == null) web.loadUrl("$ORIGIN/index.html") else web.restoreState(savedInstanceState)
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
