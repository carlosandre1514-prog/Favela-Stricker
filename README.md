# Favela Stricker

Jogo de tiro em primeira pessoa **Polícia x Bandidos** no mapa da favela.

- **Offline:** você contra os robôs, 5 contra 5.
- **Online:** jogadores contra jogadores, em salas com código (até 10 pessoas). A partida é ao vivo: os outros
  veem você andar, pular, agachar, mirar, atirar, recarregar e trocar de arma na hora. Tem chat de voz com o seu time.
- **Login:** conta com e-mail e senha (ou convidado). Moedas e itens comprados ficam na conta.
- **Personagens:** modelos da Meshy com o esqueleto e as animações do jogo (BOPE, Guardião Celestial, Samurai Carmesim, **Kitsune**, **Poseidon**, Rei Sombrio, Cria da Quebrada, Lobo da Madrugada, Anúbis, **Oni** e **Faraó Amaldiçoado**), numa lista só: **qualquer lado usa qualquer personagem**. A pessoa escolhe no **Armário** (tela inicial) e ele vale em todas as partidas até trocar lá: não tem escolha de personagem antes de jogar. Os olhos do samurai, do lobo, do Anúbis e dos quatro novos brilham no escuro.
- **Times:** quem é do seu time aparece com o **nome verde em cima da cabeça** (visto através das paredes); quem não
  tem nome é inimigo. Tiro em colega pega, mas não tira vida nem marca acerto (na Ressurgência, o time é o grupo).
- **Lojas:** armas se compram **na partida**, na base do time, com o $ dos abates (na partida não se troca de
  personagem). Skins de arma e personagens se compram no **mercado**, com moedas (o servidor cobra o preço de
  `web/catalogo.js`; personagem com preço 0 já vem no armário de todo mundo: hoje só o **Rei Sombrio**, com que todo
  jogador começa; os outros vão de 250 a 2.500 moedas, e o Anúbis e o Faraó são os mais caros). As moedas ficam em cima, na tela
  inicial: o **+** abre a loja de moedas. Quantos quiserem podem usar o mesmo personagem, dos dois lados.
- **Duas armas:** na partida a pessoa leva **2 armas**, em qualquer combinação (2 fuzis, fuzil e Sub 9mm, fuzil e
  Doze...). Na loja de armas da base cada arma tem dois botões, **1ª arma** e **2ª arma**: compra (ou usa, se já
  comprou) naquela vaga. A que sai fica comprada e volta de graça, e a arma do começo também; trocar uma arma de vaga
  com a outra guarda as balas de cada uma. A troca rápida alterna as duas, e a que não está na mão vai nas costas,
  também para quem vê pela rede (a da mão vai no pacote de 22 bytes; a outra, num evento `armas` que a 0.93 ignora).
- **Gráficos:** 4 qualidades — Leve, Padrão, Intermediária e **Ultra** — que mudam só o mapa (texturas e modelos das construções, antisserrilhado, reflexos, visão). O jogo está **sem sombras** em todos os níveis. **Textura avançada** (Configurações → Gráficos; ligada de fábrica, mas **desligada nos celulares de até 4 GB**, como o Galaxy A14): personagem e arma sempre na qualidade máxima (texturas 2048 `_hd`), em qualquer nível.
- **Texturas comprimidas (ETC2, APK):** na primeira vez o celular comprime cada textura (etcpak) e guarda o resultado em `shaders/cache`; nas próximas aberturas ela vai direto para a placa de vídeo, sem abrir o JPEG. Ocupa 1/8 da memória de vídeo (Leve com textura avançada: 21 MB em vez de 229 MB). Mapas de dados lisos (relevo e ORM de uma cor só) viram 1 pixel, e o Leve nem carrega mapa de relevo (o shader dele não usa). No site as texturas seguem descomprimidas.
- **Abertura sem travar:** as texturas do mapa saem prontas do cache (a chave é o conteúdo do gerador e dos materiais, então só muda quando eles mudam, não a cada APK); no A14 a abertura cai de mais de 10 s para poucos segundos depois da primeira vez. O `EngineView` não deixa o Android esperar a montagem do motor (redimensionar, pausar e voltar ficam guardados até ela acabar), que era o que fazia aparecer "o jogo não está respondendo". Se o jogo fechar, o aviso da próxima abertura diz o motivo que o Android deu (travou, erro ou memória) e só baixa os gráficos quando foi memória.
- **Configurações:** sensibilidade da câmera, da mira e da luneta; som e voz; **HUD editável** (arrastar cada botão,
  mudar o tamanho e a transparência).

