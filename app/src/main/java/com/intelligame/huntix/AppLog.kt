package com.intelligame.huntix

import android.content.ContentValues
import android.content.Context
import android.os.Build
import androidx.core.content.pm.PackageInfoCompat
import android.os.Environment
import android.provider.MediaStore
import android.util.Log
import java.io.File
import java.io.FileOutputStream
import java.io.OutputStream
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * AppLog — scatola nera persistente di Huntix.
 *
 * - buffer in memoria per il viewer "Sessione";
 * - file su disco internalStorage (sopravvive ai crash), con ROTTAZIONE a
 *   segmenti da 16 MB e budget totale di 128 MB: nessun taglio del segmento
 *   attivo, nessuna perdita delle sessioni recenti;
 * - quando il budget totale viene superato, il segmento piu' vecchio viene
 *   ARCHIVIATO in forma compatta (testa+coda) prima di essere eliminato:
 *   restano l'inizio della sessione e il contesto immediatamente precedente
 *   a un crash;
 * - il viewer legge testa+coda di ogni sessione (no ANR), l'export scrive
 *   in streaming su Downloads tutti i file, senza caricare 100 MB in memoria.
 */
object AppLog {

    enum class Level { D, I, W, E }

    data class Entry(
        val time: Long,
        val level: Level,
        val tag: String,
        val msg: String,
        val source: String = "APP"
    ) {
        fun format(): String = synchronized(sdf) {
            sdf.format(Date(time)) + " [" + level.name + "] [" + source + "] [" + tag + "] " + msg
        }
    }

    private const val MAX_ENTRIES = 20000
    private const val LOG_FILE = "city3d_debug.log"
    /** File di log del runtime Unity isolato (processo :unity). */
    private const val UNITY_LOG_FILE = "city3d_debug_unity.log"

    /** Un segmento da 16 MB; piu' segmenti compongono la sessione corrente. */
    private const val SEGMENT_MAX_BYTES = 16L * 1024 * 1024
    /** Budget complessivo (attivi + archivi + sommario): 128 MB > 100 MB. */
    private const val TOTAL_LOG_BUDGET_BYTES = 128L * 1024 * 1024
    /** Testa+coda di un segmento eliminato, tenute nel sommario. */
    private const val SUMMARY_KEEP_BYTES = 8L * 1024
    private const val SUMMARY_MAX_BYTES = 4L * 1024 * 1024
    /** Quantita' letta dal viewer per non bloccare la UI (testa+coda). */
    private const val READ_TAIL_BYTES = 4L * 1024 * 1024
    /** Limite per "Copia": l'export completo usa lo streaming, non String. */
    private const val CLIPBOARD_MAX_BYTES = 8L * 1024 * 1024
    /** Una riga resta sotto il limite logcat (~4000 byte) anche in UTF-8. */
    private const val MAX_LINE_CHARS = 1400
    /** Sessioni mostrate in "Log disco": corrente + archivi recenti. */
    private const val DISK_SESSIONS = 8
    /** Filtro temporaneo per isolare il debug del movimento in Unreal. */
    private const val FOCUSED_UNREAL_DIAGNOSTICS = true

    private val focusedUnrealPrefixes = listOf(
        "[MoveTrace]", "[Input]", "[Camera]", "[Character]", "[Floor]",
        "[AnimTrace]", "[InteractTrace]", "[SitTrace]",
        "[Module]", "[GameMode] BeginPlay", "[Joy] creazione joystick",
        "[Joy] TOUCH_START", "[Joy] TOUCH_END", "[Touch] begin", "[Touch] end",
        // Diagnostica temporanea del mondo OSM: necessaria per verificare
        // caricamento tile, generazione strade, terreno e vegetazione.
        "[ROAD_DIAG]", "[ROAD_RENDER_DIAG]", "[WorldBuilder]", "[Tile]", "[Strade]", "[Subsystem]",
        "[VEG_DIAG]", "[VEHICLE_DIAG]", "[Vehicle]", "[Traffic]", "[WORLD_MAT_DIAG]",
        "[GameMode]", "[bridge]"
    )

