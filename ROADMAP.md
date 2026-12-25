# Roadmap do OpenSF

Meta: paridade com o motor original do ShadowFlare. Depois dela, os extras.

Legenda: ✔ feito · ◐ parcial · ☐ falta. "Conferido" quer dizer comparado com o
executável original, rodando os dois lado a lado; "jogado" quer dizer visto por
uma pessoa numa janela de verdade. O que já está feito fica resumido em uma linha
por área; os detalhes estão no `git log` e em `docs/formats.md`.

## Onde estamos (2026-12-25)

Como se confere: `tools/difftest` roda o original e o OpenSF com o mesmo roteiro de
teclas e cliques, em 146 cenas (todos os 36 cenários, chefes, magias, golpes,
janelas, loja, morte, epílogo), e compara tique a tique cada sorteio do
`rand()` e quem o pediu, as imagens, os sons, o HP e o MP.

| Área | Estado |
|---|---|
| Formatos de arquivo | ✔ todos abrem; os saves regravam byte a byte |
| Mundo: chão, objetos, ordem de desenho, transparência, luzes | ✔ conferido imagem a imagem |
| Movimento, colisão, caminho, câmera | ✔ conferido |
| Inimigos e companheiro (IA, golpes, tiros, morte) | ✔ conferido: mesmos sorteios, na mesma ordem |
| Itens, loja, armazém, desgaste, queda de itens | ✔ conferido |
| Scripts: 76 de 76 comandos, 36 cenários, grafo de warps | ✔ conferido nas cenas; falta jogar a campanha inteira |
| Combate, magias, estados, armadilhas, minas | ✔ conferido |
| Interface, título, criar personagem, epílogo, créditos | ✔ conferido |
| Áudio | ✔ mesmos clipes nos mesmos tiques |
| Salvar e carregar (`.Ssv`) | ✔ |
| Multijogador | ✔ anfitrião e até três clientes, nos dois sentidos com o jogo original: golpes, magias, minas, portais, companheiros, lugares dos inimigos, saques, quedas, renascimento e mapas sem o anfitrião; sem conferir com o original: `0x30` (Increased-Power) e scripts da cidade (`0x21`/`0x22`) |
| Funções do executável e das DLLs | ✔ 3626 no catálogo: 1518 do jogo, todas lidas e feitas; 2108 de biblioteca |

## Próximos passos, em ordem

1. Jogar a campanha de ponta a ponta numa janela de verdade
2. Capítulos 2 a 4: os 209 mapas carregam e jogam. Falta fechar a comparação com o original: últimas diferenças de
   imagem, 12 gravações do original a refazer, mais chefes, baús e chuva (`~/.cache/opensf-work/baseline-ch24`)
3. O cliente de lobby da comunidade ShadowFlare Brasil (à espera das respostas do dono)

Regra dos mods (`docs/net-design.md` 9g): o motor tem paridade com o jogo. *Softmods* não atrapalham o crossplay com o
original e ficam ligados em rede; *hardmods* só rodam entre OpenSF com o mesmo conjunto. Conferido com o jogo original
em 2026-12-25: com todos os softmods ligados ele joga com o OpenSF nos dois sentidos; com um hardmod, ele recusa.

Versões: `.github/workflows/build.yml` compila e testa Linux e Windows; uma tag `v*` publica as duas.

## Fase 1 — Interface e teclas

Feito: menu ESC com as opções do original, missões, ajuda, créditos, mapa,
magias, itens especiais, modo de força, cinto, bússola, mouse e tooltip,
ordens ao companheiro (inclusive buracos e alavancas), Check Targets (vermelho sobre cenário que vale por um inimigo), RUN/WALK, MINE, conjuntos de arma,
captura de tela e imagem do save, ícones de estado, Change Career, troca de
cor, fonte e balões originais, `SFlare.Cfg`, teclas configuráveis.

