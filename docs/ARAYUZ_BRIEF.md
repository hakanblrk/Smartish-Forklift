# Kumanda Arayüzü Brief'i (Bluefy + HM-10)

Bu dosya, telefon kumandasını sıfırdan yazacak oturum için hazırlandı. Önce bunu, sonra [PROTOCOL.md](PROTOCOL.md) dosyasını oku. Protokolün asıl kaynağı `firmware/comm.c` ve `firmware/system.c` dosyalarıdır; belgeyle çelişirse kod doğrudur.

## 1. Amaç ve kapsam

iPhone'da **Bluefy** tarayıcısında açılan, **HM-10** BLE modülü üzerinden forklifti süren tek sayfalık bir web arayüzü.

- **CLAUDE.md ile farklar (geçerli olan bu dosya):** CLAUDE.md'de Expo/React Native ve HC-05 yazar. Karar değişti: web sayfası + Web Bluetooth + HM-10. Neden: iOS, HC-05'in kullandığı klasik Bluetooth SPP'ye uygulamalardan erişim vermez, HM-10 ise BLE kullanır.
- **`firmware/` klasörüne dokunma.** Firmware M0-M7 bitti ve Proteus'ta denendi. ROM %91 dolu. Arayüz mevcut protokole uyar; firmware değişikliği gerekiyorsa önce kullanıcıya sor.
- Kod sade olsun: kullanıcı mekatronik öğrencisi, projeyi hocasına anlatacak. Framework ve derleme adımı olmadan düz HTML/CSS/JS öner. Yorumlar Türkçe olsun ve nedenini anlatsın.
- Arayüz dili Türkçe.
- Sunuma az gün var: önce çalışan çekirdek, sonra görünüm.

## 2. Donanım ve bağlantı

