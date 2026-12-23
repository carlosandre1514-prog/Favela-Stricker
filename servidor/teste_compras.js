// Teste das moedas pelo servidor (node teste_compras.js): compra de skin com moedas, presente e entrega das compras do
// site. Sobe o banco falso (tools/firebase_falso.py), uma loja NEXUS falsa e o servidor com certificados de teste, e
// confere que o servidor cobra o preço do catálogo, nunca cobra nem credita duas vezes e não entrega pedido não pago.
'use strict';
const crypto = require('crypto');
const fs = require('fs');
const http = require('http');
const os = require('os');
const path = require('path');
const { spawn } = require('child_process');

const PORTA = 10781, PORTA_BANCO = 10782, PORTA_NEXUS = 10783;
const BANCO = `http://127.0.0.1:${PORTA_BANCO}`;
const { privateKey, publicKey } = crypto.generateKeyPairSync('rsa', { modulusLength: 2048 });
const certs = path.join(os.tmpdir(), 'certs_teste_compras.json');
fs.writeFileSync(certs, JSON.stringify({ teste: publicKey.export({ type: 'spki', format: 'pem' }) }));
const PROJ = 'navegador-f06a8';
const { ROUPAS } = require('../web/catalogo.js');
function token(uid) {
  const b = (o) => Buffer.from(JSON.stringify(o)).toString('base64url');
  const agora = Math.floor(Date.now() / 1000);
  const corpo = b({ alg: 'RS256', kid: 'teste' }) + '.' + b({ aud: PROJ, iss: 'https://securetoken.google.com/' + PROJ, sub: uid, exp: agora + 600, name: uid });
  return corpo + '.' + crypto.createSign('RSA-SHA256').update(corpo).sign(privateKey, 'base64url');
}
let falhas = 0;
const ok = (c, msg) => { console.log((c ? '  ok  ' : '  FALHOU ') + msg); if (!c) falhas++; };
const dorme = (ms) => new Promise((r) => setTimeout(r, ms));
const banco = async (caminho, metodo = 'GET', corpo) => {
  const r = await fetch(`${BANCO}/${caminho}.json`, { method: metodo, body: corpo === undefined ? undefined : JSON.stringify(corpo) });
  return r.json();
};
const api = async (rota, uid, corpo, metodo = 'POST') => {
  const r = await fetch(`http://localhost:${PORTA}${rota}`, { method: metodo, headers: { ...(uid ? { Authorization: 'Bearer ' + token(uid) } : {}), 'Content-Type': 'application/json' },
    body: corpo === undefined ? undefined : JSON.stringify(corpo) });
  return { status: r.status, ...(await r.json().catch(() => ({}))) };
};

// loja NEXUS falsa: pedidos (dono, itens), quais estão pagos e esperando entrega, e os "entregue" recebidos
const pedidos = {
  'NX-AAAA-0001': { dono: 'uidAnaaaaaaaa', pago: true, items: [{ sku: 'MOEDAS_520', coins: 520, qty: 1, name: '520 moedas' }] },
  'NX-BBBB-0002': { dono: 'uidAnaaaaaaaa', pago: false, items: [{ sku: 'MOEDAS_5600', coins: 5600, qty: 1, name: '5600 moedas' }] },
  'NX-CCCC-0003': { dono: 'uidAnaaaaaaaa', pago: true, items: [{ sku: 'MOEDAS_100', coins: 100, qty: 1, name: '100 moedas' }] },
  'NX-DDDD-0004': { dono: 'uidBetoooooooo', pago: true, items: [{ sku: 'MOEDAS_310', coins: 310, qty: 1, name: '310 moedas' }] },
  'NX-EEEE-0005': { dono: 'uidAnaaaaaaaa', pago: true, items: [{ sku: 'SKINARMA_AK47_DRAGAO_AZUL', coins: 0, qty: 1, name: 'AK-47 Dragão Azul' }] },
};
const entregues = [];
let atrasoAck = 0;
const nexus = http.createServer((req, res) => {
  const u = new URL(req.url, 'http://x');
  const json = (st, o) => { res.writeHead(st, { 'Content-Type': 'application/json' }); res.end(JSON.stringify(o)); };
  if (req.headers.authorization !== 'Bearer chave_teste') return json(401, { error: 'chave' });
  let m;
  if (req.method === 'GET' && u.pathname === '/api/v1/deliveries') {
    const id = u.searchParams.get('external_id');
    return json(200, Object.entries(pedidos).filter(([c, p]) => p.dono === id && p.pago && !entregues.includes(c)).map(([code, p]) => ({ code, total_cents: 2490, items: p.items })));
  }
  if (req.method === 'GET' && (m = /^\/api\/v1\/purchases\/(.+)$/.exec(u.pathname))) {
    const p = pedidos[m[1]];
    return p ? json(200, { code: m[1], external_player_id: p.dono, total_cents: 2490, items: p.items }) : json(404, { error: 'não existe' });
  }
  if (req.method === 'POST' && (m = /^\/api\/v1\/deliveries\/(.+)\/ack$/.exec(u.pathname))) {
    setTimeout(() => { if (!entregues.includes(m[1])) entregues.push(m[1]); json(200, { ok: true }); }, atrasoAck);
    return;
  }
  json(200, { ok: true });  // /players, /events
});

