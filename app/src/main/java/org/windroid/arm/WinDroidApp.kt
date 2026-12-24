package org.windroid.arm

import android.app.Application
import android.app.NotificationChannel
import android.app.NotificationManager
import android.os.Build

class WinDroidApp : Application() {
    override fun onCreate() {
        super.onCreate()
        createNotificationChannel()
    }

    private fun createNotificationChannel() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            val channel = NotificationChannel(
                CHANNEL_VM_SESSION,
                getString(R.string.vm_channel_name),
                NotificationManager.IMPORTANCE_LOW
            ).apply {
                description = getString(R.string.vm_channel_desc)
            }
            val manager = getSystemService(NotificationManager::class.java)
            manager?.createNotificationChannel(channel)
        }
    }

    companion object {
        const val CHANNEL_VM_SESSION = "windroid_vm_session"
    }
}
