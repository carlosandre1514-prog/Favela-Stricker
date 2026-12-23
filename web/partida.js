// Favela Stricker — a partida: HUD, controles, sensibilidade, editor do HUD, loja de armas da partida,
// partida ao vivo pelo servidor (WebSocket) e chat de voz do time.
'use strict';

// ---------------- peças do HUD que o jogador pode mover e redimensionar ----------------
// x, y: centro da peça em fração da tela (0 a 1). Padrão = o modelo das telas.
const PECAS = {
  analogico: { nome: 'Analógico', x: 0.107, y: 0.805 },
  tiro2: { nome: 'Atirar (esquerda)', x: 0.090, y: 0.555 },  // abaixo do minimapa
  tiro: { nome: 'Atirar', x: 0.925, y: 0.777 },
  mira: { nome: 'Mirar', x: 0.828, y: 0.803 },
  pular: { nome: 'Pular', x: 0.949, y: 0.562 },
  agachar: { nome: 'Agachar', x: 0.873, y: 0.603 },
  granada: { nome: 'Granada', x: 0.797, y: 0.628 },
  kit: { nome: 'Kit médico', x: 0.797, y: 0.462 },
  recarregar: { nome: 'Recarregar', x: 0.751, y: 0.795 },
  correr: { nome: 'Correr', x: 0.215, y: 0.615 },
  zoom: { nome: 'Zoom da luneta', x: 0.700, y: 0.640 },
  armas: { nome: 'Armas', x: 0.444, y: 0.895 },
  minimapa: { nome: 'Minimapa', x: 0.066, y: 0.308 },
  falar: { nome: 'Falar (voz)', x: 0.949, y: 0.385, online: true },
  ouvir: { nome: 'Som da voz', x: 0.949, y: 0.21, online: true },
};
function carregarLayout() {
  const g = guardado.get('hud_layout', {});
  const l = {};
  for (const k in PECAS) l[k] = Object.assign({ x: PECAS[k].x, y: PECAS[k].y, s: 1, o: 1 }, g[k] || {});
  return l;
}
let layout = carregarLayout();
function salvarLayout() { guardado.set('hud_layout', layout); }
function posicionarPeca(el, id) {
  const p = layout[id];
  el.style.left = (p.x * larguraPalco()).toFixed(1) + 'px';
  el.style.top = (p.y * alturaPalco()).toFixed(1) + 'px';
  el.style.transform = `translate(-50%, -50%) scale(${p.s})`;
  el.style.opacity = p.o;
}
function posicionarTodas(raiz) { for (const el of $$('.peca[data-peca]', raiz)) posicionarPeca(el, el.dataset.peca); }

function pecaHtml(id) {
  switch (id) {
    case 'analogico': return '<div class="peca so-toque" data-peca="analogico" id="analogico" style="width:94px;height:94px"><div class="bola"></div></div>';
    case 'tiro2': return `<button class="peca so-toque redondo tiro esq" data-peca="tiro2" id="b-tiro2" style="width:46px;height:46px" aria-label="Atirar (lado esquerdo)">${ICONE.alvo(20)}</button>`;
    case 'tiro': return `<button class="peca so-toque redondo tiro" data-peca="tiro" id="b-tiro" style="width:68px;height:68px" aria-label="Atirar">${ICONE.alvo(28)}</button>`;
    case 'mira': return '<button class="peca so-toque redondo" data-peca="mira" id="b-mira" style="width:44px;height:44px;font-size:9.5px">MIRA</button>';
    case 'pular': return `<button class="peca so-toque redondo" data-peca="pular" id="b-pular" style="width:44px;height:44px">${ICONE.cima}<span class="r">PULAR</span></button>`;
    case 'agachar': return `<button class="peca so-toque redondo" data-peca="agachar" id="b-agachar" style="width:44px;height:44px">${ICONE.baixo}<span class="r">AGACHAR</span></button>`;
    case 'granada': return `<button class="peca so-toque redondo" data-peca="granada" id="b-granada" style="width:44px;height:44px;border-color:rgba(252,211,77,.8)">${ICONE.granada}<span class="contador" id="n-granadas">2</span></button>`;
    case 'kit': return `<button class="peca so-toque redondo kit" data-peca="kit" id="b-kit" style="width:44px;height:44px" aria-label="Kit médico">${ICONE.kit}<span class="contador" id="n-kits">1</span><svg class="anel" viewBox="0 0 48 48" aria-hidden="true"><circle cx="24" cy="24" r="22"/></svg></button>`;
    case 'correr': return `<button class="peca so-toque redondo" data-peca="correr" id="b-correr" style="width:44px;height:44px"><span style="font-size:17px;font-weight:900;line-height:1">»</span><span class="r">CORRER</span></button>`;
    case 'zoom': return '<div class="peca so-toque" data-peca="zoom" id="zoom-luneta" style="flex-direction:column;align-items:center;gap:6px;visibility:hidden"><button class="redondo" id="b-zoom-mais" style="width:44px;height:44px;font-size:24px;font-weight:800">+</button><span id="zoom-nivel" style="font-size:11px;font-weight:800;text-shadow:0 1px 2px #000">1,7x</span><button class="redondo" id="b-zoom-menos" style="width:44px;height:44px;font-size:24px;font-weight:800">−</button></div>';
    case 'recarregar': return `<button class="peca so-toque redondo" data-peca="recarregar" id="b-recarregar" style="width:40px;height:40px">${ICONE.recarregar}</button>`;
    case 'armas': return `<div class="peca" data-peca="armas" id="armas"><button class="slot ativa" data-slot="0"><img alt=""><span>–</span></button><button class="slot" data-slot="1"><img alt=""><span>–</span></button><button class="troca" id="b-trocar" aria-label="Troca rápida de arma">${ICONE.trocar}</button></div>`;
    case 'minimapa': return '<canvas class="peca" data-peca="minimapa" id="minimapa" width="144" height="144" style="width:72px;height:72px"></canvas>';
    case 'falar': return `<button class="peca redondo" data-peca="falar" id="b-falar" style="width:40px;height:40px" aria-label="Microfone (tocar liga e desliga)" aria-pressed="false">${ICONE.microfone}</button>`;
    case 'ouvir': return `<button class="peca redondo" data-peca="ouvir" id="b-ouvir" style="width:34px;height:34px" aria-label="Som da voz">${ICONE.altofalante}</button>`;
  }
  return '';
}

// computador: o mouse some e vira a câmera (o navegador pode recusar sem um clique; tenta de novo no próximo)
function travarMouse() {
  try { const r = document.getElementById('tela').requestPointerLock(); if (r && r.catch) r.catch(() => {}); } catch (_) {}
}

// prende o dedo no elemento (alguns navegadores recusam quando o toque já acabou)
function capturar(el, id) { try { el.setPointerCapture(id); } catch (_) {} }

// ---------------- sensibilidade ----------------
let ultimoHud = {};
function fatorOlhar() {
  const mirando = ultimoHud.mirando;
  return config.sens * (mirando ? (ultimoHud.luneta ? config.sensLuneta : config.sensMira) : 1);
}
function olharTela(dx, dy) {  // dx, dy em pixels de tela (CSS)
  const k = 2.2 * fatorOlhar();
  motor.olhar(dx * k, (config.inverterY ? -dy : dy) * k);
}

// ---------------- partida ----------------
let partida = null;  // {time, sala, hud, fim, loja}
let lacoHud = null;

// Na primeira partida o mapa carrega (a tela inicial não carrega nada de 3D, para ficar leve)
let iniciandoPartida = false;
// Tela de carregamento da partida: o modo, o mapa, uma barra, dicas que trocam e o seu personagem com a arma.
// Fica até o seu boneco estar no chão com a arma na mão (o HUD tira ela: id "entrando").
const DICAS = [
  '<b>Ressurgência:</b> caiu? Você volta em 10 s perto do seu time, enquanto alguém do time estiver de pé.',
  '<b>Zona:</b> o círculo tracejado no minimapa é a próxima zona. Fora dela a vida vai embora.',
  '<b>Janela:</b> perto de uma janela, aperte pular para atravessar, de frente ou de lado.',
  '<b>Porta:</b> um tiro abre a porta para o lado da bala.',
  '<b>Vida:</b> 5 s sem levar tiro nem atirar e a vida volta sozinha.',
  '<b>Munição:</b> quem você abate derruba uma caixa de munição. Passe por cima para pegar.',
  '<b>Granada:</b> jogue para tirar alguém de trás da parede.',
  '<b>Skins:</b> a skin da sua arma aparece na mão, nas costas e no abate.',
];
function telaCarga(modo, time, roupa) {
  const br = modo === 1;
  const el = html(`<div class="carga fixo ${br ? 'modo-br' : ''}" id="entrando">
    <div class="logo-fs"><svg class="coroa" viewBox="0 0 40 26" aria-hidden="true"><path d="M3 23 L6 6 L14 15 L20 3 L26 15 L34 6 L37 23 Z" fill="none" stroke="#FBBF24" stroke-width="3" stroke-linejoin="round"/></svg>
      <span class="bebas favela">FAVELA</span><span class="bebas strike">STRIKE</span></div>
    ${roupa ? `<div class="carga-boneco" aria-hidden="true" style="aspect-ratio:${LOBBY.largura[roupa.key] || 450} / ${LOBBY.altura}"><div style="background-image:url(lobby/p_${roupa.key}.webp)"></div></div>` : ''}
    <span class="carga-modo">${br ? 'BATTLE ROYALE · 10 TIMES DE 4' : 'POLÍCIA x BANDIDOS · 5 CONTRA 5'}</span>
    <span class="carga-titulo">${br ? 'RESSURGÊNCIA' : time ? 'BANDIDOS' : 'POLÍCIA'}</span>
    <span class="carga-mapa">MAPA · FAVELA</span>
    <div class="carga-barra"><i></i></div>
    <span class="carga-status">Preparando…</span>
    <span class="carga-dica"></span>
  </div>`);
  palco.appendChild(el);
  const dica = $('.carga-dica', el), barra = $('.carga-barra i', el);
  const ordem = br ? DICAS : DICAS.filter((d) => !/Ressurgência|Zona/.test(d));
  let i = Math.floor(Math.random() * ordem.length), p = 4;
  dica.innerHTML = ordem[i];
  const timer = setInterval(() => {
    if (!el.isConnected) { clearInterval(timer); return; }
    p += (92 - p) * 0.05;  // sobe sozinha até perto do fim; completa quando o boneco entra
    barra.style.width = p.toFixed(1) + '%';
  }, 100);
  const timerDica = setInterval(() => {
    if (!el.isConnected) { clearInterval(timerDica); return; }
    i = (i + 1) % ordem.length;
    dica.innerHTML = ordem[i];
  }, 3800);
  return { el, status: (t) => { $('.carga-status', el).textContent = t; } };
}

