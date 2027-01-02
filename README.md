# PS4 Download Manager

> 🌍 🇧🇷 **Português** (original) · 🇹🇷 [Türkçe](README.tr.md)

Gerenciador de downloads para **PS4 com GoldHEN**. Você abre uma página no celular ou no PC, cola um
link e o próprio console baixa o arquivo, com várias conexões ao mesmo tempo. Ele também extrai
arquivos compactados e instala os PKGs de dentro, sozinho.

Versão para PS4 criada por **Kelvin Ries** ([@KelvinRies_ no X](https://x.com/KelvinRies_)). Versão atual: **0.16.62** (veja `src/version.h`).

- **Baixar o app (sempre a versão mais nova):** [PS4DM.pkg](https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg) · [página da última versão](https://github.com/kelvinries/PS4-Download-Manager/releases/latest)
- **Guia completo para quem vai usar:** [`docs/GUIA.md`](docs/GUIA.md)
- **Roteiros para vídeos tutoriais:** [`docs/ROTEIROS-VIDEO.md`](docs/ROTEIROS-VIDEO.md)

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

**4. Abra o app.** A TV mostra o **endereço** (por exemplo `http://192.168.1.80:8130`).

**5. No PC,** digite esse endereço no navegador e pronto: cole um link e clique em **Baixar**.

**Extras do PC:**
- **Extensão do navegador:** manda para o PS4 os links dos sites que você abre no PC. Baixe o
  [PS4DM-extensao.zip](https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM-extensao.zip) ([como instalar: Guia, seção 16](docs/GUIA.md#16-extensão-para-o-navegador-do-pc)).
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

**4. Abra o app.** A TV mostra um **QR code**.

**5. No celular,** aponte a câmera para o QR code, toque no link e pronto: cole um link e toque em **Baixar**.

> **Dica:** o celular precisa estar no **mesmo Wi‑Fi** do PS4, não nos dados móveis.

---

> **A página pediu um código?** Digite os 4 dígitos que aparecem na TV. Isso acontece na versão 0.16.61 e
> anteriores, ou se você ligou o código no card **Segurança**.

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
> - PS4 Pro, firmware **14.04** (usuário, [Issue #1](../../issues/1));
> - PS4, firmware **14.05** (usuário, desde a 0.16.61).
>
> 14.xx funciona desde a 0.16.53. Em outras firmwares e modelos o app ainda não foi testado: pode funcionar, mas
> não há garantia.
> Se você testar, conte o modelo, a firmware e o resultado numa [Issue](../../issues/new/choose).

## O que ele faz

### Downloads
- HTTP e HTTPS com até 64 conexões (o padrão é 32), **pausar e continuar** (inclusive depois de desligar o console),
  fila, limite de velocidade, horário para começar e 1 a 3 downloads ao mesmo tempo.
- **HTTPS leve:** a descriptografia usa as instruções AES-NI e PCLMUL do processador do PS4, cerca de 10× mais leve
  que antes. Sobra processador para o jogo aberto e para a internet rápida.
- **32 conexões divididas entre os downloads:** com 1 download ele usa todas; com 2, 16 cada. Quando um termina, os
  outros ganham as conexões dele. O botão **Conexões** do cartão muda o número de um download sem perder nada. No **Wi-Fi fraco** (todo PS4 Fat no Wi-Fi é 2.4 GHz), escolha **8** na caixinha **Conexões**, acima do botão Baixar (fica salvo no PS4): a velocidade fica parecida e a internet da casa não sofre ([tabela no Guia](docs/GUIA.md#quantas-conexões-usar)).
- **O link se testa sozinho:** cole o link e, em 1 segundo, a página diz se ele funciona (com nome e tamanho), se
  está quebrado, se é só uma página do site ou o motivo dado pelo próprio site. Nada é baixado.
- **Continuar sem gastar o link:** ao pausar e continuar, o app tenta primeiro o link do arquivo que já tinha, sem
  passar pela página do site de novo (evita captcha e links de uso único gastos).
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

> 🧪 **Deu erro? Cole o link e veja o teste automático.** Muitas falhas são do link, não do app. Ao colar um link
> na caixa, a página o testa sozinha, sem baixar nada, e diz embaixo: ✅ funcionando (com nome e tamanho),
> ❌ quebrado, 📄 é uma página do site, ⏳ o site está limitando, ou ⚠️ o motivo que o próprio site deu.
> Quer conferir também fora do app? Abra o **mesmo link** no navegador do PC ou do celular:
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
- Embaixo do link aparece **Usar o TorBox**. Quando o TorBox aceita aquele site, aparece uma dica (a caixa não é
  marcada sozinha: você escolhe).
- **Troca automática** (em *Opções*, desligada de fábrica desde a 0.16.58): se um link abrir uma página, ou baixar a menos
  de 1 MB/s com muito pela frente, o download vai sozinho para o TorBox, se ele aceitar o site. Sem
  chave salva, nada muda.

### Extrair e instalar
- Marque **"Ao terminar: extrair e instalar"**. Um `.pkg` é instalado. Um compactado é extraído numa
  pasta nova, e os PKGs de dentro são instalados na ordem: jogo, atualização e depois DLC.
- **Em partes** (`.part1.rar`, `.7z.001`, `.z01`…): o app espera **todas** as partes, inclusive as
  pausadas, e extrai uma vez só.
- Formatos: **RAR5** (com senha, sólido, em volumes), **7z** (LZMA/LZMA2, BCJ/BCJ2, delta, AES-256),
  **zip/zip64** (com senha clássica), **tar**, **tar.gz**, **tar.xz**, **gz** e **xz**. **RAR4**
  (o formato antigo, também em `.rar` + `.r00`, `.r01`…) só quando o arquivo foi guardado **sem compressão** e sem
  senha (0.16.62 em diante).
- Verificado no console: RAR5 de 6,2 GB (janela de 32 MB), RAR5 de 1,6 GB com senha e RAR4 sem compressão de
  31,4 GB em 90 partes.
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
- **8 temas** (0.16.62 em diante): Clássico, Anime, Ouro, Azul, Aurora, Rubi, Painel e Ondas. O botão **Temas** da
  página troca a página, a TV e a abertura.
- **Acompanhar com o app fechado** (0.16.62 em diante): a página continua mostrando o progresso, só para olhar.
- **Proteção da página** com um código de 4 dígitos mostrado na TV (opcional, vem desligada).
- Página, TV e avisos em **português, inglês e turco** (turco por [korayaclan](https://github.com/korayaclan)). Quer o app no seu idioma? Veja a [Issue #10](https://github.com/kelvinries/PS4-Download-Manager/issues/10).

## Limites conhecidos
- **Captcha não é contornado** (é de propósito). Use o TorBox, a extensão do PC ou o link final.
- A **página não usa HTTPS**: use só em rede de confiança. Quem estiver na mesma rede abre a página só com
  o endereço. Se a rede for dividida com outras pessoas, ligue o código de 4 dígitos no card **Segurança**; ele só
  afasta curiosos.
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

> ⚠️ **Vindo da 0.16.53 ou anterior? Reinicie o PS4 antes de atualizar.** Nessas versões, quem faz a troca
> desinstala a versão antiga antes de conferir a nova. Com o PS4 ligado há muitas horas, pode faltar memória e o app
> sumir. Se acontecer, instale o [PS4DM.pkg](https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg)
> pelo Package Installer do GoldHEN: seus dados continuam. A partir da 0.16.54, a troca confere tudo antes de
> desinstalar.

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

Cole o link na caixa da página e espere 1 segundo: o **teste automático** diz embaixo se ele funciona, se está
quebrado, se é uma página do site ou o motivo que o site deu, sem baixar nada. Para conferir fora do app, teste o
**mesmo link** no navegador do PC ou do celular. Se o arquivo começa a baixar ali, o link está bom: **cancele
o download no navegador** (era só para testar) e mande o log. Se
aparece "arquivo não encontrado", "removido", "expirado", erro 404 ou limite de downloads, **o link está quebrado** e
o app não tem como baixar. Veja os detalhes em "Links diretos e indiretos".

**O "Apagar o compactado" apaga o PKG?**

Não. Ele apaga o **ZIP/RAR/7z depois de extrair**. O PKG fica até a instalação terminar.

**Preciso ativar o GoldHEN toda vez?**

Sim, depois de cada vez que o PS4 é ligado ou reiniciado, e **antes** de abrir o app. Sem ele, o serviço de fundo não
inicia, e o app pode fechar com erro.

## Problemas? Envie um relatório
Apareceu uma mensagem de erro ou um número (como **403** ou **404**)? Veja primeiro
**[Mensagens de erro: o que querem dizer e o que fazer](docs/ERROS.md)**.

Na página, abra a aba **Log** e toque em **Enviar relatório** (0.16.55 em diante): escreva numa frase o que
aconteceu e toque em **Enviar**. Vão a versão, a firmware, o modelo, o espaço livre e os logs, **já limpos** (dos
links ficam só o site e o nome do arquivo; IPs de fora da rede de casa, senhas, cookies e chaves são apagados).
O relatório vai, pelo PS4, a um serviço do desenvolvedor no Cloudflare e fica numa issue de um repositório
**privado** no GitHub: só o desenvolvedor vê, e o relatório só sai quando você toca em **Enviar**. Quer resposta?
Deixe seu @ do X ou e-mail no campo opcional de contato (0.16.56 em diante); em branco, fica anônimo.
[Detalhes no Guia, seção 21](docs/GUIA.md#21-como-pedir-ajuda-mandar-o-log).

Prefere mandar você mesmo? **Copiar log** copia tudo (sem limpar). Os arquivos também ficam no PS4, em
`/data/ps4dm/ps4dm.txt` (app) e `/data/ps4dm/daemon.txt` (serviço de fundo).

## 🔒 Privacidade: a contagem de usuários
A partir da **0.16.62**, o app faz uma **contagem anônima** para sabermos quantos PS4 usam o PS4DM. Ele envia só:
- a versão do app (e se é a oficial ou a Teste);
- a firmware do PS4;
- a data da última contagem.

**Não vão** links, nomes de jogos ou arquivos, conta da PSN nem número de série, e o app não cria nenhum código para
identificar você. O servidor guarda só totais por dia, semana e mês.

**Não quer participar?** Na página do app, abra **Segurança** e toque em **Desligar a contagem**. Tudo continua
funcionando igual. [Detalhes no Guia, seção 17](docs/GUIA.md#contagem-anônima-de-usuários-01662-em-diante).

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
cd daemon/ps4dm-daemon && PS4_PAYLOAD_SDK=/opt/ps4-payload-sdk/ps4-payload-sdk make   # o daemon (SDK com daemon/sdk-patches)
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
- **Diário técnico** com todas as decisões e testes no console: `daemon/README.md`.

## Origem e licença
**PS4 Download Manager** — criado por **Kelvin Ries** (2026). No X: [@KelvinRies_](https://x.com/KelvinRies_).

Derivado do [PS5 Download Manager](https://github.com/jpemendonca/PS5-Download-Manager) de jpemendonca
(GPL-3.0), modificado e adaptado para PS4 por Kelvin Ries em 2026. Este projeto continua sob a
**GPL-3.0** (veja `LICENSE`).

### Colaboradores
- 🇹🇷 **Tradução para o turco:** [korayaclan](https://github.com/korayaclan) ([@kryaclan](https://x.com/kryaclan) no X),
  o **primeiro colaborador da comunidade** do projeto (0.16.56, [#9](https://github.com/kelvinries/PS4-Download-Manager/pull/9)
  e [#11](https://github.com/kelvinries/PS4-Download-Manager/pull/11)). Muito obrigado!

Quer colaborar com uma tradução? Veja a [Issue #10](https://github.com/kelvinries/PS4-Download-Manager/issues/10).

Use o app para baixar arquivos que você tem o direito de baixar.
