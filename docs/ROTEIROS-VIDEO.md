# Roteiros para vídeos tutoriais — PS4 Download Manager

Roteiros prontos para uma IA de vídeo (ou para gravar). Cada vídeo traz:

- **Cena**: número e tempo aproximado.
- **Tela**: o que aparece (gravação da TV, do celular ou do PC, ou animação).
- **Narração**: o texto falado, em português do Brasil, tom simples e direto.
- **Texto na tela**: legenda ou destaque curto.
- **Sugestão para a IA**: descrição visual, quando a cena for animação em vez de gravação.

Os nomes de botões são os da página em português, versão **0.16.7**. O guia escrito completo está em
[`GUIA.md`](GUIA.md).

> **Regra para os exemplos:** use só arquivos que você tem o direito de baixar e mostrar. Os roteiros usam
> um **homebrew gratuito publicado no GitHub** (o `.pkg` de uma release) e arquivos de teste. Não mostre jogos
> comerciais nos vídeos.

> **Dica para gravar o PS4:** use a captura do próprio PS4 (botão SHARE) ou uma placa de captura. Para o
> celular, a gravação de tela do sistema. Esconda o IP e o código da TV se for publicar (desfoque).

---

## Série sugerida

| # | Vídeo | Duração | Para quem |
|---|---|---|---|
| 1 | O que é o PS4 Download Manager | ~1 min | todo mundo (vídeo de abertura) |
| 2 | Instalação passo a passo | ~4 min | primeira vez |
| 3 | Primeiro download pelo celular | ~3 min | primeira vez |
| 4 | Jogo em partes: vários links + extrair e instalar | ~3 min | uso do dia a dia |
| 5 | Sites que abrem uma página e arquivos com senha | ~3 min | quando o link "não funciona" |
| 6 | TorBox e a troca automática | ~3 min | quem tem TorBox |
| 7 | Gerenciador de arquivos, instalar PKG e enviar do PC | ~3 min | recursos extras |
| 8 | Problemas comuns e como mandar o log | ~2 min | suporte |

---

## Vídeo 1 — O que é o PS4 Download Manager (~1 min)

| Cena | Tela | Narração | Texto na tela |
|---|---|---|---|
| 1 (0:00–0:08) | Animação: um PS4 e um celular lado a lado, uma seta de "download" indo da nuvem para o PS4. | "Baixar arquivos no PC e passar por pendrive pro PS4? Não precisa mais." | **PS4 Download Manager** |
| 2 (0:08–0:20) | Gravação do celular colando um link e tocando em **Baixar**; corte para a TV com a barra andando. | "Com o PS4 Download Manager, você cola o link no celular e o próprio PS4 baixa, rápido, com várias conexões ao mesmo tempo." | Cole no celular → o PS4 baixa |
| 3 (0:20–0:35) | TV mostrando o download terminando e a notificação "Download concluído"; corte para "Extraindo" e "Instalando". | "Ele também extrai arquivos compactados e instala os PKGs de dentro, sozinho. E continua baixando mesmo com o app fechado." | Baixa • Extrai • Instala |
| 4 (0:35–0:50) | Montagem rápida: aba Arquivos, aba Instalar PKG, card do TorBox. | "Tem gerenciador de arquivos, instalador de PKG, suporte ao TorBox e muito mais." | Tudo pelo celular |
| 5 (0:50–1:00) | Logo do app + texto "Precisa de PS4 com GoldHEN". | "Você só precisa de um PS4 com GoldHEN. No próximo vídeo, a instalação passo a passo." | Próximo: Instalação |

**Sugestão para a IA (cena 1):** "ilustração limpa estilo flat, console PS4 preto à direita, smartphone
à esquerda, nuvem acima com seta azul de download apontando para o console, fundo azul-escuro, sem
logotipos de marcas".

---

## Vídeo 2 — Instalação passo a passo (~4 min)

