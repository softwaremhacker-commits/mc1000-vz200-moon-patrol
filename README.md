# Moon Patrol MC-1000

Conversão do **"Moon Patrol"** do catálogo de software do
**Dick Smith Electronics VZ-200** para o **CCE MC-1000**,
parte do conjunto **"MC 1000 - VZ200"** (segunda sequência).
Recria as regras genéricas do gênero — veículo lunar rolando
sobre a superfície, pulando crateras e atirando para a frente
e para cima — com implementação própria em C (z88dk, alvo
`+mc1000`): **código, desenhos, cenário e sons são
originais** — nenhum código ou gráfico de nenhum programa
original foi copiado ou consultado. A base declarada é o
título do catálogo DSE VZ-200 e as regras genéricas do
gênero.

**Versão 1** — reaproveita o motor dos portes anteriores do
Marcelo (Freeway v2, H.E.R.O., River Raid, Lunar Lander), já
funcionais no aparelho: leitura direta da matriz pelo
AY-3-8910, IRQ própria, modo de jogo inicializado e desenho
incremental (sem piscada).

## Duas versões de vídeo: CG6 e GR

Como nos demais jogos do conjunto, são **duas versões de
vídeo do mesmo fonte** (`-DGR_MODE` para a GR), cada uma com
fita principal de modo de jogo (TLOAD), fita reserva BASIC
(`LOAD` + `RUN`), `.cas` e preview próprios:

| | **CG6** (principal) | **GR** |
|---|---|---|
| Modo MC6847 | CG6, porta `0x80 = 0x98` | GR = CG2, porta `0x80 = 0x88` |
| Resolução | 128×192, 4 cores | 128×64, 4 cores |
| VRAM usada | 6 KB | 2 KB |
| Fitas | `moon-patrol-mc1000-cg6.wav` (+ `-cg6-basic`) | `moon-patrol-mc1000-gr.wav` (+ `-gr-basic`) |
| Preview | `preview-cg6.png` | `preview-gr.png` |

A **GR** é o modo gráfico clássico do MC-1000 e tem a mesma
resolução gráfica do VZ-200 (128×64): os pixels ficam altos
na tela, o veículo, o pulo, as crateras e as rochas são
reescalados para a tela curta e o HUD vira duas linhas
compactas (sem a linha do recorde). A **CG6** usa a tela
inteira de 192 linhas, com céu alto, mesas ao longe e HUD de
três linhas. Regras, controles, pontuação, setores e sons
são os mesmos nas duas; muda a resolução e o ajuste fino da
física do pulo.

![Tela do jogo CG6](preview-cg6.png)
![Tela do jogo GR](preview-gr.png)

(Os previews GR são esticados para 512×768, como os pixels
altos aparecem na tela de verdade.)

## O jogo

- O veículo lunar **rola sozinho para a direita** sobre a
  superfície, com mesas, estrelas e pedrinhas em parallax.
  **Esquerda freia, direita acelera** (três velocidades,
  mostrador VEL no HUD); soltou, volta à velocidade média.
- **Crateras**: pular por cima vale **+30**. Entrar rolando
  ou pousar dentro é **batida** e perde um veículo. As
  crateras mais largas pedem velocidade alta para o pulo
  alcançar o outro lado.
- **Rochas** no caminho: atirar para a frente vale **+50**,
  ou pular por cima. Bater perde um veículo.
- O tiro sai **para a frente e para cima ao mesmo tempo**.
  **Discos voadores** cruzam o céu (+100) e soltam
  **bombas** sobre o veículo.
- **Distância vale pontos** (10 a cada trecho). Cada
  **setor** (A, B, C...) completado rende **bônus maior
  quanto mais rápido** for atravessado, avisado no HUD
  ("SETOR B +150"). Setores seguintes: crateras mais
  largas, obstáculos mais juntos, discos e bombas mais
  frequentes.
- 3 veículos, extra a cada 5000 pontos. Ao renascer, o
  veículo pisca invulnerável por um instante. Recorde
  guardado enquanto estiver ligado.
- Som AY original: motor cuja altura segue a velocidade,
  zap do tiro, pulo, acertos, fanfarra do setor e explosão.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1**
