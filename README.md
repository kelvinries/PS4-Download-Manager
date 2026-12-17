# PS4 Download Manager

Gerenciador de downloads para **PS4 com GoldHEN**. Baixe arquivos grandes direto no console, pelo celular ou
pelo PC, com várias conexões, fila, retomada, extração (ZIP, RAR, 7z) e instalação de PKG.

*Download manager for PS4 consoles with GoldHEN. English summary at the end.*

Este repositório guarda **os pacotes prontos** (`.pkg`), o código-fonte de cada versão e as notas das versões.

## Baixar

Abra a **[última versão](../../releases/latest)** e baixe o `PS4DM-<versão>.pkg`.

Opcional: confira o arquivo com o `.sha256` que está ao lado dele:

```sh
sha256sum -c PS4DM-<versão>.pkg.sha256
```

## Instalar pela primeira vez

1. Ative o **GoldHEN** no PS4.
2. Copie o `PS4DM-<versão>.pkg` para a raiz de um pendrive (exFAT ou FAT32), ou para `/data/pkg` por FTP.
3. No PS4, abra **GoldHEN → Debug Settings → Package Installer**, escolha o pacote e instale.
4. Abra o **PS4 Download Manager** pela tela inicial.
5. A TV mostra um endereço (`http://<ip-do-ps4>:8130`) e um QR code. Abra no celular ou no PC da mesma rede.

## Atualizações

Da versão com o aviso ligado em diante, o app **avisa sozinho** quando sai uma versão nova:
1. O PS4 mostra a notificação e a página mostra o cartão **"Versão X disponível"**.
2. Toque em **Baixar a atualização**. O app confere o arquivo (SHA-256).
3. Toque em **Instalar agora**. O app fecha, a versão antiga sai, a nova entra, e o PS4 avisa
   **"PS4DM atualizado"**.

Seus downloads, histórico e configurações **continuam**: ficam em `/data/ps4dm`, fora do app.

**Para atualizar do jeito manual:** apague o app antigo no menu do PS4 e instale o pkg novo pelo Package
Installer. Sem apagar antes, o PS4 responde "already installed".

## Guia completo

O passo a passo de tudo (TorBox, extração, instalar PKG, extensão do navegador, problemas comuns) está no
`docs/GUIA.md`, dentro do `PS4DM-<versão>-source.zip` de cada versão.

## Problemas ou ideias

Abra um **[Issue](../../issues/new/choose)**. Para um problema, mande o log: na página do app, aba **Log** →
**Copiar log**.

## Código-fonte e licença

O PS4 Download Manager foi criado por **Kelvin Ries** (2026). Ele é derivado do
[PS5 Download Manager](https://github.com/jpemendonca/PS5-Download-Manager), de jpemendonca, e segue sob a
**GPL-3.0**. Cada versão traz o código completo no `PS4DM-<versão>-source.zip`.

Use o app só para baixar arquivos que você tem o direito de baixar.

---

### English

A download manager for **PS4 with GoldHEN**: big downloads straight to the console, driven from your phone or PC,
with parallel connections, a queue, resume, ZIP/RAR/7z extraction and PKG install.

- **Install:** get `PS4DM-<version>.pkg` from the [latest release](../../releases/latest) and install it with
  **GoldHEN → Debug Settings → Package Installer**. Open the app and browse to the address shown on the TV.
- **Updates:** the app tells you when a new version is out, downloads it, checks its SHA-256 and swaps it in. Your
  queue and settings stay.
- **Source:** every release carries `PS4DM-<version>-source.zip` (GPL-3.0). Based on jpemendonca's PS5 Download
  Manager.




<img width="2880" height="1800" alt="instalar-pkg" src="https://github.com/user-attachments/assets/cad1436e-adf3-4008-9ab5-90e146fa5208" />
<img width="3200" height="1040" alt="creditos" src="https://github.com/user-attachments/assets/499039f9-2574-41cb-bb0b-b6d14a244cc3" />
<img width="3200" height="1280" alt="como-funciona" src="https://github.com/user-attachments/assets/2c58430f-eb3b-466c-b37a-7692ce5078f2" />
<img width="1120" height="1840" alt="celular" src="https://github.com/user-attachments/assets/26f0bc99-28e7-4784-9c32-8b6b71ee64b7" />
<img width="2560" height="1280" alt="banner" src="https://github.com/user-attachments/assets/8ada4c4f-e77d-41ec-ad77-5fd0ca5bcbcd" />
<img width="2880" height="1800" alt="pagina-pc" src="https://github.com/user-attachments/assets/de9041d8-990d-4b75-891d-3976f3244efa" />