| Cena | Tela | Narração | Texto na tela |
|---|---|---|---|
| 1 (0:00–0:15) | Lista animada de requisitos com ícones. | "Antes de começar, você precisa de: um PS4 com GoldHEN, um celular ou PC na mesma rede do PS4, e o arquivo do app, o PS4DM ponto pkg." | ✔ GoldHEN ✔ Mesma rede ✔ PS4DM.pkg |
| 2 (0:15–0:50) | TV: menu do GoldHEN → Debug Settings → Server Settings; destaque no PayLoader Server ligando, porta 9090. | "Primeiro, ative o GoldHEN como você já faz. Depois entre no menu do GoldHEN, em Debug Settings, Server Settings, e ligue o PayLoader Server, na porta nove mil e noventa. É por ele que o app liga o serviço de fundo sozinho. Você só faz isso uma vez." | PayLoader Server → ON (porta 9090) |
| 3 (0:50–1:30) | PC: copiando o pkg para a raiz do pendrive. TV: Debug Settings → Game → Package Installer, escolhendo o pkg, barra de instalação. | "Copie o arquivo PS4DM ponto pkg para a raiz de um pendrive, fora de qualquer pasta. Ligue o pendrive no PS4, abra o Package Installer, escolha o arquivo e confirme." | Pendrive → Package Installer |
| 4 (1:30–2:00) | PC: FileZilla conectando em IP:2121 e enviando o pkg para /data/pkg. | "Prefere sem pendrive? Ligue o FTP do GoldHEN, conecte do PC na porta dois mil cento e vinte e um e envie o pkg para a pasta data barra pkg. Depois instale pelo Package Installer do mesmo jeito." | Alternativa: FTP → /data/pkg |
| 5 (2:00–2:30) | TV: ícone do app aparecendo na tela inicial. | "Pronto: o ícone do PS4 Download Manager aparece na tela inicial." | ✔ Instalado |
| 6 (2:30–3:20) | TV: abrindo o app; tela com QR code, endereço e código de 4 dígitos (desfocados). Setas apontando cada um. | "Agora, com o GoldHEN ativado, abra o app. Na primeira vez depois de ligar o console, ele liga o serviço de fundo sozinho, leva uns três segundos. A tela mostra um QR code, o endereço da página e um código de quatro dígitos no alto. Guarde esse código: a página vai pedir." | QR code • endereço • código |
| 7 (3:20–3:30) | Tela final. | "Instalação feita. No próximo vídeo: seu primeiro download pelo celular." | Próximo: Primeiro download |

---

## Vídeo 3 — Primeiro download pelo celular (~3 min)

> Exemplo usado: o `.pkg` de um homebrew gratuito, da página de releases dele no GitHub. Copie o link do
> arquivo `.pkg` da versão "Latest".

| Cena | Tela | Narração | Texto na tela |
|---|---|---|---|
| 1 (0:00–0:25) | Celular apontando a câmera para o QR code da TV; abrindo o link. | "Com o app aberto no PS4, aponte a câmera do celular para o QR code da TV e toque no link. No PC, é só digitar o endereço que aparece na tela." | Câmera → QR code |
| 2 (0:25–0:45) | Celular: tela "Código necessário", digitando 4 dígitos, **Entrar**. | "A página pede o código. Digite os quatro dígitos do alto da tela da TV e toque em Entrar. Cada aparelho faz isso uma vez." | Digite o código da TV |
| 3 (0:45–1:10) | Celular: página de releases do homebrew no GitHub, segurando o dedo no `.pkg` → "Copiar link". | "Agora pegue o link do arquivo. Aqui, vamos baixar um homebrew gratuito: na página de releases, segure o dedo no arquivo ponto pkg e copie o link." | Copie o link do arquivo |
| 4 (1:10–1:40) | Página do app: colando em **Cole seu link aqui**; **Salvar em** → **Escolher** → `/data/pkg` → **Usar esta pasta**. | "Volte na página do app, cole o link na caixa, e em Salvar em, toque em Escolher e escolha a pasta data barra pkg." | Cole → escolha a pasta |
| 5 (1:40–2:00) | Tocando em **Baixar**; cartão aparecendo "baixando", barra, velocidade. | "Toque em Baixar. O cartão mostra a velocidade, quanto falta e quantas conexões o servidor aceitou." | **Baixar** |
| 6 (2:00–2:30) | Destaque nos botões **Pausar**, **Continuar**, **Cancelar**, **Novo link**. | "Dá pra pausar e continuar quando quiser, até depois de desligar o PS4. E se o link expirar, o botão Novo link troca o link e continua de onde parou." | Pausar • Continuar • Novo link |
| 7 (2:30–2:50) | TV: notificação "Download concluído". | "Quando termina, o PS4 avisa com uma notificação." | ✔ Concluído |
| 8 (2:50–3:00) | Tela final. | "No próximo vídeo: como baixar um arquivo dividido em partes e instalar tudo sozinho." | Próximo: Vários links |