    private val entries = mutableListOf<Entry>()
    private val lock = Any()
    private var logFile: File? = null
    private var appContext: Context? = null
    private var processLabel = "APP"
    /** Timestamp assoluto con millisecondi e offset UTC: categorie e tempo. */
    private val sdf = SimpleDateFormat("yyyy-MM-dd HH:mm:ss.SSS Z", Locale.US)
    private val exportSdf = SimpleDateFormat("yyyyMMdd_HHmmss", Locale.US)
    private val archiveSdf = SimpleDateFormat("yyyyMMdd_HHmmss_SSS", Locale.US)

    private fun sessionId(): String =
        java.util.UUID.randomUUID().toString().substring(0, 13)

    private fun archiveStamp(): String =
        synchronized(archiveSdf) { archiveSdf.format(Date()) } +
                "_" + java.util.UUID.randomUUID().toString().substring(0, 6)

    private fun baseFor(name: String): String =
        if (name.startsWith("city3d_debug_unity")) "city3d_debug_unity" else "city3d_debug"

    private fun summaryFor(name: String): String = baseFor(name) + "_summary.log"

    private fun activeFileFor(base: String, filesDir: File): File =
        File(filesDir, if (base == "city3d_debug_unity") UNITY_LOG_FILE else LOG_FILE)

    /** Il suffisso separa il processo Unity (:unity) dall'app: nessuna
     *  rotazione o cleanup puo' cancellare i file dell'altro processo. */
    fun init(context: Context, suffix: String = "", rotate: Boolean = true) {
        appContext = context.applicationContext
        processLabel = if (suffix == "_unity") "UNITY" else "APP"
        // Il suffisso va prima dell'estensione: "city3d_debug_unity.log".
        logFile = File(
            context.filesDir,
            if (suffix.isEmpty()) LOG_FILE else LOG_FILE.removeSuffix(".log") + suffix + ".log"
        )
        // Archivia la sessione precedente PRIMA di partire: il segmento attivo
        // inizia sempre dall'inizio della sessione corrente.
        if (rotate) rotateToArchive()
        try { cleanupByBudget() } catch (_: Exception) {}
        log(Level.I, "AppLog", "=== NEW SESSION === ${Build.MANUFACTURER} ${Build.MODEL} (API ${Build.VERSION.SDK_INT}) pid=${android.os.Process.myPid()}")
        log(Level.I, "AppLog", "SESSIONE ID ${sessionId()} (start ${synchronized(sdf) { sdf.format(Date()) }})")
        log(Level.I, "AppLog", "DISCO: segmento=${SEGMENT_MAX_BYTES / 1048576}MB budget=${TOTAL_LOG_BUDGET_BYTES / 1048576}MB (archivi con testa+coda)")
        // Coda del log motore della sessione precedente: fondamentale quando
        // il processo esce con EXIT_SELF prima dei watchdog (es. crash rapido
        // dopo StartupModule). Il file Unreal persiste su disco tra i run.
        // Legge anche lo snapshot periodico scritto da GameActivity (cattura
        // crash rapidi prima del watchdog a 1s).
        try {
            Thread({
                try {
                    val snap = File(context.filesDir, "last_unreal_tail.txt")
                    if (snap.exists() && snap.length() > 0L) {
                        val txt = snap.readText().take(16000)
                        log(Level.I, "UnrealPrev", "Snapshot coda motore (ultimo poll prima del crash):\n$txt")
                    }
                } catch (t: Throwable) {
                    log(Level.W, "UnrealPrev", "Impossibile leggere snapshot motore: ${t.message}")
                }
                try {
                    val tail = unrealLogTail(context, 16000)
                    log(Level.I, "UnrealPrev", "Coda log motore sessione precedente:\n$tail")
                } catch (t: Throwable) {
                    log(Level.W, "UnrealPrev", "Impossibile leggere log motore precedente: ${t.message}")
                }
            }, "huntix-prev-ue-log").start()
        } catch (_: Throwable) {}
        try {
            val pm = context.packageManager
            val pi = pm.getPackageInfo(context.packageName, 0)
            val updTxt = synchronized(sdf) { sdf.format(Date(pi.lastUpdateTime)) }
            log(
                Level.I, "AppLog",
                "APP VERSION ${pi.versionName} (${PackageInfoCompat.getLongVersionCode(pi)}) installata: $updTxt"
            )
        } catch (_: Throwable) {}
    }