(async () => {
  nexus.listen(PORTA_NEXUS);
  const fb = spawn('python3', [path.join(__dirname, '..', 'tools', 'firebase_falso.py'), String(PORTA_BANCO)], { stdio: 'inherit' });
  const srv = spawn(process.execPath, [path.join(__dirname, 'server.js')], {
    env: { ...process.env, PORT: PORTA, LOJA_TEST_CERTS: certs, BANCO_TESTE: '1', FIREBASE_DB_URL: BANCO, NEXUS_URL: `http://127.0.0.1:${PORTA_NEXUS}`, NEXUS_API_KEY: 'chave_teste',
      NODE_ENV: 'teste', SUPABASE_URL: '', PAINEL_CHAVE: '' }, stdio: 'inherit' });
  await dorme(1200);
  try {
    await banco('', 'PUT', { usuarios: { uidAnaaaaaaaa: { moedas: 1000, nome: 'Ana' }, uidBetoooooooo: { moedas: 0, nome: 'Beto' } },
      amigos: { uidAnaaaaaaaa: { uidBetoooooooo: true }, uidBetoooooooo: { uidAnaaaaaaaa: true } } });

    // ---- compra de skin com moedas ----
    let r = await api('/api/social/comprar', 'uidAnaaaaaaaa', { item: 'skin_arma:m4a1:neon', chave: 'compra-0001' });
    ok(r.status === 200 && r.moedas === 501, `compra: cobra o preço do catálogo (1000 - 499 = ${r.moedas})`);
    ok((await banco('usuarios/uidAnaaaaaaaa/itens/skin_arma|m4a1|neon')) === true, 'compra: a skin fica gravada na conta');
    r = await api('/api/social/comprar', 'uidAnaaaaaaaa', { item: 'skin_arma:m4a1:neon', chave: 'compra-0001' });
    ok(r.status === 200 && r.repetido && (await banco('usuarios/uidAnaaaaaaaa/moedas')) === 501, 'compra repetida (mesma chave): não cobra de novo');
    r = await api('/api/social/comprar', 'uidAnaaaaaaaa', { item: 'skin_arma:m4a1:neon', chave: 'compra-0002' });
    ok(r.status === 200 && r.ja && (await banco('usuarios/uidAnaaaaaaaa/moedas')) === 501, 'skin que já tem: não cobra');
    r = await api('/api/social/comprar', 'uidAnaaaaaaaa', { item: 'skin_arma:ak47:cosmica', chave: 'compra-0003' });
    ok(r.status === 402 && (await banco('usuarios/uidAnaaaaaaaa/moedas')) === 501, `sem moedas suficientes: recusa (${r.status})`);
    r = await api('/api/social/comprar', 'uidAnaaaaaaaa', { item: 'skin_arma:ak47:inventada', chave: 'compra-0004' });
    ok(r.status === 400, `item fora do catálogo: recusa (${r.status})`);
    r = await api('/api/social/comprar', null, { item: 'skin_arma:m4a1:urbana', chave: 'compra-0005' });
    ok(r.status === 401, `sem login: recusa (${r.status})`);
    // personagens (catálogo web/catalogo.js ROUPAS): o grátis já é de todos e não se vende; o pago se compra igual
    const gratis = ROUPAS.find((x) => x.preco === 0), pago = ROUPAS.find((x) => x.preco > 0 && x.preco <= 501);
    if (gratis) {
      r = await api('/api/social/comprar', 'uidAnaaaaaaaa', { item: 'skin:' + gratis.key, chave: 'compra-0008' });
      ok(r.status === 400 && (await banco('usuarios/uidAnaaaaaaaa/moedas')) === 501, `personagem grátis não se vende (${gratis.key}: ${r.status})`);
    }
    if (pago) {
      r = await api('/api/social/comprar', 'uidAnaaaaaaaa', { item: 'skin:' + pago.key, chave: 'compra-0009' });
      ok(r.status === 200 && r.moedas === 501 - pago.preco && (await banco('usuarios/uidAnaaaaaaaa/itens/skin|' + pago.key)) === true,
        `personagem pago: cobra o preço do catálogo e grava na conta (${pago.key}: 501 - ${pago.preco} = ${r.moedas})`);
      await banco('usuarios/uidAnaaaaaaaa/moedas', 'PUT', 501);
    }
    r = await api('/api/social/comprar', 'uidAnaaaaaaaa', { item: 'skin:inventado', chave: 'compra-0010' });
    ok(r.status === 400, `personagem fora do catálogo: recusa (${r.status})`);
    // duas compras ao mesmo tempo: o saldo nunca fica negativo nem paga as duas com o mesmo dinheiro
    await banco('usuarios/uidAnaaaaaaaa/moedas', 'PUT', 600);
    const [c1, c2] = await Promise.all([api('/api/social/comprar', 'uidAnaaaaaaaa', { item: 'skin_arma:ak47:deserto', chave: 'compra-0006' }),
      api('/api/social/comprar', 'uidAnaaaaaaaa', { item: 'skin_arma:ak47:dragao', chave: 'compra-0007' })]);
    const saldo = await banco('usuarios/uidAnaaaaaaaa/moedas');
    const pagas = [c1, c2].filter((x) => x.status === 200).length;
    ok(saldo >= 0 && saldo === 600 - (c1.status === 200 ? 199 : 0) - (c2.status === 200 ? 899 : 0) && pagas >= 1,
      `duas compras juntas: saldo certo (${saldo}, ${pagas} paga(s): ${c1.status}/${c2.status})`);

    // ---- presente: quem recebe já fica com a skin (o celular não grava itens) ----
    await banco('usuarios/uidAnaaaaaaaa/moedas', 'PUT', 500);
    r = await api('/api/social/presente', 'uidAnaaaaaaaa', { para: 'uidBetoooooooo', item: 'skin_arma:m4a1:urbana', chave: 'presente-0001' });
    ok(r.status === 200 && r.moedas === 301, `presente: cobra de quem dá (${r.moedas})`);
    ok((await banco('usuarios/uidBetoooooooo/itens/skin_arma|m4a1|urbana')) === true, 'presente: a skin já está na conta do amigo');

    // ---- entrega das compras do site ----
    await banco('usuarios/uidAnaaaaaaaa/moedas', 'PUT', 0);
    r = await api('/api/loja/entregas', 'uidAnaaaaaaaa', undefined, 'GET');
    ok(Array.isArray(Object.values(r).filter((x) => x && x.code)) && Object.values(r).some((x) => x && x.code === 'NX-AAAA-0001'), 'entregas: lista o pedido pago');
    r = await api('/api/loja/confirmar', 'uidAnaaaaaaaa', { code: 'NX-AAAA-0001' });
    ok(r.status === 200 && r.creditado && r.ganhou === 520 && r.moedas === 520 && entregues.includes('NX-AAAA-0001'), `entrega: o servidor credita e confirma (+${r.ganhou}, saldo ${r.moedas})`);
    r = await api('/api/loja/confirmar', 'uidAnaaaaaaaa', { code: 'NX-AAAA-0001' });
    ok(!r.creditado && (await banco('usuarios/uidAnaaaaaaaa/moedas')) === 520, `entrega repetida: não credita de novo (${r.status})`);
    r = await api('/api/loja/confirmar', 'uidAnaaaaaaaa', { code: 'NX-BBBB-0002' });
    ok(r.status === 409 && !entregues.includes('NX-BBBB-0002') && (await banco('usuarios/uidAnaaaaaaaa/moedas')) === 520, `pedido não pago: não credita nem confirma (${r.status})`);
    r = await api('/api/loja/confirmar', 'uidAnaaaaaaaa', { code: 'NX-DDDD-0004' });
    ok(r.status === 403 && (await banco('usuarios/uidAnaaaaaaaa/moedas')) === 520, `pedido de outro jogador: recusa (${r.status})`);
    // app antigo (já creditou sozinho e marcou o pedido): o servidor só confirma
    await banco('usuarios/uidAnaaaaaaaa/itens/pedido|NX-CCCC-0003', 'PUT', true);
    r = await api('/api/loja/confirmar', 'uidAnaaaaaaaa', { code: 'NX-CCCC-0003' });
    ok(r.status === 200 && !r.creditado && (await banco('usuarios/uidAnaaaaaaaa/moedas')) === 520 && entregues.includes('NX-CCCC-0003'), 'pedido que o app antigo já creditou: não soma de novo');
    // skin comprada no site, dois pedidos de confirmação ao mesmo tempo (internet lenta): entra uma vez só
    atrasoAck = 300;
    const [e1, e2] = await Promise.all([api('/api/loja/confirmar', 'uidAnaaaaaaaa', { code: 'NX-EEEE-0005' }), api('/api/loja/confirmar', 'uidAnaaaaaaaa', { code: 'NX-EEEE-0005' })]);
    const reg = await banco('entregas_nexus/NX-EEEE-0005');
    ok([e1, e2].filter((x) => x.creditado).length === 1 && (await banco('usuarios/uidAnaaaaaaaa/itens/skin_arma|ak47|dragao_azul')) === true && reg && reg.uid === 'uidAnaaaaaaaa',
      `skin do site: entra uma vez só (${e1.status}/${e2.status})`);
  } catch (e) { console.error(e); falhas++; }
  srv.kill(); fb.kill(); nexus.close();
  console.log(falhas ? `FALHOU (${falhas})` : 'OK');
  process.exit(falhas ? 1 : 0);
})();