async function iniciarPartida(time, roupa, sala, armaPrincipal, modo = 0) {
  if (iniciandoPartida || partida) return;
  iniciandoPartida = true;
  const carga = telaCarga(modo === 1 ? 1 : 0, time, roupa);
  if (!motor.mapaPronto()) {
    carga.status('Carregando o mapa da favela… (só na primeira partida)');
    await dorme(80);
    motor.prepararPartida();
    while (!motor.mapaPronto()) await dorme(150);
  }
  iniciandoPartida = false;
  carga.status(modo === 1 ? 'Entrando na favela com o seu time…' : 'Entrando na partida…');
  setTimeout(() => carga.el.remove(), 12000);  // nunca fica presa
  motor.girarMenu(false);
  ctxAudio();
  const br = modo === 1;  // Ressurgência: online (sala da Ressurgência)
  partida = { time, sala, fim: false, agachado: false, mirando: false, danoAntes: false, modo: br ? 1 : 0,
    inicio: Date.now(), roupa: roupa.key, arma: armaPrincipal || armaInicial(time) };  // (o histórico guarda com que jogou)
  ultimoHud = {};
  montarHud(!!sala, br);
  const rosterBR = br && sala ? sala.rosterBRpronto : null;
  motor.redeSala(sala ? sala.host : false, sala ? fb.uid : '', sala ? (rosterBR ? JSON.stringify(rosterBR) : sala.roster()) : '');
  for (const a of ARMAS) motor.skinArma(a.key, conta.skinArma(a.key));
  const arma = armaPrincipal || armaInicial(time);
  if (motor.modo) motor.modo(br ? 1 : 0);
  motor.escolhas(time, roupa.n, arma, '');  // (o número da roupa na lista; só a arma principal)
  // aquecimento: antes de valer todo mundo troca tiro e escolhe o equipamento (online 30 s, contra robôs 20 s)
  if (motor.aquecimento) motor.aquecimento(sala ? 30 : 20);
  partida.equipAberto = false;
  // a tela inicial mostra o personagem desta partida (lado, roupa e arma), mesmo depois de fechar o jogo
  guardado.set('ultimo', { time, roupa: roupa.key, arma });
  motor.primeiraPessoa(true);
  motor.play(true);
  // polícia olha para o morro; bandidos, para a rua de baixo
  motor.camera(0, 0, 0, time === 0 ? 0 : 3.14159, 0.05, 3);
  if (sala) ligarAoVivo(sala, rosterBR ? rosterBR.meuTime : time, br);  // voz: só o meu time (na Ressurgência, o time de 4)
  if (!TOQUE) travarMouse();
  clearInterval(lacoHud);
  lacoHud = setInterval(() => {
    if (!partida) return;
    atualizarMedidor();
    const j = motor.hud();
    if (!j.ativo) return;
    if ((j.armas || []).length) { const en = document.getElementById('entrando'); if (en) en.remove(); }
    ultimoHud = j;
    // a tela inicial mostra a arma usada por último (a de fogo: a pistola não entra), com a skin dela
    const naMao = (j.armas || [])[j.slot];
    if (naMao && naMao.arma !== 'tt33' && naMao.arma !== partida.armaUsada) {
      partida.armaUsada = naMao.arma;
      guardado.set('ultimo', { ...guardado.get('ultimo', {}), arma: naMao.arma });
    }
    atualizarHud(j);
    if (partida.loja) atualizarLojaPartida();
    if (!partida.fim && j.estado) {
      partida.fim = true;
      motor.atirar(false);
      setTimeout(() => fimDePartida(j), 2500);
    }
  }, 100);
}

function pararPartida() {
  if (!partida) return;
  const en = document.getElementById('entrando');
  if (en) en.remove();
  clearInterval(lacoHud);
  lacoHud = null;
  motor.atirar(false);
  desligarAoVivo();
  motor.andar(0, 0, false);
  motor.mirar(false);
  motor.agachar(false);
  motor.lojaFechar();
  motor.play(false);
  motor.primeiraPessoa(false);
  motor.redeSala(false, '', '');
  motor.visaoGeral();
  motor.girarMenu(true);
  if (typeof pararChuva === 'function') pararChuva();  // (site; no APK, o desenhar(false) do girarMenu já para)
  partida = null;
  if (document.pointerLockElement) document.exitPointerLock();
}

// ---------------- HUD ----------------
function montarHud(online, br = false) {
  const ids = Object.keys(PECAS).filter((k) => online || !PECAS[k].online);
  // Ressurgência: no lugar do placar Polícia x Bandidos, times vivos, a zona e os jogadores de pé
  const placar = br
    ? `<div id="placar" class="placar-br"><div class="faixa"><div class="pol"><span class="rot">TIMES</span><span class="num" id="br-times">10</span></div>
      <div class="relogio" id="relogio">1:00</div><div class="ban"><span class="num" id="br-vivos">40</span><span class="rot">DE PÉ</span></div></div>
      <span class="meta" id="meta">a zona fecha em</span></div>
      <div id="meu-time"></div><div id="fora-zona">FORA DA ZONA · volte para o círculo</div>`
    : `<div id="placar"><div class="faixa"><div class="pol"><span class="rot">POLÍCIA</span><span class="num" id="pt-pol">0</span></div>
      <div class="relogio" id="relogio">10:00</div><div class="ban"><span class="num" id="pt-ban">0</span><span class="rot">BANDIDOS</span></div></div>
      <span class="meta" id="meta">até 50 abates</span></div>`;
  const t = mostrar(html(`<div id="hud">
    <div id="zona-andar" class="toque so-toque"></div><div id="zona-olhar" class="toque so-toque"></div>
    <canvas id="luneta"></canvas><div id="dano"></div>
    <canvas id="mira" width="128" height="128" style="width:64px;height:64px"></canvas>
    <div id="vida" class="caixa">${ICONE.coracao}<div class="trilho"><div class="rastro"></div><div class="barra"></div></div><b id="hp">100</b></div>
    <div id="vida-baixa"></div>
    <div id="info"><span id="dinheiro">$ 0</span><span id="kd">0 abates · 0 mortes</span></div>
    ${placar}
    <div id="rede" style="display:${online ? '' : 'none'}"></div>
    <div id="medidor" aria-hidden="true"></div>
    <div id="abates"></div>
    <button id="pausar" aria-label="Pausar">${ICONE.pausa}</button>
    <div id="centro"></div>
    <div id="aquec" hidden><div class="aq-faixa"><span class="bebas">AQUECIMENTO</span><b id="aq-t">0:20</b><span>não conta · troque tiro à vontade</span></div>
      <div class="linha" style="gap:8px;justify-content:center"><button class="btn btn-ouro" id="aq-equip">${ICONE.armas} EQUIPAMENTO</button>
      ${online ? '' : '<button class="btn btn-escuro" id="aq-pronto">COMEÇAR AGORA</button>'}</div></div>
    <button id="botao-loja">${ICONE.sacola}<span>Loja de armas</span></button>
    ${ids.map(pecaHtml).join('')}
    <div id="teclas" class="so-teclado">WASD andar · Shift correr · mouse olhar · clique atirar · botão direito mirar · Espaço pular · C agachar · R recarregar · Q trocar arma · G granada · H kit médico · E loja${online ? ' · V microfone (liga/desliga)' : ''} · Esc pausa</div>
  </div>`), 'hud');
  partida.hud = t;
  aplicarOpacidadeHud();
  posicionarTodas(t);
  $('#pausar', t).onclick = pausar;
  $('#aq-equip', t).onclick = abrirEquipamento;
  const pronto = $('#aq-pronto', t);
  if (pronto) pronto.onclick = () => { motor.aquecimento(0); fecharEquipamento(); };
  $('#botao-loja', t).onclick = () => {
    const rot = ultimoHud.interagir || '';
    if (/Loja de armas/.test(rot)) abrirLojaPartida();
    else motor.interagir();
  };
  ligarControlesToque(t);
  // trocar arma no toque (pointerdown): funciona com outros dedos na tela (andando, mirando, atirando);
  // o "click" só vinha com um dedo só
  const toque = (el, f) => { if (el) el.addEventListener('pointerdown', (e) => { e.preventDefault(); e.stopPropagation(); f(); }); };
  for (const s of $$('.slot', t)) toque(s, () => { if (Number(s.dataset.slot) !== ultimoHud.slot) motor.trocar(); });
  toque($('#b-trocar', t), () => motor.trocar());
  if (online) {
    // microfone aberto: um toque liga (fica transmitindo), outro toque desliga
    $('#b-falar', t).addEventListener('pointerdown', (e) => { e.preventDefault(); e.stopPropagation(); alternarMicrofone(); });
    $('#b-ouvir', t).onclick = () => {
      if (!voz) return;
      voz.ouvindo = !voz.ouvindo;
      $('#b-ouvir', t).innerHTML = voz.ouvindo ? ICONE.altofalante : ICONE.mudo;
      aviso(voz.ouvindo ? 'Voz do time ligada' : 'Voz do time desligada');
    };
  }
  desenharLuneta($('#luneta', t));
  desenharMira($('#mira', t), false, false, false);
}
aoRedimensionar.push(() => {
  if (partida && partida.hud) { posicionarTodas(partida.hud); desenharLuneta($('#luneta', partida.hud)); }
  const ed = $('#editor-hud');
  if (ed) posicionarTodas(ed);
});

function desenharMira(cv, mirando, acerto, cabeca) {
  const c = cv.getContext('2d'), w = cv.width, cx = w / 2, cy = w / 2, k = w / 80;
  c.clearRect(0, 0, w, w);
  c.lineCap = 'round';
  if (mirando) {  // mirando: a bolinha vermelha é onde a bala vai
    c.fillStyle = 'rgba(0,0,0,.75)'; c.beginPath(); c.arc(cx, cy, 2.2 * k, 0, 7); c.fill();
    c.fillStyle = '#FF2A1F'; c.beginPath(); c.arc(cx, cy, 1.5 * k, 0, 7); c.fill();
  } else {  // cruz pequena (com contorno escuro para ver em fundo claro)
    const g = 2.6 * k, l = 4.6 * k;
    for (const [cor, lw] of [['rgba(0,0,0,.5)', 2.6 * k], ['#fff', 1.3 * k]]) {
      c.strokeStyle = cor; c.lineWidth = lw; c.beginPath();
      c.moveTo(cx, cy - g - l); c.lineTo(cx, cy - g); c.moveTo(cx, cy + g); c.lineTo(cx, cy + g + l);
      c.moveTo(cx - g - l, cy); c.lineTo(cx - g, cy); c.moveTo(cx + g, cy); c.lineTo(cx + g + l, cy); c.stroke();
    }
    c.fillStyle = 'rgba(0,0,0,.5)'; c.beginPath(); c.arc(cx, cy, 1.4 * k, 0, 7); c.fill();
    c.fillStyle = '#fff'; c.beginPath(); c.arc(cx, cy, 0.8 * k, 0, 7); c.fill();
  }
  if (acerto) {  // marca de acerto (cabeça: maior e vermelha)
    c.strokeStyle = cabeca ? '#FF3B30' : '#fff'; c.lineWidth = 2 * k;
    const a = (cabeca ? 9 : 7) * k, b = 3.5 * k;
    c.beginPath();
    c.moveTo(cx - a, cy - a); c.lineTo(cx - b, cy - b); c.moveTo(cx + a, cy - a); c.lineTo(cx + b, cy - b);
    c.moveTo(cx - a, cy + a); c.lineTo(cx - b, cy + b); c.moveTo(cx + a, cy + a); c.lineTo(cx + b, cy + b); c.stroke();
  }
}

