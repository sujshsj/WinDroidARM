package org.windroid.arm.vm

import android.content.Context
import android.net.Uri
import android.provider.OpenableColumns
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import org.windroid.arm.nativecore.NativeBridge
import org.windroid.arm.nativecore.NativeJsonParser
import org.windroid.arm.nativecore.UefiFirmwareSnapshot
import org.windroid.arm.nativecore.VirtualDiskSnapshot
import java.io.File
import java.io.FileOutputStream

/**
 * Manages app-private virtual disk images, user-supplied legitimate ARM64 UEFI firmware volumes,
 * and per-VM NVRAM VARS copies. Never downloads pirated firmware or proprietary blobs.
 */
class VmWorkspaceManager(private val context: Context) {
    private val baseDir: File by lazy {
        context.getExternalFilesDir(null) ?: context.filesDir
    }
    private val disksDir: File by lazy { File(baseDir, "disks").apply { mkdirs() } }
    private val firmwareDir: File by lazy { File(baseDir, "firmware").apply { mkdirs() } }

    fun findExistingDisk(): VirtualDiskSnapshot? {
        val file = disksDir.listFiles()?.firstOrNull {
            val n = it.name.lowercase()
            n.endsWith(".img") || n.endsWith(".raw") || n.endsWith(".qcow2")
        } ?: return null
        if (!NativeBridge.isLoaded) return VirtualDiskSnapshot(path = file.absolutePath, fileSizeBytes = file.length())
        return runCatching {
            NativeJsonParser.parseVirtualDisk(NativeBridge.nativeInspectVirtualDisk(file.absolutePath))
        }.getOrNull()
    }

    fun findExistingUefiCode(): UefiFirmwareSnapshot? {
        val file = firmwareDir.listFiles()?.firstOrNull {
            val n = it.name.lowercase()
            (n.endsWith(".fd") || n.endsWith(".bin")) && !n.contains("vars") && !n.contains("nvram")
        } ?: return null
        if (!NativeBridge.isLoaded) return UefiFirmwareSnapshot(path = file.absolutePath, fileSizeBytes = file.length())
        return runCatching {
            NativeJsonParser.parseUefiFirmware(NativeBridge.nativeInspectUefiFirmware(file.absolutePath, false))
        }.getOrNull()
    }

    fun findExistingUefiVars(): UefiFirmwareSnapshot? {
        val file = firmwareDir.listFiles()?.firstOrNull {
            val n = it.name.lowercase()
            (n.endsWith(".fd") || n.endsWith(".bin")) && (n.contains("vars") || n.contains("nvram"))
        } ?: return null
        if (!NativeBridge.isLoaded) return UefiFirmwareSnapshot(path = file.absolutePath, fileSizeBytes = file.length())
        return runCatching {
            NativeJsonParser.parseUefiFirmware(NativeBridge.nativeInspectUefiFirmware(file.absolutePath, false))
        }.getOrNull()
    }

    suspend fun createSparseGptDisk(sizeGb: Long, name: String = "win11-arm64-gpt.img"): VirtualDiskSnapshot =
        withContext(Dispatchers.IO) {
            if (!NativeBridge.isLoaded) {
                return@withContext VirtualDiskSnapshot(error = "Native library not loaded.")
            }
            val safeName = name.replace(Regex("[^A-Za-z0-9._-]"), "_")
            val dest = File(disksDir, safeName)
            val raw = NativeBridge.nativeCreateVirtualDisk(dest.absolutePath, sizeGb, true)
            runCatching { NativeJsonParser.parseVirtualDisk(raw) }
                .getOrElse { VirtualDiskSnapshot(error = "Failed parsing native disk result: ${it.message}") }
        }

    suspend fun validateGptDisk(diskPath: String): org.windroid.arm.nativecore.GptValidationSnapshot =
        withContext(Dispatchers.IO) {
            if (!NativeBridge.isLoaded) {
                return@withContext org.windroid.arm.nativecore.GptValidationSnapshot(
                    path = diskPath,
                    summary = "Native library not loaded.",
                    errors = listOf("Native library not loaded.")
                )
            }
            val raw = NativeBridge.nativeValidateVirtualDisk(diskPath)
            runCatching { NativeJsonParser.parseGptValidation(raw) }
                .getOrElse {
                    org.windroid.arm.nativecore.GptValidationSnapshot(
                        path = diskPath,
                        summary = "Failed parsing GPT validation: ${it.message}",
                        errors = listOf(it.message ?: "Parse error")
                    )
                }
        }

    suspend fun importFirmware(uri: Uri, isVarsTemplate: Boolean): UefiFirmwareSnapshot =
        withContext(Dispatchers.IO) {
            val displayName = resolveDisplayName(uri)
            val safeBase = displayName.replace(Regex("[^A-Za-z0-9._-]"), "_")
            val targetName = when {
                isVarsTemplate && !safeBase.lowercase().contains("vars") -> "vm_vars_$safeBase"
                !isVarsTemplate && safeBase.lowercase().contains("vars") -> "uefi_code_$safeBase"
                else -> safeBase
            }
            val dest = File(firmwareDir, targetName)
            try {
                context.contentResolver.openInputStream(uri)?.use { input ->
                    FileOutputStream(dest).use { out ->
                        input.copyTo(out, bufferSize = 256 * 1024)
                    }
                } ?: return@withContext UefiFirmwareSnapshot(error = "Could not open firmware stream.")

                if (dest.length() > MAX_FIRMWARE_BYTES) {
                    dest.delete()
                    return@withContext UefiFirmwareSnapshot(error = "Firmware file exceeds 128 MiB limit.")
                }

                if (!NativeBridge.isLoaded) {
                    return@withContext UefiFirmwareSnapshot(path = dest.absolutePath, fileSizeBytes = dest.length())
                }
                val parsed = NativeJsonParser.parseUefiFirmware(
                    NativeBridge.nativeInspectUefiFirmware(dest.absolutePath, true)
                )
                if (!parsed.hasFirmwareVolumeHeader || !parsed.headerChecksumValid) {
                    return@withContext parsed.copy(error = parsed.note)
                }
                if (isVarsTemplate) {
                    val activeVars = File(firmwareDir, "active_vm_VARS.fd")
                    val cloneRes = NativeBridge.nativePrepareNvramVars(dest.absolutePath, activeVars.absolutePath, true)
                    if (cloneRes == "OK") {
                        return@withContext parsed.copy(
                            path = activeVars.absolutePath,
                            note = "${parsed.note} (cloned active VM NVRAM copy)"
                        )
                    }
                }
                parsed
            } catch (t: Throwable) {
                dest.delete()
                UefiFirmwareSnapshot(error = "Firmware import failed: ${t.message}")
            }
        }

    private fun resolveDisplayName(uri: Uri): String {
        context.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
            if (c.moveToFirst()) return c.getString(0) ?: "firmware.fd"
        }
        return uri.lastPathSegment?.substringAfterLast('/') ?: "firmware.fd"
    }

    companion object {
        private const val MAX_FIRMWARE_BYTES = 128L * 1024L * 1024L
    }
}
