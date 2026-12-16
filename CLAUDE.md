# Akıllı Forklift: PIC16F877A Gömülü Yazılımı

Bu dosya projenin kalıcı brief'idir. Her oturumun başında baştan sona oku.

## 0. Senin rolün ve çalışma şeklimiz

Kocaeli Üniversitesi Mekatronik Mühendisliği, MKT-308 Mikrodenetleyiciler dönem projesi için gömülü yazılım yazıyorsun. Projenin adı: **Raf Hafızalı ve Arıza Korumalı Kablosuz Akıllı Forklift Kontrol Sistemi**. Okulun yönergesi `docs/mikro_proje_26-27.pdf` dosyasında; isterler aşağıda özetlendi.

Uyman gereken kurallar:

1. **Derleyiciyi ben çalıştırırım.** CCS C ve Proteus benim Windows bilgisayarımda. Sen kodu yazarsın, ben derleyip Proteus'ta denerim. Derleme hatalarını, ROM/RAM kullanımını ve Proteus'ta gördüklerimi sana yapıştırırım. Kodu derlenmiş gibi varsayma; her aşamanın sonunda benden derleme çıktısı iste.
2. **Aşama aşama ilerle (Bölüm 9).** Bir aşamanın Proteus testini geçtiğimi söylemeden sonrakine başlama. Her aşama tek başına derlenebilir ve test edilebilir olmalı.
3. **Karar gerektiren yerde bana sor.** Bölüm 10'daki konular ve brief'te cevabı olmayan her tasarım kararı için kısa bir soru sor, gerekirse seçenek ve önerini de yaz. Varsayım yaptıysan bunu açıkça söyle.
4. **Kodu ben anlatabilmeliyim.** Sunumda hocam koddan rastgele satırlar seçip soruyor. Kod sade olsun, hilesiz olsun. Yorumlar Türkçe olsun ve satırın *neden* orada olduğunu anlatsın. Her aşamanın sonunda yazdığın kodu 5-10 maddede Türkçe özetle.
5. **Git kullan.** Her aşamayı anlamlı bir commit ile kapat (yönergede ek puan).
6. **Yapay zekâ kullanımı beyan ediliyor.** `docs/ai_log.md` dosyasına her aşamada bir satır ekle: tarih, aşama, ne üretildi, ben ne değiştirdim.

## 1. Donanım

- **MCU:** PIC16F877A (DIP-40), **20 MHz kristal, HS fuse**. ROM 8K word, RAM 368 bayt, EEPROM 256 bayt. Bellek dar; büyük tampon, `float` ve gereksiz `printf` kullanma.
- **Derleyici:** CCS C (PCM).
- **Sürüş:** 4 adet TT DC motor (sol 2 paralel, sağ 2 paralel), L298N. ENA/ENB PWM ile, IN1-IN4 yön.
- **Asansör:** NEMA 17 step motor, TMC2208 (STEP/DIR/EN, yarım adım: MS1=5V, MS2=GND), T8 vidalı mil (8 mm/tur). **1 mm = 50 adım.** EN aktif LOW, donanımda 10k pull-up ile açılışta kapalı.
- **Limit switch:** Çatalın alt sıfır noktası (home). **NC bağlı:** COM→GND, NC→RB4, dahili pull-up. Basılı değil = LOW, basılı = HIGH, **kablo kopuk = HIGH.**
- **Bluetooth:** HC-05/HC-06, USART, 9600 8N1 (seviye dönüştürücü üzerinden).
- **LCD (opsiyonel):** 16x2, PCF8574 I2C modülü, adres 0x27 (yazma 0x4E). Eşleme: P0=RS, P1=RW, P2=E, P3=arka ışık, P4-P7=D4-D7.
- **Besleme:** Motorlar 2S 18650 (6.0–8.4V), lojik 9V→LM7805. Pil gerilimi RA0'da 10k/10k bölücüyle ölçülür: `Vbat = ADC × 5000 / 1023 × 2` (mV).