// Luneta da M4 Colt: tela preta com o círculo da lente, a cruz fina e o ponto vermelho
function desenharLuneta(cv) {
  if (!cv) return;
  const w = cv.width = Math.round(larguraPalco() * 2), h = cv.height = Math.round(alturaPalco() * 2), c = cv.getContext('2d');
  const cx = w / 2, cy = h / 2, r = Math.min(w, h) * 0.47;
  c.fillStyle = '#000'; c.beginPath(); c.rect(0, 0, w, h); c.arc(cx, cy, r, 0, Math.PI * 2, true); c.fill();
  const grad = c.createRadialGradient(cx, cy, r * 0.86, cx, cy, r);
  grad.addColorStop(0, 'rgba(0,0,0,0)'); grad.addColorStop(1, 'rgba(0,0,0,.8)');
  c.fillStyle = grad; c.beginPath(); c.arc(cx, cy, r, 0, 7); c.fill();
  c.strokeStyle = 'rgba(16,16,16,.95)';
  c.lineWidth = 6; c.beginPath(); c.moveTo(cx - r, cy); c.lineTo(cx - r * 0.45, cy); c.moveTo(cx + r * 0.45, cy); c.lineTo(cx + r, cy); c.moveTo(cx, cy + r * 0.45); c.lineTo(cx, cy + r); c.stroke();
  const gap = r * 0.06;
  c.lineWidth = 2.4; c.beginPath(); c.moveTo(cx - r * 0.45, cy); c.lineTo(cx - gap, cy); c.moveTo(cx + gap, cy); c.lineTo(cx + r * 0.45, cy);
  c.moveTo(cx, cy + gap); c.lineTo(cx, cy + r * 0.45); c.moveTo(cx, cy - r * 0.3); c.lineTo(cx, cy - gap); c.stroke();
  c.fillStyle = 'rgba(255,42,31,.35)'; c.beginPath(); c.arc(cx, cy, 8, 0, 7); c.fill();
  c.fillStyle = '#FF2A1F'; c.beginPath(); c.arc(cx, cy, 4, 0, 7); c.fill();
}

function desenharMinimapa(cv, pontos, meuTime, br) {
  if (!cv) return;
  const c = cv.getContext('2d'), w = cv.width, cx = w / 2, cy = w / 2, r = w / 2;
  c.clearRect(0, 0, w, w);
  c.fillStyle = 'rgba(11,15,23,.72)'; c.beginPath(); c.arc(cx, cy, r - 2, 0, 7); c.fill();
  c.strokeStyle = 'rgba(255,255,255,.25)'; c.lineWidth = 4; c.beginPath(); c.arc(cx, cy, r - 2, 0, 7); c.stroke();
  const k = (r - 12) / 45;
  if (br && br.zona) {  // Ressurgência: fora da zona em vermelho; o círculo atual (branco) e o próximo (tracejado)
    c.save();
    c.beginPath(); c.arc(cx, cy, r - 4, 0, 7); c.clip();
    const zx = cx + br.zona.c[0] * k, zy = cy - br.zona.c[1] * k;
    // fora da zona: o quadro todo com um furo redondo (volta completa, regra par-ímpar). Antes o furo era um arco
    // anti-horário de 0 a 7 rad, que o canvas não trata como volta inteira: virava uma fatia e sobrava uma cunha
    // vermelha dentro da área segura
    const rz = Math.max(0, br.zona.r * k);
    c.fillStyle = 'rgba(220,38,38,.28)';
    c.beginPath(); c.rect(0, 0, w, w); c.moveTo(zx + rz, zy); c.arc(zx, zy, rz, 0, Math.PI * 2); c.fill('evenodd');
    c.strokeStyle = '#F9FAFB'; c.lineWidth = 3; c.beginPath(); c.arc(zx, zy, rz, 0, Math.PI * 2); c.stroke();
    if (br.proxima && br.proxima.r > 0) {
      c.setLineDash([8, 7]); c.strokeStyle = 'rgba(255,255,255,.75)'; c.lineWidth = 2;
      c.beginPath(); c.arc(cx + br.proxima.c[0] * k, cy - br.proxima.c[1] * k, br.proxima.r * k, 0, 7); c.stroke();
      c.setLineDash([]);
    }
    c.restore();
  }
  for (const p of pontos || []) {  // companheiros na cor do time; inimigo (que atirou agora há pouco) em vermelho
    c.fillStyle = p[2] === 1 ? '#F87171' : br ? '#4ADE80' : meuTime === 0 ? '#60A5FA' : '#FBBF24';
    c.beginPath(); c.arc(cx + p[0] * k, cy - p[1] * k, 6, 0, 7); c.fill();
  }
  c.fillStyle = '#fff'; c.beginPath(); c.moveTo(cx, cy - 11); c.lineTo(cx - 7, cy + 7); c.lineTo(cx + 7, cy + 7); c.fill();
}

// cor do time no quadro de abates; na Ressurgência: o meu time em verde, os outros em vermelho
const corTime = (t) => (partida && partida.modo === 1 ? (t === (ultimoHud.time | 0) ? '#86EFAC' : '#FCA5A5') : t === 0 ? '#93C5FD' : '#FCD34D');

// Skins com abate próprio: frase e visual próprios no quadro de abates (chave "arma:skin")
const ABATES_SKIN = {
  'ak47:dragao_azul': { classe: 'dragao', frase: 'devorou', arma: 'AK-47 Dragão Azul' },
  'ak47:cosmica': { classe: 'cosmica', frase: 'desintegrou', arma: 'AK-47 Energia Cósmica' },
  'm4a1:dragao_raio': { classe: 'dragao', frase: 'eletrocutou', arma: 'M4A1 Dragão Relâmpago' },
  'm4a1:mitica': { classe: 'carmesim', frase: 'coroou', arma: 'M4A1 Mítica' },
  'smg:mecha_zero': { classe: 'cosmica', frase: 'desmontou', arma: 'Sub 9mm Mecha Zero' },
};
// O placar atualiza 10 vezes por segundo: só mexe na página quando o valor muda (cada mudança faz o WebView
// recalcular e redesenhar a camada que fica por cima do jogo; no celular fraco isso disputa com o 3D)
const hTx = (el, v) => { if (el && el._tx !== v) { el.textContent = v; el._tx = v; } };
const hHtml = (el, v) => { if (el && el._hm !== v) { el.innerHTML = v; el._hm = v; } };
const hSt = (el, prop, v) => { if (el && el['_s' + prop] !== v) { el.style[prop] = v; el['_s' + prop] = v; } };

