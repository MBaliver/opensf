# Roadmap do OpenSF

Meta: paridade com o motor original do ShadowFlare. Depois dela, os extras.

Legenda: ◐ parcial · ☐ falta. "Conferido" quer dizer comparado com o executável
original; "visto" quer dizer que só foi visto em tela gerada (`--crop`), não
jogado numa janela de verdade. O que já está feito fica resumido em uma linha
por área; os detalhes estão no `git log` e em `docs/formats.md`.

## Onde estamos (2026-12-10)

| Área | Estado |
|---|---|
| Formatos de arquivo (mapas, sprites, animações, sons, itens, tabelas, scripts, saves, configurações, máscaras) | ✔ todos abrem |
| Mundo: chão, objetos, sombras, ordenação, escuridão, luzes, camadas e tintas de personagens | ✔ |
| Movimento, colisão, caminho, câmera | ✔ |
| IA dos inimigos (`Control.aid`) | ✔ |
| Itens: mochila, cinto, equipamento, desgaste, loja, armazém, mouse e tooltip | ✔ |
| Scripts: 76 de 76 comandos; 36 cenários carregam; grafo de warps conferido | ✔ (falta jogar a campanha) |
| Combate | ◐ faltam resistências e alguns detalhes (fase 3) |
| Companheiro | ◐ a IA é nossa, não a do original |
| Interface | ◐ falta a tela de teclas e conferir tudo numa janela |
| Salvar e carregar (`.Ssv`) | ◐ faltam alguns campos |
| Áudio | ◐ falta posição no espaço e polifonia |
| Título, criar personagem, lista de saves, epílogo | ☐ |
| Multijogador | ☐ |

## Próximos passos, em ordem

1. Tela de teclas no menu ESC (fase 1)
2. O resto da fase 3 (a começar pela velocidade de `Fire Ball`: é a tabela
   35, não 200/250, e talvez o mesmo em `Ice Bolt` e `Mud Javelin`; ver
   "Spell objects and their hits" em `docs/formats.md`)
3. Fase 4
4. Conferir numa janela de verdade tudo o que está só "visto"
5. Fases 5 e 6, depois os extras

## Fase 1 — Interface e teclas

Feito: menu ESC com as opções do original, missões, ajuda, créditos, mapa,
magias, itens especiais, modo de força, cinto, bússola, mouse e tooltip,
ordens ao companheiro, Check Targets, RUN/WALK, MINE, conjuntos de arma,
captura de tela e imagem do save, ícones de estado, Change Career, troca de
cor, fonte e balões originais, `SFlare.Cfg`.

- ☐ **Teclas configuráveis no menu ESC** (não existe no original; entra agora
  porque o zoom e outros extras vão usá-la):
  - uma linha por ação, com até duas teclas; o padrão é o teclado do original
    (cinto 1–8, magias F1–F8, janelas, `P`, `TAB`, `CapsLock`, `Pause`,
    `PrintScreen`, etc.)
  - entradas do mouse além do teclado: roda para cima e para baixo, roda
    lateral (esquerda/direita), botões 4 e 5, e a roda com `Ctrl`, `Shift`
    ou `Alt`; cada combinação pode ir para uma ação diferente
  - ações novas para a roda: magia anterior/seguinte na barra (a que o clique
    direito lança) e zoom da câmera (aparece na lista desde já, sem efeito até
    o extra do zoom existir)
  - aviso quando duas ações usam a mesma entrada; botão para voltar ao padrão
  - gravado no arquivo do OpenSF (`opensf.cfg`), nunca no `SFlare.Cfg`
- ◐ Ordens ao companheiro: falta atacar objetos com `+0xe8` (não temos
  objetos destrutíveis)
- ◐ Check Targets: falta pintar de vermelho os objetos com `+0xec`
- ☐ Conferir numa janela de verdade: cliques do menu, loja, warp gate,
  missões, ajuda, mouse e tooltip

## Fase 2 — Campanha

- ☐ Jogar a campanha de ponta a ponta numa janela de verdade (os 36 cenários
  carregam e o grafo de warps foi conferido; os 4 warps para cenários
  cortados, `00000002` e `99000007`, são ignorados)

## Fase 3 — Combate, personagem e áudio