    fun risorse(context: Context, tag: String) {
        try {
            val am = context.getSystemService(Context.ACTIVITY_SERVICE) as android.app.ActivityManager
            val mi = android.app.ActivityManager.MemoryInfo()
            am.getMemoryInfo(mi)
            val internalMb = android.os.StatFs(context.filesDir.absolutePath).availableBytes / 1048576L
            val extDir = context.getExternalFilesDir(null)
            val externalMb = if (extDir != null) android.os.StatFs(extDir.absolutePath).availableBytes / 1048576L else -1L
            log(
                Level.I, "Risorse",
                "$tag memAvail=${mi.availMem / 1048576L}MB lowMem=${mi.lowMemory} interno=${internalMb}MB esterno=${externalMb}MB"
            )
        } catch (_: Throwable) {}
    }

    fun installCrashHandler() {
        val default = Thread.getDefaultUncaughtExceptionHandler()
        Thread.setDefaultUncaughtExceptionHandler { thread, throwable ->
            try {
                val sb = StringBuilder()
                sb.append("UNCAUGHT on thread [${thread.name}]\n")
                var t: Throwable? = throwable
                var depth = 0
                while (t != null && depth < 6) {
                    if (depth > 0) sb.append("Caused by: ")
                    sb.append(t.javaClass.name).append(": ").append(t.message).append('\n')
                    t.stackTrace.take(60).forEach { sb.append("    at $it\n") }
                    t = t.cause
                    depth++
                }
                crashWrite(sb.toString())
            } catch (_: Exception) {}
            // `default` e' null (catturato prima di Crashlytics/Sentry):
            // usa System.exit(1) invece di halt(1) cosi' Crashlytics ha il
            // tempo di fare flush del dump registrato nel ContentProvider.
            default?.uncaughtException(thread, throwable)
                ?: Runtime.getRuntime().exit(1)
        }
    }

    /** Scrittura SINCRONA: il processo muore subito dopo l'uncaught. */
    private fun crashWrite(text: String) {
        val f = logFile ?: return
        try {
            val line = synchronized(sdf) { sdf.format(Date()) } + " E [" + processLabel + "] [AppLog]: " + text + "\n"
            synchronized(lock) { f.appendText(line) }
            Log.e("AppLog", text)
        } catch (_: Exception) {}
    }

    /**
     * Attende che tutte le scritture su disco pendenti vengano completate.
     */
    fun flush() {
        val barrier = java.util.concurrent.CountDownLatch(1)
        logExecutor.execute { barrier.countDown() }
        try {
            barrier.await(2, java.util.concurrent.TimeUnit.SECONDS)
        } catch (_: InterruptedException) {
            Thread.currentThread().interrupt()
        }
    }

    fun d(tag: String, msg: String) = log(Level.D, tag, msg)
    fun i(tag: String, msg: String) = log(Level.I, tag, msg)
    fun w(tag: String, msg: String) = log(Level.W, tag, msg)
    fun e(tag: String, msg: String, t: Throwable? = null) {
        val fullMsg = if (t != null) {
            val frames = t.stackTrace.take(8).joinToString("\n") { "    at $it" }
            "$msg — ${t.javaClass.name}: ${t.message}\n$frames"
        } else msg
        log(Level.E, tag, fullMsg)
    }

    private val logExecutor = java.util.concurrent.Executors.newSingleThreadExecutor()

