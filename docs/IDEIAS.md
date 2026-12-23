# Ideias para depois da estabilização

Guardadas em 20/12/2026, com o OK de Kelvin ("guarda elas pra depois da estabilização").
Só começar depois que a estabilização terminar (0.16.56 publicada e 3 dias sem relatório grave).

## Primeiro (problemas que usuários tiveram nesta semana)
1. **Aviso de "sem espaço" antes de baixar.** O linkcheck sabe o tamanho e /api/fs/roots o espaço livre: avisar
   antes de começar e sugerir outro disco. Pequeno.
2. **Teste de velocidade da internet do PS4.** Um botão que mede a internet do PS4; se ficar perto de 11-12 MB/s,
   dizer "parece limitada a 100 mega: confira o cabo e a porta do roteador" (relatório 11: PS4 Fat 12.02,
   internet de 800 mega, preso em ~11,6 MB/s). Médio.
3. **Lembrar quantas conexões cada site aceita.** O relatório 11 mostrou um site recusando parte das 32 (HTTP 503).
   Guardar o número que funcionou por site e começar o próximo download com ele. Pequeno.

## Depois
4. **Aba "Salvos":** links para baixar depois, com descrição (veio do PS5DM).
5. **Ordem da fila:** arrastar para escolher qual baixa primeiro.
6. **Extensão nas lojas** (Edge grátis; Chrome US$ 5), com as contas de Kelvin.
7. **Integração com o Link Grabber:** depende de sgs2ofameer (Issue #8).

## Mais adiante
8. **Tela da TV mais leve** com o HD ocupado (ler o estado chegou a 1,0-1,6 s).
9. **HTTPS mais rápido** (GHASH), com mais ganho nos PS4 Fat e Slim.
10. **Arquivos entre o PS4 e o PC, pela aba Arquivos** (troca a ideia do SMB; Kelvin, 22/12):
    - **"Baixar para este aparelho":** trazer um arquivo do PS4 para o PC ou o celular (PKG, vídeo, backup). É a única
      lacuna real hoje (a aba já lista, cria pasta, renomeia, apaga, copia/move, extrai, instala e envia arquivos).
      O servidor da página já entrega arquivos: pouco código. Cuidar de arquivos > 4 GB e de só servir pastas permitidas.
    - **Enviar uma pasta inteira:** o navegador já deixa escolher uma pasta (`webkitdirectory`); o app recria as
      subpastas no PS4.
    - *Talvez, um dia:* **SMB2 com senha** (o PS4 aparecer no Explorador do Windows). Viável e leve parado, mas grande:
      o Windows 11 exige SMB2, senha (NTLMv2) e assinatura; testar no 10 e no 11 24H2. WebDAV seria mais simples, mas o
      cliente do Windows limita arquivos a 50 MB (até 4 GB pelo registro) e não manda senha em http sem mudar o registro.

## Guardadas antes (18/12, comparando com o ab-download-manager), em ordem
11. **Baixar mais devagar enquanto um jogo está aberto** (resolve o lag no jogo da Issue #2).
12. **DNS próprio / DNS-over-HTTPS** (evita "nome não encontrado" com DNS ruim em casa).
13. **Proteger os downloads quando o HD externo desconecta.**
14. **Conferir o checksum antes de instalar.**

Menores: hora de início e fim na lista, tamanho total dos selecionados, exportar/importar a lista, aviso contra
golpes no README, canal da comunidade e selos no README.

Também em andamento: traduções da comunidade (Issue #10, turco já aceito no PR #9).

## Pedido de testador (21/12): extrair RAR 4 (issue #13)
- sgs2ofameer tem jogos em `.rar` + `.r00`…`.r54` (formato antigo). O app só abre RAR 5 (já aceita esse jeito de
  nomear as partes). RAR 4 = descompactador novo (LZ do RAR 2.9/3.x, PPMd, filtros VM) e cuidado com licenças
  (a licença do unrar não é compatível com a GPL; ver o código BSD do libarchive como referência).
- Prometido a ele: "depois da estabilização vamos tentar fazer funcionar". Issue #13 fica aberta até lá.

## ⭐ Prioridade pós-estabilização: fila inteligente de instalação (pedido de seguidor no X, 22/12)
- Ordem: **jogo base (CATEGORY gd) → update (gp) → DLC (ac)**, agrupados pelo TITLE_ID (o app já lê os dois do
  param.sfo em src/pkg.c).
- Update/DLC esperam o jogo base do mesmo TITLE_ID quando ele ainda está baixando, extraindo ou na fila de
  instalação (hoje, com "extrair e instalar", a DLC pequena termina antes e o PS4 recusa com 0xd1c0000e).
- Se o jogo base já está instalado no PS4, update/DLC instalam na hora.
- Hoje: fila FIFO de 64 em src/pkg_probe.c (g_iq); "instalar vários" ordena só por tamanho (web/index.html,
  installMany).
- Testar no console com jogo + update + DLC reais. Esforço médio.

## Pós-estabilização: avisar cópias reais de PKG (Kelvin, 22/12)
- Na aba PKGs, marcar quando o mesmo jogo está em dois lugares de verdade (ex.: /data/pkg e /mnt/usb0):
  "⚠ este jogo também está em /mnt/usb0". Comparar TITLE_ID + versão + CATEGORY + tamanho (src/pkg.c já lê).
- Só cópias reais (dev/inode diferentes): o mesmo arquivo por atalho já aparece uma vez só (scan por
  st_dev/st_ino desde 0.16.56, relatório 13 / WinePS4).
- Talvez um botão "apagar esta cópia", com a confirmação de sempre. Ajuda a liberar espaço.
