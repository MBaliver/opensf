# Roadmap do OpenSF

Meta: paridade com o motor original do ShadowFlare. Depois dela, os extras.

Legenda: ✔ feito · ◐ parcial · ☐ falta. "Conferido" quer dizer comparado com o
executável original; o que foi só visto em tela gerada está marcado como tal.

## Onde estamos

| Área | Estado |
|---|---|
| Formatos de arquivo (mapas, sprites, animações, sons, itens, tabelas, scripts, saves, configurações, máscaras do mapa) | ✔ todos abrem |
| Mundo: chão, objetos, sombras, ordenação, escuridão, luzes e camadas/tintas de personagens | ✔ |
| Movimento, colisão, caminho, câmera | ✔ |
| Combate corpo a corpo, projéteis, magias, minas, armadilhas | ◐ faltam combos/stagger/efeitos de estado (fase 3); bowgun, reflexão e `SF_OPT_MP_COST` feitos |
| IA dos inimigos (`Control.aid`) | ✔ |
| Companheiro: segue, luta, sobe de nível, leva dano, `TALKPARTNERSTATUS` | ◐ a IA é nossa, não a do original; ordens `TAB`, KO temporizado e modo INACTIVE já seguem o original |
| Itens: mochila, cinto, equipamento, desgaste, loja, armazém (`lists[2]`), mouse/tooltip | ✔ |
| Interface: barra, itens, STATUS, loja, warp gate, mapa, missões, ajuda, opções, bússola | ◐ ver fase 1 |
| Scripts: 76 de 76 comandos | ◐ ver fase 2 |
| Salvar e carregar no formato original (`.Ssv`) | ◐ faltam `unk_b`, `tail[5]` e persistência dos slots 9..10 (armas I/II) |
| Tela de título, criação de personagem, troca de classe | ☐ |
| Multijogador | ☐ |
| Áudio (`Voice00.Voc`, `BGM00..06.Voc`, mixer SDL3) | ◐ falta atenuação por distância, pan estéreo e polifonia por clipe |

## Fase 1 — Interface e teclas do jogo

Tudo o que a ajuda e o executável do original listam.

- ✔ Opções do ESC: objetos e sombras semitransparentes, escuridão, alcance e
  prioridade do clique, volumes
- ✔ Lista de missões (Q), ajuda (H), créditos (ScrollLock), mapa (N)
- ✔ Janela de magias (M) com os atalhos F1–F8, itens especiais (X), modo de
  força (P), teclas 1–8 do cinto
- ✔ Sprites somados à tela (brilhos, fogo, vapor, magias) e camadas/tintas do
  jogador (sem fogo em espadas comuns) e dos personagens do `.Mct`
- ✔ Bússola (`SETCOMPASSES`, sem faixa escura de magia) e nome da missão
  (`DRAWQUESTNAME`)
- ✔ Itens no mouse: pegar/soltar/trocar, jogar no chão, duplo clique / clique
  direito, armazém (`lists[2]`), ícones `?` e desgaste, tooltip completo
- ☑ Ordens ao companheiro com `TAB` + clique (atacar, mover, pegar item, investida,
  status ao clicar nele) e medidor/botão ACTIVE/INACTIVE no HUD. Falta: atacar
  objetos com `+0xe8` (o "ativar botão" era isso; não temos objetos destrutíveis)
- ☑ "Check Targets" (`0x00416bb0`): quadrado do alcance do clique em volta do cursor, cor por alvo (vermelho inimigo, amarelo item); campo 8 do cfg liga/desliga. Falta: objetos com `+0xec` em vermelho
- ✔ Botões `RUN/WALK` na barra (`Bar.njp` padrões 10/11 + clique)
- ✔ Botão `MINE` na barra (`Bar.njp`) e `CapsLock`/botões I e II para alternar
  conjunto de arma/escudo
- ☑ Captura de tela (`PrintScreen` -> `ScreenShot/%08d.Bmp`) e imagem de save
  (`Pause` -> `<save>.Bmp`, 391×114 em volta do jogador)
