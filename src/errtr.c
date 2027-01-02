#include "errtr.h"

#include "json.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 0.16.52 (Kelvin, 17/12): every error message in the language chosen. The app and the daemon write their errors in
 * English (logs and the code stay in one language); this table turns them into Portuguese for the TV and the page --
 * and the few the update code writes in Portuguese back into English. It works on pieces, so a message made of
 * several ("falhou: stor3.x: name not found") is turned piece by piece; the longest pieces go first. */
static const struct { const char *en, *pt, *tr; } T[] = {
    { "the background service (daemon) is not running, and only it can install. Open the app again; if it goes on, install with GoldHEN → Debug Settings → Package Installer", "o serviço de fundo não está rodando, e só ele instala. Abra o app de novo; se continuar, instale pelo GoldHEN → Debug Settings → Package Installer", "arka plan servisi (daemon) çalışmıyor ve yalnızca o kurulum yapabilir. Uygulamayı yeniden açın; devam ederse GoldHEN → Debug Settings → Package Installer ile kurun" },
    { "no daemon owns the queue: do it here instead", "o serviço de fundo não está rodando: faça por aqui", "arka plan servisi çalışmıyor: buradan yapın" },
    { "no daemon owns the queue: extract here instead", "o serviço de fundo não está rodando: extraia por aqui", "arka plan servisi çalışmıyor: buradan çıkarın" },
    { "a daemon already looks alive -- nothing to do", "o serviço de fundo já está rodando: nada a fazer", "arka plan servisi zaten çalışıyor: yapılacak bir şey yok" },
    { "could not reach GoldHEN's loader at ", "não consegui falar com o carregador do GoldHEN em ", "GoldHEN yükleyicisine ulaşılamadı: " },
    { " -- is GoldHEN active this boot?", " -- o GoldHEN está ativo desde que o PS4 ligou?", " -- PS4 açıldığından beri GoldHEN etkin mi?" },
    { "could not reach the daemon's inbox", "não consegui falar com o serviço de fundo", "arka plan servisine ulaşılamadı" },
    { "no daemon build is embedded in this app", "este app não traz o serviço de fundo", "bu uygulamada arka plan servisi bulunmuyor" },
    { "sent it, but no daemon looked alive afterward -- check the daemon's own log", "enviado, mas o serviço de fundo não respondeu depois -- veja o log dele", "gönderildi ancak arka plan servisi sonrasında yanıt vermedi -- kendi günlüğünü kontrol edin" },
    { "the daemon did not answer in time; refresh the folder to see if it was done", "o serviço de fundo não respondeu a tempo; atualize a pasta para ver se foi feito", "arka plan servisi zamanında yanıt vermedi; yapılıp yapılmadığını görmek için klasörü yenileyin" },
    { "the daemon does not load another daemon", "o serviço de fundo não carrega outro", "arka plan servisi başka bir servis yüklemez" },
    { "the daemon refused it", "o serviço de fundo recusou", "arka plan servisi reddetti" },
    { "received, but could not hand it to the daemon", "recebido, mas não consegui entregar ao serviço de fundo", "alındı ancak arka plan servisine iletilemedi" },
    { "wait a moment for the daemon to add this download, then try again", "espere um pouco o serviço de fundo adicionar este download e tente de novo", "arka plan servisinin bu indirmeyi eklemesini biraz bekleyip tekrar deneyin" },
    { "GoldHEN may not be active yet this boot", "o GoldHEN talvez ainda não esteja ativo desde que o PS4 ligou", "PS4 açıldığından beri GoldHEN henüz etkinleştirilmemiş olabilir" },
    { "could not load a daemon", "não consegui carregar o serviço de fundo", "arka plan servisi yüklenemedi" },
    { "no local IP yet", "o PS4 ainda não tem endereço na rede", "PS4'ün henüz ağ adresi yok" },
    { "a PKG is installed from /data or from a USB/external drive (/mnt/usbN, /mnt/extN)", "um PKG é instalado do /data ou de um HD externo (/mnt/usbN, /mnt/extN)", "PKG yalnızca /data veya harici diskten (/mnt/usbN, /mnt/extN) kurulur" },
    { "another install is running", "outra instalação está rodando", "başka bir kurulum devam ediyor" },
    { "could not start the install", "não consegui começar a instalação", "kurulum başlatılamadı" },
    { "the PS4 did not uninstall the old version", "o PS4 não desinstalou a versão antiga", "PS4 eski sürümü kaldırmadı" },
    { "the PS4 refused to install the new version", "o PS4 recusou instalar a versão nova", "PS4 yeni sürümü kurmayı reddetti" },
    { "the app did not close in 60 s", "o app não fechou em 60 s", "uygulama 60 sn içinde kapanmadı" },
    { "the package is another app's", "o pacote é de outro app", "paket başka bir uygulamaya ait" },
    { "the system did not give the uninstall call", "o sistema não deu a função de desinstalar", "sistem kaldırma çağrısını vermedi" },
    { "the downloaded file does not match (other SHA-256): deleted, try again", "o arquivo baixado não confere (SHA-256 diferente): apagado, tente de novo", "indirilen dosya uyuşmuyor (farklı SHA-256): silindi, tekrar deneyin" },
    { "the update file changed or is gone: download it again", "o arquivo da atualização mudou ou sumiu: baixe de novo", "güncelleme dosyası değişti veya silindi: tekrar indirin" },
    { "the update file does not match", "o arquivo da atualização não confere", "güncelleme dosyası uyuşmuyor" },
    { "the test file does not match or cannot be read", "o arquivo de teste não confere ou não pôde ser lido", "test dosyası uyuşmuyor veya okunamıyor" },
    { "the update has not been downloaded yet", "a atualização ainda não foi baixada", "güncelleme henüz indirilmedi" },
    { "the update's download failed: try again", "o download da atualização falhou: tente de novo", "güncelleme indirmesi başarısız oldu: tekrar deneyin" },
    { "the update's download left the queue", "o download da atualização sumiu da fila", "güncelleme indirmesi sıradan çıktı" },
    { "there is no new version to download", "não há versão nova para baixar", "indirilecek yeni bir sürüm yok" },
    { "could not look for an update: ", "não consegui procurar atualização: ", "güncelleme kontrol edilemedi: " },
    { "no version published yet", "nenhuma versão publicada ainda", "henüz yayınlanmış sürüm yok" },
    { "the releases answer was not understood", "a resposta das versões não foi entendida", "sürüm yanıtı anlaşılamadı" },
    { "the daemon is not running: install ", "o serviço de fundo não está rodando: instale ", "arka plan servisi çalışmıyor: " },
    { " with GoldHEN's Package Installer", " pelo Package Installer do GoldHEN", " dosyasını GoldHEN Package Installer ile kurun" },
    { "a file:// update must be in ", "uma atualização file:// precisa estar em ", "file:// güncellemesi şu klasörde olmalıdır: " },
    { "TorBox needs your key: save it in the TorBox box", "o TorBox precisa da sua chave: salve no quadro do TorBox", "TorBox için anahtarınız gerekiyor: TorBox kutusuna kaydedin" },
    { "there is no TorBox key: save it on the page and send the link again", "não há chave do TorBox: salve na página e mande o link de novo", "TorBox anahtarı yok: sayfada kaydedip bağlantıyı tekrar gönderin" },
    { "there is no TorBox key: save it again on the page", "não há chave do TorBox: salve de novo na página", "TorBox anahtarı yok: sayfada tekrar kaydedin" },
    { "this is not a TorBox key: it is in the TorBox settings, under API key", "isto não é uma chave do TorBox: ela fica nas configurações do TorBox, em API key", "bu bir TorBox anahtarı değil: TorBox ayarlarında API key bölümündedir" },
    { "TorBox did not accept this key", "o TorBox não aceitou esta chave", "TorBox bu anahtarı kabul etmedi" },
    { "TorBox did not say which torrent it is", "o TorBox não disse qual torrent é", "TorBox hangi torrent olduğunu bildirmedi" },
    { "TorBox did not describe the download", "o TorBox não descreveu o download", "TorBox indirmeyi açıklamadı" },
    { "TorBox gave no link for the file", "o TorBox não deu link para o arquivo", "TorBox dosya için bağlantı vermedi" },
    { "TorBox could not download it", "o TorBox não conseguiu baixar", "TorBox indiremedi" },
    { "TorBox answered HTTP ", "o TorBox respondeu HTTP ", "TorBox HTTP yanıtı verdi: " },
    { "the torrent is no longer in the TorBox account", "o torrent não está mais na conta do TorBox", "bu torrent artık TorBox hesabınızda değil" },
    { "there are already ", "já existem ", "zaten " },
    { " links waiting for TorBox", " links esperando o TorBox", " bağlantı TorBox bekliyor" },
    { " favourites", " favoritos", " sık kullanılan" },
    { "this magnet link is not complete", "este link magnet está incompleto", "bu magnet bağlantısı eksik" },
    { "no such magnet link", "link magnet não encontrado", "magnet bağlantısı bulunamadı" },
    { "MEGA's transfer limit or a busy server: try later", "limite de transferência do MEGA ou servidor ocupado: tente mais tarde", "MEGA aktarım sınırı veya sunucu meşgul: daha sonra deneyin" },
    { "MEGA refused", "o MEGA recusou", "MEGA reddetti" },
    { "MEGA gave no answer", "o MEGA não respondeu", "MEGA yanıt vermedi" },
    { "no download link in MEGA's answer", "sem link de download na resposta do MEGA", "MEGA yanıtında indirme bağlantısı yok" },
    { "filekeeper.net/download is not the file's link: copy the link from the page where you found the file, or the final download button's link after the countdown", "filekeeper.net/download não é o link do arquivo: copie o link na página onde você achou o arquivo, ou o link do botão final de download depois da contagem", "filekeeper.net/download dosya bağlantısı değildir: dosyayı bulduğunuz sayfadaki bağlantıyı veya geri sayım sonrası indirme düğmesinin bağlantısını kopyalayın" },
    { "the link opens a web page, not a file", "o link abre uma página da web, não um arquivo", "bağlantı dosyayı değil bir web sayfasını açıyor" },
    { "the link must start with http:// or https://", "o link precisa começar com http:// ou https://", "bağlantı http:// veya https:// ile başlamalıdır" },
    { "the page asks for a captcha", "a página pede um captcha", "sayfa captcha istiyor" },
    { "the site asks for a captcha", "o site pede um captcha", "site captcha istiyor" },
    { "the site asks to wait", "o site pede para esperar", "site beklemenizi istiyor" },
    { "the site does not allow the download now", "o site não permite o download agora", "site şu anda indirmeye izin vermiyor" },
    { "the site gives this file to premium accounts only", "o site só libera este arquivo para contas premium", "site bu dosyayı yalnızca premium hesaplara açıyor" },
    { "the site is in maintenance, try later", "o site está em manutenção, tente mais tarde", "site bakımda, daha sonra deneyin" },
    { "the site refuses this country or IP", "o site recusa este país ou IP", "site bu ülkeyi veya IP'yi reddediyor" },
    { "the site's free download limit", "o limite de download grátis do site", "sitenin ücretsiz indirme sınırı" },
    { "the site said no", "o site recusou", "site reddetti" },
    { "the site said", "o site disse", "site şunu bildirdi" },
    { "no download countdown in the page (the file may be gone)", "a página não tem a contagem do download (o arquivo pode ter sumido)", "sayfada indirme geri sayımı yok (dosya silinmiş olabilir)" },
    { "no file link after the download button", "sem link do arquivo depois do botão de download", "indirme düğmesinden sonra dosya bağlantısı yok" },
    { "no file link in the answer to the download button", "sem link do arquivo na resposta do botão de download", "indirme düğmesinin yanıtında dosya bağlantısı yok" },
    { "no download link in the answer", "sem link de download na resposta", "yanıtta indirme bağlantısı yok" },
    { "no file id in the answer", "sem identificação do arquivo na resposta", "yanıtta dosya kimliği yok" },
    { "no link in the answer", "sem link na resposta", "yanıtta bağlantı yok" },
    { "the file is not there (deleted or a wrong link)", "o arquivo não está lá (apagado ou link errado)", "dosya burada yok (silinmiş veya yanlış bağlantı)" },
    { "the file is not there (deleted?)", "o arquivo não está lá (apagado?)", "dosya burada yok (silinmiş olabilir mi?)" },
    { "the file was taken down", "o arquivo foi retirado do ar", "dosya yayından kaldırıldı" },
    { "the file was deleted", "o arquivo foi apagado", "dosya silindi" },
    { "no longer available", "não está mais disponível", "artık mevcut değil" },
    { "the file changed on the server (ETag)", "o arquivo mudou no servidor (ETag)", "dosya sunucuda değişti (ETag)" },
    { "the file changed on the server (Last-Modified)", "o arquivo mudou no servidor (Last-Modified)", "dosya sunucuda değişti (Last-Modified)" },
    { "the file size changed on the server", "o tamanho do arquivo mudou no servidor", "dosya boyutu sunucuda değişti" },
    { "the server cannot resume", "o servidor não consegue continuar de onde parou", "sunucu kaldığı yerden devam edemiyor" },
    { "the server ignored the range", "o servidor ignorou o pedaço pedido", "sunucu istenen aralığı yok saydı" },
    { "the server closed the connection", "o servidor fechou a conexão", "sunucu bağlantıyı kapattı" },
    { "the server stopped sending", "o servidor parou de enviar", "sunucu göndermeyi durdurdu" },
    { "the connection closed after ", "a conexão fechou depois de ", "bağlantı şunun ardından kapandı: " },
    { " bytes", " bytes", " bayt" },
    { "the temporary file is gone", "o arquivo temporário sumiu", "geçici dosya kayıp" },
    { "the file is complete but could not be renamed", "o arquivo está completo, mas não pôde ser renomeado", "dosya tamamlandı ancak yeniden adlandırılamadı" },
    { "the file could not be written", "o arquivo não pôde ser gravado", "dosya yazılamadı" },
    { "the PS4 had no free memory for this download for 30 minutes (too much at once)", "o PS4 ficou 30 minutos sem memória livre para este download (coisa demais ao mesmo tempo)", "PS4 bu indirme için 30 dakika boyunca boş bellek bulamadı (aynı anda çok fazla işlem)" },
    { "the HTTP library refused a new request", "a biblioteca HTTP recusou um novo pedido", "HTTP kütüphanesi yeni isteği reddetti" },
    { "the HTTP library refused the request", "a biblioteca HTTP recusou o pedido", "HTTP kütüphanesi isteği reddetti" },
    { "bad URL or no connection slot", "endereço inválido ou sem vaga de conexão", "geçersiz URL veya boş bağlantı yuvası yok" },
    { "the cookie and the other headers must be one line each", "o cookie e os outros cabeçalhos precisam ter uma linha cada", "çerez ve diğer başlıkların her biri tek satır olmalıdır" },
    { "pause the download before changing its link", "pause o download antes de trocar o link", "bağlantıyı değiştirmeden önce indirmeyi duraklatın" },
    { "this download is not waiting for a choice", "este download não está esperando uma escolha", "bu indirme bir seçim beklemiyor" },
    { "the list is full", "a lista está cheia", "liste dolu" },
    { "no such download", "download não encontrado", "indirme bulunamadı" },
    { "no such record", "registro não encontrado", "kayıt bulunamadı" },
    { "too many redirects", "redirecionamentos demais", "çok fazla yönlendirme" },
    { "more than ", "mais de ", "fazla: " },
    { " redirects", " redirecionamentos", " yönlendirme" },
    { "redirect to an unusable address", "redirecionamento para um endereço inutilizável", "kullanılamayan bir adrese yönlendirme" },
    { "bad redirect to ", "redirecionamento inválido para ", "geçersiz yönlendirme: " },
    { "a bad redirect", "um redirecionamento inválido", "geçersiz yönlendirme" },
    { "could not start the download", "não consegui começar o download", "indirme başlatılamadı" },
    { "could not send to the server", "não consegui enviar ao servidor", "sunucuya gönderilemedi" },
    { "no answer in time", "sem resposta a tempo", "zamanında yanıt yok" },
    { "the upload stopped coming", "o envio parou de chegar", "yükleme durdu" },
    { "two uploads are already running", "já há dois envios em andamento", "zaten iki yükleme devam ediyor" },
    { "too many forms, no file", "formulários demais, nenhum arquivo", "çok fazla form var, dosya yok" },
    { "no file was chosen", "nenhum arquivo foi escolhido", "dosya seçilmedi" },
    { "name not found", "endereço não encontrado (confira a internet ou o DNS do PS4)", "adres bulunamadı (PS4'ün internetini veya DNS'ini kontrol edin)" },
    { "connection closed", "conexão fechada", "bağlantı kapandı" },
    { "connection refused", "conexão recusada", "bağlantı reddedildi" },
    { "connection error ", "erro de conexão ", "bağlantı hatası " },
    { "secure connection failed", "a conexão segura falhou", "güvenli bağlantı başarısız" },
    { "the secure connection could not start", "a conexão segura não pôde começar", "güvenli bağlantı başlatılamadı" },
    { "the secure handshake did not verify", "a verificação da conexão segura falhou", "güvenli bağlantı doğrulanamadı" },
    { "the server's answer was not TLS 1.2", "a resposta do servidor não foi TLS 1.2", "sunucunun yanıtı TLS 1.2 değildi" },
    { "the server does not speak TLS 1.2", "o servidor não fala TLS 1.2", "sunucu TLS 1.2 desteklemiyor" },
    { "the server chose a cipher this app does not have", "o servidor escolheu uma criptografia que o app não tem", "sunucu uygulamanın desteklemediği bir şifreleme seçti" },
    { "the server closed during the handshake", "o servidor fechou durante a conexão segura", "sunucu güvenli bağlantı sırasında kapattı" },
    { "the server did not finish its hello", "o servidor não terminou de se apresentar", "sunucu el sıkışmayı tamamlamadı" },
    { "the server key exchange is not X25519, P-256 or P-384", "a troca de chaves do servidor não é X25519, P-256 nem P-384", "sunucu anahtar değişimi X25519, P-256 veya P-384 değil" },
    { "the server sent a bad key", "o servidor mandou uma chave inválida", "sunucu geçersiz bir anahtar gönderdi" },
    { "the server sent no certificate", "o servidor não mandou certificado", "sunucu sertifika göndermedi" },
    { "the server's handshake was not understood", "a conexão segura do servidor não foi entendida", "sunucunun güvenli el sıkışması anlaşılamadı" },
    { "the server refused (TLS alert ", "o servidor recusou (alerta TLS ", "sunucu reddetti (TLS uyarısı " },
    { "certificate not trusted: the key exchange is not signed by the site's key", "certificado não confiável: a troca de chaves não foi assinada pela chave do site", "sertifika güvenilir değil: anahtar değişimi sitenin anahtarıyla imzalanmamış" },
    { "certificate not trusted: the server sent no certificate", "certificado não confiável: o servidor não mandou certificado", "sertifika güvenilir değil: sunucu sertifika göndermedi" },
    { "certificate not trusted", "certificado não confiável", "sertifika güvenilir değil" },
    { "a certificate is not valid yet (is the PS4 clock right?)", "um certificado ainda não é válido (o relógio do PS4 está certo?)", "bir sertifika henüz geçerli değil (PS4 saati doğru mu?)" },
    { "a certificate has expired", "um certificado expirou", "bir sertifikanın süresi doldu" },
    { "a certificate could not be read", "um certificado não pôde ser lido", "bir sertifika okunamadı" },
    { "the certificate chain is too long", "a cadeia de certificados é longa demais", "sertifika zinciri çok uzun" },
    { "the certificate does not lead to a trusted root", "o certificado não leva a uma raiz confiável", "sertifika güvenilir bir köke ulaşmıyor" },
    { "the certificate is for another site", "o certificado é de outro site", "sertifika başka bir siteye ait" },
    { "the site's key is too large", "a chave do site é grande demais", "sitenin anahtarı çok büyük" },
    { "no trusted roots loaded", "nenhuma raiz confiável carregada", "güvenilir kök sertifika yüklenmedi" },
    { "no certificate, or too many", "nenhum certificado, ou certificados demais", "sertifika yok veya çok fazla" },
    { "this build has no HTTPS (install libssl-dev and pkg-config, then run make again)", "esta versão não tem HTTPS", "bu sürümde HTTPS desteği yok" },
    { "not enough space: needs ", "sem espaço suficiente: precisa de ", "yeterli boş alan yok: gereken " },
    { " free", " livres", " boş" },
    { "drive full", "disco cheio", "disk dolu" },
    { "too large for this drive", "grande demais para este disco", "bu disk için çok büyük" },
    { "this drive is FAT32 and the archive has a file larger than 4 GB", "este disco é FAT32 e o compactado tem um arquivo maior que 4 GB", "bu disk FAT32 ve arşivde 4 GB'tan büyük bir dosya var" },
    { "this drive is FAT32 and does not take a file larger than 4 GB", "este disco é FAT32 e não aceita arquivo maior que 4 GB: use /data ou um disco em exFAT", "bu disk FAT32 ve 4 GB'tan büyük dosya kabul etmez: /data veya exFAT bir disk kullanın" },
    { "the USB/external drive is not connected", "o disco USB/externo não está conectado: conecte e tente de novo", "USB/harici disk bağlı değil: bağlayıp tekrar deneyin" },
    { "out of memory (the dictionary of this archive is too large)", "sem memória (o dicionário deste compactado é grande demais)", "bellek yetersiz (bu arşivin sözlüğü çok büyük)" },
    { "out of memory (the dictionary of this xz file is too large)", "sem memória (o dicionário deste arquivo xz é grande demais)", "bellek yetersiz (bu xz dosyasının sözlüğü çok büyük)" },
    { "out of memory", "sem memória", "bellek yetersiz" },
    { "no memory", "sem memória", "bellek yetersiz" },
    { "another file operation is running", "outra operação de arquivos está rodando", "başka bir dosya işlemi sürüyor" },
    { "a download or an installation is using it", "um download ou uma instalação está usando", "bir indirme veya kurulum tarafından kullanılıyor" },
    { "a download or an installation is using ", "um download ou uma instalação está usando ", "şunun tarafından kullanılıyor: bir indirme veya kurulum - " },
    { "a drive itself cannot be moved or deleted", "um disco não pode ser movido nem apagado", "bir disk taşınamaz veya silinemez" },
    { "a file or folder with that name exists", "já existe um arquivo ou pasta com esse nome", "bu adda bir dosya veya klasör zaten var" },
    { "a folder cannot go inside itself", "uma pasta não pode ir para dentro dela mesma", "bir klasör kendi içine taşınamaz" },
    { "an item is outside the allowed drives", "um item está fora dos discos permitidos", "bir öğe izin verilen disklerin dışında" },
    { "the target folder is outside the allowed drives", "a pasta de destino está fora dos discos permitidos", "hedef klasör izin verilen disklerin dışında" },
    { "the folder is outside the allowed drives", "a pasta está fora dos discos permitidos", "klasör izin verilen disklerin dışında" },
    { "folder outside the allowed drives", "pasta fora dos discos permitidos", "klasör izin verilen disklerin dışında" },
    { "invalid name or folder outside the allowed drives", "nome inválido ou pasta fora dos discos permitidos", "geçersiz ad veya izin verilen diskler dışında klasör" },
    { "the archive was not found in the allowed drives", "o compactado não foi encontrado nos discos permitidos", "arşiv izin verilen disklerde bulunamadı" },
    { "that folder does not exist", "essa pasta não existe", "bu klasör yok" },
    { "that file name is not allowed", "esse nome de arquivo não é permitido", "bu dosya adına izin verilmiyor" },
    { "invalid file name", "nome de arquivo inválido", "geçersiz dosya adı" },
    { "invalid name", "nome inválido", "geçersiz ad" },
    { "this item cannot be renamed", "este item não pode ser renomeado", "bu öğe yeniden adlandırılamaz" },
    { "too many files with that name", "arquivos demais com esse nome", "bu adda çok fazla dosya var" },
    { "nothing selected, or too many items", "nada selecionado, ou itens demais", "hiçbir şey seçilmedi veya çok fazla öğe" },
    { "nothing selected", "nada selecionado", "hiçbir şey seçilmedi" },
    { "nothing to change", "nada para mudar", "değiştirilecek bir şey yok" },
    { "unknown file operation", "operação de arquivo desconhecida", "bilinmeyen dosya işlemi" },
    { "could not start the job", "não consegui começar a operação", "işlem başlatılamadı" },
    { "could not start", "não consegui começar", "başlatılamadı" },
    { "cannot open the target folder ", "não consigo abrir a pasta de destino ", "hedef klasör açılamıyor: " },
    { "cannot open the folder", "não consigo abrir a pasta", "klasör açılamıyor" },
    { "cannot prepare the hand-over to the drive", "não consigo preparar a entrega para o disco", "diske aktarım hazırlanamıyor" },
    { "cannot write there", "não consigo gravar aí", "oraya yazılamıyor" },
    { "cannot write the file", "não consigo gravar o arquivo", "dosya yazılamıyor" },
    { "cannot create a file on the drive", "não consigo criar um arquivo no disco", "diskte dosya oluşturulamıyor" },
    { "cannot create a folder in the target", "não consigo criar uma pasta no destino", "hedefte klasör oluşturulamıyor" },
    { "cannot create a folder on the drive", "não consigo criar uma pasta no disco", "diskte klasör oluşturulamıyor" },
    { "cannot create the file", "não consigo criar o arquivo", "dosya oluşturulamıyor" },
    { "cannot create ", "não consigo criar ", "oluşturulamıyor: " },
    { "cannot read ", "não consigo ler ", "okunamıyor: " },
    { "cannot remove ", "não consigo apagar ", "silinemiyor: " },
    { "cannot write ", "não consigo gravar ", "yazılamıyor: " },
    { "could not name the file", "não consegui dar nome ao arquivo", "dosyaya ad verilemedi" },
    { "writing failed", "a gravação falhou", "yazma başarısız" },
    { "failed while reading", "falhou durante a leitura", "okuma sırasında hata" },
    { "the operation was refused", "a operação foi recusada", "işlem reddedildi" },
    { "not possible now", "não é possível agora", "şu anda mümkün değil" },
    { "access denied", "acesso negado", "erişim reddedildi" },
    { "this is not a settings file", "isto não é um arquivo de configurações", "bu bir ayar dosyası değil" },
    { "the extraction could not start", "a extração não pôde começar", "çıkarma başlatılamadı" },
    { "the archive could not be opened", "o compactado não pôde ser aberto", "arşiv açılamadı" },
    { "the archive could not be read from the drive", "o compactado não pôde ser lido do disco", "arşiv diskten okunamadı" },
    { "the archive has a file name that is not allowed", "o compactado tem um nome de arquivo não permitido", "arşivde izin verilmeyen bir dosya adı var" },
    { "the files were extracted but could not be moved into the folder", "os arquivos foram extraídos, mas não puderam ir para a pasta", "dosyalar çıkarıldı ancak klasöre taşınamadı" },
    { "the files were extracted but the folder could not be renamed", "os arquivos foram extraídos, mas a pasta não pôde ser renomeada", "dosyalar çıkarıldı ancak klasör yeniden adlandırılamadı" },
    { "a part is still being downloaded", "uma parte ainda está sendo baixada", "bir parça hâlâ indiriliyor" },
    { "a part of the archive is missing", "falta uma parte do compactado", "arşivin bir parçası eksik" },
    { "a part of the file could not be opened", "uma parte do arquivo não pôde ser aberta", "dosyanın bir parçası açılamadı" },
    { "a volume of the archive is missing", "falta um volume do compactado", "arşivin bir cildi eksik" },
    { "the archive goes on after volume ", "o compactado continua depois do volume ", "arşiv şu ciltten sonra devam ediyor: " },
    { ", but only ", " mas só ", ", ancak yanında yalnızca " },
    { " volume(s) were found next to it", " volume(s) foram achados junto dele", " cilt bulundu" },
    { "the first part, ", "a primeira parte, ", "ilk parça, " },
    { "the last part, ", "a última parte, ", "son parça, " },
    { ", is not in the folder", ", não está na pasta", ", klasörde yok" },
    { "this file is too small to be an archive", "este arquivo é pequeno demais para ser um compactado", "bu dosya arşiv olmak için çok küçük" },
    { "the file has a password: type it on the download's card", "o arquivo tem senha: digite no cartão do download", "dosya şifreli: indirme kartından girin" },
    { "the file has a password", "o arquivo tem senha", "dosya şifreli" },
    { "the file's password is wrong", "a senha do arquivo está errada", "dosya şifresi yanlış" },
    { "the password is wrong", "a senha está errada", "şifre yanlış" },
    { "wrong password, or damaged", "senha errada, ou arquivo danificado", "yanlış şifre veya dosya bozuk" },
    { "wrong password", "senha errada", "yanlış şifre" },
    { "password needed", "precisa de senha", "şifre gerekiyor" },
    { "the data does not match its checksum: the file is damaged", "os dados não conferem: o arquivo está danificado", "veriler sağlama toplamıyla uyuşmuyor: dosya bozuk" },
    { "damaged (checksum does not match)", "danificado (a verificação não confere)", "bozuk (sağlama uyuşmuyor)" },
    { "the compressed data is damaged", "os dados compactados estão danificados", "sıkıştırılmış veri bozuk" },
    { "unexpected end of the data", "os dados acabaram antes do esperado", "verinin beklenmedik sonu" },
    { "the encrypted data is cut short", "os dados criptografados estão incompletos", "şifreli veri yarım kalmış" },
    { "encrypted data cut short", "dados criptografados incompletos", "şifreli veri yarım" },
    { "compressed RAR 4 archives are not supported yet (only stored RAR 4 is read)", "este RAR 4 (formato antigo) é comprimido, e o app ainda não lê esse tipo: extraia no PC", "bu RAR 4 (eski format) sıkıştırılmış ve uygulama bu türü henüz okuyamıyor: bilgisayarda çıkarın" },
    { "encrypted RAR 4 archives are not supported yet", "este RAR 4 (formato antigo) tem senha, e o app ainda não lê esse tipo: extraia no PC", "bu RAR 4 (eski format) parolalı ve uygulama bu türü henüz okuyamıyor: bilgisayarda çıkarın" },
    { "a volume is not a RAR 4 archive", "um volume não é um RAR 4", "bir cilt RAR 4 arşivi değil" },
    { "the first volume of the archive is missing", "falta o primeiro volume do compactado", "arşivin ilk cildi eksik" },
    { "this RAR encryption is not supported", "esta criptografia de RAR não é suportada", "bu RAR şifrelemesi desteklenmiyor" },
    { "this RAR file has too many filters waiting at once", "este RAR tem filtros demais esperando ao mesmo tempo", "bu RAR dosyasında aynı anda çok fazla filtre bekliyor" },
    { "this RAR file uses a compression version that is not supported", "este RAR usa uma versão de compressão não suportada", "bu RAR dosyası desteklenmeyen bir sıkıştırma sürümü kullanıyor" },
    { "this RAR file uses a filter that is not supported", "este RAR usa um filtro não suportado", "bu RAR dosyası desteklenmeyen bir filtre kullanıyor" },
    { "this is not a RAR archive", "isto não é um compactado RAR", "bu bir RAR arşivi değil" },
    { "a volume is not a RAR 5 archive", "um volume não é um RAR 5", "bir cilt RAR 5 arşivi değil" },
    { "a RAR header is damaged", "um cabeçalho do RAR está danificado", "bir RAR başlığı bozuk" },
    { "the RAR archive is cut short", "o RAR está incompleto", "RAR arşivi eksik" },
    { "the RAR archive is damaged", "o RAR está danificado", "RAR arşivi bozuk" },
    { "the RAR data is cut short", "os dados do RAR estão incompletos", "RAR verileri eksik" },
    { "bad RAR block (checksum)", "bloco do RAR inválido (verificação)", "geçersiz RAR bloğu (sağlama)" },
    { "bad RAR block", "bloco do RAR inválido", "geçersiz RAR bloğu" },
    { "bad RAR data", "dados do RAR inválidos", "geçersiz RAR verisi" },
    { "bad RAR table", "tabela do RAR inválida", "geçersiz RAR tablosu" },
    { "the 7z archive is cut short (is a part missing?)", "o 7z está incompleto (falta uma parte?)", "7z arşivi eksik (bir parça mı eksik?)" },
    { "the 7z archive is damaged", "o 7z está danificado", "7z arşivi bozuk" },
    { "the 7z data is cut short", "os dados do 7z estão incompletos", "7z verileri eksik" },
    { "the 7z header could not be read", "o cabeçalho do 7z não pôde ser lido", "7z başlığı okunamadı" },
    { "the 7z header is damaged", "o cabeçalho do 7z está danificado", "7z başlığı bozuk" },
    { "the 7z header is too large", "o cabeçalho do 7z é grande demais", "7z başlığı çok büyük" },
    { "this 7z uses a compression method that is not supported", "este 7z usa um método de compressão não suportado", "bu 7z desteklenmeyen bir sıkıştırma yöntemi kullanıyor" },
    { "this 7z uses a feature that is not supported", "este 7z usa um recurso não suportado", "bu 7z desteklenmeyen bir özellik kullanıyor" },
    { "this 7z uses the ", "este 7z usa o método ", "bu 7z şu yöntemi kullanıyor: " },
    { " method, which is not supported", ", que não é suportado", " (desteklenmiyor)" },
    { "this version of the 7z format is not supported", "esta versão do formato 7z não é suportada", "7z formatının bu sürümü desteklenmiyor" },
    { "this is not a 7z archive", "isto não é um compactado 7z", "bu bir 7z arşivi değil" },
    { "the BCJ2 data is cut short", "os dados BCJ2 estão incompletos", "BCJ2 verileri eksik" },
    { "this is a 7z archive: only .zip is supported", "isto é um 7z: só .zip é suportado", "bu bir 7z arşivi: yalnızca .zip desteklenir" },
    { "this is a RAR archive: only .zip is supported", "isto é um RAR: só .zip é suportado", "bu bir RAR arşivi: yalnızca .zip desteklenir" },
    { "this is not a zip file, or it is cut short", "isto não é um zip, ou está incompleto", "bu bir zip dosyası değil veya eksik" },
    { "the zip file could not be read from the drive", "o zip não pôde ser lido do disco", "zip dosyası diskten okunamadı" },
    { "the zip file is cut short", "o zip está incompleto", "zip dosyası eksik" },
    { "the zip file is damaged or incomplete", "o zip está danificado ou incompleto", "zip dosyası bozuk veya eksik" },
    { "the zip file is damaged: an entry header is missing", "o zip está danificado: falta o cabeçalho de um item", "zip dosyası bozuk: bir öğe başlığı eksik" },
    { "this zip is split in ", "este zip está dividido em ", "bu zip şu kadar parçaya bölünmüş: " },
    { " parts and ", " partes e ", " parça ve " },
    { " is missing from the folder", " não está na pasta", " klasörde eksik" },
    { "this kind of zip is not supported", "este tipo de zip não é suportado", "bu zip türü desteklenmiyor" },
    { "this entry uses AES encryption, which is not supported (ZipCrypto is)", "este item usa criptografia AES, que não é suportada (ZipCrypto é)", "bu öğe desteklenmeyen AES şifrelemesi kullanıyor (ZipCrypto desteklenir)" },
    { "this entry uses strong encryption, which is not supported", "este item usa criptografia forte, que não é suportada", "bu öğe desteklenmeyen güçlü şifreleme kullanıyor" },
    { "compression method ", "método de compressão ", "sıkıştırma yöntemi " },
    { " is not supported (only stored and deflate)", " não é suportado (só stored e deflate)", " desteklenmiyor (yalnızca stored ve deflate)" },
    { "the tar archive is cut short", "o tar está incompleto", "tar arşivi eksik" },
    { "tar archives with sparse files are not supported", "tar com arquivos esparsos não é suportado", "seyrek (sparse) dosyalı tar arşivleri desteklenmiyor" },
    { "damaged tar header", "cabeçalho do tar danificado", "bozuk tar başlığı" },
    { "this is not a archive that can be opened (not a tar file)", "este compactado não pode ser aberto (não é tar)", "bu açılamayan bir arşiv (tar dosyası değil)" },
    { "the gzip data is cut short", "os dados do gzip estão incompletos", "gzip verileri eksik" },
    { "the gzip data is damaged (checksum)", "os dados do gzip estão danificados (verificação)", "gzip verileri bozuk (sağlama)" },
    { "the gzip header is cut short", "o cabeçalho do gzip está incompleto", "gzip başlığı eksik" },
    { "this is not a gzip file", "isto não é um arquivo gzip", "bu bir gzip dosyası değil" },
    { "the xz data is cut short", "os dados do xz estão incompletos", "xz verileri eksik" },
    { "the xz data is damaged (checksum)", "os dados do xz estão danificados (verificação)", "xz verileri bozuk (sağlama)" },
    { "the xz header is damaged", "o cabeçalho do xz está danificado", "xz başlığı bozuk" },
    { "an xz block header is damaged", "um cabeçalho de bloco do xz está danificado", "bir xz blok başlığı bozuk" },
    { "there is something after the xz data", "há algo depois dos dados do xz", "xz verilerinden sonra fazladan veri var" },
    { "this is not an xz file", "isto não é um arquivo xz", "bu bir xz dosyası değil" },
    { "this xz file uses a feature that is not supported", "este xz usa um recurso não suportado", "bu xz dosyası desteklenmeyen bir özellik kullanıyor" },
    { "this xz file uses a filter that is not supported", "este xz usa um filtro não suportado", "bu xz dosyası desteklenmeyen bir filtre kullanıyor" },
    { "bad xz block", "bloco do xz inválido", "geçersiz xz bloğu" },
    { "bzip2 archives are not supported", "compactados bzip2 não são suportados", "bzip2 arşivleri desteklenmiyor" },
    { "zstd archives are not supported", "compactados zstd não são suportados", "zstd arşivleri desteklenmiyor" },
    { "bad deflate data", "dados deflate inválidos", "geçersiz deflate verisi" },
    { "bad lzma data", "dados lzma inválidos", "geçersiz lzma verisi" },
    { "bad lzma2 data", "dados lzma2 inválidos", "geçersiz lzma2 verisi" },
    { "path is required", "falta o caminho", "yol gerekli" },
    { "url is required", "falta o link", "bağlantı gerekli" },
    { "key is required", "falta a chave", "anahtar gerekli" },
    { "not found", "não encontrado", "bulunamadı" },
    { "unknown error", "erro desconhecido", "bilinmeyen hata" },
    { "too large", "grande demais", "çok büyük" },
    { "No space left on device", "sem espaço no disco", "diskte boş alan kalmadı" },
    { "Operation not permitted", "operação não permitida", "işleme izin verilmedi" },
    { "No such file or directory", "arquivo ou pasta não existe", "dosya veya klasör yok" },
    { "Permission denied", "permissão negada", "izin reddedildi" },
    { "Connection reset by peer", "conexão interrompida pelo servidor", "bağlantı sunucu tarafından sıfırlandı" },
    { "Connection refused", "conexão recusada", "bağlantı reddedildi" },
    { "Operation timed out", "tempo esgotado", "işlem zaman aşımına uğradı" },
    { "Network is unreachable", "rede inacessível", "ağa ulaşılamıyor" },
    { "Broken pipe", "conexão interrompida", "bağlantı koptu" },
    { "File exists", "o arquivo já existe", "dosya zaten var" },
    { "Read-only file system", "sistema de arquivos somente leitura", "salt okunur dosya sistemi" },
    { "Is a directory", "é uma pasta", "bir klasör" },
    { "Not a directory", "não é uma pasta", "bir klasör değil" },
    { "Directory not empty", "a pasta não está vazia", "klasör boş değil" },
    { "File name too long", "nome de arquivo longo demais", "dosya adı çok uzun" },
    { "Input/output error", "erro de leitura ou gravação", "giriş/çıkış hatası" },
    { "Too many open files", "arquivos abertos demais", "çok fazla açık dosya" },
};
#define TN (sizeof(T) / sizeof(T[0]))

