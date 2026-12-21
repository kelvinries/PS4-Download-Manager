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
10. **Pasta compartilhada na rede (SMB)** para abrir os arquivos do PS4 no Windows.

## Guardadas antes (18/12, comparando com o ab-download-manager), em ordem
11. **Baixar mais devagar enquanto um jogo está aberto** (resolve o lag no jogo da Issue #2).
12. **DNS próprio / DNS-over-HTTPS** (evita "nome não encontrado" com DNS ruim em casa).
13. **Proteger os downloads quando o HD externo desconecta.**
14. **Conferir o checksum antes de instalar.**

Menores: hora de início e fim na lista, tamanho total dos selecionados, exportar/importar a lista, aviso contra
golpes no README, canal da comunidade e selos no README.

Também em andamento: traduções da comunidade (Issue #10, turco já aceito no PR #9).
