package pl.gnss.app

import android.Manifest
import android.app.Activity
import android.content.pm.PackageManager
import android.graphics.Typeface
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import android.widget.Toast

/** Single screen: start/stop recording, export RINEX, live status. The UI is built in code (no resources). */
class MainActivity : Activity() {
    private lateinit var recorder: GnssRecorder
    private lateinit var text: TextView
    private val ui = Handler(Looper.getMainLooper())
    private val refresh = object : Runnable {
        override fun run() {
            text.text = recorder.status()
            ui.postDelayed(this, 1000)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        recorder = GnssRecorder(applicationContext)

        val start = Button(this).apply { this.text = "Start" }
        val stop = Button(this).apply { this.text = "Stop" }
        val export = Button(this).apply { this.text = "Export RINEX" }
        val buttons = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            listOf(start, stop, export).forEach { addView(it, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)) }
        }
        text = TextView(this).apply {
            typeface = Typeface.MONOSPACE
            textSize = 12f
            setPadding(16, 16, 16, 16)
            this.text = "Grant the location permission, then press Start.\nRaw GNSS measurements need a phone that supports them and Location switched on."
        }
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            addView(buttons)
            addView(ScrollView(this@MainActivity).apply { addView(text) })
        }
        setContentView(root)

        start.setOnClickListener {
            if (checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED) {
                recorder.start()
            } else {
                requestPermissions(arrayOf(Manifest.permission.ACCESS_FINE_LOCATION), REQ_LOCATION)
            }
        }
        stop.setOnClickListener { recorder.stop() }
        export.setOnClickListener {
            val files = recorder.exportRinex()
            Toast.makeText(
                this,
                if (files.isEmpty()) "Nothing to export yet" else "Written to ${recorder.outputDir}:\n" + files.joinToString("\n") { it.name },
                Toast.LENGTH_LONG,
            ).show()
        }
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (requestCode == REQ_LOCATION && grantResults.firstOrNull() == PackageManager.PERMISSION_GRANTED) recorder.start()
    }

    override fun onResume() {
        super.onResume()
        ui.post(refresh)
    }

    override fun onPause() {
        ui.removeCallbacks(refresh)
        super.onPause()
    }

    override fun onDestroy() {
        if (isFinishing) recorder.shutdown()
        super.onDestroy()
    }

    private companion object {
        const val REQ_LOCATION = 1
    }
}
