# PS4 Download Manager

![PS4 Download Manager](docs/images/banner.png)

Gerenciador de downloads para **PS4 com GoldHEN**. Você abre uma página no celular ou no PC, cola um
link e o próprio console baixa o arquivo, com várias conexões ao mesmo tempo. Ele também extrai
arquivos compactados e instala os PKGs de dentro, sozinho.

*Download manager for PS4 consoles with GoldHEN. English summary at the end.*

> **Versão para PS4 criada por [Kelvin Ries](https://github.com/kelvinries).** No X: [@KelvinRies_](https://x.com/KelvinRies_)
> Baseado no **[PS5 Download Manager](https://github.com/jpemendonca/PS5-Download-Manager)**, criado por
> **[jpemendonca](https://github.com/jpemendonca)**. Créditos completos no fim desta página.

> ✅ **Testado e funcionando, com GoldHEN:**
> - firmware **9.00** (usuário);
> - PS4 Pro, firmware **13.04** (console do autor);
> - PS4 Slim, firmware **14.02** (usuário, [Issue #2](../../issues/2));
> - PS4 Pro, firmware **14.04** (usuário, [Issue #1](../../issues/1)).
>
> 14.xx funciona desde a 0.16.53. Em outras firmwares e modelos o app ainda não foi testado: pode funcionar, mas
> não há garantia.
> Se você testar, conte o modelo, a firmware e o resultado numa [Issue](../../issues/new/choose).

## ⬇️ Baixar

- **Baixar o app (sempre a versão mais nova):** **[PS4DM.pkg](https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg)**
- **Página da última versão** (novidades e todos os arquivos): **[releases/latest](https://github.com/kelvinries/PS4-Download-Manager/releases/latest)**

Esses dois links **nunca mudam**: levam sempre à versão atual. Para divulgar, use um deles. Ficam publicadas
as **3 últimas versões**; as mais velhas que isso saem da lista.

O `PS4DM.pkg` e o `PS4DM-<versão>.pkg` são o mesmo arquivo. Para conferir, use o `.sha256` que está ao lado:
`sha256sum -c PS4DM-<versão>.pkg.sha256`.

Versão atual: **0.16.53**.

- **Guia completo para quem vai usar:** [`docs/GUIA.md`](docs/GUIA.md)

## 🚀 Começar do zero: escolha o seu caminho

Os dois caminhos chegam no mesmo lugar. Siga **só o seu**, do começo ao fim.

- 🖥️ **[Tenho PC](#tenho-pc)**: você baixa e instala tudo pelo computador.
- 📱 **[Só celular](#so-celular)**: você não tem PC, ou prefere fazer tudo pelo celular.

**Antes, nos dois caminhos (uma vez só):**
1. Ative o **GoldHEN** no PS4, do jeito que você já usa.
2. No PS4, abra **GoldHEN → Debug Settings → Server Settings** e ligue o **PayLoader Server** (porta **9090**).
   Ligue também o **FTP Server** (porta **2121**) se for usar FTP.

<a id="tenho-pc"></a>

### 🖥️ Tenho PC

**1. Baixe o app no PC:** **[PS4DM.pkg](https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg)**

**2. Leve o arquivo para o PS4,** de um destes jeitos:
- **Pendrive** (formatado em exFAT ou FAT32): copie o `PS4DM.pkg` para a **raiz** do pendrive, fora de qualquer
  pasta, e ligue o pendrive no PS4.
- **FTP** (sem pendrive): num programa de FTP, como o FileZilla, conecte em `IP-do-PS4`, porta **2121**, e envie
  o `PS4DM.pkg` para a pasta **`/data/pkg`**.

**3. Instale:** no PS4, **GoldHEN → Debug Settings → Package Installer** → escolha o `PS4DM.pkg`. O ícone
**PS4 Download Manager** aparece na tela inicial.

**4. Abra o app.** A TV mostra o **endereço** (por exemplo `http://192.168.1.80:8130`) e um **código de 4
dígitos**.

**5. No PC,** digite esse endereço no navegador, digite o código e pronto: cole um link e clique em **Baixar**.

**Extras do PC:**
- **Extensão do navegador:** manda para o PS4 os links dos sites que você abre no PC
  ([Guia, seção 16](docs/GUIA.md#16-extensão-para-o-navegador-do-pc)).
- **Enviar arquivos do PC para o PS4** pela própria página, sem FTP
  ([Guia, seção 15](docs/GUIA.md#15-enviar-arquivos-do-pc-ou-celular)).

<a id="so-celular"></a>

### 📱 Só celular

**1. Baixe o app no celular:** **[PS4DM.pkg](https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg)**

**2. Leve o arquivo para o PS4,** de um destes jeitos:
- **Pendrive com adaptador OTG** (formatado em exFAT ou FAT32): ligue o pendrive no celular, copie o `PS4DM.pkg`
  para a **raiz** dele, fora de qualquer pasta, e depois ligue o pendrive no PS4.
- **App de FTP no celular** (sem pendrive): conecte em `IP-do-PS4`, porta **2121**, e envie o `PS4DM.pkg` para a
  pasta **`/data/pkg`**.

> O navegador do PS4 não salva arquivos, então o pkg precisa chegar por um desses dois jeitos. É só na primeira
> vez: depois, as atualizações chegam sozinhas pelo aviso na TV.

**3. Instale:** no PS4, **GoldHEN → Debug Settings → Package Installer** → escolha o `PS4DM.pkg`. O ícone
**PS4 Download Manager** aparece na tela inicial.

**4. Abra o app.** A TV mostra um **QR code** e um **código de 4 dígitos**.

**5. No celular,** aponte a câmera para o QR code, toque no link, digite o código e pronto: cole um link e toque
em **Baixar**.

> **Dica:** o celular precisa estar no **mesmo Wi‑Fi** do PS4, não nos dados móveis.

---

**Nos dois caminhos:** depois de mandar o download, pode apertar o botão PS e jogar. O download, a extração e a
instalação continuam sozinhos (veja abaixo). O passo a passo com mais detalhes está no
**[Guia completo](docs/GUIA.md)**.

## 🎮 Jogue enquanto baixa

O app trabalha em **segundo plano**. Depois de mandar o download, aperte o botão PS e **jogue normalmente**:

- os **downloads**, a **extração** (ZIP, RAR, 7z) e a **instalação dos PKGs** continuam sozinhos, por um serviço de
  fundo (o *daemon*);
- isso vale **mesmo com o app fechado**. Se o PS4 fechar o app quando você abrir um jogo, o trabalho continua;
- **para ver e controlar pelo celular ou PC, o app precisa estar aberto.** A página fica dentro do app: com ele
  fechado, ela não abre. Quando você abrir o app de novo, a página mostra tudo do jeito que está.

> 😴 **Modo repouso: o app não baixa com o PS4 em repouso.** Em repouso, o PS4 para os programas do GoldHEN,
> inclusive o serviço de fundo. A opção "Permanecer conectado à internet" só vale para a PlayStation Store.
> - **Para baixar à noite:** em **Configurações → Economia de energia → Definir tempo até o PS4 entrar no modo de
>   repouso**, escolha **"Não entrar no modo de repouso"**. Pode desligar só a TV: o PS4 continua baixando.
> - **Se entrou em repouso, nada se perde:** acorde o PS4, ative o GoldHEN e abra o app. O download continua de
>   onde parou, se o link ainda valer.

> 🎮 **O PS4 parece travado (botão PS e controle não respondem)?** Antes de desligar na força, faça este teste rápido.
> Ele mostra se o problema é o PS4 ou só o controle:
> 1. Ligue o controle no **cabo USB** e aperte o botão PS. Se puder, teste **outro controle**.
> 2. No celular, tente navegar pelo app **PS Remote Play** ou **PlayStation App**.
> 3. Se nada responder, aí sim desligue. Antes de abrir o app de novo, pegue o log (`/data/ps4dm/ps4dm.txt` e
>    `daemon.txt`, pelo FTP) e mande na [Issue #6](https://github.com/kelvinries/PS4-Download-Manager/issues/6),
>    contando o resultado do teste.

## Requisitos

| O quê | Por quê |
|---|---|
| **PS4 com GoldHEN ativado** | O app é um homebrew. |
| **PayLoader Server do GoldHEN ligado** (GoldHEN → *Debug Settings* → *Server Settings*, porta **9090**) | O app usa essa porta para subir o daemon sozinho, sem PC. |
| Celular ou PC **na mesma rede** do PS4 | É por onde você controla o app. |
| **Conta no TorBox** (opcional, paga) | Baixa por você de sites que bloqueiam ou que são lentos, além de torrents e magnets. |

> ✅ **Testado e funcionando, com GoldHEN:**
> - firmware **9.00** (usuário);
> - PS4 Pro, firmware **13.04** (console do autor);
> - PS4 Slim, firmware **14.02** (usuário, [Issue #2](../../issues/2));
> - PS4 Pro, firmware **14.04** (usuário, [Issue #1](../../issues/1)).
>
> 14.xx funciona desde a 0.16.53. Em outras firmwares e modelos o app ainda não foi testado: pode funcionar, mas
> não há garantia.
> Se você testar, conte o modelo, a firmware e o resultado numa [Issue](../../issues/new/choose).

## Como funciona

![Como funciona: cole o link, o PS4 baixa, extrai e instala](docs/images/como-funciona.png)

## Telas

| No PC | No celular |
|---|---|
| ![Página no PC com downloads em andamento](docs/images/pagina-pc.png) | ![Página no celular](docs/images/celular.png) |

![Aba Instalar PKG com o ícone do jogo](docs/images/instalar-pkg.png)

*Telas da versão 0.16.44 com arquivos de exemplo.*

## O que ele faz

### Downloads
- HTTP e HTTPS com até 64 conexões, **pausar e continuar** (inclusive depois de desligar o console),
  fila, limite de velocidade, horário para começar e 1 a 3 downloads ao mesmo tempo.
- **Vários links de uma vez:** cole uma lista (um por linha) e cada link vira um download, na ordem.
- **Fila automática:** quando um termina, o próximo começa. Um download pausado por você fica pausado.
- **O nome certo do arquivo**, mesmo quando o link não traz o nome (o app usa o que o servidor informa).
- **SHA-256** opcional: o app confere o arquivo no fim.
- **Para o armazenamento do PS4 ou para um SSD/HD externo** (`/mnt/usb0`…): escolha a pasta e pronto.
  Num disco externo, as conexões avançam juntas pelo arquivo, então até um jogo de 40 GB começa a baixar
  em segundos.
- **O mais novo no topo:** a lista de downloads e o histórico vão do mais recente ao mais antigo.
- **Configurações valem na hora:** limite de velocidade, downloads ao mesmo tempo e horário mudam
  também o download que já está rodando.
- **Notificação no PS4** quando termina ou falha.

### 🔗 Links diretos e indiretos

- **Link direto:** aponta para o **próprio arquivo**. Aberto no navegador, o download começa na hora, sem página
  nenhuma. Costuma terminar em `.pkg`, `.zip`, `.rar` ou `.7z`. Exemplo: o link fixo do próprio app,
  `https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg`.
  É o caso mais simples e mais rápido.
- **Link indireto:** abre uma **página** com botão, contagem, anúncios ou captcha antes do arquivo. É o caso de
  **VikingFile, MediaFire, 1fichier, Mega, Google Drive, AkiraBox e FileKeeper**. Nos sites conhecidos, o app faz os
  cliques sozinho (veja a tabela abaixo). Nos outros, use o **TorBox**, a **extensão do navegador do PC** ou cole o
  **link final**.
- **Com captcha** (Mocha, FileDitch e parecidos): o app não contorna, de propósito. Use o TorBox, a extensão ou o
  link final.

> 🧪 **Deu erro? Teste o link antes de reportar.** Muitas falhas são do link, não do app. Abra o **mesmo link** no
> navegador do PC ou do celular:
> - **O arquivo começou a baixar** (ou o botão leva ao arquivo): o link está bom. **Cancele o download no
>   navegador**: era só para testar, senão o arquivo inteiro vai para o PC ou o celular. Se falha só no app, mande o
>   log na [Issue #6](https://github.com/kelvinries/PS4-Download-Manager/issues/6).
> - **"Arquivo não encontrado", "removido", "expirado", erro 404** ou limite de downloads: **o link está quebrado**.
>   O app não tem como baixar; procure outro link.
> - **Pediu captcha:** o app não passa por ele. Use o TorBox, a extensão do PC ou o link final.
>
> Links finais (os que você copia depois de passar pela página) **expiram** e alguns sites os prendem ao aparelho
> que abriu a página. Cole no app logo depois de copiar. Se der "HTTP 403", tente pelo TorBox ou pela extensão.

### Sites de arquivos (o app vai sozinho até o arquivo)

| Site | Situação |
|---|---|
| Link direto | ✅ testado no console (até ~39 MB/s desde a 0.16.34) |
| TorBox (qualquer site que ele aceite, magnet, `.torrent`) | ✅ testado (34–48 MB/s desde a 0.16.40) |
| FileKeeper | ✅ testado (16,6 MB/s) |
| 1fichier, inclusive **com senha** | ✅ testado (o site limita a velocidade grátis) |
| MediaFire | ✅ funciona; o site costuma ser lento |
| Mega (com a chave no link, `#...`) | pronto, aguardando teste no console |
| Google Drive (inclusive o aviso "não verificamos vírus") | pronto, aguardando teste no console |
| Sites **XFileSharing** (botões "Free Download"/"Premium Download" e contagem) | pronto, aguardando teste no console |
| Dropbox, GitHub, Pixeldrain, Rootz | ✅ |
| Outras páginas | o app procura um link de arquivo no texto da página |

**Sites com captcha ou desafio anti-robô** (Mocha, FileDitch e parecidos) **não são contornados**. Para
eles: TorBox (se ele aceitar o site), a **extensão do navegador do PC** (você passa pelo site no PC e ela
manda o link para o PS4) ou cole o link final que o navegador mostrou.

**Senha do arquivo no site:** se o site pedir (1fichier, XFileSharing), o cartão mostra
"🔒 Este arquivo tem senha" e o botão **Digitar a senha**. Só aparece quando é preciso.

### TorBox
- Salve a chave da API (torbox.app → *Settings* → *API key*) no card do TorBox.
- Embaixo do link aparece **Usar o TorBox**. Quando o TorBox aceita aquele site, a caixa já vem marcada.
- **Troca automática** (em *Opções*, ligada por padrão): se um link abrir uma página, ou baixar a menos
  de 1 MB/s com muito pela frente, o download vai sozinho para o TorBox, se ele aceitar o site. Sem
  chave salva, nada muda.

### Extrair e instalar
- Marque **"Ao terminar: extrair e instalar"**. Um `.pkg` é instalado. Um compactado é extraído numa
  pasta nova, e os PKGs de dentro são instalados na ordem: jogo, atualização e depois DLC.
- **Em partes** (`.part1.rar`, `.7z.001`, `.z01`…): o app espera **todas** as partes, inclusive as
  pausadas, e extrai uma vez só.
- Formatos: **RAR5** (com senha, sólido, em volumes), **7z** (LZMA/LZMA2, BCJ/BCJ2, delta, AES-256),
  **zip/zip64** (com senha clássica), **tar**, **tar.gz**, **tar.xz**, **gz** e **xz**. RAR4 (o formato
  antigo) ainda não.
- Verificado no console: RAR5 de 6,2 GB (janela de 32 MB) e RAR5 de 1,6 GB com senha.
- **Senha pedida na hora:** se o compactado tiver senha e você não informou, a página pergunta; senha
  errada, ela avisa e pergunta de novo.
- **Vários PKGs de uma vez (jogo + update + DLCs):** na aba **Arquivos**, marque todos e toque em
  **Instalar**. Eles entram numa fila e instalam um depois do outro, do maior para o menor (o jogo antes das DLCs).
- **PKG no SSD/HD externo:** o botão **Instalar** também funciona. O PS4 instala direto do disco externo,
  sem copiar para o console. Se for um update, instale antes o jogo base. Se o PS4 recusar, o
  **GoldHEN → Debug Settings → Package Installer** continua sendo a alternativa.

### Enviar arquivos do PC ou celular
Sem pendrive e sem FTP: mande pela própria página um arquivo que já está no PC ou no celular.
1. Escolha o destino em **Salvar em**. Pode ser o armazenamento do PS4 ou o **SSD/HD externo**.
2. Abra **Enviar arquivos deste aparelho**, escolha os arquivos e toque em **Enviar**.
3. Deixe a página aberta até terminar. Arquivos grandes funcionam.

Depois, instale o `.pkg` ou extraia o compactado pela aba **Arquivos** ou pela aba **Instalar PKG**.

### Mais
- **Gerenciador de arquivos:** ícone do jogo nos `.pkg`, pastas, renomear, copiar, mover, apagar (de vez, ou com a lixeira de 7 dias, que você liga em Opções), favoritos,
  também no SSD/HD externo.
- **Aba Instalar PKG:** encontra os `.pkg` no PS4 e nos discos externos, mostra **o ícone do jogo**,
  nome, versão e tamanho, e instala com um toque (os do armazenamento interno).
  **"Renomear pelo nome do jogo"** troca, por exemplo, `[SPSX]-Nine.Parchments-CUSA05984-...pkg` por
  `Nine Parchments [CUSA05984] v1.00.pkg`.
- **Histórico de downloads:** abrir a pasta, extrair, mover ou apagar o arquivo baixado; o que foi
  apagado ou renomeado aparece certo na hora, também no disco externo.
- **Enviar arquivos do PC ou celular para o PS4** (veja acima), também direto para o SSD/HD externo.
- **Extensão para Chrome/Edge/Brave** (`extension/`): você passa pelo site no PC e ela manda o link final ao PS4.
- **Tela na TV** com QR code, downloads (tamanho, velocidade e "faltam X min"), extração e rede
  (cabo ou Wi-Fi, com o nome da rede).
- **Proteção da página** com o código de 4 dígitos da TV (dá para desligar).
- Página em **português e inglês**.

## Limites conhecidos
- **Captcha não é contornado** (é de propósito). Use o TorBox, a extensão do PC ou o link final.
- A **página não usa HTTPS**: use só em rede de confiança. O código da TV só afasta curiosos.
- **Pastas** do Mega e do AkiraBox ainda não; cole o link de cada arquivo.
- **Senha do 1fichier pelo TorBox** ainda não é repassada (direto pelo app funciona).
- **Não instale pelo app o pkg do próprio PS4 Download Manager** (o app recusa). Veja "Atualizar o app".
- A caixa de comandos do serviço de fundo (`/data/ps4dm/inbox`) pode ser escrita por quem tiver acesso ao
  FTP do GoldHEN, que não tem senha. Quem tem esse FTP já mexe em tudo no console; o serviço só age
  dentro do PS4 e dos discos externos e descarta comandos com mais de 5 minutos. Desligue o FTP do
  GoldHEN quando não estiver usando.
- O console informa tamanho e espaço livre de forma errada; o app usa outros meios e às vezes mostra
  "espaço livre desconhecido".

## Atualizar o app
> ⚠️ **Tem a 0.16.44 ou anterior?** Essas versões **não recebem o aviso**. Atualize uma única vez do jeito manual
> (abaixo), com o [PS4DM.pkg](https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg). Depois disso, as próximas chegam pelo aviso.

**Pelo aviso (0.16.45 em diante):**
1. Quando sai uma versão nova, o PS4 mostra uma notificação e a página mostra o cartão
   **"Versão X disponível"**. Para procurar na hora, use **Opções → Procurar atualização** (o botão azul). **Pela TV:** o cartão da versão nova também aparece na tela do app, com as novidades (role com as setas ou o analógico direito); aperte **✕** para baixar e **✕** de novo para instalar. A página também procura sozinha ao abrir, se a última procura tiver mais de 1 hora.
2. Toque em **Baixar a atualização**. O pkg vai para `/data/pkg`, e o app confere o SHA-256.
3. Toque em **Instalar agora**. O app fecha, o serviço de fundo tira a versão antiga e instala a nova, e o PS4
   avisa **"PS4DM atualizado"**. Abra o app de novo.

**Do jeito manual:**
1. Copie o `PS4DM-<versão>.pkg` novo para o PS4 (por exemplo, para `/data/pkg` ou para o SSD).
2. **Apague o app antigo** no menu do PS4: o instalador do GoldHEN responde "already installed" se ele
   ainda estiver lá.
3. Instale o novo pelo **GoldHEN → Debug Settings → Package Installer** e abra.

A fila de downloads, o histórico, as configurações e a chave do TorBox **não se perdem**: ficam em
`/data/ps4dm`, fora do app. O serviço de fundo antigo é trocado pelo novo sozinho, assim que nenhum
download estiver rodando.

Como publicar uma versão para o aviso encontrar: `docs/ATUALIZACOES.md`.

## ❓ Perguntas frequentes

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

Teste o **mesmo link** no navegador do PC ou do celular. Se o arquivo começa a baixar ali, o link está bom: **cancele
o download no navegador** (era só para testar) e mande o log. Se
aparece "arquivo não encontrado", "removido", "expirado", erro 404 ou limite de downloads, **o link está quebrado** e
o app não tem como baixar. Veja os detalhes em "Links diretos e indiretos".

**O "Apagar o compactado" apaga o PKG?**

Não. Ele apaga o **ZIP/RAR/7z depois de extrair**. O PKG fica até a instalação terminar.

**Preciso ativar o GoldHEN toda vez?**

Sim, depois de cada vez que o PS4 é ligado ou reiniciado, e **antes** de abrir o app. Sem ele, o serviço de fundo não
inicia, e o app pode fechar com erro.

## Problemas? Mande o log
Na página, abra a aba **Log** e toque em **Copiar log**. Os arquivos também ficam no PS4, em
`/data/ps4dm/ps4dm.txt` (app) e `/data/ps4dm/daemon.txt` (serviço de fundo).

## Para quem desenvolve

### Compilar no PC (Ubuntu no WSL)
```
sudo apt update && sudo apt install -y build-essential python3 unzip libssl-dev pkg-config
make
make test          # testes de unidade (0 falhas antes de cada entrega)
make test-arc      # extração: gera RAR/7z/zip/tar de teste e compara
make test-zip
PS4DM_HOME=$HOME/ps4dm-teste ./build/host/ps4dm_host   # abre http://127.0.0.1:8130
```

### Gerar o pkg do PS4
```
cd daemon/ps4dm-daemon && PS4_PAYLOAD_SDK=/opt/ps4-payload-sdk/ps4-payload-sdk make   # o daemon
cd ~/PS4-Download-Manager && sh tools/build-ps4.sh                                     # o app, com o daemon embutido
```

### Arquitetura em uma linha por parte
- **App** (`src/main.c`, OpenOrbis): tela da TV, página web (`src/web.c`, `web/index.html` embutido) e TorBox.
  Quando o daemon está vivo, o app fica "passivo": mostra a fila dele e manda comandos por arquivos em
  `/data/ps4dm/inbox`.
- **Daemon** (`daemon/ps4dm-daemon`, ps4-payload-sdk): baixa (`src/dl.c`), extrai (`src/extract.c`,
  `src/arc_*.c`) e instala. Vai embutido no pkg e sobe sozinho pela porta 9090 do GoldHEN.
- **Rede no console:** DNS próprio (`src/dns.c`) e TLS 1.2 próprio (`src/tls.c`, `src/x509.c`) com
  121 raízes da Mozilla.
- **Resolvedores de sites:** `src/resolve.c`.
- **Memória:** o `malloc` do daemon tem só ~4 MB; blocos grandes vêm do `mmap` (`src/bigmem.h`).
- **Estado compartilhado:** app e daemon gravam `settings.json`, `history.json` e `extractions.json` em
  `/data/ps4dm`; cada um relê o arquivo quando o outro muda (impressão digital do conteúdo, `file_sig`,
  porque o `stat` do console não é confiável).
- **Versão do pkg:** `tools/build-ps4.sh` grava `APP_VER` = MENOR.PATCH (0.16.45 → `16.45`).
- **Aviso de atualização** (`src/update.c`; troca feita pelo daemon em `src/pkg_probe.c`): como funciona, como
  publicar uma versão no GitHub e como testar com o app descartável (`PS4DM_TEST=1`): `docs/ATUALIZACOES.md`.

## Origem e licença
**PS4 Download Manager** — criado por **Kelvin Ries** (2026). No X: [@KelvinRies_](https://x.com/KelvinRies_).

Derivado do [PS5 Download Manager](https://github.com/jpemendonca/PS5-Download-Manager) de jpemendonca
(GPL-3.0), modificado e adaptado para PS4 por Kelvin Ries em 2026. Este projeto continua sob a
**GPL-3.0** (veja `LICENSE`).

Use o app para baixar arquivos que você tem o direito de baixar.

## Créditos

![Créditos: PS5 Download Manager de jpemendonca → PS4 Download Manager](docs/images/creditos.png)

Este projeto só existe porque **[jpemendonca](https://github.com/jpemendonca)** criou e publicou como software livre o
**[PS5 Download Manager](https://github.com/jpemendonca/PS5-Download-Manager)**. A ideia, a página web e a base do
código vêm de lá. Se você tem um PS5, use e apoie o projeto original.

Também usados: [OpenOrbis Toolchain](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain) (app),
[ps4-payload-sdk](https://github.com/ps4-payload-dev/sdk) (serviço de fundo), GoldHEN (instalação de pacotes e
carregamento do serviço) e os certificados raiz da Mozilla (HTTPS).

## Problemas ou ideias

Abra uma **[Issue](../../issues/new/choose)** e cole o log (página do app → aba **Log** → **Copiar log**). Não cole
chaves, senhas nem links particulares.

---

### English

A download manager for **PS4 with GoldHEN**: big downloads straight to the console, driven from your phone or PC,
with parallel connections, a queue, resume, ZIP/RAR/7z extraction and PKG install. You can play while it works:
downloads, extraction and installs go on with the app closed, thanks to a background service. The phone/PC page
needs the app open.

- **Install:** get `PS4DM-<version>.pkg` from the [latest release](../../releases/latest) and install it with
  **GoldHEN → Debug Settings → Package Installer**. Open the app and browse to the address shown on the TV.
- **Updates:** the app tells you when a new version is out, downloads it, checks its SHA-256 and swaps it in. Your
  queue and settings stay.
- **Tested and working (GoldHEN):** firmware 9.00 (user), PS4 Pro 13.04 (author), PS4 Slim 14.02 and PS4 Pro 14.04 (users). 14.xx works since 0.16.53. Other firmwares and models are untested.
- **Updates:** from 0.16.45 on, new versions show up on your TV and on the page. On 0.16.44 or older, install the latest by hand once.
- **Rest mode:** downloads do NOT run while the PS4 is in rest mode (it stops GoldHEN's programs). To download overnight, set *Power Saving Settings → Set Time Until PS4 Enters Rest Mode* to *Do Not Put in Rest Mode*; turning off just the TV is fine. After waking up, open the app and the download resumes.
- **PS4 looks frozen (PS button and controller dead)?** Before a forced shutdown, plug the controller in with a **USB cable** and press PS, try another controller, or navigate with the **PS Remote Play** / **PlayStation App** on your phone. If something responds, the PS4 is alive and the problem is the controller. If nothing does, shut down and send the log (`/data/ps4dm/ps4dm.txt` and `daemon.txt`) on [Issue #6](https://github.com/kelvinries/PS4-Download-Manager/issues/6) before opening the app again.
- **"It's downloading again" in the PS4's Downloads tab?** That's normal: the app installs the PKG through the PS4's own installer, which always shows there. It's installing the file that's already on the drive, without using the internet. Don't put the PS4 in rest mode during the install: it's quick, so wait for it to finish.
- **Download failed? Test the link first.** Open the same link in your PC or phone browser. If the file starts downloading there, the link is fine: cancel that download (it was just a test) and send us the log. If you see "file not found", "removed", "expired", a 404 or a download limit, the link is broken and the app can't download it. Page links (VikingFile, MediaFire, 1fichier, Mega, Google Drive...) are handled by the app on known sites; for others, use TorBox, the PC browser extension or paste the final link.
- **Download (always the latest):** [PS4DM.pkg](https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg) · [latest release](https://github.com/kelvinries/PS4-Download-Manager/releases/latest)
- **Credits:** PS4 version by [Kelvin Ries](https://github.com/kelvinries) ([@KelvinRies_ on X](https://x.com/KelvinRies_)), based on jpemendonca's [PS5 Download Manager](https://github.com/jpemendonca/PS5-Download-Manager).
  GPL-3.0.