    private fun log(level: Level, tag: String, msg: String) {
        if (!shouldKeepLog(level, tag, msg)) return

        val ts = System.currentTimeMillis()
        // logcat accetta tag fino a ~23 char: le categorie derivate dai prefissi
        // Unity possono essere piu' lunghe e verrebbero troncate dal sistema.
        val safeTag = if (tag.length > 23) tag.substring(0, 23) else tag
        // Una riga = UN entry logcat/disco. Le righe troppo lunghe vengono
        // spezzate (con prefisso "  ↳ ") cosi' logcat non le tronca a meta'.
        val lines = chunkLines(msg)
        for (line in lines) {
            when (level) {
                Level.D -> Log.d(safeTag, line)
                Level.I -> Log.i(safeTag, line)
                Level.W -> Log.w(safeTag, line)
                Level.E -> Log.e(safeTag, line)
            }
            val entry = Entry(ts, level, tag, line, processLabel)
            synchronized(lock) {
                entries.add(entry)
                if (entries.size > MAX_ENTRIES) entries.removeAt(0)
            }
        }
        logExecutor.execute {
            try {
                val prefix = synchronized(sdf) { sdf.format(Date(ts)) } + " " + level.name +
                        " [$processLabel] [$tag]: "
                for (line in lines) writeLine(logFile, prefix + line + "\n")
                rotateActiveIfNeeded(logFile)
            } catch (_: Exception) {}
        }
    }

    private fun shouldKeepLog(level: Level, tag: String, msg: String): Boolean {
        if (!FOCUSED_UNREAL_DIAGNOSTICS) return true
        if (level == Level.E) return true

        return when (tag) {
            "AppLog" -> msg.startsWith("=== NEW SESSION ===") ||
                    msg.startsWith("SESSIONE ID ") ||
                    msg.startsWith("DISCO:") ||
                    msg.startsWith("APP VERSION ")
            "Risorse" -> msg.startsWith("avvio ")
            "Unreal" -> focusedUnrealPrefixes.any { prefix -> msg.startsWith(prefix) } ||
                    msg.startsWith("GameActivity inizializzata") ||
                    msg.startsWith("libUnreal.so ") ||
                    msg.startsWith("JNI contract ") ||
                    msg.startsWith("JNI mancante:") ||
                    msg.startsWith("JNI classe mancante:") ||
                    msg.startsWith("Preflight JNI ") ||
                    msg.startsWith("overlay caricamento citta'")
            "UnrealBridge" -> level == Level.W
            else -> false
        }
    }

    /** Scrittura single-thread: nessuna interleaving tra processi/-thread. */
    private fun writeLine(f: File?, text: String) {
        if (f == null) return
        synchronized(lock) { f.appendText(text) }
    }

    private fun chunkLines(msg: String): List<String> {
        if (msg.length <= MAX_LINE_CHARS) return listOf(msg)
        val out = ArrayList<String>()
        var start = 0
        var first = true
        while (start < msg.length) {
            var end = minOf(start + MAX_LINE_CHARS, msg.length)
            if (end < msg.length) {
                val cutAt = msg.lastIndexOf(' ', end - 1)
                if (cutAt > start + MAX_LINE_CHARS / 2) end = cutAt
            }
            val prefix = if (first) "" else "  ↳ "
            out.add(prefix + msg.substring(start, end))
            first = false
            start = end
            if (start >= msg.length) break
        }
        return out
    }

    /** Ruota la sessione precedente in archivio. */
    private fun rotateToArchive() {
        val f = logFile ?: return
        try {
            if (!f.exists() || f.length() < 2L) return
            val dest = File(f.parentFile, baseFor(f.name) + "." + archiveStamp() + ".log")
            synchronized(lock) {
                if (f.renameTo(dest)) cleanupByBudget()
            }
        } catch (_: Exception) {}
    }

    /**
     * A differenza del vecchio truncateIfNeeded NON taglia il file: apre un
     * nuovo segmento da 16 MB e lascia il precedente intatto in archivio.
     */
    private fun rotateActiveIfNeeded(f: File?) {
        if (f == null || !f.exists() || f.length() <= SEGMENT_MAX_BYTES) return
        synchronized(lock) {
            try {
                if (f.length() <= SEGMENT_MAX_BYTES) return
                val stamp = synchronized(sdf) { sdf.format(Date()) }
                val dest = File(f.parentFile, baseFor(f.name) + "." + archiveStamp() + ".log")
                f.appendText("\n[FINE SEGMENTO] $stamp → ${dest.name}\n")
                if (f.renameTo(dest)) {
                    writeLine(f, "[SEGMENTO SUCCESSIVO] $stamp (precedente: ${dest.name})\n")
                    cleanupByBudget()
                }
            } catch (_: Exception) {}
        }
    }

