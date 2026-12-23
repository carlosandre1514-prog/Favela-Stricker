// Favela Strike — banco do jogo (Firebase Realtime Database, API REST), usado pelos presentes, pela compra de skins
// com moedas e pela entrega das compras do site (loja NEXUS).
//
// Dois jeitos de acessar:
//   lerComo(token, caminho)   com o login da própria pessoa (as regras do banco valem)
//   bancoAdmin(...)           como administrador (conta de serviço FIREBASE_SERVICE_ACCOUNT no Render): é só por aqui que
//                             moedas e itens mudam (o celular não grava mais moedas nem itens: docs/regras_firebase.json)
// Testes locais (servidor/teste_social.js com tools/firebase_falso.py): BANCO_TESTE=1 usa o banco falso sem o Google
// (nunca em produção).
'use strict';
const crypto = require('crypto');

const PROJECT = process.env.FIREBASE_PROJECT_ID || 'navegador-f06a8';
const DB = (process.env.FIREBASE_DB_URL || `https://${PROJECT}-default-rtdb.firebaseio.com`).replace(/\/$/, '');
const TESTE = !!process.env.BANCO_TESTE && process.env.NODE_ENV !== 'production';

async function lerComo(token, caminho) {
  const r = await fetch(`${DB}/${caminho}.json?auth=${encodeURIComponent(token)}`, { signal: AbortSignal.timeout(8000) });
  return r.ok ? r.json() : null;
}

let admin = { token: '', ate: 0 };
const contaServico = TESTE ? { teste: true }
  : (() => { try { return process.env.FIREBASE_SERVICE_ACCOUNT ? JSON.parse(process.env.FIREBASE_SERVICE_ACCOUNT) : null; } catch { return null; } })();
async function tokenAdmin() {
  if (!contaServico) return '';
  if (TESTE) return 'teste';
  if (admin.token && Date.now() < admin.ate) return admin.token;
  const agora = Math.floor(Date.now() / 1000);
  const b64 = (o) => Buffer.from(JSON.stringify(o)).toString('base64url');
  const corpo = b64({ alg: 'RS256', typ: 'JWT' }) + '.' + b64({ iss: contaServico.client_email, aud: 'https://oauth2.googleapis.com/token', iat: agora, exp: agora + 3600,
    scope: 'https://www.googleapis.com/auth/firebase.database https://www.googleapis.com/auth/userinfo.email' });
  const assinatura = crypto.createSign('RSA-SHA256').update(corpo).sign(contaServico.private_key, 'base64url');
  const r = await fetch('https://oauth2.googleapis.com/token', { method: 'POST', headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
    body: 'grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%3Ajwt-bearer&assertion=' + corpo + '.' + assinatura, signal: AbortSignal.timeout(10000) });
  const j = await r.json();
  if (!j.access_token) throw new Error('conta de serviço recusada');
  admin = { token: j.access_token, ate: Date.now() + (Number(j.expires_in || 3600) - 300) * 1000 };
  return admin.token;
}
async function bancoAdmin(metodo, caminho, corpo, cabecalhos = {}) {
  const t = await tokenAdmin();
  const r = await fetch(`${DB}/${caminho}.json?access_token=${encodeURIComponent(t)}`, {
    method: metodo, headers: { ...(corpo !== undefined ? { 'Content-Type': 'application/json' } : {}), ...cabecalhos },
    body: corpo !== undefined ? JSON.stringify(corpo) : undefined, signal: AbortSignal.timeout(10000) });
  let dado = null;
  try { dado = await r.json(); } catch {}
  return { ok: r.ok, status: r.status, dado, etag: r.headers.get('ETag') || '' };
}

const chaveItem = (item) => String(item).replace(/:/g, '|');  // ':' não pode em chave do Firebase (web/conta.js)

// saldo de moedas de alguém (como administrador); null se o banco não respondeu
async function saldo(uid) {
  const m = await bancoAdmin('GET', `usuarios/${uid}/moedas`);
  return m.ok ? Number(m.dado) || 0 : null;
}

// tira `preco` moedas de uid com gravação condicional (duas compras ao mesmo tempo não gastam o mesmo saldo):
// devolve { moedas } (o saldo que ficou) ou { status, erro }
async function cobrar(uid, preco) {
  for (let t = 0; t < 4; t++) {
    const m = await bancoAdmin('GET', `usuarios/${uid}/moedas`, undefined, { 'X-Firebase-ETag': 'true' });
    if (!m.ok) return { status: 502, erro: 'banco indisponível, tente de novo' };
    const tem = Number(m.dado) || 0;
    if (tem < preco) return { status: 402, erro: `moedas insuficientes (precisa de ${preco})`, moedas: tem };
    const w = await bancoAdmin('PUT', `usuarios/${uid}/moedas`, tem - preco, { 'if-match': m.etag });
    if (w.ok) return { moedas: tem - preco };
    if (w.status !== 412) return { status: 502, erro: 'banco indisponível, tente de novo' };
  }
  return { status: 409, erro: 'o saldo mudou, tente de novo' };
}
const devolver = (uid, preco) => bancoAdmin('PATCH', `usuarios/${uid}`, { moedas: { '.sv': { increment: preco } } });

module.exports = { PROJECT, DB, TESTE, lerComo, contaServico, tokenAdmin, bancoAdmin, chaveItem, saldo, cobrar, devolver };
