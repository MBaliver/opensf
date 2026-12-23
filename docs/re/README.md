# Engenharia reversa: o catálogo de funções

Meta: ler todas as funções de jogo do ShadowFlare e implementar no OpenSF a
partir do que foi lido, e não a partir de sintomas. O OpenSF deve ser para o
ShadowFlare o que o OpenMW é para o Morrowind: com todas as opções do OpenSF
desligadas, o jogo é o original.

## Arquivos

- `catalog.csv`: uma linha por função do `ShadowFlare.exe` e das DLLs da
  engine. As colunas estão descritas no começo de `tools/re_catalog.py`.
- `tools/re_catalog.py DECOMP_DIR [--stats]`: recria as colunas medidas
  (tamanho, chamadores, chamadas, profundidade) a partir da saída do Ghidra e
  mantém as colunas escritas à mão.
- `~/Projects/shadowflare-wide/ghidra_scripts/ApplyCatalog.java`: aplica os
  nomes e os resumos do catálogo ao projeto do Ghidra. Depois, o
  `ExportDecomp.java` gera de novo o decomp, já com os nomes legíveis.

## Estado (2026-12-22)

3626 linhas: 1518 funções do jogo, todas `implemented` ou `verified`, e 2108 de `library`. A lista do Ghidra não trazia
funções alcançadas só por tabelas virtuais; o executável inteiro foi varrido e 30 delas entraram no catálogo.

## Como ler uma função

1. Escolha a próxima função `unread` pela ordem: subsistema da rodada, depois
   menor `depth` (mais perto do tick do jogo, `0x41e4f0`), depois mais
   `callers`.
2. Leia o decomp e as funções que ela chama. Nunca copie a saída do
   decompilador para o OpenSF: escreva o que entendeu.
3. Preencha `subsystem`, `name` (em inglês, `snake_case`, por exemplo
   `player_hit_roll`) e `summary` (uma linha), e mude `status` para `read`.
4. Quando o comportamento estiver escrito em `docs/formats.md` (fórmulas,
   tabelas, campos, constantes, marcando o que é confirmado e o que é
   palpite), mude para `documented`.
5. Quando o OpenSF fizer o mesmo, preencha `opensf` e mude para
   `implemented`. Quando houver um teste sem janela que confira o
   comportamento, mude para `verified`.

## Estados

`library` (biblioteca C, MFC, stubs: fora da conta) · `unread` · `read` ·
`documented` · `implemented` · `verified`.

A semeadura inicial marcou como `documented` toda função cujo endereço já
aparecia em `docs/formats.md`. Uma passada de auditoria deve conferir essas
linhas e preencher `name`, `summary` e `opensf`.