Tem duas versões, as duas com **as mesmas telas** (pasta `web/`) e ligadas ao mesmo Firebase e ao mesmo servidor:

- **APK (Android):** o motor nativo desenha o jogo e as telas aparecem por cima num WebView.
  O GitHub Actions monta a cada envio → aba **Actions** → **APK do jogo** → **favela-stricker-apk**.
- **Site:** o motor compilado para WebAssembly. O GitHub Actions (**Site do jogo**) monta e publica no ramo `site`;
  o Render coloca no ar.

## Jogo e motor

O Favela Stricker é um jogo feito **com** o motor, do mesmo jeito que os jogos feitos com outros motores:

- o **motor** (`motor/`) é uma biblioteca separada, sem editor, que não conhece nada do jogo. Ele desenha,
  simula a física, anima, carrega modelos e monta mapas a partir de geradores cadastrados;
- o **jogo** (`jogo/`) liga o módulo dele no motor (`GameModule`: Play, quadro, dano, interagir...),
  cadastra o mapa da Favela (`registerMap`) e oferece a API dele (`jogo_api.h`) para o app e o site.

## O que tem em cada pasta

| Pasta | O que é |
|---|---|
| `jogo/` | **o jogo** (C++): a partida Polícia x Bandidos (robôs, loja, granadas, online), o mapa da Favela, a API do jogo (`jogo_api.h`) e a ligação com o Android e o site (`plataforma/`) |
| `motor/` | **o motor 3D** (C++), à parte: gráficos, física, cena, animação, modelos, peças e mapas cadastrados. Não tem editor e não sabe nada do jogo |
| `shaders/` | os arquivos do jogo: shaders, modelos (skins, armas, mapa), animações, texturas |
| `web/` | as telas do jogo (HTML/JS): `motor.js` (ponte com o motor), `conta.js` (catálogo, conta, salas), `ui.js`, `partida.js` (HUD, controles, editor do HUD, partida ao vivo, voz), `jogo.js` (telas) |
| `app/` | o app Android (Kotlin): motor + WebView com as telas (`JogoActivity`, `PonteJogo`), sons |
| `servidor/` | o servidor (Node.js) do Render: entrega o site e faz as partidas ao vivo e a voz |
| `tools/` | testes do jogo sem celular (`teste_jogo.cpp`), gerador das skins de fuzil e das prévias da loja, armas giratórias (`recortar_giro.py`), conversor dos modelos da Meshy (`converter_meshy.cpp`, `--original` mantém todos os triângulos) o preparador de personagens (`preparar_personagem.py`: braços na pose do esqueleto do jogo e pesos dos ossos) e `recortar_personagem.py` (tira um retalho solto da malha de um personagem pronto: todo triângulo dentro de uma caixa) |

A configuração do Firebase e o endereço do servidor ficam em `app/src/main/assets/config_jogo.json` (APK)
e `web/config_jogo.js` (site).

## Modelos da Meshy (armas com modelo próprio)

Os modelos que saem da Meshy têm ~1 milhão de triângulos e a textura picada em milhares de pedaços. O
`tools/converter_meshy.cpp` deixa no tamanho do jogo: reduz para ~20 mil triângulos, refaz o mapa UV e passa
("assa") a cor, o metal, a rugosidade e o relevo do modelo original para ele. Skin com modelo próprio é um
`shaders/kit/armas/<arma>_<skin>.glb` + a pintura `shaders/kit/armas/skins/<arma>_<skin>.jpg` (com `_orm`, `_emi` e
`_efeito.json`); o jogo troca a arma inteira quando a skin está equipada (mesmo dano e mesmo som). Exemplo:

```
./converter_meshy <pasta_do_zip_da_meshy> shaders/kit/armas/ak47_cosmica.glb 20000 --arma --comprimento 0.95 \
    --brilho 0.55 --skin shaders/kit/armas/skins/ak47_cosmica
```

Depois: a entrada em `SKINS_ARMA` (`web/catalogo.js`), a foto da loja (`SO_PREVIAS` + `tools/recortar_previas.py`), a arma
giratória (`SO_GIRO` + `tools/recortar_giro.py`) e as tiras do lobby (`SO_LOBBY` + `tools/recortar_lobby.py`: uma
camada da arma por roupa). Se a arma ficar pequena na mão, o tamanho dela é o `gunSize` (`jogo/Partida.cpp`; a Sub 9mm
Mecha Zero, com coronha longa, usa 0,92). Como compilar está no começo do arquivo.

