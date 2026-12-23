package com.mobile3d

import android.app.ActivityManager
import android.content.Context
import android.os.Build
import android.os.Debug
import java.io.File
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

// Rastro do que o jogo estava fazendo, gravado a cada 2 s: etapa, memória livre do celular e memória do jogo.
// Se o Android matar o jogo (falta de memória não gera erro nenhum), na próxima abertura dá para saber
// em que etapa ele estava e quanta memória sobrava. "Em uso" = o jogo estava na tela quando morreu.
class Diagnostico(private val ctx: Context) {
    private val pasta = ctx.filesDir
    private val arquivoRastro = File(pasta, "rastro.txt")
    private val marcaEmUso = File(pasta, "em_uso")
    private val linhas = ArrayDeque<String>()
    @Volatile var fase = "abrindo"
        set(v) { field = v; registrar("etapa: $v") }
    @Volatile private var rodando = false
    @Volatile var detalhe: (() -> String)? = null  // complemento da etapa no rastro (ex.: a parte da abertura do motor)
    private val hora = SimpleDateFormat("HH:mm:ss", Locale.US)

    // O jogo morreu na tela da última vez? Devolve o rastro (e limpa), ou null
    fun morteAnterior(): String? {
        if (!marcaEmUso.exists()) return null
        marcaEmUso.delete()
        val r = try { arquivoRastro.readText() } catch (_: Exception) { "" }
        return r.ifBlank { "(sem rastro)" }
    }

    // Android 11+: por que o processo do jogo terminou da última vez (o Android guarda o motivo). Quando travou ("não
    // está respondendo"), vem junto o começo das pilhas da hora: a thread principal (onde a tela ficou parada) e a do
    // desenho (o que o motor fazia). Códigos: ApplicationExitInfo.REASON_*.
    class Saida(val motivo: Int, val pilhas: String) {
        val travou get() = motivo == 6                    // ANR
        val erro get() = motivo == 4 || motivo == 5       // erro no Java/Kotlin ou no motor
        val semAviso get() = motivo in intArrayOf(8, 10, 11, 15, 16)  // permissão, fechado pela pessoa, atualização
        val memoria get() = !travou && !erro && !semAviso   // falta de memória (ou motivo desconhecido)
        val nome get() = when (motivo) {
            6 -> "não respondeu (ANR)"; 3 -> "falta de memória"; 2 -> "fechado pelo sistema (sinal)"
            4 -> "erro (app)"; 5 -> "erro (motor)"; else -> "código $motivo"
        }
    }
    fun ultimaSaida(): Saida? {
        if (Build.VERSION.SDK_INT < 30) return null
        return try {
            val am = ctx.getSystemService(Context.ACTIVITY_SERVICE) as ActivityManager
            val s = am.getHistoricalProcessExitReasons(ctx.packageName, 0, 1).firstOrNull() ?: return null
            val pilhas = if (s.reason != 6) "" else try {
                s.traceInputStream?.bufferedReader()?.use { pilhasDoTravamento(it) } ?: ""
            } catch (_: Exception) { "" }
            Saida(s.reason, pilhas)
        } catch (_: Exception) { null }
    }
    // do relatório do Android: o começo das pilhas da thread principal ("main") e da thread do desenho (GLThread)
    private fun pilhasDoTravamento(r: java.io.BufferedReader): String {
        val sb = StringBuilder()
        var faltam = 0   // linhas que ainda faltam da thread atual
        var achadas = 0
        while (achadas < 2 || faltam > 0) {
            val l = r.readLine() ?: break
            if (faltam > 0) {
                val t = l.trim()
                if (t.isEmpty()) faltam = 0
                else if (t.startsWith("at ") || t.startsWith("native:") || t.startsWith("- ")) { sb.append("  ").append(t.take(140)).append('\n'); faltam-- }
            } else if (l.startsWith("\"main\"") || l.startsWith("\"GLThread")) {
                sb.append(l.take(60)).append('\n')
                faltam = 14
                achadas++
            }
        }
        return sb.toString().trimEnd()
    }

    fun emUso(sim: Boolean) {
        try { if (sim) marcaEmUso.writeText("1") else marcaEmUso.delete() } catch (_: Exception) {}
    }

    fun registrar(texto: String) {
        synchronized(linhas) {
            linhas.addLast("${hora.format(Date())} $texto")
            while (linhas.size > 40) linhas.removeFirst()
            try { arquivoRastro.writeText(linhas.joinToString("\n")) } catch (_: Exception) {}
        }
    }

    fun memoria(): String {
        val am = ctx.getSystemService(Context.ACTIVITY_SERVICE) as ActivityManager
        val mi = ActivityManager.MemoryInfo()
        am.getMemoryInfo(mi)
        val dm = Debug.MemoryInfo()
        Debug.getMemoryInfo(dm)
        val graficos = dm.getMemoryStat("summary.graphics")?.toIntOrNull()?.div(1024) ?: -1
        val total = dm.totalPss / 1024
        return "celular livre ${mi.availMem / 1_048_576} de ${mi.totalMem / 1_048_576} MB${if (mi.lowMemory) " (POUCA)" else ""} · " +
            "jogo $total MB (gráficos $graficos MB)"
    }

    fun iniciar() {
        if (rodando) return
        rodando = true
        Thread {
            while (rodando) {
                val mais = try { detalhe?.invoke() ?: "" } catch (_: Throwable) { "" }
                try { registrar("[$fase$mais] ${memoria()}") } catch (_: Exception) {}
                try { Thread.sleep(2000) } catch (_: InterruptedException) {}
            }
        }.apply { isDaemon = true; name = "diagnostico" }.start()
    }

    fun parar() { rodando = false }
}
