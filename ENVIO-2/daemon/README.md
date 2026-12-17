# Baixar com o jogo aberto (daemon em segundo plano)

Objetivo combinado: um segundo programa, separado do app normal, que fica sempre ativo desde o
boot do GoldHEN e continua a fila de download mesmo com um jogo aberto. Ele **não** tem tela, não
desenha QR code nem nada no console, e **não** serve a página (:8130) -- só continua baixando o que
o app já tinha enfileirado. Pra adicionar um link novo, abre o app normal, do jeito que já é hoje.

Isso é um projeto bem maior que qualquer coisa feita até aqui no app principal, porque não é mais
"um app .pkg que abre pela tela inicial" -- é um processo que o GoldHEN carrega direto, sem ícone,
sem instalador. Por isso vai em etapas, cada uma só avança depois que a anterior for confirmada no
seu console de verdade:

1. ✅ **Hello world** -- confirmado no seu console em 08/12: o payload carregou pela porta 9090
   (PayLoader Server, já embutido na sua GoldHEN -- não precisou do `elfldr`) e continuou escrevendo
   `still here: ...` a cada 5 segundos, sem nenhuma falha, durante um jogo inteiro aberto.
2. ✅ **Formato de fila/estado compartilhado** -- definido e implementado no app (0.15.15), testado
   por `make test` (ver "Protocolo app ↔ daemon" abaixo).
