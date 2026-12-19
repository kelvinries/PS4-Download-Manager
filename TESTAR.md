# 🧪 Como testar o PS4DM Teste / How to test PS4DM Teste

> **Versão para PS4 criada por [Kelvin Ries](https://github.com/kelvinries).** No X: [@KelvinRies_](https://x.com/KelvinRies_)

[🇧🇷 Português](#-português) · [🇺🇸 English](#-english)

---

## 🇧🇷 Português

Obrigado por testar! Você **não precisa entender de programação**. Abaixo tem:
1. a **lista simples** de tarefas;
2. **o que é a linha `cpu check`** e por que ela importa tanto;
3. **como pegar os dados** que preciso, passo a passo;
4. **como mandar** o resultado.

Baixe a versão de teste mais nova em **[Releases](https://github.com/kelvinries/PS4-Download-Manager/releases)**: é a marcada como **Pre-release**, com nome `teste-v…`.

### 1. Lista simples de tarefas

Não precisa fazer tudo. Marque ✅ (deu certo), ❌ (deu errado) ou ⏭️ (não fiz).

**Antes de começar:** reinicie o PS4, carregue o GoldHEN e abra o app **PS4DM Teste**.

**📺 Abrir o app**
- [ ] 1. O app abriu e a TV mostrou o endereço para abrir no celular?
- [ ] 2. Abri esse endereço no celular (ou no PC) e a página carregou?
- [ ] 3. **Peguei a linha `cpu check`** (veja a [parte 3](#3-como-pegar-os-dados)). **É a tarefa mais importante.**

**⬇️ Baixar**
- [ ] 4. Colei o link de um jogo na caixa da página. Apareceu uma mensagem embaixo dizendo se o link funciona?
- [ ] 5. Toquei em baixar e o download começou. **Qual velocidade apareceu?** ______ MB/s
- [ ] 6. Comecei **dois downloads ao mesmo tempo**. Os dois andaram?
- [ ] 7. Toquei em **Pausar**, esperei um minuto e toquei em **Continuar**. Voltou de onde parou?
- [ ] 8. *(Se tiver pendrive ou HD externo)* Baixei um jogo de **mais de 20 GB** nele. A velocidade continuou boa até o fim?

**🎮 Usar o PS4 enquanto baixa**
- [ ] 9. Abri um jogo enquanto baixava. O jogo ficou **normal** (✅) ou **lento** (❌)?
- [ ] 10. Apertei o botão PS para sair do app. Na página do celular apareceu um **aviso laranja** dizendo que os downloads continuam?
- [ ] 11. Deixei o app aberto por **1 hora**. Os menus do PS4 continuaram normais, sem travar?

**🌐 Idioma e instalação**
- [ ] 12. Troquei o idioma na página (PT/EN). As mensagens da TV mudaram junto?
- [ ] 13. Quando o download terminou, toquei em **Instalar**. O jogo apareceu no PS4?

### 2. O que é a linha `cpu check`

Quase todo site de download usa **HTTPS**, uma conexão criptografada. Para gravar o jogo, o PS4 precisa **descriptografar** cada pedaço que chega, e isso gasta processador. Quanto mais processador o download gasta, mais lento ficam os jogos abertos e menos velocidade sobra em internet rápida.

O processador do PS4 tem **instruções especiais** que fazem essa descriptografia **cerca de 10 vezes mais rápido**: o **AES-NI** e o **PCLMUL**. A versão de teste passou a usá-las. Mas, antes de usar, **ela confere se o seu PS4 tem essas instruções e se a resposta sai certa**. Se algo não bater, ela volta sozinha ao jeito antigo.

O resultado dessa conferência vira **duas linhas no log**, que começam com `cpu check:`. Elas aparecem **toda vez que o app abre**:

```
cpu check: cpu AuthenticAMD family 0x16 model 0x41: AES-NI yes, PCLMUL yes, SSSE3 yes, SSE4.1 yes, AVX yes; AES-NI runs, FIPS-197 ok, 1166 MB/s; PCLMUL runs, test ok, 695 M/s in a chain
cpu check: HTTPS decryption by the CPU's AES-NI/PCLMUL instructions (same answer as the software, checked)
```

**Como ler:**
- **`family 0x16 model 0x…`**: o modelo do processador. Muda entre PS4 Fat, Slim e Pro, e é por isso que preciso de **todos os modelos**.
- **`AES-NI yes, PCLMUL yes`**: o processador tem as instruções.
- **`FIPS-197 ok` e `test ok`**: a conta deu o resultado certo.
- **`1166 MB/s`**: a velocidade da descriptografia nesse PS4. O jeito antigo dava uns 95 MB/s.
- A segunda linha diz o que ficou valendo:
  - **`by the CPU's AES-NI/PCLMUL instructions`**: ✅ o modo novo e rápido está ligado;
  - **`in software`**: o modo antigo (o download funciona do mesmo jeito, só gasta mais processador). **Me avise**, porque quero saber em que modelo isso acontece.

**Se o app fechar sozinho logo ao abrir, me avise também.** Isso é exatamente o que este teste quer descobrir.

### 3. Como pegar os dados

#### Jeito fácil: pela página do app (sem instalar nada)
1. Abra o **PS4DM Teste** no PS4 e espere uns **10 segundos** (só na primeira vez).
2. No celular ou no PC, abra o endereço que aparece na TV (algo como `http://192.168.x.x:8130`).
3. Lá embaixo na página, toque em **Log**.
4. Toque em **Copiar log**.
5. Cole num **[pastebin.com](https://pastebin.com)**, toque em *Create New Paste* e me mande o link. Também pode colar direto no formulário do GitHub.

> 📌 **Desde a 0.0.64**, a aba Log mostra sempre, **no topo**, uma caixa "Este PS4" com a versão e as duas linhas do `cpu check`. O "Copiar log" leva essa caixa junto, a qualquer hora.
>
> ⏱️ **Na 0.0.63 ou mais antiga**, copie **logo depois de abrir o app**: a aba mostra só a parte mais recente do log, e as linhas do `cpu check` saem dela depois de algumas horas. Se não achar, feche e abra o app de novo.

#### Jeito completo: pelo FTP (quando algo deu errado)
A aba Log mostra só o log do app. Downloads, instalações e atualizações ficam no log do **serviço de fundo** (`daemon.txt`), que só sai pelo FTP:
1. No PS4, abra o menu do **GoldHEN** e, em **Server Settings**, ligue o **FTP Server**.
2. No PC, abra um programa de FTP (como o **[FileZilla](https://filezilla-project.org)**) ou um app de FTP no celular.
3. Conecte com:
   - **Host:** o IP do PS4 (o mesmo da TV, sem o `:8130`);
   - **Porta:** `2121`;
   - **Usuário e senha:** deixe em branco.
4. Entre na pasta **`/data/ps4dm/`** e copie os arquivos **`ps4dm.txt`** e **`daemon.txt`**.
5. Arraste os dois para o formulário do GitHub, ou cole no pastebin e me mande o link.

#### Os dados do seu PS4
- **Modelo:** Fat, Slim ou Pro. Não sabe? Olhe o código na etiqueta atrás ou embaixo do PS4: **CUH-10xx, 11xx ou 12xx** = Fat; **CUH-2xxx** = Slim; **CUH-7xxx** = Pro.
- **Versão do sistema:** **Configurações → Sistema → Informações do sistema → Software do sistema**.
- **Versão do GoldHEN:** aparece na notificação quando o GoldHEN carrega (ex.: `GoldHEN v2.4b18`).
- **Internet:** cabo, Wi-Fi 5 GHz ou Wi-Fi 2.4 GHz (se não souber, diga só "Wi-Fi").

### 4. Como mandar

- **Com conta no GitHub:** use o **[formulário de relatório de teste](https://github.com/kelvinries/PS4-Download-Manager/issues/new?template=teste.yml)**.
- **Sem GitHub (X, WhatsApp):** copie, preencha e mande:

```
PS4DM Teste (versão):
Modelo (Fat/Slim/Pro):
Sistema e GoldHEN:
Internet (cabo / Wi-Fi):
Linha cpu check (cole as 2 linhas):
Tarefas (número + ✅/❌/⏭️):
Velocidade (MB/s):
O que deu errado:
Link do log (pastebin):
```

> 🔒 **Antes de mandar um log**, apague o seu IP, chaves (TorBox, Real-Debrid), senhas e links particulares.
>
> 🎮 **O PS4 parece travado?** Antes de desligar, ligue o controle no **cabo USB** ou use **outro controle**. Muitas vezes é só o controle que desconectou, e o app continua funcionando.

---

## 🇺🇸 English

Thanks for testing! You **don't need to know programming**. Below you'll find:
1. the **simple task list**;
2. **what the `cpu check` line is** and why it matters so much;
3. **how to get the data** I need, step by step;
4. **how to send** the results.

Get the newest test build from **[Releases](https://github.com/kelvinries/PS4-Download-Manager/releases)**: it's the one marked **Pre-release**, named `teste-v…`.

### 1. Simple task list

You don't have to do everything. Mark ✅ (worked), ❌ (didn't work) or ⏭️ (didn't do it).

**Before you start:** restart the PS4, load GoldHEN and open the **PS4DM Teste** app.

**📺 Opening the app**
- [ ] 1. Did the app open, with the TV showing the address to open on your phone?
- [ ] 2. I opened that address on my phone (or PC). Did the page load?
- [ ] 3. **I got the `cpu check` lines** (see [part 3](#3-how-to-get-the-data)). **This is the most important task.**

**⬇️ Downloading**
- [ ] 4. I pasted a game link in the page's box. Did a message appear below it saying whether the link works?
- [ ] 5. I tapped download and it started. **What speed did it show?** ______ MB/s
- [ ] 6. I started **two downloads at the same time**. Did both move?
- [ ] 7. I tapped **Pause**, waited a minute and tapped **Resume**. Did it go on from where it stopped?
- [ ] 8. *(If you have a USB drive or external HDD)* I downloaded a game **over 20 GB** to it. Did the speed stay good to the end?

**🎮 Using the PS4 while downloading**
- [ ] 9. I opened a game while downloading. Was the game **normal** (✅) or **slow** (❌)?
- [ ] 10. I pressed the PS button to leave the app. Did the phone page show an **orange notice** saying downloads keep going?
- [ ] 11. I left the app open for **1 hour**. Did the PS4 menus stay normal, without freezing?

**🌐 Language and installing**
- [ ] 12. I switched the language on the page (PT/EN). Did the TV's messages change too?
- [ ] 13. When the download finished, I tapped **Install**. Did the game show up on the PS4?

### 2. What the `cpu check` line is

Almost every download site uses **HTTPS**, an encrypted connection. To save the game, the PS4 has to **decrypt** every piece that arrives, and that costs CPU. The more CPU a download uses, the slower open games get and the less speed is left on fast internet.

The PS4's processor has **special instructions** that do this decryption **about 10 times faster**: **AES-NI** and **PCLMUL**. The test build now uses them. But first **it checks that your PS4 has them and that the answer comes out right**. If anything doesn't match, it goes back to the old way by itself.

The result of that check becomes **two lines in the log**, starting with `cpu check:`. They're written **every time the app opens**:

```
cpu check: cpu AuthenticAMD family 0x16 model 0x41: AES-NI yes, PCLMUL yes, SSSE3 yes, SSE4.1 yes, AVX yes; AES-NI runs, FIPS-197 ok, 1166 MB/s; PCLMUL runs, test ok, 695 M/s in a chain
cpu check: HTTPS decryption by the CPU's AES-NI/PCLMUL instructions (same answer as the software, checked)
```

**How to read them:**
- **`family 0x16 model 0x…`**: the processor model. It differs between PS4 Fat, Slim and Pro, which is why I need **every model**.
- **`AES-NI yes, PCLMUL yes`**: the processor has the instructions.
- **`FIPS-197 ok` and `test ok`**: the math gave the right result.
- **`1166 MB/s`**: the decryption speed on that PS4. The old way gave about 95 MB/s.
- The second line says what is in use:
  - **`by the CPU's AES-NI/PCLMUL instructions`**: ✅ the new, fast mode is on;
  - **`in software`**: the old mode (downloads work the same, they just use more CPU). **Tell me**, because I want to know which model does this.

**If the app closes by itself right after opening, tell me too.** That's exactly what this test is meant to find.

### 3. How to get the data

#### Easy way: from the app's page (nothing to install)
1. Open **PS4DM Teste** on the PS4 and wait about **10 seconds** (only the first time).
2. On your phone or PC, open the address shown on the TV (something like `http://192.168.x.x:8130`).
3. At the bottom of the page, tap **Log**.
4. Tap **Copy log**.
5. Paste it on **[pastebin.com](https://pastebin.com)**, tap *Create New Paste* and send me the link. You can also paste it straight into the GitHub form.

> 📌 **Since 0.0.64**, the Log tab always shows a "This PS4" box **at the top** with the version and both `cpu check` lines. "Copy log" takes that box along, at any time.
>
> ⏱️ **On 0.0.63 or older**, copy **right after opening the app**: the tab shows only the most recent part of the log, and the `cpu check` lines scroll out after a few hours. If you can't find them, close and reopen the app.

#### Full way: over FTP (when something went wrong)
The Log tab shows only the app's log. Downloads, installs and updates are in the **background service's** log (`daemon.txt`), which only comes out over FTP:
1. On the PS4, open the **GoldHEN** menu and, under **Server Settings**, turn on the **FTP Server**.
2. On your PC, open an FTP program (like **[FileZilla](https://filezilla-project.org)**) or an FTP app on your phone.
3. Connect with:
   - **Host:** the PS4's IP (the same as on the TV, without `:8130`);
   - **Port:** `2121`;
   - **User and password:** leave them empty.
4. Go to the **`/data/ps4dm/`** folder and copy **`ps4dm.txt`** and **`daemon.txt`**.
5. Drag both into the GitHub form, or paste them on pastebin and send me the link.

#### Your PS4's details
- **Model:** Fat, Slim or Pro. Not sure? Look at the code on the label on the back or bottom of the PS4: **CUH-10xx, 11xx or 12xx** = Fat; **CUH-2xxx** = Slim; **CUH-7xxx** = Pro.
- **System version:** **Settings → System → System Information → System Software**.
- **GoldHEN version:** shown in the notification when GoldHEN loads (e.g. `GoldHEN v2.4b18`).
- **Internet:** cable, Wi-Fi 5 GHz or Wi-Fi 2.4 GHz (if you don't know, just say "Wi-Fi").

### 4. How to send

- **With a GitHub account:** use the **[test report form](https://github.com/kelvinries/PS4-Download-Manager/issues/new?template=teste.yml)**.
- **Without GitHub (X, WhatsApp):** copy, fill in and send:

```
PS4DM Teste (version):
Model (Fat/Slim/Pro):
System and GoldHEN:
Internet (cable / Wi-Fi):
cpu check lines (paste both):
Tasks (number + ✅/❌/⏭️):
Speed (MB/s):
What went wrong:
Log link (pastebin):
```

> 🔒 **Before sending a log**, remove your IP, keys (TorBox, Real-Debrid), passwords and private links.
>
> 🎮 **PS4 looks frozen?** Before turning it off, plug the controller in with a **USB cable** or use **another controller**. Often it's just the controller disconnecting, and the app keeps working.