function atualizarHud(j) {
  const t = partida && partida.hud;
  if (!t || !t.isConnected) return;
  const hp = j.vida | 0, max = Math.max(1, j.vidaMax | 0);
  const barra = $('#vida .barra', t);
  const pct = (100 * hp / max) + '%';
  hSt(barra, 'width', pct);
  hSt($('#vida .rastro', t), 'width', pct);  // (o rastro tem transição com atraso: mostra quanto acabou de perder)
  const nivelVida = hp > 50 ? 'alta' : hp > 25 ? 'media' : 'baixa';
  const caixaVida = $('#vida', t);
  if (caixaVida && caixaVida._nv !== nivelVida) { caixaVida.dataset.nivel = nivelVida; caixaVida._nv = nivelVida; }
  hSt($('#vida-baixa', t), 'opacity', hp > 0 && hp <= 30 ? String(0.35 + 0.65 * (1 - hp / 30)) : '0');
  hTx($('#hp', t), String(hp));
  hTx($('#dinheiro', t), j.modo === 1 ? (j.br ? `TIME ${j.br.meuTime}` : '') : '$ ' + fmt(j.dinheiro | 0));
  hTx($('#kd', t), `${j.abates | 0} abate${(j.abates | 0) === 1 ? '' : 's'} · ${j.mortes | 0} morte${(j.mortes | 0) === 1 ? '' : 's'}`);
  atualizarAquecimento(t, j);
  avisosDeAbate(t, j);
  if (j.modo === 1 && j.br) atualizarHudBR(t, j);
  else {
    const pl = j.placar || [0, 0];
    hTx($('#pt-pol', t), String(pl[0]));
    hTx($('#pt-ban', t), String(pl[1]));
    hTx($('#relogio', t), j.tempo < 0 ? '--:--' : `${Math.floor(j.tempo / 60)}:${String(j.tempo % 60).padStart(2, '0')}`);
    hTx($('#meta', t), `até ${j.meta || 25} abates`);
  }
  hTx($('#n-granadas', t), String(j.granadas | 0));
  atualizarKit(t, j);
  // armas: imagem com a skin escolhida, balas no pente / reserva
  const armas = j.armas || [];
  $$('.slot', t).forEach((s, i) => {
    const a = armas[i];
    hSt(s, 'display', a ? '' : 'none');
    if (!a) return;
    s.classList.toggle('ativa', i === j.slot);
    const sk = conta.skinArma(a.arma);
    const src = `armas/${a.arma}${sk ? '_' + sk : ''}.png`;
    const img = s.querySelector('img');
    if (img.getAttribute('src') !== src) {
      img.style.visibility = '';
      img.onerror = () => { img.style.visibility = 'hidden'; };
      img.src = src;
    }
    const recarregando = j.recarregando && i === j.slot;
    const sp = s.querySelector('span');
    hHtml(sp, recarregando ? 'recarregando…' : `<b>${a.balas | 0}</b>/${a.reserva < 0 ? '∞' : a.reserva | 0}`);
    s.classList.toggle('sem-bala', a.balas === 0 && !recarregando);
    s.classList.toggle('pouca-bala', a.balas > 0 && !recarregando && a.balas <= Math.max(2, Math.ceil((armaPorKey(a.arma).pente || 30) * 0.25)));
  });
  hSt($('#b-trocar', t), 'display', armas.length > 1 ? '' : 'none');
  // mira e luneta
  const luneta = j.mirando && j.luneta;
  hSt($('#luneta', t), 'display', luneta ? 'block' : 'none');
  const zl = $('#zoom-luneta', t);  // botões + e - da luneta: só mirando com ela
  if (zl) {
    hSt(zl, 'visibility', luneta ? 'visible' : 'hidden');  // (display não serve: .so-toque força display com !important)
    hTx($('#zoom-nivel', t), ['1,7x', '2,4x', '3,6x'][j.zoom | 0] || '1,7x');
  }
  if (j.morto && partida.correAuto) pararCorrida(t);
  const mira = $('#mira', t);
  hSt(mira, 'visibility', luneta ? 'hidden' : 'visible');
  const chaveMira = `${!!j.mirando}${!!j.acerto}${!!j.cabeca}`;  // a mira só é redesenhada quando muda
  if (mira._chave !== chaveMira) { mira._chave = chaveMira; desenharMira(mira, j.mirando, j.acerto, j.cabeca); }
  const bm = $('#b-mira', t);
  if (bm) bm.classList.toggle('ligado', !!j.mirando);
  // dano: tela vermelha nas bordas (e vibra, se ligado)
  hSt($('#dano', t), 'display', j.dano ? 'block' : 'none');
  if (j.dano && !partida.danoAntes && config.vibrar) motor.vibrar(35);
  partida.danoAntes = !!j.dano;
  const centro = $('#centro', t);
  const msg = j.morto
    ? (j.renasce < 0 ? `Você está fora<br><span style="font-size:13px;font-weight:600">${j.br && j.br.time && j.br.time.some((m) => m.vivo) ? 'seu time continua: torça por eles' : 'seu time caiu'}</span>`
      : `Você foi abatido<br><span style="font-size:13px;font-weight:600">${j.modo === 1 ? `Volta em ${j.renasce} s perto do seu time` : `Renasce em ${j.renasce} s`}</span>`)
    : j.estado ? esc(j.msg) : '';
  hHtml(centro, msg);
  hSt(centro, 'display', msg ? 'block' : 'none');
  // botão do meio: loja de armas na base (ou outra interação perto)
  const rot = (j.interagir || '').replace(/^[^\p{L}🔒]+/u, '');
  const bl = $('#botao-loja', t);
  hSt(bl, 'display', rot && !j.morto && !partida.loja ? 'flex' : 'none');
  bl.classList.toggle('outro', !/Loja de armas/.test(rot));
  hTx(bl.querySelector('span'), rot);
  // abates (últimos 4)
  const agoraFeed = performance.now();
  partida.vistoAbate = partida.vistoAbate || new Map();
  const feed = (j.abatidos || []).slice(-3).filter((f) => {
    const chave = `${f.a}|${f.v}|${f.arma}|${f.skin}`;
    if (!partida.vistoAbate.has(chave)) partida.vistoAbate.set(chave, agoraFeed);
    return agoraFeed - partida.vistoAbate.get(chave) < 6000;
  });
  hHtml($('#abates', t), feed.map((f) => {
    if (!f.a) return / eliminado$/.test(f.v) ? `<span><b style="color:${corTime(f.vt)}">${esc(f.v)}</b></span>` : `<span><b style="color:${corTime(f.vt)}">${esc(f.v)}</b> caiu</span>`;
    const s = ABATES_SKIN[f.skin];
    if (s) return `<span class="abate-${s.classe}"><b style="color:${corTime(f.at)}">${f.voce ? 'Você' : esc(f.a)}</b> <i>${s.frase}</i> <b style="color:${corTime(f.vt)}">${esc(f.v)}</b> · <em>${s.arma}</em></span>`;
    return `<span${f.voce ? ' class="meu"' : ''}><b style="color:${corTime(f.at)}">${f.voce ? 'Você' : esc(f.a)}</b> abateu <b style="color:${corTime(f.vt)}">${esc(f.v)}</b>${f.arma ? ' · ' + esc(f.arma) : ''}</span>`;
  }).join(''));
  // minimapa: no Leve e no Padrão 4 vezes por segundo (é um desenho inteiro a cada vez)
  const agora = performance.now();
  if (motor.nivel() >= 2 || !partida.minimapaEm || agora - partida.minimapaEm >= 240) {
    partida.minimapaEm = agora;
    desenharMinimapa($('#minimapa', t), j.mapa, j.time | 0, j.modo === 1 ? j.br : null);
  }
}

// HUD da Ressurgência: times vivos, quem está de pé, a zona (tempo e se está fechando) e o meu time
function atualizarHudBR(t, j) {
  const b = j.br;
  hTx($('#br-times', t), String(b.times | 0));
  hTx($('#br-vivos', t), String(b.jogadores | 0));
  hTx($('#relogio', t), `${Math.floor((b.tempo | 0) / 60)}:${String((b.tempo | 0) % 60).padStart(2, '0')}`);
  const meta = $('#meta', t);
  hTx(meta, (b.fase > 6 || !b.tempo && !b.fechando ? 'zona final' : b.fechando ? `ZONA FECHANDO · fase ${b.fase}` : `a zona fecha em · fase ${b.fase}/6`)
    + (b.renascer ? '' : ' · sem renascer'));
  meta.classList.toggle('alerta', !!b.fechando);
  const sem = $('#placar', t);
  sem.classList.toggle('sem-renascer', !b.renascer);
  const mt = $('#meu-time', t);
  const html = (b.time || []).map((m) => {
    const estado = m.fora ? '<i class="fora">fora</i>' : !m.vivo ? `<i class="volta">volta em ${m.renasce}s</i>`
      : `<span class="vida-mini"><b style="width:${Math.max(0, Math.min(100, m.vida))}%;background:${m.vida > 50 ? '#4ADE80' : m.vida > 25 ? '#FBBF24' : '#F87171'}"></b></span>`;
    return `<div class="${m.voce ? 'voce' : ''} ${m.fora ? 'apagado' : ''}"><span class="n">${m.voce ? 'Você' : esc(m.nome)}</span>${estado}</div>`;
  }).join('');
  if (mt.dataset.html !== html) { mt.innerHTML = html; mt.dataset.html = html; }
  const fz = $('#fora-zona', t);
  hSt(fz, 'display', b.fora ? 'block' : 'none');
  if (b.fora) hTx(fz, `FORA DA ZONA · volte para o círculo (${b.distancia | 0} m)`);
}

// ---------------- controles de toque: metade esquerda anda, metade direita olha ----------------
function ligarControlesToque(t) {
  const analog = $('#analogico', t), bola = analog && analog.querySelector('.bola');
  const zonaA = $('#zona-andar', t), zonaO = $('#zona-olhar', t);
  let dedoAndar = null, ox = 0, oy = 0;
  const raio = () => 54 * layout.analogico.s;
  const pontoPalco = (e) => [e.clientX / escala, e.clientY / escala];
  const soltarAnalogico = () => {
    dedoAndar = null;
    motor.andar(0, 0, false);
    if (bola) bola.style.transform = '';
    if (analog) posicionarPeca(analog, 'analogico');
  };
  const inicioAndar = (e) => {
    if (dedoAndar !== null) return;
    if (partida.correAuto) pararCorrida(t);  // mexeu no analógico: para de correr sozinho
    ctxAudio();
    dedoAndar = e.pointerId;
    [ox, oy] = pontoPalco(e);
    // analógico flutuante: aparece onde o dedo encostou e fica parado ali enquanto o dedo não soltar
    analog.style.left = ox + 'px';
    analog.style.top = oy + 'px';
    capturar(e.currentTarget, e.pointerId);
    e.preventDefault();
  };
  const moverAndar = (e) => {
    if (e.pointerId !== dedoAndar) return;
    const [px, py] = pontoPalco(e);
    const R = raio();
    let dx = (px - ox) / R, dy = (py - oy) / R;
    const len = Math.hypot(dx, dy);
    // a base fica parada onde o dedo encostou (até soltar); o dedo pode ir para qualquer lugar da tela e a
    // bolinha fica na borda, apontando para o lado do dedo
    if (len > 1) { dx /= len; dy /= len; }
    bola.style.transform = `translate(${dx * R * 0.55 / layout.analogico.s}px, ${dy * R * 0.55 / layout.analogico.s}px)`;
    partida.dedoXY = [dx, dy];
    if (partida.correAuto) {  // apertou correr com o dedo no analógico: mexendo o dedo, volta ao normal
      if (Math.hypot(dx - partida.correAuto.dx, dy - partida.correAuto.dy) < 0.25) return;
      pararCorrida(t);
    }
    motor.andar(dx, -dy, Math.hypot(dx, dy) > 0.93);  // empurrando até a borda (para qualquer lado): corre
  };
  const fimAndar = (e) => {
    if (e.pointerId !== dedoAndar) return;
    if (partida.correAuto) {  // correndo sozinho: soltar o dedo não para
      dedoAndar = null;
      if (bola) bola.style.transform = '';
      if (analog) posicionarPeca(analog, 'analogico');
      return;
    }
    soltarAnalogico();
  };
  for (const alvo of [zonaA, analog]) {
    if (!alvo) continue;
    alvo.addEventListener('pointerdown', inicioAndar);
    alvo.addEventListener('pointermove', moverAndar);
    alvo.addEventListener('pointerup', fimAndar);
    alvo.addEventListener('pointercancel', fimAndar);
  }
  // olhar: arrastar na metade direita (vários dedos ao mesmo tempo)
  const ult = new Map();
  zonaO.addEventListener('pointerdown', (e) => { ctxAudio(); ult.set(e.pointerId, [e.clientX, e.clientY]); capturar(zonaO, e.pointerId); });
  zonaO.addEventListener('pointermove', (e) => {
    const p = ult.get(e.pointerId);
    if (!p) return;
    olharTela(e.clientX - p[0], e.clientY - p[1]);
    ult.set(e.pointerId, [e.clientX, e.clientY]);
  });
  const soltaO = (e) => ult.delete(e.pointerId);
  zonaO.addEventListener('pointerup', soltaO);
  zonaO.addEventListener('pointercancel', soltaO);
  // atirar: segurar atira; arrastar o mesmo dedo também mira
  for (const id of ['#b-tiro', '#b-tiro2']) {
    const b = $(id, t);
    if (!b) continue;
    let px = 0, py = 0, dedo = null;
    b.addEventListener('pointerdown', (e) => {
      ctxAudio(); dedo = e.pointerId; px = e.clientX; py = e.clientY;
      capturar(b, e.pointerId); b.style.filter = 'brightness(1.3)'; motor.atirar(true);
    });
    b.addEventListener('pointermove', (e) => {
      if (e.pointerId !== dedo) return;
      olharTela(e.clientX - px, e.clientY - py); px = e.clientX; py = e.clientY;
    });
    const solta = (e) => { if (e.pointerId !== dedo) return; dedo = null; b.style.filter = ''; motor.atirar(false); };
    b.addEventListener('pointerup', solta);
    b.addEventListener('pointercancel', solta);
  }
  const botao = (id, f) => { const b = $(id, t); if (b) b.addEventListener('pointerdown', (e) => { e.preventDefault(); f(b); }); };
  botao('#b-mira', () => { partida.mirando = !ultimoHud.mirando; motor.mirar(partida.mirando); });
  botao('#b-pular', () => motor.pular());
  botao('#b-agachar', (b) => { partida.agachado = !partida.agachado; motor.agachar(partida.agachado); b.classList.toggle('ligado', partida.agachado); });
  botao('#b-granada', () => { if (!motor.granada() && (ultimoHud.granadas | 0) === 0) aviso('Sem granadas: compre na loja da base ($ 300)'); });
  botao('#b-kit', usarKit);
  botao('#b-recarregar', () => motor.recarregar());
  // correr: um toque e o boneco corre para a frente sozinho (para onde se olha); mexer no analógico ou tocar de novo, para
  botao('#b-correr', (b) => {
    if (partida.correAuto) { pararCorrida(t); return; }
    const [dx, dy] = dedoAndar !== null && partida.dedoXY ? partida.dedoXY : [0, 0];
    partida.correAuto = { dx, dy };
    b.classList.add('ligado');
    motor.andar(0, 1, true);
  });
  botao('#b-zoom-mais', () => motor.zoom(1));
  botao('#b-zoom-menos', () => motor.zoom(-1));
}