3. ✅ **Download de verdade dentro do daemon** -- confirmado no seu console em 08/12 (0.15.20): o
   `ps4dm-daemon.elf` carrega via `elfldr` (porta 9021), roda com `euid=0`, lê
   `settings.json`/`history.json`/`queue.json` reais (30 registros de histórico, 37 downloads na
   fila), escreve `daemon.txt` e `daemon.heartbeat` em `/data/ps4dm` (depois de um `chmod 0777`
   feito pelo próprio daemon ao iniciar -- a pasta já existia, criada pelo app com outro dono, e sem
   esse `chmod` o `fopen()` falhava calado) e **continua rodando depois que a conexão que o enviou
   fecha**: o `daemon.heartbeat` segue avançando sozinho (confirmado: 27s depois, o timestamp tinha
   subido exatamente ~27). Isso era o ponto mais arriscado do projeto inteiro, e funcionou.
   O que faltava confirmar -- o app detectar o daemon e entrar em modo passivo -- revelou um bug
   real: testado em dezenas de aberturas reais do app no console (08/12), com o daemon já rodando há
   horas e tocando `daemon.heartbeat` a cada 250ms direitinho, o app **nunca** entrou em modo
   passivo (nenhuma linha "the daemon is active" no log, nenhuma vez). Causa: `daemon_alive()`
   comparava o `mtime` do arquivo com o relógio (`time(NULL)`) do **próprio app** -- e esse app
   (OpenOrbis, título assinado/sandboxed) e o daemon (carregado via `elfldr`, sem sandbox) parecem
   discordar sobre "que horas são" bem mais do que a janela de 10s tolerada, mesmo os dois rodando no
   mesmo console. Tentativa 1 (0.15.21), testada no console: comparar o `mtime` do arquivo em duas
   leituras 2s depois -- não resolveu, porque o `mtime` nesse console parece vir quantizado (provável
   exFAT, buckets de ~2s), então duas leituras 2s depois podiam cair no mesmo bucket por azar e dar
   falso negativo (confirmado: o app esperou os 2s certinho e mesmo assim concluiu "não tá vivo").
   Tentativa 2 (0.15.22): comparar o **conteúdo** do arquivo (o timestamp que o próprio
   `heartbeat_touch()` escreve, reescrito a cada 250ms) em vez do `mtime` do sistema de arquivos, com
   3s de espera em vez de 2s. Coberto por um teste novo em `tests/test_dl_passive.c` que simula esse
   descompasso de relógio. **Ainda não confirmado no console** -- precisa buildar o app de novo
   (`tools/build-ps4.sh`, não o daemon) com essa correção e repetir o teste de abrir o app com o
   daemon já rodando.
   (a) confirmado no console em 08/12 com a 0.15.22: o app detectou o daemon e entrou em modo
   passivo de verdade pela primeira vez (log mostrando a thread `downloads(passive)`).
   (b) testado em seguida e achou um bug novo: o mesmo link apareceu baixado **10 vezes** na fila --
   mesma causa raiz do item 3 acima (permissão), só que na pasta `inbox/` em vez da pasta principal:
   o daemon conseguia ler os comandos relayados pelo app ali, mas não apagar (`unlink`) depois de
   aplicar (apagar um arquivo depende de permissão de escrita na *pasta*, não no arquivo), então
   reaplicava o mesmo comando a cada 250ms, pra sempre. Corrigido na 0.15.23: o daemon agora também dá
   `chmod 0777` na pasta `inbox/` ao iniciar (além da pasta principal, já feito desde a 0.15.20), e
   `inbox_apply_one()` agora loga se um `unlink` falhar, em vez de ficar calado. **Só precisa
   reenviar o daemon de novo (via elfldr/9021) -- o app (.pkg) não muda nesta versão.**
   (c) testado no console em 08/12 com a 0.15.23: a duplicação sumiu, mas os links adicionados pelo
   app em modo passivo simplesmente **não apareciam em lugar nenhum** -- nem baixados, nem com erro.
   Causa raiz (achada no mesmo dia): a fila estava **cheia** (`MAX_DL` = 64, e o `daemon.txt`/`ps4dm.txt`
   vinham mostrando "64 download(s) in the queue" o tempo todo, sem ninguém reparar que esse número
   bateu certinho com o limite) por causa de todo o lixo acumulado nos testes anteriores (duplicatas
   do bug da 0.15.22, retries, etc.). `dl_add()` já falhava direitinho internamente ("the list is
   full"), mas `inbox_apply_one()` nunca checava esse retorno nem logava o erro -- só apagava o
   comando do inbox do mesmo jeito que um aplicado com sucesso, então parecia que nada tinha
   acontecido. Corrigido na 0.15.24: agora loga `dl: the daemon could not apply a relayed add (...): ...`
   sempre que isso acontecer. **Também precisa esvaziar a fila atual (apagando os itens antigos pela
   página, ou substituindo o `queue.json` por `{"next_id": 1, "downloads": []}` via FTP) antes de
   testar de novo** -- com a fila cheia o teste falha mesmo com o código corrigido.
   (d) **confirmado no console em 08/12**: com a fila esvaziada e a 0.15.24, um link adicionado pelo
   app em modo passivo foi relayado, aplicado **uma única vez** pelo daemon (`dl 1: added ...`), e foi
   o **daemon** quem efetivamente baixou (`download | dl 1: starting ...`), não o app. Os três pontos
   que faltavam desde o início da etapa 3 -- detecção de modo passivo, relay sem duplicar, e download
   de verdade pelo daemon -- estão todos confirmados em hardware real.
   (e) **confirmado no console em 08/12**: um download de 1 GB, adicionado pelo app em modo passivo,
   terminou de baixar (622 s, 1.65 MB/s médio) com o **app fechado** e um **jogo aberto** no console o
   tempo todo. Essa era a prova final de todo o objetivo da etapa 3 -- a fila continua sendo
   processada em segundo plano pelo daemon, independente do app e de qualquer jogo rodando.

   **Etapa 3 está completa e confirmada em hardware real, ponta a ponta.**

5. **Atualizar o daemon sem reiniciar o console (08/12).** Mandar um payload novo via elfldr/9021 NÃO
   substitui o anterior -- ele só soma mais um processo rodando (confirmado: o daemon antigo continuou
   vivo e o novo, ao ver o heartbeat dele, foi pro modo passivo também, deixando os dois sem baixar
   nada de verdade -- ou pior, deixando o antigo, sem o código novo, como único ativo). Até a 0.15.25 a
   única solução era reiniciar o console inteiro a cada atualização do daemon.
   Corrigido na 0.15.26 com um mecanismo de "takeover": ao iniciar e achar outro daemon já vivo, o
   daemon novo grava um pedido (`state_dir/daemon.takeover`) e espera até ~6s vendo se o heartbeat para
   de avançar. O daemon antigo (se já tiver esse código) checa esse arquivo a cada 250ms no próprio
   loop principal e, ao achá-lo, se desliga sozinho (desligamento limpo, igual um SIGTERM normal) --
   o novo então assume como ativo, sem precisar reiniciar nada. Se o antigo for de uma versão anterior
   a essa (não entende o pedido), o novo simplesmente cai pro modo passivo depois do timeout, exatamente
   como já acontecia antes -- comportamento idêntico ao de hoje, só que mais lento (~6s) nesse caso
   específico. **Confirmado no console em 08/12**: com um daemon 0.15.26 já ativo e rodando, carregar
   outro 0.15.26 por cima (sem reiniciar o console) produziu no log, em sequência,
   `daemon: a newer daemon asked to take over, stepping down` no antigo e, ~0.9s depois,
   `daemon: started, queue running` no novo (sem a linha "the daemon is active" antes, confirmando que
   ele assumiu como ativo). Também confirmado o caso de compatibilidade: carregar um daemon 0.15.25
   (sem esse código) enquanto um 0.15.26 estava ativo fez o 0.15.25 cair pro modo passivo normalmente,
   sem travar nada.

   Com isso resolvido, falta só a etapa 4 (autoboot do daemon, pra nem precisar carregar manualmente via
   elfldr a cada boot do GoldHEN) como próximo passo opcional.
   Fora do escopo por enquanto (não trava nada, só não funciona ainda pelo daemon): jobs do TorBox,
   instalar PKG, abrir link de página no navegador -- isso tudo continua precisando do app aberto.

6. **Carregar o daemon sem PC nenhum (08/12).** Pesquisado: o sistema de plugins `.prx` do GoldHEN não
   serve pra isso -- um plugin só existe dentro do processo de um jogo específico (carregado via
   `plugins.ini`), então não existiria daemon nenhum com o console parado na tela inicial sem jogo
   aberto. Transformar o daemon inteiro num fork do próprio GoldHEN seria outra escala de projeto bem
   maior e arriscada, então não foi esse o caminho escolhido.
   Caminho implementado na 0.15.27: o **próprio app** agora carrega o daemon sozinho, direto do
   console, sem precisar de PC. O `.elf` do daemon (compilado separadamente, como sempre) fica
   embutido dentro do próprio `.pkg` do app (do mesmo jeito que a página web já é embutida -- ver
   `tools/embed_web.py`). Ao abrir, se o app não encontra nenhum daemon vivo ainda
   (`daemon.heartbeat` não fresco), ele manda esse `.elf` embutido direto pro **PayLoader do próprio
   GoldHEN (porta 9090)** -- a mesma porta que sempre usamos manualmente do PC com
   `nc -q0 <ip> 9090 < ps4dm-daemon.elf`. Essa porta já fica ouvindo sozinha assim que o GoldHEN é
   ativado (o exploit do navegador, feito direto no navegador do próprio console -- também sem PC).
   Carregar um `.elf` arbitrário por ela é exatamente como o próprio elfldr é carregado hoje, então não
   tem nada de especial do elfldr nisso -- não precisamos nem dele nesse fluxo novo.
   Fluxo completo sem PC: ativar o GoldHEN pelo navegador do PS4 -> abrir o ícone do app -> o app
   detecta que não tem daemon, manda o `.elf` embutido pra porta 9090 sozinho, espera uns 3s, e só
   depois decide se fica ativo ou passivo (então ele já nasce sabendo que tem um daemon rodando).
   Isso só acontece uma vez por boot (se já tiver um daemon vivo, o app nem tenta). Se o GoldHEN ainda
   não tiver sido ativado quando o app abrir, a tentativa falha silenciosamente (só loga) e o app segue
   normal como ativo sozinho -- sem travar nada.
   **Confirmado no console em 08/12** (0.15.28, depois de corrigir um erro de build que faltava
   `#include <sys/time.h>` para `struct timeval` no toolchain do OpenOrbis -- compilava sem erro no
   host mas não no PS4). Com um reboot de verdade (zero daemon vivo, heartbeat confirmado travado/velho
   antes do teste) e o GoldHEN recém-ativado pelo navegador do próprio PS4, abrir o app sozinho
   produziu, no log do **app**:
   `dl: self-load: sent the embedded daemon (469912 byte(s)) to GoldHEN's loader, waiting for it to
   start` seguido de `dl: the daemon is active, showing its queue (not downloading here)`; e no log do
   **daemon**, no mesmo instante (conferindo o relógio de cada lado -- ver nota do clock skew acima):
   `ps4dm-daemon starting...` seguido direto de `daemon: started, queue running` (sem a linha "the
   daemon is active" antes, confirmando que ele nasceu ativo). Zero comando de `nc` rodado nesse teste
   -- só reboot, ativar o GoldHEN pelo navegador do PS4, e abrir o ícone do app.

   **0.15.29**: adicionado um botão "Carregar daemon" na aba de Opções da página (`POST
   /api/daemon/load`, `dl_self_load_daemon_now()` em `src/dl.c`), pro único caso que a tentativa
   automática no `dl_init()` não cobre -- o GoldHEN ser ativado DEPOIS que o app já estava aberto. É um
   no-op seguro se já tiver um daemon vivo (só avisa "nada pra fazer"). Decidido não fazer a mesma coisa
   como botão físico na tela da TV (precisaria de leitura de controle, que esse projeto nunca teve) --
   o usuário sempre ativa o GoldHEN antes de abrir qualquer app, então esse caso de borda praticamente
   não acontece na prática dele; o botão na web já serve de rede de segurança. Ainda não confirmado em
   hardware real (o fluxo automático de boot já foi confirmado acima; só o botão em si, chamado fora do
   startup, não foi testado ainda).

4. Fazer o daemon carregar sozinho a cada boot do GoldHEN (autoboot), sem precisar mandar manual
   toda vez. **Resolvido na 0.15.27, ver item 6 acima** (pelo app, não por um mecanismo do próprio
   GoldHEN).

7. **Histórico limitado a 20 (09/12).** `MAX_HIST` em `src/history.c` caiu de 100 para 20 -- 100 era
   demais pra um histórico que ninguém realmente rola até o fim. Diferente do `MAX_DL` da fila ativa,
   isso nunca foi um bug de verdade: o histórico já se auto-gerenciava sozinho (descartava o mais
   antigo ao encher) e cada item já tem seu próprio botão "Esquecer" -- essa mudança é só preferência
   do usuário por uma lista mais enxuta, não correção de bug. Cuidado tomado no carregamento: um
   `history.json` salvo por um build anterior (até 100 registros) é lido por inteiro e só os 20 mais
   **recentes** são mantidos -- sem isso, quem já tivesse mais de 20 registros salvos veria os mais
   antigos (e menos úteis) na primeira abertura depois de atualizar, em vez dos mais recentes.

8. **Extração falsamente recusada por "falta de espaço" (09/12).** Reportado: extrair um jogo de ~39 GB
   (4 partes `.rar`, ~40 GB juntas) falhou com `not enough space: needs 0.25 GB, 0.00 GB free`, mesmo com
   `Configurações > Armazenamento do sistema` do próprio PS4 mostrando **105,3 GB livres** no momento (sem
   nenhum USB conectado -- confirmado pelo log, `/mnt/usb0` e `/mnt/usb1` como "missing"). Ou seja, não
   era falta de espaço de verdade.
   Causa: `extract.c` checa espaço livre em dois momentos -- uma vez antes de começar (`free_for(g_req.to,
   need)`, com `g_req.to` = a pasta de destino) e depois, a cada 256 MB escritos durante a extração, de
   novo (`free_for(o->dir, 0)`, mas com `o->dir` = a pasta temporária `*.extracting` criada só pra essa
   extração, uma pasta nova, nunca checada antes). A primeira checagem já é conhecida por dar
   `statfs failed (Operation not permitted)` nesse console (ver `fs.c`) -- e nesse caso o código
   corretamente assume "desconhecido, deixa seguir" (não bloqueia). A segunda checagem, na pasta nova,
   aparentemente conseguiu ler alguma coisa do `statfs`/`_fstatfs`, mas devolveu 0 bytes livres --
   incompatível com os 105,3 GB reais, então ou é uma leitura falsa (bug de baixo nível, a conversão
   manual do struct FreeBSD em `fs.c` tem um "achar 4 números que batem" de fallback que pode achar
   números errados por coincidência) ou o sandbox trata a pasta recém-criada de forma diferente da pasta
   principal pra fins de `statfs`.
   Tentativa 1 (0.15.31): fazer a checagem durante a escrita usar `g_req.to` (a mesma pasta de destino já
   usada pela checagem inicial) em vez de `o->dir`/pasta temporária. **Testada no console em 09/12 e não
   resolveu** -- o mesmo erro (`needs 0.25 GB, 0.00 GB free`) apareceu de novo, com a MESMA pasta
   (`/data/pkg`) que segundos antes já tinha dado `statfs failed (Operation not permitted)`. Isso mostra
   que o problema não é *qual* pasta é checada -- é que o `statfs` desse console responde de forma
   inconsistente pra mesma pasta: às vezes falha (EPERM), às vezes "funciona" e devolve 0 bytes livres,
   mesmo a tela de Armazenamento do sistema do próprio PS4 mostrando ~105 GB livres no mesmo instante. Ou
   é uma leitura de verdade mas de uma cota/partição pequena que não é a mesma coisa que a tela de
   Armazenamento mostra, ou é lixo de uma conversão de struct que às vezes acerta e às vezes não -- de
   qualquer forma, não dá pra confiar nesse número pra bloquear a extração.
   Corrigido na 0.15.32: `free_for()` (em `extract.c`) agora trata qualquer leitura **menor que os 256 MB
   da margem de segurança** como "desconhecido" (igual já fazia com leitura negativa/falha), em vez de
   confiar nela pra bloquear. Um disco genuinamente cheio continua sendo pego -- só que mais tarde, pelo
   jeito que já existe: a escrita real falha com `ENOSPC` e o job reporta "cannot write the file: drive
   full" assim que isso acontece de verdade. **Ainda não confirmado em hardware real.**

   **0.15.32 é a versão estável/oficial** (confirmada rodando no console). Tudo a partir da 0.15.33 é
   protótipo -- se algo der errado, volta pra 0.15.32. Snapshot do código-fonte da 0.15.32 guardado em
   `~/PS4-Download-Manager-0.15.32-base.tar.gz` (sem os `.pkg` nem `build/`).

9. **Extração de arquivos pelo daemon (09/12, projeto novo, experimental).** Hoje só o app extrai
   RAR/ZIP/7z/tar, e fechar o app pra abrir um jogo interrompe a extração no meio, sem retomar. Plano, em
   etapas confirmadas uma por vez no console:
   (1) compilar `extract.c` + decodificadores dentro do daemon; (2) o app "entregar" um pedido de
   extração pro daemon (estilo `inbox/`, incluindo a senha do RAR); (3) progresso salvo em arquivo
   compartilhado (tipo `extract.json`) pro app mostrar; (4) notificação na tela pelo daemon.

   **Etapa 1 -- 0.15.33.** `extract.c`, `exhistory.c`, `arcx.c`, `arc_rar.c`, `arc_7z.c`, `arc_tar.c`,
   `zipx.c`, `inflate.c`, `lzma.c`, `vfile.c` e `readahead.c` agora entram no build do daemon
   (`daemon/ps4dm-daemon/Makefile`). Compilou de primeira com o SDK ps4-payload-dev, sem nenhum aviso; o
   `.elf` foi de 470000 para 608304 bytes. Os únicos símbolos externos novos são de libc/pthread comuns
   (`pread`, `strdup`, `strspn`, `strtoull`, `strcpy`, `pthread_cond_*`, `pthread_mutex_init/destroy`).
   Nada no `main.c` do daemon chama a extração ainda -- esta etapa só prova que o daemon maior continua
   carregando e rodando normal. O daemon agora também loga a própria versão ao iniciar
   (`ps4dm-daemon 0.15.33 (build 82) starting...`), pra dar pra ver pela FTP qual está rodando.
   Achado de passagem, relevante pra etapa (4): `notify_ps5()` (em `log.c`) **já é linkado no daemon**
   desde sempre (o `dl.c` chama ao iniciar/falhar um download) e já usa
   `sceKernelSendNotificationRequest` com `PS4DM_ORBIS`. Nunca foi conferido se a notificação aparece
   na tela quando quem chama é o daemon -- vale olhar no próximo teste (o `daemon.txt` mostra uma linha
   `notify: ...` toda vez que ele tenta).
   **Ainda não confirmado no console.**

   **Etapa 2 -- 0.15.34.** O app, quando está em modo passivo (daemon ativo), não extrai mais ele
   mesmo: entrega a extração pro daemon pelo mesmo `inbox/` dos downloads, como
   `{"cmd":"extract","path","to","password","subfolder","delete"}`. O daemon aplica o comando chamando o
   mesmo `extract_start()` que o app sempre usou, então a extração roda dentro do processo do daemon e
   continua com o app fechado e um jogo aberto. Com o app em modo ativo (sem daemon) nada muda.
   - **Senha**: o daemon não tem página pra perguntar. Por isso, antes de entregar, o app abre o
     cabeçalho do arquivo (`extract_check()` em `extract.c`). Se for protegido e não veio senha (ou o
     formato já detecta senha errada na abertura, caso do RAR5 com cabeçalho criptografado), a API
     responde `{"ok":false,"code":"need_password"|"wrong_password"}` e a página abre o mesmo pedido de
     senha de sempre. Só depois o pedido vai pro daemon, com a senha junto. Senha errada que só dá pra
     descobrir no meio da extração (ex.: ZIP com ZipCrypto) falha no daemon e aparece só no
     `daemon.txt` por enquanto (o retorno pro app é a etapa 3).
     Pra reduzir esse caso, com senha informada o `extract_check()` também testa a senha no primeiro
     arquivo protegido (para no primeiro pedaço de dado, sem gravar nada). Conferido com os arquivos de
     teste do projeto (`tests/mkarchives.py`): senha faltando **e** senha errada são pegas antes de
     entregar em RAR5 (com e sem cabeçalho criptografado, em volumes, com salt por arquivo) e em 7z
     (sólido, não sólido, cabeçalho criptografado). Só escapa 7z **sem compressão** + AES (o
     `copy_aes.7z`), que não tem como ser detectado antes do CRC no fim; e o ZipCrypto do ZIP, que tem
     só 1 byte de checagem (1 senha errada em 256 passa).
   - A senha fica gravada em texto puro no arquivo do `inbox/` por no máximo ~250ms (até o daemon
     ler e apagar), e os buffers são zerados depois de usados, nos dois lados.
   - **Uma extração por vez**: se o daemon já estiver extraindo, o pedido novo fica guardado no
     `inbox/` e é tentado de novo a cada 250ms, até a atual terminar (loga uma vez só: `a relayed
     extraction waits for the file job that is running now`).
   - O daemon agora também usa `fs_set_busy_check(dl_busy_path)`, a mesma trava do app que impede
     extrair uma parte ainda sendo baixada.
   - Ao ser desligado (takeover ou SIGTERM), o daemon cancela a extração em andamento (`fs_stop()`). A
     pasta `*.extracting` é apagada pelo próprio job. **Não retoma**: é preciso pedir a extração de
     novo.
   - Página: quando a extração vai pro daemon, aparece a mensagem "Extração entregue ao daemon: ela
     continua mesmo com o app fechado. O progresso ainda não aparece aqui." (sem barra de progresso:
     isso é a etapa 3).
   - **Limitação conhecida até a etapa 3**: o histórico de extrações (aba do app) não recebe as feitas
     pelo daemon, porque o daemon não grava esse arquivo, de propósito (os dois lados sobrescreveriam o
     arquivo um do outro). Pra acompanhar, use o `daemon.txt` pela FTP: `extract: the daemon took over
     the extraction of ...`, depois `extract: ..., N part(s), ... bytes unpacked` e por fim
     `extract: done` ou o erro.
   - Notificação: o job do daemon chama `notify_ps5()` ao terminar ou falhar, igual o app, então este
     teste também confere a etapa (4) de graça (linha `notify: ...` no `daemon.txt`).
   Testes novos: `test_dl_passive.c` (o comando gravado leva caminho, senha escapada e opções) e
   `test_dl_daemon.c` (um comando guardado por "ocupado" é tentado de novo; ponta a ponta com um
   `.zip` real e um `.zip` com senha, entregues pelo `inbox/` e extraídos, incluindo "apagar depois";
   `extract_check()` pedindo senha só quando precisa).
   **Ainda não confirmado no console.**

10. **Download rodando aparecia como "na fila" (09/12, 0.15.35).** Reportado no console: depois que um
   download termina e outro começa, o novo aparece como "na fila" mesmo baixando de verdade (visto a
   70,6%, bytes subindo, barra andando -- só o rótulo errado), e só "se corrigia" depois de usar
   "Limpar concluídos".
   Causa: `save_queue_locked()` sempre gravou todo download **rodando** como `"queued"` no
   `queue.json` (de propósito, pra ele voltar pra fila e retomar depois de reiniciar), e
   `load_queue()` também convertia "running" em "queued" ao ler. Isso nunca importou enquanto só o
   app existia: o estado mostrado vinha da memória. Mas, com o daemon, o app em modo passivo mostra
   **exatamente o que lê do `queue.json`** (a cada 1,5s), então todo download que o daemon estava
   baixando chegava ao app como "na fila". Os bytes vinham certos porque são lidos do `.part.json`,
   que o daemon regrava a cada 2s. Pelo código, o rótulo ficava errado em **todo** download rodando
   pelo daemon, com ou sem um concluído na lista. A ligação com "Limpar concluídos" não aparece no
   código; o mais provável é ter sido coincidência de momento (o download novo terminando, ou o app
   tendo virado ativo por um instante). Se continuar acontecendo depois desta versão, vale olhar de
   novo.
   Corrigido na 0.15.35:
   - O daemon grava o estado real (`"running"`) no `queue.json`.
   - `load_queue()` só converte "running" em "queued" pro lado **dono** da fila (ativo), então a
     retomada depois de reiniciar continua igual. O app passivo mantém "running".
   - O daemon não grava velocidade, e com o rótulo certo a página mostraria "0 B/s". Por isso o app
     passivo agora calcula velocidade e tempo restante pela variação do `done` entre **mudanças** do
     arquivo, e não entre leituras (`passive_speeds_locked()`), senão oscilaria entre 0 e o dobro.
   - Compatível com versões antigas: um daemon antigo (grava "queued") com o app novo mostra o mesmo
     de antes, e um daemon novo com um app antigo também (o app antigo converte "running" em "queued").
   Teste novo em `test_dl_passive.c` reproduzindo o relato (um concluído + um rodando no
   `queue.json`, lido em modo passivo): conferido que ele **falha** com o código antigo e passa com
   o novo. **Ainda não confirmado no console.**

11. **Instalar PKG: nova investigação (09/12).** Pedido pra retomar a instalação automática de PKG,
   hoje desligada (`src/pkg.c` vazio desde a 0.15.14 -- ver README principal e o comentário lá). Pesquisa
   nova mudou o entendimento do problema. Fontes: writeup técnico do etaHEN
   (github.com/etaHEN/etaHEN, "PS5 technical writeups/pkg-writeup.md"), writeup do flatz
   (flatz.github.io, "PKG installation from internal HDD"), README do FPKGi (github.com/ItsJokerZz/FPKGi).

   Achados principais:
   - **O `0x80990050` provavelmente NÃO é sobre o NP Environment.** No writeup do etaHEN esse código é
     retornado pelo wrapper do Bgft quando o **ponteiro de sessão está nulo** -- ou seja, Bgft não
     inicializado/sem o estado certo antes de receber a tarefa. Não é "pacote recusado por não estar
     assinado". A troca manual do NP Environment pra "invalid" realmente destravou no console, mas a
     relação de causa pode ter sido coincidência de teste -- o que o etaHEN descreve aponta pra ordem de
     init do Bgft e autoridade (authid) do processo, não pro registro. Isso enfraquece a aposta no
     RegMgr (onde a gente empacou no `0x800d0208`).
   - **Existe um 2º caminho que não usa Bgft:** `sceAppInstUtilInstallByPackage` /
     `sceAppInstUtilAppInstallPkg`, da `libSceAppInstUtil` (está no SDK do daemon:
     `target/lib/libSceAppInstUtil.so`, com os símbolos `sceAppInstUtilInitialize`,
     `sceAppInstUtilAppInstallPkg`, `sceAppInstUtilAppGetInstallStatus`, etc.). Pré-requisitos (flatz):
     chamar `sceAppInstUtilInitialize()` antes de tudo (pular derruba o processo); o processo assume a
     autoridade do ShellCore durante a chamada (mesma ideia do `kernel_set_ucred_authid` que o
     `src/main.c` do app já usa pra outra coisa, mas com o authid do instalador); a instalação é
     assíncrona, acompanha o status até "playable".
   - **Armadilha nova, importante pro nosso caso:** esse caminho **move** o arquivo e exige o `.pkg`
     **fisicamente contíguo** no disco. Pacote fragmentado falha com `0x80990085` ("não há área contígua
     suficiente"). O daemon baixa em segmentos paralelos -> quase sempre fragmentado. Provavelmente vira
     um problema próprio (pré-alocar o tamanho final antes de escrever, ou desfragmentar/recopiar antes
     de instalar).
   - Outros códigos citados pelo flatz, úteis pra instrumentar: `0x80990039` (sem espaço),
     `0x80990085` (sem área contígua), `0x80A30026` (sem slot), `0x80A3000E` (sem slot primário -> usar
     slot 0 e seguir), `0x80990019` (de `sceBgftNotifyGameWillStart`, quando não há tarefa Bgft pro
     pacote).

   **Mudança de contexto desde a 0.15.14:** a instalação foi removida quando só existia o app
   (OpenOrbis, assinado/sandboxed), que sempre penou com essas APIs privilegiadas. Agora o **daemon**
   roda sem sandbox, carregado pela GoldHEN, com as chamadas de kernel do SDK `ps4-payload-dev`. É um
   lugar bem mais provável de a troca de credencial + a chamada de instalação funcionarem.

   **Plano escolhido (opção 1):** experimento mínimo de DIAGNÓSTICO via `sceAppInstUtilInstallByPackage`
   **no daemon** (não no app), instrumentando o erro de cada passo no `daemon.txt`, SEM mexer no NP
   Environment e, num primeiro momento, sem instalar nada de verdade (ou com um pkg de teste pequeno e
   descartável escolhido pelo usuário). Objetivo: descobrir ONDE e com QUE erro trava. Só voltar pro
   RegMgr (opção 2) se o experimento mostrar que o travamento depende mesmo do NP Environment.

   **Sonda implementada na 0.15.36** (`src/pkg_probe.c`, `src/pkg_probe.h`, chamada no `main.c` do
   daemon logo depois de "queue running"). Só entra no daemon (protegida por `-DPS4DM_DAEMON`, novo flag
   no Makefile do daemon; no build do app, OpenOrbis, vira um stub vazio, porque o OpenOrbis não tem o
   `ps4/authid.h` nem `ps4/kernel.h` do SDK do payload). Carrega a `libSceAppInstUtil.sprx` por `dlopen`
   (padrão do próprio SDK, sem mexer no link do Makefile), resolve as funções por `dlsym`, e loga o
   código de retorno de cada passo no `daemon.txt`. Descoberta durante a implementação: o `elevate` do
   app (`kernel_set_ucred_authid`) sempre esteve sob `#ifdef __PROSPERO__` (= PS5), então **no PS4 o app
   nunca elevou authid** -- mais um motivo forte pra tentar pelo daemon, que tem essas chamadas de
   kernel de verdade (conferido: `dlopen`/`dlsym`/`kernel_*_ucred_authid` estão definidos no próprio
   `.elf`, fornecidos pela libc/crt do SDK; os símbolos `sceAppInstUtil*` são resolvidos em runtime por
   `dlsym`, não entram como undefined).

   **Como rodar a sonda (pela FTP, sem PC, sem recompilar):** crie `/data/ps4dm/pkg_probe.txt` (porta
   2121). A sonda roda uma vez, na próxima vez que o daemon iniciar, e **apaga o arquivo** (não repete
   em todo boot). Formato (um valor por linha):
   - linha 1: `init` -> só carrega o módulo, inicializa e troca o authid; **não instala nada** (rode
     este primeiro -- é seguro). Um caminho de `.pkg` (ex.: `/data/pkg/teste.pkg`) -> também chama
     `sceAppInstUtilAppInstallPkg()` nele (use um pacote pequeno e descartável).
   - linha 2 (opcional): um authid em hex (ex.: `0x3800000000000010`) pra testar antes da chamada. Sem
     essa linha, usa `SCE_AUTHID_SYSCORE` (0x3800000000000007). Isso deixa testar vários authids só
     editando o arquivo pela FTP, sem recompilar.
   Depois de criar o arquivo, reinicie o daemon (ou mande o `.elf` de novo pela 9021, que ele assume por
   takeover) e leia o `daemon.txt`: as linhas começam com `pkg_probe:`. Cole esse bloco inteiro de volta
   pra decidir o próximo passo. A sonda devolve o authid do daemon ao normal no fim, pra não atrapalhar
   o resto do trabalho dele.

   **Rodada no console em 09/12 (modo `init`, sem instalar nada) -- TODOS os passos passaram:**
   ```
   pkg_probe: mode=init-only (no install), authid to try=0x3800000000000007
   pkg_probe: authid before swap = 0x3801000000000013 (uid=0 euid=0)
   pkg_probe: dlopen ok
   pkg_probe: dlsym init/term/installPkg/getTitleId  -> todos resolvidos (não-nulos)
   pkg_probe: sceAppInstUtilInitialize() = 0x0
   pkg_probe: kernel_set_ucred_authid(0x3800000000000007) = 0, authid now = 0x3800000000000007
   pkg_probe: authid restored to 0x3801000000000013 (= 0)
   pkg_probe: sceAppInstUtilTerminate() = 0x0
   ```
   Leitura disso:
   - O daemon já nasce como **root (uid=0, euid=0)** e com um authid já privilegiado
     (`0x3801000000000013`) -- não é um processo comum.
   - **A troca de authid funciona de verdade no daemon** (`kernel_set_ucred_authid` = 0, e a releitura
     confirma `0x3800000000000007`). Isso é exatamente o que o app no PS4 NUNCA conseguiu fazer (o
     elevate dele era PS5-only). O maior bloqueio histórico -- não conseguir elevar -- está resolvido
     pelo lado do daemon.
   - `sceAppInstUtilInitialize()` retorna **0** (sucesso). Nas tentativas antigas pelo app isso já
     dava problema; aqui inicializa limpo.
   - Ou seja: carregar o módulo + inicializar + elevar authid, tudo OK. **O único passo que falta
     testar é a chamada de instalação de verdade** (`sceAppInstUtilAppInstallPkg`), que é onde vão
     aparecer os códigos a investigar (`0x80990050`, `0x80990085` de fragmentação, etc.).
   Obs. operacional da sessão: uma checagem de conectividade minha que abriu/fechou a porta 9090 sem
   mandar um ELF válido derrubou o PayLoader; foi preciso reativar o GoldHEN pelo navegador pra religar
   a 9090. Lição: nunca "cutucar" a 9090 com conexão vazia -- só mandar ELF de verdade.

   **Teste de install real rodado no console em 09/12** (sonda apontando pro `/data/pkg/PS4DM-0.15.36.pkg`,
   authid nativo `0x3801000000000013`):
   ```
   pkg_probe: mode=install, authid to try=0x3801000000000013
   pkg_probe: sceAppInstUtilInitialize() = 0x0
   pkg_probe: kernel_set_ucred_authid(0x3801000000000013) = 0
   pkg_probe: getTitleIdFromPkg(/data/pkg/PS4DM-0.15.36.pkg) = 0x0, titleid="BREW00084"
   pkg_probe: sceAppInstUtilAppInstallPkg() = 0x80020012   <-- REFUSED
   ```
   **`0x80020012` = `SCE_KERNEL_ERROR_EXDEV` ("Cross-device link", CE-30018-2)** -- confirmado no
   psdevwiki. É o errno 18 do kernel repassado: o instalador faz um `rename()`/move do pkg de origem pra
   `/user/app/<titleid>/app.pkg`, e `/data` (onde o pkg estava) e `/user` são **mounts diferentes** no
   PS4, então o move cross-device falha. Bate com a nota do flatz ("moves the source package to
   /user/app/<title id>/app.pkg", "moving from an external HDD is untested").
   **Conclusões grandes:**
   - O caminho `AppInstUtil` via daemon vai até o fim: authid elevado OK, módulo OK, title id lido OK.
     O `0x80990050` do Bgft (o beco sem saída histórico) **nunca apareceu** -- caminho diferente, muito
     mais avançado.
   - A recusa não tem **nada** a ver com NP Environment nem com assinatura/homebrew. É filesystem:
     origem e destino em mounts diferentes.
   - Correção óbvia a testar: pkg de origem **na mesma partição** do `/user/app`. Layout visto pela FTP:
     `/data` (mount do GoldHEN, onde fica `/data/ps4dm`) é separado de `/user` (partição das apps, com
     `/user/app`, `/user/data`, `/user/temp`, ... todos no mesmo mount). Então pôr o pkg em
     `/user/temp` ou `/user/data` deve deixar o `rename` pra `/user/app/<tid>` ficar dentro do mesmo
     mount.
   - Pendência provável DEPOIS do EXDEV: o title id `BREW00084` **já está instalado** (é o próprio app),
     então pode vir um erro de "já existe/sobrescrever" -> aí entra `sceAppInstUtilAppPrepareOverwritePkg`
     antes do install (flatz documenta). Um passo de cada vez.

   **2º teste no console em 09/12: pkg em `/user/temp` (mesma partição do `/user/app`).** Resultado
   diferente e revelador: a sonda **travou dentro do `sceAppInstUtilGetTitleIdFromPkg`** -- a linha de
   retorno dele nunca saiu (o `log_line` dá `fflush` por linha, então é definitivo), o pkg **não** foi
   movido de `/user/temp`, e 60s+ depois continuava preso. No `/data/pkg` essa mesma função voltou na
   hora com `0x0`. Ou seja: pôr o pkg no mount do `/user` mudou o EXDEV (falha rápida) num **hang** em
   `getTitleIdFromPkg`. Causa ainda desconhecida -- hipóteses: `/user/temp` é usado pelo próprio
   instalador do sistema (lock/IPC), ou a chamada espera por um serviço (ShellCore) que, pra pacotes já
   na partição `/user`, se comporta diferente.
   - **Efeito colateral do desenho da sonda (0.15.36):** o `pkg_probe_run` roda na thread principal do
     daemon, ANTES do laço de takeover. Como ela travou, aquele daemon **não consegue mais ser
     substituído por takeover** (a thread do agendador segue tocando o heartbeat e baixando, mas o main
     nunca chega a checar o pedido de takeover). Os downloads continuam; só o mecanismo de troca de
     daemon fica preso até reativar o GoldHEN.
   - **Correção na 0.15.37:** a sonda passa a rodar numa **thread destacada** (o main segue direto pro
     laço normal, então um hang nunca mais prende o daemon nem o takeover), com um **watchdog** que, se
     algum passo não voltar em ~20s, loga `pkg_probe: WATCHDOG: travou em '<passo>'`, e com um log
     "entrando em X" antes de cada chamada SCE, pra identificar exatamente qual trava.
   - **DANO REAL observado (09/12):** depois do teste em `/user/temp`, o PS4 passou a mostrar o app
     como **"dados corrompidos"**. A tentativa de install mexeu na pasta do próprio app
     (`/user/app/BREW00084`) e travou no meio, deixando o app pela metade. Recuperação: apagar o app
     pelo PS4 e reinstalar o `.pkg` manualmente pelo GoldHEN (install manual confirma, de quebra, que o
     pkg em si é válido).
   - **REGRA (aprendida à força):** a sonda de install **nunca** deve apontar pro pkg do **próprio app**
     nem pra qualquer title id **já instalado** -- um install que falha/trava no meio corrompe o app ao
     vivo. Testes de install só com um pkg **descartável de title id diferente** do que está instalado.
   **3º teste no console em 09/12 (0.15.38), e é quase a vitória.** Correções desta versão:
   - `getTitleIdFromPkg` tem **3 argumentos** (`const char* path, char* titleId, int* isApp`), não 2 --
     a sonda 0.15.36/37 declarava com 2, então o 3º (um ponteiro que a função escreve) era lixo: **essa
     era a causa do hang/corrupção**. Com 3 args voltou na hora: `= 0x0, titleid="BREW00084", isApp=1`.
   - authid do **ShellCore `0x3800000000000010`** (flatz), swap = 0.
   - **`sceAppInstUtilAppPrepareOverwritePkg(path)` = 0x0** (passo que faltava pra sobrescrever um title
     já instalado; sem ele o install corrompe o app).
   - pkg em `/user/data` (mesma partição do `/user/app`) -> **sem EXDEV**.
   Sequência no log: init=0, authid=0, getTitleId=0 (BREW00084, isApp=1), prepareOverwrite=0, e então
   `sceAppInstUtilAppInstallPkg(...)` **ACEITOU**: o pkg foi **movido de `/user/data` pra
   `/user/app/BREW00084/app.pkg`** (6,6 MB). Ou seja, todos os bloqueios históricos (NP Environment,
   `0x80990050`, authid, EXDEV, assinatura de getTitleId, sobrescrever) estão **resolvidos** e o PS4
   aceitou instalar o pacote homebrew.
   - **MAS o install não completou:** 1s depois (`07:19:37`), **outro daemon pediu takeover** e o daemon
     que estava dentro do `InstallPkg` **se desligou** (`stepping down` -> `stopped`). O `InstallPkg`
     foi interrompido no meio, a promoção não terminou, e o app ficou pela metade (`/user/app/BREW00084`
     só com `app.pkg`, sem `app.pbm`/`eboot`) -> "dados corrompidos" de novo. Não houve retorno do
     install nem linha do watchdog porque o PROCESSO morreu antes.
   - **Causa raiz da interrupção:** rodar o install dentro do ciclo de vida do daemon é frágil -- um
     takeover (outro daemon subindo) mata o processo no meio da instalação. Há inclusive suspeita de
     corrida de "auto-takeover" (o daemon que escreve `daemon.takeover` pra derrubar o antigo pode ver o
     próprio arquivo no seu laço e se desligar, se o antigo demora a dar `unlink`). De um jeito ou de
     outro: **a instalação NUNCA pode ser interrompida por takeover.**

   **Veredito:** a instalação automática de PKG pelo daemon é **viável e está provada ponta a ponta até
   o aceite+move**; o que falta é só ENGENHARIA de orquestração, não capacidade do PS4.

   **Plano (a fazer offline, sem corromper mais o app ao vivo):**
   1. Durante um install, o daemon **ignora takeover** (uma flag "instalando" que suspende o
      stepping-down) e NÃO deixa outro daemon derrubá-lo até o install terminar. Investigar/consertar a
      possível corrida de auto-takeover no `main.c`/`dl.c`.
   2. Depois do `InstallPkg`, **pollar `sceAppInstUtilAppGetAppInstallStatus`** até "playable" (ou erro),
      em vez de assumir que `InstallPkg` bloqueia até o fim.
   3. **NUNCA** mais testar install contra o title id do próprio app. Só com um pkg **descartável de
      title id diferente**, pra nunca mais quebrar o app ao vivo.
   4. Só então ligar de volta num botão de verdade no app (via inbox -> daemon), com segurança.

   **4º teste no console em 09/12 (0.15.39) -- correção de orquestração CONFIRMADA, e o último bloqueio
   real isolado.** Correções desta versão:
   - `daemon_request_takeover` (dl.c) agora **apaga o próprio `daemon.takeover`** ao fim da espera. Antes
     ele deixava o arquivo e o próprio daemon o via no laço de `main.c` e se desligava sozinho
     (auto-takeover) -- foi isso que matou o install de 0.15.38 no meio.
   - `pkg_probe_install_busy()` + guarda em `main.c`: enquanto um install roda, o daemon **recusa
     takeover** (auto-expira se travar > 20s via watchdog).
   Resultado no hardware: takeover **limpo** (0.15.38 desceu, 0.15.39 assumiu e **continuou vivo**, sem
   auto-oust), e a sonda rodou inteira **sem interrupção**:
   ```
   init=0, authid swap=0, getTitleId=0 (BREW00084, isApp=1), prepareOverwrite=0,
   sceAppInstUtilAppInstallPkg() = 0x0   <-- ACEITO, retornou!
   authid restaurado=0, Terminate=0, end of diagnostic
   ```
   O `InstallPkg` **retornou 0x0** (não bloqueia; enfileira um job assíncrono). O pkg saiu de
   `/user/data` e o instalador limpou os arquivos antigos do app.
   - **MAS a promoção assíncrona nunca completou:** passado >1 min, `/user/app/BREW00084/` ficou só com
     `app.pkg` (sem `app.pbm`/`eboot`), e o console mostrou **`CE-30012-6` "não é possível iniciar o
     aplicativo"**. O job foi aceito mas o serviço de instalação em segundo plano não promoveu o pacote.
   - **Último bloqueio real isolado = Bgft.** Não é mais authid, EXDEV, assinatura nem sobrescrever
     (tudo resolvido e retornando 0x0). É o **Bgft** (background file transfer / serviço de instalação)
     que promove o pacote e não processa o job sozinho no nosso contexto -- exatamente o
     `0x80990050` (sessão Bgft nula) histórico, agora visto pelo outro lado: `InstallPkg` aceita mas o
     Bgft fica parado. **Próxima direção:** iniciar/alimentar uma sessão Bgft antes do install (é o que
     o etaHEN faz no "install packages": `sceBgftInitialize` + criar um service intent / registrar a
     task de download-install), e **pollar o status** até concluir. Fazer isso OFFLINE e só testar com
     **pkg descartável de outro title id** -- parar de sobrescrever o app ao vivo (quebrou 3x: dados
     corrompidos 2x + CE-30012-6 agora).

   **Caminho BGFT implementado em 09/12 (0.15.40) -- a fazer: testar com pkg descartável.**
   `pkg_probe.c` agora tem um caminho de install via **BGFT** (serviço de instalação em segundo plano),
   que é quem de fato promove o pacote. ABI das structs **verificada** contra um homebrew que funciona
   (projeto GullDW, que confere contra o SSPI): struct de install **104 bytes, `packageSize` (uint64)
   no offset 96**, `#pragma pack(8)`, travada em build com `_Static_assert` (o header Bgft.h do
   OpenOrbis erra, declara `packageSize` como uint32). Sequência:
   - `dlopen /system/common/lib/libSceBgft.sprx` -> `sceBgftServiceIntInit(heap 1MB)` (aceita 0x0 ou
     `0x80990001` "já iniciado").
   - pega o usuário em primeiro plano (`sceUserServiceGetForegroundUser`, fallback user 1).
   - monta a task: `entitlementType=5`, `contentUrl` = caminho **com `/data/` reescrito pra
     `/user/data/`** (o serviço BGFT vê o VFS global), `option=0x10000` (DISABLE_CDN_QUERY_PARAM),
     `playgoScenarioId="0"`, `packageSize` = tamanho real do arquivo, `slot=0`.
   - `sceBgftServiceIntDownloadRegisterTaskByStorageEx(&ex,&taskId)` -> `sceBgftServiceIntDownloadStartTask`
     (a task costuma auto-iniciar) -> pollar `sceBgftServiceDownloadGetProgress` (~40s de observação; o
     install roda no serviço do sistema, fora do nosso processo, então continua mesmo se o daemon for
     substituído).
   - authid continua trocado pra ShellCore antes de tudo (as funções `...Int...` são privilegiadas).
   **Como acionar:** `data/ps4dm/pkg_probe.txt` com linha1 = caminho do pkg, linha2 =
   `0x3800000000000010`, **linha3 = `bgft`** (sem `overwrite` -- BGFT cuida de update sozinho). A sonda
   é one-shot (o arquivo é apagado ao ler). **SÓ testar com um .pkg de title id DIFERENTE do app**
   (nunca mais sobrescrever BREW00084 ao vivo). Builda e passa nos testes (0 falhas).

   **=> RESOLVIDO no hardware em 09/12 (0.15.40). Instalação automática de PKG pelo daemon FUNCIONA.**
   Cobaia: `OrbisWeb-v01.07.pkg` (660 MB, title id != do app) em `/data/pkg`. Sonda em modo `bgft`.
   Log:
   ```
   authid swap ShellCore = 0
   sceBgftServiceIntInit() = 0x0
   sceUserServiceGetForegroundUser() = 0x0, userId=382139641
   BGFT register: url=/user/data/pkg/OrbisWeb-v01.07.pkg size=660340736
   registerTaskByStorageEx = 0x0, taskId=582     <-- task de install criada
   startTask(582) = 0x0
   ```
   No console, o OrbisWeb ficou **"pronto pra usar"** (instalação concluída). O serviço de instalação
   do sistema promoveu o pacote de verdade -- exatamente o que o `AppInstUtil` não fazia. Takeover
   limpo, daemon seguiu vivo, zero corrupção.
   - **Resumo da jornada (item 11 inteiro):** o app nunca conseguia instalar porque (a) nunca elevava
     authid no PS4 (código de elevação era PS5-only) e (b) chamava Bgft sem sessão (`0x80990050`). A
     solução: fazer a instalação **no daemon** (que eleva authid pra ShellCore) e usar o **BGFT** com
     sessão iniciada (`sceBgftServiceIntInit`) + `sceBgftServiceIntDownloadRegisterTaskByStorageEx`
     (ABI de 104 bytes, `/data/`->`/user/data/`). Caminho `AppInstUtil` aceita (0x0) mas NÃO promove
     (CE-30012-6); o caminho BGFT promove.
   - **Observações pro próximo passo (virar recurso de verdade):** o polling de progresso deu um "complete"
     falso (leu um sub-estágio de 1,5 MB como total); pra um botão real no app, trocar o critério (usar
     `localCopyPercent`/estado da task, ou consultar o status de install do AppInstUtil) e dar feedback
     honesto. Ligar via inbox -> daemon (como a extração), com o pkg já baixado em `/data` (reescrito
     pra `/user/data`). `src/pkg.c` ainda é stub -- é onde o lado-app disso deve entrar.

   **Virou recurso de verdade em 09/12 (0.15.41) -- botão "Instalar" no app + progresso.**
   - Daemon (`pkg_probe.c`): handler de inbox `pkg_install_apply_json` para `{"cmd":"install","path"}`.
     Roda o BGFT numa thread própria (troca authid pra ShellCore, chama `bgft_install_local`, restaura)
     e escreve **`install.json`** (`{name,state,percent,error,ts}`) de forma atômica (tmp+rename).
     Progresso honesto: nunca confia num único 100% (o OrbisWeb deu um "complete" falso num sub-estágio
     de 1,5 MB) -- exige dois polls seguidos "finished", prefere `localCopyPercent`/`preparingPercent`
     pro número mostrado, e trata `getProgress != 0` (task saiu da fila) como concluído.
   - `dl.c`: `dl_relay_install` (passivo relaya `{"cmd":"install","path"}`) + `dl_set_install_handler` +
     branch "install" no `inbox_apply_one`. `main.c` do daemon liga o handler + `pkg_install_init`.
   - `web.c`: `POST /api/fs/install` (passivo -> relay; senão erro "só o daemon instala") e
     `GET /api/fs/install-status` (lê o install.json ao lado do log).
   - UI (`index.html`): botão **Instalar** aparece quando 1 arquivo `.pkg` está selecionado no gerenciador
     de arquivos; pede confirmação, entrega ao daemon e polla o status a cada 2s mostrando "Instalando
     X%". i18n en+pt (234 chaves, 0 problemas).
   - Testes: relay de install coberto em `tests/test_dl_passive.c` (53 checks, 0 falhas); suíte inteira 0.
   - A fazer (teste no hardware): instalar a 0.15.41, abrir o app, ir em `/data/pkg`, marcar um `.pkg`
     descartável (OrbisWeb), tocar Instalar e ver o progresso -> "instalado".

## Como buildar o daemon (passo 3)

Precisa do SDK instalado (seção "1. Instalar o SDK no WSL" mais abaixo neste README -- se ainda não
fez isso pro hello world, faça agora).

```sh
cd ~/PS4-Download-Manager/daemon/ps4dm-daemon
export PS4_PAYLOAD_SDK=/opt/ps4-payload-sdk/ps4-payload-sdk
make
```

Se der erro de compilação, **cole a saída completa** (não só as últimas linhas) -- é bem provável que
dê, já que essa toolchain tem um libc diferente do OpenOrbis, e os erros reais são a única forma de
saber o que precisa ajustar no código (não dá pra adivinhar sem ver).

Se compilar, `ps4dm-daemon.elf` fica pronto. **Diferente do hello world**, o jeito que realmente
funcionou em 08/12 não foi a porta 9090 direto -- foi pelo `elfldr` (que já tínhamos usado antes pro
hello world também, seção "2. Colocar o elfldr rodando no console" abaixo), porque só essa rota devolve
ao vivo, no seu próprio terminal, tudo que o daemon escreve no stdout (sem precisar da FTP pra ver se
ele ao menos começou a rodar):

```sh
# 1. Se o console acabou de reiniciar (ou nunca rodou elfldr nessa sessão), carrega o elfldr primeiro:
nc -q0 192.168.1.80 9090 < ~/elfldr/elfldr.elf
nc -zv 192.168.1.80 9021   # deve dizer "succeeded" -- confirma que o elfldr está ouvindo

# 2. Manda o daemon de verdade pela porta do elfldr (9021), não a 9090:
nc -q0 192.168.1.80 9021 < ps4dm-daemon.elf
```

O terminal deve mostrar as linhas de log na hora (`ps4dm-daemon starting...`, `daemon: started, queue
running`, etc.) -- isso já confirma que o binário rodou. Só isso **não confirma** que ele continua
vivo depois, nem que gravou o log em arquivo; pra isso, confira pela FTP:

```sh
curl -s ftp://192.168.1.80:2121/data/ps4dm/daemon.heartbeat   # deve existir e o número deve mudar a cada ~1s
curl -s ftp://192.168.1.80:2121/data/ps4dm/daemon.txt          # log completo gravado em arquivo
```

Teste sugerido: com o app FECHADO, manda o daemon, espera uns 15s, confere o log (deve mostrar
"started, queue running"). Abre o app -- ele deve mostrar a fila existente (se houver algo nela) sem
conseguir editá-la por baixo do daemon (modo passivo). Adiciona um link pelo app; confirme que ele
aparece e é baixado de verdade (o daemon que está baixando, não o app). Depois **abre um jogo** e
confirme que o download continua (olhando o `queue.json` ou o log do daemon pela FTP, já que o app
não vai estar na tela). Qualquer coisa estranha, para e manda o que aconteceu.

(`make send` continua existindo no Makefile, mandando direto pra porta 9090, mas não dá nenhuma
confirmação ao vivo -- evite usar pra esse binário por enquanto, até confirmarmos se ele ao menos
chega a rodar por essa rota.)

## Como mandar o payload (atualizado): porta 9090, não 9020/9021

A sua GoldHEN já tem um "PayLoader Server" embutido (tela de Debug Settings > Servers Settings),
escutando na porta **9090**, aceitando ELF/BIN direto. Isso é mais simples que o `elfldr` descrito
mais abaixo neste README (que ainda serve de plano B, caso essa porta não esteja disponível numa
versão mais antiga da GoldHEN): basta

```sh
nc 192.168.1.80 9090 < hello.elf
```

Essa porta não devolve o que o programa imprime no terminal (diferente do `elfldr` com `-i`), por
isso a versão atual do `daemon/hello/main.c` escreve num arquivo (`/data/ps4dm_daemon_test.log`) em
vez de usar `printf`, pra dar pra conferir pelo FTP que a GoldHEN já expõe (porta 2121):

```sh
curl -s ftp://192.168.1.80:2121/data/ps4dm_daemon_test.log
```

## Protocolo app ↔ daemon (Etapa 2, implementado na 0.15.15)

Problema: o daemon fica sempre ligado baixando a fila; o app, quando aberto (sem jogo), também quer
mostrar e controlar essa mesma fila (adicionar link novo, pausar, etc.) -- sem os dois escreverem
`queue.json` ao mesmo tempo e se atropelarem.

Solução: **só quem está "ativo" escreve `queue.json`**; o outro lado só lê, pra mostrar na tela, e
relata qualquer ação do usuário por um arquivo pequeno, nunca mexendo no arquivo principal.

- `STATE_DIR/daemon.heartbeat`: o daemon reescreve esse arquivo a cada poucos segundos (implementado
  na 0.15.16, `dl_daemon_mode()` em `src/dl.c`). O app, ao abrir (`dl_init`), olha a idade desse arquivo: se foi tocado
  há menos de 10s, entra em **modo passivo** (só mostra, não baixa nada sozinho); senão, funciona
  exatamente como hoje (modo ativo, dono da fila).
- `STATE_DIR/inbox/`: pasta de comandos pequenos que o lado passivo deixa pro lado ativo aplicar e
  apagar. Um arquivo por ação: `{"cmd":"add",...}`, `{"cmd":"pause","id":N}`,
  `{"cmd":"resume","id":N}`, `{"cmd":"retry","id":N,"insecure":N}`, `{"cmd":"remove","id":N}`,
  `{"cmd":"set_url","id":N,"url":...}`, `{"cmd":"set_sha256","id":N,"sha256":"..."}`.
- Adicionar um link novo enquanto passivo é o único caso complicado: o id de verdade só existe
  depois que o lado ativo aplicar o comando. Por isso `dl_add()` em modo passivo devolve um id
  **negativo** (só um "protocolo, aguarde") em vez do id real -- a página já lida bem com isso hoje
  (ela não usa o id da resposta, só espera `"ok":true` e recarrega a lista). Se o SHA-256 esperado
  for informado junto, ele é adicionado ao mesmo comando `"add"` ainda não aplicado, sem precisar de
  um segundo id.

Implementado na 0.15.16 (`src/dl.c`, dentro do laço de `sched_main`, só quando `dl_daemon_mode()` foi
chamado antes de `dl_init()`): a cada volta, (a) toca o `daemon.heartbeat`, (b) olha `inbox/`, aplica
cada comando encontrado chamando as mesmas `dl_add()`/`dl_pause()`/.../`dl_set_sha256()` que o app já
usa, e apaga o arquivo, e (c) segue rodando a fila e escrevendo `queue.json` como sempre. Coberto por
`tests/test_dl_daemon.c`. O que falta é só `daemon/ps4dm-daemon/` compilar e rodar de verdade no seu
console com o toolchain `ps4-payload-dev/sdk` -- ver "Como buildar o daemon" acima.

## Atenção: sua firmware (13.02/13.04) ainda não está confirmada por outras pessoas

O SDK que isso usa (`ps4-payload-dev/sdk`, diferente do OpenOrbis que o app normal usa) já tem os
offsets de kernel específicos pra 13.02 e 13.04 escritos no código (`crt/patch.c`, `crt/kernel.c`) --
não é um "não suportado". Só que, na lista de firmwares confirmadas pela comunidade no próprio
README do projeto, 13.02 e 13.04 aparecem **sem o certinho de "testado por alguém"** (ao contrário
de 12.02 pra baixo e 13.50 pra cima, que já têm). Ou seja: o código pra sua versão existe e parece
sério, mas ninguém documentou publicamente que funcionou nela. Isso é bem diferente do caso do
`sceRegMgr` (onde a gente tava chutando um valor sem base nenhuma) -- aqui a base existe, só falta
confirmar na prática. Ainda assim, vale testar com cautela: comece com o hello world (este passo),
que não mexe em nada do sistema além de rodar e imprimir texto, antes de confiar em qualquer coisa
mais pesada.

## 1. Instalar o SDK no WSL (separado do OpenOrbis)

```sh
sudo apt-get update
sudo apt-get install -y bash clang-18 lld-18 socat cmake meson pkg-config wget python3 python3-pyelftools xxd unzip

cd ~
wget https://github.com/ps4-payload-dev/sdk/releases/latest/download/ps4-payload-sdk.zip
sudo mkdir -p /opt/ps4-payload-sdk
sudo unzip -d /opt/ps4-payload-sdk ps4-payload-sdk.zip
export PS4_PAYLOAD_SDK=/opt/ps4-payload-sdk
```

(Pode colocar o `export PS4_PAYLOAD_SDK=...` no `~/.bashrc` pra não precisar repetir.)

## 2. Colocar o `elfldr` rodando no console (uma vez por boot)

O `elfldr` é o "ouvinte" que recebe os payloads que a gente manda depois. O GoldHEN que você já usa
expõe uma porta (9020) que aceita **um** payload só, de uma vez, logo depois que o GoldHEN carrega --
é por ela que mandamos o `elfldr` pra rodar. Depois disso, o `elfldr` fica ouvindo na porta 9021 pra
receber quantos payloads a gente quiser, sem precisar reiniciar o console de novo.

```sh
git clone https://github.com/ps4-payload-dev/elfldr.git
cd elfldr
sudo apt-get install -y xxd
export PS4_PAYLOAD_SDK=/opt/ps4-payload-sdk
make
export PS4_HOST=192.168.1.80
export PS4_PORT=9020
make test
```

Se der certo, isso só precisa ser feito de novo toda vez que a PS4 reiniciar (o GoldHEN também some
no reboot, igual já é hoje).

## 3. Rodar o hello world (este passo)

```sh
cd PS4-Download-Manager/daemon/hello
export PS4_PAYLOAD_SDK=/opt/ps4-payload-sdk
make PS4_HOST=192.168.1.80 PS4_PORT=9021 test
```

O terminal deve começar a mostrar `still here: ...` a cada 5 segundos. Com isso rodando:

1. Confirme que as linhas continuam aparecendo.
2. **Abra um jogo qualquer** (um joguinho rápido, nada importante) e deixe aberto por um minuto.
3. Confirme que as linhas **continuam aparecendo** no terminal, mesmo com o jogo na tela.
4. Volte pro console e feche o jogo normalmente; confirme que nada travou.

Se as linhas pararem assim que um jogo abre, ou o jogo travar/resetar, para por aí e me manda
exatamente o que aconteceu (e, se possível, o log do kernel: `nc 192.168.1.80 3232` num terminal
separado, antes de abrir o jogo) -- isso já é o resultado que a gente precisa pra decidir o próximo
passo, dando certo ou não.

---

## 12. Progresso de job do daemon no app passivo (etapa 3 da extração) -- 0.15.42, 09/12

Era a etapa 3 do plano de mover a extração pro daemon (item 9): "progresso salvo num arquivo
compartilhado pro app mostrar". Também fecha o bug relatado: ao reabrir o app durante uma extração que
o daemon está rodando, a barra de progresso não aparecia (o job vive no processo do daemon, não no do
app). Agora:
- `fs.c`: `fs_job_write_file(path)` serializa o job atual (objeto `{...}` ou `null`) de forma atômica.
  Refatorei `fs_job_json` pra reaproveitar o mesmo serializador (`job_object_json`).
- `main.c` do daemon: ~1x/s grava `STATE_DIR/fsjob.json` enquanto um job roda (e uma vez no fim, pro
  estado done/failed/cancelled); grava uma vez no arranque pra limpar um job velho.
- `web.c`: `emit_job()` -> se o app NÃO tem job local rodando E é passivo, serve o `fsjob.json` do
  daemon como `"job":...` no `/api/state`; senão usa o job local. A UI já mostra o box quando
  `job.state === "running"`, então a barra reaparece sozinha ao reabrir o app.
- Mensagem "entregue ao daemon" atualizada (o progresso agora aparece).
Testes 0 falhas; i18n 234 chaves 0 problemas. Builda daemon+app.
Limitação conhecida: o botão "Cancelar" na barra chama o cancel LOCAL (não chega no daemon) quando o
job é do daemon -- cancelar uma extração do daemon pelo app ainda não é relayado (fica pra depois).

## 13. Aba "Instalar PKG" (igual à do PS5) -- 0.15.43, 09/12

A pedido do Kelvin (parity com o PS5 DM): uma aba no topo que varre os HDs atrás de `.pkg`, lê os
metadados de cada um e deixa instalar/abrir pasta/excluir.
- `src/pkg.c` (lado-app; o stub antigo virou o finder/UI): lê o `param.sfo` de dentro do pkg (header
  CNT big-endian -> acha a entry id 0x1000 -> parseia o SFO little-endian) e extrai TITLE, TITLE_ID,
  CATEGORY, APP_VER/VERSION. Varre os roots montados (`fs_mounted_roots`, novo em fs.c) recursivamente
  (cap 256 pkgs, profundidade 8, orçamento de 200k entradas pra não travar num HD grande). Só lê o
  header + a entry table + o param.sfo (pequeno), então é rápido mesmo pra pkg de GBs. Validado contra
  um pkg real (PS4DM: "PS4 Download Manager / BREW00084 / gd / 1.00").
- `web.c`: `GET /api/pkg/list` -> `{"pkgs":[{path,name,titleid,version,category,size,free}],"capped"}`.
  Instalar reusa `POST /api/fs/install` (relay pro daemon); excluir reusa `POST /api/fs/delete`.
- UI (`index.html`): aba **Instalar PKG** com "Instalações" (status do install.json) + "PKGs no PS4 e
  nos HDs" (lista com tipo/tamanho/titleid/versão/caminho/espaço livre e botões Instalar / Abrir pasta /
  Excluir PKG) + "Procurar de novo". i18n en+pt (251 chaves, 0 problemas).
- A instalação continua 100% no daemon (BGFT); o lado-app só acha e entrega. Testes 0 falhas.
- A fazer (opcional): "Escolher outro arquivo" (picker avulso) e relayar o cancelamento de job do daemon.

## 14. Aba "Instalar PKG": o que faltava -- 0.15.44/45/46, 09/12

Depois de entregar a aba (item 13), o Kelvin testou no console e a varredura não achava nada.
- **0.15.44**: o walk era DFS e afundava numa subpasta gigante do /data, estourando o orçamento antes de
  chegar em /data/pkg. Troquei por **BFS** (visita as pastas rasas primeiro) + um **log diagnóstico**
  (`pkg: scan done -- N roots, M folders, K entries, P pkgs`) que dá pra ler por FTP mesmo com a senha
  do app ligada.
- **0.15.45**: o log revelou a causa real -> `1 roots, 1 folders, 103 entries, 0 pkgs`: o scan abria só o
  /data e **não reconhecia as subpastas**. Eu usava `lstat`, e no console as subpastas do /data aparecem
  como symlinks -> `S_ISDIR` dava falso e o BFS nunca descia. Troquei para **`stat`** (segue o link,
  igual ao fs_list_json faz). Resolveu: a aba lista os pkgs. Também apaguei o install.json velho (OrbisWeb
  aparecia como instalado mesmo após o Kelvin excluir o pkg de teste).
- **0.15.46** (os dois pedidos do Kelvin):
  1. **Heurística jogo vs homebrew**: CATEGORY `gd` serve tanto para jogo quanto homebrew, então não dá
     para distinguir só por ela. Agora `pkgTypeLabel` olha o title id: `CUSA…` -> "jogo", qualquer outro
     (`BREW…`, ids custom) -> "homebrew". Não é à prova de forja, mas acerta a maioria. (Nosso app e o
     OrbisWeb agora aparecem como homebrew.)
  2. **"Escolher outro arquivo"**: botão na aba -> `pickFolder` ganhou modo `opts.files` (lista também
     arquivos .pkg; tocar num arquivo resolve o modal). Rota nova `GET /api/pkg/meta?path=` ->
     `pkg_meta_json` (um pkg só; reusa o novo helper `emit_pkg_obj`). O pkg escolhido entra no topo da
     lista com os botões normais (Instalar/Abrir pasta/Excluir).

## 15. Armazenamento dentro do app -- via daemon -- 0.15.47/48, 09/12

O Kelvin queria ver espaço livre/usado sem sair pra tela de Armazenamento do sistema, preocupado com a
instabilidade do statfs. O log do console revelou que não é instabilidade: o **sandbox do app bloqueia a
família statfs inteira** (0 sucessos / 21 falhas, todas `Operation not permitted`, inclusive via fd com
`_fstatfs`). Por isso o medidor da aba Arquivos sempre caía em "desconhecido" no console.
- Fonte confiável = o **daemon** (roda fora do sandbox). Confirmado em 0.15.47: o statvfs/statfs do daemon
  lê de verdade -> `/data`: 92 GB livres de 883 GB (o HD do PS4 Pro). Os `/mnt/usb*`/`/mnt/ext0` vazios
  retornam 512 KiB (mountpoints sem mídia).
- `fs_space_write_file()` (fs.c): o daemon grava `space.json` (`{"roots":[{path,free,total}]}`, reusa
  `fs_roots_json`) no loop, a cada ~5s (main.c), tmp+rename atômico.
- `emit_roots()` (web.c): `/api/fs/roots` passa a **preferir o space.json** quando existe (última leitura
  boa do daemon, então nunca pisca "desconhecido"); sem daemon cai na leitura ao vivo (que funciona no PC
  mas é negada no console). Isso também conserta o medidor da aba Arquivos.
- UI (index.html): card **Armazenamento** no topo da página principal (barra usado/livre + "X livres de
  Y"), drives < 1 GB escondidos (stubs de USB). Atualiza ~10s / ao abrir a aba. i18n en+pt (260 chaves).
- Limitação: se o daemon morrer, o painel mostra a última leitura do space.json (bom o suficiente;
  armazenamento muda devagar). Testes 0 falhas.

### 15.1 Unidade do espaço (0.15.49, 09/12)
O Kelvin verificou no sistema: TOTAL 872,8 / LIVRE 99,08. O painel mostrava 92,6 porque `fmtGB` dividia
por 2^30 (GiB) mas rotulava "GB". O PS4 usa **GB decimal (÷1e9)**: raw livre 99,43e9 bytes = os 99,08 do
sistema. Corrigido `fmtGB` -> ÷1e9 (conserta painel + medidores da aba Arquivos). O **livre agora bate**.
O **total** mostra a partição real (~948,7 GB) e fica acima do sistema (872,8) porque o PS4 reserva ~76 GB
de sistema e só exibe o "usável" -- não dá pra reconstruir essa reserva só com statvfs (temos f_blocks,
não o total ajustado do shell), então mostramos o tamanho real da partição.

### 15.2 Drives vazios + total igual ao do sistema (0.15.51, 09/12)
Dois pedidos do Kelvin:
1. **Esconder os mountpoints de USB/ext vazios.** As portas /mnt/usb0-7 e /mnt/ext0 sempre existem; uma
   sem mídia reporta um stub de 512 KiB. `fs_roots_json` agora pula qualquer root != /data com total
   < 64 MiB -> só aparece drive removível quando há pendrive/HD de verdade conectado.
2. **Total igual ao da tela de Armazenamento (872,8, não 948,7).** Uma sonda (statvfs em vários caminhos
   do sistema) revelou a fórmula: o PS4 esconde uma área reservada = `f_bfree - f_bavail`. No /data:
   f_blocks=948662 MB, f_bfree-f_bavail=75893 MB -> total usável 872769 MB = os 872,8 GB do shell. O livre
   já era f_bavail (98,3 GB ~ 98,87 do sistema; a diferencinha é drift entre leituras). `space_of` agora
   faz `total = f_blocks*frsize - (f_bfree-f_bavail)*frsize` (e idem no fallback statfs). **Sem hardcode**:
   a reserva vem do próprio statvfs, então funciona em qualquer console/HD.
Ambos são 100% no daemon (ele grava o space.json), então o app 0.15.49+ mostra certo só recarregando o
daemon, sem reinstalar. A sonda foi removida depois de achar a fórmula. Testes 0 falhas.

### 15.3 Armazenamento: lugar certo, confirmação de install e tempo real (0.15.52, 09/12)
Pedidos do Kelvin:
1. **Tirar o armazenamento da página Downloads** (card removido) e deixá-lo só na de **Arquivos** -- lá o
   próprio seletor de drives passou a mostrar "X livres de Y" (storage_line) em vez de usado/total, que era
   o que parecia "incorreto".
2. **Confirmação de instalação** (installPkg): antes de entregar ao daemon, mostra Tamanho do jogo
   (`p.size`, do header do pkg) + Espaço livre + aviso "pode não caber" se size > free. O free vem do
   daemon via `driveFree()` (acha o root que contém o caminho no cache de /api/fs/roots), nunca do
   `pkg.free` app-side (statfs negado no console). A lista de pkg também passou a usar `driveFree`.
3. **Tempo real:** o daemon regrava space.json a cada ~2s (stick 20->8 em main.c) e o app, na aba Arquivos,
   chama `refreshFsRoots()` a cada ~3s no poll -- o espaço cai à vista durante install/extração. Barra fica
   vermelha (>=92% de uso).
Esta leva mexeu no APP (UI), então precisa reinstalar a 0.15.52 (as de 15.1/15.2 eram só daemon). Removidas
as chaves i18n do card antigo (storage/storage_none/storage_unknown); mantida storage_line. Testes 0 falhas.

### 15.4 Tamanho do pkg errado no sandbox (0.15.53, 09/12)
Testando a API com o PIN, os tamanhos dos pkg vinham errados (OrbisWeb 1,29 MB em vez de ~660 MB, outros
0 MB). Causa: `pkg_read_meta` tirava o tamanho de `stat().st_size`, e no sandbox do app o `st_size` vem
errado (mesma classe do bug do statfs -- layout de struct). Corrigido lendo o tamanho por
`fseek(SEEK_END)`/`ftell` no arquivo já aberto (long é 64-bit no PS4, >2 GB ok). Conserta o "Tamanho do
jogo" do diálogo de instalação e a linha "precisa de X / Y livres". Testes 0 falhas (o 1 fail esporádico
é o teste de limite de velocidade, timing).

### 15.5 Botão Limpar nas Instalações (0.15.54, 09/12)
O install.json (último resultado de instalação) ficava pra sempre na seção Instalações -- o Kelvin via
"OrbisWeb instalado" mesmo após apagar o pkg. Adicionado `POST /api/fs/install-clear` (apaga o
install.json) e um botão **Limpar** no card de um resultado concluído/falho (loadInstalls). Verificado com
o PIN que os tamanhos da 0.15.53 saem certos (OrbisWeb 660,3 / SUNSETRIDERS 75,9 / PS4DM 6,6 / GameSearch
18,8 MB). Testes 0 falhas, i18n 261 chaves.

## 16. "Pegar link de página aberta" (catch) -- sonda de viabilidade -- 0.15.55, 09/12
Port do recurso catch do PS5 1.2.0 (src/catch.c): abre a página no navegador do console e varre a memória
do processo de rede dele atrás do link do arquivo. A lógica pura (catch_links/catch_score/site_of/hash/
estados) porta sem mudança; o nosso repo já tem catch.h + stubs.c + wiring no web.c/main.c. Só 3 funções
são específicas e exigiam confirmação no FW do PS4 -- feita por sonda daemon-only (src/catch_probe.c,
diagnóstico, sem abrir nada nem ler memória):
- **mdbg_copyout(pid,addr,buf,len)** do SDK ps4-payload = equivalente do kernel_proc_copyout do PS5 (ler
  memória de outro processo). Confirmado por existir no header. -> read_slice é viável.
- **sceSystemServiceLaunchWebBrowser**: a sonda achou o símbolo em libSceSystemService.sprx (RTLD_DEFAULT
  não acha; a lib sim -> resolver via dlopen+dlsym da lib). -> open_browser é viável. A variante
  WithWebBrowserParam não existe.
- **Nome do processo de rede do navegador**: AINDA A CONFIRMAR. Com o navegador fechado a sonda lista 62
  processos (ex.: SceShellCore/SceShellUI pid 41/42, SecureWebProcess.self pid 58, webrtc_daemon.self pid
  50) mas NÃO há SceNKNetworkProc. catch_probe_tick() roda a cada ~3s e loga processos novos -> abrir o
  navegador do PS4 revela o nome no daemon.txt. FW do console: 0x13040001 (13.04).
Próximo passo: abrir o navegador (ou um passo de sonda que chame open_browser) pra capturar o nome, depois
portar catch.c de verdade pro daemon com a retransmissão inbox (como PKG/extração).

### 16.1 Processo de rede confirmado (0.15.55, 09/12)
Com o navegador aberto, a sonda capturou: pid 73 SceNKUIProcess, pid 75 SceNKWebProcess, pid 74
**SceNKNetworkProcess**. No PS5 é "SceNKNetworkProc" (cortado em 16) e find_browsers usa
strncmp(ki_comm,"SceNKNetworkProc",16) -- como "SceNKNetworkProcess" tem os mesmos 16 primeiros chars,
**find_browsers porta sem mudança**. Viabilidade do catch 100% confirmada no PS4 (FW 13.04): os 3 pontos
resolvidos (open_browser via lib, find_browsers igual, read_slice com mdbg_copyout). Próximo: portar
src/catch.c do PS5 pro daemon + retransmissão inbox (catch_start/pick/cancel via app<->daemon) e remover a
sonda.

## 17. Port do catch.c -- Etapa 1: lógica + engine + testes (0.15.56, 09/12)
Começou o port completo (substituindo o stub). O catch.c do PS5 1.2.0 foi trazido e reorganizado em
`src/catch.c` em três faixas de compilação:
- **Lógica pura (sempre)**: catch_links / next_char / split / site_of / same_site / private_host /
  has_ext / catch_score / hash_of / page_hash / catch_taken / catch_old_kept. Sem estado de sessão, sem
  rede -- é o que os testes exercitam.
- **App (`PS4DM_APP`)**: por ora catch_start/pick/cancel/json/is_active/stop seguem como stub ("not
  available yet"), igual ao comportamento antigo. O relay app<->daemon vem na Etapa 3.
- **Engine (`#else`: daemon no PS4, ou host nos testes)**: toda a sessão (watch thread, try_links,
  is_file, take_file, note_old_links, start_locked, catch_json real). Dentro dela, `#ifdef PS4DM_DAEMON`
  usa o kernel do PS4; `#else` (host) lê os links de um arquivo via `PS4DM_CATCH`/`PS4DM_CATCH_OLD` pros
  testes.

Mudanças PS5->PS4 no ramo do daemon:
- `kernel_proc_copyout` -> **`mdbg_copyout(pid, addr, buf, len)`** (`<ps4/mdbg.h>`, assinatura confere).
- open_browser: `sceSystemServiceLaunchWebBrowser` resolvido por dlopen+dlsym de **libSceSystemService.sprx**
  (no PS5 vinha de RTLD_DEFAULT).
- find_browsers: inalterado -- `strncmp(ki_comm,"SceNKNetworkProc",16)` casa com SceNKNetworkProcess.
- Ordem de include: `<stdint.h>` antes de `<sys/user.h>` (machine/fpu.h precisa de uintN_t).

Os stubs de catch saíram do stubs.c (sobra só launcher). `src/catch.c` entrou no `CORE` do Makefile host
e no `SRCS` do daemon. `tests/test_catch.c` entrou no `make test`.

Builds/verificação: `make test` -> **test_catch 18 checks, 0 falhas** + todos os e2e verdes; daemon
`.elf` 645 KB (catch.c limpo em -Wall -Wextra); app `PS4DM-0.15.56.pkg` 6,6 MB. A sonda (catch_probe)
segue rodando -- será removida na Etapa 4.
Próximo: Etapa 2/3 -- ligar o engine ao loop/inbox do daemon (catch_start por comando inbox), o daemon
escreve catch.json (estado) e o app passivo lê/retransmite (espelhando o relay de PKG/extração).

## 18. Port do catch.c -- Etapas 2/3: engine no daemon + relay app<->daemon (0.15.56, 09/12)
O recurso ficou utilizável no console. Fluxo completo:
1. **App (passivo)**: `openPage(id)` no index.html faz `POST /api/catch {download:id}` -> web.c chama
   `catch_start(id, g_web.port)` -> ramo `PS4DM_APP` do catch.c: se `dl_is_passive()`, chama
   `dl_relay_catch(id, port)` que escreve no inbox `{"cmd":"catch","id":...,"port":...}`. `catch_pick`/
   `catch_cancel` idem (`dl_relay_catch_pick`/`dl_relay_catch_cancel`).
2. **Daemon**: `inbox_apply_one` (src/dl.c, agora inclui catch.h) trata `catch`/`catch_pick`/
   `catch_cancel` chamando `catch_start`/`catch_pick`/`catch_cancel` do engine real (abre o navegador,
   varre a memória do SceNKNetworkProcess com mdbg_copyout, acha o link, faz `dl_set_url` ou deixa em
   "choose"). O id da fila é o mesmo nos dois (queue.json compartilhado); o port é o do servidor web do
   app, usado por `come_back()` pra voltar do site à nossa página.
3. **Estado**: o daemon grava `STATE_DIR/catch.json` (o fragmento `"catch":...` que o `catch_json` emite)
   -- ~4x/s enquanto ativo (contagem regressiva, arquivos achados, transições rápidas) e ~1x/2s senão
   (estado final choose/added/failed e depois null após 20s). O app (passivo) lê esse arquivo em
   `emit_catch()` (web.c) e devolve em `/api/state`; sem daemon (ex. PC) o `catch_json` do engine responde.

`openPage` tinha sido reduzido a `window.open(url)` quando o catch era stub; restaurado pro comportamento
PS5 (`POST /api/catch`). UI (renderCatch/pageOpen/pick/cancel) e as chaves i18n (catch_opening/watching/
choose/added/failed_*/take/stop/earlier) já estavam portadas -- nada a mexer além do `openPage`.

Builds: `make test` 0 falhas (test_catch 18/0); i18n 261 chaves 0 problemas; daemon `.elf` 661 KB; app
`PS4DM-0.15.56.pkg`. Warnings de frame-size (dl.c:1312 inbox_apply_one, pkg.c:267) são pré-existentes --
as adições do catch ao inbox são locais pequenas.

Falta a **Etapa 4**: remover a sonda `catch_probe` (src/catch_probe.c, chamadas em main.c e no Makefile).
Mantida por ora pra ajudar a confirmar no console este primeiro teste (loga o nome do processo do
navegador em daemon.txt). Depois de validado com o Kelvin, remover.

## 19. Fix UI: menu lateral rola junto com o conteúdo (0.15.61, 09/12)
No PC, o menu de ferramentas da esquerda (`.dl-side`) era `position: sticky; top: 82px` -- grudava no
topo e ficava "parado" enquanto o histórico da direita rolava, só se mexendo quando o fim do container
chegava (comportamento normal do sticky, mas o Kelvin queria rolagem sincronizada). Trocado pra
`position: static` (como já era na TV), então as duas colunas rolam juntas como uma página só. Removida a
regra `.tv .dl-side` que virou redundante. Só CSS; i18n 261 chaves 0 problemas; app `PS4DM-0.15.61.pkg`.

## 20. Dois bugs de modo passivo: cancelar extração e barra de download (0.15.62, 09/12)
**Bug 1 -- cancelar extração não cancelava.** A rota `job/cancel` (web.c) chamava só `fs_job_cancel()`
local, mas no modo passivo quem roda a extração é o daemon, então o cancel não chegava nele (confirmado
via API: extração seguia `running` após o cancel). Corrigido: no passivo o app relaya
`{"cmd":"job_cancel"}` pelo inbox (`dl_relay_job_cancel`); o daemon trata em `inbox_apply_one` chamando
`fs_job_cancel()`.

**Bug 2 -- barra de download congelada em 0 no app passivo.** O `run()` (download) só regrava `queue.json`
quando o estado muda; o progresso ia só pro `.part.json` (resume). O app passivo lê `queue.json`, então
`done` ficava parado até o fim (no PC ativo funciona porque lê a memória). Confirmado com dl 14
(vikingfile `/d/...SUNSETRIDERS.pkg`, 75,8 MB, HTTP 206, baixou mas a barra ficou em 0). Corrigido: no tick
de 2s do download, o daemon (`g_is_daemon`) também chama `save_queue_locked()` -- republica `queue.json`
com `done`/`speed` atuais, então o app passivo vê a barra andar.

Builds: daemon `.elf`; app `PS4DM-0.15.62.pkg`; `make test` (abaixo).

## 21. Catch funcionando via OrbisWeb (0.15.64, 09/12) ✅
O navegador nativo do PS4 estoura memória em páginas pesadas (vikingfile) -- o catch nunca achava o link.
Ideia do Kelvin: usar o **OrbisWeb** (navegador homebrew, engine "wisp", heap bem maior). Confirmado que
carrega o vikingfile. Mudanças (modo manual, porque não dá pra lançar o OrbisWeb já numa URL):
- `find_browsers` casa `wisp*` (wisp-net.bin / wisp-web-gpu.bin) além de `SceNK*`.
- `open_browser` **não lança mais navegador** (o nativo roubaria o foco e estoura) -- vira modo manual: o
  usuário abre a página no OrbisWeb e o catch varre a memória dos processos wisp.
- `come_back` virou no-op (nada a reabrir no modo manual).
- Carência do timeout: só conta "fechou" (NO_BROWSER_MS) depois que um navegador apareceu ao menos uma vez
  (`ever_seen`), pra dar tempo de abrir o OrbisWeb. WATCH_MS 120s -> 240s.
- Mensagens i18n (catch_opening/watching) atualizadas pra citar o OrbisWeb.

**Fluxo que funciona** (app e OrbisWeb são apps separados; abrir o OrbisWeb suspende o app do DM, mas o
catch roda no daemon, que nunca suspende): 1) com o app aberto, clicar **Abrir página**; 2) trocar pro
OrbisWeb, abrir a página e apertar baixar; 3) voltar pro app -> o download está lá.

