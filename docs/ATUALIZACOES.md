# Aviso de atualização — como funciona e como publicar uma versão

Versão do recurso: **0.16.43**; atualizado para a **0.16.53**. Este documento é para quem publica as
versões (o Kelvin). O usuário final só vê
o resumo da seção 18 do `GUIA.md`.

## Sumário

1. [O que o usuário vê](#1-o-que-o-usuário-vê)
2. [Como funciona por dentro](#2-como-funciona-por-dentro)
3. [Criar o repositório no GitHub (uma vez só)](#3-criar-o-repositório-no-github-uma-vez-só)
4. [Ligar o aviso no app (uma vez só)](#4-ligar-o-aviso-no-app-uma-vez-só)
5. [Publicar uma versão nova (toda vez)](#5-publicar-uma-versão-nova-toda-vez)
6. [Testar com o app descartável](#6-testar-com-o-app-descartável)
7. [Problemas e o que fazer](#7-problemas-e-o-que-fazer)
8. [Regras de segurança](#8-regras-de-segurança)

---

## 1. O que o usuário vê

1. O app procura uma versão nova **20 segundos depois de abrir** e depois **a cada 6 horas**. O botão
   **Opções → Procurar atualização** procura na hora, e a página também procura sozinha ao abrir (se a última procura tiver mais de 1 hora).
2. Se houver versão nova, o PS4 mostra a notificação **"PS4DM X disponível. Abra a página do app para
   atualizar."** Ela aparece uma vez por versão.
3. Na página aparece o cartão **"Versão X disponível"**, com as notas da versão e dois botões:
   - **Baixar a atualização**: baixa o pkg para `/data/pkg` pela fila normal de downloads;
   - **Depois**: esconde o cartão até a próxima versão.
4. Terminado o download, o app confere o **SHA-256** do arquivo. Se não bater, apaga o arquivo e avisa.
5. O cartão vira **"Versão X baixada e conferida"**, com o botão **Instalar agora** e uma confirmação.
6. Ao confirmar, **o app fecha**. O serviço de fundo (daemon) faz a troca e o PS4 mostra
   **"PS4DM atualizado para X. Abra o app de novo."**, em cerca de 1 minuto.
7. Downloads, histórico, configurações e a chave do TorBox **continuam**, porque ficam em `/data/ps4dm`, fora
   do app.

Se a troca falhar depois de a versão antiga ter sido removida, o PS4 avisa: *"Instale /data/pkg/... pelo
Package Installer do GoldHEN"*. O arquivo novo continua em `/data/pkg`, conferido.

## 2. Como funciona por dentro

| Etapa | Quem faz | Arquivo |
|---|---|---|
| Procurar | app | `src/update.c` → `GET https://api.github.com/repos/<dono>/<repo>/releases/latest` |
| Comparar | app | `upd_version_cmp`: 0.16.10 é mais nova que 0.16.9; o `v` da tag é ignorado |
| SHA-256 esperado | app | o campo `digest` que o GitHub dá a cada arquivo da release; se faltar, o arquivo `.sha256` da release |
| Baixar | daemon (pela fila) | para `/data/pkg/PS4DM-<versão>-update-<8 letras do sha>.pkg` |
| Conferir | app | `upd_file_sha256` depois do download e de novo antes de instalar |
| Pedir a troca | app | `{"cmd":"selfupdate"}` na pasta `inbox` (`dl_relay_selfupdate`), depois o app fecha |
| Trocar | daemon | `pkg_selfupdate_apply_json` em `src/pkg_probe.c` |

Passos do daemon na troca, cada um com uma trava:

1. Espera o processo do app sumir (até 60 s). Se o app não fechar, **nada é feito**.
2. Confere de novo o SHA-256 e o **title id dentro do pkg**. Precisa ser o mesmo do app que pediu: um pkg de
   outro app é recusado.
3. Aceita só arquivo `.pkg` dentro de `/data/pkg/`, sem `..` no caminho.
4. Desinstala a versão antiga (`sceAppInstUtilAppUnInstall`). Se o PS4 não desinstalar, **para aqui**, e o app
   antigo continua.
5. Instala a nova pelo mesmo caminho BGFT do botão **Instalar PKG**. Enquanto isso, nenhuma troca de daemon pode
   interromper a instalação.
6. Confere se `/user/app/<title id>/app.pkg` apareceu. Grava o resultado em `/data/ps4dm/selfupdate.json`
   (`waiting` → `uninstalling` → `installing` → `done` ou `failed`) e mostra a notificação.

**Por que desinstalar antes:** um pkg completo com o mesmo CONTENT_ID não instala por cima do outro (o PS4 diz
"already installed", diário item 81). E instalar por cima do app **aberto** já corrompeu o app três vezes
(diário item 11). Por isso o app fecha antes, e o daemon faz tudo de fora.

## 3. Criar o repositório no GitHub (uma vez só)

> ✅ **Já feito.** O repositório é `https://github.com/kelvinries/PS4-Download-Manager`. Os passos ficam aqui
> como registro.

Precisa de uma conta no GitHub (grátis).

1. Entre em <https://github.com/new>.
2. **Repository name:** `PS4-Download-Manager`.
3. **Description:** `PS4 Download Manager — pacotes para PS4 com GoldHEN`.
4. Marque **Public**. O app consulta sem senha, então o repositório precisa ser público.
5. Marque **Add a README file**.
6. **Choose a license:** `GNU General Public License v3.0`. O PS4DM é derivado de um projeto GPL-3.0.
7. Clique em **Create repository**.
8. Troque o README que o GitHub criou pelo da pasta `repositorio-github/` deste pacote:
   1. abra o `README.md` no GitHub;
   2. clique no lápis (**Edit**);
   3. cole o conteúdo do nosso README;
   4. troque `SEU_USUARIO` pelo seu nome de usuário do GitHub;
   5. clique em **Commit changes**.
9. Opcional: envie também a pasta `.github/` da `repositorio-github/`, com o modelo para relatar problemas.
   Use **Add file → Upload files** e arraste a pasta.

O endereço do repositório fica assim: `https://github.com/kelvinries/PS4-Download-Manager`.

## 4. Ligar o aviso no app (uma vez só)

> ✅ **Já feito**, desde a 0.16.45: o app procura em `kelvinries/PS4-Download-Manager`.

O app só procura atualização num repositório gravado nele na hora de compilar. Em `src/version.h`:

```c
#define PSDM_UPDATE_REPO "kelvinries/PS4-Download-Manager"
```

Vazio (`""`) desliga o aviso: o botão mostra "Esta versão não procura atualizações". Era a situação da 0.16.43
à 0.16.44, antes de o repositório existir.

Depois de mudar, compile e instale essa versão do jeito antigo, pelo Package Installer, **uma última vez**. Daí
em diante, as próximas versões chegam pelo aviso.

> Se você trocar o nome do repositório ou de usuário, as versões já instaladas continuam olhando o endereço antigo.
> O GitHub redireciona nomes trocados por um tempo, mas o melhor é escolher o nome uma vez e não mexer.

## 5. Publicar uma versão nova (toda vez)

### 5.1 Preparar os arquivos (no WSL)

1. Aumente `PSDM_VERSION` e `PSDM_BUILD` em `src/version.h`. A versão publicada **precisa ser maior** que a
   instalada (`0.16.54` > `0.16.53`).
2. Compile e teste como sempre:
   - o daemon, com o kit novo (desde a 0.16.53; ele conhece as firmwares 14.xx):
     `touch daemon/ps4dm-daemon/main.c` e depois
     `(cd daemon/ps4dm-daemon && PS4_PAYLOAD_SDK=$HOME/ps4sdk-new make -s)`;
   - `make test`, que tem que dar 0 falhas. Se o gcc travar com "internal compiler error", rode de novo:
     é instabilidade do WSL, não do código;
   - `sh tools/build-ps4.sh`.
3. Gere a pasta da release:

   ```sh
   sh tools/release.sh
   ```

   Ela cria `release/<versão>/` com:

   | Arquivo | Para quê |
   |---|---|
   | `PS4DM-<versão>.pkg` | o app (o que o aviso baixa) |
   | `PS4DM-<versão>.pkg.sha256` | o código de conferência, se o GitHub não der o dele |
   | `PS4DM-<versão>-source.zip` | o código-fonte. A GPL-3.0 exige oferecê-lo junto com o pacote |
   | `NOTAS.md` | rascunho das notas da versão, para colar no GitHub |
   | `SHA256SUMS.txt` | os códigos de todos os arquivos |

### 5.2 Publicar no GitHub (no navegador)

1. Abra `https://github.com/kelvinries/PS4-Download-Manager/releases/new`.
2. **Choose a tag:**
   1. digite `v0.16.54`, com `v` e a versão exata do `version.h`;
   2. clique em **Create new tag: v0.16.54 on publish**.
3. **Release title:** `PS4 Download Manager 0.16.54`.
4. **Describe this release:** cole o `NOTAS.md` e ajuste. O cartão na página do app mostra esse texto, então
   escreva para o usuário, em frases curtas.
   **Idiomas (0.16.59 em diante):** o cartão mostra só a parte no idioma do app. O texto começa em português. Um título
   `## 🇺🇸 English` começa a parte em inglês, e `## 🇹🇷 Türkçe` a parte em turco (sem ela, o turco vê o inglês). As
   notas inteiras precisam ter **até 6100 bytes**.
5. Arraste para a caixa de anexos o `.pkg`, o `.pkg.sha256` e o `-source.zip`. Envie também **uma cópia do
   `.pkg` com o nome `PS4DM.pkg`**: é ela que o link fixo `releases/latest/download/PS4DM.pkg` do README baixa.
6. Espere todos os anexos terminarem de subir (barra cheia).
7. Deixe **desmarcado** "Set as a pre-release". O app ignora pré-lançamentos e rascunhos.
8. Deixe marcado **Set as the latest release**.
9. Clique em **Publish release**.
10. **Mantenha só as 3 últimas releases.** Apague a quarta mais velha: abra a release, clique no lixinho
    (**Delete**) e confirme. Nas antigas, ponha no topo das notas o aviso "Esta é uma versão antiga", com o link
    da última. O aviso do app sempre procura a mais nova.
11. Atualize o "Versão atual" no `README.md` do repositório e no `docs/GUIA.md`.

### 5.3 Conferir

1. Abra `https://api.github.com/repos/kelvinries/PS4-Download-Manager/releases/latest` no navegador. Deve aparecer
   `"tag_name": "v0.16.54"` e o anexo `.pkg`, com um campo `"digest": "sha256:..."`.
2. No PS4, com a versão anterior instalada, vá em **Opções → Procurar atualização**. O cartão deve aparecer.

**Erros que quebram o aviso:**
- tag sem número de versão (`final`, `nova`);
- versão publicada menor ou igual à instalada;
- release marcada como pre-release;
- `.pkg` fora dos anexos (num link ou num zip);
- **trocar o `.pkg` de uma release já publicada.** Quem já baixou o arquivo antigo vai ter um SHA-256 diferente.
  Se errou, publique uma versão nova.

## 6. Testar com o app descartável

Teste a troca **sem arriscar o app de verdade**. O "PS4DM Teste" é o mesmo app com outro title id
(**BREW09999**) e outro nome. A pasta `teste-atualizacao/` deste pacote tem tudo pronto. Ele também já está no
console desde 16/12.

**Gerar os pacotes de teste** (no WSL; a versão do teste é só um número, que sobe a cada pacote: 0.0.1, 0.0.2, ..., 0.0.24):

```sh
PS4DM_TEST=1 PS4DM_TEST_VERSION=0.0.1 sh tools/build-ps4.sh
PS4DM_TEST=1 PS4DM_TEST_VERSION=0.0.2 sh tools/build-ps4.sh
```

**O teste não precisa de internet nem de GitHub.** O app de teste lê a "release" de um arquivo no próprio
console:

- `/data/ps4dm/update_source.txt` contém `file:///data/ps4dm/teste-update.json`;
- `/data/ps4dm/teste-update.json` está no mesmo formato da resposta do GitHub, e aponta para
  `file:///data/pkg/PS4DM-TESTE-0.0.2.pkg`, com o SHA-256 certo.

O app de verdade (BREW00084) **ignora** o `update_source.txt` no console. Um arquivo de teste esquecido não muda
nada nele.

**Passo a passo no PS4:**

1. Feche o PS4 Download Manager de verdade. Os dois apps usam a mesma porta 8130.
2. Pelo Package Installer do GoldHEN, instale `PS4DM-TESTE-0.0.1.pkg`. Aparece o ícone "PS4DM Teste".
3. Abra o **PS4DM Teste** e abra a página dele no celular ou no PC. O topo mostra **v0.0.1**.
4. Em até 20 segundos, deve aparecer a notificação "PS4DM 0.0.2 disponível" e o cartão **"Versão 0.0.2
   disponível"**. Se não aparecer, use **Opções → Procurar atualização**.
5. Toque em **Baixar a atualização**. No teste não há download: o arquivo já está em `/data/pkg`. O cartão vira
   **"Versão 0.0.2 baixada e conferida"**.
6. Toque em **Instalar agora** e confirme. O app fecha.
7. Espere cerca de 1 minuto pela notificação **"PS4DM atualizado para 0.0.2"**.
8. Abra o **PS4DM Teste** de novo. O topo da página deve mostrar **v0.0.2**.
9. Mande "log". O resultado fica em `/data/ps4dm/daemon.txt` (linhas `selfupdate:`) e em
   `/data/ps4dm/selfupdate.json`.
10. No fim, apague o "PS4DM Teste" pelo menu do PS4 e abra o app de verdade.

Se o passo 7 não chegar ou der erro, nada acontece com o app de verdade. Só o de teste pode ficar sem instalar.
Nesse caso, instale `PS4DM-TESTE-0.0.2.pkg` pelo Package Installer e mande o log.

**Só depois de esse teste passar** vale a pena ligar o aviso no app de verdade (seção 4).

## 7. Problemas e o que fazer

| O que aparece | Causa provável | O que fazer |
|---|---|---|
| "Esta versão não procura atualizações" | `PSDM_UPDATE_REPO` vazio nesta versão | seção 4 |
| "nenhuma versão publicada ainda" | repositório sem release, ou nome errado | seção 5.2; conferir o nome |
| "a resposta das versões não foi entendida (HTTP 403)" | o GitHub limita 60 consultas por hora por endereço de internet | esperar uma hora; o app só consulta a cada 6 h |
| "o arquivo baixado não confere" | download corrompido ou `.pkg` trocado depois de publicado | tentar de novo; nunca trocar anexos publicados |
| "o daemon não está rodando" | o GoldHEN foi ativado depois de o app abrir | ativar o GoldHEN, reabrir o app, ou instalar pelo Package Installer |
| "o app não fechou em 60 s" | o app travou ao fechar | fechar o app pelo PS4 e tocar em Instalar de novo |
| "o PS4 não desinstalou a versão antiga" | o PS4 recusou; o app antigo continua instalado | mandar o log; atualizar do jeito antigo |
| "A atualização falhou. Instale ... pelo Package Installer" | a versão antiga saiu e a nova não entrou | instalar o arquivo indicado pelo Package Installer; mandar o log |

## 8. Regras de segurança

- Nunca testar a troca com o app de verdade (BREW00084) antes de o teste com o app descartável passar.
- O daemon só instala um pkg que: está em `/data/pkg`, tem o SHA-256 que o app conferiu e tem o **mesmo title id**
  do app que pediu.
- Nenhuma chave, senha ou arquivo do console vai para o repositório. A chave do TorBox fica só no
  `settings.json` do console.
- Publique só versões que passaram por `make test` com 0 falhas e foram usadas no seu console.