static int g_order[TN], g_sorted;

static int by_len(const void *a, const void *b)
{
    size_t la = strlen(T[*(const int *)a].en), lb = strlen(T[*(const int *)b].en);
    return la < lb ? 1 : la > lb ? -1 : 0;
}

static void sort_once(void)
{
    if (g_sorted) return;
    for (size_t i = 0; i < TN; i++) g_order[i] = (int)i;
    qsort(g_order, TN, sizeof(g_order[0]), by_len);
    g_sorted = 1;
}

/* Replaces every from with to in buf (n bytes), as long as it fits */
static void replace_all(char *buf, size_t n, const char *from, const char *to)
{
    size_t lf = strlen(from), lt = strlen(to);
    char *p = buf;
    while (lf && (p = strstr(p, from)) != NULL) {
        size_t len = strlen(buf);
        if (len - lf + lt + 1 > n) return;
        memmove(p + lt, p + lf, len - (size_t)(p - buf) - lf + 1);
        memcpy(p, to, lt);
        p += lt;
    }
}

void err_tr(const char *in, char *out, size_t n, int lang)
{
    if (!out || !n) return;
    snprintf(out, n, "%s", in ? in : "");
    sort_once();
    /* to Portuguese (1) or Turkish (2): the English pieces, longest first.
     * To English (0): turn any Portuguese or Turkish piece the update code wrote back into English. */
    for (size_t k = 0; k < TN; k++) {
        int i = g_order[k];
        if (lang == 1) replace_all(out, n, T[i].en, T[i].pt);
        else if (lang == 2) replace_all(out, n, T[i].en, T[i].tr);
        else {
            replace_all(out, n, T[i].pt, T[i].en);
            replace_all(out, n, T[i].tr, T[i].en);
        }
    }
}

void err_tr_json(jb_t *b)
{
    sort_once();
    jb_printf(b, "[");
    for (size_t k = 0; k < TN; k++) {
        int i = g_order[k];
        jb_printf(b, "%s[", k ? "," : "");
        jb_str(b, T[i].en);
        jb_printf(b, ",");
        jb_str(b, T[i].pt);
        jb_printf(b, ",");
        jb_str(b, T[i].tr);
        jb_printf(b, "]");
    }
    jb_printf(b, "]");
}
