package org.fasthazard.app

import android.content.Context
import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import android.util.Base64
import android.util.Log
import java.security.KeyStore
import javax.crypto.Cipher
import javax.crypto.KeyGenerator
import javax.crypto.SecretKey
import javax.crypto.spec.GCMParameterSpec

/**
 * The secrets of the program (the remembered session of the account, util/platform/fhsecretstore.h), encrypted with a
 * key of the Android Keystore: the key never leaves the device (in its secure hardware where there is one), so the
 * stored values are of no use elsewhere. They are not in backups (android:allowBackup="false"), and go with the app
 * when it is removed; the sign-in itself can be kept by the password manager of the device (MainActivity, Credential
 * Manager).
 */
class SecretStore(context: Context) {

    companion object {
        private const val ALIAS = "fasthazard-secrets"
        private const val TAG = "FastHazard"
        private const val IV_BYTES = 12
    }

    private val prefs = context.getSharedPreferences("fh_secrets", Context.MODE_PRIVATE)

    private fun key(): SecretKey {
        val ks = KeyStore.getInstance("AndroidKeyStore").apply { load(null) }
        (ks.getKey(ALIAS, null) as SecretKey?)?.let { return it }
        val gen = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore")
        gen.init(
            KeyGenParameterSpec.Builder(ALIAS, KeyProperties.PURPOSE_ENCRYPT or KeyProperties.PURPOSE_DECRYPT)
                .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
                .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
                .setKeySize(256)
                .build()
        )
        return gen.generateKey()
    }

    @Synchronized
    fun put(name: String, value: String) {
        try {
            val c = Cipher.getInstance("AES/GCM/NoPadding")
            c.init(Cipher.ENCRYPT_MODE, key())
            val sealed = c.iv + c.doFinal(value.toByteArray(Charsets.UTF_8))
            prefs.edit().putString(name, Base64.encodeToString(sealed, Base64.NO_WRAP)).apply()
        } catch (e: Exception) {
            Log.w(TAG, "a secret could not be stored: ${e.javaClass.simpleName}")
        }
    }

    @Synchronized
    fun remove(name: String) {
        prefs.edit().remove(name).apply()
    }

    // every secret that can be read; one that can not (the key changed, the value is damaged) is removed
    @Synchronized
    fun all(): Map<String, String> {
        val out = HashMap<String, String>()
        val bad = ArrayList<String>()
        for ((name, v) in prefs.all) {
            val text = v as? String ?: continue
            try {
                val sealed = Base64.decode(text, Base64.NO_WRAP)
                val c = Cipher.getInstance("AES/GCM/NoPadding")
                c.init(Cipher.DECRYPT_MODE, key(), GCMParameterSpec(128, sealed, 0, IV_BYTES))
                out[name] = String(c.doFinal(sealed, IV_BYTES, sealed.size - IV_BYTES), Charsets.UTF_8)
            } catch (e: Exception) {
                bad.add(name)
            }
        }
        if (bad.isNotEmpty()) {
            val e = prefs.edit()
            bad.forEach { e.remove(it) }
            e.apply()
        }
        return out
    }
}
