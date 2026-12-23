#!/usr/bin/env python3
"""Sons do jogo, sintetizados (sem gravações de terceiros): o tiro de cada arma (de perto e de longe), a recarga de
cada uma, os passos em cada chão, o kit médico e a caixa de munição.

Uso: python3 tools/gerar_sons.py <pasta_dos_sons>   (app/src/main/assets/sons)

Como um tiro soa de verdade (e o que cada parte daqui imita):
  - a onda de pressão do cano (onda de Friedlander: sobe na hora e cai com uma fase negativa) — o "pá" seco;
  - o estalo da bala supersônica (onda em N de fração de milissegundo) — o "crack" dos fuzis;
  - o estouro dos gases: ruído largo que começa brilhante e fica abafado em poucos milissegundos;
  - o corpo grave (o "bum" no peito), um tom baixo que cai de altura e some em dezenas de milissegundos;
  - o mecanismo: o ferrolho batendo e a mola (modos metálicos de alguns kHz), uns milissegundos depois;
  - o eco da favela: paredes perto devolvem ecos curtos e separados; depois a cauda difusa, que perde os agudos
    primeiro; de longe, só o grave abafado e muito mais eco;
  - a saturação do microfone (as gravações de tiro são "estouradas": isso dá o peso).
Cada arma tem os seus números: a M4A1 é seca e aguda, com a mola zunindo; a AK-47 é mais grave e pesada, com o
ferrolho batendo forte; a Doze é um estrondo grave e longo; a Sub 9mm é um "pá" curto e leve, com o ferrolho
estalando (ela atira 14 vezes por segundo: o som é curto, senão os canais do celular acabam).
"""
import os
import sys
import wave

import numpy as np
from scipy.signal import butter, fftconvolve, sosfilt

TAXA = 44100


def t_de(n):
    return np.arange(n) / TAXA


def filtro(x, tipo, fc, ordem=2):
    return sosfilt(butter(ordem, fc, tipo, fs=TAXA, output='sos'), x)


def banda(x, lo, hi, ordem=2):
    return filtro(x, 'bandpass', [lo, hi], ordem)


def colocar(destino, som, em):
    i = int(round(em * TAXA))
    if i >= len(destino):
        return
    j = min(len(destino), i + len(som))
    destino[i:j] += som[: j - i]