// Kit médico: tocar usa (2,8 s andando devagar, cura 70; atirar guarda); tocar de novo guarda. O anel do botão enche
// enquanto usa
function usarKit() {
  if (motor.kit()) return;
  const j = ultimoHud;
  if ((j.kits | 0) === 0) aviso('Sem kit médico: compre na loja da base ($ 400)');
  else if ((j.vida | 0) >= (j.vidaMax | 0)) aviso('Vida cheia');
}
function atualizarKit(t, j) {
  const b = $('#b-kit', t);
  if (!b) return;
  const kits = j.kits | 0, uso = typeof j.kit === 'number' ? j.kit : -1;
  hTx($('#n-kits', t), String(kits));
  b.classList.toggle('usando', uso >= 0);
  b.classList.toggle('vazio', uso < 0 && kits === 0);
  hSt(b.querySelector('.anel circle'), 'strokeDashoffset', (138.2 * (1 - Math.max(0, uso))).toFixed(1));
  const p = partida;
  if (p.kitsAntes !== undefined && !j.morto) {
    if (kits > p.kitsAntes && !p.loja) aviso('+1 kit médico', 1500);
    else if (kits < p.kitsAntes && p.kitUsoAntes >= 0) aviso('+70 de vida', 1500);
  }
  p.kitsAntes = kits;
  p.kitUsoAntes = uso;
}

function pararCorrida(t) {
  if (!partida || !partida.correAuto) return;
  partida.correAuto = null;
  const b = t && $('#b-correr', t);
  if (b) b.classList.remove('ligado');
  motor.andar(0, 0, false);
}

// ---------------- teclado e mouse (computador) ----------------
const teclas = new Set();
function enviarAndar() {
  if (!partida) return;
  const x = (teclas.has('KeyD') ? 1 : 0) - (teclas.has('KeyA') ? 1 : 0);
  const y = (teclas.has('KeyW') ? 1 : 0) - (teclas.has('KeyS') ? 1 : 0);
  const n = Math.hypot(x, y) || 1;
  motor.andar(x / n, y / n, teclas.has('ShiftLeft') || teclas.has('ShiftRight'));  // Shift corre para qualquer lado
}
addEventListener('keydown', (e) => {
  if (!partida || e.target.tagName === 'INPUT') return;
  if (e.code === 'Escape') { if (partida.loja) fecharLojaPartida(); else pausar(); return; }
  if (e.repeat) return;
  teclas.add(e.code);
  switch (e.code) {
    case 'Space': motor.pular(); e.preventDefault(); break;
    case 'KeyC': case 'ControlLeft': partida.agachado = !partida.agachado; motor.agachar(partida.agachado); break;
    case 'KeyR': motor.recarregar(); break;
    case 'KeyQ': case 'Digit1': case 'Digit2': motor.trocar(); break;
    case 'KeyG': motor.granada(); break;
    case 'KeyH': usarKit(); break;
    case 'KeyE': if (/Loja de armas/.test(ultimoHud.interagir || '')) abrirLojaPartida(); else motor.interagir(); break;
    case 'KeyV': if (!e.repeat) alternarMicrofone(); break;
  }
  enviarAndar();
});
addEventListener('keyup', (e) => {
  teclas.delete(e.code);
  enviarAndar();
});
addEventListener('blur', () => { teclas.clear(); if (partida) { motor.atirar(false); enviarAndar(); } });
(() => {
  const tela = document.getElementById('tela');
  const travado = () => document.pointerLockElement === tela;
  document.addEventListener('mousedown', (e) => {
    if (!partida || TOQUE || partida.loja || $('.camada')) return;
    if (e.target.closest('button, input, .slot')) return;
    ctxAudio();
    if (!travado()) { travarMouse(); return; }
    if (e.button === 0) motor.atirar(true);
    if (e.button === 2) motor.mirar(true);
  });
  addEventListener('mouseup', (e) => { if (!partida) return; if (e.button === 0) motor.atirar(false); if (e.button === 2) motor.mirar(false); });
  addEventListener('contextmenu', (e) => { if (partida) e.preventDefault(); });
  addEventListener('mousemove', (e) => {
    if (!partida || !travado()) return;
    const k = 0.9 * fatorOlhar();
    motor.olhar(e.movementX * k, (config.inverterY ? -e.movementY : e.movementY) * k);
  });
})();

// ---------------- pausa ----------------
function pausar() {
  if (!partida || partida.fim || $('.camada')) return;
  motor.atirar(false);
  if (document.pointerLockElement) document.exitPointerLock();
  const c = html(`<div class="camada fixo"><div class="janela" style="width:400px">
    <span class="t">PAUSA</span>
    ${ajusteHtml('sens', 'Câmera', 0.2, 3, 0.05)}${ajusteHtml('sensMira', 'Mirando', 0.2, 2, 0.05)}${ajusteHtml('sensLuneta', 'Luneta', 0.1, 1.5, 0.05)}
    ${ajusteHtml('opacidadeHud', 'Opacidade do HUD', 0.3, 1, 0.05, '', (v) => Math.round(v * 100) + '%')}
    <div class="linha" style="margin-top:4px"><button class="btn btn-fraco" id="p-sair">Sair da partida</button><span class="cresce"></span><button class="btn btn-ouro" id="p-voltar">Continuar</button></div>
  </div></div>`);
  palco.appendChild(c);
  ligarAjustes(c, { opacidadeHud: (v) => Math.round(v * 100) + '%' });
  $('#p-voltar', c).onclick = () => { c.remove(); if (!TOQUE) travarMouse(); };
  $('#p-sair', c).onclick = async () => {
    c.remove();
    if (await confirmar('Sair da partida?', partida.sala ? 'Você sai da sala também.' : 'O progresso desta partida não conta (vai para o histórico como "saiu").', 'Sair')) {
      registrarPartida(ultimoHud, { saiu: true });
      pararPartida(); sairDaSala(); telaInicio();
    }
  };
}

// Opacidade do HUD: um fator (0,3 a 1) por cima da transparência de cada peça (editor do HUD). Só o visual: o toque
// continua igual (filter não muda a área dos botões). Não vale para a mira do centro, os avisos e a luneta.
function aplicarOpacidadeHud() {
  const v = Math.min(1, Math.max(0.3, Number(config.opacidadeHud) || 1));
  const h = partida && partida.hud;
  if (h) h.style.setProperty('--hud-op', v);
  const ed = document.getElementById('editor-hud');
  if (ed) ed.style.setProperty('--hud-op', v);
}

// controle deslizante de configuração (usado na pausa e nas configurações)
function ajusteHtml(chave, nome, min, max, passo, dica = '', fmtValor = (v) => v.toFixed(2)) {
  return `<div class="ajuste" data-ajuste="${chave}" data-min="${min}" data-max="${max}"><span class="nome">${esc(nome)}${dica ? `<small>${esc(dica)}</small>` : ''}</span>
    <input type="range" min="${min}" max="${max}" step="${passo}" value="${config[chave]}"><span class="valor">${fmtValor(config[chave])}</span></div>`;
}
function ligarAjustes(raiz, fmtValores = {}) {
  for (const a of $$('[data-ajuste]', raiz)) {
    const k = a.dataset.ajuste, r = a.querySelector('input'), v = a.querySelector('.valor');
    r.oninput = () => {
      config[k] = parseFloat(r.value);
      v.textContent = (fmtValores[k] || ((x) => x.toFixed(2)))(config[k]);
      salvarConfig();
      if (k === 'volume') motor.volume(config.volume);
      if (k === 'opacidadeHud') { aplicarOpacidadeHud(); salvarConta(); }
    };
  }
}