- ✔ **Teclas configuráveis no menu ESC** (não existe no original):
  - página "Teclas" no menu ESC: uma linha por ação (55 ações, 3 páginas),
    até duas entradas cada; o padrão é o teclado do original e depois os
    extras do OpenSF
  - teclas, roda para cima/baixo, roda lateral, botões 3, 4 e 5 do mouse, cada
    um com ou sem `Ctrl`, `Shift` e `Alt`
  - ações novas: magia anterior/seguinte na barra (padrão: roda para
    cima/baixo) e zoom da câmera (padrão: `Ctrl` + roda)
  - aviso em vermelho quando duas ações usam a mesma entrada; botão "Voltar ao
    padrão"
  - gravado em `opensf-keys.cfg` (formato em `docs/formats.md`), nunca no
    `SFlare.Cfg`
  - fixos: clique esquerdo e direito, ESC e as teclas dentro de diálogos e
    janelas
- ✔ Página "OpenSF Options" no menu ESC, com as opções que não existem no original: "Per-sound Volume" (desligada), "Steady Attack" (ligada: sem o tremor de ±10 unidades nos golpes do Warrior), "Double Click on Items" (desligada) e "Credits after the Last Epilogue" (desligada). Regra: com tudo desligado, o jogo é o original, só que na engine nova. Gravadas em `opensf-video.cfg` (`--crop-osf`, `--crop-orig`). A barra de magias só desliza quando uma janela aberta a cobriria: em 4:3 e 16:10 como no original, e de 16:9 para cima fica parada
- ✔ Extras de HUD (OpenSF, cada um com sua chave em "OpenSF Options" > Interface, todos desligados e "soft": funcionam em rede;
  gravados em `opensf-extras.cfg`): contagem no cinto (o bolso + os iguais na mochila, que o motor gasta
  primeiro), dica com as porcentagens de abates que decidem a classe oferecida (sobre o nome da classe no STATUS),
  nome do elemento colorido ao lado da etiqueta do inimigo (os inimigos não têm nível nos dados), missão ativa no canto
  de cima à direita (título e texto: a tabela 700+n não tem etapas) e avisos sobre a barra (HP do companheiro abaixo de
  30 %, sem poção de cura com HP abaixo da metade, mochila cheia ao pegar). O ícone de durabilidade baixa já é do
  original (StatusIcon 2, `0x44faa0`). `--hud-extras` (ou `--crop-x hud_...`) liga todos num `--crop`
- ✔ Ordens ao companheiro: TAB + clique num objeto com `+0xec` manda o
  companheiro atacar o inimigo por trás dele; TAB + clique numa alavanca
  (`+0xe8 = 1`) o faz saltar até ela e acioná-la. Conferido no executável
  (`0x448b50`, `0x460420`, `0x460a00`). `+0xe8` não é "destrutível": marca
  alavancas. O que se quebra é o "Enemy Hole" (inimigo sem corpo, `char -1`)
  que o cenário com `+0xec` representa; ver `docs/formats.md`, "Destructible
  scenery and levers". Testes sem janela: `--crop-break N`,
  `--crop-break-order T`, `--crop-lever ID T`
- ✔ Check Targets: a caixa fica vermelha sobre cenário com `+0xec` (e sobre
  inimigos), como no original (`0x416bb0`)
## Fase 2 — Campanha

- ☐ Jogar a campanha de ponta a ponta numa janela de verdade (os 36 cenários
  carregam e o grafo de warps foi conferido; os 4 warps para cenários
  cortados, `00000002` e `99000007`, são ignorados)

## Fase 3 — Combate, personagem e áudio

Feito: Triple Attack do Warrior, tiro especial do Hunter, penalidade e
múltiplos virotes da bowgun, stagger e empurrão do jogador, queda e morte,
ritmo de golpe e conjuração, Transport completo, gelo e pedra das magias,
efeito de impacto no corpo, regeneração e itens especiais, Identify no armazém.

- ✔ Regeneração como o original (2026-12-10): não existe regeneração base de
  HP nem de MP; só equipamento (Life/Mental Recovery), os dois amuletos +5 e o
  dreno de Moon/Berserker, a cada 3 ticks (`0x44f2f0`). Removido o +1 HP e +1 MP
  a cada 1,5 s que o OpenSF tinha inventado. `--test-regen` mostra os números.