    /** Archivi di uno stesso processo, dal piu' vecchio al piu' recente. */
    private fun archivesFor(base: String): List<File> {
        val ctx = appContext ?: return emptyList()
        val activeName = if (base == "city3d_debug_unity") UNITY_LOG_FILE else LOG_FILE
        return try {
            ctx.filesDir.listFiles { _, name ->
                name.startsWith(base + ".") && name.endsWith(".log") && name != activeName
            }?.sortedBy { it.name } ?: emptyList()
        } catch (_: Exception) { emptyList() }
    }

    /**
     * Budget: se la somma supera 128 MB, elimina il segmento piu' vecchio.
     * Prima di eliminarlo ne salva testa+coda nel sommario, così non si perdono
     * ne' l'inizio della sessione ne' il contesto del crash.
     */
    private fun cleanupByBudget() {
        val ctx = appContext ?: return
        val f = logFile ?: return
        val base = baseFor(f.name)
        val summary = File(ctx.filesDir, summaryFor(f.name))
        val active = activeFileFor(base, ctx.filesDir)
        val archives = archivesFor(base).toMutableList()
        var total = (if (active.exists()) active.length() else 0L) +
                archives.sumOf { it.length() } +
                (if (summary.exists()) summary.length() else 0L)
        while (total > TOTAL_LOG_BUDGET_BYTES && archives.isNotEmpty()) {
            val oldest = archives.removeAt(0)
            val bytes = oldest.length()
            try { preserveInSummary(oldest, summary) } catch (_: Exception) {}
            if (!oldest.delete()) break
            total -= bytes
        }
        try { trimSummary(summary) } catch (_: Exception) {}
    }

    /** Testa+coda di un archivio che sta per essere eliminato. */
    private fun preserveInSummary(source: File, summary: File) {
        if (!source.exists()) return
        val len = source.length()
        val keep = (SUMMARY_KEEP_BYTES / 2).toInt()
        val raf = java.io.RandomAccessFile(source, "r")
        val headBytes = ByteArray(keep)
        raf.seek(0)
        val headRead = raf.read(headBytes)
        val tailBytes = ByteArray(keep)
        if (len > keep) raf.seek(len - keep)
        val tailRead = raf.read(tailBytes)
        raf.close()
        val stamp = synchronized(sdf) { sdf.format(Date()) }
        val header = "\n════ ARCHIVIO SINTETICO ${source.name} " +
                "(${len} byte, conservati ${headRead + tailRead}) — $stamp ════\n"
        synchronized(lock) {
            summary.appendText(header)
            if (headRead > 0) summary.appendText(String(headBytes, 0, headRead, Charsets.UTF_8))
            if (len > keep) {
                summary.appendText("\n...[taglio: ${len - headRead - tailRead} byte omessi]...\n")
            }
            if (tailRead > 0) summary.appendText(String(tailBytes, 0, tailRead, Charsets.UTF_8))
            summary.appendText("\n════ FINE ARCHIVIO SINTETICO ════\n")
        }
    }

    private fun trimSummary(summary: File) {
        if (!summary.exists() || summary.length() <= SUMMARY_MAX_BYTES) return
        val len = summary.length()
        val keep = (SUMMARY_MAX_BYTES / 2).toInt()
        val raf = java.io.RandomAccessFile(summary, "rw")
        raf.seek(len - keep)
        val tail = ByteArray(keep)
        val read = raf.read(tail)
        raf.setLength(0)
        if (read > 0) raf.write(tail, 0, read)
        raf.close()
        synchronized(lock) {
            summary.appendText("\n[SOMMARIO RITAGLIATO: conservata la coda piu' recente]\n")
        }
    }