// ---------------- loja de armas da partida (compra com o $ dos abates) ----------------
let lojaSel = null;
function abrirLojaPartida() {
  if (!partida) return;
  motor.interagir();
  motor.atirar(false);
  motor.andar(0, 0, false);
  const j = motor.loja();
  if (!j) { aviso('Vá até a base do seu time para abrir a loja'); return; }
  if (document.pointerLockElement) document.exitPointerLock();
  partida.loja = html(`<div id="loja-partida" class="fixo">
    <div class="linha"><span class="bebas" style="font-size:36px">LOJA DE ARMAS</span>
      <span class="etiqueta" style="background:${partida.time ? '#B45309' : '#1D4ED8'};color:#fff">${partida.time ? 'BANDIDOS' : 'POLÍCIA'}</span>
      <span class="dica">compra com o $ ganho na partida</span><span class="cresce"></span>
      <span class="chip" id="lp-dinheiro" style="color:#86EFAC;font-weight:800;font-size:14px">$ 0</span>
      <button class="voltar" id="lp-fechar" aria-label="Fechar">${ICONE.fechar}</button></div>
    <div class="linha cresce" style="align-items:stretch;gap:14px"><div class="lista-armas" id="lp-lista"></div><div class="detalhe cresce" id="lp-det"></div></div>
  </div>`);
  palco.appendChild(partida.loja);
  $('#lp-fechar', partida.loja).onclick = fecharLojaPartida;
  lojaSel = null;
  atualizarLojaPartida(true);
}
function fecharLojaPartida() {
  if (!partida || !partida.loja) return;
  partida.loja.remove();
  partida.loja = null;
  motor.lojaFechar();
  if (!TOQUE) travarMouse();
}
function atualizarLojaPartida(redesenhar) {
  const el = partida && partida.loja;
  if (!el) return;
  const j = motor.loja();
  if (!j) { fecharLojaPartida(); return; }
  const din = j.dinheiro | 0;
  $('#lp-dinheiro', el).textContent = '$ ' + fmt(din);
  const chave = JSON.stringify(j.itens) + din;
  if (!redesenhar && el.dataset.chave === chave) return;
  el.dataset.chave = chave;
  const itens = j.itens || [];
  if (lojaSel === null || !itens.some((i) => i.id === lojaSel)) lojaSel = (itens.find((i) => i.usando) || itens[0] || {}).id;
  const consumivel = (it) => it.arma === 'granada' || it.arma === 'kit';  // granada e kit médico: comprados por unidade
  const iconeDe = (it, tam) => (ICONE[it.arma] || '').replace(/width="24" height="24"/, `width="${tam}" height="${tam}"`);
  const img = (it) => (consumivel(it) ? '' : `armas/${it.arma}${conta.skinArma(it.arma) ? '_' + conta.skinArma(it.arma) : ''}.png`);
  $('#lp-lista', el).innerHTML = itens.map((it) => {
    // as 2 armas que leva aparecem como 1ª e 2ª (a da mão em destaque)
    const estado = it.vaga === 0 || it.vaga === 1 ? `<span class="${it.usando ? 'azul' : 'verde'}" style="font-size:12px">${it.vaga + 1}ª arma${it.usando ? ' · mão' : ''}</span>`
      : it.usando ? '<span class="azul" style="font-size:12px">usando</span>'
      : it.tem ? '<span class="verde" style="font-size:12px">sua</span>'
      : `<span style="color:${din >= it.preco ? '#86EFAC' : '#FCA5A5'}">$ ${fmt(it.preco)}</span>`;
    const icone = consumivel(it) ? `<span style="width:68px;display:flex;justify-content:center">${iconeDe(it, 24)}</span>` : `<img src="${img(it)}" alt="">`;
    return `<div class="linha-arma ${it.id === lojaSel ? 'sel' : ''}" data-id="${it.id}">${icone}<span class="cresce">${esc(it.nome)}</span>${estado}</div>`;
  }).join('');
  for (const d of $$('.linha-arma', el)) d.onclick = () => { lojaSel = Number(d.dataset.id); atualizarLojaPartida(true); };
  const it = itens.find((i) => i.id === lojaSel);
  if (!it) return;
  const det = $('#lp-det', el);
  const ficha = it.arma === 'granada'
    ? `Até 4 m: abate na hora · 4 a 8 m: 100 até 20 de dano · explode 3 s depois de jogar · você tem ${it.qtd}/${it.max}`
    : it.arma === 'kit'
      ? `Cura 70 de vida em 2,8 s (anda devagar; atirar guarda o kit) · quem você abate pode deixar um · você tem ${it.qtd}/${it.max}`
      : `${it.dano} de dano no corpo, ${it.cabeca} na cabeça · ${it.tiros} tiros para abater · pente ${it.pente}`;
  const barras = consumivel(it) ? '' : `<div class="barras">
      <span>Dano</span><span class="t"><i style="width:${Math.round(it.barra_dano * 100)}%;background:#F87171"></i></span>
      <span>Cadência</span><span class="t"><i style="width:${Math.round(it.barra_cadencia * 100)}%;background:#FBBF24"></i></span>
      <span>Precisão</span><span class="t"><i style="width:${Math.round(it.barra_precisao * 100)}%;background:#60A5FA"></i></span></div>`;
  let botao;
  if (consumivel(it)) botao = it.qtd >= it.max ? `<button class="btn btn-escuro" disabled>JÁ TEM ${it.max} ${it.arma === 'kit' ? 'KITS' : 'GRANADAS'}</button>`
    : din >= it.preco ? `<button class="btn btn-ouro" id="lp-acao">COMPRAR POR $ ${fmt(it.preco)}</button>` : `<button class="btn" disabled style="background:#4B1D1D;color:#FCA5A5">FALTAM $ ${fmt(it.preco - din)}</button>`;
  else if (!it.tem && din < it.preco) botao = `<button class="btn" disabled style="background:#4B1D1D;color:#FCA5A5;font-weight:800">FALTAM $ ${fmt(it.preco - din)}</button>`;
  else {
    // arma: vai na 1ª ou na 2ª arma (leva 2, qualquer combinação: 2 fuzis, fuzil e Sub, fuzil e Doze...)
    const vagas = j.vagas || [];
    botao = `<div class="vagas">${[0, 1].map((v) => {
      const atual = vagas[v] || {};
      const aqui = it.vaga === v, naMao = aqui && it.usando;
      const titulo = naMao ? `${v + 1}ª ARMA ✓` : aqui ? `PEGAR A ${v + 1}ª ARMA` : it.vaga === 1 - v ? `PÔR NA ${v + 1}ª ARMA`
        : `${it.tem ? 'USAR' : 'COMPRAR'} NA ${v + 1}ª ARMA`;
      const sub = naMao ? 'está na mão' : aqui ? 'está guardada' : it.vaga === 1 - v ? `troca de lugar com a ${atual.nome || 'outra'}`
        : atual.arma ? `no lugar da ${atual.nome}` : 'vaga livre';
      const cor = naMao ? 'btn-escuro' : it.tem ? 'btn-azul' : 'btn-ouro';
      return `<button class="btn ${cor}" data-vaga="${v}"${naMao ? ' disabled' : ''}><b>${titulo}</b><small>${esc(sub)}</small></button>`;
    }).join('')}</div>`;
  }
  det.innerHTML = `<div class="linha"><span class="bebas cresce" style="font-size:34px">${esc(it.nome.toUpperCase())}</span>
      <span style="font-weight:800;font-size:16px;color:${it.tem ? '#93C5FD' : din >= it.preco ? '#86EFAC' : '#FCA5A5'}">${it.tem && !consumivel(it) ? 'SUA' : '$ ' + fmt(it.preco)}</span></div>
    <div class="previa">${consumivel(it) ? iconeDe(it, 90) : `<img src="${img(it)}" alt="${esc(it.nome)}">`}</div>
    <span class="dica">${esc(ficha)}</span>${barras}${botao}`;
  const acao = $('#lp-acao', det);
  if (acao) acao.onclick = () => { aviso(motor.lojaComprar(it.id, -1) || 'Pronto'); atualizarLojaPartida(true); };
  for (const b of $$('[data-vaga]', det)) b.onclick = () => { aviso(motor.lojaComprar(it.id, Number(b.dataset.vaga)) || 'Pronto'); atualizarLojaPartida(true); };
}

// ---------------- editor do HUD: arrastar, tamanho e transparência de cada botão ----------------
function abrirEditorHud(aoSair) {
  const ed = mostrar(html(`<div id="editor-hud" class="tela" style="background:rgba(8,11,18,.55);padding:0">
    <div id="hud" style="pointer-events:none">
      <div id="vida" class="caixa">${ICONE.coracao}<div class="trilho"><div class="barra" style="width:72%"></div></div><b>72</b></div>
      <div id="placar"><div class="faixa"><div class="pol"><span class="rot">POLÍCIA</span><span class="num">6</span></div><div class="relogio">7:42</div><div class="ban"><span class="num">4</span><span class="rot">BANDIDOS</span></div></div></div>
      <canvas id="mira" width="128" height="128" style="width:64px;height:64px"></canvas>
    </div>
    ${Object.keys(PECAS).map((id) => pecaHtml(id).replace('class="peca', 'class="peca editavel')).join('')}
    <div class="barra"><span class="dica" id="ed-nome" style="width:110px;color:#F3F4F6;font-weight:800">Toque num botão</span>
      <span class="dica">Tamanho</span><input type="range" id="ed-tam" min="0.6" max="1.6" step="0.05" value="1">
      <span class="dica">Visível</span><input type="range" id="ed-opa" min="0.3" max="1" step="0.05" value="1">
      <button class="btn btn-fraco" id="ed-padrao" style="height:36px">Padrão</button>
      <button class="btn btn-fraco" id="ed-cancelar" style="height:36px">Cancelar</button>
      <button class="btn btn-ouro" id="ed-salvar" style="height:36px">Salvar</button></div>
  </div>`), 'editor-hud');
  const copia = JSON.parse(JSON.stringify(layout));
  desenharMira($('#mira', ed), false, false, false);
  desenharMinimapa($('#minimapa', ed), [[-8, 10, 0], [12, -6, 0], [4, 26, 1]], 0);
  $$('.slot', ed).forEach((sl, i) => { sl.querySelector('img').src = i ? 'armas/ak47.png' : 'armas/m4a1.png'; sl.querySelector('span').textContent = '30 / 90'; });
  let sel = null;
  const pecas = $$('.peca[data-peca]', ed);
  for (const p of pecas) {
    p.classList.remove('so-toque');  // no editor aparecem todas, até no computador
    p.style.display = 'flex';
    p.style.pointerEvents = 'auto';
    for (const filho of $$('*', p)) filho.style.pointerEvents = 'none';
  }
  posicionarTodas(ed);
  const escolher = (p) => {
    sel = p ? p.dataset.peca : null;
    for (const q of pecas) q.classList.toggle('sel', q === p);
    $('#ed-nome', ed).textContent = sel ? PECAS[sel].nome : 'Toque num botão';
    $('#ed-tam', ed).value = sel ? layout[sel].s : 1;
    $('#ed-opa', ed).value = sel ? layout[sel].o : 1;
  };
  for (const p of pecas) {
    let arrastando = null;
    p.addEventListener('pointerdown', (e) => {
      e.preventDefault();
      escolher(p);
      const L = larguraPalco(), A = alturaPalco();
      arrastando = { id: e.pointerId, dx: e.clientX / escala - layout[p.dataset.peca].x * L, dy: e.clientY / escala - layout[p.dataset.peca].y * A };
      capturar(p, e.pointerId);
    });
    p.addEventListener('pointermove', (e) => {
      if (!arrastando || e.pointerId !== arrastando.id) return;
      const L = larguraPalco(), A = alturaPalco(), id = p.dataset.peca;
      layout[id].x = Math.min(0.98, Math.max(0.02, (e.clientX / escala - arrastando.dx) / L));
      layout[id].y = Math.min(0.97, Math.max(0.03, (e.clientY / escala - arrastando.dy) / A));
      posicionarPeca(p, id);
    });
    const solta = () => { arrastando = null; };
    p.addEventListener('pointerup', solta);
    p.addEventListener('pointercancel', solta);
  }
  $('#ed-tam', ed).oninput = (e) => { if (!sel) return; layout[sel].s = parseFloat(e.target.value); posicionarPeca($(`[data-peca="${sel}"]`, ed), sel); };
  $('#ed-opa', ed).oninput = (e) => { if (!sel) return; layout[sel].o = parseFloat(e.target.value); posicionarPeca($(`[data-peca="${sel}"]`, ed), sel); };
  $('#ed-padrao', ed).onclick = () => {
    for (const k in PECAS) layout[k] = { x: PECAS[k].x, y: PECAS[k].y, s: 1, o: 1 };
    posicionarTodas(ed);
    escolher(null);
  };
  $('#ed-cancelar', ed).onclick = () => { layout = copia; aoSair(); };
  $('#ed-salvar', ed).onclick = () => { salvarLayout(); aviso('HUD salvo'); aoSair(); };
}