**Resultado real (15:01, 0.15.64):** `catch: 1 browser process(es): wisp-net.bin(pid 234)` -> leu 423 MB
com mdbg (ok=6665, fail=0) -> achou `charming-glaser.s3...ovh.net/... status 206, 75890688 bytes: a file`
-> `catch: added` -> `Download concluido: Arcade Archives SUNSETRIDERS.pkg`. Feature validada no console.

Falta: limpar os diagnósticos (dbg por-processo + a linha `catch: debug:`) e remover a sonda catch_probe
(Etapa 4), já que o recurso está confirmado.

## 22. Etapa 4: limpeza pós-validação (0.15.65, 09/12)
Com o catch confirmado, removidos os diagnósticos: a sonda `catch_probe` (src/catch_probe.c/.h apagados,
chamadas tiradas do main.c e do SRCS do Makefile) e os logs `catch: dbg:`/`catch: debug:` + os contadores
g_dbg_* do catch.c. Ficam só os logs essenciais (opening, "N browser process(es): nomes", "a file"/"no
file", added/choose/failed, "N link(s) asked for"). Daemon `.elf` 645 KB; app `PS4DM-0.15.65.pkg`;
`make test` 0 falhas (o 1 fail do test_dl_local foi o teste de limite de velocidade, timing -- 0 falhas no
re-run isolado). Port do catch concluído.

## 23. Catch lança o OrbisWeb automaticamente (0.15.66, 09/12)
Antes, "Abrir página" só começava a vigília; o usuário abria o OrbisWeb na mão. Agora o `open_browser`
lança o OrbisWeb sozinho. O title id dele é **WISP00001** (achado no `/user/app/WISP00001/app.json`, que
aponta pro `OrbisWeb-v01.07.pkg`, 660 MB -- bate com os processos `wisp-*`). Lançado via
**`sceSystemServiceLaunchApp("WISP00001", {url, NULL}, NULL)`**, resolvido por dlsym da
`libSceSystemService.sprx` (mesmo truque do `sceSystemServiceLaunchWebBrowser`). A URL da página vai como
argumento -- se o OrbisWeb abrir já nela, ótimo; se ignorar, abre na home e o usuário navega. Não-fatal:
se o símbolo não existir, loga e segue (o usuário abre na mão). `find_browsers`/varredura inalterados.
Mensagem i18n catch_opening passou a "Abrindo {host} no OrbisWeb…". A confirmar no console: se o
LaunchApp abre o OrbisWeb e se ele respeita a URL por argumento.

## 24. "Abrir página" abre o OrbisWeb já na página (0.15.67, 09/12)
Correção do item 23: o OrbisWeb **ignora os argumentos de launch** (o `main()` dele não lê argv -- visto no
fonte, OrbisWeb-1.10). Então a URL não ia por argv. Caminho certo, achado no fonte
(ui/browser.cpp + common/wisp_settings.cpp): no start o OrbisWeb **restaura as abas** de
`/data/Wisp/run/session.tsv` quando a setting `restore_tabs=always`. Novo `orbisweb_prepare(url)` no daemon
(catch.c, bloco PS4DM_DAEMON) grava, antes de lançar: (1) `restore_tabs=always` em
`/data/Wisp/settings.txt` (preserva as outras linhas key=value); (2) `session.tsv` com uma aba só, a nossa
página (`active\t0` + `<url>\t<url>`). Depois lança `WISP00001` via `sceSystemServiceLaunchApp` (argv vazio).
Limitações aceitas pelo Kelvin: só abre na página em **cold start** (se o OrbisWeb já estiver aberto, o
launch só traz pra frente e ele mantém as abas dele); e sobrescreve a sessão salva do OrbisWeb. Title id do
OrbisWeb = WISP00001 (de /user/app/WISP00001/app.json -> OrbisWeb-v01.07.pkg). i18n catch_watching ajustada.
A confirmar no console: se abre direto na página do vikingfile.

## 25. Launch do OrbisWeb corrigido: sceLncUtilLaunchApp (0.15.68, 09/12)
No 0.15.67 o launch deu `0x80940005` e o OrbisWeb não abriu sozinho (o usuário abriu na mão). Causa: usei
`sceSystemServiceLaunchApp`, que no OpenOrbis é um **stub sem parâmetros**. A call certa é
**`sceLncUtilLaunchApp(title_id, argv, LncAppParam*)`** da `libSceLncUtil.sprx` (o que o homebrew usa pra
lançar app por title id). `open_browser` agora faz dlsym dela e passa um `LncAppParam` com `size` setado
(resto zero = usuário atual, defaults). Confirmado que a gravação dos arquivos funciona: `/data/Wisp` =
`/user/data/Wisp` (mesma partição que o OrbisWeb lê), a `session.tsv` ficou com a URL do vikingfile e o
`settings.txt` com `restore_tabs=always`. A confirmar no console: se o OrbisWeb agora abre sozinho e já na
página. (No teste do 0.15.67 o scan deu 0 links em 241s -- provável que o OrbisWeb não estava na página / o
botão de baixar não foi apertado, já que o auto-launch falhou.)

## 26. Launch com user_id correto (0.15.69, 09/12)
No 0.15.68 o `sceLncUtilLaunchApp` não resolveu (libSceLncUtil não está carregada neste payload; o SDK só
tem o stub de libSceSystemService). Mas o catch funcionou com o OrbisWeb aberto na mão -- e, como a
session.tsv/restore_tabs já estavam gravados, ele abriu na página (link do vikingfile capturado em 113s,
caiu em "choose" e foi adicionado). Causa do `0x80940005` do 0.15.67 (descoberta por pesquisa, libhijacker /
auditoria Lodestar): o `LncAppParam` ia com **user_id=0**, o que faz o ShellCore procurar
`tbl_appbrowse_0000000000` e dar erro (risco de corromper o DB de apps). Conserto: `launch_user()` pega o
usuário logado (`sceUserServiceGetForegroundUser`, fallback `GetInitialUser`, de libSceUserService.sprx) e
põe em `param.user_id`; volto a usar `sceSystemServiceLaunchApp` (resolve no payload e encaminha pro Lnc).
**Guarda de segurança:** se não achar usuário (<=0), NÃO lança (não arrisca o DB) -- o usuário abre o
OrbisWeb na mão e o cold start restaura a página. A confirmar: launch `-> 0x00000000` e OrbisWeb abrindo só.

## 27. Auto-launch do OrbisWeb FUNCIONANDO (0.15.70, 09/12) ✅
Com `param.user_id` = usuário logado, o `sceSystemServiceLaunchApp("WISP00001", NULL, &param)` retornou
`0x80940010` = **SCE_LNC_UTIL_ERROR_ALREADY_RUNNING_KILL_NEEDED** -- não é falha: o sistema enfileira o
launch e pede ao usuário pra deixar o app em primeiro plano (o nosso) fechar, e então abre o OrbisWeb.
Confirmado no console (Kelvin): o **OrbisWeb abre sozinho e já na página**; só aparece a confirmação do PS4
pra encerrar o nosso app (comportamento padrão, inevitável sem force-kill do próprio app, que derrubaria o
servidor web -- o catch já roda no daemon antes do app fechar). O catch achou o link do vikingfile em 68s.
`open_browser` agora trata 0/0x80940010/0x80940011 como sucesso no log. **Feature completa:** "Abrir página"
-> OrbisWeb abre na página -> usuário aperta baixar -> catch captura o link -> download. Fim do objetivo do
OrbisWeb. (Pendência antiga de limpeza já feita no item 22.)

## 28. Fix: apagar arquivo não some na hora + adblock do OrbisWeb (0.15.71, 09/12)
Bug (Kelvin): nas páginas de arquivo, apagar um arquivo não some de imediato -- só ao sair e voltar na
pasta. Causa: no backend `/api/fs/delete` chama `fs_delete()` **síncrono** (apaga e já responde; não cria
job, nem em modo passivo). Mas a UI fazia `jobWatch=true; poll()` esperando um job que não existe -> o
`renderJob` via `state.job` nulo, saía cedo e nunca chamava o `openFolder` que recarrega. Fix (web/index.html,
handler do #fs-delete): como é síncrono, dar `await openFolder(fsPath)` logo após o delete. Move/copy/extract
seguem como job (esses existem de verdade).

Adblock no OrbisWeb (pergunta do Kelvin): NÃO precisa implementar -- o OrbisWeb **já tem adblock embutido**
(fonte: pages.cpp "Privacy > Ad blocking", EasyList+EasyPrivacy; + "Skip YouTube's ads"; + sistema de
extensões .crx/.xpi pra uBlock). Vem desligado; é só ligar em OPTIONS > Privacy. Ajuda inclusive nas páginas
pesadas dos file hosts (menos memória).

GOTCHA de build: o Makefile do daemon (daemon/ps4dm-daemon/Makefile) NÃO lista os headers como dependência
-- mudar só `version.h` (ou outro .h) não força rebuild, e o `make send` manda o elf antigo. Ao bumpar
versão sem mudar .c, fazer `touch daemon/ps4dm-daemon/main.c` antes do `make`.

## 29. Receita headless do Gofile no resolve.c (0.15.72, 09/12)
Primeiro host novo do pedido do Kelvin (resolver sem navegador). Gofile não é rewrite: precisa de token +
website token (wt) + cookie. Novo `gofile()` em resolve.c: (1) POST https://api.gofile.io/accounts -> token
guest; (2) GET /dist/js/global.js -> `wt`; (3) GET /contents/<id>?wt=...&cache=true com `Authorization:
Bearer <token>` -> extrai o primeiro `"link"` (storeN.gofile.io). Como o link direto só serve com o cookie
`accountToken=<token>`, a receita **escreve o cookie no opts** do download. Por isso `resolve_link` e `probe`
passaram de `const http_opts_t*` para `http_opts_t*` (mutável) -- seguro: run()/refresh_link já passavam
`&d->opts`; recipes antigas não escrevem opts. Fallback gracioso: se token/wt/link falhar, retorna 0 e o
fluxo cai no tratamento de página (PAGE_MSG -> OrbisWeb-catch). Helpers novos: copy_quoted (desescapa \/),
find_val (acha "chave":"valor"). Buffer de 512 KB pro global.js/contents. Testado host: compila 0 erros.
A confirmar no console: baixar um gofile/d/<id> e ver `resolve: a page of gofile.io, the file is at ...` +
download concluindo. Possíveis ajustes: UA (http_call usa o USER_AGENT do app; gofile pode exigir UA de
navegador), e pasta "choose" quando a pasta tem vários arquivos (hoje pega o primeiro link).

## 30. Gofile headless abandonado -> fica no OrbisWeb (0.15.75, 09/12)
A receita do item 29 não funciona mais: debug no console mostrou accounts OK (token pego), mas
/contents = 401 `error-notPremium` mesmo com o wt. Pesquisa confirmou por quê: o gofile (1) matou o wt
estático (`4fd6sg89d7s6`); (2) agora **computa o wt no cliente** = SHA-256 de (UA + idioma + token + janela
de 4h + salt), com o **salt ofuscado em wt.obf.js e rotativo**; (3) e a doc oficial diz que listar pasta
pela API é **só premium**. Ou seja: de-ofuscar JS que muda + salt que rotaciona + rate-limit/premium =
cat-and-mouse insustentável. Decisão do Kelvin: **gofile fica no OrbisWeb-catch** (o navegador calcula o wt
sozinho e lista a pasta -> funciona). Revertido tudo do item 29: removidos gofile()/find_wt/find_val/
copy_quoted/GOFILE_BUF e o debug; `resolve_link`/`probe` voltaram a `const http_opts_t*`. resolve.c de volta
ao estado estável (mediafire/drive/dropbox/github/pixeldrain + scan genérico). Outros hosts (buzzheavier/
datanodes/akirabox) ficaram pra depois, a pedido do Kelvin.

## 31. Buzzheavier headless (0.15.76, 09/12)
Método (estável, sem token rotativo): GET `https://buzzheavier.com/{id}/download` com header `HX-Request: true`
(é o que o botão htmx faz) -> a resposta traz o header `Hx-Redirect` com o link direto do arquivo (às vezes
relativo, às vezes noutro subdomínio). Implementação: `sent_t` ganhou um header extra (xname/xval) nos dois
builds (sceHttp e raw/own-TLS); nova `http_get_header()` (GET sem redirect, devolve um header da resposta);
`resolve.c`: `resolve_buzzheavier_api()` (pura, testada: buzzheavier.com e bzzhr.co, rejeita /f/ pasta, home,
lookalike) + `buzzheavier()` no `resolve_link`. Testado no host com servidor falso (header vai, Hx-Redirect volta
e resolve o relativo). Falta confirmar no console com https://buzzheavier.com/k74db6a8bkj2.

## 32. Buzzheavier em PAUSA (0.15.77, 09/12)
No console (0.15.76): o Hx-Redirect veio, mas apontava pro próprio buzzheavier.com e o GET dele deu 403.
0.15.77 (enviado só como daemon) passou a mandar Referer = página do arquivo e a logar o caminho do Hx-Redirect
(`resolve: buzzheavier HTTP n, Hx-Redirect ...`), mas não chegou a ser testado. Kelvin pediu pausa nessa
estratégia. Código fica no resolve.c; pra retomar: testar o link https://buzzheavier.com/k74db6a8bkj2 e ler essa
linha do log. Hipóteses do 403: Cloudflare, ou o Hx-Redirect devolvendo uma página e não o CDN (ts.buzzheavier.com).
Pkg instalado no console continua o 0.15.72; um restart volta pro daemon dele.

## 33. Preparação pra compartilhar -- grupo 1 (0.15.78, 09/12)
Kelvin quer compartilhar o app; o catch depende do OrbisWeb (GPL-2.0, iHaiDeeZ). Não redistribuímos nada
dele (só lançamos WISP00001 e lemos memória), então sem problema de licença -- só indicar o link e creditar.
- **OrbisWeb ausente:** antes, sem ele o launch falhava só no log e o catch esperava 240 s calado. Agora
  `orbisweb_missing()` (daemon: `stat("/user/app/WISP00001")` == ENOENT; pasta ilegível conta como
  instalado) -> `end_locked(C_FAILED, "no_orbisweb")` na hora. UI: chave nova `catch_failed_no_orbisweb`
  (en+pt) com o link das releases. Host build: env `PS4DM_NO_ORBISWEB` simula. A confirmar no console.
- **Buzzheavier fora da rota:** com ele ligado, um link buzzheavier resolvia pra um link que dá 403 (falha),
  em vez de cair no catch do OrbisWeb como antes. Agora `buzzheavier()` e o branch no `resolve_link` só
  compilam com `-DPS4DM_BUZZHEAVIER`. `resolve_buzzheavier_api` e o `http_get_header` continuam (testados).
- **README:** seção nova "Requisitos" (GoldHEN + PayLoader 9090, firmware testada só 13.02/13.04 no Pro,
  OrbisWeb opcional com link); "O que já funciona" ganhou catch e aba Instalar PKG, e Dropbox/GitHub;
  tirados os trechos falsos ("não há captura de link", "Instalar PKG removido"); crédito do OrbisWeb.

## 34. Buzzheavier DESCARTADO (09/12)
Decisão do Kelvin: buzzheavier era só teste e foi descartado pela dificuldade (403 no link do Hx-Redirect,
item 32). Código removido por completo (restaurados http.c/http.h/resolve.c/resolve.h/test_resolve.c de
antes do item 31): saíram `buzzheavier()`, `resolve_buzzheavier_api`, `http_get_header` e o header extra
(xname/xval) do `sent_t`. test_resolve volta a 35 checks, 0 falhas. Links buzzheavier seguem o caminho
normal (página -> catch no OrbisWeb). Não vai no README. O pkg 0.15.78 já tinha ele desligado (#ifdef),
então o comportamento é o mesmo; a próxima versão sai com o código limpo.

## 35. "Baixar -> extrair -> instalar" num toque (0.15.80, 09/12)
Pedido do Kelvin (grupo 2 da lista de ideias). Tudo roda no daemon; nada novo de SCE -- reusa extract_start
e pkg_install_apply_json (BGFT, item 11).
- **Página:** checkbox "Ao terminar: extrair e instalar" no card de novo download; marcado, mostra senha do
  compactado (opcional) e "Apagar o compactado depois de extrair". O item na lista mostra "Ao terminar:
  extrair e instalar.". POST /api/downloads ganhou `after`, `after_pw`, `after_del`.
- **dl.c:** campos `after`/`after_del` (salvos no queue.json, aparecem no /api/state) e `after_pw` (SÓ em
  memória, apagado ao usar -- senha nunca vai pro disco, exceto o instante do comando no inbox, igual ao
  extract relayado). `dl_set_after()` segue o modelo do `dl_set_sha256()` (passivo: dobra no "add" pendente
  ou manda `set_after`). Ao terminar um download marcado, chama `dl_set_done_handler` -> `auto_on_download`.
- **src/auto.c (novo):** fila de passos com `auto_tick()` no loop do daemon (4x/s):
  - `.pkg` -> passo INSTALL. Compactado (zip/7z/rar/tar/gz/xz, partes .partN.rar/.7z.001/.z01) -> passo
    EXTRACT, um por arquivo (`auto_set_key` junta as partes). Espera `dl_busy_path(pasta)` == 0 (as outras
    partes terminarem) e nenhum job de arquivo; extrai em subpasta nova ao lado.
  - Fim da extração: `extract_set_done_hook` (novo, em todos os caminhos de saída do job) ->
    `auto_on_extracted` varre a pasta (4 níveis) e enfileira os .pkg.
  - INSTALL: um por vez (espera `pkg_install_busy`), ordenado por CATEGORY do param.sfo: gd (jogo) < gp
    (update) < ac (DLC). `pkg_read_meta` virou pública (pkg.c agora também no daemon).
  - **Trava:** nunca instala o title id do próprio app (BREW00084) -- avisa pra usar o Package Installer.
  - Limites: a fila de passos é só em memória (reiniciar o daemon no meio perde os passos pendentes); a
    ordem jogo->update->DLC só vale para PKGs que esperam juntos (ex.: os de dentro de um compactado).
- **Testes:** tests/test_auto.c (30 checks): nomes/partes, ordem gd<gp<ac com PKGs falsos (CNT+SFO), trava
  do próprio app, PKG inválido ignorado. A confirmar no console: um .pkg pequeno com a opção, e um zip/rar
  com um pkg dentro.

## 36. Textos corrigidos na página (0.15.81, 11/12)
Achados ao escrever o guia de uso (ps4dm-docs/PS4DM-guia-de-uso.md, pros vídeos):
- `catch_failed_nothing` dizia "2 minutos"; o catch espera WATCH_MS = 240 s -> "4 minutos" (en+pt).
- O aviso de apagar dizia sempre "O PS4 não tem lixeira", mas a lixeira existe e vem ligada por padrão.
  Agora `deleteText(paths)` escolhe: lixeira ligada -> "Mover para a lixeira?" (somem em 7 dias); desligada,
  ou apagando dentro de `.ps4dm-trash` -> "Apagar de vez?". Chaves novas confirm_trash_t/confirm_trash.

## 37. Checkboxes viram chavinhas liga/desliga (0.15.82, 11/12)
Pedido do Kelvin (estética). Só CSS em web/index.html: `input[type=checkbox]` com `appearance: none` virou
um switch 40x22 (trilho cinza -> ciano ligado, bolinha desliza 18px), com foco visível, estado desativado
e sem animação em prefers-reduced-motion. Vale pros 7 lugares (TorBox, extrair e instalar, apagar
compactado, selecionar tudo, arquivos do TorBox, opções da extração, seleção na aba Arquivos). JS intacto.
Prévia: Downloads/ps4dm-docs/previa-chavinhas.html.
Ajuste (sugestão do Kelvin): seleção de itens volta a ser caixinha -- "Selecionar tudo", a seleção de cada
arquivo na aba Arquivos e a lista de arquivos do TorBox levam `class="box"` e ficam checkbox (20px, ciano).
Regra: chavinha liga/desliga um comportamento; caixinha escolhe itens de uma lista. O CSS do switch vale só
pra `input[type=checkbox]:not(.box)`.

## 38. TorBox como saída pros sites que bloqueiam o link direto (0.15.83, 11/12)

Pesquisa: o que existe pra vencer GoFile, VikingFile, BuzzHeavier, DataNodes e AkiraBox.
- Resolvedores "só HTTP" (ex.: direct-stream-ps5, MIT) só leem HTML com regex; nos sites difíceis eles mesmos
  mandam resolver no navegador (Turnstile, contador, Cloudflare). Mesmo beco do gofile/buzzheavier.
- JDownloader precisa de PC ligado; resolvedor de captcha está fora (burla proteção de propósito).
- Debrid é o caminho: a lista pública do TorBox (`GET /v1/api/webdl/hosters`, 171 sites) dá ativos GoFile,
  VikingFile, BuzzHeavier, DataNodes, AkiraBox, 1fichier, Mega, Kraken, MediaFire, Pixeldrain, Qiwi, Send
  (Send só 5 links/dia; Rapidgator fora). Kelvin tem o plano Essential (API + web downloads).
Feito:
- `tb_hosts_json()` + `GET /api/torbox/hosts`: domínios ativos do TorBox, buscados em segundo plano no máximo 1x
  por dia (nova tentativa após 10 min se falhar).
- `tb_canonical_link()`: espelhos do VikingFile (vik1ngf1le.online, vikingf1le.site ...) vão como vikingfile.com
  (mesmo caminho), porque o TorBox só conhece os domínios dele. Aplicado em `tb_add`.
- Página: com chave salva e link de um site que o TorBox aceita, "Usar o TorBox" já vem marcado (aviso
  `tb_auto`; dá pra desmarcar). Download que falhou como "página" de site aceito ganha o botão
  "Baixar pelo TorBox" (manda ao TorBox na mesma pasta e tira o download falho da lista); OrbisWeb fica atrás.
- Testes: 6 checks de espelho em test_torbox. Não testado no console ainda.
Correção (0.15.84): no console a lista veio "unexpected answer". `call()` mandava `Authorization: ` vazio
quando não havia chave e o TorBox responde 401 a isso. Agora sem chave não vai o cabeçalho (vale também pro
`requestdl` do link final, que leva a chave em `token=`), e a lista de sites vai com a chave salva.
Correção de verdade (0.15.85), achada no log do console: (1) o TorBox responde com `Transfer-Encoding:
chunked` e o cliente HTTP próprio (o do PS4) não desfazia isso, então o JSON chegava com os tamanhos dos
pedaços no meio ("12aeb\r\n{...") -- a lista de sites e possivelmente outras respostas do TorBox falhavam.
Novo `http_dechunk()` no `http_call` (fora do libSceHttp, que já faz isso), 4 checks em test_parse.
(2) `createwebdownload` caiu com "connection closed" após 10 s: o TorBox consulta o site antes de responder e
o socket tinha 10 s de espera. `http_call` agora espera até 60 s (`sent_t.wait_s`); downloads seguem com 10 s.
O cabeçalho Authorization vazio do 0.15.84 não era a causa (http_call já o omitia).

## 39. Resolvedor do Rootz (0.15.86, 11/12)

Rootz não está no TorBox. Lendo a página e o JS dela (sem baixar arquivo de terceiros): `/d/<id>` traz no HTML
o `shortId` e um `pageToken`; `GET /api/files/download-by-short?shortId=<id>` com `X-Page-Token` dá `fileId`,
`waitSeconds`, `cooldownRemaining`, `passwordProtected`, `downloadAllowed`; o clique abre
`/api/files/proxy-download/<fileId>`, que leva ao link assinado do Cloudflare R2 (24 h). Senha:
`POST /api/files/verify-download` dá um token (`?download_token=`) -- não feito, o app avisa "the file has a password".
Feito: `resolve_rootz_token`, `resolve_rootz_answer`, `rootz()` em resolve.c (espera o waitSeconds, no máximo 90 s).
`http_opts_t` ganhou `xname/xval`: um cabeçalho a mais só pro site do próprio link. `http_chunked()` +
`read_body()` em resolve.c: páginas lidas pelo resolvedor (MediaFire, busca na página, Rootz) agora desfazem o chunked.
Há um script anti-robô ofuscado na página: se o servidor exigir, cai no erro de "página" e o OrbisWeb segue de plano B.
Testes: 9 checks em test_resolve. Envio anônimo no Rootz exige conta (401 LOGIN_REQUIRED). Não testado no console.
Rootz testado no console (0.15.86): /d/<id> -> R2, 998 MB a 17,8 MB/s. Fluxo combinado com o Kelvin: ele manda o link
antes e depois dos cliques; eu leio a página/JS e faço o resolvedor; ele testa e manda o log.

## 40. Resolvedor do AkiraBox (0.15.87, 11/12)

A página `akirabox.to/<id>/file` guarda o id num cookie (`dl_file_id`) e troca o endereço pra `/downloads` -- por
isso o link "antes" que o Kelvin copia é /downloads, sem id (o app avisa no log: cole o link /<id>/file).
Fluxo: `GET /api/limits` -> `current.downloadWaitingTime` (3 s por padrão) e `downloadCaptcha`; espera;
`POST /api/files/<id>/download` com `{}` -> `{url:"https://download.akirabox.com/...?access=..."}` ou `{captcha:true}`.
Feito: `resolve_akirabox_id/_answer`, `akirabox()` em resolve.c; `http_call_from()` (http_call com Referer).
Página: `ownResolves()` -- AkiraBox, Rootz, MediaFire, Drive, Dropbox, GitHub não ligam o TorBox sozinhos (o TorBox
falhou com AkiraBox; o botão "Baixar pelo TorBox" continua pra falha). tb_add loga "sending a link of <host/path>".
Testes: 9 checks em test_resolve (53 no total).
Aviso na página (0.15.88): colar `akirabox.to/downloads` mostra na hora, embaixo do campo, que esse link não tem o arquivo e como copiar o link compartilhado (`akira_downloads`).

## 41. Resolvedor do 1fichier (0.15.89, 11/12)

Página `1fichier.com/?<id>` (form `f1`, contador JS `var ct = 60`); depois do contador o botão faz POST do form
pro mesmo endereço. Testado com o nosso arquivo de teste: sem cookie e com corpo vazio (caixas desmarcadas) a
resposta traz `https://a-N.1fichier.com/c...` (com `dl_no_ssl` viria http, com `dlinline` viria `?inline`).
Mandar antes do tempo: "You must wait N minutes" (intervalo entre downloads grátis por IP).
Feito: `resolve_1fichier_counter/_answer`, `fichier()`: espera o contador (máx. 120 s), POST vazio, pega o link;
se pedir até 5 min entre downloads, espera e tenta mais uma vez; senha -> avisa no log.
Bug achado no caminho: o cliente próprio falhava ("send failed") num POST com corpo de 0 bytes; corrigido.
Rodado de verdade no PC contra o nosso arquivo: link obtido. 1fichier grátis é mais lento; com chave, o TorBox
continua marcado sozinho pro 1fichier (mais rápido, sem espera). 8 checks novos (61 em test_resolve).
Correção (0.15.90), achada no teste do console: o link do Kelvin tinha `&af=2899507` (código de afiliado) e com
isso o 1fichier mostra a página inicial (6330 bytes, sem o form) -- o app esperava 60 s e não achava link.
Agora `resolve_1fichier_url()` usa só `https://1fichier.com/?<id>`, e sem o form `f1` o app desiste na hora
(dizendo se é espera entre downloads ou arquivo apagado). Ranoz.gg: NXDOMAIN nos DNS públicos (fora do ar).
Filecrypt: protetor de links com captcha -- não burlamos; TorBox aceita só pastas sem captcha.

## 42. TLS próprio ganha ECDHE P-256 (0.15.91, 11/12)

Teste do 1fichier no console (0.15.90): o resolvedor funcionou (link `a-34.1fichier.com` depois de 60 s), mas o
download falhou com "the server key exchange is not X25519": o servidor de download do 1fichier só aceita a curva
P-256 (openssl s_client: X25519 e P-384 dão handshake failure). O TLS próprio (o do PS4) só fazia X25519.
Feito: `x509_p256_ecdh()` em x509.c (escada de Montgomery sobre a aritmética P-256 que já validava ECDSA; o ponto do
servidor é checado na curva; escalar 0 ou >= n recusado); tls.c aceita no ServerKeyExchange X25519 (32 bytes) ou
P-256 (65 bytes, 0x04 x y), confere a assinatura sobre os parâmetros de qualquer tamanho e manda a chave de 65 bytes.
Conferido: vetor gerado com OpenSSL (pub e segredo iguais) -- 3 checks em test_x509; handshake real do TLS próprio no
modo estrito com a-34.1fichier.com (P-256), api.torbox.app e google.com (X25519).
Teste no console (0.15.91): o P-256 funcionou (a-34.1fichier.com respondeu 206, 2,17 GB), mas as 4 conexões
levaram HTTP 410: o link grátis do 1fichier vale um pedido só, e a sondagem (Range 0-0) já o gastou.

## 43. Links de um pedido só (0.15.92, 11/12)

`resolve_link_info()` + `resolve_info_t {one_shot, name}`: o 1fichier marca o link como de um pedido e dá o
nome do arquivo da página (`<span class="tier-name">`, entidades desfeitas). Em dl.c, `probe()` não faz pedido pra
esses links (finge "arquivo, tamanho desconhecido, sem ranges"); o download vira 1 conexão, 1 GET do arquivo
inteiro; o worker pega o tamanho do Content-Length; `refresh_link` aceita o link novo sem tamanho. Log:
"is a link for one request: not asked before, one connection". 3 checks novos (nome) em test_resolve.
Não deu pra baixar de ponta a ponta no PC: o 1fichier pede 57 min entre downloads grátis pro nosso IP
(o mesmo do PS4) depois dos testes do dia.

## 44. MEGA nativo, decifrando enquanto baixa (0.15.93, 11/12)

"destravar" do Kelvin: mega.nz/file/<id>#<chave> -> `blob:https://mega.nz/...` (o blob só existe no navegador: o
MEGA guarda o arquivo cifrado e o navegador decifra). Fluxo: `POST https://g.api.mega.co.nz/cs?id=N` com
`[{"a":"g","g":1,"ssl":2,"p":"<id>"}]` -> `{g: link do arquivo cifrado, s: tamanho, at: atributos}` ou um número
de erro (-9 não existe, -16 derrubado, -17/-18 limite/ocupado). Chave do link: 32 bytes base64url; AES = metades
xor; nonce = bytes 16..23; arquivo em AES-128-CTR (contador = nonce || bloco big-endian); nome em `at`, AES-CBC IV
zero, "MEGA{"n":...}".
Feito: crypt.c `aes_ctr_init/aes_ctr_xor` com T-tables (164 MB/s no PC; a versão byte a byte dava 21 MB/s, pouco
pro PS4); resolve.c `mega()` + `resolve_mega_link/_key/_name/_answer` (link novo e antigo #!id!key);
`resolve_info_t` ganhou `aes_ctr`, `key`, `nonce`; dl.c guarda o AES no dl_t e decifra cada pedaço na posição dele
antes de gravar (então 4 conexões e retomar funcionam). Página: mega.nz em `ownResolves()` (não liga o TorBox).
Testes: 12 checks (link, chave, nome decifrado com atributos feitos no openssl, respostas, CTR contra openssl,
em pedaços). Não testado no console. Pasta (mega.nz/folder) ainda não.

## 45. Google Drive: aviso de vírus e cota (0.15.94, 11/12)

"destravar" do Kelvin: drive.google.com/file/d/<id>/view -> drive.usercontent.google.com/download?id=..&export=download
&confirm=t&uuid=..&at=... A reescrita antiga já dava esse link (sem uuid/at). Faltava a página que o Google devolve em
arquivos grandes ("não foi possível verificar vírus"): `resolve_drive_form` lê o `<form id="download-form">` e monta o
link do botão com os campos escondidos (id, export, confirm, uuid, at); `resolve_from_page` tenta isso antes da busca
genérica. Também diz no log quando é a página de cota excedida ou de login (arquivo não público). 2 checks novos.

## 46. FileKeeper (0.15.95, 11/12)

"destravar" do Kelvin: o link "antes" aparecia como filekeeper.net/download (é o destino do redirecionamento; sozinho
dá 404). Com o HTML da página que ele colou: link de compartilhamento `filekeeper.net/<código 12>/<nome>` -> 302 para
/download + cookie `file_code=<código>` -> página com `<div id="download-countdown" data-countdown="5" data-code
data-rand data-referer data-method data-has-password data-has-captcha>` -> o botão posta na própria página
`op=download2&id&rand&referer&method_free=Free download&down_direct=1` -> 302 para edgeNN.fetchio.cc/f/...
Feito: http.c `http_call_ex` (cookie, lê Location e o 1º Set-Cookie, sem seguir redirecionamento);
resolve.c `filekeeper()` + `resolve_filekeeper_page` (espera limitada a 30 s; senha/captcha avisam no log; se a
resposta não vier como 302 procura o link no corpo). Etapas 1-2 testadas daqui com o cliente/TLS próprio (302 +
cookie + página lida); o POST final não foi chamado daqui (arquivo de terceiros) — fica pro teste no console.
3 checks novos.

## 47. Senha de arquivo, só quando o site pede (0.15.96, 11/12)

Pedido do Kelvin, com a condição de não confundir quem baixa arquivo sem senha: nenhum campo novo na tela principal.
`http_opts_t.pass` (nunca vira cabeçalho; salvo na fila como "pass"); `resolve_info_t.pass` (1 pede, 2 errada);
`dl_t.pass_error` na fila e na API. 1fichier: com `name="pass"` e sem senha para (pass=1); com senha manda `pass=` no
POST e, se a página volta pedindo, pass=2 (e deixa de ser link de uso único). FileKeeper: `data-has-password` ->
campo `password` no POST. Sondagem para logo que o site pede senha. `dl_retry(id, insecure, pass)` + relay
`"pass"` escapado (linhas quebradas recusadas); `POST /api/downloads/<id>/retry {"password":...}`.
Página: só no cartão do download que falhou por senha aparece "🔒 Este arquivo tem senha" + botão "Digitar a senha"
(janela com campo de senha) -> tenta de novo com ela; errada -> "A senha está errada". Rootz ainda não (não sei o
pedido de senha dele). 3 checks novos (relay com senha, escape, recusa de quebra de linha).

## 48. 1fichier com senha confirmado; nome do arquivo em link de uso único (0.15.97, 11/12)

Console: senha certa (SuperPSX) aceita, link a-3.1fichier.com, 1 conexão, uso único OK — mas o arquivo saiu como
"c1290405394": a página com senha não tem `tier-name`. Agora o worker guarda o nome do Content-Disposition da
própria resposta (`dl_t.late_name`, log "the server names the file ...") e o arquivo pronto recebe esse nome (o .part
fica com o nome antigo até o fim; se o rename final falhar, volta o nome antigo). 1fichier grátis: 0,45 MB/s, 1
conexão (limite do site); Kelvin pausou/removeu. Não mandar daemon novo com download de uso único rodando (perde o link).

## 49. "Extrair e instalar" também pelo TorBox (0.15.98, 11/12)

Console: AkiraBox via TorBox (link /<id>/file) baixou 537 MB a 18,7 MB/s, mas não instalou: a marcação só ia no
POST /api/downloads; o POST /api/torbox ignorava. Agora: página manda after/after_pw/after_del também pro TorBox;
web.c chama `tb_set_after(id, del, pw)`; job_t guarda `after_t` (on/del salvos no torbox.json, senha só na memória,
apagada depois de usada); `add_files` chama `dl_set_after` em cada download que o TorBox gera (log "..., marked to
extract and install"). Vale para link de site e magnet.

## 50. Fila em ordem de chegada; AkiraBox liga o TorBox (0.15.99, 11/12)

Pedido do Kelvin: na fila começa sozinho quando o anterior termina; pausado fica pausado até ▶. Isso já era assim
(sched_main inicia ST_QUEUED quando há vaga; ST_PAUSED só volta por dl_resume, inclusive depois de reiniciar) — no
console estava "Downloads ao mesmo tempo" = 3, por isso não esperavam. Corrigido: o agendador pegava o 1º slot livre
de g_dl[], e um download novo num slot reaproveitado passava na frente de um antigo; agora pega o menor id na fila.
AkiraBox: nosso resolvedor recebeu captcha (HTTP 403) no console, pelo TorBox baixou; saiu de `ownResolves()`, então
a chavinha do TorBox liga sozinha para akirabox.

## 51. Troca automática para o TorBox (0.16.0, 11/12)

O TorBox roda no app (tb_init só no main.c), então o vigia fica lá: `fallback_tick()` no worker do torbox.c, a cada
5 s, olha `dl_snapshot()` (no app passivo é o espelho do queue.json). Passa para o TorBox, se `tb_takes(url)` (lista
/webdl/hosters; -1 enquanto ela não chegou, aí tenta depois):
- download que falhou como página (`page_error`, sem senha e sem erro de certificado): captcha, espera, bloqueio;
- download rodando há 90 s com média < 1 MB/s, > 150 MB faltando e previsão > 15 min (média medida pelo próprio
  vigia desde que o viu rodando).
Faz `tb_add(url, dir, conns)`, mantém "extrair e instalar" (`tb_set_after`, a senha do arquivo compactado não é
guardada na fila, então não vai junto), `dl_remove` do download antigo, log "torbox: dl N ...: handed to TorBox".
Cada download é olhado uma vez só (anel de 64 ids). Configuração `tb_fallback` (padrão ligado), caixinha em Opções
que só aparece com chave do TorBox. Funciona enquanto o app está aberto.

## 52. Vários links de uma vez (0.16.1, 11/12)

Página: o campo aceita vários links (um por linha ou separados por espaço; um comando curl continua sendo um só);
`readLinks()` confere que cada um começa com http(s):// ou magnet:; aviso "N links: cada um vira um download, nesta
ordem…"; campo cresce até 6 linhas. Cada link vira um download com a mesma pasta, conexões e "extrair e instalar";
com a chavinha do TorBox ligada vão pro TorBox os que ele aceita, o resto direto (um link só segue a chavinha como
antes); SHA-256 só com um link; links que falharem ficam no campo. Extração: o auto.c já juntava as partes pela
chave do nome e esperava a pasta; agora espera também partes pausadas (`dl_waiting_path`, o gerenciador de
arquivos continua usando `dl_busy_path`). 3 checks novos.

## 53. Resolvedor genérico do XFileSharing (0.16.2, 11/12)

Muitos sites de arquivos rodam o mesmo script (XFileSharing Pro). Quando a sondagem recebe uma página e ela tem um
formulário com `op=download1` ou `op=download2`, `resolve_from_page` segue os formulários (até 3 rodadas): manda os
campos do formulário (`resolve_xfs_form`: só o botão grátis, sem method_premium, caixinhas só se marcadas, senha do
arquivo se pedir), espera a contagem da página (`resolve_xfs_wait`: id="countdown", class="seconds", var countdown,
data-countdown; máx. 90 s), e no fim pega o 302 ou o link da página (`resolve_xfs_link`: id="direct_link", link com o
fname, ou um link de arquivo). Captcha (reCAPTCHA, hCaptcha, Turnstile, o "code" do próprio XFS) para e manda usar
"Abrir a página aqui". Senha pedida/errada vira o cartão de senha (probe devolve `rio->pass`). Erro do site
(class="err") vai pro log. Feito com o modelo padrão do XFS (sem página real à mão); 8 checks.

## 54. XFileSharing aprimorado com o que o pyLoad aprendeu (0.16.3, 11/12)

Li a classe-base do XFileSharing do pyLoad (GPLv3, `plugins/base/xfs_downloader.py` e `simple_downloader.py`) e
trouxe as regras (código nosso, não copiado): cookie `lang=english` (mensagens em inglês, que dá pra entender) e o
cookie de sessão do site nas rodadas; até 5 rodadas; redirect com `op=` é outro formulário, não o arquivo; formulário
`F1` sem `op`; `referer` vazio recebe o endereço da página; link também por `file: "..."` (player), caixa "Download
Link" e servidores `/d/<token>/` ou `/files/<n>/<token>/`; contagem também em `countdown_str`. Erros do site
(class="err", `<center><b>`) classificados (`resolve_xfs_problem`): apagado, manutenção, só premium, país/IP,
"countdown pulado"/expirado (tenta de novo), limite grátis com tempo (`resolve_xfs_seconds`: horas/min/s) — até 5 min
o app espera e recomeça uma vez; mais que isso, diz no log. 10 checks novos.

## 55. VikingFile pede captcha; a troca pro TorBox não disparou no console (0.16.4, 11/12)

Log: o espelho vik1ngf1le.online abre página com Cloudflare Turnstile (sem resolvedor, sem contornar). O dl 65 (o
mesmo arquivo pelo TorBox, marcado à mão) baixou a 17 MB/s. Mas os dl 63/64/66 (página) não foram trocados sozinhos.
Reproduzido no PC com a fila do console, ativo e passivo: a troca acontece. Diferença suspeita: a lista de sites
do TorBox era buscada numa thread de `pthread_create` com a pilha padrão (pequena no PS4 para o TLS); a lista só
chegou 2 min depois e nenhuma decisão saiu. Agora usa `thread_start` (pilha do projeto) e o vigia diz no log se
está ligado, se espera a lista, e quando o site não é aceito.

## 56. Troca pro TorBox funcionando; memória do daemon (0.16.5–0.16.6, 11/12)

0.16.4 no console: a troca automática entregou ao TorBox os dl 56/61/63/64/66 (a thread da lista de sites era o
problema). Mas pegou cartões antigos e mandou 3 vezes o mesmo VikingFile, e os downloads novos ficaram sem memória
("connection N has no memory for its buffer"), e a extração do PES2013.rar (RAR5, janela de 32 MB) falhou com
"out of memory".
- Troca: ao ligar o vigia, o que já tinha falhado fica como está; o mesmo link vai uma vez (anel de 8 links).
- Medição no início do daemon (fica no log): **malloc tem só 4 MB no total, maior bloco 2 MB; mmap dá 1 GB**.
  O malloc vem do processo que hospeda o payload (SceLibcInternal), com limite fixo.
- `src/bigmem.h` (inline, sem dependência de link): `big_alloc`/`big_free`, de 64 KB pra cima direto do mmap
  (cabeçalho de 32 bytes guarda tamanho e origem), malloc como reserva. Usado em: buffer de cada conexão (1 MB),
  SHA (1 MB), cópia do gerenciador (1 MB), buffer de cabeçalhos HTTP (64 KB), páginas dos resolvedores (2 MB),
  respostas do TorBox, janelas do RAR5 e do LZMA, buffer de filtros do RAR (4 MB), delta, cabeçalhos do RAR (2 MB),
  read-ahead da extração.
- Sem memória pra nenhuma conexão: o download espera (10 s por vez, até 30 min) em vez de falhar como
  "server stopped sending", e não pede o link de novo ao site.
- Nota: `cut.tar.gz` do arc_e2e é intermitente no PC: o tamanho lido no fim do gzip cortado é aleatório e às vezes
  passa do tmpfs de 1,9 GB ("not enough space" em vez de "damaged"). Pré-existente.

## 57. RAR5: filtro entregue cru numa fronteira de bloco (0.16.7, 11/12)

0.16.6 no console: memória resolvida (Blur.exe passou), mas `Blur/img/dt00_e.img` (680 MB, -m3 -md=32m) saiu com
checksum errado. Copiei o RAR do console pro PC: o UnRAR do WinRAR testa "Tudo OK"; o nosso errava 28.772 bytes a
partir de 517.996.544 (exatos 494 MiB) — um filtro DELTA (áudio 16 bits) começando onde a saída parou. Em `r5_read`,
quando `emitted == f->start` mas o bloco do filtro ainda não estava todo decodificado, `need` era marcado e `limit`
ficava em `d->total`: os bytes saíam crus e o filtro era descartado como "já passado". Agora `limit = d->emitted`
nesse caso. Conferido no PC: dt00_e.img idêntico byte a byte ao do WinRAR; os 39 arquivos (6,24 GB) com checksum
certo.

## 58. Documentação para usuários (11/12)

README.md reescrito para a 0.16.7 (o anterior dizia que o TorBox só fora testado contra um servidor falso, não citava
fila, vários links, senha, troca automática, resolvedores novos). Novo `docs/GUIA.md` (21 seções, do GoldHEN à
solução de problemas, com os nomes exatos dos botões tirados do i18n pt) e `docs/ROTEIROS-VIDEO.md` (8 vídeos, cena a
cena: tela, narração, texto na tela, prompts para IA; exemplos só com o OrbisWeb e arquivos de teste). Conferido no
código: o limite de velocidade fica no card Novo download; a extração que não renomeia deixa `<nome>.extracting`
na pasta de destino.

## 59. 0.16.8–0.16.12 feitas em outro ambiente; o que chegou aqui (14/12)
Relatório `RELATORIO-COMPLETO-0.16.12.md` (Documents do Kelvin). Conferido contra este repositório:
- 0.16.8–0.16.10 (HTTPS ligado por padrão, log `downloads(passive)`, leitura do disco em thread própria, tempo
  restante com janela de 30/60 s, `fs_job_recent()`/`jobWatch`, `umask(0)` no daemon): presentes.
- 0.16.11 (`ui.c`: GB decimal na TV, "Fique na mesma rede"): **não estava aqui**; veio do
  `ps4dm-0.16.11-completo.zip` e foi aplicada.
- 0.16.12 (apagar/mover/copiar pelo daemon): **o código nunca chegou aqui**. O `PS4DM-0.16.12.pkg` desta
  pasta é o código da 0.16.10 com o número trocado. Refeito na 0.16.13 (item 60).

## 60. Apagar, mover, copiar, renomear e criar pasta pelo daemon (0.16.13–0.16.14, 14/12)
O app é sandbox e recebe `Permission denied` em arquivos de outros programas (log da 0.16.8:
`/data/rpcs3/games/*.iso`). Com o daemon vivo (modo passivo), `/api/fs/delete` e `/api/fs/paste` viram o
comando `{"cmd":"fileop","op":...,"tag":N,"to":...,"paths":[...]}` no `inbox`. O daemon roda com as mesmas
regras do app: `fs_resolve` (realpath dentro das raízes `/data`, `/mnt/usbN`, `/mnt/extN`), nunca a raiz em si,
nunca arquivo em uso por download/instalação (`busy`); a lixeira vale igual. Recusa vira job `failed` com o
mesmo número (`fs_job_refused`), para a página mostrar o motivo. Com outro job rodando, o comando espera.
- `tag` = número do job; sai como `"id"` no `fsjob.json`. A página (`watchJob`) espera o job com esse id e não
  confunde com o resultado de um job antigo; desiste em 2 min se o daemon não pegar.
- Renomear e criar pasta: também pelo daemon (comando `fsop`, 0.16.14). São instantâneos: o app espera a
  resposta em `fsop.json` (mesmo `tag`, até 8 s) e devolve à página na hora. Bônus: o `fs_rename` no daemon
  avisa a fila (`path_changed`) quando a pasta de um download é renomeada, o que o app passivo não fazia.
- Segurança: o `inbox` aceita comando de qualquer processo que escreva em `/data/ps4dm/inbox`; com isso, apagar
  dentro das raízes fica possível para quem já escreve em `/data`. Fora das raízes, recusado (teste).
- Testes: `test_dl_daemon` (mover, copiar, apagar, recusa fora das raízes com o arquivo intacto),
  `test_dl_passive` (formato do comando). `make test` sem falhas.
- Console (192.168.1.27, cabo): 0.16.15 em `/data/pkg` (0.16.13 e 0.16.14, nunca instaladas, apagadas).

## 61. Discos USB/externos e a rede na TV (0.16.15, 14/12)
**USB/SSD externo aparece mas não abre.** Os discos aparecem porque a lista vem do daemon (`space.json`); quem
abre a pasta é o app, e o `/mnt/usb0` não existe dentro do sandbox dele (`fs_resolve` → `root_mounted` → `stat`
falha → "folder outside the allowed drives"). Com o daemon vivo, o app agora pergunta a ele:
- comando `{"cmd":"ask","what":"list"|"pkglist"|"pkgmeta","tag":N,"path":...}`; o daemon (`ask_apply` em
  `main.c`) responde o JSON da página em `answers/<tag>.json`; o app lê e apaga (espera até 8 s; 20 s na busca
  de PKGs). `/api/fs/list` tenta o app primeiro (o `/data` continua rápido) e só pergunta ao daemon se falhar;
  `/api/pkg/list` pergunta sempre ao daemon (ele vê todos os discos), com a busca do app como reserva.
- baixar **para** o USB: `dl_add` no app aceita uma pasta absoluta que ele não enxerga e deixa o daemon conferir
  (mesmas regras; `..` e caminho relativo continuam recusados). Erro do daemon só vai ao log.
- extrair do/para o USB: o app pula o `extract_check` quando não enxerga os caminhos; uma senha volta como
  `need_password` no job, que a página já trata.
- **Confirmado no console** (daemon 0.16.15, comando deixado à mão no `inbox` por FTP): a lista de `/mnt/usb0`
  (1 TB, exFAT) voltou em < 2 s.
- Pendente: "Enviar arquivos deste aparelho" para o USB ainda é gravado pelo app.

**Rede na TV.** O título do quadro REDE mostra "Cabo" ou "Wi-Fi · <SSID>" à direita (`net_link` em `screen.c`:
`libSceNetCtl.sprx` carregada em tempo de execução, `sceNetCtlGetInfo` DEVICE=1 e SSID=6, a cada 15 s; o log diz
"screen: connected by ..."). No PC, `PS4DM_DEMO_LINK=cable` ou `=<nome>` para ver o quadro. Não testado no console.

## 62. Arquivo apagado continuava na pasta até sair e voltar (0.16.17, 14/12)
Relato do Kelvin na 0.16.16: o apagar funciona, mas o arquivo só some ao reabrir a pasta. Causa: o daemon só
gravava o estado final do job no `fsjob.json` se tivesse visto o job **rodando** numa das olhadas de 1 s; um
apagar de 1 arquivo leva ~3 ms, então o resultado com o `id` nunca chegava e a página (`watchJob`) esperava até
desistir, sem recarregar. Uma recusa (`fs_job_refused`) tinha o mesmo defeito. Agora o laço do daemon grava o
estado sempre que `fs_job_ended_at()` muda, conferindo a cada 250 ms. **Confirmado no console** (daemon
0.16.17, comando à mão no `inbox`): `fsjob.json` com `"id":777001,"state":"done"` 1 s depois, arquivo apagado.
Quadro REDE: `screen: connected by cable` no log da 0.16.16 (libSceNetCtl ligada ao app, item 61).

## 63. Enviar arquivos do PC/celular para o USB (0.16.18, 14/12)
O app não grava em `/mnt/usbN` (fora do sandbox). Com o daemon vivo, `upload_main` (`web.c`) recebe o arquivo em
`/data/ps4dm/uploads/<n>/` (n = número do job), e no fim passa um `fileop move` ao daemon, que copia para o disco e
apaga o original (EXDEV → cópia). A resposta do PUT traz `"daemon":true,"job":n`; a página mostra "enviado; o PS4
está passando para o disco" e acompanha o job (`watchJob`), recarregando a pasta no fim. As pastas temporárias
vazias são removidas no envio seguinte (`rmdir`). Precisa de espaço livre no `/data` do tamanho do arquivo.
Teste no PC (app passivo + daemon falso em Python, "USB" fora das raízes): 3 MB recebidos, `move` com o número
certo, arquivo idêntico no destino. Console: pkg e daemon 0.16.18 enviados; envio ainda não testado lá.

## 64. Download recusado pelo daemon aparece na página (0.16.19, 15/12)
Antes, um `add` repassado que o daemon recusava (pasta fora dos discos permitidos, pasta do USB que sumiu, fila
cheia) só ia para o `daemon.txt`; na página o link sumia como se tivesse sido aceito e nunca aparecia na lista.
Agora o `add` leva um `tag`, o daemon responde em `answers/add-<tag>.json` (`ok`, `id`, `error`) e o
`POST /api/downloads` espera até 4 s (`dl_wait_add_answer`): recusa → HTTP 400 com o motivo, que a página já mostra,
e o link fica na caixa. Sem resposta a tempo continua "pending" como antes. Teste novo em `test_dl_daemon`; teste no
PC (app passivo + daemon falso) devolveu 400 com o motivo. **Console:** daemon 0.16.19 respondeu
`{"tag":888001,"ok":false,"error":"the folder is outside the allowed drives"}` para `/mnt/usb0/claude-nao-existe`.
Falhas *depois* de aceito (ex.: dl 16, 1fichier HTTP 410) já apareciam na lista como "falhou".

## 65. TorBox para o USB (0.16.20, 15/12)
Log da 0.16.19: `POST /api/torbox` com link do MediaFire e pasta `/mnt/usb0` parou em "sending a link" sem
"added": `tb_add` conferia a pasta com `stat` dentro do app (sandbox) e recusava. O TorBox roda só no app, mas os
arquivos prontos entram pela `dl_add`, que já repassa ao daemon; então no modo passivo `tb_add` aceita a pasta
absoluta como escrita (sem relativa nem `/..`), e `add_files` espera a resposta do daemon (`dl_wait_add_answer`):
recusa (USB removido no meio) → erro no job do TorBox. Não testado ponta a ponta no PC (precisaria da chave TorBox).

## 66. Velocidade e tempo restante conferidos e melhorados (0.16.21, 15/12)
Medição no console (dl 18, MediaFire → `/mnt/usb0`, 60 s por fora via FTP): real 3,41 MB/s, app 3,08–3,50;
tempo restante real 504 s, app 502 s. Os cálculos estavam certos. Melhorias: (1) velocidade sobre ~5 s (20 amostras
de 250 ms, antes 8 ≈ 1,75 s), mais estável; (2) unidades decimais em tudo (página `fmtBytes`, TV `fmt_bytes`,
mensagem de espaço da extração), como o espaço livre e a tela do PS4; o limite de velocidade passa a gravar
MB/s × 1e6, e um limite antigo múltiplo de 1048576 continua aparecendo com o mesmo número; (3) Mbps ao lado da
velocidade (página e "Velocidade total" da TV); (4) TV com minutos e segundos abaixo de 10 min ("faltam 1 min 50 s"),
e "feito / tamanho" passou para a direita da linha do nome, que antes ficava cortado. Prévia da TV conferida no PC
com download simulado a 3,3 MB/s. Pkg enviado com dl 19 rodando; daemon enviado só com a fila parada.
Ainda na 0.16.21 (antes de instalada): aba Instalar PKG no celular — título "PKGs no PS4 e nos HDs" ficava uma
palavra por linha (`.row > .grow { min-width: 0 }` deixava encolher); agora `.row > h2.grow { flex: 1 0 auto;
max-width: 100% }` e os botões descem. Lista de PKGs com espaço interno, folga abaixo da dica e caminho quebrando
em qualquer ponto. Conferido no Chrome a 360 px (iframe; o Chrome sem tela do Windows não abre janela < 500 px).

## 67. Extração pelo daemon: barra, senha e falha na página e na TV (0.16.22, 15/12)
Relato do Kelvin: extrair a `part1.rar` do USB não mostrou barra nem pediu senha nem avisou a falha. Causas:
(1) `sendExtract` na página, com `r.daemon`, só mostrava "o PS4 vai extrair" e **parava** de acompanhar;
(2) a extração repassada não levava número, então o `fsjob.json` saía com `"id":0` e um resultado antigo (o
"mover" anterior) podia fechar a espera; (3) se o daemon não conseguia nem começar, nada era gravado e a página
esperava 2 min; (4) a TV (`screen.c`) só mostrava jobs do próprio app. Correções: `dl_relay_extract` leva `tag`
(web.c `next_job_tag`, resposta `"job":n`), `extract_apply_json` passa a `fs_job_next_tag` e, se não começar,
`fs_job_refused("extract", ...)`; `fs_job_begin` grava o tag; página `watchJob(r)` também no modo daemon e trata
`need_password` só se for o job dela; TV lê o `fsjob.json` do daemon (`dl_daemon_job_view`, fica 1 min depois de
terminar). Testes novos (daemon 51, passivo 69). **Console:** daemon 0.16.22 com a `part1.rar` sem senha →
`"code":"need_password","id":999001`.

## 68. O app troca um daemon mais antigo pelo seu (0.16.23, 15/12)
Log do teste da 0.16.22: o daemon 0.16.22 parou entre 01:03 e 01:07 (descanso/reinício do PS4 encerra payloads);
o app 0.16.21, ainda instalado, abriu às 04:07 e carregou o **seu** daemon 0.16.21; o app 0.16.22, instalado logo
depois, viu um daemon vivo e só o usou. O 0.16.21 não grava o número do job (`"id":0`), então a página nova nunca
reconheceu o "precisa de senha". Agora o heartbeat é `"<tempo> <build>"` (leitores antigos usam só o 1º número), e o
app passivo (`maybe_update_daemon`, na partida e a cada ~60 s) envia o daemon embutido quando o que roda é mais
antigo (build menor ou heartbeat sem build) — só sem download rodando/na fila, job de arquivo ou instalação.
Console: daemon 0.16.23 enviado à mão, heartbeat `1797308194 171`.

## 69. PKG no HD externo: aviso no lugar do "Instalar" (0.16.24, 15/12)
O BGFT recusa PKG fora do disco interno (Hajime `0x80f00100`, Madden `0x80990015`, ambos em `/mnt/usb0`);
nenhum instalador aberto pesquisado (ps4-ipi, GullDW, TurboDL, Remote PKG Installer) instala direto do USB —
o ps4-ipi copia para o HD. Kelvin **recusou** copiar para `/data/pkg` antes (exigiria sempre o dobro do espaço).
Então: na aba Instalar PKG, PKG fora de `/data` mostra "instale pelo GoldHEN → Configurações de depuração →
Package Installer" (que instala do USB sem cópia e sem internet) em vez do botão; `installPkg` e o
`/api/fs/install` recusam com a mesma orientação. Instalação por `/data/pkg` (app ou Package Installer) pausa se a
rede cair — comportamento do PS4. Obs.: o daemon parou entre 01:47 e 01:50 logo após a recusa do Madden; o app o
recarregou às 04:50. Causa não confirmada — observar.

## 70. Menus do PS4 lentos com o app aberto: guarda para não voltar (0.16.25, 15/12)
Relatado nos relatórios da outra conta (0.16.6–0.16.12, prioridade alta). O que já estava resolvido e foi
conferido no código atual: tamanho do disco lido numa thread própria (`space_refresh_start`, 98 s vistos na 0.16.7),
a tela só lê números em cache (`fs_main_space`) e só redesenha quando algo muda (`memcmp`), log de
`downloads(passive)` só quando muda. Todo o resto da 0.16.11 está no código (diff linha a linha). Ponto que eu tinha
trazido na 0.16.22: `dl_daemon_job_view` lia o `fsjob.json` 2x/s na thread da tela — agora só relê quando
mtime/tamanho mudam. Alarmes novos no log: "screen: reading the state took N ms" acima de 200 ms (antes 3000) e
"screen: drawing one picture took N ms" acima de 150 ms (no máx. 1x/min). **Regra:** nada que bloqueie ou leia disco
repetidamente na thread da tela nem no laço do daemon.

## 71. Ícone e nome do jogo nos PKGs + renomear pelo nome do jogo (0.16.26, 15/12)
Ideia 1 da pesquisa (hippie68/sfo, orbis-pkg). `pkg.c`: na busca de PKGs (`emit_pkg_obj`, roda no daemon quando a aba
abre — nunca na thread da TV), a entrada `0x1200` (icon0.png) é copiada uma vez para `<state>/icons/<fnv64(caminho,
tamanho)>.png` (máx. 1 MB, só se começar com a assinatura PNG; sem ícone/criptografado → arquivo vazio, para não ler de
novo). O JSON ganha `"icon"`; `GET /api/pkg/icon?f=<16hex>.png` serve só nomes desse formato. Página: ícone 64 px ao lado
do nome; botão "Renomear pelo nome do jogo" → `Nome [TITLEID] vVER.pkg` (caracteres proibidos trocados) via
`/api/fs/rename` (daemon no modo passivo). Testes novos em `test_auto` (4). PC: ícone real do próprio pkg, rename ok.
**Console** (Wi-Fi .80): `ask pkglist` do daemon 0.16.26 → `icon: 111b4879d6a4d2bb.png` (11,9 KB) para o PS4DM.
Também confirmado no log da 0.16.25: `screen: connected by Wi-Fi to TIM 5G` — nome da rede na TV funcionando.

## 72. Download novo sempre no topo; histórico do mais recente ao mais antigo (0.16.27, 15/12)
Relato do Kelvin: com downloads antigos na lista, o novo aparecia em 2º ou 3º lugar. Causa: a página invertia a
ordem das **vagas** da fila (`g_dl[]`), e um download novo ocupa a vaga que um antigo liberou. Agora a página ordena por
`id` decrescente (o número cresce a cada download), a lista do TorBox também, e o histórico por `time` (depois `id`)
decrescente. Na TV, dentro de cada estado (rodando, na fila, pausado, falhou, concluído), também do mais novo ao mais
antigo (`dl_screen_view`). Simulação no PC: vagas [4,2,3] → antes a página mostrava 3,2,4; agora 4,3,2.

## 73. Ícones não apareciam no console; histórico dizia "não encontrado" num PKG do USB (também na 0.16.27, 15/12)
1. **Ícones:** o daemon extraía certo (5 arquivos em `/data/ps4dm/icons`, o do Nine Parchments com 497 KB), mas a página
   usava `<img src>`, que não leva o código da TV (Basic auth) → 401 → imagem escondida. No PC o teste rodou com
   `PS4DM_NO_GUARD`, por isso passou. Agora o ícone vem por `fetch` (que leva o código) → blob. Conferido no PC com
   `PS4DM_TEST_PIN` (sem código 401, com código 200, ícone na tela).
2. **Histórico:** Kelvin renomeou o PKG do Nine Parchments no USB; o daemon atualizou `history.json`, mas o app servia
   a cópia antiga da memória e, sem enxergar o USB (sandbox), marcava "não encontrado". Agora `history_json` relê o
   arquivo quando mtime/tamanho mudam (as próprias gravações são anotadas), e só marca "missing" se a pasta do
   arquivo for visível para quem responde.

## 74. Excluir pelo histórico não tirava o item da tela (0.16.28, 15/12)
Kelvin apagou os 3 RARs do Kung Fu Panda pelo Histórico de downloads: barra verde, arquivo apagado no USB, mas o
item continuava na lista — e ele apertou de novo (5 exclusões, a última de um part1 já apagado). Ao fim de um trabalho
a página só recarregava a pasta aberta (aba Arquivos) ou a lista de PKGs; agora recarrega também o histórico. O daemon
grava o `history.json` durante a exclusão (antes de marcar o trabalho como concluído), e o app relê o arquivo quando
ele muda (item 73). Pacote enviado com um download rodando: o daemon **não** foi trocado à mão (troca automática
pelo app quando a fila ficar livre).
O download 24 (Action Henk) terminou logo depois; com a fila livre o daemon 0.16.28 foi enviado à mão.

## 75. Excluir pelo histórico: /data atualizava, SSD não (0.16.29, 15/12)
Teste do Kelvin (app ainda 0.16.27): apagar pelo histórico funcionou em /data, mas no SSD o item continuou como
concluído. O `history.json` do console estava certo (daemon marcou "deleted"). A página já pedia o histórico a cada
~1 s na aba Downloads; em /data o app via sozinho o arquivo sumir ("missing"), no USB (invisível ao app) dependia de
reler o arquivo — e a releitura por mtime/tamanho (item 73) não aconteceu no console (suspeita: `stat` na sandbox).
Agora `history_json` relê também a cada 3 s, seja qual for o `stat`, e o log diz "history: re-read … changed on disk"
ou "cannot stat … (errno …)" — o próximo log confirma qual dos dois.

## 76. Consolidação 1: app e daemon seguem os arquivos um do outro (0.16.30, 16/12)
Primeiro passo da "consolidação" combinada com o Kelvin. Achado: o daemon lia `settings.json` **só ao iniciar** — limite
de velocidade, downloads simultâneos, horário, lixeira, verificação de certificado e chave do TorBox mudados na página
(gravados pelo app) só chegavam aos downloads depois de reiniciar o daemon. Mesmo problema no "Tirar do histórico"
(o daemon regravava a cópia antiga) e no histórico de extrações (o app mostrava a cópia do início).
Agora `settings.c`, `history.c` e `exhistory.c` guardam uma impressão digital (FNV-64) do conteúdo do arquivo na última
leitura/gravação e relêem quando ela muda (`util.c`: `file_sig`/`buf_sig`). Conteúdo e não `stat`: o `stat` do console
não é confiável (comentário antigo do `file_size_of`), e o log da 0.16.29 confirmou — o histórico mudou com o download
30 e a checagem por mtime/tamanho não acusou nada (nem "re-read" nem "cannot stat"). Histórico/extrações: relidos antes
de toda leitura ou mudança; configurações: daemon a cada ~2 s no laço principal, app a cada `/api/state`. Log:
"settings: re-read (changed by the other process): …" e "history: re-read … written by the other process".
`test_settings` +7 (mudança do outro processo notada uma vez, regravação do mesmo tamanho notada, "esquecer" não volta,
extrações chegam ao app). Daemon 0.16.30 enviado com a fila livre.

## 77. Jogo grande no SSD parado ~10 min no começo (0.16.31, 16/12)
Mortal Kombat 11 (39,9 GB) para /mnt/usb0: 3 MB e velocidade 0 por ~10 min, a pasta do SSD nem listava pelo FTP;
depois andou sozinho a 18,7 MB/s. Não era o limite de velocidade (testado na mesma hora). Conta do espaço livre:
947,8 → 917,9 GB = 29,9 GB = 3/4 do arquivo. As 4 conexões começavam em 0/10/20/30 GB; no exFAT, escrever a 30 GB
obriga o console a zerar tudo antes (valid data length), e nada anda enquanto isso. Em jogos de 4–5 GB passava
despercebido. Agora, em `/mnt/*`, uma conexão nova começa no máximo 64 MB à frente da que ela divide
(`split_ahead`, `acquire_locked`): as conexões andam juntas e o arquivo cresce em ordem. Vagas de segmentos
terminados são reaproveitadas (dividir a cada 64 MB passa de 256); o que nenhum segmento cobre conta como feito.
/data continua dividindo ao meio. Testes: suíte normal e com `PS4DM_SPLIT_AHEAD=1048576`; e2e local de 400 MB em blocos
de 1 MB (centenas de divisões, 32 conexões) idêntico ao original, também pausando no meio e retomando.
Pacote enviado com o MK baixando (17/39,9 GB): daemon não trocado — o app 0.16.31 troca sozinho com a fila livre.

## 78. "App já instalado" no Package Installer (0.16.31 regerada, 16/12)
Relato do Kelvin: o GoldHEN sempre dizia que o app já estava instalado, e ele apagava o app antes de instalar o novo
(os dados em /data/ps4dm sobrevivem). Causa: o `param.sfo` saía sempre com APP_VER/VERSION "1.00" (Makefile do
projeto OpenOrbis) — para o PS4 toda build era a mesma versão. `tools/build-ps4.sh` agora grava 0.MENOR.PATCH como
"MENOR.PATCH" (0.16.31 → "16.31"), sempre crescente enquanto PATCH < 100. Conferido lendo o SFO do pkg:
APP_VER = VERSION = 16.31, mesmo TITLE_ID/CONTENT_ID. A 0.16.31 foi regerada com o mesmo número (ainda não instalada).
A confirmar no console: se 16.31 instala por cima do 1.00 sem apagar; e, principalmente, a próxima (16.32 sobre 16.31).

## 79. Consolidação 2: caixa de comandos; divisão inicial no SSD; README e GUIA (0.16.32, 16/12)
1. **Inbox:** não há tranca possível (o FTP do GoldHEN, sem senha, grava e lê `/data/ps4dm`; uma chave ficaria
   num arquivo que esse FTP lê) e o daemon só age dentro de /data e dos discos externos (`fs_resolve`, nunca o
   disco inteiro). Endurecido: cada comando do app leva `"ts"` (hora); o daemon descarta com log comandos com mais
   de 5 min (o daemon estava parado e um "apagar" pedido então não pode acontecer depois) — exceto os que já esperam
   a vez atrás de outro trabalho; no máximo 16 comandos por passada de 250 ms; arquivo > 256 KB descartado sem ler;
   comando desconhecido vai para o log; senha de comando descartado é apagada da memória. Testes: +4 no
   test_dl_daemon (fresco aplicado, 1000 s descartado, enxurrada de 40 + arquivo de 300 KB consumidos), +1 no
   test_dl_passive (o comando sai com ts).
2. **Divisão inicial no SSD:** a atualização do MK11 (28,4 GB) também parou no começo com o daemon 0.16.31 — a
   correção do item 77 valia só para as divisões feitas durante o download; a inicial ainda criava um segmento por
   conexão espalhado (0/7/14/21 GB). Agora, em disco externo, começa com 1 segmento e as conexões entram pelo
   `acquire_locked`. e2e de 400 MB (blocos de 1 MB): o maior início entre os 32 primeiros pedidos foi 46 MB
   (antes ~390 MB), arquivo idêntico. Excesso enviado pelo servidor a cada divisão: 0,67% (blocos de 16 MB) contra
   2,68% dividindo ao meio. O MK11 Update terminou (1756 s, 15,43 MB/s), daemon 0.16.32 enviado com a fila livre.
3. **README e docs/GUIA.md** atualizados da 0.16.7 para a 0.16.32: SSD/HD externo, ícones e renomear, histórico,
   senha pedida na hora, PKG externo pelo Package Installer, configurações na hora, "Atualizar o app" (apagar antes:
   o instalador diz "already installed"; dados ficam em /data/ps4dm), aviso do FTP/inbox, problemas comuns novos.
   Pacote com APP_VER 16.32 — teste definitivo de instalar por cima da 16.31 a fazer pelo Kelvin.

## 80. PS4 congelado depois do "Abrir a página aqui" recusado (código pronto, vai na 0.16.33, 16/12)
Kelvin tocou num cartão antigo (filecrypt, download 28): o OrbisWeb é lançado na hora (`sceSystemServiceLaunchApp`
devolve "kill/suspend needed": o PS4 pergunta se pode fechar o PS4DM), ele **recusou**; depois os menus ficaram
lentos, o Package Installer ficou em "Aguarde" e por fim o app congelou na tela com o botão PS sem resposta —
só voltou desligando no botão. Logs salvos antes: daemon vivo e sem trabalho, SSD respondendo em 0,06 s, último
registro do app 04:37:40 (o app ficou "no meio do fechamento"). Mudanças: o botão agora pede confirmação e explica
que é para escolher OK na pergunta do PS4 (`openPage`, textos `open_page_t/_text/_yes`); o app não abre mais o
OrbisWeb sozinho quando um link colado vira página (`dl_set_page_opener` removido do main.c — só valia sem daemon).
GUIA: linha nova em "Problemas comuns". Depois do reinício: app e daemon 0.16.32 ok, dados preservados.

## 81. Confirmado: atualizar o app exige apagar antes (16/12)
Teste definitivo: 0.16.32 (APP_VER 16.32) por cima da 0.16.31 (APP_VER 16.31) → o Package Installer ainda diz
"package already installed"; Kelvin apagou e instalou. Conclusão: para pacote completo (categoria gd) com o mesmo
CONTENT_ID, o PS4 recusa qualquer versão — atualizar "por cima" exigiria um pacote de atualização (gp), que o
OpenOrbis não gera. README/GUIA já dizem "apague antes; os dados ficam em /data/ps4dm". O APP_VER real fica (mostra a
versão certa no sistema). Para o futuro aviso de atualização: ou o usuário apaga à mão, ou o daemon (que roda
separado) desinstala e instala com o app fechado — só depois de testar com um pacote de teste, nunca o BREW00084.
Depois do reinício do item 80, os menus voltaram ao normal.

## 82. OrbisWeb removido do projeto (0.16.33, 16/12)

Decisão do Kelvin, depois do travamento do item 80: o "Abrir a página aqui" (a "captura" pelo OrbisWeb) saiu do app.
Motivo: no console deu certo de verdade uma vez (item 26); nos logs recentes só havia falhas ("nothing", "closed");
recusar a pergunta do PS4 para fechar o app travou o console até desligar no botão; e lançar outro app pelo sistema já
tinha o risco do item do 0x80940005. Um travamento desses pesa mais do que o recurso. As saídas para links que abrem
uma página ficam: TorBox (se aceitar o site), a extensão do navegador do PC e colar o link final.

O que saiu:
- `src/catch.c`, `src/catch.h` e `tests/test_catch.c` (cópia guardada fora do projeto, só por precaução);
- no `dl.c`: os comandos `catch`/`catch_pick`/`catch_cancel` da inbox, `dl_relay_catch*` e o `dl_set_page_opener`
  (nada mais abre a página: um link que vira página só falha e o PS4 avisa). A verificação antecipada do link
  (look_main) ficou: a página falha logo, mesmo com outro download rodando, e o TorBox pode pegar;
- no `web.c`: a rota `/api/catch` e o `"catch"` do `/api/state`;
- no daemon: a escrita do `catch.json` (o daemon novo apaga o que tiver sobrado);
- na página: o cartão da captura, o botão "Abrir a página aqui", o selo "página aberta na TV", o aviso de 0.16.32 e
  38 textos; o texto de "Este link abre uma página" agora aponta TorBox, extensão do PC ou link final;
- `UI_CATCH_ADDED`, o mock do `tools/mock_server.py`, as menções no README, no GUIA (a antiga seção 5 saiu e as
  seções foram renumeradas, com as referências conferidas uma a uma) e nos roteiros de vídeo.

Testes: `make test` com 0 falhas; o teste "uma página é aberta uma vez" virou "um link de página falha na hora mesmo
com outro download rodando". Prévia no PC: o cartão de página mostra só Tentar de novo / Novo link / Cancelar.

## 83. Falha do TorBox "not TLS 1.2": o log agora diz o servidor e o motivo (0.16.34, 16/12)

O Kelvin mandou um link do VikingFile para o TorBox. O TorBox aceitou e deixou o arquivo pronto, mas o download a
partir do servidor do TorBox falhou 3 vezes seguidas com "the server's answer was not TLS 1.2", uns 10 ms depois de
"torbox: a file link was given". Não há linha de certificado, então a falha foi no handshake. O servidor do TorBox que
funcionou antes (nexus-268.latm.tb-cdn.cx) aceita, pelo PC, exatamente o que o app oferece (TLS 1.2, ECDHE-ECDSA/RSA
AES-128-GCM, X25519/P-256). Por isso o problema deve estar num outro servidor, e a mensagem genérica escondia qual era
e por quê. Agora:
- `tls.c`: a mensagem diz o motivo real: "the server refused (TLS alert N)", "the server closed the connection", "no
  answer in time", "connection error N", "it answered in plain text (…), not TLS" ou o começo de um registro estranho.
  Conferido no PC com três servidores falsos (alerta 40, "HTTP/" e conexão fechada);
- `torbox.c`: "torbox: a file link was given, on <servidor>". Vai só o nome do servidor; o caminho e a query, que
  levam tokens, nunca entram no log.
`make test` com 0 falhas. Enquanto isso, o mesmo jogo veio por outro espelho (Rootz/Cloudflare R2) a ~19-23 MB/s.

## 84. HTTPS 5x mais rápido: o GCM usava o AES byte a byte (0.16.34, 16/12)

Kelvin: "aqui no PS4 dificilmente passa de 19 MB/s", com internet de 500 Mbit/s (que no PC rende bem mais). Rootz,
TorBox, Zeppla e o update do MK11 paravam todos em 15-19 MB/s, um teto do lado do PS4. Causa: `gcm_core` cifrava o
contador com `aes_enc_block` (byte a byte). As T-tables (`aes_enc_fast`, item da MEGA) só eram usadas no
`aes_ctr_xor`. Medido no PC (i5-3330, 1 núcleo, blocos de 16 KB): GCM 20 MB/s antes, 100 MB/s depois. O Jaguar a
1,6 GHz é bem mais lento por núcleo, e cada conexão decifra na própria thread: 4 conexões davam o teto de ~19.
Mudança: `aes_enc_fast` no laço do contador e `te_init()` no `gcm_init`. `te_init` é idempotente (escreve sempre os
mesmos valores, com flag atômica), como já era para a MEGA. Conferido com os vetores do test_gcm (0 falhas), com
`make test` (0 falhas) e baixando por HTTPS, com o TLS próprio (build OWN_TLS=1), o linux-6.6.tar.xz (140 MB) do
cdn.kernel.org: idêntico ao do curl. Falta medir no console. O GHASH (tabela de 4 bits) é o próximo da fila, se
precisar.

## 85. Tela da TV congelada sem aviso: vigia que diz onde parou (0.16.34, 16/12)

Kelvin: "no canto inferior, ligado há 2 min 10 s... corrige ou tira". O relógio não estava errado: a tela inteira
parou de ser desenhada às ~06:19:25, enquanto a página seguia normal. O log mostra que isso acontece em toda sessão:
"screen: working" (que deveria vir 3 s depois da primeira imagem) veio 1 a 19 minutos depois, e o "screen: still
running" de 10 em 10 minutos nunca apareceu. O laço da tela fica preso num passo, e nenhum aviso existente cobre isso:
"a 500 ms sleep took" e "reading the state took" só são escritos quando o passo termina. Suspeitas: o
`sceVideoOutSubmitFlip` (pode bloquear enquanto o app não está em primeiro plano, ou com a fila de flips cheia), ou
uma leitura do estado (rede, downloads, job, settings).
Feito: `stage()` marca o passo atual ("reading the network", "reading the downloads", "drawing", "showing the picture
(flip)"...). O laço principal do app chama `screen_watch()` a cada 250 ms, que escreve "screen: the picture is stuck:
"<passo>" has taken N s" depois de 30 s (no máximo a cada 2 min) e "screen: going again" quando volta. O relógio
fica: é ele que mostra que a tela parou. Exige o pkg do app (a tela é do app, não do daemon). A correção de verdade
vem depois que o log apontar o passo.

## 86. O relógio do app era o tempo de CPU: CLOCK_MONOTONIC errado no OpenOrbis (0.16.35, 16/12)

Com o vigia do item 85 já instalado, a tela ficou de novo ~5 min sem "screen: working", e o vigia não disse nada. A
explicação que fecha tudo: o `time.h` do OpenOrbis traz os números do Linux (CLOCK_MONOTONIC = 1), mas o kernel do
PS4 é FreeBSD, onde o 1 é CLOCK_VIRTUAL, o tempo de CPU do próprio processo. No app, `now_ms()` só andava enquanto o
app usava o processador. Por isso o "Ligado há" parava em minutos depois de uma hora, os 3 s até o "working" levavam
de 1 a 19 min, a tela (que só redesenha quando algo muda, e o relógio avançava de 5 em 5 "segundos") quase não
atualizava, e o próprio vigia (que mede com o mesmo relógio) ficava cego. Provavelmente também explica esquisitices
de tempo antigas no app (o recurso de 3 s do histórico na 0.16.29, intervalos do TorBox). O daemon (ps4-payload-sdk) não tem o problema:
os tempos dos downloads batem com o relógio de parede (3398 s = 03:23→04:20).
Correção: em `PS4DM_APP`, `now_ms()` usa `sceKernelClockGettime(4)` (CLOCK_MONOTONIC do FreeBSD; a libkernel
exporta a função). O app escreve, 60 s depois de abrir, "main: clock check: X s by the app's clock, Y s by the wall
clock", que devem bater. Os dois `clock_gettime(CLOCK_MONOTONIC)` restantes (settings.c, tls.c) são só semente de
aleatório e não precisam de relógio certo.
Mesmo pacote: a criptografia do item 84 confirmada no console: Fetchio 4,15 GB em 102 s, **38,81 MB/s** (o teto era
~19).

## 87. Confirmado: o daemon instala direto do SSD/USB (16/12)

O Dragon Ball FighterZ base (dl 37, marcado "extrair e instalar") foi baixado em /mnt/usb0 e extraído lá. O
`auto` mandou o pkg (gd, CUSA08992) para o BGFT do daemon, com o caminho /mnt/usb0/... (task 144, rc 0). O update
v1.42 (gp) fez o mesmo (task 146). No FTP: /user/app/CUSA08992/app.pkg com 4.150.984.704 bytes e
/user/patch/CUSA08992/patch.pkg com 3.700.490.240, sem cópia para /data. Ou seja, a recusa de /mnt/usb0 (0x80f00100
/ 0x80990015) era do BGFT do **app** (sandbox). O do daemon (authid do ShellCore) instala do USB. Depois da
estabilização, a dica "use o Package Installer" para PKG no USB pode virar um botão de instalar de verdade (pelo
daemon, pela inbox).

## 88. Botão Instalar para PKG no SSD/HD externo (0.16.36, 16/12)

Correção do item 87: a recusa da 0.16.24 **não** era do app. Os dois casos (Hajime 0x80f00100, Madden 0x80990015)
já passavam pelo BGFT do daemon, o mesmo que instalou o Dragon Ball do /mnt/usb0. A diferença: os dois recusados
eram **updates** (Hajime "(Update)", Madden v1.12), provavelmente sem o jogo base instalado. O DBFZ v1.42 entrou
porque a base tinha entrado antes. Então o USB nunca foi o problema.
A pedido do Kelvin (mesmo na estabilização, para testar):
- `web.c`: `/api/fs/install` aceita também /mnt/usbN/... e /mnt/extN/... (`external_pkg_path`: só as raízes dos
  discos, sem "/../" nem "/./"). Conferido no PC: /mnt/usb0, /mnt/ext1 e /data passam; "../../etc", /mnt/usbX,
  /system e /mnt/sandbox são recusados. O daemon já não tinha trava;
- página: o cartão do PKG externo mostra **Instalar** e a nota "o PS4 instala direto daqui, sem cópia". O espaço
  mostrado (cartão e confirmação) é o do /data, onde o jogo é instalado (antes era o do disco do arquivo). Se falhar,
  "Falha ao instalar (código)" ganha "se for um update, instale antes o jogo base; se ainda recusar, Package
  Installer";
- README e GUIA atualizados.
Mesmo pacote: o relógio do item 86 confirmado no console ("clock check: 59 s by the app's clock, 60 s by the wall
clock").

## 89. Download novo aparecia em segundo na página (0.16.37, 16/12)

Kelvin: "iniciei um download e na fila ele foi para segundo". A TV estava certa (em andamento primeiro). Na página,
a lista ordena por id, do maior para o menor, mas no app passivo um download recém-adicionado tem id provisório
negativo (pending -1, -2...) até o daemon assumir, e por isso caía abaixo do dl 34 (falho, TorBox). Agora o
provisório conta como o mais novo (`1e9 - id`). Entrou na 0.16.37 (pkg e daemon enviados com o console ocioso).

## 90. Botão Instalar do SSD confirmado no console (0.16.36, 16/12)

Kelvin: "o botão instalar pkg funcionou!". Log do daemon: /mnt/usb0/UP9000-SLUS21447_00-...-A0100-V0100.pkg (o Guitar
Hero II PS2toPS4 do dl 40), task 189, rc 0, pela página. O pkg estava na raiz do SSD, então estar na raiz também não
era o motivo das recusas antigas (Hajime e Madden também estavam na raiz): a explicação continua sendo update sem o
jogo base.

## 91. Etapa do TorBox na TV e tempo restante na página (0.16.38, 16/12)

Kelvin: "na TV o progresso do download não está aparecendo" e "no PC o tempo restante também não aparece". Era a
etapa em que o TorBox baixa o arquivo para a nuvem dele (job 17, VikingFile, "waiting"). A TV só mostrava downloads
do PS4, e o cartão do TorBox na página tinha % e velocidade, mas não o tempo.
- `torbox.c`: `tb_screen_view()` devolve os jobs em adding/waiting, do mais novo para o mais antigo. Usa
  `pthread_mutex_trylock`: se a lista estiver ocupada, devolve a última resposta (a TV nunca espera, menu-lag guard);
- `screen.c`: depois dos downloads em andamento vêm as linhas do TorBox (estado 5 "TorBox", 6 "enviando ao
  TorBox"), e depois o resto. Novo passo "reading TorBox" no vigia;
- `ui.c`: barra roxa; velocidade à direita do nome; embaixo "TorBox · 45.0% · 8.00 GB · faltam 2 min 56 s"
  (conferido numa imagem gerada no PC: com o rótulo longo, o tempo era cortado);
- página: "Tempo restante" no cartão do TorBox = (1 - progresso) × tamanho / velocidade.
O pkg 0.16.38 foi para o console com o job 17 ainda esperando. Não mandei o daemon à mão: o app troca o daemon
sozinho quando nada está rodando (`maybe_update_daemon`).

## 92. "Preparando" no lugar de "TorBox" na TV (0.16.39, 16/12)

Kelvin achou que "TorBox" na TV poderia confundir o usuário final e sugeriu "carregando" ou "buffering". Ficou
"Preparando" (buffering lembra vídeo engasgado; carregando parece o próprio download), e "Preparando…" no lugar de
"enviando ao TorBox". Com o rótulo maior, um tempo de mais de uma hora era cortado ("faltam 1 h 2…"). Por isso o
tamanho saiu da linha: ficou "Preparando · 45.0% · faltam 1 h 27 min", e a velocidade continua à direita do nome.
Conferido em imagens geradas no PC, em pt e en. A página continua dizendo que é o TorBox.

## 93. TorBox "alert 40": alguns servidores só aceitam a curva P-384 (0.16.40, 16/12)

Com o log do item 83, a falha apareceu inteira: "torbox: a file link was given, on nexus-082.latm.tb-cdn.cx", e logo
depois "the server refused (TLS alert 40)" (handshake_failure). Testado pelo PC com openssl, curva por curva, no
TLS 1.2: o **nexus-082 só aceita P-384** e o **nexus-268 (o de antes, que funcionou) só aceita P-256**. X25519, P-521
e X448 são recusados pelos dois. O app oferecia X25519 e P-256, então funcionava ou não conforme o servidor que o
TorBox sorteava. Foi o que aconteceu com o Detroit (dl 34) e com o dl 41.
- `x509.c`: `x509_ecdh(256|384, ...)` generaliza o ECDH (a aritmética do P-384 já existia para assinaturas; MAXE 12
  = 384 bits). `x509_p256_ecdh` virou um atalho para ela;
- `tls.c`: ClientHello oferece X25519, P-256 e **P-384** (0x0018), nas duas listas (strict/rest). A ServerKeyExchange
  aceita ponto de 97 bytes. O pre-master tem 48 bytes no P-384 (`pms_len`); `cke`, `spub` e `signed_data` cresceram.
Testes: handshake com o TLS próprio e certificado verificado (ENFORCE): nexus-082 OK (antes: alert 40), nexus-268,
api.torbox.app, cdn.kernel.org, google, github e akirabox OK. `make test` com 0 falhas. Download HTTPS de 140 MB
(linux-6.6.tar.xz, OWN_TLS=1): sha256 igual ao oficial (sha256sums.asc), 41 MB/s no PC. Daemon enviado com o
console ocioso.
Obs.: a cópia do catch.c do item 82 ficava no scratchpad, que foi limpo. Ela não existe mais (o código não faz falta).

## 94. TorBox confirmado no console e próximos itens (16/12, noite)

Com o daemon 0.16.40: dl 42 (part1, nexus-082, o que dava alert 40) 10,63 GB em 300,9 s, **33,70 MB/s** (picos de 48
MB/s). dl 43 (part2, nexus-242) 10,63 GB em 282,2 s, **35,92 MB/s**. Os dois com no máximo 10 conexões (pedidas 32), 0
recusadas. A "preparação" no TorBox levou menos de 1 s (o arquivo já estava na nuvem deles).

Próximos itens (pedido do Kelvin):
1. **Nome "(1)"**: um cartão que falhou com 0 bytes (dl 41) continua segurando o nome, e o download novo do mesmo
   arquivo vira "...part1 (1).rar". Num RAR de várias partes isso quebra a extração (as partes precisam ser
   .part1/.part2/.part3). Corrigir: um cartão falho sem bytes não reserva o nome, ou o nome é liberado ao readicionar.
2. Testes no console: renomear no SSD (tirar o " (1)" da part1 é o teste); extrair o RAR de 3 partes depois disso;
   extração com senha.
3. Reinstalar o app 0.16.40 (o daemon já está na 0.16.40).
4. Observação: o TorBox usou no máximo 10 das 32 conexões pedidas. Ver só se a velocidade importar.
5. Depois da estabilização: aviso de atualização, compartilhamento SMB, GHASH mais rápido (mais velocidade em HTTPS).

## 95. "(1)" no nome: cartão morto não segura mais o nome (0.16.41, 16/12)

Item 1 da lista do item 94. `pick_name()`: se o único dono do nome é um cartão **falho com 0 bytes** (e não há arquivo
nem .part no disco, o que já era conferido antes), o download novo fica com o nome, e o cartão morto é renomeado
para o próximo nome livre ("... (1)"). Ele não tem arquivo nenhum, então isso não custa nada, e se for tentado de
novo não colide. Log: "dl N: took the name X from dl M, which had failed with nothing downloaded (now Y)". Cartões
com bytes baixados, em andamento, na fila ou pausados continuam segurando o nome como antes.
Teste novo em test_dl_local: /blocked (403) chamado "game.part1.rar" falha; o mesmo nome readicionado vira
"game.part1.rar" no disco, e o cartão morto vira "game.part1 (1).rar". 58 verificações, `make test` com 0 falhas.
Pkg e daemon enviados com a fila parada (o job 21 do TorBox estava em "Preparando", no app).

## 96. Senha na extração e renomear no SSD confirmados; barra da extração na TV (0.16.42, 16/12)

Console: o Street Fighter V em 4 partes (TorBox: part3 40,69 MB/s, part4 ~47,8 MB/s). Rename no SSD (inbox → daemon):
"fs: renamed ...part1 (1).rar to ...part1.rar" ✅. Extração sem senha: "failed: password needed", a página perguntou,
e a segunda tentativa extraiu 4 partes, 39.029.244.832 bytes ✅.
Mas a TV não mostrou a barra: `dl_daemon_job_view` só relia o fsjob.json quando o stat mudava, e o stat do console para
arquivo reescrito pelo daemon não é confiável (como no histórico, item da 0.16.30). A TV ficou com a primeira
tentativa (failed) e escondeu a barra depois de 1 min. Agora relê a cada 2 s de qualquer jeito (< 1 KB). O "fica 1 min
depois de terminar" conta a partir de quando a TV viu o fim (pelo id e pelo estado), não pelo mtime. Um job terminado
há mais de 10 min quando o app abre fica escondido. Conferido no PC, com o daemon simulado (heartbeat + fsjob
failed → running). Só o app muda (o daemon segue igual); pkg enviado com a extração rodando no daemon.

## 97. Aviso de atualização (0.16.43, 16/12)

Pedido do Kelvin, com o Secret Stash como exemplo. Ele não publica código: o repositório dele só tem os pkgs, o
.sha256 e um README que diz "Settings > About > Check for updates". O modelo copiado é só o da hospedagem.
- **App (`src/update.c`, novo):**
  - consulta `api.github.com/repos/<PSDM_UPDATE_REPO>/releases/latest` 20 s depois de abrir e a cada 6 h, ou pelo
    botão Opções → Procurar atualização;
  - compara a tag com a versão (0.16.10 > 0.16.9);
  - mostra uma notificação por versão (`update.json`) e o cartão na página (`state.update`);
  - "Baixar": o pkg vai pela fila para `/data/pkg/PS4DM-<v>-update-<sha8>.pkg`;
  - o SHA-256 esperado vem do `digest` que o GitHub dá a cada anexo (sha256:...), ou do anexo `.sha256`;
  - o app confere depois do download (se não bater, apaga e avisa) e de novo antes de instalar;
  - "Instalar": `{"cmd":"selfupdate",path,title,version,sha,pid}` na inbox, e o app fecha 1,5 s depois.
- **Daemon (`pkg_selfupdate_apply_json` em `pkg_probe.c`):**
  - espera o pid do app sumir (60 s);
  - confere o SHA-256 e o title id do cabeçalho do pkg (CONTENT_ID em 0x40), que tem que ser o do app;
  - só aceita `/data/pkg/*.pkg`;
  - `sceAppInstUtilAppUnInstall(title)` com o authid do ShellCore; se o `app.pkg` continuar lá, para sem
    instalar;
  - instala pelo `bgft_install_local`, com a trava contra troca de daemon;
  - confere `/user/app/<tid>/app.pkg`;
  - grava `selfupdate.json` (waiting/uninstalling/installing/done/failed) e mostra a notificação; em caso de
    falha, aponta o Package Installer.
- `PSDM_UPDATE_REPO` fica vazio na 0.16.43 (aviso desligado) até o Kelvin criar o repositório. O botão diz "Esta
  versão não procura atualizações".
- **Teste seguro:** `PS4DM_TEST=1 PS4DM_TEST_VERSION=0.0.x sh tools/build-ps4.sh` gera o "PS4DM Teste" (BREW09999).
  - `update_source.txt` (http/https/file://) só vale em build de PC ou com title id diferente de BREW00084: o app de
    verdade no console ignora.
  - No console desde 16/12: PS4DM-TESTE-0.0.1/0.0.2 em `/data/pkg`, `teste-update.json` e `update_source.txt` em
    `/data/ps4dm`. Daemon 0.16.43 (build 191) enviado com a fila parada.
- **Testado no PC:**
  - `test_update`: 22 verificações;
  - ponta a ponta com um servidor local: procurar, baixar, SHA confere, "daemon não está rodando";
  - arquivo corrompido recusado e apagado, nova tentativa ok;
  - API real do GitHub com o TLS próprio do console: certificado de api.github.com válido, release lida, digest
    presente;
  - origem file:// do teste.
- **Bug achado e corrigido:** `respond_result(fd, f(err), err[0] ? err : ...)` lia o `err` antes da chamada (a
  ordem de avaliação dos argumentos em C não é fixa). Corrigido nas rotas novas e no "carregar daemon", que já
  tinha o problema.
- `tools/release.sh` refeito: pkg + .sha256 + código (GPL) + NOTAS.md, e recusa o pkg de teste.
- `release-repo/`: README público, modelos de issue e de notas. Guia de publicação: `docs/ATUALIZACOES.md`.
- **Falta:**
  1. o Kelvin testar a troca com o PS4DM Teste (docs/ATUALIZACOES.md, seção 6);
  2. criar o repositório e ligar `PSDM_UPDATE_REPO`;
  3. a primeira versão com o aviso ligado se instala do jeito antigo.

## 98. Troca automática CONFIRMADA no console com o app descartável (16/12)

PS4DM Teste (BREW09999) 0.0.1 → 0.0.2, com o daemon 0.16.43 (build 191):
- 23:05:48: o app viu a 0.0.2 (origem file://) e mostrou a notificação "PS4DM 0.0.2 disponível";
- 23:06:53: Baixar → arquivo de teste conferido; 23:06:57: Instalar → entregue ao daemon; 23:06:58: o app fechou;
- daemon:
  - 20:07:08: "app (pid 75) is closed", 11 s depois do pedido;
  - SHA-256 e title id conferidos;
  - `sceAppInstUtilAppUnInstall(BREW09999) = 0x0`;
  - BGFT task 206 = 0x0;
  - 20:07:15: "done", com `/user/app/BREW09999/` completo (app.pkg, app.pbm, app.json, app.xml);
- 23:07:36: o app reaberto mostra "0.0.2 (build 191)", e a nova procura diz "latest published 0.0.2 (this is
  0.0.2)". `selfupdate.json` = done.

Da entrega à reabertura: menos de 40 s. O BREW00084 não foi tocado (o app.pkg dele continua no lugar). Falta só
ligar `PSDM_UPDATE_REPO`, quando o Kelvin criar o repositório e mandar o usuário.

## 99. Tela azul ao fechar o app → fechar pelo sistema (para a 0.16.44, 16/12)

O Kelvin viu: no "Instalar agora", o app 0.0.1 (aberto) ficou com a **tela azul**, mas a 0.0.2 instalou certo.
Causa: o app só retorna do `main`, sem avisar o PS4. O sistema fica com a tela do app sem ninguém desenhando, até
notar que o processo morreu (o daemon viu o pid sumir uns 8 s depois). O botão "Parar o payload" usa o mesmo caminho.
Correção: no fim do `main`, `sceSystemServiceLoadExec("exit", NULL)`, o jeito que o PS4 espera. O
`tools/build-ps4.sh` liga a `-lSceSystemService` (como a NetCtl) e define `PS4DM_SYSSVC`. Teste no app descartável:
PS4DM-TESTE-0.0.3 em `/data/pkg`, e `teste-update.json` apontando para ela. A 0.0.2 ainda fecha do jeito velho
(uma última tela azul); na 0.0.3, o "Parar o payload" deve voltar à tela inicial sem tela azul. Entra no app de
verdade na 0.16.44, junto com o `PSDM_UPDATE_REPO`.
**Confirmado no console (16/12, 23:43):** no PS4DM Teste 0.0.3, "Parar o payload" → "main: asking the system to
close the app" → o PS4 voltou à tela inicial, **sem tela azul**. A troca 0.0.2 → 0.0.3 também deu certo (a segunda
seguida). Entra na 0.16.44.
**Terceira troca, 0.0.3 → 0.0.4 (16/12, 23:54), já com o fechamento novo:**
- Instalar às 23:54:20; "asking the system to close the app" às 23:54:22;
- o daemon viu o app fechado às 23:54:24. Antes demorava ~11 s; agora são 4,5 s, porque o app fecha de verdade;
- desinstalar = 0, BGFT = 0, "done" às 23:54:31;
- reaberto às 23:54:52 como 0.0.4.

Do toque em "Instalar" ao app novo instalado: 11 s.

## 100. 0.16.44: aviso de atualização LIGADO (16/12)

- O Kelvin criou `kelvinries/ps4dm-releases` (público, GPL-3.0, README nosso), e `PSDM_UPDATE_REPO` agora aponta
  para ele.
- Entra também o fechamento pelo sistema (`sceSystemServiceLoadExec("exit")`, item 99): sem tela azul ao sair ou
  atualizar.
- O pkg está em `/data/pkg`, o daemon 0.16.44 (build 192) foi enviado com a fila parada, e o `release/0.16.44` foi
  gerado.
- A 0.16.44 deve ser a primeira release publicada, no lugar da 0.16.43, porque é a primeira que procura
  atualizações. Ela se instala do jeito antigo, uma última vez; a 0.16.45 em diante chega pelo aviso.