    /** File su disco del processo corrente e dell'altro processo, dal piu'
     *  recente al piu' vecchio (il viewer li ribalta in ordine cronologico). */
    private fun sessionFiles(): List<File> {
        val ctx = appContext ?: return emptyList()
        val out = mutableListOf<File>()
        val active = logFile
        if (active != null && active.exists() && active.length() >= 2L) out.add(active)
        // Il viewer gira nel processo app ma deve mostrare anche :unity:
        // e' li' che finisce il SIGSEGV nativo del self-kill.
        if (active?.name != UNITY_LOG_FILE) {
            val uf = File(ctx.filesDir, UNITY_LOG_FILE)
            if (uf.exists() && uf.length() >= 2L) out.add(uf)
        }
        val archives = mutableListOf<File>()
        for (base in arrayOf("city3d_debug_unity", "city3d_debug")) {
            archives.addAll(archivesFor(base))
        }
        archives.sortByDescending { it.name }
        out.addAll(archives)
        for (base in arrayOf("city3d_debug_unity", "city3d_debug")) {
            val s = File(ctx.filesDir, base + "_summary.log")
            if (s.exists() && s.length() >= 2L) out.add(s)
        }
        // Log del motore Unreal: fondamentali quando il processo esce prima
        // che i watchdog scrivano la coda (EXIT_SELF rapido dopo StartupModule).
        try {
            out.addAll(unrealLogFiles(ctx))
        } catch (_: Exception) {}
        return out
    }

    /** Ordine cronologico per l'export: archivi vecchi → sommari → attivi. */
    private fun orderedDiskFiles(context: Context): List<File> {
        val out = mutableListOf<File>()
        for (base in arrayOf("city3d_debug_unity", "city3d_debug")) {
            out.addAll(archivesFor(base))
        }
        for (base in arrayOf("city3d_debug_unity", "city3d_debug")) {
            val s = File(context.filesDir, base + "_summary.log")
            if (s.exists() && s.length() >= 2L) out.add(s)
        }
        val unity = File(context.filesDir, UNITY_LOG_FILE)
        val app = File(context.filesDir, LOG_FILE)
        if (unity.exists() && unity.length() >= 2L) out.add(unity)
        if (app.exists() && app.length() >= 2L) out.add(app)
        // Log scritti dal MOTORE Unreal (Saved/Logs): senza questi l'export
        // dell'app mostra solo il lato Android e non dove si e' fermato il
        // motore (PreInit, RHI, caricamento mappa).
        out.addAll(unrealLogFiles(context).sortedBy { it.lastModified() })
        return out
    }

    /**
     * File di log del motore Unreal. Il motore li scrive sotto la cartella
     * persistente dell'app (files/UnrealGame/Huntix/Saved/Logs o la gemella
     * in Android/data), quindi si cercano solo file *.log con nome Huntix/Unreal
     * o dentro una cartella "Logs", evitando le decine di migliaia di file
     * delle tile.
     */
    fun unrealLogFiles(context: Context): List<File> {
        val roots = listOfNotNull(context.filesDir, context.getExternalFilesDir(null))
        val found = mutableListOf<File>()
        for (root in roots) {
            // Percorso canonico Unreal:
            //   <files>/UnrealGame/<Progetto>/<Progetto>/Saved/Logs
            val dirs = listOf(
                File(root, "UnrealGame/Huntix/Huntix/Saved/Logs"),
                File(root, "UnrealGame/Huntix/Saved/Logs"),
                File(root, "UnrealGame/Saved/Logs"),
                File(root, "Huntix/Saved/Logs"),
                File(root, "Saved/Logs")
            )
            for (d in dirs) {
                try {
                    if (d.isDirectory) {
                        d.listFiles()?.forEach { f ->
                            if (f.isFile && f.name.endsWith(".log", ignoreCase = true)) found.add(f)
                        }
                    }
                } catch (_: Exception) {
                }
            }
            // Fallback: cerca solo dentro cartelle "Logs" (mai le tile).
            try {
                root.walkTopDown()
                    .maxDepth(8)
                    .onEnter { it.name != "huntix_tiles" && it.name != "Cache" && it.name != "unreal" }
                    .forEach { f ->
                        if (!f.isFile || !f.name.endsWith(".log", ignoreCase = true)) return@forEach
                        if (f.name.startsWith("city3d_debug")) return@forEach
                        val path = f.absolutePath
                        if (path.contains("/Logs/") || path.contains("\\Logs\\")) found.add(f)
                    }
            } catch (_: Exception) {
            }
        }
        return found.distinctBy { it.absolutePath }
            .sortedByDescending { it.lastModified() }
            .take(4)
    }