Personagem novo (vindo do rig da Meshy, em pose A): `tools/modelo_do_rig.py` monta o GLB a partir do modelo com
esqueleto, `tools/preparar_personagem_rig.py` passa para o esqueleto do jogo (`--mao-bloco`: mãos de bloco, sem
dedos; `--mao-dedos`: mãos com dedos que fecham no cabo da arma, do Kitsune em diante; `--emendas`: corta as emendas
que o Meshy faz entre partes que se mexem separadas; `--caudas`: corta as caudas do corpo e prende no quadril;
`--suavizar`: espalha as transições de peso de capa e saia, que esticavam ao agachar e pular),
`tools/simplificar_personagem.cpp` faz as versões `_medio`, `_leve`, `_minimo` e `_longe` (com `--mao-dedos`, a partir
do `<nome>_lod.bin`, que tem as mãos em caixas retas), e depois a entrada em
`kSkins` (`jogo/Partida.cpp`, no fim da lista) e em `ROUPAS` (`web/catalogo.js`, no fim, com o preço), o retrato (`SO_RETRATOS_BLOCO` +
`tools/recortar_previas.py`) e as tiras do lobby (`SO_LOBBY` + `tools/recortar_lobby.py`). O que brilha no escuro (os
olhos) vai em `<nome>_emi.jpg`, ao lado da pintura: `tools/brilho_personagem.py` acende só a cor escolhida dentro de uma
caixa do corpo (o rosto; `--saturacao` mais baixa para olho claro, quase branco no meio). Personagem com orelhas ou
chapéu altos (o Anúbis) usa `--ombro 1.26` no preparar, para o corpo ficar do tamanho dos outros.

## Se o jogo fechar sozinho

Na próxima abertura aparece **"O jogo fechou da última vez"** com o motivo e um botão **Copiar**: mande o texto.

## Colocar o servidor no ar (Render)