(linha Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1,
fogo=9). Não misture os dois no meio da partida.

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Pular | `Q` (ou `I`) | cima |
| Atirar (frente + cima) | `M` ou espaço | botão de fogo (ou `9`) |
| Frear (segurar) | `O` (ou `Y`) | esquerda ou baixo |
| Acelerar (segurar) | `P` (ou `1`) | direita |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da
máquina/DIP switches do MAME a opção **"JOYSTICK A (P1)
keyboard mapping" = On**: sem ela o joystick 1 não entra na
matriz e nenhum código do jogo consegue ligá-la de dentro. O
teclado virtual funciona independentemente.

## Vídeo: modos CG6 e GR do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB), porta `0x80 = 0x98`.
  **GR (CG2): 128×64, 4 cores, 2 bits por pixel**, mesma
  VRAM e mesmo layout de linha, só 64 linhas (2 KB), porta
  `0x80 = 0x88`. Nas duas, **CSS=0** (verde, amarelo, azul,
  vermelho), escolhido pelo azul de verdade para o céu: azul
  é o céu e o interior das crateras, verde é o solo e as
  mesas, amarelo é o veículo, as estrelas e o HUD, vermelho
  são as rochas, os discos e os alertas. O CSS=1 (buff,
  ciano, magenta, laranja) não tem esse azul.
- **Desenho incremental**: céu, mesas, estrelas, solo e
  pedrinhas são desenhados uma vez e rolam em parallax por
  colunas/pontos; cada objeto móvel apaga repintando só o
  fundo procedural sob ele e é redesenhado quando muda de
  pixel (o veículo parado no solo só redesenha quando a roda
  gira ou algo passa por ele); o HUD só redesenha os valores
  que mudaram. Quadro com alvo de ~20 fps e física compensada
  por `dt`.

## Regra do projeto: modo de jogo do MC-1000

Pedido do Marcelo: **usar o modo de jogo (gaming mode) do
MC-1000 na implementação de jogos**. Como ficou usado aqui:

- A fita principal é compilada com `zcc +mc1000
  -subtype=gaming` (startup=2): carregamento por **TLOAD**,
  origem `0x0100`, entrada em `0x0200`, página de variáveis
  de sistema do modo de jogo em `0x0100`–`0x01FF`.
- Na partida, o jogo **reinicializa essa página** nos valores
  seguros do cabeçalho do crt0: música/shape desligados com
  `0xFF`, ganchos `MC_JOB`/`MC_JOBM` como `RET`, `MC_KEY0`
  sem tecla pendente, placares zerados — e **espelha o
  placar** em `MC_SCOREA` (pontos/10) e `MC_SCOREB`
  (recorde/10).
- Os serviços da **IRQ da ROM** (música, shape, teclado)
  **não são encadeados**: eles mexem no AY-3-8910 e na tela
  no meio do quadro. A IRQ de 368 Hz é própria (só conta
  ticks) e entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`moon-patrol-mc1000-cg6.wav`** (fita
em áudio; o binário tem 15.185 bytes). Para a versão GR, o
mesmo passo a passo com **`moon-patrol-mc1000-gr.wav`**
(14.873 bytes).

1. Copie o `.wav` escolhido para a pasta
   **`MAME4droid/roms`** do celular (nome exato, sem sufixo
   `(1)`). O arquivo na pasta não monta a fita sozinho.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina
   rodando) → **File Manager → Cassette** → selecione
   o `.wav` escolhido.
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta — é esperado, não é falha.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):**
  `moon-patrol-mc1000-cg6-basic.wav` (ou `-gr-basic`),
  monte do mesmo jeito,
  rebobine, digite **`LOAD`**, dê Play e, no prompt `OK`,
  digite **`RUN`**.
- Confira rebobinar antes de tentar de novo e dar Play
  depois do `TLOAD`/`LOAD`.

Os `.cas` (`-cg6.cas`, `-gr.cas`) são os mesmos programas
para outros emuladores; no MAME, `.wav`.

## Arquivos

- `src/moon.c` — código-fonte completo e original (as duas
  versões de vídeo saem dele; a GR com `-DGR_MODE`).
- `moon.bin` / `moon.cas` / `moon.wav` — **CG6** principal
  (modo de jogo/TLOAD, origem `0x0100`, 15.185 bytes; BSS
  termina em `0x3C51`, folga de pilha até `0x3FFF` nos 16 KB).