def gravar(caminho, s, pico=0.89):
    s = np.asarray(s, dtype=np.float64)
    s = s - np.mean(s[: min(len(s), 64)]) * 0  # (sem deslocar)
    s = s / (np.abs(s).max() + 1e-12) * pico
    # some no fim sem estalo
    n = min(len(s), int(0.03 * TAXA))
    s[-n:] *= np.linspace(1.0, 0.0, n)
    with wave.open(caminho, 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(TAXA)
        w.writeframes((np.clip(s, -1, 1) * 32767).astype('<i2').tobytes())


# ---------------------------------------------------------------- peças do tiro
def friedlander(dur, td, b=1.6):
    """Onda de pressão do cano: positiva por td segundos, depois a fase negativa (mais longa e fraca)."""
    t = t_de(int(dur * TAXA))
    return (1.0 - t / td) * np.exp(-b * t / td)


def estalo_n(dur_n):
    """Estalo da bala supersônica: onda em N (sobe, desce reto, volta)."""
    n = max(4, int(dur_n * TAXA))
    w = np.linspace(1.0, -1.0, n)
    w[0] = 0.0
    return np.r_[w, 0.0]


def estouro(dur, tau_brilho, tau_corpo, mistura, rng):
    """Gases saindo do cano: ruído que começa brilhante e escurece rápido."""
    n = int(dur * TAXA)
    t = t_de(n)
    x = rng.standard_normal(n)
    hi = filtro(x, 'highpass', 3000) * np.exp(-t / tau_brilho)
    mid = banda(x, 350, 3000) * np.exp(-t / tau_corpo)
    lo = filtro(x, 'lowpass', 350) * np.exp(-t / (tau_corpo * 1.7))
    ataque = 1.0 - np.exp(-t / 0.00025)
    a, b, c = mistura
    return (a * hi + b * mid + c * lo) * ataque


def corpo(dur, f0, f1, tau, tau_f):
    """O "bum": tom grave caindo de f0 para f1, sumindo em tau."""
    t = t_de(int(dur * TAXA))
    f = f1 + (f0 - f1) * np.exp(-t / tau_f)
    fase = 2 * np.pi * np.cumsum(f) / TAXA
    return np.sin(fase) * np.exp(-t / tau) * (1.0 - np.exp(-t / 0.0007))


def metal(dur, modos, rng, ruido=(2500, 8000), tau_ruido=0.003, amp_ruido=0.5):
    """Batida metálica: alguns modos (frequência, queda, amplitude) e um clique de ruído."""
    n = int(dur * TAXA)
    t = t_de(n)
    s = np.zeros(n)
    for f, tau, a in modos:
        f = f * rng.uniform(0.985, 1.015)
        s += a * np.sin(2 * np.pi * f * t + rng.uniform(0, 2 * np.pi)) * np.exp(-t / tau)
    s += amp_ruido * banda(rng.standard_normal(n), *ruido) * np.exp(-t / tau_ruido)
    return s * (1.0 - np.exp(-t / 0.0002))


def ambiente(dur, rt60, reflexoes, rng, brilho=6000.0, cauda_de=0.03):
    """Resposta da favela: ecos separados das paredes perto e a cauda difusa (agudos somem antes)."""
    n = int(dur * TAXA)
    t = t_de(n)
    ir = np.zeros(n)
    for atraso, ganho, fc in reflexoes:  # cada eco: um grão curto já filtrado (parede de reboco tira os agudos)
        g = rng.standard_normal(int(0.0025 * TAXA)) * np.hanning(int(0.0025 * TAXA))
        g = filtro(np.r_[g, np.zeros(int(0.004 * TAXA))], 'lowpass', fc)
        colocar(ir, ganho * g / (np.abs(g).max() + 1e-9), atraso)
    x = rng.standard_normal(n)
    sobe = np.clip((t - cauda_de) / 0.04, 0.0, 1.0)
    # ao ar livre o grave quase não reverbera (o céu é aberto): a cauda é de médios, e os agudos somem antes
    graves = filtro(x, 'lowpass', 400) * np.exp(-6.91 * t / (rt60 * 0.7))
    medios = banda(x, 400, 2500) * np.exp(-6.91 * t / rt60)
    agudos = banda(x, 2500, brilho) * np.exp(-6.91 * t / (rt60 * 0.45))
    cauda = (0.4 * graves + 1.0 * medios + 0.3 * agudos) * sobe
    ir += 0.22 * cauda / (np.abs(cauda).max() + 1e-9)
    return ir


def saturar(s, drive):
    s = s / (np.abs(s).max() + 1e-12)
    return np.tanh(drive * s) / np.tanh(drive)


ARMAS = {
    # td: fase positiva da onda do cano; crack: estalo supersônico; estouro: (duração, queda dos agudos, queda do corpo,
    # mistura agudo/médio/grave); corpo: (f0, f1, queda, queda do tom, volume); mecanismo: [(atraso, [(f, queda, amp)])];
    # rt60 e eco; dur: tamanho do arquivo
    'm4': dict(td=0.0009, crack=0.55, estouro=(0.12, 0.006, 0.016, (0.8, 0.7, 0.45)), corpo=(175, 90, 0.024, 0.012, 0.32),
               mecanismo=[(0.016, [(1850, 0.06, 0.10), (2740, 0.035, 0.06), (4130, 0.02, 0.04)]),  # mola do amortecedor
                          (0.034, [(3300, 0.012, 0.06), (5200, 0.008, 0.04)])],
               rt60=0.85, eco=0.42, drive=1.8, dur=1.35, longe_fc=1700, seed=41),
    'ak47': dict(td=0.0013, crack=0.45, estouro=(0.16, 0.008, 0.024, (0.5, 0.9, 0.75)), corpo=(140, 66, 0.036, 0.016, 0.48),
                 mecanismo=[(0.021, [(1240, 0.035, 0.17), (2060, 0.025, 0.10), (3320, 0.015, 0.06)]),  # ferrolho para trás
                            (0.057, [(1450, 0.03, 0.12), (2410, 0.02, 0.07)])],  # e voltando
                 rt60=1.0, eco=0.45, drive=2.0, dur=1.45, longe_fc=1300, seed=47),
    'escopeta': dict(td=0.0022, crack=0.0, estouro=(0.26, 0.011, 0.042, (0.42, 0.9, 1.0)), corpo=(118, 50, 0.06, 0.025, 0.7),
                     mecanismo=[], rt60=1.3, eco=0.5, drive=2.2, dur=2.0, longe_fc=1000, seed=53),
    'smg': dict(td=0.0006, crack=0.12, estouro=(0.07, 0.004, 0.010, (0.75, 0.8, 0.32)), corpo=(265, 140, 0.015, 0.008, 0.22),
                mecanismo=[(0.009, [(2280, 0.02, 0.15), (3610, 0.014, 0.09), (5230, 0.01, 0.05)])],  # ferrolho aberto
                rt60=0.62, eco=0.32, drive=1.5, dur=0.85, longe_fc=1900, seed=59),
    'pistola': dict(td=0.0007, crack=0.5, estouro=(0.08, 0.005, 0.012, (0.8, 0.75, 0.35)), corpo=(225, 112, 0.02, 0.01, 0.3),
                    mecanismo=[(0.012, [(2120, 0.022, 0.12), (3320, 0.015, 0.08)])],  # ferrolho da TT-33
                    rt60=0.75, eco=0.38, drive=1.7, dur=1.1, longe_fc=1600, seed=61),
}


def tiro(p, longe=False):
    rng = np.random.default_rng(p['seed'] + (100 if longe else 0))
    seco = np.zeros(int(0.32 * TAXA))
    colocar(seco, 1.0 * friedlander(0.02, p['td']), 0.0)
    if p['crack'] > 0:
        colocar(seco, p['crack'] * filtro(estalo_n(0.00028), 'highpass', 1500, 1) * 3.0, 0.0)
    d, tb, tc, mix = p['estouro']
    colocar(seco, 0.9 * estouro(d, tb, tc, mix, rng), 0.0)
    f0, f1, tau, tauf, amp = p['corpo']
    colocar(seco, amp * corpo(min(0.3, tau * 5), f0, f1, tau, tauf), 0.0)
    for atraso, modos in p['mecanismo']:
        colocar(seco, metal(0.12, modos, rng), atraso)
    seco = filtro(seco, 'highpass', 40)
    if not longe:  # o microfone estoura só no estampido (a cauda fica limpa); um pouco menos de chiado no topo
        seco = filtro(saturar(seco, p['drive']), 'lowpass', 11000, 1)
    if longe:  # de longe: só chega o grave, o mecanismo some, e o eco é a maior parte
        seco = filtro(seco, 'lowpass', p['longe_fc'], 2)
        # ecos de prédios longe, espalhados (sem ritmo, senão vira um "trrr" metálico)
        faixas = [(0.05, 0.11), (0.13, 0.19), (0.21, 0.29), (0.31, 0.4), (0.43, 0.55), (0.6, 0.75)]
        refl = [(rng.uniform(a, b), 0.62 * 0.8 ** k, 1300) for k, (a, b) in enumerate(faixas)]
        ir = ambiente(p['dur'] + 0.35, p['rt60'] * 1.35, refl, rng, brilho=3000, cauda_de=0.05)
        molhado = fftconvolve(seco, ir)[: int((p['dur'] + 0.35) * TAXA)]
        s = np.zeros(int((p['dur'] + 0.35) * TAXA))
        colocar(s, 1.0 * seco / (np.abs(seco).max() + 1e-9), 0.0)  # o som direto chega primeiro e mais forte
        s += 0.72 * molhado / (np.abs(molhado).max() + 1e-9)
        s = filtro(s, 'highpass', 45)
        return saturar(s, 1.4)
    # de perto: ecos das paredes do beco (11 a 130 ms) e a cauda
    refl = [(0.011, 0.5, 6000), (0.023, 0.42, 5000), (0.037, 0.36, 4200), (0.052, 0.3, 3600), (0.071, 0.25, 3000),
            (0.096, 0.19, 2600), (0.13, 0.14, 2200)]
    refl = [(a * rng.uniform(0.9, 1.1), g, fc) for a, g, fc in refl]
    ir = ambiente(p['dur'], p['rt60'], refl, rng)
    molhado = fftconvolve(seco, ir)[: int(p['dur'] * TAXA)]
    s = np.zeros(int(p['dur'] * TAXA))
    colocar(s, seco, 0.0)
    s += p['eco'] * molhado / (np.abs(molhado).max() + 1e-9)
    return filtro(s, 'highpass', 38)


# ---------------------------------------------------------------- recarga de cada arma
def recarga(nome):
    """Pente saindo, pente entrando e o ferrolho (o tempo acompanha a animação de ~1,5 s)."""
    rng = np.random.default_rng({'m4': 71, 'ak47': 73, 'smg': 79}[nome])
    s = np.zeros(int(1.5 * TAXA))
    if nome == 'ak47':  # alavanca do retém, pente de aço sai arrastando, entra com "tlec" e o ferrolho bate forte
        colocar(s, 0.5 * metal(0.06, [(2900, 0.012, 0.5), (4400, 0.008, 0.3)], rng), 0.08)
        colocar(s, 0.25 * banda(rng.standard_normal(int(0.14 * TAXA)), 1200, 5000) * np.linspace(1, 0.1, int(0.14 * TAXA)), 0.12)
        colocar(s, 0.9 * metal(0.1, [(980, 0.04, 0.6), (1760, 0.03, 0.4), (2650, 0.02, 0.25)], rng, tau_ruido=0.005), 0.72)
        colocar(s, 0.6 * metal(0.06, [(3100, 0.012, 0.5)], rng), 0.8)
        colocar(s, 0.7 * metal(0.09, [(1350, 0.03, 0.5), (2300, 0.02, 0.3)], rng), 1.12)
        colocar(s, 1.0 * metal(0.12, [(1150, 0.045, 0.7), (2050, 0.03, 0.45), (3400, 0.015, 0.25)], rng, tau_ruido=0.006), 1.26)
    elif nome == 'm4':  # botão do retém, pente sai deslizando, entra com "clic", tapinha e o ferrolho solto (mola)
        colocar(s, 0.45 * metal(0.05, [(3600, 0.01, 0.5), (5200, 0.007, 0.3)], rng), 0.1)
        colocar(s, 0.2 * banda(rng.standard_normal(int(0.1 * TAXA)), 1800, 6500) * np.linspace(1, 0.1, int(0.1 * TAXA)), 0.13)
        colocar(s, 0.75 * metal(0.08, [(1450, 0.03, 0.5), (2600, 0.02, 0.35), (4100, 0.012, 0.2)], rng), 0.7)
        colocar(s, 0.55 * metal(0.05, [(3900, 0.01, 0.5)], rng), 0.76)
        colocar(s, 0.5 * corpo(0.08, 180, 120, 0.02, 0.01), 0.86)  # tapinha no pente
        colocar(s, 0.9 * metal(0.14, [(1850, 0.06, 0.4), (2750, 0.04, 0.3), (4150, 0.02, 0.2)], rng), 1.2)
    else:  # Sub 9mm: pente pequeno, entra rápido, puxa o ferrolho (estalo agudo)
        colocar(s, 0.4 * metal(0.05, [(4000, 0.009, 0.5)], rng), 0.12)
        colocar(s, 0.18 * banda(rng.standard_normal(int(0.08 * TAXA)), 2000, 7000) * np.linspace(1, 0.1, int(0.08 * TAXA)), 0.15)
        colocar(s, 0.7 * metal(0.07, [(1900, 0.025, 0.5), (3300, 0.015, 0.3)], rng), 0.62)
        colocar(s, 0.5 * metal(0.05, [(4300, 0.008, 0.5)], rng), 0.67)
        colocar(s, 0.45 * banda(rng.standard_normal(int(0.07 * TAXA)), 1500, 6000) * np.linspace(0.2, 1, int(0.07 * TAXA)), 1.0)
        colocar(s, 0.85 * metal(0.08, [(2300, 0.02, 0.5), (3600, 0.014, 0.3)], rng), 1.08)
    ir = ambiente(0.5, 0.3, [(0.009, 0.3, 5000), (0.021, 0.2, 4000)], rng)
    s = s + 0.25 * fftconvolve(s, ir)[: len(s)] / (np.abs(s).max() + 1e-9)
    return s


# ---------------------------------------------------------------- passos
def graos(n, quantos, ini, dur, faixa, amp, rng, queda=0.0015):
    """Muitos estalinhos (cascalho, terra, folha) espalhados no tempo, cada vez mais raros."""
    s = np.zeros(n)
    for _ in range(quantos):
        em = ini + dur * rng.random() ** 1.8
        k = int(0.006 * TAXA)
        g = banda(rng.standard_normal(k), *faixa) * np.exp(-t_de(k) / queda) * rng.uniform(0.3, 1.0)
        colocar(s, amp * g, em)
    return s


def passo(chao, var):
    rng = np.random.default_rng({'concreto': 100, 'terra': 200, 'grama': 300}[chao] + var * 7)
    n = int(0.38 * TAXA)
    t = t_de(n)
    s = np.zeros(n)
    tom = rng.uniform(0.92, 1.08)
    if chao == 'concreto':  # calcanhar (baque + clique da sola) e a ponta do pé arrastando
        colocar(s, 0.9 * corpo(0.06, 140 * tom, 85 * tom, 0.011, 0.006), 0.0)
        colocar(s, 0.55 * banda(rng.standard_normal(int(0.02 * TAXA)), 1400, 5200) * np.exp(-t_de(int(0.02 * TAXA)) / 0.0035), 0.001)
        ponta = rng.uniform(0.05, 0.075)
        colocar(s, 0.45 * corpo(0.04, 170 * tom, 110 * tom, 0.008, 0.005), ponta)
        k = int(0.06 * TAXA)
        arrasto = banda(rng.standard_normal(k), 2200, 8000) * np.exp(-t_de(k) / 0.014) * (1 - np.exp(-t_de(k) / 0.004))
        colocar(s, 0.35 * arrasto, ponta)
        s += graos(n, 6, 0.0, 0.09, (3000, 9000), 0.12, rng)
        ir = ambiente(0.3, 0.22, [(0.007, 0.35, 5000), (0.016, 0.22, 4000)], rng)
        s = s + 0.35 * fftconvolve(s, ir)[:n] / (np.abs(s).max() + 1e-9)
    elif chao == 'terra':  # baque abafado e a terra/cascalho estalando
        colocar(s, 1.0 * corpo(0.07, 115 * tom, 70 * tom, 0.014, 0.008), 0.0)
        colocar(s, 0.35 * banda(rng.standard_normal(int(0.03 * TAXA)), 600, 2600) * np.exp(-t_de(int(0.03 * TAXA)) / 0.007), 0.0)
        s += graos(n, 38, 0.002, 0.12, (1400, 6500), 0.42, rng)
        ponta = rng.uniform(0.055, 0.08)
        s += graos(n, 18, ponta, 0.07, (1800, 7000), 0.3, rng)
        colocar(s, 0.4 * corpo(0.04, 140 * tom, 90 * tom, 0.009, 0.005), ponta)
    else:  # grama: o pé roçando nas folhas (chiado suave), baque bem abafado e poucos estalos
        colocar(s, 0.7 * corpo(0.07, 105 * tom, 65 * tom, 0.016, 0.008), 0.0)
        k = int(0.16 * TAXA)
        tk = t_de(k)
        chiado = banda(rng.standard_normal(k), 2500, 9500) * (1 - np.exp(-tk / 0.012)) * np.exp(-tk / 0.045)
        colocar(s, 0.55 * chiado, 0.0)
        s += graos(n, 12, 0.005, 0.1, (2500, 8000), 0.18, rng)
        ponta = rng.uniform(0.06, 0.085)
        colocar(s, 0.35 * chiado[: k // 2] * np.linspace(1, 0, k // 2), ponta)
    return s * (1.0 - np.exp(-t / 0.0004))


# ---------------------------------------------------------------- kit médico e caixa de munição
def velcro(dur, rng):
    """Velcro abrindo: estalos de alta densidade, com o volume ondulando."""
    n = int(dur * TAXA)
    t = t_de(n)
    x = np.zeros(n)
    taxa = 2600
    for i in np.where(rng.random(n) < taxa / TAXA)[0]:
        x[i] = rng.uniform(-1, 1)
    x = banda(x, 1200, 7500)
    am = 0.65 + 0.35 * np.sin(2 * np.pi * 9 * t + 1.0)
    env = np.minimum(1.0, t / 0.02) * np.clip((dur - t) / 0.05, 0, 1)
    return x * am * env


def plastico(dur, rng, densidade=140):
    n = int(dur * TAXA)
    return graos(n, int(densidade * dur), 0.0, dur, (1000, 5000), 0.5, rng, queda=0.0025)


def kit_abrir():
    rng = np.random.default_rng(401)
    s = np.zeros(int(0.75 * TAXA))
    colocar(s, 0.9 * velcro(0.42, rng), 0.02)
    colocar(s, 0.45 * plastico(0.3, rng), 0.42)
    colocar(s, 0.5 * corpo(0.06, 150, 100, 0.012, 0.006), 0.0)
    return s


def kit_curar():
    """Atadura enrolando (três passadas) e o injetor: clique e o chiado do remédio."""
    rng = np.random.default_rng(402)
    s = np.zeros(int(1.5 * TAXA))
    for k, em in enumerate((0.0, 0.28, 0.56)):
        m = int(0.22 * TAXA)
        tm = t_de(m)
        passada = banda(rng.standard_normal(m), 900, 5000) * np.sin(np.pi * tm / tm[-1]) ** 1.5
        colocar(s, (0.42 - 0.05 * k) * passada, em)
    colocar(s, 0.8 * metal(0.05, [(3300, 0.01, 0.5), (5100, 0.006, 0.3)], rng, tau_ruido=0.002), 0.92)
    m = int(0.42 * TAXA)
    tm = t_de(m)
    chiado = banda(rng.standard_normal(m), 3500, 11000) * (1 - np.exp(-tm / 0.01)) * np.exp(-tm / 0.16)
    colocar(s, 0.45 * chiado, 0.94)
    return s


def pegar_municao():
    """Tampa da caixa de metal batendo e as balas chacoalhando."""
    rng = np.random.default_rng(403)
    s = np.zeros(int(0.5 * TAXA))
    colocar(s, 0.9 * metal(0.2, [(620, 0.07, 0.5), (1130, 0.05, 0.35), (1870, 0.03, 0.2)], rng, ruido=(800, 4000), tau_ruido=0.004), 0.0)
    for _ in range(9):  # cartuchos de latão
        colocar(s, rng.uniform(0.15, 0.4) * metal(0.06, [(rng.uniform(3200, 5200), 0.02, 0.5), (rng.uniform(6000, 8000), 0.012, 0.3)], rng,
                                                  tau_ruido=0.0015, amp_ruido=0.3), 0.05 + 0.25 * rng.random())
    return s


def pegar_kit():
    rng = np.random.default_rng(404)
    s = np.zeros(int(0.4 * TAXA))
    colocar(s, 0.8 * corpo(0.08, 160, 100, 0.016, 0.008), 0.0)
    colocar(s, 0.5 * plastico(0.18, rng, 180), 0.01)
    colocar(s, 0.45 * metal(0.04, [(2600, 0.012, 0.5)], rng, tau_ruido=0.002), 0.12)
    return s


def main():
    pasta = sys.argv[1] if len(sys.argv) > 1 else 'app/src/main/assets/sons'
    os.makedirs(pasta, exist_ok=True)
    for nome, p in ARMAS.items():
        perto = tiro(p)
        pk = 0.8 if nome == 'smg' else 0.89
        gravar(os.path.join(pasta, f'tiro_{nome}.wav'), perto, pico=pk)
        # de longe: no máximo o mesmo volume médio do de perto (o motor troca de arquivo a 45 m; não pode dar um pulo)
        longe = tiro(p, longe=True)
        rms_perto = np.sqrt(np.mean((perto / np.abs(perto).max() * pk) ** 2))
        longe = longe / np.abs(longe).max()
        escala = min(0.8, 0.85 * rms_perto / (np.sqrt(np.mean(longe ** 2)) + 1e-9))
        gravar(os.path.join(pasta, f'tiro_{nome}_longe.wav'), longe, pico=escala)
    for nome in ('m4', 'ak47', 'smg'):
        gravar(os.path.join(pasta, f'recarga_{nome}.wav'), recarga(nome), pico=0.8)
    for chao in ('concreto', 'terra', 'grama'):
        for v in range(1, 4):
            gravar(os.path.join(pasta, f'passo_{chao}_{v}.wav'), passo(chao, v), pico=0.8)
    gravar(os.path.join(pasta, 'kit_abrir.wav'), kit_abrir(), pico=0.75)
    gravar(os.path.join(pasta, 'kit_curar.wav'), kit_curar(), pico=0.75)
    gravar(os.path.join(pasta, 'pegar_municao.wav'), pegar_municao(), pico=0.8)
    gravar(os.path.join(pasta, 'pegar_kit.wav'), pegar_kit(), pico=0.75)
    print('sons gravados em', pasta)


if __name__ == '__main__':
    main()