- ✔ Consumíveis como o original (`0x44a240`, 2026-12-10): Capsule e as fontes/frutas
  de MP restauram MP (antes davam 25 de HP), porcentagens do máximo, bônus de
  "Effect of Stamina/Mental Medicine", Meat cura o companheiro, e o item que não
  muda nada não é gasto. Som 0x10 em todos.
- ✔ Paridade da rodada R1 (2026-12-10, `docs/re/r1-divergences.md`): pegar item
  como `0x449ef0` (minas no contador, cinto primeiro, mão com a janela aberta, som
  0x30); HEALLIFE não revive o companheiro caído; MESSAGEBOX/MESSAGEBOXVALUE como o
  original desenha (centrado, caixa de 3 px a meia opacidade, sombra +1,+1, texto
  como gravado); CREATEITEM de ouro em pilhas de até 10000; CHECKITEMEXIST/DELETEITEM
  nos conjuntos do motor; GETPARTNERLIFE devolve (-1, -1) com o companheiro caído;
  carregar recalcula os doze atributos-base; as travas dos conjuntos de arma
  bloqueiam a janela de itens (os cliques I/II são do original e ficam sempre ligados); preço de compra sem piso; CREATEOPTIONANGLE com todos os operandos
  mapeados (dano fixo, stagger, efeito no corpo). Testes: `--crop-ops v/x/h l n c f i L P T`
  e `--crop-cmd`.
- ✔ Opção "Belt Press Effect" (OpenSF, ligada): o bolso do cinto usado desenha
  o ícone 1 px para baixo e à direita, 35 % mais escuro, por ~150 ms; no lugar do
  piscar. Mesmo 18º número do `opensf-video.cfg`.
- ✔ Magias: todas as que lançam algo seguem o seu objeto no original, para
  o jogador e os inimigos: velocidade da tabela 35 (o 200/250 era a altura
  do desenho), mísseis sem alcance máximo (até parede ou corpo), caixas,
  sons, perfuração (tabela 21), teleguiadas (`Flame Strike`,
  `Elemental Strike`), linhas e anéis que param na parede (`Plasma`,
  `Earth Spears`, `Lightning Storm`, tabelas 204–206), golpes em volta do
  conjurador (`Hell Fire`, `Ice Blast`), explosão do `Mud Javelin`, tremor de
  tela, ritmo de quadros `+0x70`, altura do desenho (`int 9`), teste de
  parede só pela caixa passável, MP no clique também para magias no jogador
  e efeito `21020` do `Heal`. O objeto do jogador nasce no início da
  conjuração e espera o quadro do golpe (as foices do `Dread Deathscythe`
  ficam de pé na preparação); um stagger não o cancela. Conjuração no gráfico
  11 ou 13 conforme a magia, depois 12 ou 14 parado; ritmo da conjuração com
  a tabela própria (0,6 … 1,9) e passo 9 no Modo de Força. `Heal` cura
  `T17`% conferido
- ✔ Stagger: resistências do personagem (`0x450d90`: chance, tempo e
  imunidade ao empurrão), bônus por elemento da tabela 26, tabelas 70–78 das
  magias e atraso/bloqueio do empurrão no jogador
- ✔ Inimigos: empurrão do stagger tick a tick como o original (`(tempo − t) ×
  120 / tempo`, `0x45bb20`)
- ✔ Bloquear `Energy Shield` e `Moon` (junto com `Berserker`) no Modo de Força
  (e o Modo de Força desliga `Berserker`)
- ✔ Mapas visitados: ficam na memória até sair do jogo, como no original (`0x425e00`, `0x426200`): inimigo morto continua
  morto, item no chão continua no chão. Em rede, ainda não
- ✔ Companheiro: IA fiel ao original (`0x45f410..0x462980` em
  `src/core/partner_ai.c`), tabela `800+k` corrigida, salto em área, dash,
  busca, órbita/coleira, passivo com regeneração e reação a dano/KO
