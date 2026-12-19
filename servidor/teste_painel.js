// Teste do painel de métricas: sobe um "painel" falso, liga o servidor do jogo apontando para ele e confere
// o que chega no formato do Painel Admin (função ingest: {chave, lote:[{type, ref, data}]}), o filtro de dados
// pessoais e o servidor_parou.
// Rodar: node servidor/teste_painel.js
'use strict';
const http = require('http');
const { spawn } = require('child_process');
const path = require('path');

const recebidos = [];
let cabecalhos = null;
const falso = http.createServer((req, res) => {
  let s = '';
  req.on('data', (c) => { s += c; });
  req.on('end', () => {
    cabecalhos = req.headers;
    const j = JSON.parse(s);
    if (j.chave !== 'pk_teste') { res.writeHead(400); res.end('{"message":"chave invalida"}'); return; }
    if (!Array.isArray(j.lote) || j.lote.length > 100) { res.writeHead(400); res.end('{}'); return; }
    recebidos.push(...j.lote);
    res.writeHead(200, { 'Content-Type': 'application/json' });
    res.end(String(j.lote.length));
  });
});

const espera = (ms) => new Promise((ok) => setTimeout(ok, ms));
let falhas = 0;
const conferir = (cond, msg) => { console.log((cond ? '✅ ' : '❌ ') + msg); if (!cond) falhas++; };

falso.listen(0, async () => {
  const portaPainel = falso.address().port, porta = 18000 + Math.floor(Math.random() * 1000);
  const srv = spawn(process.execPath, [path.join(__dirname, 'server.js')], {
    env: { ...process.env, PORT: String(porta), PAINEL_CHAVE: 'pk_teste', PAINEL_URL: `http://127.0.0.1:${portaPainel}/rpc` },
    stdio: ['ignore', 'pipe', 'pipe'],
  });
  let log = '';
  srv.stdout.on('data', (d) => { log += d; });
  srv.stderr.on('data', (d) => { log += d; });
  for (let i = 0; i < 50 && !log.includes('no ar'); i++) await espera(100);

  const r = await fetch(`http://127.0.0.1:${porta}/api/painel`, {
    method: 'POST', headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ eventos: [
      { tipo: 'instalar', usuario: 'ap_123', plataforma: 'android' },
      { tipo: 'abrir', usuario: 'ap_123', plataforma: 'android' },                       // sem conta: não vira usuário
      { tipo: 'cadastro', usuario: 'uid1', nome: 'Zé', plataforma: 'android', dados: { metodo: 'email', email: 'ze@x.com', senha: '123' } },
      { tipo: 'login', usuario: 'uid2', plataforma: 'pc', dados: { metodo: 'google' } },
      { tipo: 'feedback', usuario: 'uid1', nome: 'Zé', plataforma: 'ios', dados: { tipo: 'bug', mensagem: 'A arma some ao recarregar' } },
      { tipo: 'erro', usuario: 'uid1', plataforma: 'pc', dados: { mensagem: 'x is undefined', onde: 'jogo.js:10' } },
      { tipo: 'partida', usuario: 'uid1', dados: { abates: 5 } },
      { tipo: 'compra_moedas', usuario: 'uid1', dados: { item: 'AK Dragão', moedas: 1500 } },
      { tipo: 'transacao', usuario: 'uid1', dados: { valor: 999 } },  // o celular não pode mandar pagamento
    ] }),
  });
  conferir(r.status === 204, 'o servidor aceita os eventos do app (/api/painel)');
  await espera(4500);  // lote sai a cada 2 s

  const de = (t) => recebidos.filter((e) => e.type === t);
  conferir(cabecalhos && cabecalhos.apikey && cabecalhos['content-type'] === 'application/json', 'manda apikey e Content-Type');
  conferir(recebidos.every((e) => ['usuario', 'transacao', 'assinatura', 'chamado', 'log'].includes(e.type) && e.data), 'só tipos que o painel entende ({type, data})');
  conferir(de('log').some((e) => /Servidor do jogo ligado/.test(e.data.mensagem)), 'log "Servidor do jogo ligado" ao ligar');
  conferir(de('log').some((e) => e.data.mensagem === 'Novo aparelho (Android)'), 'instalar vira log "Novo aparelho (Android)"');
  const us = de('usuario');
  conferir(us.length === 2 && us.every((e) => /^uid/.test(e.ref) && e.data.papel === 'Jogador' && e.data.ativo), 'cadastro e login viram usuário (ref = uid); aparelho sem conta não');
  conferir(us.some((e) => e.ref === 'uid1' && e.data.nome === 'Zé'), 'usuário chega com o nome do jogo');
  conferir(JSON.stringify(recebidos).indexOf('ze@x.com') < 0 && JSON.stringify(recebidos).indexOf('senha') < 0, 'e-mail e senha nunca vão');
  const ch = de('chamado')[0];
  conferir(ch && ch.ref && /^Bug: A arma some/.test(ch.data.assunto) && ch.data.prioridade === 'Alta' && ch.data.status === 'Aberto', 'feedback de bug vira chamado aberto, prioridade alta');
  conferir(de('log').some((e) => e.data.nivel === 'erro' && /x is undefined \(jogo\.js:10\) \(PC\)/.test(e.data.mensagem)), 'erro vira log de erro');
  conferir(!de('transacao').length, 'pagamento vindo do celular é recusado (só o servidor manda)');
  conferir(recebidos.length === 6, 'partida e compra com moedas não vão para o painel (ele não usa)');

  // compra em reais conferida pela loja (sai do próprio servidor)
  const painel = require('./painel');
  const t = painel.traduzir({ tipo: 'transacao', usuario: 'uid1', nome: 'Zé', em: new Date().toISOString(), dados: { valor: 19.9, item: '1000 moedas', pedido: 'P42' } });
  conferir(t.length === 1 && t[0].type === 'transacao' && t[0].ref === 'P42' && t[0].data.valor === 19.9 && t[0].data.tipo === 'receita', 'compra em reais vira transação (receita, ref = pedido)');

  srv.kill('SIGTERM');
  await new Promise((ok) => srv.on('exit', ok));
  conferir(de('log').some((e) => /desligou/.test(e.data.mensagem)), '"servidor_parou" vira log de aviso ao desligar');

  console.log(falhas ? `\n${falhas} falha(s)` : '\nTudo certo.');
  falso.close();
  process.exit(falhas ? 1 : 0);
});
