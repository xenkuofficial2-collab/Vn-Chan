package dev.nyanroid

import android.app.Activity
import android.app.AlertDialog
import android.net.Uri
import android.os.Build
import android.os.Environment
import android.provider.Settings
import android.content.Intent
import android.os.Bundle
import android.os.Handler
import android.os.HandlerThread
import android.view.MotionEvent
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.WindowManager
import android.widget.FrameLayout
import android.widget.Toast
import android.widget.TextView
import android.view.Gravity
import android.graphics.Color
import java.util.concurrent.ConcurrentLinkedQueue
import org.json.JSONObject
import org.yuris.kernel.NativeHost
import java.io.File

/** Dedicated YU-RIS session. JNI session calls must stay on this one thread. */
class YurisActivity : Activity(), SurfaceHolder.Callback {
    private lateinit var surface: SurfaceView
    private lateinit var worker: HandlerThread
    private lateinit var handler: Handler
    @Volatile private var running = false
    @Volatile private var surfaceReady = false
    private var initialized = false
    private var pendingRoot: File? = null
    private var folderUri: Uri? = null
    private var permissionPrompted = false
    private var rootPreparationStarted = false
    private var statusView: TextView? = null
    private val inputQueue = ConcurrentLinkedQueue<TouchInput>()
    private data class TouchInput(val action: Int, val x: Float, val y: Float)

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        surface = SurfaceView(this)
        surface.holder.addCallback(this)
        val layout = FrameLayout(this)
        layout.addView(surface)
        statusView = TextView(this).apply {
            setTextColor(Color.WHITE)
            setBackgroundColor(0x99000000.toInt())
            textSize = 13f
            setPadding(12, 8, 12, 8)
            gravity = Gravity.TOP or Gravity.START
            visibility = android.view.View.GONE
        }
        layout.addView(statusView)
        setContentView(layout)
        worker = HandlerThread("yuris-session").also { it.start() }
        handler = Handler(worker.looper)

