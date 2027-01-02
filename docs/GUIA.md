# Guia do PS4 Download Manager

Guia passo a passo, do zero ao primeiro download, e depois cada recurso do app. Os nomes de botões
estão **em negrito**, exatamente como aparecem na página em português.

> Versão do app neste guia: **0.16.63**.

---

## Sumário

1. [O que é e como funciona](#1-o-que-é-e-como-funciona)
2. [O que você precisa](#2-o-que-você-precisa)
3. [Preparar o GoldHEN](#3-preparar-o-goldhen)
4. [Instalar o app](#4-instalar-o-app)
5. [Primeira abertura](#5-primeira-abertura)
6. [Conectar o celular ou o PC](#6-conectar-o-celular-ou-o-pc)
7. [Seu primeiro download](#7-seu-primeiro-download)
8. [Vários links de uma vez](#8-vários-links-de-uma-vez)
9. [Extrair e instalar sozinho](#9-extrair-e-instalar-sozinho)
10. [Arquivos com senha no site](#10-arquivos-com-senha-no-site)
11. [Sites que abrem uma página](#11-sites-que-abrem-uma-página)
12. [TorBox](#12-torbox)
13. [Gerenciador de arquivos](#13-gerenciador-de-arquivos)
14. [Instalar um PKG que já está no PS4](#14-instalar-um-pkg-que-já-está-no-ps4)
15. [Enviar arquivos do PC ou celular](#15-enviar-arquivos-do-pc-ou-celular)
16. [Extensão para o navegador do PC](#16-extensão-para-o-navegador-do-pc)
17. [Opções](#17-opções)
18. [Atualizar o app](#18-atualizar-o-app)
19. [Problemas comuns](#19-problemas-comuns)
20. [Perguntas frequentes](#20-perguntas-frequentes)
21. [Como pedir ajuda (mandar o log)](#21-como-pedir-ajuda-mandar-o-log)

---

## 1. O que é e como funciona

O PS4 Download Manager faz o **próprio PS4 baixar arquivos da internet**. Você não precisa baixar no
PC e depois copiar para um pendrive.

Ele tem duas partes:

- **O app** (o ícone na tela inicial do PS4). Ele mostra na TV um QR code e o endereço da página de
  controle.
- **O serviço de fundo** (o *daemon*). Ele baixa, extrai e instala. Continua trabalhando **mesmo com o
  app fechado** ou com você jogando outra coisa.

Você controla tudo por uma **página no celular ou no PC**: cola o link, escolhe a pasta, toca em
**Baixar** e acompanha o progresso.

**Pode jogar enquanto baixa.** Depois de mandar o download, aperte o botão PS e jogue normalmente: o download, a
extração e a instalação continuam pelo serviço de fundo, mesmo que o app feche. Só a **página** precisa do app
aberto: ela fica dentro do app, então com ele fechado não abre. Abra o app de novo para ver como está.

---

## 2. O que você precisa

- [ ] **PS4 com GoldHEN.** Testado e funcionando na 9.00, no PS4 Pro 13.04, no PS4 Slim 14.02 e no PS4 Pro 14.04. Na 14.05, use a 0.16.61 ou mais nova.
      Outras versões com GoldHEN devem funcionar, mas ainda não foram confirmadas.
- [ ] **Celular ou PC na mesma rede Wi‑Fi/cabo** do PS4.
- [ ] **O arquivo do app:** `PS4DM-0.16.63.pkg`.
- [ ] Um jeito de levar o pkg ao PS4: **pendrive** (formatado em exFAT ou FAT32) **ou** FTP pelo
      GoldHEN.
- [ ] *(Opcional)* **Conta no TorBox**, um serviço pago que baixa por você de sites difíceis ou lentos.

---

## 3. Preparar o GoldHEN

O app precisa do **PayLoader Server** do GoldHEN ligado. É por ele que o app liga o serviço de fundo
sozinho, sem PC.

1. Ative o GoldHEN do jeito que você já usa (normalmente pelo navegador do PS4).
2. Abra **Configurações → GoldHEN** (ou o menu do GoldHEN).
3. Entre em **Debug Settings → Server Settings**.
4. Ligue o **PayLoader Server**. A porta deve ser **9090**.
5. *(Opcional, para enviar arquivos por FTP)* Ligue também o **FTP Server**.

> Faça isso uma vez só; o GoldHEN lembra. O que precisa ser feito **a cada vez que o PS4 liga** é ativar
> o GoldHEN, como você já faz.

---

## 4. Instalar o app

### Pelo pendrive
1. No PC, copie o `PS4DM-0.16.63.pkg` para a **raiz** do pendrive (fora de qualquer pasta).
2. Ligue o pendrive no PS4.
3. Abra **Configurações → Debug Settings → Game → Package Installer** (ou o instalador de pacotes do
   GoldHEN).
4. Escolha o `PS4DM-0.16.63.pkg` e confirme.
5. Espere terminar. O ícone **PS4 Download Manager** aparece na tela inicial.

### Por FTP (sem pendrive)
1. Com o FTP do GoldHEN ligado, conecte do PC num programa de FTP (FileZilla, por exemplo) em
   `IP-do-PS4`, porta **2121**.
2. Envie o pkg para a pasta **`/data/pkg`**.
3. No PS4, abra o **Package Installer**, escolha o pkg e instale.

---

## 5. Primeira abertura

1. **Ative o GoldHEN** antes de abrir o app.
2. Abra o **PS4 Download Manager**.
3. O app abre com uma **animação de 3 segundos**, com som, no idioma do app (0.16.58 em diante). Na primeira abertura
   depois de ligar o console, ele **liga o serviço de fundo sozinho**. Isso leva
   uns 3 segundos.
4. A TV mostra:
   - um **QR code**;
   - o **endereço** da página, por exemplo `http://192.168.1.80:8130`;
   - os downloads em andamento, a extração e a rede.

> Se você ativou o GoldHEN **depois** de abrir o app, feche o app e abra de novo: ele liga o serviço de fundo
> sozinho ao abrir.

---

## 6. Conectar o celular ou o PC

1. **No celular:** aponte a câmera para o **QR code** da TV e toque no link que aparecer.
   **No PC:** digite no navegador o endereço que a TV mostra (por exemplo `http://192.168.1.80:8130`).
2. Pronto: a página mostra **Novo download**, a lista de **Downloads** e as abas
   **Downloads**, **Arquivos**, **Log** e **Instalar PKG**.

> **Idioma:** a página e a TV seguem o idioma do PS4 (português, turco, ou inglês nos outros idiomas). Para trocar,
> use o seletor de idioma da página (**PT/EN/TR**): a TV muda junto em poucos segundos.
>
> **Saiu do app no PS4?** A página mostra uma faixa laranja avisando que o app está em segundo plano. Os downloads,
> a extração e a instalação continuam. Da 0.16.62 em diante, a página segue mostrando o progresso, só para olhar; para
> pausar ou mandar outro link, abra o app de novo.

### Código da TV (opcional)

Da versão 0.16.62 em diante, a página abre só com o endereço: **não precisa de código**. Ao atualizar de uma versão
anterior, o código também fica desligado.

Isso quer dizer que qualquer pessoa na **mesma rede** pode usar a página. Se você divide o Wi-Fi com outras pessoas,
ligue o código:

1. Na página, abra o card **Segurança** e toque em **Pedir o código**.
2. A TV passa a mostrar um **código de 4 dígitos**, que muda a cada abertura do app.
3. Em cada aparelho, digite os 4 dígitos e toque em **Entrar**.

Para desligar, use **Parar de pedir o código** no mesmo card.

> **Na versão 0.16.61 e anteriores,** o código vem ligado: digite os 4 dígitos que a TV mostra.

---

## 7. Seu primeiro download

1. Em **Novo download**, toque na caixa **Cole seu link aqui** e cole o link. Em 1 segundo aparece embaixo o
   **teste automático**: ✅ funcionando (com nome e tamanho), ❌ quebrado, 📄 página do site, ⏳ site limitando ou
   ⚠️ o motivo que o site deu. Nada é baixado nesse teste.
2. Em **Salvar em**, toque em **Escolher** e navegue até a pasta. Um bom lugar é `/data/pkg`, ou o seu
   SSD/HD externo (`/mnt/usb0`), que também instala direto de lá. Toque em
   **Usar esta pasta**.
3. *(Opcional)* Ajuste o **Limite de velocidade** (**Sem limite** por padrão), para não ocupar toda a
   internet da casa. Ele vale na hora, também para o download que já está rodando.
   Ao lado fica **Conexões** (padrão **32**): o número que você escolher **fica salvo no PS4** e vale para todos os
   downloads novos, de qualquer celular ou PC. No **Wi-Fi fraco**, escolha **8** uma vez (veja
   [Quantas conexões usar](#quantas-conexões-usar)). Com vários downloads ao mesmo tempo, o app divide as conexões
   entre eles (com 2 downloads, 16 cada). Para mudar um download que já começou, use o botão **Conexões** do cartão.
4. Toque em **Baixar**.
5. O cartão do download mostra:
   - **baixando**, a barra, a **Velocidade**, a **Média** e quanto **Falta**;
   - **Conexões**: quantas o servidor aceitou.
6. Ao terminar, o cartão fica **concluído** e o PS4 mostra uma notificação.

**Botões do cartão:**
- **Pausar** / **Continuar**: continua de onde parou, mesmo depois de desligar o PS4.
- **Cancelar**: para e apaga a parte baixada.
- **Tentar de novo**: quando falhou.
- **Conexões: N**: muda as conexões desse download (1 a 32, ou 64 da 0.16.62 em diante). Ele continua de onde estava. Útil quando um site
  reclama de muitas conexões (use 4 ou 8).
- **Novo link**: troca o link (por exemplo, quando ele expirou) e continua do mesmo ponto, se o arquivo
  for o mesmo.
- **Abrir pasta**: leva ao arquivo no gerenciador.

**A fila:** os downloads seguem a ordem em que foram adicionados. Quando um termina, o próximo
começa. Um download que **você pausou** fica pausado até você tocar em **Continuar**. Na lista, o mais
novo aparece **no topo**.

**Histórico de downloads:** embaixo da lista ficam os downloads terminados, do mais recente ao mais
antigo, com **Abrir pasta**, **Extrair**, **Mover**, **Excluir arquivo** e **Tirar do histórico** (tira só da lista).
Um arquivo apagado ou renomeado aparece certo na hora, também no disco externo.

---

## 8. Vários links de uma vez

Para jogos divididos em partes (`.part1.rar`, `.part2.rar`…), cole **todos os links juntos**:

1. Cole os links na caixa, **um por linha**. Separados por espaço também funciona.
2. A página avisa: *"3 links: cada um vira um download, nesta ordem…"*.
3. Escolha a pasta, marque **Ao terminar: extrair e instalar** (seção 9) se quiser, e toque em
   **Baixar**.
4. Cada link vira um download na fila, na mesma pasta e com as mesmas opções.

> Se algum link der erro ao adicionar, os outros entram na fila e **os que falharam continuam na
> caixa**, com o motivo.

---

## 9. Extrair e instalar sozinho

Marque **Ao terminar: extrair e instalar** antes de tocar em **Baixar**.

- **Se for um `.pkg`:** ele é instalado quando o download termina.
- **Se for um compactado** (`.rar`, `.7z`, `.zip`…): ele é extraído numa **pasta nova ao lado**, e os
  PKGs de dentro são instalados na ordem **jogo → atualização → DLC**.
- **Em partes:** o app **espera todas as partes** terminarem, inclusive as pausadas, e extrai uma vez
  só.

Campos extras que aparecem:
- **Senha do arquivo compactado (se tiver):** fica só na memória, nunca é salva. Se você não informar e
  o compactado tiver senha, a página pergunta na hora; se estiver errada, avisa e pergunta de novo.
- **Apagar o compactado depois de extrair:** libera espaço quando tudo deu certo.

Para extrair à mão um arquivo que já está no PS4, use a aba **Arquivos** → toque no arquivo →
**Extrair** (seção 13).

> **No SSD/HD externo:** a extração e a instalação automática funcionam direto no disco externo, sem cópia
> para o console. Se o PS4 recusar algum PKG, veja a seção 14.

> **Importante:** só instala se dentro do compactado houver **PKG de PS4**. Um compactado com versão
> de PC (`.exe`, `.dll`) é extraído, mas não tem nada para instalar.

---

## 10. Arquivos com senha no site

Alguns sites (1fichier e outros) protegem o arquivo com uma senha, que costuma vir junto do link.

1. Adicione o link normalmente.
2. Se o site pedir senha, o cartão mostra **🔒 Este arquivo tem senha. Digite a senha para baixar.**
3. Toque em **Digitar a senha**, digite e toque em **Tentar com a senha**.
4. Se a senha estiver errada, aparece **🔒 A senha está errada. Confira e tente de novo.**

> Se o arquivo não tem senha, nada disso aparece.

---

## 11. Sites que abrem uma página

### Links diretos e indiretos

- **Link direto:** aponta para o **próprio arquivo**. No navegador, o download começa na hora, sem página nenhuma.
  Costuma terminar em `.pkg`, `.zip`, `.rar` ou `.7z`. Exemplo: o link fixo do próprio app,
  `https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg`.
- **Link indireto:** abre uma **página** antes do arquivo, com botão, contagem, anúncios ou captcha. Exemplos:
  **VikingFile, MediaFire, 1fichier, Mega, Google Drive, AkiraBox e FileKeeper**.

### Deu erro? Teste o link antes

Muitas falhas são do link, não do app. **O jeito mais fácil:** cole o link na caixa e leia o **teste automático**
embaixo dela (passo 1 da seção 7). Para conferir também fora do app, abra o **mesmo link** no navegador do PC ou do
celular:

| O que acontece no navegador | O que quer dizer |
|---|---|
| O arquivo começa a baixar (ou o botão leva ao arquivo) | O link está bom. **Cancele o download no navegador** (era só para testar, senão o arquivo inteiro vai para o PC ou o celular). Se falha só no app, mande o log (seção 21). |
| "Arquivo não encontrado", "removido", "expirado", erro 404 | **O link está quebrado.** O app não tem como baixar: procure outro link. |
| "Limite de downloads atingido" | O site bloqueou por hoje. Espere, ou use o TorBox. |
| Pede captcha ou "verificação de robô" | O app não passa por ele. Use o TorBox, a extensão do PC ou o link final. |

> **Links finais expiram.** O link que você copia depois de passar pela página vale por pouco tempo, e alguns sites o
> prendem ao aparelho que abriu a página. Cole no app logo depois de copiar. Se der "HTTP 403", tente pelo TorBox
> ou pela extensão do PC.

### Como o app lida com links indiretos

Muitos sites não entregam o arquivo direto: mostram uma página com botão, contagem ou anúncios. O app
tenta, nesta ordem:

1. **Resolver sozinho:** em sites conhecidos (Mega, Google Drive, MediaFire, FileKeeper, 1fichier,
   Dropbox, GitHub, sites com "Free Download"/"Premium Download"), o app faz os cliques por você e baixa.
2. **TorBox (opcional):** quando o TorBox aceita aquele site, a caixa do link e o cartão do download **sugerem** usar o
   TorBox. Com conta, é só marcar **Usar o TorBox** ou tocar em **Baixar pelo TorBox** no cartão (seção 12).
3. **Você ajuda.** Quando nada disso resolve, o cartão diz *"Este link abre uma página, não o arquivo"*
   e há duas saídas:

   **a) Colar o link final:** no PC ou celular, passe pelo site até o download começar, copie o
      endereço do arquivo (botão direito → copiar endereço do link) e use **Novo link** no cartão.

   **b) Extensão do navegador do PC** (seção 16): você passa pelo site no PC e ela manda o link final
      para o PS4 sozinha.

> **Captcha e "verificação de robô"** (Mocha, FileDitch e parecidos) **não são contornados pelo app**,
> de propósito. Use o TorBox, a extensão do PC ou o link final.

---

## 12. TorBox

O TorBox é um serviço pago que baixa o arquivo nos servidores dele, e o PS4 baixa de lá, normalmente
rápido (15–19 MB/s nos nossos testes). Ele aceita centenas de sites, além de **magnet** e **.torrent**.

### Configurar
1. Em torbox.app, entre na sua conta → **Settings** → copie a **API key**.
2. Na página do app, no card do TorBox, cole em **Chave da API do TorBox** e toque em **Salvar chave**.
3. Aparece **Chave aceita.**

### Usar
- **Magnet:** cole o link magnet na caixa e toque em **Baixar**. Magnet sempre passa pelo TorBox.
- **Arquivo .torrent:** escolha o arquivo no card do TorBox.
- **Qualquer link:** marque **Usar o TorBox** embaixo da caixa do link. Quando o TorBox aceita aquele
  site, aparece a dica *"💡 O TorBox aceita este site"*. A caixa **não é marcada sozinha** (0.16.58 em diante):
  você escolhe.
- **Vários arquivos num torrent:** aparece **Quais arquivos você quer?**; marque e toque em
  **Baixar os marcados**.

### Troca automática
Em **Opções**, a chave **Trocar sozinho para o TorBox** vem **desligada** (0.16.58 em diante; quem tinha ligado
antes precisa ligar de novo). Ligada, se um download:
- abrir uma página (captcha, espera, bloqueio), **ou**
- baixar a menos de **1 MB/s** por 90 segundos, com muito pela frente,

…ele vai sozinho para o TorBox, **se o TorBox aceitar aquele site**. O "Ao terminar: extrair e
instalar" continua marcado.

> **Sem conta no TorBox, nada disso aparece nem muda.**

---

## 13. Gerenciador de arquivos

Na aba **Arquivos**:
- Navegue pelos discos (interno e SSD/HDs externos) e veja o espaço livre. Tudo abaixo funciona
  também no disco externo.
- **Nova pasta**, **Renomear**, **Copiar**, **Mover**, **Apagar**, **Selecionar tudo**.
- **Salvar downloads aqui**: faz desta pasta o destino dos próximos downloads.
- **Favoritar pasta**: deixa a pasta à mão.
- **Extrair**: num compactado, escolha a pasta de destino; dá para colocar tudo numa subpasta nova e
  apagar o compactado depois. Se tiver senha, a página pede.
- **Instalar**: num `.pkg`.

**Apagar é de vez** (desde a 0.16.46): o espaço volta na hora, e a página pede confirmação antes.
Quem quiser uma segurança a mais pode ligar a **lixeira** em **Opções → Usar a lixeira**. Com ela, **Apagar**
move os itens para uma pasta oculta no mesmo disco (`.ps4dm-trash`), e eles somem de vez em 7 dias. Até lá,
**continuam ocupando espaço**.

---

## 14. Instalar um PKG que já está no PS4

1. Abra a aba **Instalar PKG**.
2. O app procura os `.pkg` no PS4 e nos discos externos e mostra **o ícone do jogo**, o nome, o tipo
   (**jogo**, **atualização**, **DLC**, **homebrew**, com uma cor para cada), a versão e o tamanho.
3. Toque em **Instalar** e confirme. Funciona com o PKG no armazenamento do PS4 (`/data/...`) e também no
   SSD/HD externo, direto de lá, sem cópia. O jogo é instalado no armazenamento do PS4; a página mostra o
   espaço livre dele. O progresso, com o tempo que falta, aparece na página e na TV.
4. **Vários de uma vez (jogo + update + DLCs):** na aba **Arquivos**, entre na pasta, marque todos os `.pkg` e
   toque em **Instalar**. Eles entram numa fila e instalam um depois do outro, na ordem certa: primeiro o jogo,
   depois os updates (do mais antigo para o mais novo), por último as DLCs. A página mostra "(mais N na fila)".
   - **Se o PS4 recusar:**
     - "provavelmente já está instalado": é isso mesmo, já estava lá;
     - "a DLC não entrou": instale o jogo antes e depois a DLC de novo;
     - "Falha ao instalar" com um código: se for um update, instale antes o jogo base. Se ainda assim recusar,
       use o **GoldHEN → Debug Settings → Package Installer**.
5. **Renomear pelo nome do jogo:** troca um nome como `[SPSX]-Nine.Parchments-CUSA05984-...pkg` por
   `Nine Parchments [CUSA05984] v1.00.pkg`, mais fácil de achar no Package Installer. Só aparece quando
   o nome do arquivo é diferente do nome do jogo.
6. **Apagar o PKG depois de instalar** (0.16.58 em diante): ligue esta chave na janela **Instalar** para liberar o
   espaço do arquivo. Ela sempre abre desligada. O app só apaga depois de conferir a cópia instalada (o tamanho e
   vários trechos do arquivo); se algo não bater, ou se a instalação falhar, o PKG fica. Apaga **de vez**, sem lixeira.
7. Se deixou a chave desligada, você pode usar **Excluir PKG** para liberar espaço. O jogo continua instalado.

> **Não instale por aqui o pkg do próprio PS4 Download Manager.** Para atualizar o app, veja a seção 18.

---

## 15. Enviar arquivos do PC ou celular

No card **Enviar arquivos deste aparelho**:
1. Escolha o destino em **Salvar em**, lá em cima. Pode ser o SSD/HD externo.
2. Escolha os arquivos e toque em **Enviar**.
3. Deixe a página aberta até terminar. Arquivos grandes funcionam (o limite de 4 GB é só do pendrive
   FAT32, não do app).

Serve para mandar ao PS4, sem pendrive e sem FTP, um `.pkg` ou um compactado que já está no PC ou no celular.
Depois, é só instalar ou extrair pela aba **Arquivos** ou pela aba **Instalar PKG**.

---

## 16. Extensão para o navegador do PC

Para sites difíceis, você passa pelo site no PC e a extensão entrega o link final ao PS4.

1. Baixe o **[PS4DM-extensao.zip](https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM-extensao.zip)** (também está na
   [página da versão](https://github.com/kelvinries/PS4-Download-Manager/releases/latest)) e **descompacte**: vai
   aparecer a pasta `PS4DM-extensao`, com todos os arquivos dentro. Guarde-a num lugar fixo (não apague depois: o navegador usa essa pasta).
2. Abra a página de extensões do seu navegador e ligue o **Modo do desenvolvedor**:

   | Navegador | Endereço |
   |---|---|
   | Google Chrome | `chrome://extensions` |
   | Microsoft Edge | `edge://extensions` (a chave fica no menu da esquerda) |
   | Brave | `brave://extensions` |
   | Opera / Opera GX | `opera://extensions` |
   | Vivaldi | `vivaldi://extensions` |

   Firefox e Safari ainda não são compatíveis. No celular não há extensões.
3. Clique em **Carregar sem compactação** e escolha a pasta `PS4DM-extensao` (a que tem o arquivo
   `manifest.json`; se o Windows criou uma pasta dentro da outra, escolha a de dentro). Fixe o ícone da extensão na barra
   (ícone de quebra-cabeça → alfinete).
4. Clique no ícone da extensão → **Configurar**: ponha o endereço do PS4 (o que aparece na TV, ex.:
   `192.168.0.50:8130`) e a pasta. O código só é pedido se a TV mostrar um. Em **Conexões**, deixe **0** (usa a caixinha Conexões do app).
5. Ligue o **Modo PS4**.
6. Agora, no site, clique em baixar normalmente: a extensão cancela o download no PC e manda o link
   ao PS4. Também dá para clicar com o botão direito num link → **Enviar link para o PS4**.

> **Se o PS4 não responder** (app fechado, outra rede), o download fica **pausado no PC** e a extensão avisa.
> Abra o app no PS4 e tente de novo, ou retome no navegador se quiser baixar no PC mesmo (extensão 1.1.0).
> Desde a 1.1.1 é **um aviso só**, que se atualiza e conta os downloads esperando, e downloads antigos da lista do
> navegador (terminados ou pausados) são ignorados quando o PC liga. Quando não for usar o PS4, desligue o Modo PS4.

**Atualizar a extensão** (por exemplo, da 1.1.0 para a 1.1.1): baixe o zip novo (link no passo 1), descompacte e
troque os arquivos da pasta antiga pelos novos (no mesmo lugar). Depois, em `chrome://extensions`, clique em
**Recarregar** (a setinha circular) no cartão da extensão. As configurações continuam. A versão aparece no cartão da extensão.
>
> Links que só valem uma vez podem falhar, porque o navegador já os usou.

---

## 17. Opções

No card **Opções**:
- **Downloads ao mesmo tempo:** 1 a 3. Com **1**, um download por vez, em fila.
- **Começar downloads:** **a qualquer hora** ou **só entre** um horário e outro (por exemplo, de
  madrugada). Precisa do relógio do PS4 certo.
- **Trocar sozinho para o TorBox** (seção 12).
- **Usar a lixeira** / **Apagar de vez**.

### Quantas conexões usar

A caixinha **Conexões** fica acima do botão **Baixar** (seção 7). O número fica salvo no PS4 e vale também para os
links que chegam pela extensão do PC. O app divide o arquivo em pedaços e baixa vários ao mesmo tempo, um por conexão. Muitos sites limitam a velocidade
de **cada** conexão, então mais conexões ajudam quando a sua rede aguenta. Quando o limite é o próprio Wi-Fi, mais
conexões **não aceleram** e ainda deixam a internet da casa (celular, streaming, jogo online, FTP) mais lenta.

| Conexão do PS4 | Comece com |
|---|---|
| **Cabo** | **32** |
| **Wi-Fi 5 GHz, perto do roteador** | **32** |
| **Wi-Fi 5 GHz, longe ou com parede no meio** | **8 a 16** |
| **Wi-Fi 2.4 GHz** | **8** |
| Site que dá muito erro **503** ou "muitas conexões" | **4 a 8** |

> **PS4 Fat só tem Wi-Fi 2.4 GHz.** Os modelos **CUH-10xx, 11xx e 12xx** não conectam em 5 GHz: no Wi-Fi, use
> **8**. O **Slim** e o **Pro** aceitam os dois.

**Na dúvida, faça o teste (1 minuto):**
1. Comece um download grande com **32** e anote a velocidade depois de uns 30 segundos.
2. No cartão, toque em **Conexões** e mude para **8**. Espere 30 segundos e anote de novo.
3. **Velocidade parecida?** Escolha **8** na caixinha **Conexões**: você não perde nada e a rede da casa fica leve.
4. **Com 8 ficou bem mais lento?** Fique com **32**.
5. **No cabo ou no Wi-Fi 5 GHz, quer tentar mais?** Da 0.16.62 em diante existe o **64**. Alguns sites recusam tantas
   conexões; se o download cair ou ficar mais lento, volte para **32**.


No card **Segurança**:
- **Pedir o código** / **Parar de pedir o código** (vem desligado; veja a [seção 6](#6-conectar-o-celular-ou-o-pc)).
- **Recusar sites com certificado inválido** (por padrão, o app só observa e anota no log).
- **Desligar a contagem** / **Ligar a contagem** (0.16.62 em diante, veja abaixo).

### Temas (0.16.62 em diante)

Toque em **Temas** na página e escolha: **Clássico** (o padrão), **Anime**, **Ouro**, **Azul**, **Aurora**, **Rubi**,
**Painel** ou **Ondas**. O tema vale para a página, a TV e a abertura do app.

> A abertura do **Anime** tem um som próprio, mais alto que o dos outros. Na primeira vez, deixe o volume da TV baixo.

### Contagem anônima de usuários (0.16.62 em diante)

Serve para sabermos quantos PS4 usam o app e em quais versões e firmwares vale a pena testar mais. Vem **ligada**.

**O que o app envia:**

| Dado | Exemplo |
|---|---|
| Versão do app | `0.16.62` |
| Oficial ou Teste | oficial |
| Firmware do PS4 | `13.04` |
| Data da última contagem | `2027-01-01` |

**O que não vai:** links, nomes de jogos ou arquivos, conta da PSN, número de série, código da TV e chave do TorBox.
O app também não cria nenhum código para identificar o seu PS4.

**Quando:** uns 30 segundos depois de abrir o app e, se ele continuar aberto, de novo a cada 6 horas. Se a internet
falhar, ele tenta outra vez em 30 minutos. Mesmo enviando mais de uma vez, cada PS4 conta **uma vez por dia**: é para
isso que serve a data.

**Para onde vai:** um pequeno serviço do desenvolvedor no Cloudflare, que guarda só **totais** por dia, semana e mês,
separados por versão e firmware. Como em qualquer site, o seu endereço IP chega ao servidor. Nosso serviço não o grava
em lugar nenhum: usa só na memória, para barrar envios em excesso, e não o junta aos totais.

**Para desligar:**
1. Na página do app, abra o card **Segurança**.
2. Toque em **Desligar a contagem**.

A escolha fica salva no PS4, e nada mais é enviado para a contagem. Downloads, extração e instalação funcionam igual.

**Quer conferir?** A aba **Log** mostra o texto enviado quando o seu PS4 é contado, na linha `usage: counted for`. O
código está em `src/usage.c` (app) e `tools/count-worker` (servidor).

---

## 18. Atualizar o app

### Pelo aviso (0.16.45 em diante)

> ⚠️ **Vindo da 0.16.53 ou anterior? Reinicie o PS4 antes de atualizar.** Nessas versões, quem faz a troca
> desinstala a versão antiga antes de conferir a nova. Com o PS4 ligado há muitas horas, pode faltar memória e o app
> sumir. Se acontecer, instale o [PS4DM.pkg](https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg)
> pelo Package Installer do GoldHEN (seção 4): seus dados continuam. A partir da 0.16.54, a troca confere tudo
> antes de desinstalar.

> ⚠️ **Tem a 0.16.44 ou anterior?** Essas versões **não recebem o aviso**. Atualize uma única vez do jeito manual
> (abaixo), com o [PS4DM.pkg](https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg). Depois disso, as próximas chegam pelo aviso.

Quando sai uma versão nova, o app avisa sozinho. Ele procura 5 segundos depois de abrir e depois a cada 6 horas.

1. O PS4 mostra a notificação **"PS4DM X disponível"**, e a página mostra o cartão **"Versão X disponível"**,
   com o que mudou. Para procurar na hora, use **Opções → Procurar atualização** (o botão azul). **Pela TV:** o cartão da versão nova também aparece na tela do app, com as novidades (role com as setas ou o analógico direito); aperte **✕** para baixar e **✕** de novo para instalar. A página também procura sozinha ao abrir, se a última procura tiver mais de 1 hora.
2. Toque em **Baixar a atualização**. O download aparece na lista, como qualquer outro, e vai para `/data/pkg`.
   - Quer deixar para outra hora? Toque em **Depois**: o cartão some até a próxima versão.
3. Quando terminar, o app confere o arquivo (SHA-256), e o cartão vira **"Versão X baixada e conferida"**.
4. Toque em **Instalar agora** e confirme. **O app fecha.**
5. Espere cerca de 1 minuto pela notificação **"PS4DM atualizado para X"** e abra o app de novo.

Seus downloads, histórico, configurações e a chave do TorBox **continuam**: ficam em `/data/ps4dm`, fora do app.

Se aparecer **"A atualização do PS4DM falhou. Instale ... pelo Package Installer"**, o arquivo novo já está em
`/data/pkg`, conferido. Instale-o pelo Package Installer do GoldHEN (seção 4).

> O aviso só funciona numa versão que tenha o repositório de versões ligado. Se o botão disser "Esta versão não
> procura atualizações", atualize do jeito manual.

### Do jeito manual

1. Baixe o pkg novo (`PS4DM-<versão>.pkg`). Você pode usar o próprio app para isso, para `/data/pkg` ou
   para o SSD.
2. **Apague o app antigo** no menu do PS4. Se ele ainda estiver instalado, o Package Installer responde
   *"package already installed"*.
3. Instale o novo pelo **Package Installer do GoldHEN** (seção 4) e abra.

> Não instale pela aba **Instalar PKG** o pkg do próprio PS4 Download Manager: o app recusa, porque
> instalar por cima de si mesmo enquanto roda corrompe a instalação. A atualização pelo aviso é segura porque o app
> fecha antes e a troca é feita de fora, pelo serviço de fundo.

---

## 19. Problemas comuns

> Todas as mensagens de erro e os códigos (403, 404, 0x…) explicados: **[docs/ERROS.md](ERROS.md)**.

| O que aparece | O que fazer |
|---|---|
| **O PS4 não responde.** | Confira se o PS4 está ligado, com o app aberto, e se o celular está **na mesma rede**. Confira o endereço na TV. |
| A página não abre pelo QR code | Digite o endereço à mão. Alguns celulares bloqueiam endereço `http://` local na câmera. |
| **Código necessário** ou **Código errado.** | Digite os 4 dígitos que estão na TV agora: eles mudam a cada abertura do app. Para não precisar mais de código, veja a [seção 6](#6-conectar-o-celular-ou-o-pc). |
| **O download parou durante a noite.** | Provavelmente o PS4 entrou em **modo repouso**: em repouso o app não baixa. Acorde o PS4, ative o GoldHEN e abra o app: o download continua de onde parou. Para não acontecer de novo: **Configurações → Economia de energia → Definir tempo até o PS4 entrar no modo de repouso → "Não entrar no modo de repouso"**. Pode desligar só a TV. |
| **O PS4 parece travado** (botão PS e controle não respondem) | Antes de desligar na força: ligue o controle no **cabo USB** e aperte o botão PS, teste outro controle, ou tente navegar pelo app **PS Remote Play** / **PlayStation App** no celular. Se algo responder, o PS4 está vivo e o problema é o controle. Se nada responder, desligue e, **antes de abrir o app de novo**, pegue o log (`/data/ps4dm/ps4dm.txt` e `daemon.txt`) e mande na Issue #6 com o resultado do teste. |
| Downloads não andam com o app fechado | O serviço de fundo não subiu. Confira o **PayLoader Server** (seção 3), depois feche e abra o app de novo. |
| **Este link abre uma página, não o arquivo.** | Veja a seção 11. |
| **🔒 Este arquivo tem senha.** | Seção 10. |
| Falhou com "HTTP 403" | O site bloqueou o download direto. Tente pelo TorBox, pela extensão do PC ou colando o link final. |
| Falhou com "HTTP 404" ou "410" | O link expirou ou o arquivo foi apagado. Pegue um link novo e use **Novo link**. |
| Muito lento (menos de 1 MB/s) | Alguns sites limitam a velocidade grátis (MediaFire, 1fichier). Com TorBox, use **Baixar pelo TorBox** ou ligue a troca automática em Opções. |
| **Senha errada. Tente de novo.** (na extração) | A senha do compactado é diferente da senha do site. Confira com quem publicou. |
| Extraiu mas não instalou nada | Não havia PKG de PS4 dentro (por exemplo, versão de PC). |
| *"…the files were extracted but the folder could not be renamed"* | Os arquivos estão completos numa pasta terminada em `.extracting`, dentro da pasta de destino da extração. Renomeie essa pasta pelo gerenciador (tire o `.extracting`). |
| Tela da TV preta depois de travar | Apague o arquivo `/data/ps4dm/screen.off` pela aba **Arquivos** e abra o app de novo. |
| "espaço livre desconhecido" | O PS4 informa o espaço de forma errada; é só aviso. |
| *"package already installed"* ao atualizar o app | Apague o app antigo no menu do PS4 e instale de novo (seção 18). Seus dados ficam. |
| Download para o SSD parado no começo (versões até 0.16.30) | O PS4 estava preparando o arquivo no disco externo. A partir da 0.16.31 as conexões avançam juntas e isso não acontece mais. |

---

## 20. Perguntas frequentes

**O app baixou o PKG e agora ele aparece "baixando de novo" na aba de Downloads do PS4. É normal?**

Sim. O app instala o PKG pelo próprio sistema de instalação do PS4, o mesmo da PlayStation Store, e ele sempre
aparece na aba de Downloads. Ali o PS4 está **instalando o arquivo que já está no HD**, sem usar a internet, e por
isso costuma ser bem mais rápido que o download. Quando termina, o jogo aparece na tela inicial.

**Posso colocar o PS4 em repouso enquanto ele instala?**

Não recomendamos. A instalação é feita pelo PS4, mas o repouso para o serviço de fundo do app (a fila e os próximos
downloads param), e repouso com o GoldHEN ativo pode travar o console ao acordar. A instalação a partir do HD costuma
levar poucos minutos: espere terminar e desligue, ou só desligue a TV.

**O app baixa com o PS4 em modo repouso?**

Não. Em repouso o PS4 para os programas do GoldHEN. Para baixar à noite, escolha **"Não entrar no modo de repouso"**
em Configurações → Economia de energia, e desligue só a TV. Se entrar em repouso, nada se perde: abra o app de novo e
o download continua de onde parou.

**A página no celular parou de atualizar quando saí do app. O download travou?**

Não. O PS4 congela o app quando ele sai da tela, e a página vem de dentro do app. Quem baixa é o serviço de fundo, que
continua sozinho. Abra o app de novo e a página mostra o progresso atual.

**Deu erro no download. O problema é o app ou o link?**

Cole o link na caixa e leia o **teste automático** embaixo dela. Para conferir fora do app, teste o **mesmo link**
no navegador do PC ou do celular. Se o arquivo começa a baixar ali, o link está bom: **cancele
o download no navegador** (era só para testar) e mande o log. Se
aparece "arquivo não encontrado", "removido", "expirado", erro 404 ou limite de downloads, **o link está quebrado** e
o app não tem como baixar. Veja os detalhes em "Links diretos e indiretos".

**O "Apagar o compactado" apaga o PKG?**

Não. Ele apaga o **ZIP/RAR/7z depois de extrair**. O PKG fica até a instalação terminar.

**Preciso ativar o GoldHEN toda vez?**

Sim, depois de cada vez que o PS4 é ligado ou reiniciado, e **antes** de abrir o app. Sem ele, o serviço de fundo não
inicia, e o app pode fechar com erro.

## 21. Como pedir ajuda (mandar o log)

### O jeito fácil: "Enviar relatório" (0.16.55 em diante)

1. Na página do app (no PC ou no celular), abra a aba **Log**.
2. Toque em **Enviar relatório**.
3. Escreva numa frase o que aconteceu (opcional, mas ajuda muito).
4. **Quer resposta?** (0.16.56 em diante) Deixe seu **@ do X** ou seu **e-mail** no campo de contato. É opcional:
   em branco, o relatório continua anônimo. O navegador lembra o contato para a próxima vez (para tirar, apague o
   campo).
5. Toque em **Enviar**.

Aparece **"Relatório número N enviado"**. Não precisa de conta no GitHub, nem copiar ou colar nada. Se quiser
avisar no X ou no WhatsApp, diga só o número do relatório.

> O relatório vai para um lugar privado: **sem o contato, não dá para te responder**, porque você não vê a issue.
> Deixe o contato se quiser saber o que foi descoberto.

**O que vai no relatório:** a versão do app, a firmware, o modelo (Pro ou Fat/Slim), o espaço livre dos discos e
os logs do app e do serviço de fundo. Antes de sair do PS4, eles são **limpos**:
- dos links ficam só o site e o nome do arquivo (o resto, onde às vezes há senhas e tokens, é apagado);
- endereços IP de fora da sua rede de casa viram `x.x.x.x`;
- senhas, cookies, chaves e códigos longos são trocados por `[removed]`;
- o código da TV e a chave do TorBox nunca vão (eles não ficam no log).

**Para onde vai:** o PS4 manda o relatório a um pequeno serviço do desenvolvedor no Cloudflare, que o guarda como
uma issue num **repositório privado** do GitHub. Só o desenvolvedor vê. O relatório só é enviado quando você toca
em **Enviar**: o app nunca manda relatórios nem logs sozinho. A contagem anônima de usuários é outra coisa (seção 17).

### O jeito manual

1. Abra a aba **Log**.
2. Toque em **Copiar log**. No topo vem a caixa **"Este PS4"**, com a versão do app, a firmware, o modelo e o teste
   do processador (`cpu check`).
3. Cole numa mensagem, dizendo o que você fez e o que esperava.

Os logs completos também ficam no PS4, em `/data/ps4dm/ps4dm.txt` (app) e `/data/ps4dm/daemon.txt`
(serviço de fundo). Dá para pegá-los pela aba **Arquivos** ou por FTP.

> Antes de mandar o log copiado para alguém, olhe se ele não tem links ou nomes de arquivos que você prefere
> não mostrar (o "Copiar log" não limpa nada; o "Enviar relatório" limpa).

**Limpar log** (0.16.59 em diante) esvazia os logs do app e do serviço de fundo. Downloads, arquivos e configurações
ficam. Se você teve um problema, envie o relatório **antes** de limpar.

## Créditos
PS4 Download Manager criado por **Kelvin Ries** (2026). No X: [@KelvinRies_](https://x.com/KelvinRies_).

Baseado no [PS5 Download Manager](https://github.com/jpemendonca/PS5-Download-Manager)
de [jpemendonca](https://github.com/jpemendonca), sob a licença GPL-3.0, e continua sob a GPL-3.0.

**Colaboradores:** tradução para o turco por [korayaclan](https://github.com/korayaclan)
([@kryaclan](https://x.com/kryaclan) no X), o primeiro colaborador da comunidade (0.16.56). Muito obrigado!