1. Em [render.com](https://render.com), entre com a sua conta do GitHub.
2. **New → Blueprint** → escolha este repositório. O Render lê o `render.yaml` e cria o serviço **favela-stricker**
   (grátis) a partir do ramo `site` (que o GitHub Actions cria na primeira vez que o workflow **Site do jogo** termina).
3. O endereço fica `https://favela-stricker.onrender.com`. Se o Render der outro nome, troque o `"servidor"` em
   `app/src/main/assets/config_jogo.json` e envie de novo.

No plano grátis o servidor dorme depois de 15 minutos sem ninguém e leva uns 50 segundos para acordar.
Enquanto isso, a partida online segue pelo Firebase (sem voz).

## Firebase (uma vez)

- **Authentication → Sign-in method:** ligar **E-mail/senha** e **Anônimo** (convidado).
- **Realtime Database → Regras:**

(ID único de 9 dígitos, nick único, amigos, pedidos de amizade, convites, grupo da Ressurgência, conversas entre amigos
e presentes: sem estas regras essas partes ficam desligadas no jogo. `presentes`, `enviados` e `presentes_log` só o
servidor do jogo grava — com a conta de serviço, que passa por cima das regras; quem recebe só marca "recebido".)

```json
{
  "rules": {
    "salas": {
      "$codigo": { ".read": "auth != null", ".write": "auth != null" }
    },
    "usuarios": {
      "$uid": {
        ".read": "auth != null && auth.uid === $uid",
        "moedas": { ".write": false },
        "itens": { ".write": false },
        "$campo": { ".write": "auth != null && auth.uid === $uid" }
      }
    },
    "ids": {
      "$id": {
        ".read": "auth != null",
        ".write": "auth != null && ((!data.exists() && newData.val() === auth.uid) || (data.val() === auth.uid && !newData.exists()))"
      }
    },
    "nicks": {
      ".read": "auth != null",
      "$nick": {
        ".write": "auth != null && ((!data.exists() && newData.val() === auth.uid) || (data.val() === auth.uid && !newData.exists()))"
      }
    },
    "perfis": {
      "$uid": { ".read": "auth != null", ".write": "auth != null && auth.uid === $uid" }
    },
    "amigos": {
      "$uid": {
        ".read": "auth != null && auth.uid === $uid",
        "$amigo": {
          ".write": "auth != null && (auth.uid === $uid || (auth.uid === $amigo && (!newData.exists() || root.child('pedidos').child(auth.uid).child($uid).exists())))"
        }
      }
    },
    "pedidos": {
      "$uid": {
        ".read": "auth != null && auth.uid === $uid",
        "$de": { ".write": "auth != null && (auth.uid === $de || auth.uid === $uid)" }
      }
    },
    "convites": {
      "$uid": {
        ".read": "auth != null && auth.uid === $uid",
        "$de": { ".write": "auth != null && (auth.uid === $de || auth.uid === $uid)" }
      }
    },
    "grupos": {
      "$lider": {
        ".read": "auth != null",
        ".write": "auth != null && auth.uid === $lider",
        "membros": { "$m": { ".write": "auth != null && (auth.uid === $m || auth.uid === $lider)" } }
      }
    },
    "conversas": {
      "$cid": {
        ".read": "auth != null && ($cid.beginsWith(auth.uid + '_') || $cid.endsWith('_' + auth.uid))",
        "$m": {
          ".write": "auth != null && !data.exists() && ($cid.beginsWith(auth.uid + '_') || $cid.endsWith('_' + auth.uid)) && root.child('amigos').child(auth.uid).child($cid.replace(auth.uid, '').replace('_', '')).exists()",
          ".validate": "newData.hasChildren(['de', 'txt', 'em']) && newData.child('de').val() === auth.uid && newData.child('txt').isString() && newData.child('txt').val().length > 0 && newData.child('txt').val().length <= 300 && newData.child('em').val() <= now"
        }
      }
    },
    "caixa": {
      "$uid": {
        ".read": "auth != null && auth.uid === $uid",
        "$de": { ".write": "auth != null && (auth.uid === $uid || (auth.uid === $de && root.child('amigos').child($uid).child($de).exists()))" }
      }
    },
    "presentes": {
      "$uid": {
        ".read": "auth != null && auth.uid === $uid",
        "$id": { "estado": { ".write": "auth != null && auth.uid === $uid && data.val() === 'pendente' && newData.val() === 'recebido'" } }
      }
    },
    "enviados": {
      "$uid": { ".read": "auth != null && auth.uid === $uid" }
    }
  }
}
```

Os mesmos textos estão em `docs/regras_firebase.json`.

**Moedas e itens só pelo servidor (desde a 0.86):** o celular não grava mais `usuarios/<uid>/moedas` nem
`usuarios/<uid>/itens` — a compra de skin com moedas (`POST /api/social/comprar`), os presentes e a entrega das compras
do site (`/api/loja/confirmar`) são feitos pelo servidor do jogo com a conta de serviço. As regras acima recusam essas
duas partes vindas do celular (ninguém consegue dar moedas para si mesmo). Publique estas regras quando os jogadores já
estiverem na 0.86: o APK antigo (0.85 ou menos) grava a conta inteira de uma vez e, com elas, para de salvar.

### Servidor do jogo (Render) — variáveis para chat e presentes

- `FIREBASE_SERVICE_ACCOUNT`: o JSON inteiro da conta de serviço (Firebase → Configurações do projeto → Contas de
  serviço → Gerar nova chave privada). Sem ela os **presentes**, a **compra de skins com moedas** e a **entrega das
  compras do site** ficam desligados (o jogo avisa; nenhum pedido é confirmado sem entregar); o chat funciona.
- `MODERADORES` (opcional): IDs de 9 dígitos de quem modera o chat global, separados por vírgula. No chat:
  `/calar ID minutos`, `/liberar ID`, `/apagar número`.
- `PAINEL_CHAVE`: a chave do projeto no painel de métricas (painel → Apps conectados → a chave `pnl_…`). Sem ela as
  métricas ficam desligadas e o jogo segue normal. O app e o site mandam os eventos para `POST /api/painel` e o
  servidor envia ao painel em lotes (`servidor/painel.js`); a chave nunca vai para o app nem para o repositório.
  Teste: `node servidor/teste_painel.js` (sobe um painel falso e confere os eventos, sem mandar nada de verdade).
  Eventos: `instalar`, `abrir`, `ping`, `saiu`, `cadastro`/`login` (com o método), `partida`, `erro`, `feedback`
  (Configurações → Conta → Mandar bug ou sugestão) vindos do jogo; `servidor` (a cada minuto), `servidor_parou`,
  `entrou`, `presente` e `transacao` (compra em reais conferida pela loja) saem do próprio servidor.

## Testes no PC (sem celular)

```
cmake -S . -B build && cmake --build build --target favela_testes
./build/favela_testes shaders saida                        # partida e online
SO_ESCADA_EXTERNA=1 ./build/favela_testes shaders saida    # sobe a escada até a laje sem cair
echo 0 > shaders/qualidade.txt                             # nível Leve
SO_MEMORIA=app/src/main/assets/exemplos/5_policia_x_bandidos.json ./build/favela_testes shaders saida
```

## Créditos

Veja `CREDITOS.txt` (modelos, texturas, animações, fontes e bibliotecas de terceiros).