---

## Vídeo 4 — Jogo em partes: vários links + extrair e instalar (~3 min)

> Para gravar, use um arquivo seu ou um homebrew em partes. Não mostre jogos comerciais.

| Cena | Tela | Narração | Texto na tela |
|---|---|---|---|
| 1 (0:00–0:20) | Animação: um arquivo grande se dividindo em `.part1`, `.part2`, `.part3`. | "Arquivos grandes costumam vir divididos em partes: part1, part2, part3. Você não precisa adicionar um por um." | Arquivo em partes |
| 2 (0:20–0:55) | Celular: colando 3 links, um por linha; aviso "3 links: cada um vira um download, nesta ordem…". | "Cole todos os links juntos na caixa, um por linha. A página avisa quantos links são, e que as partes do mesmo arquivo vão ser extraídas juntas." | Um link por linha |
| 3 (0:55–1:30) | Marcando **Ao terminar: extrair e instalar**; campos **Senha do arquivo compactado** e **Apagar o compactado depois de extrair**. | "Marque Ao terminar: extrair e instalar. Se o compactado tiver senha, digite aqui; ela fica só na memória, não é salva. E se quiser liberar espaço, marque Apagar o compactado depois de extrair." | Extrair e instalar |
| 4 (1:30–2:00) | Tocando **Baixar**; três cartões na fila, o primeiro baixando. | "Toque em Baixar. Cada link vira um download, na ordem. Quando um termina, o próximo começa sozinho." | Fila automática |
| 5 (2:00–2:30) | TV/página: "Extraindo", depois "Instalando… %". | "O app espera todas as partes terminarem, até as que você pausou, e extrai uma vez só. Depois instala os PKGs de dentro, na ordem: jogo, atualização e DLC." | Espera todas as partes |
| 6 (2:30–2:50) | Texto de alerta animado. | "Atenção: só instala se dentro do compactado tiver PKG de PS4. Se for versão de PC, com ponto exe, ele extrai mas não tem o que instalar." | Só PKG de PS4 é instalado |
| 7 (2:50–3:00) | Tela final. | "No próximo vídeo: o que fazer quando o link abre uma página." | Próximo: Sites com página |

---

## Vídeo 5 — Sites que abrem uma página e arquivos com senha (~3 min)

| Cena | Tela | Narração | Texto na tela |
|---|---|---|---|
| 1 (0:00–0:25) | Animação: link → página cheia de botões "Download" e contagem regressiva. | "Muitos sites não entregam o arquivo direto: mostram uma página com botão, contagem ou anúncio." | Link que abre página |
| 2 (0:25–0:55) | Lista animada: Mega, Google Drive, MediaFire, FileKeeper, 1fichier, Dropbox, GitHub, "Free Download". | "Nos sites conhecidos, o app faz os cliques sozinho: Mega, Google Drive, MediaFire, FileKeeper, 1fichier, Dropbox, GitHub e os sites com Free Download e Premium Download." | O app resolve sozinho |
| 3 (0:55–1:35) | Cartão "Este link abre uma página…" → PC: extensão do navegador; passando pelo site → o download aparece na página do app. | "Quando não dá, use a extensão do navegador do PC: passe pelo site no PC, como sempre, e a extensão manda o link final para o PS4, que começa o download." | Extensão do PC |
| 4 (1:35–2:00) | PC: botão direito → copiar endereço do link; página do app → **Novo link**. | "Outra saída: passe pelo site no PC ou no celular, copie o endereço do arquivo e use Novo link no cartão." | Ou: copie o link final |
| 5 (2:00–2:15) | Texto: "Captcha não é contornado". | "Sites com captcha ou verificação de robô não são contornados pelo app, de propósito. Use a extensão do PC, o link final ou o TorBox." | Captcha: você resolve |
| 6 (2:15–2:50) | Cartão "🔒 Este arquivo tem senha" → **Digitar a senha** → janela → **Tentar com a senha**. | "Alguns arquivos têm senha no site. Quando tem, o cartão mostra o cadeado. Toque em Digitar a senha, digite e toque em Tentar com a senha. Se o arquivo não tiver senha, isso nem aparece." | 🔒 Digitar a senha |
| 7 (2:50–3:00) | Tela final. | "No próximo vídeo: o TorBox e a troca automática." | Próximo: TorBox |