- `moon-basic.bin` / `.cas` / `.wav` — CG6 reserva `LOAD` +
  `RUN` (14.938 bytes; BSS termina em `0x3E2F`).
- `moon-gr.bin` / `moon-gr.cas` / `moon-gr.wav` — **GR**
  principal (TLOAD, 14.873 bytes; BSS termina em `0x3B19`).
- `moon-gr-basic.bin` / `.cas` / `.wav` — GR reserva
  `LOAD` + `RUN` (14.626 bytes; BSS termina em `0x3CF7`).
- `*.map` — símbolos dos builds (o smoke test lê as
  variáveis por eles).
- `build.sh` — recompila as quatro variantes com o z88dk
  local do projeto do Freeway, se existir, senão o do PATH.
  Usa `-pragma-define:CRT_ENABLE_STDIO=0` (sem stdio).
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico
  (requer os pacotes Python `z80` e `Pillow`); rode com
  `moon` (CG6) e `moon-gr` (GR).
- `preview-cg6.png` / `preview-gr.png` e
  `preview-title-cg6.png` / `preview-title-gr.png` — telas
  do jogo e do título de cada versão, capturadas nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -pragma-define:CRT_ENABLE_STDIO=0 -Cz--audio -Cz--fast -o moon src/moon.c
zcc +mc1000 -create-app -m -O3 -pragma-define:CRT_ENABLE_STDIO=0 -Cz--audio -Cz--fast -o moon-basic src/moon.c
zcc +mc1000 -subtype=gaming -DGR_MODE -create-app -m -O3 -pragma-define:CRT_ENABLE_STDIO=0 -Cz--audio -Cz--fast -o moon-gr src/moon.c
zcc +mc1000 -DGR_MODE -create-app -m -O3 -pragma-define:CRT_ENABLE_STDIO=0 -Cz--audio -Cz--fast -o moon-gr-basic src/moon.c
```

## O que foi testado

- Compilação limpa das quatro variantes (CG6/GR × TLOAD/
  BASIC); tamanhos e fim do BSS conferidos contra os 16 KB.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do
  AY simulada impondo a direção do reg7 (começando com a
  direção errada de propósito), rodado nas duas versões de
  vídeo: **30/30 verificações na CG6 e 30/30 na GR** —
  porta de vídeo de cada modo (`0x98`/`0x88`), reg7 no
  título e reescrito nas varreduras,
  linhas Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor
  IM1 próprio, título desenhado, `M` começando no modo
  teclado, rolagem com pontos por distância, `P` acelerando
  e `O` freando, `Q` pulando e pousando, tiro destruindo
  rocha plantada (+50) e disco plantado (+100), setor
  avançando com bônus, cratera sob o veículo batendo e
  perdendo veículo, pulo plantado sobre a cratera contando
  (+30) sem bater, fogo começando no modo joystick com
  direita acelerando, cima pulando e fogo atirando, fim de
  jogo voltando ao título. Os quatro previews
  (`preview-*.png`, `preview-title-*.png`) saíram daí, um
  par por versão de vídeo.
- Um piloto automático simples no mesmo emulador jogou
  90 s simulados nas duas versões sem bater, chegando ao
  setor 3 com cerca de 3000 pontos (23 crateras puladas,
  11–12 rochas e 2–3 discos destruídos) — o ritmo medido
  rolando livre foi de ~20 quadros/s.
- **Não provado pelo smoke test:** carregamento da fita,
  cores exatas, ritmo e sensação do pulo, flicker e
  teclado/joystick de tela no MAME4droid de verdade — é o
  teste do Marcelo. Se algo parecer errado, uma foto da tela
  ajuda a diagnosticar.

## Limitações e próximos passos

- Um jogador só; recorde só enquanto o programa estiver ligado.
- Sem tanques nem minas: os perigos são crateras, rochas,
  discos e bombas. É a simplificação declarada desta versão.
- Placar limitado a 30000 pontos (int de 16 bits); vida
  extra a cada 5000.
- O WAV usa `--fast` (pensado para emulador); para um
  MC-1000 real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade do
  pulo, largura das crateras e bônus de setor depois do
  primeiro teste real, e inimigos de solo se o Marcelo
  quiser.