        val rawUri = intent.getStringExtra(EXTRA_FOLDER)
        if (rawUri.isNullOrBlank()) { finish(); return }
        folderUri = Uri.parse(rawUri)
        prepareOriginalFolder()

    }

    private fun prepareOriginalFolder() {
        if (rootPreparationStarted || isFinishing || isDestroyed) return
        val uri = folderUri ?: return
        val direct = SafFolder(contentResolver, uri).sharedStoragePath()
        if (direct == null) {
            showFolderError("This folder is not in Android shared storage. Move it to Internal storage (for example, Download) and add it again.")
            return
        }
        if (Build.VERSION.SDK_INT >= 30 && !Environment.isExternalStorageManager()) {
            if (!permissionPrompted) {
                permissionPrompted = true
                AlertDialog.Builder(this)
                    .setTitle("Allow access to shared storage")
                    .setMessage("YU-RIS needs access to read the game folder directly. This avoids copying the entire game into Nyanroid's private storage.")
                    .setPositiveButton("Grant access") { _, _ ->
                        try {
                            startActivity(Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, Uri.parse("package:" + packageName)))
                        } catch (_: Exception) {
                            startActivity(Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION))
                        }
                    }
                    .setNegativeButton("Cancel") { _, _ -> finish() }
                    .setOnCancelListener { finish() }
                    .show()
            }
            return
        }
        rootPreparationStarted = true
        Thread({
            try {
                if (!direct.isDirectory || !direct.canRead()) throw java.io.IOException("Android cannot read the selected folder")
                val probe = JSONObject(NativeHost.nativeProbeGameRoot(direct.absolutePath))
                if (!probe.optBoolean("ok")) throw IllegalArgumentException(probe.optString("reason", "YU-RIS does not recognize this folder"))
                // Remove the duplicate staged by earlier builds, but keep save data.
                val oldParent = File(filesDir, "yuris")
                val oldRoot = File(oldParent, Integer.toHexString(uri.toString().hashCode()))
                oldRoot.deleteRecursively()
                File(oldParent, oldRoot.name + ".ready").deleteRecursively()
                File(oldParent, oldRoot.name + ".tmp").deleteRecursively()
                runOnUiThread {
                    if (isFinishing || isDestroyed) return@runOnUiThread
                    pendingRoot = direct
                    startWhenReady()
                }
            } catch (error: Exception) {
                rootPreparationStarted = false
                showFolderError(error.message ?: error.javaClass.simpleName)
            }
        }, "yuris-folder-check").start()
    }

    private fun showFolderError(message: String) {
        runOnUiThread {
            if (!isFinishing && !isDestroyed) AlertDialog.Builder(this)
                .setTitle("YU-RIS could not open this folder")
                .setMessage(message)
                .setPositiveButton(android.R.string.ok) { _, _ -> finish() }
                .setOnCancelListener { finish() }.show()
        }
    }

    /**
     * YU-RIS does not bundle a font. Android system enumeration can find
     * installed faces, but the game's default MS Gothic family is usually
     * absent on Android. Inject a Japanese-capable system font as host default.
     */
    private fun systemTextFont(): File? {
        val roots = listOf(File("/system/fonts"), File("/product/fonts"))
        // Match MS Gothic-style metrics: Latin glyphs are half-width,
        // while Japanese glyphs are full-width. A Latin monospaced font
        // makes every ASCII character too wide and wraps words prematurely.
        val names = listOf(
            "NotoSansCJK-Regular.ttc",
            "NotoSansJP-Regular.otf",
            "NotoSansCJKjp-Regular.otf",
            "DroidSansFallbackFull.ttf",
            "DroidSansFallback.ttf",
            "NotoSans-Regular.ttf",
            "Roboto-Regular.ttf"
        )
        for (root in roots) {
            for (name in names) {
                val candidate = File(root, name)
                if (candidate.isFile && candidate.canRead() && candidate.length() > 1024) {
                    return candidate
                }
            }
        }
        return null
    }

    private fun startWhenReady() {
        val root = pendingRoot ?: return
        if (!surfaceReady || initialized) return
        handler.post {
            try {
                val contextStatus = NativeHost.nativeInitAndroidContext(applicationContext)
                if (contextStatus != 0) throw IllegalStateException("Android audio context initialization failed: " + contextStatus)
                val saveRoot = File(filesDir, "yuris-saves/" + root.name)
                if (!saveRoot.exists() && !saveRoot.mkdirs()) throw java.io.IOException("Cannot create save directory")
                val config = JSONObject().apply {
                    put("data_root", root.absolutePath)
                    put("save_root", saveRoot.absolutePath)
                    put("entry", "SYSTEM_START")
                    // Provide an installed Japanese font as YU-RIS host default.
                    systemTextFont()?.let { put("font_file", it.absolutePath) }
                    // GPU rendering presents straight to SurfaceView. The old "soft"
                    // path copied every frame through CPU pixels and a Bitmap.
                    put("backend", "wgpu")
                    put("audio", true)
                    // The story can request a different face from the title. Enable
                    // per-glyph fallback and diagnostics while validating this device.
                    put("font_fallback", true)
                    // Disable per-glyph diagnostics in normal playback.
                    put("log_level", "warn")
                }.toString()
                val result = NativeHost.nativeInitJson(config)
                if (!result.startsWith("OK")) throw IllegalStateException(result)
                val attached = NativeHost.nativeAttachSurface(surface.holder.surface)
                if (attached != 0) throw IllegalStateException(
                    "GPU surface setup failed ($attached): " + NativeHost.nativeStatus())
                NativeHost.nativeResizeSurface(surface.width.coerceAtLeast(1), surface.height.coerceAtLeast(1))
                initialized = true
                running = true
                renderLoop()
            } catch (error: Exception) {
                runOnUiThread {
                    Toast.makeText(this, "YU-RIS startup failed: " + error.message, Toast.LENGTH_LONG).show()
                    finish()
                }
            }
        }
    }

    private fun renderLoop() {
        var lastDiagnostic = 0L
        while (running && surfaceReady) {
            val frameStart = android.os.SystemClock.elapsedRealtime()
            // Coalesce move events so a slow frame cannot accumulate an unbounded
            // touch backlog. All native engine calls stay on this thread.
            var latestMove: TouchInput? = null
            // Keep button edges on separate engine ticks. If DOWN and UP are
            // drained before one nativeTick(), the engine only sees "released"
            // and a tap is lost (users then need many repeated taps).
            while (true) {
                val input = inputQueue.poll() ?: break
                if (input.action == MotionEvent.ACTION_MOVE) {
                    latestMove = input
                    continue
                }
                latestMove?.let { sendTouch(it) }
                sendTouch(input)
                latestMove = null
                break
            }
            latestMove?.let { sendTouch(it) }

            val status = NativeHost.nativeTick()
            if (status != 0) {
                running = false
                runOnUiThread {
                    if (!isFinishing && !isDestroyed) {
                        if (status != 1 && status != 4) Toast.makeText(this, "YU-RIS stopped (status " + status + ")", Toast.LENGTH_LONG).show()
                        finish()
                    }
                }
                return
            }

            // The GPU presenter owns the window: no per-frame CPU readback/Bitmap upload.
            val now = android.os.SystemClock.elapsedRealtime()
            if (now - lastDiagnostic >= 5000) {
                lastDiagnostic = now
                val diagnostic = runCatching { NativeHost.nativeStatus() }.getOrDefault("")
                android.util.Log.i("NyanroidYU", diagnostic)
            }
            val elapsed = android.os.SystemClock.elapsedRealtime() - frameStart
            if (elapsed < 16) Thread.sleep(16 - elapsed)
        }
    }

    private fun sendTouch(input: TouchInput) {
        val size = NativeHost.nativeFrameSize()
        val width = size.getOrNull(0) ?: 0
        val height = size.getOrNull(1) ?: 0
        if (width <= 0 || height <= 0) return
        val scale = minOf(surface.width.toFloat() / width, surface.height.toFloat() / height)
        if (scale <= 0f) return
        val offsetX = (surface.width - width * scale) / 2f
        val offsetY = (surface.height - height * scale) / 2f
        val px = ((input.x - offsetX) / scale).toInt().coerceIn(0, width - 1)
        val py = ((input.y - offsetY) / scale).toInt().coerceIn(0, height - 1)
        NativeHost.nativeSetCursor(px, py)
        if (input.action == MotionEvent.ACTION_DOWN) NativeHost.nativeSetInput("MOUSE_L", true)
        if (input.action == MotionEvent.ACTION_UP || input.action == MotionEvent.ACTION_CANCEL) {
            NativeHost.nativeSetInput("MOUSE_L", false)
        }
    }

    override fun surfaceCreated(holder: SurfaceHolder) {
        surfaceReady = true
        startWhenReady()
    }
    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
        if (initialized) handler.post {
            NativeHost.nativeResizeSurface(width.coerceAtLeast(1), height.coerceAtLeast(1))
        }
    }
    override fun surfaceDestroyed(holder: SurfaceHolder) {
        surfaceReady = false
        running = false
        inputQueue.clear()
        if (initialized) handler.post { NativeHost.nativeSuspend() }
    }

    // dispatchTouchEvent coordinates are Activity-local; convert raw screen
    // coordinates to SurfaceView-local coordinates before viewport scaling.
    private fun touchAtSurface(event: MotionEvent, action: Int): TouchInput {
        val location = IntArray(2)
        surface.getLocationOnScreen(location)
        return TouchInput(action, event.rawX - location[0], event.rawY - location[1])
    }

    override fun dispatchTouchEvent(event: MotionEvent): Boolean {
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                inputQueue.clear()
                inputQueue.offer(touchAtSurface(event, MotionEvent.ACTION_DOWN))
                return true
            }
            MotionEvent.ACTION_MOVE -> {
                inputQueue.offer(touchAtSurface(event, MotionEvent.ACTION_MOVE))
                return true
            }
            MotionEvent.ACTION_UP -> {
                inputQueue.offer(touchAtSurface(event, MotionEvent.ACTION_UP))
                return true
            }
            MotionEvent.ACTION_CANCEL -> {
                inputQueue.offer(touchAtSurface(event, MotionEvent.ACTION_CANCEL))
                return true
            }
            else -> return true
        }
    }
    override fun onPause() {
        super.onPause()
        running = false
        if (initialized) handler.post { NativeHost.nativeSuspend() }
    }
    override fun onResume() {
        super.onResume()
        prepareOriginalFolder()
        if (initialized && surfaceReady) handler.post {
            NativeHost.nativeResume()
            running = true
            renderLoop()
        }
    }
    override fun onDestroy() {
        running = false
        inputQueue.clear()
        if (::handler.isInitialized && initialized) handler.post { NativeHost.nativeShutdown() }
        if (::worker.isInitialized) worker.quitSafely()
        super.onDestroy()
    }

    companion object { const val EXTRA_FOLDER = "yuris_folder" }
}