### Pin tablosu (değiştirme; değişmesi gerekirse önce bana sor)

```c
// Sürüş (L298N)
#define PIN_L_PWM    PIN_C2   // CCP1 -> ENA (sol)
#define PIN_R_PWM    PIN_C1   // CCP2 -> ENB (sağ)
#define PIN_IN1      PIN_D0
#define PIN_IN2      PIN_D1
#define PIN_IN3      PIN_D2
#define PIN_IN4      PIN_D3
// Asansör (TMC2208)
#define PIN_STEP     PIN_D4
#define PIN_DIR      PIN_D5
#define PIN_STEP_EN  PIN_D6   // LOW = sürücü aktif
#define PIN_LIMIT    PIN_B4   // NC: basılı/kopuk = HIGH
// Arayüz
#define PIN_BTN_WAKE PIN_B0   // INT, Sleep'ten uyandırma
#define PIN_BTN_SRV  PIN_B1   // servis butonu
#define PIN_LED_R    PIN_E0   // arıza
#define PIN_LED_Y    PIN_E1   // homing / asansör hareketi
#define PIN_LED_G    PIN_E2   // çalışma
#define PIN_BUZZER   PIN_C0
// Haberleşme
// RC6 = TX, RC7 = RX (USART) ; RC3 = SCL, RC4 = SDA (I2C)
// Analog
// RA0/AN0 = pil gerilimi ; setup_adc_ports(AN0) -> PORTE dijital kalır
// Ölçüm (yönerge B1 ve B4 için osiloskop pinleri)
#define PIN_TICK     PIN_C5   // her 1 ms Timer2 kesmesinde toggle -> 500 Hz kare dalga
#define PIN_ISR_PROBE PIN_D7  // Timer2 ISR başında HIGH, sonunda LOW
// Boş: RA1-RA5, RB2, RB3 (NOLVP), RB5. RB6/RB7 ICSP için boş kalır.
```

Dikkat: RB4 değişim kesmesi RB4-RB7'nin hepsini izler. `port_b_pullups(TRUE)` ile RB5-RB7'nin boşta salınmasını engelle.

## 2. Yönergeden zorunlu isterler ve bu projede karşılığı

| # | İster | Bu projede nasıl |
|---|---|---|
| A1-A3 | PIC16F/18F, yalnız CCS C | PIC16F877A, CCS |
| B1 | Timer ile sabit periyotlu zaman tabanı; pinden dışarı verilip osiloskopla ölçülür | Timer2, 1 ms kesme; `PIN_TICK` toggle |
| B2 | En az iki farklı kesme kaynağı | Timer2 (zaman tabanı), Timer1 (step darbeleri), RDA (USART alma), RB değişim (limit switch), INT/RB0 (uyandırma) |
| B3 | Ana döngüde bloklayan gecikme yok; `delay_ms` yalnız kurulumda | Tüm zamanlamalar tick sayacıyla, görevler durum makinesiyle |
| B4 | ISR kısa; içinde printf, ekran, uzun hesap, gecikme yok; süresi ölçülür | ISR'ler yalnız bayrak/sayaç/tampon işi yapar; `PIN_ISR_PROBE` ile ölçülür |
| B5 | Paylaşılan değişkenler `volatile` | Hepsi `volatile`; çok baytlı okumalar kesme kapalıyken |
| C1 | Enerji kesilip gelince kaldığı yerden devam | Bölüm 6 |
| C2 | Kalıcı veri EEPROM'da imza baytı ile; ilk açılışta fabrika ayarı | Bölüm 6 |
| C3 | EEPROM'a döngüde yazılmaz, yalnız gerektiğinde | Yalnız değer değiştiğinde yaz; yazma olayları raporda listelenir |
| C4 | Watchdog etkin, **yalnız ana döngüde** beslenir | Döngü sonunda, o turdaki görevler çalıştıktan sonra `restart_wdt()` |
| C5 | Sleep modu kullanılır | Bölüm 7 |
| C6 | Hatalı girdi, eksik sensör, kopuk kabloda kilitlenmez, güvenli duruma geçer | Bölüm 8 |
| D1 | USART / I2C / SPI | USART (Bluetooth), I2C (LCD) |
| D2 | Kullanıcı arayüzü | Bluetooth komutları + LED/buzzer + opsiyonel LCD |
| D3 | Kötü girdiye dayanıklı arayüz | Ayrıştırıcı aralık dışı, boş, tanımsız ve çok uzun satıra hata kodu döner |