- ☑ `StatusIcon.njp`: missão (0), desgaste (2) e o elemento do inimigo na
  etiqueta do nome (3..10). Não há ícones de estado sobre a cabeça no original;
  `JobIcon.njp` é carregado mas nunca desenhado
- ☑ Botão "Change Career" e o tooltip da janela `STATUS` (corte do Attack com bowgun fora do Hunter; é o único do original)
- ☑ Janela de troca de cor de equipamento (`CHANGECOLOR` / `0x0040f9e0`): abas arma/escudo/armadura, 16 tintas, prévia girável, Restore, OK/Cancel
- ☑ Fonte original: `Font01.njp` (padrão 0, células 6×12 por código de byte) no lugar da nossa 5×7; acentos Latin-1 nossos por cima; a 5×7 fica de reserva sem o arquivo
- ☑ Balões de fala com a arte original (`Hukidasi.njp`: cantos 0..3, rabicho de fala 4 e de pensamento 5; o `.Sdw` não é usado pelo executável), tamanho e posição do original (`0x456bb0`)
- ✔ Chuva por baixo da escuridão e das janelas
- ☑ `SFlare.Cfg`: "Save Image at Game End" (campo 6: a imagem do save ao "Salvar e sair") e o ON/OFF do "Click Range" (campo 8: a caixa em volta do cursor) lidos, com linhas no menu ESC e gravados no `opensf-video.cfg` (o `SFlare.Cfg` continua só lido)
- ☐ Conferir numa janela de verdade: cliques do menu, loja, warp gate,
  missões, ajuda, mouse e tooltip

## Fase 2 — Scripts e campanha

76 de 76 comandos implementados (`scr.c` + `sfplay.c`):

- ✔ `SETCOMPASSES`, `SETUNLOCKSW`, `RESSURECT`, `DRAWQUESTNAME`, `SETITEMDIRECT`
- ✔ `GETPLAYERLIFE`, `GETPLAYERMENTAL`, `HEALMENTAL`, `GETEXPERIENCE`,
  `GETNEARPLAYERPOS`, `CALCANGLE`
- ✔ `C_STOP`, `C_MOVABLE`, `C_ACTIONREQ`
- ✔ `ENABLECLASSCHANGE`, `GETCLASS`, `MEMORIZEMAGIC`, `CHECKMEMORIZEDMAGIC`
- ✔ `GETCHARTRANS`, `DELETEWARPGATE`, `TALKPARTNERSTATUS`, `ROUTINNET`
- ✔ `CHANGECOLOR` (a janela de tintura da Fase 1)
- ☑ Os 36 cenários: lista lida da pasta `Scenario/` (todos carregam, tabela em `docs/formats.md`); flags iniciais `SHOW/MEAN/EXST` de NPCs e inimigos lidas do `.Mct` e aplicadas aos NPCs (os companheiros do canil só aparecem quando o script os ativa)
- ◐ Campanha: o grafo de warps foi conferido (108 de 112 warps válidos, os 36 cenários alcançáveis a partir da cidade inicial; os 4 restantes apontam para cenários cortados, `00000002` e `99000007`, e são ignorados). Falta jogá-la de ponta a ponta numa janela de verdade

## Fase 3 — Combate, personagem e áudio (auditoria do executável)

Lacunas levantadas na comparação direta com `ShadowFlare.exe`:

- ☑ Combate: penalidade de bowgun para não-Hunter (`40%..90%`) e múltiplos
  projéteis feitos; Triple Attack do Warrior feito (três golpes 5→7→8 / 15→17→18
  com avanço e tremor, golpe próprio com subtipo 1) e chart do ataque pelo
  subtipo da arma (bowgun no chart 10); ataque especial do Hunter no Modo de
  Força feito (33%: um virote em cada inimigo a até 2000 unidades)
- ◐ Jogador ao sofrer dano: stagger/knockback (`0x00443cb0`) feito (tabela 25,
  sempre ao conjurar, imune na corrente do Warrior, empurrão decrescente) e as
  marcas das magias feitas (gelo: Ice Bolt/Ice Blast/Dread Deathscythe; pedra:
  Medusa, quadro 0 em cinza, sem reiniciar o stagger); faltam as resistências
  (`0x450d90`), o bônus da tabela 26, bloqueio de
  `Energy Shield`/`Moon` no Modo de Força (reflexão do `Counter Burst` e Exp do
  `Magic Shield` já feitas)
