# PS4 Download Manager × PS5 Download Manager: o que é diferente

Comparação feita em 16/12/2026 entre:

- o **PS4 Download Manager 0.16.43**, de Kelvin Ries;
- o **PS5 Download Manager 1.3.1** (12/12/2026), de jpemendonca, que deu origem ao PS4DM.

O lado do PS5 vem do README e das notas de versão do repositório dele
(<https://github.com/jpemendonca/PS5-Download-Manager>), não de testes num PS5. "Não citado" quer dizer que a página
dele não fala do assunto: pode existir no código.

Os dois são GPL-3.0. O PS4DM começou a partir do código do PS5DM e foi reescrito em grande parte para o PS4.

## Resumo

| | PS5 Download Manager | PS4 Download Manager |
|---|---|---|
| Console | PS5 com jailbreak | PS4 com GoldHEN |
| Forma | um payload `.elf` mandado por um loader | um **app instalado (.pkg)**, com ícone na tela inicial, mais um **serviço de fundo (daemon)** que o próprio app carrega pela porta 9090 do GoldHEN |
| Baixa com o app fechado | o payload roda solto | ✅ o daemon continua com o app fechado e com um jogo aberto |
| Página | porta 8130 | porta 8130 |
| Idiomas | 7 (en, pt, es, fr, de, ru, ja) | 2 (português e inglês) |

## O que só o PS4DM tem

**Arquitetura e plataforma**
- **App de verdade + daemon:** o app mostra a tela na TV e a página. O daemon faz downloads, extrações, operações
  de arquivo e instalações fora da área protegida do PS4. Ele sobe sozinho, sem PC, e um daemon mais antigo é
  trocado pelo mais novo quando nada está rodando.
- **Tela na TV** com downloads, velocidade, "faltam X min", extração e a rede: cabo ou Wi-Fi, com o nome da rede.

**Downloads**
- **Até 3 downloads ao mesmo tempo** e **horário para começar** (janela de horas).
- **SHA-256 opcional** de qualquer download, conferido no fim.
- **Pasta de destino no SSD/HD externo com escrita em paralelo:** um jogo de 40 GB começa a baixar em segundos.
- **Configurações valem na hora**, também no download que já está rodando.
- **Um download que falhou sem baixar nada não segura o nome do arquivo** (sem "(1)").
- **HTTPS próprio** com os certificados da Mozilla. O PS5DM avisa que não confere certificados. O PS4DM confere,
  registra o resultado no log e pode **recusar** certificados inválidos (opção "Conferir certificados").
  - Com AES-GCM otimizado: de ~19 para ~39 MB/s em link direto e 34 a 48 MB/s pelo TorBox.
  - Fala com os servidores do TorBox que só aceitam a curva P-384.

**Sites e TorBox**
- Leitores de sites além dos do PS5 (Pixeldrain, MediaFire, Google Drive, Dropbox, GitHub, que o PS4DM também
  tem):
  - **1fichier** (inclusive com senha);
  - **FileKeeper**;
  - **Mega com a chave no link**: o PS5DM diz que Mega não funciona. No PS4DM está pronto, mas ainda aguarda teste no console;
  - **sites XFileSharing**, também aguardando teste no console;
  - Rootz.
- **Senha do arquivo no site:** o cartão mostra "🔒 Este arquivo tem senha" e pede na hora.
- **TorBox com troca automática:** se um link abre uma página ou baixa a menos de 1 MB/s, o download vai sozinho
  para o TorBox, se ele aceitar o site. Também aceita **arquivo `.torrent`**, além de magnet.
- **Etapa do TorBox na TV** ("Preparando") e tempo restante na página.
- **Extensão para Chrome/Edge/Brave:** você passa pelo site no PC e ela manda o link final, com os cabeçalhos, ao
  PS4.

**Extração e instalação**
- **"Ao terminar: extrair e instalar"** num toque: espera todas as partes, extrai e instala os PKGs na ordem jogo,
  atualização e DLC.
- Formatos a mais: **gz** e **xz** soltos; zip64; 7z com BCJ/BCJ2, delta e AES-256; RAR5 sólido e em volumes.
  - Conferido no console: RAR de 4 partes e 39 GB, com senha, em 17 min.
- **Instalar PKG direto do SSD/HD externo**, sem copiar para o console.
- **Aba Instalar PKG com o ícone do jogo** e **"Renomear pelo nome do jogo"**.

**Arquivos**
- **Lixeira opcional de 7 dias** (desligada por padrão desde a 0.16.46). O PS5DM não tem lixeira e sempre pergunta antes de apagar.
- **Enviar arquivos do PC ou celular para o PS4**, também direto para o SSD.

**Segurança**
- **Código de 4 dígitos na TV para abrir a página** (dá para desligar). O PS5DM avisa que a página dele não tem
  senha.

**Atualização**
- **Atualização do pkg instalado:** o app avisa, baixa, confere o SHA-256 e **fecha**. O daemon desinstala a versão
  antiga e instala a nova, e o PS4 volta à tela inicial.
  - Testado 3 vezes seguidas com o app descartável, em 11 s do toque à versão nova.
  - O PS5DM atualiza um `.elf` e reinicia pelo elfldr (porta 9021). No PS4 isso não serve, porque o app é um pacote
    instalado.

## O que só o PS5DM tem (ou que o PS4DM tirou)

| Recurso do PS5DM | No PS4DM |
|---|---|
| **7 idiomas** | só português e inglês |
| **Aba "Salvos"**: links guardados para depois, com descrição | não tem |
| **"Enviar relatório"** para um servidor do autor (devolve um código de 4 letras) | não tem; o usuário copia o log na aba Log |
| **Login no link** (cookie, usuário e senha, referer, user agent, colar um comando cURL) | os cabeçalhos vêm pela extensão do PC; não há campos de login na página |
| **Captura pelo navegador do console** (abre a página, você passa pelo site e o payload lê o link na memória do navegador por 2 min) | **removido de propósito na 0.16.33**: no PS4 (pelo OrbisWeb) travou o console depois de uma recusa. Sites que bloqueiam vão pelo TorBox ou pela extensão do PC |
| **Ícone na aba Mídia** que abre a página | o próprio app é o ícone na tela inicial |
| Confirmação de instalação com barra de espaço, e PKG que não cabe bloqueado | a aba Instalar PKG mostra "Precisa de X · Y livres" |
| Botão Apoiar (Ko-fi e LivePix) | o PS4DM também tem um botão de apoio |

## O que os dois têm igual

- Até **64 conexões por arquivo** (32 por padrão), pausar e continuar (também depois de reiniciar), tentar de novo,
  trocar o link de um download que expirou, fila e vários links de uma vez.
- Limite de velocidade, pastas favoritas, manter o console acordado durante o trabalho.
- Histórico de downloads e de extrações; aviso de falta de espaço.
- Extração de zip, rar (RAR5), 7z, tar, tar.gz e tar.xz, com senha e em partes, numa pasta nova, sem substituir
  arquivos. **Nenhum dos dois** abre RAR4 sólido.
- Instalação de PKG com fila na ordem jogo → atualização → DLC, e o aviso de quando o console recusa.
- Gerenciador de arquivos: criar pasta, renomear, copiar, mover, apagar, no console e nos discos externos.
- TorBox: chave salva só no console, magnet, escolha de arquivos, "Usar o TorBox" para qualquer link, link renovado
  sozinho num download longo.
- Página com QR code na TV, aviso quando o celular conecta, layout para celular, aba Log.
- Procurar atualização ao abrir e a cada 6 horas, conferindo o SHA-256 que o GitHub publica.

## Números

| | PS5DM (testes do autor) | PS4DM (testes no console do Kelvin) |
|---|---|---|
| Link direto | 57 a 61,7 MB/s (internet de 800 Mbit/s) | ~39 MB/s (internet de 500 Mbit/s) |
| TorBox | não citado | 33,7 a 48,2 MB/s |
| Maior extração conferida | não citado | RAR5 de 4 partes, 39 GB, com senha, 17 min |

As velocidades não se comparam direto: as internets e os consoles são diferentes. O PS4 tem um processador bem mais
fraco que o PS5, e o HTTPS no PS4DM é feito pelo próprio app.

## Ideias que o PS4DM pode trazer do PS5DM depois da estabilização

1. **Aba "Salvos"** (links para depois, com descrição): simples e útil.
2. **Mais idiomas**, começando pelo espanhol. A página já tem a estrutura de textos por idioma, conferida pelo
   `tools/check_i18n.py`.
3. **Confirmação de instalação com a barra de espaço**, como a do PS5DM.
