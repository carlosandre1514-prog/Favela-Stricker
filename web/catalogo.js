// Favela Strike — catálogo do mercado (moedas): skins de arma e personagens. O mesmo arquivo no jogo (APK e site) e
// no servidor (servidor/social.js confere o preço e se o item pode ser presente). desde: versão do jogo em que a skin
// entrou (a vitrine da tela inicial mostra primeiro as novidades).
'use strict';
// Skins de arma (mercado, com moedas): só mudam o visual, não o dano. As com modelo: a arma inteira é outra (modelo
// próprio feito na Meshy, shaders/kit/armas/<arma>_<skin>.glb), com o mesmo dano e o mesmo som da arma
var SKINS_ARMA = [
  { arma: 'smg', key: 'mecha_zero', nome: 'Sub 9mm Mecha Zero', raridade: 'lendaria', preco: 2000, modelo: true, desde: 83 },
  { arma: 'ak47', key: 'cosmica', nome: 'AK-47 Energia Cósmica', raridade: 'lendaria', preco: 2200, modelo: true, desde: 54 },
  { arma: 'm4a1', key: 'dragao_raio', nome: 'M4A1 Dragão Relâmpago', raridade: 'lendaria', preco: 2200, modelo: true, desde: 54 },
  { arma: 'm4a1', key: 'mitica', nome: 'M4A1 Mítica', raridade: 'lendaria', preco: 2000, modelo: true, desde: 54 },
  { arma: 'ak47', key: 'dragao_azul', nome: 'AK-47 Dragão Azul', raridade: 'lendaria', preco: 1800, desde: 40 },
  { arma: 'ak47', key: 'dourada', nome: 'AK-47 Dourada', raridade: 'lendaria', preco: 1499, desde: 40 },
  { arma: 'ak47', key: 'dragao', nome: 'AK-47 Dragão', raridade: 'epica', preco: 899, desde: 40 },
  { arma: 'm4a1', key: 'neon', nome: 'M4A1 Neon', raridade: 'rara', preco: 499, desde: 40 },
  { arma: 'm4a1', key: 'urbana', nome: 'M4A1 Urbana', raridade: 'comum', preco: 199, desde: 40 },
  { arma: 'ak47', key: 'deserto', nome: 'AK-47 Deserto', raridade: 'comum', preco: 199, desde: 40 },
];
// Personagens (skins de personagem): os modelos da Meshy (motor: jogo/Partida.cpp kSkins, na mesma ordem: n é o
// número que o motor recebe). Numa lista só: qualquer lado usa qualquer um (os colegas do time aparecem com o nome
// verde em cima da cabeça); a pessoa escolhe no Armário e vale em todas as partidas até trocar lá. preco 0: grátis,
// já vem no armário de todo mundo (o Rei Sombrio: todo jogador começa com ele; precisa ficar pelo menos um grátis);
// com preço: se compra no mercado (moedas, pelo servidor). Preços e raridades da 0.93 (definidos pelo dono do jogo).
// time e i: o lado e o número dentro do lado de antes da 0.93 (a sala manda junto, para o celular de quem ainda está
// numa versão mais velha).
var ROUPAS = [
  { key: 'bope', nome: 'BOPE', time: 0, i: 0, preco: 300, raridade: 'comum' },
  { key: 'guardiao', nome: 'Guardião Celestial', time: 0, i: 1, preco: 500, raridade: 'rara' },
  { key: 'samurai', nome: 'Samurai Carmesim', time: 0, i: 2, preco: 450, raridade: 'rara' },
  { key: 'kitsune', nome: 'Kitsune', time: 0, i: 3, preco: 2000, raridade: 'epica' },
  { key: 'poseidon', nome: 'Poseidon', time: 0, i: 4, preco: 1900, raridade: 'epica' },
  { key: 'rei_sombrio', nome: 'Rei Sombrio', time: 1, i: 0, preco: 0, raridade: 'comum' },
  { key: 'cria', nome: 'Cria da Quebrada', time: 1, i: 1, preco: 250, raridade: 'comum' },
  { key: 'lobo', nome: 'Lobo da Madrugada', time: 1, i: 2, preco: 2000, raridade: 'epica' },
  { key: 'anubis', nome: 'Anúbis', time: 1, i: 3, preco: 2500, raridade: 'lendaria' },
  { key: 'oni', nome: 'Oni', time: 1, i: 4, preco: 1900, raridade: 'epica' },
  { key: 'farao', nome: 'Faraó Amaldiçoado', time: 1, i: 5, preco: 2500, raridade: 'lendaria' },
];
ROUPAS.forEach((r, n) => { r.n = n; });
// Compras e presentes pelo servidor: só itens pagos do mercado (skins de arma e personagens com preço). Quem dá paga o
// preço da loja com as próprias moedas; quem recebe ganha a skin (não pode receber uma que já tem).
const presenteavel = (item) => {
  const id = String(item || '');
  const m = /^skin_arma:([a-z0-9_]+):([a-z0-9_]+)$/.exec(id);
  if (m) {
    const s = SKINS_ARMA.find((x) => x.arma === m[1] && x.key === m[2]);
    return s && s.preco > 0 ? s : null;
  }
  const p = /^skin:([a-z0-9_]+)$/.exec(id);
  const r = p && ROUPAS.find((x) => x.key === p[1]);
  return r && r.preco > 0 ? r : null;
};
if (typeof module !== 'undefined') module.exports = { SKINS_ARMA, ROUPAS, presenteavel };