- ✔ Companheiro ferido por tiros, magias e armadilhas (`0x45e1e0`, `0x45f9f0`,
  `0x412a40`): o companheiro é alvo de tudo o que os inimigos lançam (máscara
  `0x13`), não só do que mira nele; um tiro que toca os dois acerta o mais
  próximo; rolagem de acerto na evasão física (golpe, flecha, armadilha) ou
  mágica (magia); dano `(rand%3+9) × ataque × mult/100 − defesa` com o
  elemento do ataque contra o dele; stagger pela tabela 25 ou pelas tabelas
  70..78 no elemento dele (+ tabela 24 linha 5 se o elemento for o oposto),
  gelo, nocaute de 900/600 ticks. Também corrigido: flechas inimigas usam a
  evasão física e a armadilha rola 9999 (98 %) também no jogador; o
  companheiro encara o atacante quando é empurrado. `sfplay --crop OUT
  --test-partner-hit melee|bolt|spell:N|trap [N]` confere sem janela
- ✔ Ouro no armazém: o clique direito num monte de ouro (mochila, depósito ou
  aba do armazém, mão vazia) abre a caixa de quantidade do original
  (`0x441ab0`; texto de 48 x 20 no cursor − 24, fonte 1, até 5 caracteres,
  Enter responde, Esc fecha). Valor menor que o monte separa essa quantidade
  para a mão, igual leva o monte todo, maior não faz nada; toca o som `0x55`.
  O ouro guardado continua sendo montes (ícone e dica), sem contador nem
  botão de depósito, como no original. `--crop-ops "y16,z300,j0"` confere sem
  janela (`y` clique, `z` teclar o valor, `j0` Enter, `j1` Esc)
- ✔ Áudio (`RKC_DSOUND.dll`): o original não atenua pela distância nem usa
  pan (todo efeito toca centrado no volume de efeitos); um som do mundo só
  toca a até 3000 unidades do jogador (ou se for global); cada clipe tem
  `extra + 1` cópias (5 no `Voice00.Voc`) e, com todas tocando, o som novo é
  descartado; música `BGM00..10` (o jogo só traz 00..06) e recomeça a cada
  troca de cenário. Conferido com `sfplay --audio-test` (driver `dummy`)