Feito: Triple Attack do Warrior, tiro especial do Hunter, penalidade e
múltiplos virotes da bowgun, stagger e empurrão do jogador, queda e morte,
ritmo de golpe e conjuração, Transport completo, gelo e pedra das magias,
efeito de impacto no corpo, regeneração e itens especiais, Identify no armazém.

- ◐ Magias: `Dread Deathscythe` (leque de N lâminas, tabela 204),
  `Sonic Blade` (atinge todos na caixa; perfura a partir do nível 15, tabela
  21) e `Elemental Strike` (N orbes teleguiados, tabela 207, e as quatro
  explosões onde cada um acaba) seguem o original, para o jogador e os
  inimigos; regras do tick `0x45e1e0` documentadas. Faltam: as foices do
  jogador durante a preparação (o OpenSF lança no golpe), o tremor de tela,
  o ritmo de quadros `+0x70`, e levar a velocidade da tabela 35 a `Fire
  Ball` (hoje 200/250, que é a altura do desenho; conferir `Ice Bolt` e
  `Mud Javelin`)
- ☐ Stagger: resistências do personagem (`0x450d90`: chance, tempo e
  imunidade ao empurrão) e o bônus por elemento da tabela 26
- ☐ Inimigos: empurrão do stagger tick a tick como o original (`(tempo − t) ×
  120 / tempo`); hoje é um empurrão único de 45 unidades
- ☐ Bloquear `Energy Shield` e `Moon` no Modo de Força
- ☐ Companheiro: IA fiel ao `RKC_RPG_AICONTROL` / `0x45f670`
- ☐ Áudio (`RKC_DSOUND.dll`): atenuação por distância, pan estéreo, polifonia
  por clipe, `BGM07..10` se presentes
- ☐ `.Ssv`: `unk_b`, `tail[5]`, slots 9..10 (armas I/II); fim dos registros
  do `Item.Ibn` (órbita/perfuração das armas)
- ☐ Guardar o portal do Transport no save? (não estudado)
- ☐ Conferir numa janela de verdade: Triple Attack, tiro do Hunter, stagger,
  queda e espera, ritmo de golpe e conjuração, Transport, gelo e pedra

## Fase 4 — Começo e fim do jogo

- ☐ Tela de título (`Title.njp`, fumaça `Smoke%02d`, `System/Title/Music/BGM00.Voc`)
- ☐ Criar personagem: nome, sexo, aparência (`Select.njp`)
- ☐ Lista de saves (6 slots) com a imagem `.Bmp` de cada um; apagar save
- ☐ "Salvar e voltar ao título", confirmações de saída e foto final do jogo
- ☐ Epílogo e créditos finais ligados ao fim da campanha

## Fase 5 — Multijogador

- ☐ Decifrar o conteúdo das mensagens (`0x0d`, `0x11`, etc.; o transporte TCP
  já está documentado)
- ☐ Anfitrião e até três clientes, compatível com o jogo original
- ☐ Chat (`ENTER`) e flags/blocos de rede dos scripts (`ROUTINNET`, `*NET`)
- ☐ Troca de itens entre jogadores; portal e nome de outros jogadores (o
  original já tem as cores para isso)

## Fase 6 — Arrumação do código

- ☐ Lógica do jogo sem SDL, em `src/game/`, reaproveitada pelo 3DS
- ☐ Testes automáticos para os leitores de formato e para as contas de combate
- ☐ 3DS: do visualizador de mapas ao jogo (tela de baixo: barra e janelas)

## Extras (depois da paridade; todos desligáveis)

Pedidos em 2026-12-10, nesta ordem:

1. Zoom da câmera, ligado pela tela de teclas (roda do mouse por padrão)
2. Poções empilháveis, com a quantidade no canto do ícone
3. Coleta automática por categoria (ouro, poções...)
4. Tecla para mostrar o nome de todos os itens no chão
5. Magias nas casas do cinto
6. Inventário do companheiro
7. Modo em que não se perdem magias ao trocar de classe

Ideias sem data: comparar itens, minimapa, barra de vida dos inimigos,
controle (gamepad, que pode usar a mesma tela de teclas), tradução dos
diálogos, salvamento automático, mods, multijogador pela internet.

Regra para os extras: o `.Ssv` continua abrindo no ShadowFlare original. O que
o formato não comporta fica num arquivo ao lado do save.
