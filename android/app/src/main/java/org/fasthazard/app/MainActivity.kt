package org.fasthazard.app

import android.annotation.SuppressLint
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.util.Log
import android.webkit.ConsoleMessage
import android.webkit.ValueCallback
import android.webkit.WebChromeClient
import android.webkit.WebResourceRequest
import android.webkit.WebResourceResponse
import android.webkit.WebView
import android.webkit.WebViewClient
import androidx.activity.ComponentActivity
import androidx.activity.OnBackPressedCallback
import androidx.activity.result.contract.ActivityResultContracts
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

    // <input type="file"> of the page: the documents picker of Android
    private val pickFiles = registerForActivityResult(ActivityResultContracts.GetMultipleContents()) { uris ->
        filePick?.onReceiveValue(uris.toTypedArray())
        filePick = null
    }

    @SuppressLint("SetJavaScriptEnabled")
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        web = WebView(this)
        setContentView(web)

        // the page may use SharedArrayBuffer (only this origin: the page of the APK itself)
        if (WebViewFeature.isFeatureSupported(WebViewFeature.MULTI_PROFILE) &&
            WebViewFeature.isFeatureSupported(WebViewFeature.CROSS_ORIGIN_ISOLATED_ALLOWLIST)) {
            WebViewCompat.getProfile(web).setCrossOriginIsolatedAllowlist(setOf(ORIGIN))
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
                val text = "${m.message()} (${m.sourceId()}:${m.lineNumber()})"
                when (m.messageLevel()) {
                    ConsoleMessage.MessageLevel.ERROR -> Log.e("FastHazard", text)
                    ConsoleMessage.MessageLevel.WARNING -> Log.w("FastHazard", text)
                    else -> Log.i("FastHazard", text)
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
        web.destroy()
        super.onDestroy()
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
