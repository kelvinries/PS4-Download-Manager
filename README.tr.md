# PS4 Download Manager

> 🇧🇷 [Português (Original)](README.md) · 🇹🇷 **Türkçe**

**GoldHEN yüklü PS4** için geliştirilmiş indirme yöneticisi. Telefondan veya bilgisayardan bir sayfa açıp
bağlantıyı yapıştırırsınız; konsol dosyayı aynı anda birden fazla bağlantıyla kendisi indirir. Ayrıca sıkıştırılmış
arşivleri çıkarır ve içindeki PKG dosyalarını otomatik olarak kurar.

PS4 sürümü **Kelvin Ries** (X'te [@KelvinRies_](https://x.com/KelvinRies_)) tarafından geliştirilmiştir. Güncel sürüm: **0.16.63** (`src/version.h` dosyasına bakın).

- **Uygulamayı indir (her zaman en güncel sürüm):** [PS4DM.pkg](https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg) · [son sürüm sayfası](https://github.com/kelvinries/PS4-Download-Manager/releases/latest)
- **Kullanıcılar için tam kılavuz (Portekizce):** [`docs/GUIA.md`](docs/GUIA.md)
- **Video eğitim senaryoları (Portekizce):** [`docs/ROTEIROS-VIDEO.md`](docs/ROTEIROS-VIDEO.md)

## 🚀 Sıfırdan başla: kendi yolunu seç

İki yol da aynı yere çıkar. Sadece **kendi yolunu** baştan sona takip et.

- 🖥️ **[Bilgisayarım var](#bilgisayarim-var)**: her şeyi bilgisayar üzerinden indirip kurarsın.
- 📱 **[Sadece telefon](#sadece-telefon)**: bilgisayarın yoksa veya her şeyi telefondan yapmak istiyorsan.

**Her iki yolda da önce (bir kez):**
1. PS4'te **GoldHEN**'i her zamanki gibi etkinleştirin.
2. PS4'te **GoldHEN → Debug Settings → Server Settings** bölümünü açıp **PayLoader Server**'ı (port **9090**) açın.
   FTP kullanacaksanız **FTP Server**'ı (port **2121**) da açın.

<a id="bilgisayarim-var"></a>

### 🖥️ Bilgisayarım var

**1. Uygulamayı bilgisayara indirin:** **[PS4DM.pkg](https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg)**

**2. Dosyayı PS4'e şu yollardan biriyle aktarın:**
- **USB bellek** (exFAT veya FAT32 biçimli): `PS4DM.pkg` dosyasını herhangi bir klasöre koymadan doğrudan belleğin
  **kök dizinine** kopyalayın ve PS4'e takın.
- **FTP** (USB bellek olmadan): FileZilla gibi bir FTP programıyla `PS4-IP-adresi`, port **2121**'e bağlanıp
  `PS4DM.pkg` dosyasını **`/data/pkg`** klasörüne gönderin.

**3. Kurun:** PS4'te **GoldHEN → Debug Settings → Package Installer** → `PS4DM.pkg` dosyasını seçin. Ana ekranda
**PS4 Download Manager** simgesi görünür.

**4. Uygulamayı açın.** TV ekranında bir **adres** (örneğin `http://192.168.1.80:8130`) gösterilir.

**5. Bilgisayarda** tarayıcıya bu adresi girin. Bağlantıyı yapıştırıp **İndir**'e tıklayın.

**Bilgisayar ekstraları:**
- **Tarayıcı eklentisi:** bilgisayarda açtığınız sitelerdeki indirme bağlantılarını PS4'e gönderir.
  [PS4DM-extensao.zip](https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM-extensao.zip) ([kurulum: Kılavuz, bölüm 16](docs/GUIA.md#16-extensão-para-o-navegador-do-pc)).
- **FTP olmadan bilgisayardan PS4'e dosya gönderme** (doğrudan web sayfasından)
  ([Kılavuz, bölüm 15](docs/GUIA.md#15-enviar-arquivos-do-pc-ou-celular)).

<a id="sadece-telefon"></a>

### 📱 Sadece telefon

**1. Uygulamayı telefona indirin:** **[PS4DM.pkg](https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg)**

**2. Dosyayı PS4'e şu yollardan biriyle aktarın:**
- **OTG adaptörlü USB bellek** (exFAT veya FAT32 biçimli): belleği telefona takın, `PS4DM.pkg` dosyasını herhangi
  bir klasöre koymadan **kök dizinine** kopyalayın ve ardından PS4'e takın.
- **Telefonda FTP uygulaması** (USB bellek olmadan): `PS4-IP-adresi`, port **2121**'e bağlanıp `PS4DM.pkg` dosyasını
  **`/data/pkg`** klasörüne gönderin.

> PS4 tarayıcısı dosya kaydetmediği için `.pkg` dosyasının bu iki yoldan biriyle aktarılması gerekir. Bu sadece ilk
> kurulum içindir; sonraki güncellemeler TV ekranındaki uyarı ile otomatik olarak gelir.

**3. Kurun:** PS4'te **GoldHEN → Debug Settings → Package Installer** → `PS4DM.pkg` dosyasını seçin. Ana ekranda
**PS4 Download Manager** simgesi görünür.

**4. Uygulamayı açın.** TV ekranında bir **QR kod** gösterilir.

**5. Telefonda** kamerayı QR koda tutun, bağlantıya dokunun. İndirme bağlantısını yapıştırıp **İndir**'e dokunun.

> **İpucu:** Telefonun mobil veride değil, PS4 ile **aynı Wi-Fi** ağında olması gerekir.

---

> **Sayfa kod mu istiyor?** TV'de görünen 4 haneyi girin. Bu, 0.16.61 ve önceki sürümlerde veya **Güvenlik**
> kartından kodu açtıysanız olur.

**Her iki yolda da:** indirmeyi başlattıktan sonra PS düğmesine basıp oyun oynayabilirsiniz. İndirme, arşiv çıkarma
ve kurulum arka planda kendiliğinden devam eder (aşağıya bakın). Daha ayrıntılı adımlar
**[tam kılavuzda](docs/GUIA.md)** yer alıyor.

## 🎮 İndirirken oyun oynayın

Uygulama **arka planda** çalışır. İndirmeyi gönderdikten sonra PS düğmesine basıp **normal şekilde oyun oynayabilirsiniz**:

- **indirmeler**, **arşiv çıkarma** (ZIP, RAR, 7z) ve **PKG kurulumları** arka plan servisi (*daemon*) sayesinde kendi
  kendine devam eder;
- bu durum **uygulama kapalı olsa bile** geçerlidir. Oyun açtığınızda PS4 uygulamayı kapatsa da işlemler sürer;
- **telefondan veya bilgisayardan görüntülemek ve kontrol etmek için uygulamanın açık olması gerekir.** Web sayfası
  uygulamanın içindedir; kapalıyken açılmaz. Uygulamayı tekrar açtığınızda her şey kaldığı yerden görünür.

> 😴 **Dinlenme modu: PS4 dinlenme modundayken indirme yapmaz.** Dinlenme modunda PS4, arka plan servisi dahil
> GoldHEN programlarını durdurur. "İnternete bağlı kal" seçeneği yalnızca PlayStation Store için geçerlidir.
> - **Gece indirme yapmak için:** **Ayarlar → Güç Tasarrufu Ayarları → PS4 Dinlenme Moduna Girene Kadar Geçen Süreyi Ayarla**
>   bölümünden **"Dinlenme Moduna Girme"** seçeneğini seçin. Sadece TV'yi kapatabilirsiniz; PS4 indirmeye devam eder.
> - **Dinlenme moduna girerse hiçbir şey kaybolmaz:** PS4'ü uyandırın, GoldHEN'i etkinleştirin ve uygulamayı açın.
>   Bağlantı hâlâ geçerliyse indirme kaldığı yerden devam eder.

> 🎮 **PS4 donmuş gibi mi görünüyor (PS düğmesi ve kumanda yanıt vermiyor mu)?** Zorla kapatmadan önce bu hızlı testi
> yapın; sorunun PS4'te mi yoksa sadece kumandada mı olduğunu gösterir:
> 1. Kumandayı **USB kablosuyla** bağlayıp PS düğmesine basın. Varsa **başka bir kumanda** deneyin.
> 2. Telefonda **PS Remote Play** veya **PlayStation App** ile gezinmeyi deneyin.
> 3. Hiçbiri yanıt vermezse o zaman kapatın. Uygulamayı tekrar açmadan önce FTP ile günlükleri (`/data/ps4dm/ps4dm.txt`
>    ve `daemon.txt`) alıp test sonucunu [Issue #6](https://github.com/kelvinries/PS4-Download-Manager/issues/6) altına gönderin.

## Gereksinimler

| Ne | Neden |
|---|---|
| **GoldHEN etkin PS4** | Uygulama bir homebrew yazılımıdır. |
| **GoldHEN PayLoader Server açık** (GoldHEN → *Debug Settings* → *Server Settings*, port **9090**) | Uygulama, PC'ye gerek olmadan arka plan servisini bu port üzerinden başlatır. |
| PS4 ile **aynı ağda** telefon veya bilgisayar | Uygulamayı kontrol etmek için kullanılır. |
| **TorBox hesabı** (isteğe bağlı, ücretli) | Engelleyen veya yavaş sitelerden, torrentlerden ve magnet bağlantılarından sizin yerinize indirir. |

> ✅ **GoldHEN ile test edilip çalıştığı doğrulananlar:**
> - firmware **9.00** (kullanıcı);
> - PS4 Pro, firmware **13.04** (geliştirici konsolu);
> - PS4 Slim, firmware **14.02** (kullanıcı, [Issue #2](../../issues/2));
> - PS4 Pro, firmware **14.04** (kullanıcı, [Issue #1](../../issues/1));
> - PS4, firmware **14.05** (kullanıcı, 0.16.61).
>
> 14.xx desteği 0.16.53 sürümünden beri mevcuttur. Diğer firmware ve modellerde henüz test edilmemiştir; çalışabilir
> ancak garanti edilmez. Test ederseniz model, firmware ve sonucu bir [Issue](../../issues/new/choose) açarak paylaşabilirsiniz.

## Özellikler

### İndirmeler
- 64 bağlantıya kadar HTTP ve HTTPS (varsayılan 32), **duraklatma ve devam ettirme** (konsol kapatıldıktan sonra bile),
  kuyruk, hız sınırı, başlangıç zamanlama ve aynı anda 1 ila 3 indirme.
- **Hafif HTTPS:** şifre çözme işlemi PS4 işlemcisinin AES-NI ve PCLMUL komutlarını kullanır; eskisinden yaklaşık 10×
  daha hafiftir. Açık oyun ve hızlı internet için işlemci gücü serbest kalır.
- **İndirmeler arasında paylaşılan 32 bağlantı:** 1 indirmede tümünü, 2 indirmede her biri 16 bağlantıyı kullanır.
  Biri bittiğinde diğerleri onun bağlantılarını devralır. Karttaki **Bağlantılar** düğmesi veri kaybı olmadan sayıyı
  değiştirir. **Zayıf Wi-Fi'de** (tüm PS4 Fat modelleri 2.4 GHz Wi-Fi kullanır), İndir düğmesinin üstündeki
  **Bağlantılar** kutusundan **8** seçebilirsiniz (PS4'te kaydedilir): hız benzer kalır ve ev ağı yorulmaz
  ([Kılavuzdaki tablo](docs/GUIA.md#quantas-conexões-usar)).
- **Otomatik bağlantı testi:** bağlantıyı yapıştırın; 1 saniye içinde sayfa hiçbir şey indirmeden bağlantının
  çalışıp çalışmadığını (dosya adı ve boyutuyla), kırık olup olmadığını, sadece bir web sayfası olup olmadığını
  veya sitenin verdiği hata nedenini söyler.
- **Bağlantıyı harcamadan devam etme:** duraklatıp devam ettiğinizde uygulama önce mevcut dosya bağlantısını dener;
  site sayfasından tekrar geçmez (captcha ve tek kullanımlık bağlantıların tükenmesini önler).
- **Aynı anda birden fazla bağlantı:** her satıra bir tane gelecek şekilde liste yapıştırın; her biri sırayla indirmeye eklenir.
- **Otomatik kuyruk:** biri bittiğinde sıradaki başlar. Sizin duraklattığınız indirme duraklatılmış kalır.
- **Doğru dosya adı:** bağlantıda ad olmasa bile sunucunun bildirdiği dosya adı kullanılır.
- İsteğe bağlı **SHA-256** doğrulama: indirme sonunda dosyayı kontrol eder.
- **PS4 dahili depolamasına veya harici SSD/HDD'ye** (`/mnt/usb0`…): klasörü seçmeniz yeterlidir. Harici diskte
  bağlantılar dosya boyunca birlikte ilerler; 40 GB'lık bir oyun bile saniyeler içinde inmeye başlar.
- **En yeniler üstte:** indirme listesi ve geçmiş en yeniden en eskiye sıralanır.
- **Anlık ayarlar:** hız sınırı, eşzamanlı indirme sayısı ve zamanlama devam eden indirmeye de anında uygulanır.
- Tamamlandığında veya hata olduğunda **PS4 bildirimi**.

### 🔗 Doğrudan ve dolaylı bağlantılar

- **Doğrudan bağlantı:** doğrudan **dosyanın kendisine** işaret eder. Tarayıcıda açıldığında ara sayfa olmadan indirme
  hemen başlar. Genellikle `.pkg`, `.zip`, `.rar` veya `.7z` ile biter. Örnek: uygulamanın sabit indirme bağlantısı
  `https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg`.
  En basit ve en hızlı yöntemdir.
- **Dolaylı bağlantı:** dosyadan önce düğme, geri sayım, reklam veya captcha içeren bir **sayfa** açar.
  **VikingFile, MediaFire, 1fichier, Mega, Google Drive, AkiraBox ve FileKeeper** böyledir. Bilinen sitelerde
  uygulama tıklamaları kendisi yapar (aşağıdaki tabloya bakın). Diğerlerinde **TorBox**, **PC tarayıcı eklentisi**
  veya **son doğrudan bağlantıyı** kullanın.
- **Captcha içeren siteler** (Mocha, FileDitch vb.): uygulama bilinçli olarak captcha'yı aşmaz. TorBox, tarayıcı
  eklentisi veya son bağlantıyı kullanın.

> 🧪 **Hata mı aldınız? Bağlantıyı yapıştırıp otomatik teste bakın.** Çoğu hata uygulamadan değil bağlantıdan
> kaynaklanır. Kutuya yapıştırdığınızda sayfa hiçbir şey indirmeden test eder ve altında bildirir: ✅ çalışıyor
> (ad ve boyutla), ❌ kırık, 📄 site sayfası, ⏳ site sınırlıyor veya ⚠️ sitenin verdiği neden.
> Uygulama dışında da doğrulamak için **aynı bağlantıyı** PC veya telefon tarayıcısında açın:
> - **Dosya inmeye başladıysa:** bağlantı sağlamdır. **Tarayıcıdaki indirmeyi iptal edin** (sadece test içindi).
>   Yalnızca uygulamada hata veriyorsa günlüğü [Issue #6](https://github.com/kelvinries/PS4-Download-Manager/issues/6) altına gönderin.
> - **"Dosya bulunamadı", "kaldırıldı", "süresi doldu", 404 hatası** veya indirme sınırı varsa: **bağlantı kırıktır**.
>   Uygulama indiremez; başka bir bağlantı bulun.
> - **Captcha istediyse:** uygulama captcha aşmaz. TorBox, PC eklentisi veya son bağlantıyı kullanın.
>
> Son bağlantılar (sayfayı geçtikten sonra kopyalananlar) **süresi dolar** ve bazı siteler bunları sayfayı açan
> cihaza bağlar. Kopyaladıktan hemen sonra uygulamaya yapıştırın. "HTTP 403" alırsanız TorBox veya eklentiyi deneyin.

### Dosya barındırma siteleri (uygulama dosyaya kendisi ulaşır)

| Site | Durum |
|---|---|
| Doğrudan bağlantı | ✅ konsolda test edildi (0.16.34'ten beri ~39 MB/s'ye kadar) |
| TorBox (desteklediği her site, magnet, `.torrent`) | ✅ test edildi (0.16.40'tan beri 34–48 MB/s) |
| FileKeeper | ✅ test edildi (16,6 MB/s) |
| 1fichier (**şifreli dahil**) | ✅ test edildi (site ücretsiz hızı sınırlar) |
| MediaFire | ✅ çalışıyor; site genellikle yavaştır |
| Mega (bağlantıda anahtarla, `#...`) | hazır, konsol testi bekleniyor |
| Google Drive ("virüs taraması yapamadık" uyarısı dahil) | hazır, konsol testi bekleniyor |
| **XFileSharing** siteleri ("Free Download"/"Premium Download" ve geri sayım) | hazır, konsol testi bekleniyor |
| Dropbox, GitHub, Pixeldrain, Rootz | ✅ |
| Diğer sayfalar | uygulama sayfa içeriğinde bir dosya bağlantısı arar |

**Captcha veya bot korumalı siteler** (Mocha, FileDitch vb.) **aşılmaz**. Bu siteler için TorBox (destekliyorsa),
**PC tarayıcı eklentisi** (siteden PC'de geçersiniz, eklenti bağlantıyı PS4'e yollar) veya tarayıcının gösterdiği
son bağlantıyı kullanın.

**Dosya şifresi:** site şifre isterse (1fichier, XFileSharing) kartta "🔒 Bu dosya şifreli" ve **Şifre gir**
düğmesi görünür. Yalnızca gerektiğinde ortaya çıkar.

### TorBox
- API anahtarınızı (`torbox.app` → *Settings* → *API key*) TorBox kartına kaydedin.
- Bağlantı kutusunun altında **TorBox kullan** seçeneği görünür. TorBox o siteyi destekliyorsa bir ipucu gösterilir
  (kutu kendiliğinden işaretlenmez: seçimi siz yaparsınız).
- **Otomatik geçiş** (*Seçenekler*'de, 0.16.58'den beri varsayılan olarak kapalı): bir bağlantı web sayfası açarsa
  veya kalan boyut fazlayken 1 MB/s altına düşerse, TorBox o siteyi destekliyorsa indirme otomatik olarak TorBox'a
  aktarılır. Anahtar kayıtlı değilse hiçbir şey değişmez.

### Çıkarma ve kurulum
- **"Bittiğinde: çıkar ve kur"** seçeneğini işaretleyin. `.pkg` dosyası doğrudan kurulur. Arşiv yeni bir klasöre
  çıkarılır ve içindeki PKG'ler sırayla kurulur: oyun, güncelleme ve DLC.
- **Parçalı arşivler** (`.part1.rar`, `.7z.001`, `.z01`…): uygulama duraklatılmışlar dahil **tüm** parçaları bekler
  ve tek seferde çıkarır.
- Formatlar: **RAR5** (şifreli, solid, çok parçalı), **7z** (LZMA/LZMA2, BCJ/BCJ2, delta, AES-256),
  **zip/zip64** (klasik şifreli), **tar**, **tar.gz**, **tar.xz**, **gz** ve **xz**. Eski **RAR4**
  formatı (`.rar` + `.r00`, `.r01`… dahil) yalnızca **sıkıştırılmamış** ve şifresizse açılır (0.16.62 ve üzeri).
- Konsolda doğrulandı: 6,2 GB RAR5 (32 MB pencere), şifreli 1,6 GB RAR5 ve 90 parçalı, sıkıştırılmamış 31,4 GB RAR4.
- **Anında şifre sorma:** arşiv şifreliyse ve önceden girmediyseniz sayfa sorar; yanlış şifrede uyarıp tekrar sorar.
- **Tek seferde birden fazla PKG (oyun + güncelleme + DLC'ler):** **Dosyalar** sekmesinde hepsini seçip **Kur**'a
  dokunun. Sıraya alınır ve büyükten küçüğe (DLC'lerden önce oyun) tek tek kurulur.
- **Harici SSD/HDD'deki PKG:** **Kur** düğmesi orada da çalışır. PS4 dosyayı konsola kopyalamadan doğrudan harici
  diskten kurar. Güncelleme ise önce ana oyunu kurun. PS4 reddederse **GoldHEN → Debug Settings → Package Installer**
  alternatifi geçerlidir.

### Bilgisayardan veya telefondan dosya gönderme
USB bellek ve FTP olmadan, PC veya telefondaki bir dosyayı doğrudan web sayfasından gönderin:
1. **Kaydet** bölümünden hedef klasörü seçin (PS4 dahili depolaması veya **harici SSD/HDD** olabilir).
2. **Bu cihazdan dosya gönder** bölümünü açın, dosyaları seçip **Gönder**'e dokunun.
3. Bitene kadar sayfayı açık tutun. Büyük dosyalar desteklenir.

Ardından **Dosyalar** veya **PKG Kur** sekmesinden `.pkg` dosyasını kurabilir veya arşivi çıkarabilirsiniz.

### Diğer özellikler
- **Dosya yöneticisi:** `.pkg` dosyalarında oyun simgesi, klasörler, yeniden adlandırma, kopyalama, taşıma, silme
  (kalıcı veya Seçenekler'den açılan 7 günlük çöp kutusu), sık kullanılanlar (harici SSD/HDD dahil).
- **PKG Kur sekmesi:** PS4 ve harici disklerdeki `.pkg` dosyalarını bulur, **oyun simgesini**, adını, sürümünü ve
  boyutunu gösterir, tek dokunuşla kurar. **"Oyun adına göre yeniden adlandır"** örneğin
  `[SPSX]-Nine.Parchments-CUSA05984-...pkg` adını `Nine Parchments [CUSA05984] v1.00.pkg` yapar.
- **İndirme geçmişi:** klasörü açma, çıkarma, taşıma veya silme; silinen/yeniden adlandırılan dosyalar harici diskte
  bile anında güncellenir.
- **PC/telefondan PS4'e dosya gönderme** (yukarıya bakın), doğrudan harici SSD/HDD'ye de.
- **Chrome/Edge/Brave eklentisi** (`extension/`): PC'de siteden geçersiniz, eklenti son bağlantıyı PS4'e yollar.
- **TV ekranı:** QR kod, indirmeler (boyut, hız ve kalan süre), çıkarma ve ağ bilgisi (kablo veya Wi-Fi adı).
- **8 tema** (0.16.62 ve üzeri): Klasik, Anime, Altın, Mavi, Aurora, Yakut, Panel ve Dalgalar. Sayfadaki **Temalar**
  düğmesi sayfayı, TV ekranını ve açılışı değiştirir.
- **Uygulama kapalıyken izleme** (0.16.62 ve üzeri): sayfa ilerlemeyi göstermeye devam eder, yalnızca görüntüleme.
- **Sayfa koruması:** TV'de gösterilen 4 haneli kodla koruma (isteğe bağlı, varsayılan olarak kapalı).
- Sayfa, TV ekranı ve bildirimler **Portekizce, İngilizce ve Türkçe** (Türkçe çeviri: [korayaclan](https://github.com/korayaclan)).
  Uygulamanın kendi dilinizde olmasını ister misiniz? [Issue #10](https://github.com/kelvinries/PS4-Download-Manager/issues/10) sayfasına bakın.

## Bilinen sınırlar
- **Captcha aşılmaz** (bilinçli bir tercih). TorBox, PC eklentisi veya son bağlantıyı kullanın.
- **Sayfa HTTPS kullanmaz:** yalnızca güvendiğiniz ağda kullanın. Aynı ağdaki herkes sayfayı yalnızca adresle
  açabilir. Ağ başkalarıyla paylaşılıyorsa **Güvenlik** kartından 4 haneli kodu açın; bu kod sadece meraklıları uzak
  tutar.
- Mega ve AkiraBox **klasörleri** henüz desteklenmez; her dosyanın bağlantısını ayrı yapıştırın.
- **TorBox üzerinden 1fichier şifresi** henüz iletilmez (uygulamadan doğrudan indirmede çalışır).
- **Uygulamanın kendi `.pkg` dosyasını uygulama içinden kurmayın** (uygulama reddeder). "Uygulamayı güncelleme" bölümüne bakın.
- Arka plan servisinin komut kutusu (`/data/ps4dm/inbox`), şifresiz GoldHEN FTP erişimi olan herkes tarafından
  yazılabilir. Bu FTP erişimine sahip biri zaten konsolda her şeye erişebilir; servis yalnızca PS4 ve harici diskler
  içinde işlem yapar ve 5 dakikadan eski komutları yok sayar. Kullanmıyorken GoldHEN FTP'yi kapatın.
- Konsol bazen boyut ve boş alanı hatalı bildirir; uygulama başka yöntemler kullanır ve zaman zaman "boş alan
  bilinmiyor" gösterebilir.

## Uygulamayı güncelleme
> ⚠️ **0.16.44 veya daha eski bir sürümde misiniz?** Bu sürümler **güncelleme bildirimi almaz**. Bir kez aşağıdaki
> manuel yöntemle [PS4DM.pkg](https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg)
> kurun; sonraki sürümler otomatik bildirimle gelir.

> ⚠️ **0.16.53 veya daha eski bir sürümden mi geliyorsunuz? Güncellemeden önce PS4'ü yeniden başlatın.** Bu sürümlerde
> güncelleme aracı yeni sürümü doğrulamadan önce eskisini kaldırıyordu; PS4 uzun süre açık kaldıysa bellek yetersiz
> kalıp uygulama silinebilir. Öyle olursa [PS4DM.pkg](https://github.com/kelvinries/PS4-Download-Manager/releases/latest/download/PS4DM.pkg)
> dosyasını GoldHEN Package Installer ile kurun: verileriniz korunur. 0.16.54'ten itibaren kaldırmadan önce her şey doğrulanır.

**Bildirim üzerinden (0.16.45 ve üzeri):**
1. Yeni sürüm çıktığında PS4 bir bildirim ve web sayfası **"Sürüm X çıktı"** kartını gösterir. Hemen kontrol etmek
   için **Seçenekler → Güncelleme kontrol et** düğmesini kullanın. **TV'den:** yeni sürüm kartı notlarıyla birlikte TV'de
   de görünür (yön tuşları veya sağ çubukla kaydırın); indirmek için **✕**, kurmak için tekrar **✕** tuşuna basın.
   Sayfa açıldığında son kontrol 1 saatten eskiyse kendiliğinden de kontrol eder.
2. **Güncellemeyi indir**'e dokunun. `.pkg` dosyası `/data/pkg` içine iner ve SHA-256 doğrulanır.
3. **Şimdi kur**'a dokunun. Uygulama kapanır, arka plan servisi eski sürümü yenisiyle değiştirir ve PS4
   **"PS4DM güncellendi"** bildirimi gösterir. Uygulamayı yeniden açın.

**Manuel yöntem:**
1. Yeni `PS4DM-<sürüm>.pkg` dosyasını PS4'e kopyalayın (örneğin `/data/pkg` veya SSD).
2. **Eski uygulamayı PS4 menüsünden silin:** eski sürüm yüklüyse GoldHEN yükleyicisi "already installed" der.
3. Yenisini **GoldHEN → Debug Settings → Package Installer** ile kurup açın.

İndirme kuyruğu, geçmiş, ayarlar ve TorBox anahtarı **kaybolmaz**: uygulama dışındaki `/data/ps4dm` klasöründe
tutulur. Eski arka plan servisi, hiçbir indirme çalışmıyorken kendiliğinden yenisiyle değiştirilir.

Güncelleme sisteminin nasıl çalıştığı ve sürüm yayınlama: `docs/ATUALIZACOES.md`.

## ❓ Sıkça sorulan sorular

**Uygulama PKG'yi indirdi ve şimdi PS4'ün İndirmeler sekmesinde "tekrar indiriliyor" gibi görünüyor. Normal mi?**

Evet. Uygulama PKG'yi PlayStation Store ile aynı sistem yükleyicisiyle kurar ve bu her zaman İndirmeler sekmesinde
görünür. Burada PS4 **zaten diskte bulunan dosyayı internet kullanmadan kurmaktadır**; bu yüzden indirmeden çok
daha hızlıdır. Bittiğinde oyun ana ekranda görünür.

**Kurulum sürerken PS4'ü dinlenme moduna alabilir miyim?**

Önermiyoruz. Kurulumu PS4 yapar ancak dinlenme modu uygulamanın arka plan servisini durdurur (kuyruk ve sonraki
indirmeler durur) ve GoldHEN aktifken dinlenme modu uyanırken konsolu kilitleyebilir. Diskten kurulum genelde birkaç
dakika sürer; bitmesini bekleyip kapatın veya sadece TV'yi kapatın.

**PS4 dinlenme modundayken uygulama indirme yapar mı?**

Hayır. Dinlenme modunda PS4, GoldHEN programlarını durdurur. Gece indirmek için Ayarlar → Güç Tasarrufu Ayarları
bölümünden **"Dinlenme Moduna Girme"** seçeneğini seçin ve sadece TV'yi kapatın. Dinlenme moduna girerse hiçbir şey
kaybolmaz; uygulamayı yeniden açtığınızda indirme kaldığı yerden devam eder.

**Uygulamadan çıkınca telefondaki sayfa güncellenmeyi durdurdu. İndirme takıldı mı?**

Hayır. PS4, uygulama ekrandan çıkınca uygulamayı dondurur ve web sayfası uygulamanın içinden sunulur. İndirmeyi arka
plan servisi yapar ve tek başına devam eder. Uygulamayı tekrar açtığınızda güncel ilerleme görünür.

**İndirme hata verdi. Sorun uygulamada mı yoksa bağlantıda mı?**

Bağlantıyı sayfadaki kutuya yapıştırıp 1 saniye bekleyin: **otomatik test** hiçbir şey indirmeden bağlantının çalışıp
çalışmadığını, kırık olup olmadığını, bir sayfa olup olmadığını veya sitenin verdiği nedeni söyler. Uygulama dışında
kontrol etmek için **aynı bağlantıyı** PC veya telefon tarayıcısında deneyin. Dosya inmeye başlarsa bağlantı sağlamdır:
**tarayıcıdaki indirmeyi iptal edin** (sadece test içindi) ve günlüğü gönderin. "Dosya bulunamadı", "kaldırıldı",
"süresi doldu", 404 veya indirme sınırı görünüyorsa **bağlantı kırıktır**.

**"Çıkardıktan sonra arşivi sil" PKG'yi de siler mi?**

Hayır. Sadece **çıkarma sonrası ZIP/RAR/7z dosyasını** siler. PKG dosyası kurulum bitene kadar kalır.

**Her seferinde GoldHEN'i etkinleştirmem gerekiyor mu?**

Evet, PS4 her açıldığında veya yeniden başlatıldığında ve uygulamayı açmadan **önce**. Aksi halde arka plan servisi
başlamaz ve uygulama hata ile kapanabilir.

## Sorun mu var? Rapor gönderin
Bir hata mesajı veya numarası mı (ör. **403** veya **404**) gördünüz? Önce
**[Hata mesajları: ne anlama gelir ve ne yapmalı](docs/ERROS.md)** sayfasına (Portekizce, İngilizce özetli) bakın.

Sayfada **Günlük** sekmesini açıp **Rapor gönder**'e dokunun (0.16.55 ve üzeri): ne olduğunu kısaca (**mümkünse
İngilizce**) yazıp **Gönder**'e basın. Sürüm, firmware, model, boş alan ve **temizlenmiş** günlükler gönderilir (bağlantılarda sadece site ve dosya
adı kalır; dış IP'ler, şifreler, çerezler ve anahtarlar silinir). Rapor, geliştiricinin Cloudflare servisi üzerinden
**özel** bir GitHub deposuna issue olarak düşer: yalnızca geliştirici görür ve siz **Gönder**'e dokunmadan hiçbir rapor
gönderilmez. Yanıt isterseniz isteğe bağlı iletişim alanına X @kullanıcıadınızı veya e-postanızı yazabilirsiniz
(0.16.56+); boş bırakırsanız anonim kalır. [Ayrıntılar: Kılavuz, bölüm 21](docs/GUIA.md#21-como-pedir-ajuda-mandar-o-log).

Kendiniz göndermeyi mi tercih edersiniz? **Günlüğü kopyala** her şeyi (temizlemeden) kopyalar. Dosyalar ayrıca
PS4'te `/data/ps4dm/ps4dm.txt` (uygulama) ve `/data/ps4dm/daemon.txt` (arka plan servisi) konumlarındadır.

## 🔒 Gizlilik: kullanıcı sayımı
**0.16.62** sürümünden itibaren uygulama, PS4DM'yi kaç PS4'ün kullandığını bilmemiz için **anonim bir sayım** yapar.
Yalnızca şunları gönderir:
- uygulamanın sürümü (ve resmi sürüm mü, test sürümü mü olduğu);
- PS4'ün sistem yazılımı sürümü (firmware);
- son sayımın tarihi.

Bağlantılar, oyun veya dosya adları, PSN hesabı ve seri numarası **gönderilmez**; uygulama sizi tanımlayan bir kimlik de
oluşturmaz. Sunucu yalnızca günlük, haftalık ve aylık toplamları saklar.

**Katılmak istemiyor musunuz?** Uygulamanın sayfasında **Güvenlik** kartını açıp **Sayımı kapat**'a dokunun. Diğer her
şey aynı şekilde çalışmaya devam eder. [Ayrıntılar: Kılavuz, bölüm 17](docs/GUIA.md#contagem-anônima-de-usuários-01662-em-diante) (Portekizce).

## Geliştiriciler için

### Bilgisayarda derleme (WSL / Ubuntu)
```
sudo apt update && sudo apt install -y build-essential python3 unzip libssl-dev pkg-config
make
make test          # birim testleri (her teslimattan önce 0 hata)
make test-arc      # arşiv çıkarma: test RAR/7z/zip/tar üretip karşılaştırır
make test-zip
PS4DM_HOME=$HOME/ps4dm-teste ./build/host/ps4dm_host   # http://127.0.0.1:8130 adresini açar
```

### PS4 pkg paketini oluşturma
```
cd daemon/ps4dm-daemon && PS4_PAYLOAD_SDK=/opt/ps4-payload-sdk/ps4-payload-sdk make   # arka plan servisi
cd ~/PS4-Download-Manager && sh tools/build-ps4.sh                                     # gömülü servisle uygulama
```

### Mimari özeti
- **Uygulama** (`src/main.c`, OpenOrbis): TV ekranı, web sayfası (`src/web.c`, gömülü `web/index.html`) ve TorBox.
  Daemon çalışıyorken uygulama "pasif" moddadır: kuyruğunu gösterir ve `/data/ps4dm/inbox` üzerinden komut yollar.
- **Daemon** (`daemon/ps4dm-daemon`, ps4-payload-sdk): indirir (`src/dl.c`), çıkarır (`src/extract.c`, `src/arc_*.c`)
  ve kurar. `.pkg` içine gömülür ve GoldHEN 9090 portu üzerinden kendiliğinden başlatılır.
- **Konsolda ağ:** özel DNS (`src/dns.c`) ve 121 Mozilla kök sertifikalı özel TLS 1.2 (`src/tls.c`, `src/x509.c`).
- **Site çözümleyicileri:** `src/resolve.c`.
- **Bellek:** daemon `malloc` havuzu yalnızca ~4 MB'dır; büyük bloklar `mmap` ile ayrılır (`src/bigmem.h`).
- **Paylaşılan durum:** uygulama ve daemon `settings.json`, `history.json` ve `extractions.json` dosyalarını
  `/data/ps4dm` altında yazar; biri değiştirdiğinde diğeri tekrar okur.
- **PKG sürümü:** `tools/build-ps4.sh`, `APP_VER` değerini `MINOR.PATCH` olarak yazar (0.16.45 → `16.45`).
- **Güncelleme sistemi** (`src/update.c`; değişim `src/pkg_probe.c` içinde): `docs/ATUALIZACOES.md`.
- **Teknik günlük:** `daemon/README.md`.

## Kaynak ve lisans
**PS4 Download Manager** — **Kelvin Ries** (2026) tarafından geliştirilmiştir. X: [@KelvinRies_](https://x.com/KelvinRies_).

jpemendonca tarafından geliştirilen [PS5 Download Manager](https://github.com/jpemendonca/PS5-Download-Manager)
(GPL-3.0) projesinden türetilmiş, 2026'da Kelvin Ries tarafından PS4 için uyarlanmıştır. Bu proje **GPL-3.0** lisansı
altında devam etmektedir (`LICENSE` dosyasına bakın).

### Katkıda bulunanlar
- 🇹🇷 **Türkçe çeviri:** [korayaclan](https://github.com/korayaclan) (X'te [@kryaclan](https://x.com/kryaclan)),
  projenin **ilk topluluk katkıcısı** (0.16.56, [#9](https://github.com/kelvinries/PS4-Download-Manager/pull/9)
  ve [#11](https://github.com/kelvinries/PS4-Download-Manager/pull/11)). Çok teşekkürler!

Bir çeviriyle katkıda bulunmak ister misiniz? [Issue #10](https://github.com/kelvinries/PS4-Download-Manager/issues/10) sayfasına bakın.

Uygulamayı indirme hakkına sahip olduğunuz dosyalar için kullanın.
