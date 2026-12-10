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
| Combate corpo a corpo, projéteis, magias, minas, armadilhas | ◐ faltam combos/stagger/efeitos de estado (fase 3) |
| IA dos inimigos (`Control.aid`) | ✔ |
| Companheiro: segue, luta, sobe de nível, leva dano, `TALKPARTNERSTATUS` | ◐ a IA é nossa, não a do original; sem ordens `TAB`, KO temporizado ou proteção em modo passivo |
| Itens: mochila, cinto, equipamento, desgaste, loja, armazém (`lists[2]`), mouse/tooltip | ◐ falta troca de armas I/II (`CapsLock`), ouro no armazém e regen de equipamento (fase 3) |
| Interface: barra, itens, STATUS, loja, warp gate, mapa, missões, ajuda, opções, bússola | ◐ ver fase 1 |
| Scripts: 75 de 76 comandos (`CHANGECOLOR` é stub sem janela) | ◐ ver fase 2 |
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
- ☐ Ordens ao companheiro com `TAB` + clique (atacar, mover, pegar item,
  ativar botão, status) e medidor/botão do companheiro no HUD
- ☐ "Check Targets" (`0x00412950`): destacar/examinar inimigos, objetos e itens
- ✔ Botões `RUN/WALK` na barra (`Bar.njp` padrões 10/11 + clique)
- ☐ Botão `MINE` na barra (`Bar.njp`) e `CapsLock` para alternar conjunto de
  arma/escudo I / II
- ☐ Captura de tela (`PrintScreen` -> `ScreenShot_*.Bmp`) e imagem de save
  (`Pause`)
- ☐ Ícone de missão na barra (`StatusIcon.njp` 0) e indicadores de estado/troca
  de classe (`StatusIcon.njp`, `JobIcon.njp`)
- ☐ Tooltips da janela `STATUS` e botão "Change Career"
- ☐ Janela de troca de cor de equipamento (`CHANGECOLOR` / `0x0040f9e0`)
- ☐ Fonte original (`Font00/01.njp`, `RKC_FONTMAKER.dll`) no lugar da nossa
- ☐ Balões de fala com a arte original (`Hukidasi.njp` / `.Sdw`)
- ☐ Chuva por baixo da escuridão (hoje fica por cima)
- ☐ Ler/gravar `SFlare.Cfg` e opção "Save Image at Game End" / círculo de
  alcance do clique
- ☐ Conferir numa janela de verdade: cliques do menu, loja, warp gate,
  missões, ajuda, mouse e tooltip

## Fase 2 — Scripts e campanha

75 de 76 comandos implementados (`scr.c` + `sfplay.c`):

- ✔ `SETCOMPASSES`, `SETUNLOCKSW`, `RESSURECT`, `DRAWQUESTNAME`, `SETITEMDIRECT`
- ✔ `GETPLAYERLIFE`, `GETPLAYERMENTAL`, `HEALMENTAL`, `GETEXPERIENCE`,
  `GETNEARPLAYERPOS`, `CALCANGLE`
- ✔ `C_STOP`, `C_MOVABLE`, `C_ACTIONREQ`
- ✔ `ENABLECLASSCHANGE`, `GETCLASS`, `MEMORIZEMAGIC`, `CHECKMEMORIZEDMAGIC`
- ✔ `GETCHARTRANS`, `DELETEWARPGATE`, `TALKPARTNERSTATUS`, `ROUTINNET`
- ◐ `CHANGECOLOR` (stub no-op aguardando a janela de tintura na Fase 1)
- ☐ Listar todos os 36 cenários (`SCENARIO_LIST` hoje tem 11) e decifrar os
  flags iniciais (`SHOW/MEAN/EXST`) de NPCs e inimigos no `.Mct`
- ☐ Jogar a campanha do início ao fim e anotar onde ela trava

## Fase 3 — Combate, personagem e áudio (auditoria do executável)

Lacunas levantadas na comparação direta com `ShadowFlare.exe`:

- ☐ Combate: Triple Attack do Warrior (`0x004364e0`/`0x00436c20`), ataque
  especial do Hunter no Modo de Força (`0x00438a90`), penalidade de bowgun
  para não-Hunter (`40%..90%`) e múltiplos projéteis (`+0x4f4`)
- ☐ Jogador ao sofrer dano: stagger/knockback (`0x00443cb0`), veneno/sangramento
  (`+0x15f0 = 1`) e paralisia/congelamento (`+0x15f0 = 2`), bloqueio de
  `Energy Shield`/`Moon` no Modo de Força, reflexão do `Counter Burst`
  (`SF_OPT_REFLECT`) e Exp de magia do `Magic Shield` (`>19` dano absorvido)
- ☐ Magias: ativar `Transport` (portal, `0x0043a260`), descontar
  `SF_OPT_MP_COST` (opt 19, `0x0044f610`), multi-acerto de `Dread Deathscythe`/
  `Sonic Blade`/`Elemental Strike`, freeze/stun em projéteis, velocidade de
  animação de conjuração (`Table 4`)
- ☐ Companheiro: IA fiel ao `RKC_RPG_AICONTROL` / `0x0045f670`, invulnerável a
  alvos inimigos e regenerando `hp_max/1000` por tick no modo INACTIVE
  (`passive`), KO temporizado com auto-revive (`900` ticks, ou `600` com item
  `98000002`)
- ☐ Itens e economia: depósito/saque de ouro no armazém, `% HP/MP regen` de
  equipamentos (`0x0044f2f0`), itens especiais `98000000` (auto-revive) e
  `98000003/4` (+5% regen HP/MP), varredura do armazém em `IDENTIFY` /
  `CHECKUNOPINIONITEM`
- ☐ Morte e ressurreição (`0x00435b60`): perder metade do ouro, limpar item no
  mouse, espera antes do respawn, voz de morte por sexo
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

- ☐ Dividir `sfplay.c` (mais de 9 mil linhas) em módulos: jogo, interface,
  renderização, áudio, entrada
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