---

## Vídeo 6 — TorBox e a troca automática (~3 min)

| Cena | Tela | Narração | Texto na tela |
|---|---|---|---|
| 1 (0:00–0:25) | Animação: nuvem do TorBox baixando de vários sites e entregando ao PS4. | "O TorBox é um serviço pago que baixa o arquivo nos servidores dele, e o PS4 baixa de lá, normalmente bem rápido. Ele aceita centenas de sites, magnet e torrent." | TorBox = atalho rápido |
| 2 (0:25–0:55) | Site torbox.app → Settings → API key (desfocada) → copiar. | "Na sua conta do TorBox, entre em Settings e copie a API key." | Settings → API key |
| 3 (0:55–1:15) | Página do app: card do TorBox, colando em **Chave da API do TorBox**, **Salvar chave**, "Chave aceita." | "Na página do app, cole no card do TorBox e toque em Salvar chave." | **Salvar chave** |
| 4 (1:15–1:45) | Colando um link; caixa **Usar o TorBox** aparecendo já marcada, com a frase "O TorBox consegue baixar deste site: marcado para você". | "Agora, quando você cola um link de um site que o TorBox aceita, a opção Usar o TorBox já vem marcada. Se quiser tentar direto, é só desmarcar." | Usar o TorBox |
| 5 (1:45–2:10) | Colando um link magnet; tela **Quais arquivos você quer?** → **Baixar os marcados**. | "Link magnet vai sempre pelo TorBox. Se tiver vários arquivos, escolha os que quer e toque em Baixar os marcados." | Magnet e .torrent |
| 6 (2:10–2:45) | Card **Opções** → **Trocar sozinho para o TorBox** ligado; animação de um download lento "pulando" para o TorBox. | "E tem a troca automática, em Opções. Se um link abrir uma página, ou ficar abaixo de um mega por segundo com muito pela frente, o download vai sozinho pro TorBox, se ele aceitar o site. A opção de extrair e instalar continua valendo." | Troca automática |
| 7 (2:45–3:00) | Texto final. | "Sem conta no TorBox? Nada muda: o app funciona normalmente sem ele." | Sem TorBox, nada muda |

---

## Vídeo 7 — Gerenciador de arquivos, instalar PKG e enviar do PC (~3 min)

| Cena | Tela | Narração | Texto na tela |
|---|---|---|---|
| 1 (0:00–0:40) | Aba **Arquivos**: navegando, **Nova pasta**, **Renomear**, **Mover**, **Apagar**. | "Na aba Arquivos você navega pelos discos do PS4 e dos HDs externos. Dá pra criar pasta, renomear, copiar, mover e apagar. Apagar manda pra uma lixeira que esvazia sozinha em sete dias." | Aba Arquivos |
| 2 (0:40–1:10) | Tocando num `.zip` → **Extrair** → escolhendo pasta → subpasta nova. | "Num arquivo compactado, toque em Extrair, escolha a pasta e, se quiser, uma subpasta nova. Se tiver senha, a página pede." | **Extrair** |
| 3 (1:10–1:50) | Aba **Instalar PKG**: lista com nome, tipo, versão, tamanho → **Instalar** → progresso. | "Na aba Instalar PKG, o app encontra os pacotes nos discos e mostra nome, tipo, versão e tamanho. Toque em Instalar e acompanhe. Depois, se quiser, Excluir PKG libera espaço, e o jogo continua instalado." | **Instalar PKG** |
| 4 (1:50–2:30) | PC: card **Enviar arquivos deste aparelho**, escolhendo arquivos, **Enviar**, barra. | "Do PC ou do celular, o card Enviar arquivos deste aparelho manda arquivos pela rede pro PS4, sem o limite de quatro giga do pendrive. Deixe a página aberta até terminar." | Enviar do PC → PS4 |
| 5 (2:30–3:00) | Card **Opções**: **Downloads ao mesmo tempo**, **Começar downloads só entre**. | "E em Opções: quantos downloads ao mesmo tempo, e um horário pra começar, por exemplo só de madrugada." | Opções |

