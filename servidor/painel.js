// Favela Strike — Painel Admin (Supabase do painel, função ingest).
//
// A chave do projeto no painel (pk_…) fica SÓ aqui no servidor, na variável de ambiente PAINEL_CHAVE
// (Render → Environment). Sem ela, nada é enviado e o jogo segue normal. O app e o site mandam os eventos deles para
// POST /api/painel; o servidor junta tudo numa fila e envia ao painel em lotes a cada 2 s, sem travar as partidas.
//
// O painel só entende estes tipos: usuario, transacao, assinatura, chamado e log. Cada evento do jogo é TRADUZIDO
// na hora de enviar (traduzir) e os que o painel não usa (ping, partida, servidor...) ficam só no jogo:
//   cadastro / login / abrir (com conta) -> usuario (uid, nome, último acesso)
//   transacao (compra em reais conferida pela loja) -> transacao (receita)
//   feedback (bug ou sugestão)           -> chamado
//   erro, instalar, servidor (ao ligar), servidor_parou -> log
// Eventos que saem daqui (o servidor confere ou só ele sabe): servidor, servidor_parou, entrou, presente, transacao, erro.
// Eventos do app/site aceitos em /api/painel: instalar, abrir, ping, saiu, cadastro, login, partida, erro, feedback,
//   compra_moedas e nivel_subiu.
// Nunca vão senha, e-mail, CPF ou cartão: o "usuario" é o uid do Firebase (ou um id do aparelho antes do login).
'use strict';

const URL_PAINEL = process.env.PAINEL_URL || 'https://cmnxouapbbwhpycnrkgz.supabase.co/rest/v1/rpc/ingest';
const APIKEY = process.env.PAINEL_APIKEY || 'sb_publishable_0w8y2rvFoXrXiSt0R6Rp2g_Es4p1-mH';  // chave publicável do Supabase (pública)
const CHAVE = process.env.PAINEL_CHAVE || '';
const VERSAO = (process.env.RENDER_GIT_COMMIT || '').slice(0, 7) || require('./package.json').version;

const DO_APP = new Set(['instalar', 'abrir', 'ping', 'saiu', 'cadastro', 'login', 'partida', 'erro', 'feedback', 'compra_moedas', 'nivel_subiu']);
// o jogo usa android/pc/ios; o painel entende Android | iOS | Web | PC
const PLATAFORMAS = { android: 'Android', pc: 'PC', ios: 'iOS', web: 'Web' };
const plataforma = (p) => PLATAFORMAS[String(p || '').toLowerCase()] || '';
const fila = [];
let enviando = false, avisouChave = false;

const ligado = () => !!CHAVE;

// um evento na fila (cheia: sai o mais antigo)
function evento(tipo, usuario, dados = {}, extra = {}) {
  if (!CHAVE) return;
  if (fila.length >= 5000) fila.shift();
  const ev = { tipo, usuario: String(usuario || '').slice(0, 100), dados: dados && typeof dados === 'object' ? dados : {}, em: extra.em || new Date().toISOString() };
  if (extra.nome) ev.nome = String(extra.nome).slice(0, 60);
  if (plataforma(extra.plataforma)) ev.plataforma = plataforma(extra.plataforma);
  fila.push(ev);
}

// evento do jogo -> eventos do painel ({type, ref?, data}); [] = o painel não usa
const conta = (u) => u && u !== 'servidor' && !/^ap_/.test(u);   // só conta de verdade vira usuário
function traduzir(e) {
  const d = e.dados || {}, u = e.usuario, quem = e.nome || ('Jogador ' + String(u).slice(0, 6));
  const onde = e.plataforma ? ' (' + e.plataforma + ')' : '';
  switch (e.tipo) {
    case 'cadastro': case 'login': case 'abrir':
      if (!conta(u)) return [];
      return [{ type: 'usuario', ref: u, data: { nome: quem, papel: 'Jogador', ativo: true, ultimo_acesso: e.em.slice(0, 10) } }];
    case 'transacao': {
      const valor = Math.round((+d.valor || 0) * 100) / 100;
      if (!(valor > 0)) return [];
      return [{ type: 'transacao', ref: d.pedido ? String(d.pedido) : undefined, data: {
        descricao: 'Favela Strike: ' + (d.item || 'compra'), valor, tipo: 'receita', canal: 'loja', cliente: quem, produto: d.item || 'Loja' } }];
    }
    case 'feedback': {
      const bug = /bug|erro/i.test(String(d.tipo || ''));
      return [{ type: 'chamado', ref: 'fb_' + Date.parse(e.em).toString(36) + '_' + String(u).slice(-4), data: {
        cliente: quem, assunto: (bug ? 'Bug: ' : 'Sugestão: ') + String(d.mensagem || '').slice(0, 280) + onde,
        prioridade: bug ? 'Alta' : 'Baixa', status: 'Aberto' } }];
    }
    case 'erro': return [{ type: 'log', data: { nivel: 'erro', mensagem: String(d.mensagem || 'erro').slice(0, 300) + (d.onde ? ' (' + d.onde + ')' : '') + onde } }];
    case 'instalar': return [{ type: 'log', data: { nivel: 'info', mensagem: 'Novo aparelho' + onde } }];
    case 'servidor': return d.ligou ? [{ type: 'log', data: { nivel: 'info', mensagem: 'Servidor do jogo ligado (versão ' + (d.versao || '?') + ')' } }] : [];
    case 'servidor_parou': return [{ type: 'log', data: { nivel: 'aviso', mensagem: 'Servidor do jogo desligou (atualização ou reinício)' } }];
  }
  return [];
}

