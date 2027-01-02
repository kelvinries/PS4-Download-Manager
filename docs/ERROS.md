# Mensagens de erro: o que querem dizer e o que fazer

Quando algo dá errado, o app mostra uma mensagem curta, às vezes com um número (o "código"). Esta página explica as
mensagens mais comuns em palavras simples e diz o que fazer em cada caso.

> **Antes de tudo:** a maioria dos erros de download **é do link, não do app**. Cole o link na caixa da página e
> leia o **teste automático** embaixo dela: ele já diz se o link está bom, quebrado ou bloqueado.

*English summary at the end of the page.* · 🇹🇷 [Türkçe (ERROS.tr.md)](ERROS.tr.md)

**Onde as mensagens aparecem:**
- **Teste do link**, embaixo da caixa onde você cola o link (começa com ✅, ❌, 🚫, ⏳, ⚠️, 📄 ou 🔒).
- **Cartão do download**, na lista de downloads, quando um download falha.
- **Extração**, quando um ZIP, RAR ou 7z não abre.
- **Instalação**, na aba **PKGs**, quando o PS4 recusa um pacote.

---

## 1. Erros com número do site (HTTP)

O número vem **do site**, não do app. É o jeito de o site dizer por que não entregou o arquivo.

| Número | O que quer dizer | O que fazer |
|---|---|---|
| **403** | **O site recusou entregar o arquivo ao PS4.** É o mais comum. Acontece quando o link só vale para o navegador de quem abriu a página (o site prende o link ao aparelho, aos cookies ou ao IP), quando o link já expirou, ou quando o site bloqueia downloads fora do navegador. | Use a **extensão do navegador do PC** ([Guia, seção 16](GUIA.md#16-extensão-para-o-navegador-do-pc)) ou o **Link Grabber** no celular: eles mandam ao PS4 o link junto com os cookies do navegador, e aí o site aceita. Outra saída é o **TorBox**. Se você copiou o link final, cole no app **logo depois de copiar**. Testar o mesmo link várias vezes não muda o resultado. |
| **401** | O site quer login. | O app não entra em conta de site. Use a extensão do PC (ela usa o seu login do navegador) ou o TorBox. |
| **404** ou **410** | **O arquivo não existe mais** nesse endereço: foi apagado, o link expirou ou está errado. | O app não tem como baixar. Procure **outro link**. Se o download já estava na lista, use **Novo link** no cartão dele. |
| **429** ou **509** | **O site está limitando** os downloads: muitos pedidos, ou o limite grátis do dia acabou. | Espere e tente mais tarde, ou use o TorBox. Diminuir o número de **conexões** também ajuda ([Guia](GUIA.md#quantas-conexões-usar)). |
| **500**, **502**, **503**, **504** | **O servidor do site está com problema** agora (fora do ar, sobrecarregado ou em manutenção). Ex.: em 22/12 o servidor de arquivos do SuperPSX (`mochaproxy.app`) respondeu 503 por um tempo. | Tente em alguns minutos. Não é problema do PS4 nem do app. |

---

## 2. Mensagens do teste do link e dos downloads

| O que aparece | O que quer dizer | O que fazer |
|---|---|---|
| 📄 *"Este link abre uma página, e o app não achou o arquivo nela"* | O link é de uma **página** (com botão, contagem ou anúncio), não do arquivo. | Use o TorBox, a extensão do PC, o Link Grabber, ou passe pela página e cole o **link final**. Veja [links diretos e indiretos](GUIA.md#links-diretos-e-indiretos). |
| *"o site pede um captcha"* | O site quer provar que você é uma pessoa. | **O app não passa por captcha, de propósito.** Resolva no navegador e use a extensão do PC, o Link Grabber ou o TorBox. |
| *"o site só libera este arquivo para contas premium"* | O site não deixa baixar grátis. | Use o TorBox ou outro link. |
| *"o limite de download grátis do site"* / *"o site pede para esperar"* | O site limita quem baixa grátis. | Espere, ou use o TorBox. |
| *"o site recusa este país ou IP"* | O site bloqueia a sua região. | Use o TorBox ou outro link. |
| 🔒 *"O arquivo tem senha"* | O compactado tem senha. | O app pede a senha ao baixar ou extrair. Ela vem de quem publicou o arquivo. |
| *"endereço não encontrado (confira a internet ou o DNS do PS4)"* | O PS4 não achou o site na internet. | Confira se o PS4 está na internet (abra o navegador do PS4) e se o link está certo. |
| *"sem resposta a tempo"*, *"conexão recusada"*, *"o servidor fechou a conexão"* | A conexão com o site caiu. | Normalmente o app tenta de novo sozinho. Se continuar, tente mais tarde ou diminua as conexões. |
| *"um certificado ainda não é válido (o relógio do PS4 está certo?)"* | A data do PS4 está errada, e por isso as conexões seguras (https) falham. | Acerte a **data e a hora** em Configurações do PS4. |
| *"certificado não confiável"* / *"a conexão segura falhou"* | A conexão segura com o site não deu certo. | Tente de novo. Se for só com um site, o problema costuma ser dele. Se for com todos, confira a data do PS4 e mande um relatório. |
| *"o arquivo mudou no servidor"* / *"o tamanho do arquivo mudou no servidor"* | O arquivo do link não é mais o mesmo de quando o download começou. | Comece o download de novo, do zero. |
| *"o servidor não consegue continuar de onde parou"* | O site não deixa retomar o download. | O download recomeça do início. Se cair sempre, use 1 conexão ou o TorBox. |
| *"sem espaço suficiente"* / *"disco cheio"* | Não cabe no disco escolhido. | Apague coisas, ou escolha outra pasta ou outro HD. |
| *"este disco é FAT32 e não aceita arquivo maior que 4 GB"* | O pendrive ou HD está em FAT32, e o arquivo passa de 4 GB. | Baixe para o `/data`, ou use um disco em **exFAT** (formatar apaga tudo que está nele). |
| *"o disco USB/externo não está conectado"* | O PS4 não está vendo o pendrive ou HD da pasta escolhida. | Conecte o mesmo disco e toque em **Tentar de novo**: o download continua de onde parou. |
| *"o PS4 ficou 30 minutos sem memória livre para este download"* | Havia coisa demais rodando ao mesmo tempo. | Deixe menos downloads ao mesmo tempo e tente de novo. |

---

## 3. Mensagens da extração (ZIP, RAR, 7z)

| O que aparece | O que quer dizer | O que fazer |
|---|---|---|
| *"senha errada"* / *"a senha do arquivo está errada"* | A senha digitada não é a do compactado. | A senha do compactado pode ser diferente da do site. Confira com quem publicou. |
| *"falta uma parte do compactado"* / *"falta um volume do compactado"* | O arquivo vem dividido em partes (`.part1.rar`, `.part2.rar`… ou `.rar`, `.r00`, `.r01`…), e uma delas não está na pasta. | Baixe **todas as partes** para a **mesma pasta** e extraia de novo. |
| *"uma parte ainda está sendo baixada"* | Uma das partes ainda não terminou. | Espere todas terminarem. |
| *"este RAR 4 (formato antigo) é comprimido…"* ou *"…tem senha, e o app ainda não lê esse tipo"* | O RAR foi feito no formato antigo. Da 0.16.62 em diante, o app só abre o RAR 4 **sem compressão e sem senha**; até a 0.16.61, nenhum RAR 4 (a mensagem era *"compactados RAR 4 (o formato antigo) ainda não são suportados"*). O **RAR 5**, o atual, abre normalmente. | Extraia no PC ou no celular e mande o `.pkg` ao PS4 (pela página, aba **Arquivos**, ou por FTP). |
| *"este disco é FAT32 e o compactado tem um arquivo maior que 4 GB"* | Disco em FAT32 não guarda arquivos maiores que 4 GB. | Extraia no disco interno, ou num HD em **exFAT**. |
| *"os dados não conferem: o arquivo está danificado"* / *"o zip está incompleto"* | O arquivo baixado veio com defeito ou pela metade. | Baixe de novo. Se continuar, o arquivo do site está com defeito: procure outro link. |
| *"este item usa criptografia AES, que não é suportada"* | É um ZIP com um tipo de senha que o app ainda não abre. | Extraia no PC ou no celular. |
| *"compactados bzip2/zstd não são suportados"* | Formato que o app não abre. | Extraia no PC ou no celular. |
| *"os arquivos foram extraídos, mas a pasta não pôde ser renomeada"* | Deu tudo certo, só faltou o nome final da pasta. | Os arquivos estão numa pasta terminada em `.extracting`: renomeie pela aba **Arquivos** (tire o `.extracting`). |
| Extraiu, mas não instalou nada | Não havia PKG de PS4 dentro (por exemplo, versão de PC). | Confira o que veio no compactado. |

---

## 4. Erros da instalação (aba PKGs)

Quando o PS4 recusa um pacote, o app mostra o código que o próprio PS4 devolveu (começa com `0x`).

| O que aparece | O que quer dizer | O que fazer |
|---|---|---|
| *"o PS4 recusou, provavelmente porque já está instalado"* (código `0x80990015` ou `0x80990088`) | O jogo ou essa versão já está no PS4. O `0x80990088` aparece na hora, sem a barra andar. | Se for **update ou DLC**, confira se o **jogo** está instalado. |
| *"não combina com o jogo instalado"* (código `0x80f00612`) | O PS4 copiou o update e recusou no fim: ele é de outro código CUSA ou de outra versão do jogo. | Veja o CUSA no PKG do jogo, na aba PKGs (a tela OPTIONS → Informações do PS4 pode não mostrar). Use o jogo e o update do mesmo CUSA e, de preferência, da mesma fonte. Faça backup do save antes de reinstalar. |
| *"a DLC não entrou"* (código `0xd1c0000e`) | A DLC precisa do jogo instalado antes. | Instale o jogo e depois a DLC de novo. |
| *"outra instalação está rodando"* | O PS4 instala um pacote por vez. | Espere a atual terminar: as próximas vão na fila. |
| *"o serviço de fundo não está rodando, e só ele pode instalar"* | O serviço de fundo do app não está ativo. | Feche e abra o app. Se continuar, confira o **GoldHEN** e o **PayLoader Server** (veja a seção 5). |
| *"Falha ao instalar … (0x…)"*, com outro código | Um erro do PS4 que o app ainda não traduz. | Confira se o PKG está completo (baixe de novo) e se há espaço. Se continuar, **mande um relatório** (seção 6): o código ajuda a descobrir a causa. |

---

## 5. Serviço de fundo e GoldHEN

O **serviço de fundo** é a parte do app que baixa, extrai e instala mesmo com o app fechado. Ele é carregado pelo
GoldHEN.

| O que aparece | O que quer dizer | O que fazer |
|---|---|---|
| *"não consegui falar com o carregador do GoldHEN"* / *"o GoldHEN está ativo desde que o PS4 ligou?"* | O GoldHEN não está ativo, ou o **PayLoader Server** está desligado. | Ative o GoldHEN depois de ligar o PS4. Em **GoldHEN → Debug Settings → Server Settings**, ligue o **PayLoader Server** (porta 9090). Depois feche e abra o app. |
| *"o serviço de fundo não respondeu"* | O serviço demorou para responder. | Feche e abra o app. |
| *"o PS4 ainda não tem endereço na rede"* | O PS4 ainda não se conectou à rede. | Espere conectar, ou confira o cabo ou o Wi-Fi. |
| Aviso de **payload do GoldHEN** ao abrir o app | É normal **uma vez**, quando o app atualiza o serviço de fundo. | Nada. Se aparecer **a cada minuto**, você está na 0.16.56: atualize para a versão mais nova. |

---

## 6. Não achou a sua mensagem? Mande um relatório

Na página do app, abra a aba **Log** e toque em **Enviar relatório**. Escreva numa frase **o que você tentou
fazer e o que apareceu** (por exemplo: *"testei um link e deu erro 403"*). Se quiser resposta, deixe seu @ do X ou
e-mail no campo de contato. Veja o [Guia, seção 21](GUIA.md#21-como-pedir-ajuda-mandar-o-log).

---

## English summary

Most download errors come from the **link, not the app**. Paste the link and read the **automatic test** under the
box.

| Message | Meaning | What to do |
|---|---|---|
| **Error 403** | The site refused to give the file to the PS4 (the link only works in the browser that opened the page, it expired, or the site blocks downloads outside a browser). | Use the **PC browser extension** or **Link Grabber** on the phone (they send the browser's cookies along), or TorBox. Paste a final link right after copying it. |
| **Error 404 / 410** | The file no longer exists at that address. | Find another link. |
| **Error 429 / 509** | The site is limiting downloads. | Try later, use TorBox, or fewer connections. |
| **Error 500–504** | The site's server has a problem right now. | Try in a few minutes. |
| "the site asks for a captcha" | The app never bypasses captchas, by design. | Use the PC extension, Link Grabber or TorBox. |
| "a certificate is not valid yet" | The PS4 date is wrong. | Fix the date and time in the PS4 settings. |
| "a part/volume of the archive is missing" | A split archive needs all its parts in the same folder. | Download every part to the same folder. |
| "compressed RAR 4 archives are not supported yet" / "encrypted RAR 4 archives are not supported yet" | Old RAR format. Only RAR 4 stored without compression and without a password works (0.16.62 and later). RAR 5 works. | Extract on a PC or phone and send the `.pkg`. |
| Install `0x80990015` / `0x80990088` | Already installed (or the update/DLC needs the game). | Check the base game is installed. |
| Install `0x80f00612` | The update does not match the installed game. | Use a game and update with the same CUSA code, from the same source. |
| Install `0xd1c0000e` | The DLC needs the game first. | Install the game, then the DLC. |
| "could not reach GoldHEN's loader" | GoldHEN is not active, or the PayLoader Server is off. | Enable GoldHEN and turn on the PayLoader Server (port 9090), then reopen the app. |

Not listed? Open the **Log** tab and tap **Send report**, describing what you tried and what you saw.