---

## Vídeo 8 — Problemas comuns e como mandar o log (~2 min)

| Cena | Tela | Narração | Texto na tela |
|---|---|---|---|
| 1 (0:00–0:20) | Mensagem "O PS4 não responde." | "Se a página disser que o PS4 não responde: confira se o app está aberto e se o celular está na mesma rede do PS4." | Mesma rede? |
| 2 (0:20–0:40) | Mensagem "Código errado." | "Código errado? Ele muda a cada vez que o app abre. Use o que está na TV agora." | Código da TV de agora |
| 3 (0:40–1:00) | Card **Opções** → **Carregar daemon**. | "Se os downloads não andam com o app fechado, confira o PayLoader Server do GoldHEN e toque em Carregar daemon, em Opções." | **Carregar daemon** |
| 4 (1:00–1:20) | Cartão com "HTTP 404" → **Novo link**. | "Erro quatrocentos e quatro ou quatrocentos e dez: o link expirou. Pegue um novo e use Novo link." | Link expirado → Novo link |
| 5 (1:20–1:45) | Aba **Log** → **Copiar log** → colando numa mensagem. | "Pra pedir ajuda, abra a aba Log e toque em Copiar log. Mande junto o modelo do PS4, a firmware e o que aconteceu." | **Copiar log** |
| 6 (1:45–2:00) | Tela final com link para o guia e os créditos (`cena-creditos.png`). | "O guia completo, com todos os detalhes, está no GUIA ponto md do projeto. Bons downloads!" | docs/GUIA.md |

---

## Texto pronto para a descrição dos vídeos

> **PS4 Download Manager** — gerenciador de downloads para PS4 com GoldHEN. Cole o link no celular e o
> próprio PS4 baixa, extrai e instala. Requisitos: PS4 com GoldHEN (PayLoader Server ligado, porta 9090)
> e um celular ou PC na mesma rede. Opcional: TorBox.
> Guia completo: docs/GUIA.md. Licença GPL-3.0. Use para baixar arquivos que você tem o direito de baixar.
>
> **Créditos:** PS4 Download Manager por Kelvin Casimiro. Baseado no PS5 Download Manager de jpemendonca —
> https://github.com/jpemendonca/PS5-Download-Manager (GPL-3.0) · perfil: https://github.com/jpemendonca.

## Prompts visuais reutilizáveis (para a IA)

- **Abertura/fundo:** "fundo azul-escuro com gradiente sutil, ícones brancos minimalistas de download,
  estilo flat, sem marcas registradas".
- **Fluxo celular → PS4:** "smartphone mostrando um campo de texto com um link, seta animada até um
  console de videogame preto genérico com uma barra de progresso".
- **Arquivo em partes:** "um bloco de arquivo grande se dividindo em três blocos menores rotulados part1,
  part2, part3, que depois se juntam numa caixa aberta".
- **Nuvem do TorBox:** "nuvem estilizada recebendo setas de vários sites e enviando uma seta grossa ao
  console".
- **Alerta:** "ícone de aviso amarelo minimalista com texto curto ao lado".

> Evite pedir à IA o logotipo oficial da PlayStation ou imagens reais do console com marca: use um
> console genérico, ou grave o seu PS4 de verdade.