// manda o próximo lote (o painel aceita até 100 eventos por vez); painel fora do ar devolve o lote para a fila;
// chave errada ou revogada descarta e avisa no log uma vez
async function enviar() {
  if (!CHAVE || enviando || !fila.length) return;
  enviando = true;
  const brutos = [], lote = [];
  while (fila.length && lote.length < 98) { const e = fila.shift(); brutos.push(e); lote.push(...traduzir(e)); }
  try {
    if (!lote.length) return;
    const r = await fetch(URL_PAINEL, {
      method: 'POST', headers: { apikey: APIKEY, 'Content-Type': 'application/json' },
      body: JSON.stringify({ chave: CHAVE, lote }), signal: AbortSignal.timeout(8000),
    });
    if (r.status >= 500 || r.status === 429) fila.unshift(...brutos.slice(0, 5000 - fila.length));
    else if (!r.ok && !avisouChave) { avisouChave = true; console.error('painel: recusado', r.status, (await r.text()).slice(0, 200)); }
  } catch (_) {
    fila.unshift(...brutos.slice(0, 5000 - fila.length));  // sem rede: tenta no próximo
  } finally { enviando = false; }
}

// limpa um evento vindo do app/site (tipo da lista, campos curtos, dados pequenos, sem e-mail/senha)
function limpar(ev) {
  if (!ev || typeof ev !== 'object') return null;
  const tipo = String(ev.tipo || '').toLowerCase();
  if (!DO_APP.has(tipo)) return null;
  let dados = ev.dados && typeof ev.dados === 'object' && !Array.isArray(ev.dados) ? ev.dados : {};
  dados = Object.fromEntries(Object.entries(dados).filter(([k]) => !/mail|senha|password|cpf|cartao|token/i.test(k)).slice(0, 20)
    .map(([k, v]) => [k.slice(0, 30), typeof v === 'string' ? v.slice(0, tipo === 'feedback' ? 1000 : 300) : typeof v === 'number' || typeof v === 'boolean' ? v : String(v).slice(0, 100)]));
  const em = Date.parse(ev.em);
  return {
    tipo, usuario: String(ev.usuario || '').slice(0, 100), dados,
    nome: String(ev.nome || '').slice(0, 60), plataforma: plataforma(ev.plataforma),
    em: Number.isFinite(em) ? new Date(em).toISOString() : undefined,
  };
}

// POST /api/painel {eventos:[...]} — o app/site (também por sendBeacon, que manda como texto)
async function tratar(req, res, url, limite) {
  if (url.pathname !== '/api/painel') return false;
  res.setHeader('Access-Control-Allow-Origin', '*');
  res.setHeader('Access-Control-Allow-Headers', 'Content-Type');
  res.setHeader('Access-Control-Allow-Methods', 'POST, OPTIONS');
  if (req.method === 'OPTIONS') { res.writeHead(204); res.end(); return true; }
  if (req.method !== 'POST') { res.writeHead(405); res.end(); return true; }
  const ip = String(req.headers['x-forwarded-for'] || req.socket.remoteAddress || '').split(',')[0].trim();
  if (!limite('painel:' + ip, 40)) { res.writeHead(429); res.end(); return true; }
  let s = '';
  req.on('data', (c) => { s += c; if (s.length > 64000) req.destroy(); });
  req.on('end', () => {
    try {
      const j = JSON.parse(s || '{}');
      for (const ev of (Array.isArray(j.eventos) ? j.eventos : []).slice(0, 60)) {
        const e = limpar(ev);
        if (e) evento(e.tipo, e.usuario, e.dados, e);
      }
    } catch (_) {}
    res.writeHead(204); res.end();
  });
  return true;
}

// sinal de vida do servidor e o "parou" ao desligar (Render manda SIGTERM ao atualizar)
function ligarServidor(contarOnline) {
  setInterval(() => enviar().catch(() => {}), 2000);
  if (!CHAVE) { console.log('painel: sem PAINEL_CHAVE, métricas desligadas'); return; }
  const sinal = (ligou) => evento('servidor', 'servidor', { online: contarOnline(), versao: VERSAO, ligou: !!ligou });
  sinal(true);
  setInterval(sinal, 60000);
  let saindo = false;
  for (const sig of ['SIGTERM', 'SIGINT']) {
    process.on(sig, async () => {
      if (saindo) return;
      saindo = true;
      evento('servidor_parou', 'servidor', {});
      const fim = Date.now() + 4000;
      while (fila.length && Date.now() < fim) { await enviar(); await new Promise((ok) => setTimeout(ok, 100)); }
      process.exit(0);
    });
  }
}

// erro inesperado do servidor (no máximo 20 por hora, para não inundar o painel se algo entrar em loop)
let errosHora = 0, horaErros = 0;
function erro(e, onde = 'servidor') {
  const h = Math.floor(Date.now() / 3600000);
  if (h !== horaErros) { horaErros = h; errosHora = 0; }
  if (++errosHora > 20) return;
  evento('erro', 'servidor', { mensagem: String((e && e.message) || e || 'erro').slice(0, 300), onde, versao: VERSAO });
}

module.exports = { evento, tratar, ligarServidor, ligado, limpar, erro, plataforma, traduzir };
