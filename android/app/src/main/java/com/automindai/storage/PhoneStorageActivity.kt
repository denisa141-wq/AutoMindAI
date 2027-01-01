package com.automindai.storage

import android.annotation.SuppressLint
import androidx.core.net.toUri
import com.automindai.R
import android.app.Activity
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.view.ViewGroup
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView
import java.io.IOException

/** In-app phone storage setup. No separate storage application is required. */
class PhoneStorageActivity : Activity() {
    private lateinit var status: TextView
    private lateinit var chooseButton: Button
    private var manager: PhoneStorageManager? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(24, 24, 24, 24)
            setBackgroundColor(0xff101722.toInt())
        }
        setContentView(root)
        root.addView(TextView(this).apply {
            text = getString(R.string.phone_storage_activity_71)
            textSize = 22f
            setTextColor(0xffffffff.toInt())
        }, params())
        root.addView(TextView(this).apply {
            text = getString(R.string.phone_storage_activity_70)
            textSize = 14f
            setTextColor(0xffc7d2df.toInt())
        }, params())
        chooseButton = Button(this).apply {
            text = "Выбрать папку на телефоне"
            setOnClickListener { choosePhoneFolder() }
        }
        root.addView(chooseButton, params())
        status = TextView(this).apply {
            textSize = 14f
            setTextColor(0xff91c7ff.toInt())
        }
        root.addView(status, params())
        findSavedStorage()
    }

    private fun choosePhoneFolder() {
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT_TREE).apply {
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or
                Intent.FLAG_GRANT_WRITE_URI_PERMISSION or
                Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION)
        }
        @Suppress("DEPRECATION")
        startActivityForResult(intent, REQUEST_PHONE_FOLDER)
    }

    @Deprecated("Uses the platform SAF picker for compatibility with the existing Activity base class")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode != REQUEST_PHONE_FOLDER || resultCode != RESULT_OK) return
        val uri = data?.data ?: return
        try {
            val grantedFlags = data.flags
            if (grantedFlags and Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION == 0) {
                throw SecurityException("Поставщик папки не выдал постоянное разрешение")
            }
            val readGranted = grantedFlags and Intent.FLAG_GRANT_READ_URI_PERMISSION != 0
            val writeGranted = grantedFlags and Intent.FLAG_GRANT_WRITE_URI_PERMISSION != 0
            when {
                readGranted && writeGranted -> contentResolver.takePersistableUriPermission(
                    uri,
                    Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_WRITE_URI_PERMISSION
                )
                readGranted -> contentResolver.takePersistableUriPermission(
                    uri,
                    Intent.FLAG_GRANT_READ_URI_PERMISSION
                )
                writeGranted -> contentResolver.takePersistableUriPermission(
                    uri,
                    Intent.FLAG_GRANT_WRITE_URI_PERMISSION
                )
                else -> throw SecurityException("Поставщик папки не выдал разрешение на чтение или запись")
            }
            val preferences = getSharedPreferences(PhoneStorageManager.PREFERENCES, MODE_PRIVATE)
            // commit() result is checked; KTX edit() would discard it.
            @SuppressLint("UseKtx")
            check(preferences.edit().putString(PhoneStorageManager.KEY_TREE_URI, uri.toString()).commit()) {
                "Не удалось сохранить разрешение на папку"
            }
            attachStorage(uri)
        } catch (problem: Exception) {
            status.text = getString(R.string.phone_storage_activity_69, problem.message.orEmpty())
        }
    }

    private fun findSavedStorage() {
        val raw = getSharedPreferences(PhoneStorageManager.PREFERENCES, MODE_PRIVATE)
            .getString(PhoneStorageManager.KEY_TREE_URI, null)
        if (raw.isNullOrBlank()) {
            status.text = "Хранилище ещё не настроено. Выбери папку общей памяти."
            return
        }
        val uri = runCatching { raw.toUri() }.getOrNull()
        if (uri == null) {
            status.text = "Сохранённый адрес папки повреждён. Выбери папку заново."
            return
        }
        runCatching { attachStorage(uri) }.onFailure { problem ->
            status.text = getString(R.string.phone_storage_activity_68, problem.message.orEmpty())
        }
    }

    private fun attachStorage(uri: Uri) {
        val candidate = PhoneStorageManager(this, uri)
        if (!candidate.isAvailable()) throw IOException("Папка недоступна для записи")
        val created = candidate.createStructure()
        val failed = created.filterValues { !it }.keys
        if (failed.isNotEmpty()) throw IOException("Не удалось создать папки: " + failed.joinToString())
        manager = candidate
        status.text = getString(R.string.phone_storage_activity_67, candidate.listTopLevel().joinToString(", "))
        chooseButton.text = getString(R.string.phone_storage_activity_66)
    }

    private fun params() = LinearLayout.LayoutParams(
        ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT
    ).apply { bottomMargin = 16 }

    companion object {
        private const val REQUEST_PHONE_FOLDER = 7301
        const val PREFERENCES = PhoneStorageManager.PREFERENCES
        fun savedTreeUri(activity: Activity): Uri? {
            val value = activity.getSharedPreferences(PhoneStorageManager.PREFERENCES, MODE_PRIVATE)
                .getString(PhoneStorageManager.KEY_TREE_URI, null) ?: return null
            return runCatching { value.toUri() }.getOrNull()
        }
    }
}
