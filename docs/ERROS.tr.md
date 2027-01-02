# Hata mesajları: ne anlama gelir ve ne yapmalı

> 🇧🇷 [Português (Original)](ERROS.md) · 🇹🇷 **Türkçe**

Bir şeyler ters gittiğinde uygulama kısa bir mesaj ve bazen bir numara ("hata kodu") gösterir. Bu sayfa en sık
karşılaşılan mesajları sade bir dille açıklar ve her durumda ne yapmanız gerektiğini söyler.

> **Her şeyden önce:** İndirme hatalarının çoğu **uygulamadan değil, bağlantıdan** kaynaklanır. Bağlantıyı sayfadaki
> kutuya yapıştırın ve altındaki **otomatik test** sonucunu okuyun: bağlantının sağlam, kırık veya engelli olup
> olmadığını hemen söyler.

**Mesajlar nerede görünür?**
- **Bağlantı testi:** bağlantıyı yapıştırdığınız kutunun altında (✅, ❌, 🚫, ⏳, ⚠️, 📄 veya 🔒 ile başlar).
- **İndirme kartı:** indirme listesinde bir indirme başarısız olduğunda.
- **Arşiv çıkarma:** bir ZIP, RAR veya 7z dosyası açılamadığında.
- **Kurulum:** **PKG Kur** sekmesinde PS4 bir paketi reddettiğinde.

---

## 1. Siteden gelen numaralı hatalar (HTTP)

Bu numara uygulamadan değil, **siteden** gelir. Sitenin dosyayı neden vermediğini belirtme şeklidir.

