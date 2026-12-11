package com.chavin.lector

import android.content.Context
import org.json.JSONArray
import org.json.JSONObject
import java.io.File

data class RecentItem(val id: String, val name: String, val format: String, val sizeBytes: Long, val date: Long, val path: String)

/** Historial de los ultimos 10 planos; guarda una copia interna segura de cada archivo. */
class RecentStore(private val ctx: Context) {
    private val prefs = ctx.getSharedPreferences("chavin_recent", Context.MODE_PRIVATE)
    private val dir = File(ctx.filesDir, "recent").apply { mkdirs() }
    private val max = 10

    fun dir(): File = dir

    fun list(): List<RecentItem> {
        val out = ArrayList<RecentItem>()
        try {
            val arr = JSONArray(prefs.getString("items", "[]"))
            for (i in 0 until arr.length()) {
                val o = arr.getJSONObject(i)
                val it = RecentItem(o.getString("id"), o.getString("name"), o.getString("fmt"),
                    o.getLong("size"), o.getLong("date"), o.getString("path"))
                if (File(it.path).exists()) out.add(it)
            }
        } catch (_: Exception) { }
        return out
    }

    private fun save(items: List<RecentItem>) {
        val arr = JSONArray()
        for (i in items) arr.put(JSONObject().put("id", i.id).put("name", i.name).put("fmt", i.format)
            .put("size", i.sizeBytes).put("date", i.date).put("path", i.path))
        prefs.edit().putString("items", arr.toString()).apply()
    }

    fun findDuplicate(name: String, size: Long): RecentItem? =
        list().firstOrNull { it.name == name && it.sizeBytes == size }

    /** Registra (o sube al primer lugar) un archivo ya copiado en el directorio interno. */
    fun add(name: String, format: String, file: File): RecentItem {
        val items = list().toMutableList()
        val existing = items.firstOrNull { it.path == file.absolutePath }
        if (existing != null) items.remove(existing)
        val item = RecentItem(file.name, name, format, file.length(), System.currentTimeMillis(), file.absolutePath)
        items.add(0, item)
        while (items.size > max) { val old = items.removeAt(items.size - 1); File(old.path).delete() }
        save(items)
        return item
    }

    fun remove(item: RecentItem) {
        File(item.path).delete()
        save(list().filter { it.path != item.path })
    }

    fun clear() {
        list().forEach { File(it.path).delete() }
        save(emptyList())
    }
}