// ---------------- medidor: FPS, tempo do quadro (média e o pior do último segundo) e ping ----------------
let pingMs = null, ultimoMedidor = 0;
function atualizarMedidor() {
  const el = partida && partida.hud && $('#medidor', partida.hud);
  if (!el) return;
  el.style.display = config.medidor ? '' : 'none';
  if (!config.medidor || Date.now() - ultimoMedidor < 500) return;
  ultimoMedidor = Date.now();
  const d = motor.desempenho && motor.desempenho();
  if (!d) return;
  const cor = d.fps >= 28 ? '#86EFAC' : d.fps >= 20 ? '#FCD34D' : '#F87171';
  const corPior = d.pior > 60 ? '#F87171' : d.pior > 45 ? '#FCD34D' : '#D1D5DB';
  const ping = partida.sala ? ` · <span style="color:${pingMs == null ? '#9CA3AF' : pingMs < 120 ? '#86EFAC' : pingMs < 250 ? '#FCD34D' : '#F87171'}">ping ${pingMs == null ? '—' : Math.round(pingMs) + ' ms'}</span>` : '';
  el.innerHTML = `<b style="color:${cor}">${d.fps} FPS</b> · ${d.ms.toFixed(1)} ms · <span style="color:${corPior}">pior ${Math.round(d.pior)} ms</span>${ping}`;
}

// ---------------- partida ao vivo (servidor) + chat de voz ----------------
let ws = null, enviandoTimer = null, voz = null, viaFirebase = null, pingTimer = null;
function ligarAoVivo(s, time, br = false) {
  const rede = () => partida && partida.hud && $('#rede', partida.hud);
  const status = (txt, ok) => { const r = rede(); if (r) { r.textContent = '● ' + txt; r.style.color = ok ? '#86EFAC' : '#FCD34D'; } };
  status('conectando ao servidor…', false);
  voz = new ChatDeVoz((pcm) => { if (ws && ws.readyState === 1 && ws.bufferedAmount < 32768) ws.send(PROTO.codificarVoz(pcm)); });
  const base = SERVIDOR.replace(/^http/, 'ws');
  const url = `${base}/partida?sala=${encodeURIComponent(s.codigo)}&id=${encodeURIComponent(fb.uid)}&time=${time}&v=${PROTO.VERSAO}${br ? '&modo=br' : ''}&plat=${PLATAFORMA}`;
  let vagas = {};  // número da vaga no pacote -> id da pessoa (o servidor manda quando alguém entra ou sai)
  // a 2ª arma (a guardada no corpo) vai num evento "armas": o pacote de 22 bytes só leva a da mão (e a 0.93
  // ignora o evento). Manda quando muda e de novo quando alguém entra na sala (null = mandar de novo)
  let w2Enviada = null;
  let tentativas = 0, abriuUmaVez = false;
  const inicio = Date.now();
  const conectar = () => {
    if (!partida || viaFirebase) return;
    ws = new WebSocket(url);
    ws.binaryType = 'arraybuffer';
    ws.onopen = () => { tentativas = 0; abriuUmaVez = true; w2Enviada = null; status('ao vivo', true); };
    // ping: o servidor devolve só para quem mandou ({"k":"pg"}); mede ida e volta
    clearInterval(pingTimer);
    pingTimer = setInterval(() => { if (ws && ws.readyState === 1) ws.send(JSON.stringify({ k: 'pg', t: performance.now(), de: fb.uid })); }, 2000);
    ws.onmessage = (ev) => {
      if (typeof ev.data !== 'string') {
        const b = new Uint8Array(ev.data);
        if (b[0] === PROTO.T_ESTADO && b.length > 2) {  // os lutadores da sala que mudaram, num pacote só
          const out = PROTO.decodificarEstados(b, vagas);
          for (const k in out) { motor.redeAplicar(JSON.stringify(out)); break; }
        } else if (b[0] === PROTO.T_VOZ && b.length > 2 && voz) voz.receber(b[1], b.subarray(2));
        return;
      }
      try {
        const j = JSON.parse(ev.data);
        if (j.k === 'pg') { if (j.de === fb.uid) pingMs = performance.now() - j.t; return; }
        if (j.k === 'vagas') { vagas = j.d || {}; w2Enviada = null; }
        else if (j.k === 'ev') motor.redeEvento(JSON.stringify(j.d));
      } catch (_) {}
    };
    ws.onclose = (ev) => {
      if (!partida || viaFirebase) return;
      if (ev.code === 4003) { status('atualize o jogo para jogar online', false); aviso('Atualize o Favela Strike para jogar online'); return; }
      if (ev.code === 4004) { status('servidores cheios, tentando de novo…', false); setTimeout(conectar, 8000); return; }
      status('reconectando…', false);
      if (!abriuUmaVez && Date.now() - inicio > 25000) { usarFirebase(s); return; }  // servidor dormindo/fora: Firebase
      if (++tentativas <= 12) setTimeout(conectar, Math.min(5000, 800 * tentativas));
    };
  };
  conectar();
  // 20 vezes por segundo: o meu estado (22 bytes; parado não manda de novo, só a cada 250 ms) e os eventos
  // (tiros que acertaram, abates, granadas)
  let ultimoEstado = null, ultimoEnvio = 0;
  enviandoTimer = setInterval(() => {
    if (!ws || ws.readyState !== 1) return;
    try {
      const st = JSON.parse(motor.redeColetar() || '{}');
      const id = st[fb.uid] ? fb.uid : Object.keys(st)[0], meu = st[id];
      if (meu) {
        const b = PROTO.codificarEstado(meu), agora = Date.now();
        const igual = ultimoEstado && ultimoEstado.length === b.length && ultimoEstado.every((x, i) => x === b[i]);
        if ((!igual || agora - ultimoEnvio >= 250) && ws.bufferedAmount < 32768) { ws.send(b); ultimoEstado = b; ultimoEnvio = agora; }
        if (typeof meu.w2 === 'string' && meu.w2 !== w2Enviada && ws.bufferedAmount < 32768) {
          ws.send(JSON.stringify({ k: 'ev', d: { t: 'armas', id, w2: meu.w2 } }));
          w2Enviada = meu.w2;
        }
      }
    } catch (_) {}
    try { for (const e of JSON.parse(motor.redeEventos() || '[]')) ws.send(JSON.stringify({ k: 'ev', d: e })); } catch (_) {}
  }, 50);
}

// Sem o servidor: estado e eventos pelo Firebase (mais devagar, sem voz)
function usarFirebase(s) {
  viaFirebase = { ouvintes: [] };
  if (ws) { try { ws.close(); } catch (_) {} ws = null; }
  clearInterval(enviandoTimer);
  const r = partida && partida.hud && $('#rede', partida.hud);
  if (r) { r.textContent = '● ao vivo (Firebase, sem voz)'; r.style.color = '#86EFAC'; }
  viaFirebase.ouvintes.push(fb.ouvir(`salas/${s.codigo}/est`, (ev, sub, dado) => {
    const out = {};
    if (sub === '/') Object.assign(out, dado || {});
    else if (!sub.slice(1).includes('/') && dado) out[sub.slice(1)] = dado;
    if (Object.keys(out).length) motor.redeAplicar(JSON.stringify(out));
  }));
  const vistos = new Set();
  viaFirebase.ouvintes.push(fb.ouvir(`salas/${s.codigo}/ev`, (_ev, sub, dado) => {
    const itens = sub === '/' ? Object.entries(dado || {}).sort() : dado ? [[sub.slice(1), dado]] : [];
    for (const [k, v] of itens) { if (vistos.has(k) || v.cel === fb.uid) continue; vistos.add(k); motor.redeEvento(JSON.stringify(v)); }
  }));
  enviandoTimer = setInterval(() => {
    // (um estado que não abre não pode derrubar o resto do envio: os eventos abaixo se perdiam)
    try {
      const st = motor.redeColetar();
      if (st && st.length > 2) fb.patch(`salas/${s.codigo}/est`, JSON.parse(st)).catch(() => {});
    } catch (_) {}
    try { for (const e of JSON.parse(motor.redeEventos() || '[]')) fb.post(`salas/${s.codigo}/ev`, { ...e, cel: fb.uid }).catch(() => {}); } catch (_) {}
  }, 150);
}

function desligarAoVivo() {
  clearInterval(enviandoTimer);
  clearInterval(pingTimer);
  pingMs = null;
  enviandoTimer = null;
  if (ws) { try { ws.close(1000, 'saiu'); } catch (_) {} ws = null; }
  if (viaFirebase) { for (const o of viaFirebase.ouvintes) o.fechar(); viaFirebase = null; }
  if (voz) { voz.desligar(); voz = null; }
}

// Microfone aberto: liga e fica transmitindo até desligar (o botão fica aceso e mostra "MIC ABERTO")
function alternarMicrofone() {
  if (!voz) return;
  const ligar = !voz.falando;
  voz.falar(ligar).then((ok) => mostrarMicrofone(ok && ligar));
}
function mostrarMicrofone(aberto) {
  const b = partida && partida.hud && $('#b-falar', partida.hud);
  if (b) { b.classList.toggle('ligado', aberto); b.setAttribute('aria-pressed', aberto ? 'true' : 'false'); }
  if (partida && partida.hud) {
    let tag = $('#mic-aberto', partida.hud);
    if (aberto && !tag) {
      tag = document.createElement('div');
      tag.id = 'mic-aberto';
      tag.className = 'mic-aberto';
      tag.textContent = '● MIC ABERTO';
      partida.hud.appendChild(tag);
    } else if (!aberto && tag) tag.remove();
  }
}