| Numara | Ne anlama gelir? | Ne yapmalı? |
|---|---|---|
| **403** | **Site dosyayı PS4'e vermeyi reddetti.** En yaygın hatadır. Bağlantı yalnızca sayfayı açan tarayıcıda geçerliyse (cihaza, çerezlere veya IP'ye bağlıysa), süresi dolmuşsa veya site tarayıcı dışı indirmeleri engelliyorsa görülür. | **PC tarayıcı eklentisini** ([Kılavuz, bölüm 16](GUIA.md#16-extensão-para-o-navegador-do-pc)) veya telefonda **Link Grabber**'ı kullanın: bağlantıyı tarayıcı çerezleriyle birlikte PS4'e gönderirler. Başka bir çözüm **TorBox**'tır. Son bağlantıyı kopyaladıysanız **hemen ardından** uygulamaya yapıştırın. Aynı bağlantıyı tekrar tekrar test etmek sonucu değiştirmez. |
| **401** | Site giriş (oturum) istiyor. | Uygulama site hesaplarına giriş yapmaz. PC eklentisini (tarayıcınızdaki oturumu kullanır) veya TorBox'ı kullanın. |
| **404** veya **410** | **Dosya bu adreste artık yok:** silinmiş, süresi dolmuş veya bağlantı hatalı. | Uygulama bu bağlantıyı indiremez. **Başka bir bağlantı** bulun. İndirme zaten listedeyse kartındaki **Yeni bağlantı** seçeneğini kullanın. |
| **429** veya **509** | **Site indirmeleri sınırlıyor:** çok fazla istek gönderildi veya günlük ücretsiz limit doldu. | Bekleyip daha sonra deneyin veya TorBox kullanın. **Bağlantı sayısını** azaltmak da işe yarayabilir ([Kılavuz](GUIA.md#quantas-conexões-usar)). |
| **500**, **502**, **503**, **504** | **Sitenin sunucusunda şu an sorun var** (kapalı, aşırı yüklenmiş veya bakımda). Örn. 22/12'de SuperPSX dosya sunucusu (`mochaproxy.app`) bir süre 503 döndürdü. | Birkaç dakika sonra tekrar deneyin. Sorun PS4'ten veya uygulamadan kaynaklanmaz. |

---

## 2. Bağlantı testi ve indirme mesajları

| Görünen mesaj | Ne anlama gelir? | Ne yapmalı? |
|---|---|---|
| 📄 *"Bu bağlantı bir web sayfası açıyor ve uygulama içinde dosya bulamadı"* | Bağlantı dosyanın kendisine değil, düğme/geri sayım/reklam içeren bir **sayfaya** ait. | TorBox, PC eklentisi veya Link Grabber kullanın; ya da sayfayı geçip **son doğrudan bağlantıyı** yapıştırın. Bkz. [doğrudan ve dolaylı bağlantılar](GUIA.md#links-diretos-e-indiretos). |
| *"site captcha istiyor"* | Site insan olduğunuzu doğrulamak istiyor. | **Uygulama bilinçli olarak captcha'yı aşmaz.** Tarayıcıda çözüp PC eklentisini, Link Grabber'ı veya TorBox'ı kullanın. |
| *"site bu dosyayı yalnızca premium hesaplara açıyor"* | Site ücretsiz indirmeye izin vermiyor. | TorBox veya başka bir bağlantı kullanın. |
| *"sitenin ücretsiz indirme sınırı"* / *"site beklemenizi istiyor"* | Site ücretsiz indirenleri sınırlıyor. | Bekleyin veya TorBox kullanın. |
| *"site bu ülkeyi veya IP'yi reddediyor"* | Site bölgenizi engelliyor. | TorBox veya başka bir bağlantı kullanın. |
| 🔒 *"Dosya şifreli"* | Arşiv şifre korumalı. | Uygulama indirirken veya çıkarırken şifreyi sorar. Şifreyi dosyayı paylaşan yerden alın. |
| *"adres bulunamadı (PS4'ün internetini veya DNS'ini kontrol edin)"* | PS4 siteyi internette bulamadı. | PS4'ün internete bağlı olduğunu (tarayıcıyı açarak) ve bağlantının doğru yazıldığını kontrol edin. |
| *"zamanında yanıt yok"*, *"bağlantı reddedildi"*, *"sunucu bağlantıyı kapattı"* | Siteyle bağlantı koptu. | Uygulama genellikle kendisi tekrar dener. Devam ederse daha sonra deneyin veya bağlantı sayısını azaltın. |
| *"sertifika henüz geçerli değil (PS4'ün saati doğru mu?)"* | PS4'ün tarih/saati yanlış; bu nedenle güvenli bağlantılar (https) başarısız oluyor. | PS4 Ayarlar'dan **tarih ve saati** düzeltin. |
| *"güvenilmeyen sertifika"* / *"güvenli bağlantı başarısız"* | Siteyle güvenli bağlantı kurulamadı. | Tekrar deneyin. Yalnızca tek sitede oluyorsa sorun genelde sitededir. Her sitede oluyorsa PS4 tarihini kontrol edip rapor gönderin. |
| *"dosya sunucuda değişti"* / *"dosya boyutu sunucuda değişti"* | Bağlantıdaki dosya indirme başladığındakiyle aynı değil. | İndirmeyi sıfırdan yeniden başlatın. |
| *"sunucu kaldığı yerden devam etmeyi desteklemiyor"* | Site indirmeye devam ettirmeye izin vermiyor. | İndirme baştan başlar. Sürekli kopuyorsa 1 bağlantı veya TorBox kullanın. |
| *"yeterli boş alan yok"* / *"disk dolu"* | Seçilen diskte yer kalmadı. | Dosya silin veya başka bir klasör / harici disk seçin. |
| *"bu disk FAT32 ve 4 GB'tan büyük dosya kabul etmez"* | USB bellek veya disk FAT32 biçiminde ve dosya 4 GB'tan büyük. | `/data` klasörüne indirin veya **exFAT** bir disk kullanın (biçimlendirme diskteki her şeyi siler). |
| *"USB/harici disk bağlı değil"* | PS4 seçilen klasörün diskini görmüyor. | Aynı diski bağlayıp tekrar deneyin: indirme kaldığı yerden devam eder. |
| *"PS4 bu indirme için 30 dakika boyunca boş bellek bulamadı"* | Aynı anda çok fazla işlem çalışıyordu. | Eşzamanlı indirme sayısını azaltıp tekrar deneyin. |

---

## 3. Arşiv çıkarma mesajları (ZIP, RAR, 7z)

| Görünen mesaj | Ne anlama gelir? | Ne yapmalı? |
|---|---|---|
| *"yanlış şifre"* / *"arşiv şifresi yanlış"* | Girilen şifre arşive ait değil. | Arşiv şifresi site şifresinden farklı olabilir. Paylaşan kaynaktan kontrol edin. |
| *"arşivin bir parçası eksik"* / *"arşivin bir cildi eksik"* | Dosya parçalara bölünmüş (`.part1.rar`, `.part2.rar`… veya `.rar`, `.r00`, `.r01`…) ve biri klasörde yok. | **Tüm parçaları aynı klasöre** indirip tekrar çıkarın. |
| *"bir parça hâlâ indiriliyor"* | Parçalardan biri henüz bitmedi. | Tüm parçaların bitmesini bekleyin. |
| *"bu RAR 4 (eski format) sıkıştırılmış…"* veya *"…parolalı ve uygulama bu türü henüz okuyamıyor"* | RAR dosyası eski formatla oluşturulmuş. 0.16.62 ve üzeri, yalnızca **sıkıştırılmamış ve şifresiz** RAR 4 açar; 0.16.61 ve öncesi hiçbir RAR 4 açmaz (mesaj: *"RAR 4 arşivleri (eski format) henüz desteklenmiyor"*). Güncel **RAR 5** normal şekilde açılır. | PC veya telefonda çıkarıp `.pkg` dosyasını PS4'e gönderin (**Dosyalar** sekmesi veya FTP ile). |
| *"bu disk FAT32 ve arşivde 4 GB'tan büyük bir dosya var"* | FAT32 diskler 4 GB'tan büyük tek dosya tutamaz. | Dahili diske veya **exFAT** biçimli bir harici diske çıkarın. |
| *"veriler uyuşmuyor: dosya bozuk"* / *"zip eksik"* | İndirilen dosya bozuk veya yarım gelmiş. | Tekrar indirin. Devam ederse sitedeki dosya bozuktur; başka bir bağlantı bulun. |
| *"bu öğe desteklenmeyen AES şifrelemesi kullanıyor"* | Uygulamanın henüz açamadığı bir ZIP şifreleme türü. | PC veya telefonda çıkarın. |
| *"bzip2/zstd arşivleri desteklenmiyor"* | Uygulamanın desteklemediği bir sıkıştırma formatı. | PC veya telefonda çıkarın. |
| *"dosyalar çıkarıldı ancak klasör yeniden adlandırılamadı"* | Çıkarma başarılı oldu, sadece son klasör adı verilemedi. | Dosyalar sonu `.extracting` ile biten klasördedir: **Dosyalar** sekmesinden yeniden adlandırıp `.extracting` kısmını silin. |
| Çıkarıldı ama hiçbir şey kurulmadı | Arşivin içinde PS4 PKG dosyası yoktu (ör. PC sürümü). | Arşiv içeriğini kontrol edin. |

---

## 4. Kurulum hataları (PKG Kur sekmesi)

PS4 bir paketi reddettiğinde uygulama, PS4'ün döndürdüğü kodu (`0x` ile başlar) gösterir.

| Görünen mesaj | Ne anlama gelir? | Ne yapmalı? |
|---|---|---|
| *"PS4 reddetti, büyük ihtimalle zaten kurulu"* (`0x80990015` veya `0x80990088`) | Oyun veya bu sürüm zaten PS4'te kurulu. `0x80990088` çubuk ilerlemeden hemen görünür. | **Güncelleme veya DLC** ise ana **oyunun** kurulu olduğunu kontrol edin. |
| *"kurulu oyunla uyuşmuyor"* (`0x80f00612`) | PS4 güncellemeyi kopyaladı ancak sonunda reddetti: farklı bir CUSA koduna veya sürüme ait. | PKG Kur sekmesinden oyunun CUSA koduna bakın (OPTIONS → Bilgi ekranı göstermeyebilir). Aynı CUSA kodlu ve mümkünse aynı kaynaktan oyun/güncelleme kullanın. Yeniden kurmadan önce kayıt (save) yedeği alın. |
| *"DLC kurulamadı"* (`0xd1c0000e`) | DLC için önce ana oyunun kurulu olması gerekir. | Önce oyunu, ardından DLC'yi tekrar kurun. |
| *"başka bir kurulum devam ediyor"* | PS4 aynı anda tek paket kurar. | Mevcut kurulumun bitmesini bekleyin; diğerleri sıraya alınır. |
| *"arka plan servisi çalışmıyor ve yalnızca o kurulum yapabilir"* | Uygulamanın arka plan servisi aktif değil. | Uygulamayı kapatıp açın. Devam ederse **GoldHEN** ve **PayLoader Server**'ı kontrol edin (bölüm 5). |
| *"Kurulum başarısız oldu (0x…)"* (başka bir kodla) | Uygulamanın henüz açıklamadığı bir PS4 hatası. | PKG'nin eksiksiz olduğunu (gerekirse tekrar indirin) ve boş alan olduğunu kontrol edin. Devam ederse **rapor gönderin** (bölüm 6): kod, nedeni bulmaya yardımcı olur. |

---

## 5. Arka plan servisi ve GoldHEN

**Arka plan servisi**, uygulama kapalıyken bile indirme, çıkarma ve kurulum yapan bölümdür ve GoldHEN tarafından
yüklenir.

| Görünen mesaj | Ne anlama gelir? | Ne yapmalı? |
|---|---|---|
| *"GoldHEN yükleyicisine ulaşılamadı"* / *"PS4 açıldığından beri GoldHEN etkin mi?"* | GoldHEN aktif değil veya **PayLoader Server** kapalı. | PS4'ü açtıktan sonra GoldHEN'i etkinleştirin. **GoldHEN → Debug Settings → Server Settings** bölümünden **PayLoader Server**'ı (port 9090) açın, sonra uygulamayı kapatıp açın. |
| *"arka plan servisi yanıt vermedi"* | Servis yanıt vermekte gecikti. | Uygulamayı kapatıp açın. |
| *"PS4'ün henüz ağ adresi yok"* | PS4 henüz ağa bağlanmadı. | Bağlanmasını bekleyin veya kablo/Wi-Fi bağlantısını kontrol edin. |
| Uygulama açılırken **GoldHEN payload** bildirimi | Uygulama arka plan servisini güncellerken **bir kez** görünmesi normaldir. | Bir şey yapmanıza gerek yok. **Her dakika** görünüyorsa `0.16.56` sürümündesiniz: en güncel sürüme güncelleyin. |

---

## 6. Mesajınızı bulamadınız mı? Rapor gönderin

Uygulama sayfasında **Günlük** sekmesini açıp **Rapor gönder**'e dokunun. **Ne yapmaya çalıştığınızı ve ne
gördüğünüzü** tek cümleyle (geliştiricinin daha rahat anlaması için **mümkünse İngilizce**) yazın (ör. *"tried a
link and got error 403"*). Yanıt isterseniz iletişim alanına X @kullanıcıadınızı veya e-postanızı bırakın.
Ayrıntılar: [Kılavuz, bölüm 21](GUIA.md#21-como-pedir-ajuda-mandar-o-log).
