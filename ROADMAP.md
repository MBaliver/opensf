# Roadmap do OpenSF

Meta: paridade com o motor original do ShadowFlare. Depois dela, os extras.

Legenda: ✔ feito · ◐ parcial · ☐ falta. "Conferido" quer dizer comparado com o
executável original; o que foi só visto em tela gerada está marcado como tal.

## Onde estamos

| Área | Estado |
|---|---|
| Formatos de arquivo (mapas, sprites, animações, sons, itens, tabelas, scripts, saves, configurações, máscaras do mapa) | ✔ todos abrem |
| Mundo: chão, objetos, sombras, ordenação, escuridão e luzes | ✔ |
| Movimento, colisão, caminho, câmera | ✔ |
| Combate corpo a corpo, projéteis, magias, minas, armadilhas | ✔ |
| IA dos inimigos (`Control.aid`) | ✔ |
| Companheiro: segue, luta, sobe de nível, leva dano | ◐ a IA é nossa, não a do original; sem as ordens do jogador |
| Itens: mochila, cinto, equipamento, desgaste, loja, armazém, drops | ✔ |
| Interface: barra, itens, STATUS, loja, warp gate, mapa, missões, ajuda, opções | ◐ ver fase 1 |
| Scripts: 55 de 76 comandos | ◐ ver fase 2 |
| Salvar e carregar no formato original | ◐ campos dos itens por decifrar |
| Tela de título, criação de personagem, troca de classe | ☐ |
| Multijogador | ☐ |

## Fase 1 — Interface e teclas do jogo

Tudo o que a ajuda do original lista.

- ✔ Opções do ESC: objetos e sombras semitransparentes, escuridão, alcance e
  prioridade do clique, volumes
- ✔ Lista de missões (Q), ajuda (H), créditos (ScrollLock), mapa (N)
- ✔ Janela de magias (M) com os atalhos F1–F8, itens especiais (X), modo de
  força (P), teclas 1–8 do cinto
- ✔ Sprites somados à tela (brilhos, fogo, vapor, magias) em vez de opacos
- ☐ Ordens ao companheiro com TAB: atacar o alvo, correr, buscar itens
- ☐ "Check Targets": examinar inimigo ou objeto
- ☐ Captura de tela (PrintScreen) e imagem da tela de carregamento (Pause)
- ☐ Ícone de missão na barra e aviso de "nova missão"
- ☐ Ícones de classe e de estado (`JobIcon.njp`, `StatusIcon.njp`)
- ☐ Fonte original (`Font00/01.njp`, `RKC_FONTMAKER.dll`) no lugar da nossa
- ☐ Balões de fala com a arte original (`Hukidasi.njp`)
- ☐ Chuva por baixo da escuridão (hoje fica por cima)
- ☐ Conferir numa janela de verdade: cliques do menu, loja, warp gate,
  missões, ajuda (até aqui só telas geradas)

## Fase 2 — Scripts completos

Os comandos sem implementação, por uso nos scripts do jogo (`SETUNLOCKSW` e
`SETITEMDIRECT` já entraram; um agente está fazendo os demais):

- ☐ Muito usados: `SETCOMPASSES` (72), `SETUNLOCKSW` (27), `RESSURECT` (24),
  `DRAWQUESTNAME` (11)
- ☐ Personagem: `GETPLAYERLIFE`, `GETPLAYERMENTAL`, `HEALMENTAL`,
  `GETEXPERIENCE`, `GETNEARPLAYERPOS`, `CALCANGLE`
- ☐ Controle de personagens: `C_STOP`, `C_MOVABLE`, `C_ACTIONREQ`
- ☐ Classe e magia: `ENABLECLASSCHANGE`, `GETCLASS`, `MEMORIZEMAGIC`,
  `CHECKMEMORIZEDMAGIC`
- ☐ Outros: `CHANGECOLOR`, `GETCHARTRANS`, `DELETEWARPGATE`, `SETITEMDIRECT`,
  `TALKPARTNERSTATUS`, `ROUTINNET`
- ☐ Jogar a campanha do início ao fim e anotar onde ela trava

## Fase 3 — Personagem

- ☐ Regras de classe: quais existem, requisitos e o que muda na troca
- ☐ Aprendizado de magias por classe e nível
- ☐ Morte e ressurreição como no original (penalidade, local)
- ☐ IA do companheiro como no original (`RKC_RPG_AICONTROL`): hoje ele segue
  e ataca por regras nossas
- ☐ Ataque especial do caçador no modo de força
- ☐ Tabela 200 do companheiro e as magias sem tabela de aparência (Transport)
- ☐ Comparar os números da janela STATUS com o original, valor por valor
- ☐ Decifrar os campos restantes dos itens no save e o fim dos registros do
  `Item.Ibn`

## Fase 4 — Começo e fim do jogo

- ☐ Tela de título (`Title.njp`, fumaça)
- ☐ Criar personagem: nome, sexo, aparência
- ☐ Lista de saves com a imagem de cada um; apagar save
- ☐ "Salvar e voltar ao título", confirmações de saída
- ☐ Epílogo e créditos finais ligados ao fim da campanha

## Fase 5 — Multijogador

- ☐ Decifrar o conteúdo das mensagens (o transporte TCP já está documentado)
- ☐ Anfitrião e até três clientes, compatível com o jogo original
- ☐ Chat (ENTER) e flags de rede dos scripts (`ROUTINNET`, operandos `NET`)
- ☐ Troca de itens entre jogadores

## Fase 6 — Arrumação do código

Necessária para o 3DS e para qualquer pessoa conseguir contribuir.

- ☐ Dividir `sfplay.c` (mais de 7 mil linhas) em módulos: jogo, interface,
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
