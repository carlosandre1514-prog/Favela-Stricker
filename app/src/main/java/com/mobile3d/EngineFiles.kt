package com.mobile3d

import android.content.Context
import android.content.res.AssetManager
import java.io.File
import java.io.InputStream
import java.nio.ByteBuffer

// Arquivos do motor (shaders, texturas, modelos, animações): copiados dos assets do APK para o armazenamento do app
// na 1ª abertura depois de instalar/atualizar (o motor lê arquivos comuns). Usado pelo editor e pelo jogo.
object EngineFiles {
    fun copy(ctx: Context, progress: (Int, Int) -> Unit = { _, _ -> }): String {
        val assets = ctx.assets
        val dir = File(ctx.filesDir, "shaders").apply { mkdirs() }
        // pastas que saíram do jogo (skins antigas e plantas): libera o espaço no celular
        for (velha in listOf("kit/personagens/skins", "kit/vegetacao", "kit/personagens/cabelos", "kit/personagens/colete",
                             "kit/personagens/equip", "kit/personagens/texturas", "kit/personagens/visual", "kit/personagens/base.glb",
                             "kit/personagens/soldado.glb", "kit/personagens/molde.json")) File(dir, velha).deleteRecursively()
        // personagens que saíram do jogo (v0.80: ficaram BOPE, Guardião, Rei Sombrio e Cria)
        for (velho in listOf("soldado", "pm", "exercito", "choque", "criminoso1", "criminoso2", "criminoso3", "criminoso4"))
            File(dir, "kit/personagens/meshy").listFiles()?.filter { it.name.startsWith("${velho}.") || it.name.startsWith("${velho}_") }?.forEach { it.delete() }
        for (name in assets.list("").orEmpty()) {
            if (!(name.endsWith(".vert") || name.endsWith(".frag") || name.endsWith(".glsl") || name.endsWith(".jpg"))) continue
            assets.open(name).use { input -> File(dir, name).outputStream().use { input.copyTo(it) } }
        }
        // texturas do terreno e dos materiais (alguns MB): copiadas só na instalação/atualização do app
        val installed = ctx.packageManager.getPackageInfo(ctx.packageName, 0).lastUpdateTime.toString()
        // lista primeiro (para mostrar o progresso), depois copia só o que mudou de tamanho
        val pending = ArrayList<Pair<String, File>>()
        fun listTree(path: String, to: File) {
            for (name in assets.list(path).orEmpty()) {
                val child = "$path/$name"
                val sub = assets.list(child).orEmpty()
                if (sub.isNotEmpty()) listTree(child, File(to, name)) else pending.add(child to File(to, name))
            }
        }
        val stamps = ArrayList<File>()
        for (sub in listOf("terrain", "materials", "kit", "anim")) {
            val folder = File(dir, sub)
            val stamp = File(folder, ".versao")
            if (stamp.exists() && stamp.readText() == installed) continue
            listTree(sub, folder)
            stamps.add(stamp)
        }
        val bufA = ByteArray(1 shl 16)
        val bufB = ByteArray(1 shl 16)
        pending.forEachIndexed { i, (asset, dst) ->
            if (i % 10 == 0) progress(i, pending.size)
            val size = try { assets.openFd(asset).use { it.length } } catch (_: Exception) { -1L }  // -1: comprimido no APK
            // mesmo tamanho não quer dizer mesmo arquivo: um personagem refeito (pesos dos ossos, ordem dos vértices)
            // tem o mesmo tamanho do antigo e ficava o velho no celular. Com o mesmo tamanho, compara o conteúdo
            // (só depois de instalar/atualizar; ler é bem mais rápido que gravar)
            if (size >= 0 && dst.exists() && dst.length() == size && mesmoConteudo(assets, asset, dst, bufA, bufB)) return@forEachIndexed
            dst.parentFile?.mkdirs()
            assets.open(asset).use { input -> dst.outputStream().use { input.copyTo(it, 1 shl 16) } }
        }
        for (st in stamps) { st.parentFile?.mkdirs(); st.writeText(installed) }
        return dir.absolutePath
    }

    // lê até encher o buffer (ou o arquivo acabar): quantos bytes vieram
    private fun lerCheio(input: InputStream, buf: ByteArray): Int {
        var n = 0
        while (n < buf.size) {
            val r = input.read(buf, n, buf.size - n)
            if (r < 0) break
            n += r
        }
        return n
    }

    // o arquivo já copiado é igual ao do APK, byte a byte?
    private fun mesmoConteudo(assets: AssetManager, asset: String, dst: File, a: ByteArray, b: ByteArray): Boolean =
        try {
            assets.open(asset).use { ia ->
                dst.inputStream().use { ib ->
                    var igual = true
                    while (igual) {
                        val na = lerCheio(ia, a)
                        val nb = lerCheio(ib, b)
                        if (na != nb || ByteBuffer.wrap(a, 0, na) != ByteBuffer.wrap(b, 0, nb)) igual = false
                        else if (na < a.size) break
                    }
                    igual
                }
            }
        } catch (_: Exception) {
            false
        }
}