- ◐ Magias: `Transport` feito (portal até a cidade e volta, as 4 peças e o nome do dono), gelo, pedra e
  efeito de impacto no corpo (palavra 0x22) das magias feitos (jogador e inimigos); falta multi-acerto de `Dread Deathscythe`/
  `Sonic Blade`/`Elemental Strike`; velocidade de
  conjuração e de golpe feitas (tabela 4 → passo, tabela 20 por magia)
- ◐ Companheiro: modo INACTIVE (ignorado pelos inimigos, regen `hp_max/1000`)
  e KO temporizado (`900`/`600` ticks) feitos; falta a IA fiel ao
  `RKC_RPG_AICONTROL` / `0x0045f670`
- ☑ Itens e economia: `% HP/MP regen` e itens especiais `98000000/3/4`; ouro no
  armazém são pilhas (não há contador à parte; só as da mochila contam);
  `IDENTIFY` / `CHECKUNOPINIONITEM` / magia Identify varrem também o armazém
- ☑ Morte (`0x00435b60`): metade do ouro, item do mouse e voz por sexo; queda no
  chart 4 (direção 8), efeito 21010 e 120 ticks de espera antes do clique
- ☐ Áudio (`RKC_DSOUND.dll`): atenuação por distância, pan estéreo e polifonia
  por clipe (`Voice00.Voc`), suporte a `BGM07..10` se presentes
- ☐ Decifrar os campos restantes do `.Ssv` (`unk_b`, `tail[5]`) e do fim dos
  registros do `Item.Ibn` (ex.: campos de órbita/perfuração de armas)

## Fase 4 — Começo e fim do jogo

- ☐ Tela de título (`Title.njp`, fumaça `Smoke%02d`, `System/Title/Music/BGM00.Voc`)
- ☐ Criar personagem: nome, sexo, aparência (`Select.njp`)
- ☐ Lista de saves (6 slots) com a imagem `.Bmp` de cada um; apagar save
- ☐ "Salvar e voltar ao título", confirmações de saída e foto final do jogo
- ☐ Epílogo e créditos finais ligados ao fim da campanha

## Fase 5 — Multijogador

- ☐ Decifrar o conteúdo das mensagens (`0x0d`, `0x11`, etc. — o transporte TCP
  já está documentado)
- ☐ Anfitrião e até três clientes, compatível com o jogo original
- ☐ Chat (`ENTER`) e flags/blocos de rede dos scripts (`ROUTINNET`, `*NET`)
- ☐ Troca de itens entre jogadores

## Fase 6 — Arrumação do código

Necessária para o 3DS e para qualquer pessoa conseguir contribuir.

- ✔ Dividir `sfplay.c` em módulos (`play.h`, `play_audio.c`, `play_world.c`,
  `play_game.c`, `play_ui.c`, `sfplay.c`)
- ☐ Lógica do jogo sem SDL, em `src/game/`, reaproveitada pelo 3DS
- ☐ Testes automáticos para os leitores de formato e para as contas de combate
- ☐ 3DS: do visualizador de mapas ao jogo (tela de baixo: barra e janelas)

## Extras (depois da paridade; todos desligáveis)

Pedidos em 2026-12-10, nesta ordem:

1. Zoom do mundo com a roda do mouse
2. Poções empilháveis, com a quantidade no canto do ícone
3. Coleta automática por categoria (ouro, poções...)
4. Tecla para mostrar o nome de todos os itens no chão
5. Magias nas casas do cinto
6. Inventário do companheiro
7. Modo em que não se perdem magias ao trocar de classe (depende da fase 3)

Ideias sem data: comparar itens, minimapa, barra de vida dos inimigos,
controle (gamepad), teclas remapeáveis, tradução dos diálogos, salvamento
automático, mods, multijogador pela internet.

Regra para os extras: o `.Ssv` continua abrindo no ShadowFlare original. O que
o formato não comporta fica num arquivo ao lado do save.