// Chat de voz: 8 kHz μ-law, pacotes de 20 ms (o mesmo formato do servidor), captura em blocos de ~11 ms e no máximo
// 0,2 s de fila tocando (tempo real). Microfone aberto: ligado, transmite sem
// parar; desligado, o microfone é solto (o sistema apaga o aviso de gravação). Uma captura só por vez.
class ChatDeVoz {
  constructor(enviar) { this.enviar = enviar; this.ouvindo = true; this.falando = false; this.prox = {}; this.mic = null; this.abrindo = null; }
  static dec(u) { u = ~u & 0xFF; let s = ((u & 0x0F) << 3) + 0x84; s <<= (u & 0x70) >> 4; return (u & 0x80 ? 0x84 - s : s - 0x84) / 32768; }
  static cod(x) {
    let s = Math.max(-32635, Math.min(32635, Math.round(x * 32767))), sinal = 0;
    if (s < 0) { s = -s; sinal = 0x80; }
    s += 0x84;
    let exp = 7;
    for (let m = 0x4000; exp > 0 && !(s & m); m >>= 1) exp--;
    return ~(sinal | (exp << 4) | ((s >> (exp + 3)) & 0x0F)) & 0xFF;
  }
  receber(quem, dados) {
    const a = ctxAudio();
    if (!a || !this.ouvindo || config.volumeVoz <= 0) return;
    const buf = a.createBuffer(1, dados.length, 8000);
    const ch = buf.getChannelData(0);
    for (let i = 0; i < dados.length; i++) ch[i] = ChatDeVoz.dec(dados[i]) * config.volumeVoz;
    const src = a.createBufferSource();
    src.buffer = buf;
    src.connect(a.destination);
    // fila de cada pessoa: começa 50 ms à frente (folga contra a internet oscilando) e nunca passa de 0,2 s. Antes,
    // depois de um engasgo da internet os pacotes chegavam todos juntos, a fila ficava com segundos de áudio e a
    // voz seguia atrasada para sempre; agora o que passa do limite é descartado e a fala volta ao tempo real
    const fila = (this.prox[quem] || 0) - a.currentTime;
    if (fila > 0.2) return;
    const quando = Math.max(this.prox[quem] || 0, a.currentTime + 0.05);
    src.start(quando);
    this.prox[quem] = quando + buf.duration;
  }
  // liga (true) ou desliga (false) o microfone; devolve se ficou como pedido
  async falar(on) {
    this.falando = on;
    if (!on) { this.soltarMic(); return true; }
    if (this.mic) return true;
    if (this.abrindo) return this.abrindo;  // já pedindo o microfone: não abre outra captura
    this.abrindo = this.abrirMic().finally(() => { this.abrindo = null; });
    return this.abrindo;
  }
  async abrirMic() {
    try {
      const a = ctxAudio();
      const stream = await navigator.mediaDevices.getUserMedia({ audio: { echoCancellation: true, noiseSuppression: true, autoGainControl: true } });
      const fonte = a.createMediaStreamSource(stream);
      const proc = a.createScriptProcessor(512, 1, 1);  // blocos de ~11 ms (eram 2048, ~43 ms esperando antes de mandar)
      const passo = a.sampleRate / 8000;
      let pos = 0, n = 0;
      const quadro = new Uint8Array(160);
      proc.onaudioprocess = (ev) => {
        if (!this.falando) return;
        const x = ev.inputBuffer.getChannelData(0);
        for (; pos < x.length; pos += passo) {
          quadro[n++] = ChatDeVoz.cod(x[Math.floor(pos)]);
          if (n === 160) { this.enviar(quadro.slice(0)); n = 0; }
        }
        pos -= x.length;
      };
      fonte.connect(proc);
      const mudo = a.createGain();
      mudo.gain.value = 0;
      proc.connect(mudo).connect(a.destination);
      if (!this.falando) { stream.getTracks().forEach((t) => t.stop()); proc.disconnect(); fonte.disconnect(); return false; }  // desligou enquanto abria
      this.mic = { stream, proc, fonte };
      return true;
    } catch (e) { this.falando = false; aviso('Microfone bloqueado: libere o microfone para falar'); return false; }
  }
  soltarMic() {
    if (!this.mic) return;
    this.mic.stream.getTracks().forEach((t) => t.stop());
    this.mic.proc.onaudioprocess = null;
    this.mic.proc.disconnect();
    this.mic.fonte.disconnect();
    this.mic = null;
  }
  desligar() {
    this.falando = false;
    this.soltarMic();
    mostrarMicrofone(false);
  }
}

// ---------------- aquecimento e equipamento ----------------
// Antes de valer: faixa com o tempo, todo mundo troca tiro (nada conta) e o jogador escolhe a arma principal.
// No fim, todos voltam para o começo e a partida começa valendo.
function atualizarAquecimento(t, j) {
  const el = $('#aquec', t);
  if (!el) return;
  const s = j.aquecimento | 0;
  if (s > 0) {
    el.hidden = false;
    $('#aq-t', el).textContent = `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`;
    if (!partida.aquecViu) { partida.aquecViu = true; abrirEquipamento(); }  // abre sozinho no começo
    const eq = $('#equipamento');
    if (eq) { const r = $('#eq-tempo', eq); if (r) r.textContent = `começa a valer em ${s} s`; }
  } else if (!el.hidden) {
    el.hidden = true;
    fecharEquipamento();
    aviso(partida.modo === 1 ? 'VALENDO! A zona vai fechar' : 'VALENDO! A partida começou', 2600);
  }
}
function abrirEquipamento() {
  if (!partida || $('#equipamento')) return;
  motor.atirar(false);
  if (document.pointerLockElement) document.exitPointerLock();
  const c = html(`<div class="camada fixo" id="equipamento"><div class="janela equipamento">
    <div class="linha" style="align-items:center;gap:10px"><span class="bebas" style="font-size:30px">EQUIPAMENTO</span>
      <span class="dica cresce" id="eq-tempo"></span><button class="voltar" id="eq-fechar" aria-label="Fechar">${ICONE.fechar}</button></div>
    <span class="dica" style="font-size:11px;font-weight:800;letter-spacing:2px">1ª ARMA <span style="font-weight:600;letter-spacing:0">· a 2ª você escolhe na loja de armas da base</span></span>
    <div class="equip-grade" id="eq-armas"></div>
    <div class="linha equip-fixos"><span>+ 2 granadas</span><span class="cresce"></span>
      <button class="btn btn-ouro" id="eq-ok">PRONTO</button></div>
  </div></div>`);
  palco.appendChild(c);
  const desenhar = () => {
    const atual = ((ultimoHud.armas || [])[0] || {}).arma || partida.arma;
    $('#eq-armas', c).innerHTML = ARMAS.filter((a) => a.key !== 'tt33').map((a) => {
      const sk = conta.skinArma(a.key);
      return `<button class="equip-arma ${a.key === atual ? 'sel' : ''}" data-arma="${a.key}">
        <img src="armas/${a.key}${sk ? '_' + sk : ''}.png" alt="" onerror="this.src='armas/${a.key}.png'">
        <b>${esc(a.nome)}</b><span>${a.key === atual ? '✓ equipada' : sk ? '★ com a sua skin' : a.luneta ? 'com luneta' : a.tipo ? a.tipo : 'pente ' + a.pente}</span></button>`;
    }).join('');
    for (const b of $$('[data-arma]', c)) b.onclick = () => {
      const k = b.dataset.arma;
      motor.equipar(k);
      guardado.set('arma_inicial', k);
      partida.arma = k;
      if (ultimoHud.armas && ultimoHud.armas[0]) ultimoHud.armas[0].arma = k;
      desenhar();
    };
  };
  desenhar();
  $('#eq-fechar', c).onclick = fecharEquipamento;
  $('#eq-ok', c).onclick = fecharEquipamento;
}
function fecharEquipamento() {
  const c = $('#equipamento');
  if (!c) return;
  c.remove();
  if (!TOQUE && partida) travarMouse();
}

// ---------------- avisos de abate ----------------
// A cada abate: faixa no meio da tela (ABATE / NA CABEÇA / DUPLO / TRIPLO ... / sequência sem cair) e um som curto.
// Guarda a maior sequência e o maior multi-abate da partida (vão para o histórico e para a carreira).
const NOMES_MULTI = ['', '', 'ABATE DUPLO', 'ABATE TRIPLO', 'ABATE QUÁDRUPLO', 'MASSACRE'];
const NOMES_SEQ = { 3: 'EM SEQUÊNCIA', 5: 'IMPARÁVEL', 7: 'DOMINANDO O MORRO', 10: 'LENDA DA FAVELA', 15: 'INTOCÁVEL' };
function avisosDeAbate(t, j) {
  const p = partida;
  if (!p) return;
  const ab = j.abates | 0, cab = j.cabecas | 0, mo = j.mortes | 0;
  if (p.abAntes === undefined || ab < p.abAntes || j.aquecimento > 0) {  // começo (ou fim do aquecimento): só sincroniza
    p.abAntes = ab; p.cabAntes = cab; p.moAntes = mo; p.seq = 0; p.multi = 0; p.ultAbate = 0;
    p.maiorSeq = p.maiorSeq || 0; p.multiMax = p.multiMax || 0;
    return;
  }
  if (mo > p.moAntes) p.seq = 0;  // caiu: a sequência zera
  p.moAntes = mo;
  if (ab <= p.abAntes) return;
  const agora = Date.now();
  const novos = ab - p.abAntes, cabeca = cab > p.cabAntes;
  p.abAntes = ab; p.cabAntes = cab;
  p.multi = agora - p.ultAbate < 4500 ? p.multi + novos : novos;
  p.ultAbate = agora;
  p.seq += novos;
  p.maiorSeq = Math.max(p.maiorSeq, p.seq);
  p.multiMax = Math.max(p.multiMax, p.multi);
  let titulo = cabeca ? 'NA CABEÇA!' : 'ABATE', classe = cabeca ? 'cabeca' : '';
  if (p.multi >= 2) { titulo = NOMES_MULTI[Math.min(p.multi, 5)]; classe = 'multi'; }
  else if (NOMES_SEQ[p.seq]) { titulo = NOMES_SEQ[p.seq]; classe = 'seq'; }
  const sub = [`+${XP_ABATE * novos} XP`, p.seq >= 2 ? `${p.seq} seguidos` : '', cabeca && p.multi >= 2 ? 'na cabeça' : ''].filter(Boolean).join(' · ');
  let el = $('#aviso-abate', t);
  if (!el) { el = document.createElement('div'); el.id = 'aviso-abate'; t.appendChild(el); }
  el.className = classe;
  el.innerHTML = `<span class="bebas">${titulo}</span><small>${sub}</small>`;
  void el.offsetWidth;  // reinicia a animação
  el.classList.add('mostra');
  clearTimeout(p.avisoT);
  p.avisoT = setTimeout(() => el.classList.remove('mostra'), 1600);
  somDeAbate(cabeca, p.multi);
}
// som curto feito na hora (sem arquivo): duas notas; mais agudo na cabeça, sobe a cada abate do multi
function somDeAbate(cabeca, multi) {
  const a = audio;
  if (!a || volumeSons <= 0) return;
  const base = cabeca ? 1046 : 784, passo = Math.min(multi, 5) - 1;
  [0, 0.07].forEach((atraso, i) => {
    const o = a.createOscillator(), g = a.createGain();
    o.type = 'triangle';
    o.frequency.value = base * Math.pow(1.122, passo + i * 2);
    const t0 = a.currentTime + atraso;
    g.gain.setValueAtTime(0.0001, t0);
    g.gain.exponentialRampToValueAtTime(0.16 * volumeSons, t0 + 0.012);
    g.gain.exponentialRampToValueAtTime(0.0001, t0 + 0.16);
    o.connect(g); g.connect(a.destination);
    o.start(t0); o.stop(t0 + 0.18);
  });
}