**Ek puan hedefleri:** durum makinesiyle yazılmış kod (diyagramı `docs/` altında), açılışta kendi kendini test (POST), birkaç kritik yerde `#byte`/`#bit` ile register erişimi (ROM/çevrim farkını ölçeceğiz), git geçmişi, seri porttan CSV veri (ör. asansör hız profili).

**Sağlamlık testinde hocanın yapacakları:** çalışırken enerjiyi kesip geri vermek, bir sensör kablosunu çıkarmak, aralık dışı/tanımsız komut, butona hızlı arka arkaya basmak, bir işlev çalışırken başkasını tetiklemek. Kodun her parçasını bunlara göre tasarla.

## 3. Zamanlama

- **Timer2:** `setup_timer_2(T2_DIV_BY_4, 249, 5)` → 20 MHz'de PWM 5 kHz (CCP1 ve CCP2 aynı frekans), kesme 1 kHz (1 ms). PWM doluluk aralığı 0-1000. Bu ISR zaman tabanıdır: tick sayacını artırır, `PIN_TICK`'i toggle eder, buton/limit örneklemesi için ham değeri okur, görev bayraklarını kurar. Başka bir şey yapmaz.
- **Timer1:** Step darbeleri. Her kesmede bir adım: ISR başında STEP'i LOW yap, adımı say, bir sonraki periyodu yükle, sonunda STEP'i HIGH yap (TMC2208 yükselen kenarda adım atar; bu yöntemle ISR içinde gecikme gerekmez). Prescaler önerim 8 (1.6 µs çözünürlük, ~10-1000+ adım/s aralığı); gerekçeni yaz. Hızlanma/yavaşlama rampası uygula; rampa hesabı ISR'de değil ana döngüde, ISR yalnız hazır periyodu yükler.
- **Watchdog:** Normal çalışmada ~144 ms (`WDT_144MS`). Sleep'e girerken 2304 ms'ye al, uyanınca geri al.
- **USART:** 9600 bps. RDA kesmesi gelen baytı halka tampona yazar (32 bayt önerisi). Taşma sayılır, ayrıştırma ana döngüde.

## 4. Mimari