- ✔ Áudio: todo efeito no mesmo volume, como o original; os volumes por som
  do OpenSF (0,5 a 1,0) viraram opção do jogador no menu ESC ("Volume por
  som (OpenSF)", desligada por padrão)
- ✔ `.Ssv`: os campos que faltavam têm nome. `unk_b` é o RUN/WALK da barra
  (`run`, 1 = correr), o antigo `unk_a` são as minas; `tail[5]` é o conjunto
  de armas em uso (0 = I, 1 = II) e quatro travas (arma I, arma II, escudo I,
  escudo II). Os slots 9..10 já eram gravados: o original guarda sempre o
  conjunto em uso em 0/3 e o outro em 9/10, e o OpenSF agora grava e lê o
  conjunto e as travas, então trocar de conjunto (CapsLock, botões I/II)
  sobrevive a salvar e carregar. Reescrever um save sem mudanças dá o mesmo
  corpo byte a byte (`sfinfo` confere; `sfplay --crop-ops w0,r0` troca o
  conjunto e o RUN/WALK para testar)
- ✔ `Item.Ibn`: o fim dos registros das armas tem nome. `tail[13]` é o
  efeito da arma no corpo atingido (golpe ou virote); `tail[21..25]` são os
  virotes da besta: tipo (objeto e faíscas), padrão (0 um, 1 dois lado a
  lado, 3/5/7 leque; os pares acima de 0 teleguiados), dois parâmetros e
  perfuração. O OpenSF toca as faíscas e o efeito da arma nos golpes e
  virotes que acertam, deixa o virote perfurante seguir, guia os
  teleguiados e mostra a linha "Orbit Efficiency" no tooltip
  (`sfplay --crop-weapon ID --crop-bolt N` testa sem janela)
- ✔ Virotes: os quatro tipos visuais (`0` pedra `OPTION/00000001`, `1..3`
  flecha/fogo/gelo `OPTION/00000000` com `layer_mask` `0x3`/`0x7`/`0xB`),
  `tail[23]` (velocidade 60..120) e `tail[24]` (taxa de curva teleguiada, 0
  nos dados originais)
- ✔ Portal do Transport no `.Ssv`: confirmado no executável (`FUN_0044b580`)
  que o formato `ShadowFlare0005` não grava o portal ativo no save
## Fase 4 — Começo e fim do jogo

- ✔ Tela de título (`Title.njp`, fumaça `Smoke00..09`, `System/Title/Music/BGM00.Voc`)
- ✔ Criar personagem: nome e sexo (o original não tem aparência), `Select.njp`, `.Ssv` novo como o `0x440f70` (`--crop-select`)
- ✔ Lista de saves (6 slots) com a imagem `.Bmp` de cada um; carregar e apagar save (`--crop-title`, `--crop-saves`)
- ✔ "Salvar e voltar ao título", "Salvar e sair" e "Sair sem salvar" com a confirmação YES/NO do original (`0x4103c0`), "Now saving the data" e a foto do save (`.Bmp` 391×114) antes de sair; voltar ao título funciona mesmo com o jogo aberto direto num save (`--crop-confirm`, `--test-flow title|exit`)
- ✔ Epílogo e créditos finais ligados ao fim da campanha: o `STARTVISUAL 0` do Capitão (`QUEST10`/`SAVE11 = 2`) salva, tira a foto final do mundo, mostra o epílogo (`Waiting.njp` 4, entrada de 120 ticks, clique liberado no 300) e depois a foto e o `SHADOW FLARE STAFF` sobre preto, e volta ao título. Os créditos no fim são do OpenSF: no original só abrem com `ScrollLock` (`--crop-epilogue`, `--crop-endgame`, `--test-flow endgame`)
## Fase 5 — Multijogador

Descrição em `docs/net-design.md`; mensagens em `docs/re/exe-netmsg.md`.

- ✔ Mensagens do jogo original decifradas; anfitrião e até três clientes
- ✔ Chat, equipamento e aparência, nomes, portais, itens no chão, ouro, troca de mapa, janela de entrada
- ✔ Com o jogo original: OpenSF como cliente e como anfitrião
- ✔ Marco 4: cada mapa com um jogador vive no anfitrião; inimigos perseguem todos; golpes, magias, minas e companheiros dos
  outros em cada máquina; Transport, reviver (`0x24`), quedas, portas nos dois sentidos com o original; a página de erro igual pixel a pixel
- ☐ Conferir com o original: Increased-Power (`0x30`) e scripts da cidade (`0x21`/`0x22`)
- ✔ Sockets no Windows: `net_test` e `net_io_test` no `.exe` (Wine e Windows da CI)
- ☐ Jogo pela internet

## Fase 6 — Arrumação do código

- ☐ Lógica do jogo sem SDL, em `src/game/`, reaproveitada pelo 3DS
- ◐ Testes automáticos: `net_test` (241 verificações), `net_io_test`, `osx_test`, `extras_test` e os `--test-*`; faltam os leitores de formato
- ☐ 3DS: do visualizador de mapas ao jogo (tela de baixo: barra e janelas)

## Extras (depois da paridade; todos desligáveis)

Pedidos em 2026-12-10, nesta ordem:

1. ✔ Zoom da câmera: chave "Camera Zoom (Ctrl + Wheel)" (desligada) em OpenSF Options > Camera (`opensf-extras.cfg`); `Ctrl` + roda
   passa por 1x, 1,5x, 2x e, afastando, 0,5x, 0,25x e 0,125x (2026-12-16; antes o passo de afastar parava na largura do 21:9). O mundo é
   desenhado menor e ampliado, o HUD fica 1:1; cliques, caixa de seleção, nomes e escuridão seguem o
   zoom. Desligada, o jogo é byte a byte o mesmo (`--test-zoom N`, `docs/formats.md` "Camera zoom")
2. Poções empilháveis, com a quantidade no canto do ícone
3. Coleta automática por categoria (ouro, poções...)
4. Tecla para mostrar o nome de todos os itens no chão
5. Magias nas casas do cinto
6. Inventário do companheiro
7. Modo em que não se perdem magias ao trocar de classe

Feito (2026-12-14): a página "OpenSF Options"
tem seções (Geral, Interface, Itens, Companheiro, Câmera) e os extras novos
ficam em `opensf-extras.cfg` (`chave=valor`; uma linha de `OSF_EXTRAS` em
`play.h` declara cada um, com a classe). Em rede: os "soft" funcionam sempre, também
com o original; os "hard" só com "Hard Mods in Network Games" ligada (desligada por
padrão) e com os mesmos ligados em todos os jogadores; os "solo" ficam desligados
(`docs/net-design.md` 9g). Seção Itens, todos desligados por padrão: nomes de todos os itens no chão com Alt (item 4), comparar
com o item equipado, pegar ouro ao passar por cima (parte do item 3; "hard"),
Ctrl+clique move/vende/compra (Ctrl+Shift: todos iguais), destacar itens que
não pode usar, botão Ordenar na mochila e no depósito.

Ideias sem data: minimapa, barra de vida dos inimigos,
controle (gamepad, que pode usar a mesma tela de teclas), tradução dos
diálogos, salvamento automático, mods, multijogador pela internet.

Regra para os extras: o `.Ssv` continua abrindo no ShadowFlare original. O que
o formato não comporta fica num arquivo ao lado do save.

## Combate e áudio (conferido no executável)

- ✔ Sons dos golpes: grunhido por golpe (combo do Warrior), som da arma no tick 6, clipe 6 quando o golpe acerta (jogador e inimigos), tabelas de sons por célula dos inimigos e grito de morte. `OPENSF_SFX_LOG=1` diz o motivo de cada som
- ✔ Dano reconferido (0x412a40, 0x443cb0, 0x459690): fórmulas iguais às do executável; `--crop-fight N` imprime a tabela
- ✔ Mina: desenhada (`Pattern.Njp` do 00001000, armada aos 40 ticks), bipe 0x36 e explosão 0x1d
- ✔ Mina plantada, regra do executável (0x42bd40, objeto filho + relógio da mina): padrão 0 até o tick 40, padrão 1 (as pernas abertas) e bipe a cada 20 ticks; a caixa de gatilho ±150 só passa a valer no tick 45 e acerta o primeiro inimigo; a explosão sai um tick depois; depois dela o objeto segue até o tick 80 jogando destroços (1002/1003 de 2 em 2 ticks do 12 ao 40, cada vez 50 mais longe; 4 pedaços 1005..1008 com o rastro 1004 que sobem e quicam). A tecla da mina não toca som (só o botão da barra, 0x3a) e, segurada, planta uma a cada 10 ticks. `--crop-mine-show N [--mine-boom T]`
- ✔ Mina, golpe por trás, dano fixo e sons de morte e de tiro dos inimigos: conferidos nas cenas `mine`, `en_*` e `boss_*` (2026-12-22)

## Andador: velocidade (2026-12-10, interno)

- ✔ Índice de paredes (`sf_nav_index_build`, grade de células de 320 unidades montada ao carregar o mapa): `sf_nav_area_free` e `sf_nav_move_slide` só olham as paredes perto da caixa, na mesma ordem de antes. `sfplay --test-nav-diff GAMEDIR` compara com a varredura completa (`*_ref`) em caixas e movimentos aleatórios nos 36 mapas: 0 diferenças.
- ✔ O custo de `--test-reach` não era a lista de paredes (no máximo ~300 por mapa) e sim `sweep_one`, que andava de unidade em unidade ao longo de movimentos longos do A* (`sf_nav_find_path_box`) para cada célula bloqueada. Sem a dica de deslize ele agora salta direto à janela em que a caixa pode tocar o obstáculo (busca binária no eixo interpolado, que é monótono); o resultado é o mesmo (o teste acima compara com o passo a passo). 00000001: 9,4 s -> 0,18 s; 00010003: não terminava -> 4,8 s; os 36 cenários: 12 s.
- ✔ `sfplay --crop OUT --test-tickcost GAMEDIR ID`: 600 ticks do mundo, ms médio e pior. O tick do jogo já custava ~0,01 ms (as paredes são poucas); nada muda ali.
- Alcance (`--test-reach`, 36 cenários): 978 lugares, 265 alcançados pelo jeito antigo e 265 pelo andador, 0 perdidos, 0 ganhos.