| Konu | Bilgi |
|---|---|
| Modül | HM-10 (BLE 4.0), PIC USART'ına bağlı: RC6 = PIC TX, RC7 = PIC RX |
| UART | 9600 8N1 (firmware'de sabit) |
| BLE servisi | `0xFFE0`, tam UUID `0000ffe0-0000-1000-8000-00805f9b34fb` |
| Karakteristik | `0xFFE1`, tam UUID `0000ffe1-0000-1000-8000-00805f9b34fb`; hem yazma hem bildirim (notify) |
| Paket boyu | Bir pakette 20 bayt varsay |

UUID'ler HM-10'un yaygın fabrika değerleridir. Klon modüllerde (CC41-A, AT-09 vb.) UUID, baud ya da AT komutları farklı olabilir. **Gerçek modülde doğrulanmadı.** İlk iş olarak nRF Connect ya da LightBlue ile servis ve karakteristiğe baktır.

Elektrik: HM-10 3.3 V, PIC 5 V ile çalışır. İki yönde de seviye dönüştürücü gerekir. PIC TX → HM-10 RXD'de 5 V modüle zarar verebilir. HM-10 TXD → RC7'de ise 3.3 V, PIC16F877A'nın Schmitt girişinin istediği 0.8 × VDD = 4 V'un altındadır.

## 3. Web Bluetooth ve Bluefy kuralları

- Web Bluetooth yalnız **HTTPS** sayfada çalışır. Dosyayı telefonda doğrudan açmak yetmez. GitHub Pages bir seçenektir (ücretsiz hesapta depo herkese açık olmalı); yayınlamadan önce kullanıcıya sor.
- `requestDevice()` yalnız kullanıcı dokunuşuyla çağrılabilir: bir "Bağlan" butonu şart.
- Önce `filters: [{services: [0xFFE0]}]` dene. Modül listede çıkmazsa yedek olarak `acceptAllDevices: true` ve `optionalServices: [0xFFE0]` kullan.
- Aynı anda tek GATT işlemi yapılabilir. Tüm yazmalar **tek bir kuyruktan** geçsin, biri bitmeden diğeri başlamasın.
- Yazma yöntemini `characteristic.properties`'e bakarak seç: varsa `writeValueWithoutResponse`, yoksa `writeValueWithResponse`, o da yoksa `writeValue`.
- Bluefy'ın hangi API'leri desteklediğini (ekranı açık tutma, titreşim, yeniden bağlanma) güncel belgesinden ya da cihazda doğrula; varsayma. Bunlar yoksa sayfa yine çalışmalı.
- Safari ve iPhone'daki Chrome Web Bluetooth desteklemez. `navigator.bluetooth` yoksa anlaşılır bir uyarı göster.
- Bilgisayarda geliştirme için **simülasyon modu** ekle: Bluetooth yerine cevap üreten sahte bir forklift. Donanım olmadan arayüz böyle denenir.

## 4. Protokol özeti

ASCII satır + `\n`. Satır en fazla 16 karakter. Tam ayrıntı PROTOCOL.md'de.

| Komut | Anlamı | Gönderme şekli |
|---|---|---|
| `DF` `DB` `DL` `DR` | İleri / geri / yerinde sola / yerinde sağa | Basılıyken 150 ms'de bir |
| `DS` | Sürüşü durdur | Buton bırakılınca |
| `LU` `LD` | Asansör yukarı / aşağı (jog) | Basılıyken 150 ms'de bir |
| `LX` | Asansörü durdur, homing'i iptal et | Buton bırakılınca |
| `V0`-`V100` | Sürüş hızı % (EEPROM'a yazılır) | Yalnız kaydırıcı **bırakılınca** |
| `G0`-`G150` | mm yüksekliğe git | Tek |
| `R1`-`R3` | Kayıtlı rafa git | Tek |
| `S1`-`S3` | Yüksekliği rafa kaydet | Tek, onay iste |
| `H` | Homing | Tek |
| `X` | Acil durdurma (kilitler) | Tek, **her zaman öncelikli** |
| `C` | Arıza / acil durdurma temizle | Tek, yalnız kullanıcı basınca |
| `?` | Durum | Yoklama (Bölüm 5.4) |
| `LOG` / `LOGC` | Arıza günlüğünü dök / sil | Tek, `LOGC` için onay iste |
| `FR` | Sonraki açılışta fabrika ayarı | Tek, onay iste, servis bölümünde |

Cevaplar: `OK` ya da `ER,n`.

| Kod | Kullanıcıya gösterilecek metin |
|---|---|
| `ER,1` | Tanımsız komut |
| `ER,2` | Değer aralık dışı |
| `ER,3` | Komut çok uzun |
| `ER,4` | Şu an izin yok. Nedeni ayrıca söylenmez: homing yapılmadı, X kilidi, çatal hareket ediyor ya da raf kayıtlı değil. Son `ST` durumuna bakıp tahmini neden göster |
| `ER,5` | Aktif arıza var |

Durum satırı: `ST,<durum>,<mm>,<son_raf>,<pil_mV>,<arıza>`, örnek `ST,READY,40,2,7900,E00`.

- Durumlar: `BOOT` (homing yapılmadı), `HOMING`, `READY`, `FAULT`, `ESTOP`.
- `mm` homing sırasında eksi olabilir. Yalnız `READY` iken yüksekliği kesin göster; diğer durumlarda "konum bilinmiyor" yaz.
- Pil, açılıştan ve uyanıştan sonraki ilk ~0.8 s `0` gelir: "ölçülüyor" yaz, arıza gösterme. Eşikler: 6400 mV altı düşük, 6000 mV altı kritik. Pil 2S, en fazla 8400 mV.
- Arızalar: `E00` yok, `E01` limit kablosu, `E02` homing'de limit bulunamadı, `E03` bağlantı koptu (3 s sonra kendiliğinden kalkar), `E04` pil düşük, `E05` pil kritik. `E06`-`E08` yalnız günlükte görünür: watchdog, brown-out, fabrika ayarı.
- E01 ve E02'den çıkış iki adımdır: `C`, sonra `H`.

Kendiliğinden gelen satırlar:

```
BOOT,FW=M6,RST=POR,STA=18,PCON=00,N=14
POST,EE=OK,VB=7900,LIM=0,OK        (sondaki ER: otomatik hareket yok)
AUTO,H        ardından OK ya da ER,n
AUTO,R2       ardından OK ya da ER,n
BTN,C / BTN,H ardından OK ya da ER,n
SLEEP / WAKE
LG,<sıra>,E<kod>,<açılış>,<saniye>  (LOG cevabı; sonunda OK)
```

## 5. Kolay gözden kaçan noktalar

### 5.1 Satırlar bölünmüş gelir
Bir bildirim yarım satır ya da birden fazla satır taşıyabilir. Gelenleri bir metin tamponunda biriktir, yalnız `\n` görünce işle, `\r`'yi at. Bağlantı kopunca tamponu temizle.

### 5.2 Hangi OK kime ait?
Cevaplarda komut numarası yok. Gönderilen komutları sırayla (FIFO) tut, gelen her `OK`/`ER` en eski bekleyen komuta aittir. İstisnalar:
- `?` komutunun cevabı `OK` değil `ST,...` satırıdır.
- `LOG` cevabı `LG` satırları ve sonda bir `OK`'dir.
- **`AUTO,...` ve `BTN,...` satırından hemen sonraki `OK`/`ER` o satıra aittir**, bekleyen komutu düşürme.
- Cevap 1 s içinde gelmezse komutu bekleyenlerden düşür, listeyi takılı bırakma.

### 5.3 Basılı tutma ve güvenlik
- Firmware 500 ms sürüş komutu almazsa durur ve `E03` yazar. Jog için süre ayrıdır. `?` bu süreleri yenilemez.
- Aynı hareket komutu kuyrukta zaten bekliyorsa yenisini **ekleme**. Birikirse buton bırakıldıktan sonra araç yürümeye devam eder.
- Buton bırakılınca bekleyen hareket komutlarını sil, `DS` ya da `LX`'i öne al.
- Durma şu olayların hepsinde tetiklensin: `pointerup`, `pointercancel`, `lostpointercapture`, sayfanın arka plana geçmesi (`visibilitychange`, `pagehide`), bağlantı kopması. Bağlantı koptuysa komut gönderilemez; tekrarı kes, aracı firmware'in zaman aşımı durdurur.
- `X` kuyruğu boşaltır ve en öne geçer. Ekranda her zaman görünür, büyük ve kırmızı olsun.
- Yeniden bağlanınca hiçbir hareket komutu ve `C` kendiliğinden gönderilmez.
- Uzun basışta iOS'un metin seçme, büyüteç ve yakınlaştırma davranışını kapat (`touch-action: none`, `user-select: none`, `-webkit-touch-callout: none`).

### 5.4 Yoklama uykuyu engeller
Gelen **her bayt** firmware'in 30 s'lik uyku sayacını sıfırlar. Arayüz durmadan `?` gönderirse forklift hiç uyumaz ve yönergedeki Sleep isteri (C5) gösterilemez. Öneri: kullanıcı etkinken 500 ms - 1 s'de bir `?`; son dokunuştan ~10 s sonra, çatal duruyorsa yoklamayı kes. Dokununca yeniden başlat.

Uyku yalnız homing yapılmış, çatal 0 mm'de ve arıza yokken olur. `SLEEP` gelince "Uykuda: forklift üzerindeki uyandırma butonuna (RB0) bas" yaz ve komut göndermeyi kes. Uykuda komutlar kaybolur, telefon uyandıramaz. `WAKE` gelince devam et.

### 5.5 LOG sırasında komut gönderme
Döküm bitene kadar firmware yeni satır işlemez, alma tamponu 32 bayttır. `LOG` yalnız araç dururken istensin. Dökümün sonundaki `OK` gelene kadar yoklamayı ve diğer komutları durdur. `X` yine gönderilir, ama en geç döküm bitince işlenir.

### 5.6 Bağlantı kurulunca
HM-10 bazı ayarlarda bağlantıda PIC'e `OK+CONN` yazar ve bu, firmware'in satır tamponunda kalır. Bu yüzden bağlanınca önce tek bir `\n` gönder, ~100 ms bekle, o arada gelen cevabı yok say, sonra `?` gönder. Tampon boşsa `\n` zararsızdır.

Telefon genelde açılıştan sonra bağlanacağı için `BOOT` ve `POST` satırları görülmeyebilir. Durumu her zaman `?` ile öğren.

### 5.7 Arayüzün bilemeyeceği şeyler
Kayıtlı `V` değeri ve hangi rafların kayıtlı olduğu protokolde okunamaz. Kaydırıcıyı bağlantıda kendiliğinden gönderme; "forkliftteki değer bilinmiyor" say. Fabrika değeri 60'tır.

### 5.8 Güç verilince otomatik hareket
Açılışta çatal ~1 s sonra homing yapar ve son rafa çıkar. Bu normaldir; `HOMING` sırasında bunu ekranda belirt. Tekerlekler kendiliğinden dönmez.

## 6. Ekran önerisi

Yatay ya da dikey düzeni kullanıcıya sor. İçerik:
- **Üst şerit:** bağlantı, durum, yükseklik, son raf, pil, arıza metni
- **Sürüş:** 4 yön butonu (basılı tut), hız kaydırıcısı
- **Asansör:** yukarı / aşağı (basılı tut), dur, homing, mm ile git
- **Raflar:** R1-R3 git; kaydetme ayrı ve onaylı
- **Acil durdur** (her ekranda) ve **Temizle**
- **Servis bölümü:** ham terminal (gönderilen/gelen satırlar), LOG tablosu, LOGC, FR

Sürüş ve asansör butonlarına iki parmakla aynı anda basılabilir. İzin verilmeyen butonları duruma göre pasif göster, ama `X`, `DS` ve `LX` hiçbir zaman pasif olmasın.

## 7. Aşamalar ve kabul testleri

| Aşama | İçerik | Kabul testi |
|---|---|---|
| A0 | İskelet, simülasyon modu, satır ayrıştırıcı, terminal | Bilgisayarda bölünmüş ve birleşik satırlar doğru işlenir |
| A1 | BLE bağlantısı, `?`, durum şeridi | iPhone + Bluefy + gerçek HM-10 ile `ST` görünür |
| A2 | Sürüş, asansör, X, basılı tutma | Tekerlekler havada: bırakınca hemen durur; Bluetooth kapatılınca ~0.5 s'de durur |
| A3 | Raflar, G, V, homing, hata metinleri | Raf kaydedilir, gidilir; `ER,4` ve `ER,5` anlaşılır gösterilir |
| A4 | LOG, uyku, görünüm | 30 s dokunmayınca `SLEEP` görünür; RB0 sonrası devam eder |

PIC hazır değilken A1, HM-10'un TXD-RXD uçlarını birbirine bağlayarak (loopback) denenebilir: gönderilen satır geri gelir.

## 8. Çalışma kuralları

- Kullanıcıyla Türkçe konuş. Tasarım kararlarını kısa seçeneklerle sor. Bir aşamanın testi geçti denmeden sonrakine geçme.
- Yeni dosyalar `arayuz/` klasörüne.
- Commit yazarı **yalnız hakanblrk**: `Co-Authored-By: Claude` ya da "Generated with Claude" satırı kesinlikle yok.
- Her aşama için `docs/ai_log.md`'ye bir satır ekle.
- Donanımda denenmemiş şeyi "çalışıyor" diye yazma.

Depo: https://github.com/hakanblrk/Smartish-Forklift