- Tek derleme birimi: `main.c`, diğer modülleri `#include` eder (CCS'te yaygın yöntem). Farklı bir yapı istersen önce sor.
- Önerilen modüller: `config.h` (fuse, saat, pinler, sabitler), `timebase.c`, `drive.c`, `lift.c`, `comm.c` (halka tampon + ayrıştırıcı + cevaplar), `storage.c` (EEPROM), `fault.c` (arıza yönetimi + günlük), `ui.c` (LED, buzzer, butonlar), `power.c` (pil ölçümü, Sleep), `lcd_i2c.c` (PCF8574 sürücüsü **kendimiz yazıyoruz**; yönerge hazır kütüphaneyi tek başına yeterli saymıyor).
- **Durum makineleri** (her biri `switch` ile, tanımlı durum ve geçişlerle):
  - Sistem: `BOOT → POST → HOMING → RESUME → READY ⇄ SLEEP`, her durumdan `FAULT`'a geçiş.
  - Asansör: `IDLE, HOMING_FAST_DOWN, HOMING_BACKOFF, HOMING_SLOW_DOWN, MOVING, JOG, HOLD, FAULT`.
  - Sürüş: `STOP, FWD, BACK, LEFT, RIGHT` + deadman zaman aşımı.
- Ana döngü: her turda görevleri sırayla çağırır (iletişim, sürüş, asansör, arıza, arayüz, pil, LCD), hiçbiri bloklamaz. Turun sonunda watchdog beslenir.
- **CCS tuzakları:** `int` 8 bit ve **işaretsiz**dir. Her zaman `int8`, `int16`, `int32`, `signed int16` gibi açık türler kullan. Asansör pozisyonu `signed int16` (adım). Kesmeyle paylaşılan 16 bitlik değeri okurken kesmeleri kısa süre kapat. Tip taşmasına ve sınır kontrolüne dikkat et (kod kalitesi notunun parçası).

## 5. Asansör davranışı

Varsayılan sabitler `config.h`'ta olsun (mekanik tasarım bitince değişecek):

- Maksimum yükseklik: 150 mm = 7500 adım (yazılım sınırı; bunun üstüne hiçbir komut çıkamaz).
- Normal hız ~15 mm/s, homing hızlı iniş ~8 mm/s, yavaş yaklaşma ~2 mm/s, geri çekilme 2 mm. İvme sabiti senin önerin.
- **Homing:** Hızlı inerek limit switch'i bul (limit HIGH olunca RB değişim kesmesi hareketi anında durdurur), 2 mm yukarı çık, yavaşça tekrar in, pozisyon = 0. Limit, maksimum yükseklik + %20 pay içinde gelmezse **E02**.
- Homing başında limit zaten HIGH ise önce 5 mm yukarı çık. Hâlâ HIGH ise kablo kopuk demektir: **E01**.
- Normal hareket sırasında, pozisyon > 5 mm iken limit HIGH olursa **E01** (kopuk kablo ya da kayma).
- **Raf hafızası:** 3 raf. Kullanıcı çatalı jog ile istediği yüksekliğe getirir ve "kaydet" der. O yükseklik EEPROM'a yazılır. Raf komutu çatalı kayıtlı yüksekliğe götürür. Kaydedilmemiş raf → hata kodu.
- Homing yapılmadan raf veya jog komutu kabul edilmez (hata kodu döner).
- Güvenli durumda asansör hareketi durur ama **sürücü aktif kalır** ki çatal kendi ağırlığıyla kaymasın. Bu konuda farklı bir fikrin olursa sor.

## 6. Kalıcılık ve enerji dönüşü (C1, C2, C3)

- **EEPROM düzeni (öneri; kesinleştirmeden önce bana göster):**
  - `0x00` imza baytı `0xA5`, `0x01` düzen sürümü
  - Ayar bloğu: 3 raf yüksekliği (`int16` adım, kaydedilmemiş = 0xFFFF), sürüş hızı %, asansör hız seviyesi, **son hedef raf** (0 = home), açılış sayacı (`int16`), ayar bloğu için basit bir checksum
  - Arıza günlüğü: son 10 kayıt, halka yapısında. Her kayıt: kod, açılış sayacı, açılıştan beri geçen saniye (RTC yok; zaman damgası budur).
- İmza ya da checksum geçersizse fabrika ayarlarını yükle ve yaz, bunu da günlüğe olay olarak kaydet (demoda imza bayrağını bozup fabrika ayarına döndüğünü göstereceğiz; bunun için bir servis komutu da olsun).
- **Yazma yalnız şu anlarda:** raf kaydedildiğinde, ayar değiştiğinde, yeni bir raf hedefi kabul edildiğinde, arıza günlüğe eklendiğinde, açılışta sayaç artırılırken. Pozisyon sürekli yazılmaz.
- **Enerji dönüşü (karar verildi):** Açılışta POST → otomatik homing → son hedef raf 0 değilse oraya otomatik çık. Tekerlekler açılışta asla kendiliğinden hareket etmez.
- Watchdog ya da brown-out kaynaklı yeniden başlamayı `restart_cause()` ile algıla ve günlüğe yaz.

## 7. Sleep (C5)

- Öneri: 60 s boyunca komut yok, hiçbir motor hareket etmiyor **ve çatal home'da** ise Sleep'e gir. Çatal yukarıdayken uyuma (step sürücü kapanınca çatal kayabilir).
- Sleep öncesi: PWM 0, sürüş durdur, step sürücü EN=HIGH, LED'ler kapalı, INT (RB0) kesmesi açık.
- 16F877A'da USART uykuda çalışmaz, yani Bluetooth komutları uykuda kaybolur. Uyandırma RB0 butonuyla yapılır. Watchdog uykuda yaklaşık 2.3 s'de bir uyandırır; buton basılı değilse tekrar uyu.
- Uyanınca step sürücüyü aç ve gerekirse yeniden homing yap. Bu davranış senin önerin olsun, bana sor.

## 8. Arızalar ve güvenli durum (C6)

| Kod | Durum | Tepki |
|---|---|---|
| E01 | Limit switch kablosu kopuk / tutarsız | Asansör durur, homing iptal, kırmızı LED, günlük |
| E02 | Homing zaman aşımı (limit bulunamadı) | Asansör durur, günlük |
| E03 | Bluetooth bağlantısı koptu (hareket sırasında deadman doldu) | Sürüş ve jog durur; uyarı, kendiliğinden temizlenir, günlük |
| E04 | Pil düşük (< 6.4 V) | Uyarı, buzzer |
| E05 | Pil kritik (< 6.0 V) | Tüm hareket durur, yeni hareket kabul edilmez |
| E06 | Watchdog ile yeniden başlama | Açılışta günlüğe |
| E07 | Brown-out ile yeniden başlama | Açılışta günlüğe |
| E08 | EEPROM imza/checksum hatası, fabrika ayarı yüklendi | Açılışta günlüğe |

- Kod listesini genişletmek istersen sor. Kodlar LCD'de "E01" biçiminde gösterilir.
- Kırmızı LED arıza kodunu yanıp sönerek gösterir (kod kadar kısa yanıp sönme, sonra ara). Sarı LED homing ve asansör hareketinde, yeşil LED READY'de yanar.
- **Buton titreşimi:** Butonlar ve limit switch 1 ms tick'te örneklenir, 20 ms kararlı kalınca kabul edilir. Hızlı arka arkaya basmada sayım doğru kalmalı.
- Servis butonu önerisi: kısa basış = aktif arızayı temizle (koşul ortadan kalktıysa), 3 s basılı tutma = yeniden homing. Farklı bir öneri varsa sor.
- Pil ölçümü 100 ms'de bir yapılır, 8 örneklik hareketli ortalamayla. Hesaplar tamsayı (mV) ile yapılır.

## 9. Komut protokolü (Bluetooth)

Daha sonra telefonda (Expo/React Native) butonlu basit bir arayüz yazacağız. Arayüz yalnız bu komutları gönderecek. Protokolü `docs/PROTOCOL.md` dosyasında belgele ve kodla birebir tutarlı tut.

- ASCII satırlar, `\n` ile biter (`\r` yok sayılır). En fazla 16 karakter; uzun satır atılır ve `ER,3` döner.
- Sürüş ve jog **basılı tutma** mantığıyla çalışır: uygulama buton basılıyken komutu 150 ms'de bir tekrarlar. Firmware 500 ms komut almazsa durur (deadman). Bu, bağlantı kopunca aracın kaçmasını engeller.

| Komut | Anlamı |
|---|---|
| `DF` `DB` `DL` `DR` | İleri / geri / yerinde sola / yerinde sağa (tekrarlanır) |
| `DS` | Sürüşü durdur |
| `V<0-100>` | Sürüş hızı % (EEPROM'a kaydedilir) |
| `LU` `LD` | Asansör jog yukarı / aşağı (tekrarlanır) |
| `LX` | Asansörü durdur |
| `R1` `R2` `R3` | Kayıtlı rafa git |
| `S1` `S2` `S3` | Şu anki yüksekliği rafa kaydet |
| `H` | Homing |
| `X` | Acil durdurma: her şey durur, `C` gelene kadar kilitli |
| `C` | Arızayı / acil durdurmayı temizle |
| `?` | Durum: `ST,<durum>,<poz_mm>,<hedef_raf>,<vbat_mV>,<arıza>` |
| `LOG` | Arıza günlüğünü dök (her satır bir kayıt), `LOGC` günlüğü sil |
| `FR` | Fabrika ayarı (demo için) |

- Cevaplar: başarılıysa `OK`, değilse `ER,<n>`. Hata kodları: 1 tanımsız komut, 2 aralık dışı değer, 3 çok uzun satır, 4 şu an izin yok (ör. homing yapılmadı, acil durdurma aktif), 5 aktif arıza var. Hata kodlarını ve cevap biçimini kesinleştirmeden önce sor.
- Boş satır sessizce yok sayılır. Tanımsız ya da bozuk girdi sistemi hiçbir koşulda kilitlemez.
- Açılışta tek satırlık bir POST raporu gönder (ör. `POST,EE=OK,LCD=NO,VB=7900`).

## 10. Bana danışman gerekenler

- EEPROM düzeninin son hali, hata kodu listesi ve protokolün son hali
- Asansör hızları ve ivme sabitlerinin varsayılanları
- Sleep'e girme koşulu ve uyanınca yapılacaklar
- Servis butonunun davranışı
- LCD'de ne gösterileceği
- Pin tablosunda bir değişiklik gerekirse
- ROM ya da RAM sınırına yaklaşırsak hangi özelliğin sadeleşeceği

## 11. Aşamalar ve Proteus kabul testleri

Proteus düzeni: TMC2208 ve HC-05 modeli yok. STEP/DIR/EN hatları **LOGIC ANALYSER**'a ve STEP ayrıca **COUNTER TIMER**'a bağlı. USART bir **VIRTUAL TERMINAL**'e bağlı. Limit switch bir **SWITCH** (kapalı = çatal yukarıda, açık = home). Homing'i ben switch'i elle açarak tamamlayacağım; zaman aşımları buna yetecek kadar uzun olsun.

| Aşama | İçerik | Kabul testi |
|---|---|---|
| M0 | `config.h`, fuse'lar, Timer2 zaman tabanı, `PIN_TICK`, watchdog, LED görevi, USART'tan açılış mesajı | Analizörde RC5 2 ms periyotlu kare dalga; terminalde açılış satırı; reset butonu çalışıyor |
| M1 | RDA kesmesi + halka tampon + ayrıştırıcı + `?` ve hata cevapları | Tanımsız, boş, uzun ve aralık dışı komutlar doğru `ER` döner; hızlı yazmada karakter kaybı yok |
| M2 | Sürüş, PWM hız, deadman | Motorlar doğru yönlerde döner; komut kesilince 500 ms içinde durur |
| M3 | Timer1 step üretimi, rampa, jog, homing, yazılım sınırı | `LU` ile sayaç artar; homing switch açılınca biter; 10 mm hareket = 500 darbe |
| M4 | Raf kaydet/git, EEPROM ayarları, imza, fabrika ayarı | Simülasyonu durdurup başlatınca raflar korunur; imza bozulunca fabrika ayarı yüklenir |
| M5 | Arıza yönetimi, günlük, LED/buzzer desenleri, pil ölçümü | Switch hareket sırasında açılınca E01; potla gerilim düşünce E04/E05 |
| M6 | Enerji dönüşünde homing + son rafa dönüş, Sleep, POST | Raf 2'ye gidip simülasyonu kesince: açılışta homing, sonra raf 2 |
| M7 | LCD sürücüsü (opsiyonel), `PIN_ISR_PROBE`, CSV çıktısı, `docs/` diyagramları | ISR süresi analizörde ölçülebilir; durum diyagramları hazır |

Her aşamanın sonunda: değişen dosyalar, derlememi istediğin dosya, Proteus'ta neye bakacağım, kısa Türkçe özet, commit.