    /** Coda leggibile del log motore piu' recente (per il watchdog). */
    fun unrealLogTail(context: Context, maxBytes: Int = 12000): String {
        val files = unrealLogFiles(context)
        if (files.isEmpty()) {
            // La build Shipping non compila il logging del motore, quindi non
            // crea mai Saved/Logs: NON e' un errore, e i percorsi sopra sono
            // gia' quelli canonici UE (files/ e Android/data). Lo diciamo in
            // chiaro per non far sembrare un guasto la sola assenza del file.
            return "log motore Unreal non disponibile: nessun file *.log in files/ o Android/data.\n" +
                "Nella build Shipping il logging del motore e' disattivato per prestazioni " +
                "(Saved/Logs non viene scritto): per la coda del motore usare " +
                "Huntix-app-development.apk. In questo log restano gli eventi HUNTIX."
        }
        val f = files.first()
        val out = StringBuilder()
        out.append("motore Unreal: ").append(f.absolutePath)
            .append(" (").append(f.length()).append(" byte)\n")
        try {
            val len = f.length()
            val start = (len - maxBytes).coerceAtLeast(0L)
            java.io.RandomAccessFile(f, "r").use { raf ->
                raf.seek(start)
                val buf = ByteArray((len - start).toInt())
                raf.readFully(buf)
                out.append(String(buf, Charsets.UTF_8))
            }
        } catch (e: Exception) {
            out.append("lettura log motore fallita: ").append(e.message)
        }
        return out.toString()
    }

    /** Legge INIZIO e CODA di un file: la coda porta il contesto del crash. */
    private fun readSessionHeadTail(f: File, maxBytes: Long): String {
        try {
            if (!f.exists()) return ""
            val len = f.length()
            if (len == 0L) return ""
            if (len <= maxBytes) return f.readText()
            val half = (maxBytes / 2).toInt()
            val raf = java.io.RandomAccessFile(f, "r")
            val head = ByteArray(half)
            raf.seek(0)
            val headRead = raf.read(head)
            val tail = ByteArray(half)
            raf.seek(len - half)
            val tailRead = raf.read(tail)
            raf.close()
            val omitted = len - headRead - tailRead
            return String(head, 0, headRead, Charsets.UTF_8) +
                    "\n...[taglio: $omitted byte omessi; qui sotto la CODA della sessione" +
                    " (fondamentale per il contesto del crash)]...\n" +
                    String(tail, 0, tailRead, Charsets.UTF_8)
        } catch (_: Exception) {
            return ""
        }
    }

    /**
     * "Log disco" = MULTI-SESSIONE. Compone le ultime DISK_SESSIONS sessioni,
     * leggendo INIZIO e CODA di ognuna. Preferisce le piu' recenti (il crash e'
     * nell'ultima); il budget viene diviso per non ANR il viewer.
     */
    private fun sessionsText(maxTotalBytes: Long): String {
        val files = sessionFiles()
        if (files.isEmpty()) return ""
        val shown = files.take(DISK_SESSIONS)
        val dropped = files.size - shown.size
        val perSession = (maxTotalBytes / shown.size).coerceAtLeast(32 * 1024L)
        val sb = StringBuilder()
        var idx = 1
        for (i in shown.indices.reversed()) {
            val f = shown[i]
            if (sb.isNotEmpty()) sb.append('\n')
            val kind = if (f.name.contains("_summary")) "ARCHIVIO SINTETICO" else "SESSIONE"
            sb.append("════════ $kind $idx/${shown.size}: ${f.name} ══════\n")
            sb.append(readSessionHeadTail(f, perSession))
            idx++
        }
        if (dropped > 0) {
            sb.append("\n[...$dropped file piu' vecchi scartati dal viewer: " +
                    "l'export in Downloads li include tutti, fino a $TOTAL_LOG_BUDGET_BYTES byte]")
        }
        return sb.toString()
    }

    fun readDiskLog(context: Context): String {
        // Il viewer puo' aprirsi prima che init() sia girato: usa il contesto
        // passato come fallback per enumerare i file su disco.
        if (appContext == null) appContext = context.applicationContext
        return try {
            val s = sessionsText(READ_TAIL_BYTES)
            if (s.isBlank()) "(nessun log su disco)" else s
        } catch (e: Exception) {
            "(errore lettura log: ${e.message})"
        }
    }

    /** Testo limitato per clipboard. L'export completo e' in streaming. */
    fun readDiskLogFull(context: Context): String {
        if (appContext == null) appContext = context.applicationContext
        return try {
            val s = sessionsText(CLIPBOARD_MAX_BYTES)
            if (s.isBlank()) "(nessun log su disco)" else s
        } catch (e: Exception) {
            "(errore lettura log: ${e.message})"
        }
    }

    fun getAll(): List<Entry> = synchronized(lock) { entries.toList() }

    fun getAllAsString(): String = synchronized(lock) {
        entries.joinToString("\n") { it.format() }
    }

    /** Sintesi mostrata nell'header del viewer. */
    fun storageSummary(context: Context): String {
        val files = orderedDiskFiles(context)
        val mb = files.sumOf { it.length() } / (1024.0 * 1024.0)
        return String.format(Locale.US, "%.1f", mb) + " MB / " +
                (TOTAL_LOG_BUDGET_BYTES / 1048576) + " MB, " + files.size + " file"
    }

    /** Copia tutti i file di log su [out] in chunk da 64 KB: niente OOM. */
    private fun writeAllLogsTo(context: Context, out: OutputStream) {
        val buffer = ByteArray(64 * 1024)
        var written = 0L
        for (f in orderedDiskFiles(context)) {
            if (written + f.length() > TOTAL_LOG_BUDGET_BYTES + 4L * 1024 * 1024) break
            val stamp = synchronized(sdf) { sdf.format(Date(f.lastModified())) }
            out.write(("\n════════ FILE: ${f.name} (${f.length()} byte, $stamp) ════════\n").toByteArray())
            val raf = java.io.RandomAccessFile(f, "r")
            try {
                while (true) {
                    val n = raf.read(buffer)
                    if (n <= 0) break
                    out.write(buffer, 0, n)
                    written += n
                }
            } finally {
                raf.close()
            }
            out.write("\n".toByteArray())
        }
        out.flush()
    }

    /** Export completo in Downloads/ (MediaStore su Android 10+, no permessi). */
    fun exportToDownloads(context: Context): String? {
        val hasLogs = orderedDiskFiles(context).isNotEmpty()
        if (!hasLogs && getAll().isEmpty()) return null

        val filename = "huntix_log_${exportSdf.format(Date())}.txt"
        return try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                val values = ContentValues().apply {
                    put(MediaStore.Downloads.DISPLAY_NAME, filename)
                    put(MediaStore.Downloads.MIME_TYPE, "text/plain")
                    put(MediaStore.Downloads.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS)
                }
                val uri = context.contentResolver.insert(
                    MediaStore.Downloads.EXTERNAL_CONTENT_URI, values
                ) ?: return null
                val os = context.contentResolver.openOutputStream(uri) ?: return null
                os.use { writeAllLogsTo(context, it) }
                filename
            } else {
                @Suppress("DEPRECATION")
                val dir = Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS)
                val file = File(dir, filename)
                FileOutputStream(file).use { writeAllLogsTo(context, it) }
                filename
            }
        } catch (e: Exception) {
            Log.e("AppLog", "Export to Downloads failed: ${e.message}")
            null
        }
    }

    /** Cancella i file del PROCESSO CORRENTE (non quelli di :unity). */
    fun clear() {
        synchronized(lock) { entries.clear() }
        try {
            val f = logFile ?: return
            val ctx = appContext ?: return
            val base = baseFor(f.name)
            f.delete()
            File(ctx.filesDir, summaryFor(f.name)).delete()
            archivesFor(base).forEach { it.delete() }
        } catch (_: Exception) {}
    }

    fun count(): Int = synchronized(lock) { entries.size }
}
