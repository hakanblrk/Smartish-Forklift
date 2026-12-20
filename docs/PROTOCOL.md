# Bluetooth Komut Protokolü

Forklift ile telefon uygulaması arasındaki metin protokolü. Kod ile birebir tutarlıdır: [`firmware/comm.c`](../firmware/comm.c), sabitler [`firmware/config.h`](../firmware/config.h).

Sürüm: M6 (2026-12-20). Henüz yazılmamış komutların hangi aşamada geleceği tabloda belirtilmiştir.

## Bağlantı

- HC-05/HC-06, 9600 bps, 8 veri biti, parite yok, 1 stop biti (8N1).
- Tüm metin ASCII'dir.

## Satır biçimi (telefondan forklifte)

- Her komut bir satırdır. Satır `\n` (LF) **ya da** `\r` (CR) ile biter.
  - `\r\n` gönderilirse `\r` satırı bitirir, ardından gelen `\n` boş satır olur ve yok sayılır. Sonuç tek komuttur.
  - Proteus sanal terminali Enter'da yalnız `\r` gönderir; o da çalışır.
- Bir satır en fazla **16 karakter** olabilir. Daha uzun satır baştan sona atılır ve `ER,3` döner.
- Boş satır sessizce yok sayılır, cevap gönderilmez.
- Küçük harf büyük harfe çevrilir: `df` ile `DF` aynıdır.
- Tanımsız ya da bozuk girdi sistemi hiçbir koşulda kilitlemez.

## Cevap biçimi (forkliftten telefona)

Her cevap tek satırdır ve `\r\n` ile biter.

| Cevap | Anlamı |
|---|---|
| `OK` | Komut kabul edildi |
| `ER,1` | Tanımsız komut |
| `ER,2` | Aralık dışı ya da eksik değer |
| `ER,3` | Satır 16 karakterden uzun |
| `ER,4` | Şu an izin yok (ör. homing yapılmadı, acil durdurma aktif, işlev henüz yok) |
| `ER,5` | Aktif arıza var |

Her komut satırına tam olarak bir cevap satırı gelir (boş satır hariç).

## Komutlar

| Komut | Anlamı | Cevap | Durum |
|---|---|---|---|
| `?` | Durum sorgusu | `ST,...` satırı (aşağıda) | M5 ✔ (tüm alanlar gerçek) |
| `V<0-100>` | Sürüş hızı % (ileri/geri doluluk = V × 10, yerinde dönüş = V × 7) | `OK` / `ER,2` | M4 ✔ (EEPROM'a kaydedilir) |
| `DF` `DB` `DL` `DR` | İleri / geri / yerinde sola / sağa (150 ms'de bir tekrarlanır) | `OK` / `ER,4` (X) / `ER,5` (E05) | M2 ✔ |
| `DS` | Sürüşü hemen durdur | `OK` | M2 ✔ |
| `LU` `LD` | Asansör jog yukarı / aşağı, 5 mm/s (tekrarlanır) | `OK` / `ER,4` / `ER,5` | M3 ✔ |
| `LX` | Asansörü yavaşlayarak durdur; homing sürüyorsa iptal | `OK` | M3 ✔ |
| `H` | Homing. Asansör arızasından (E01/E02) sonra önce `C` gerekir | `OK` / `ER,4` / `ER,5` | M5 ✔ |
| `G<0-150>` | Çatalı verilen mm yüksekliğe götür, 15 mm/s | `OK` / `ER,2` / `ER,4` / `ER,5` | M3 ✔ |
| `R1` `R2` `R3` | Kayıtlı rafa git, 15 mm/s | `OK` / `ER,4` / `ER,5` | M4 ✔ |
| `S1` `S2` `S3` | Çatalın şu anki yüksekliğini rafa kaydet (EEPROM) | `OK` / `ER,4` / `ER,5` | M4 ✔ |
| `FR` | Fabrika ayarı (demo): imzayı bozar, **bir sonraki açılışta** fabrika ayarı yüklenir | `OK` | M4 ✔ |
| `X` | Acil durdurma: sürüş ve asansör hemen durur, `C` gelene kadar hareket komutları `ER,4` | `OK` | M5 ✔ |
| `C` | Arızayı / acil durdurmayı temizle (pil hâlâ kritikse `ER,5`) | `OK` / `ER,5` | M5 ✔ |
| `LOG` | Arıza günlüğünü dök, en yeni kayıt önce | `LG,...` satırları, sonra `OK` | M5 ✔ |
| `LOGC` | Günlüğü sil | `OK` | M5 ✔ |

### Değer kuralları

- `V`: `V` harfinden sonra 1-3 rakam, değer 0-100.
  - Geçerli: `V50`, `V0`, `V100`, `V05`, `V007` → `OK`
  - `V` (değer yok), `V101`, `V1000`, `V0007` (4 rakam), `V5X` → `ER,2`
  - `VX` (V'den sonra rakam yok) → `ER,1`
- `G`: `V` ile aynı kurallar, değer 0-150 (mm). `G151` → `ER,2`, `GX` → `ER,1`.
- `R` / `S`: tek rakam.
  - `R1`-`R3`, `S1`-`S3` geçerli
  - `R0`, `R4`, `S9` → `ER,2`
  - `R`, `RX`, `R12` → `ER,1`

## Sürüş davranışı (basılı tutma)

- Uygulama sürüş butonu basılı olduğu sürece `DF`/`DB`/`DL`/`DR` komutunu **150 ms'de bir** tekrarlar. Buton bırakılınca `DS` gönderir.
- **Deadman:** Forklift 500 ms boyunca hareket komutu almazsa kendiliğinden durur. Bağlantı koparsa araç kaçmaz. Yalnız sürüş komutları süreyi yeniler; `?` gibi komutlar yenilemez.
- **Yumuşak kalkış:** Hız her 10 ms'de en fazla 40 birim (PWM 0-1000 ölçeğinde) artar. Tam hıza yaklaşık 250 ms'de çıkılır. Yavaşlama ve durma anında olur.
- **Yön değişimi:** Hareket halindeyken başka bir yön (ya da dur) gelirse motorlar önce 50 ms serbest bırakılır, sonra yeni yöne sıfırdan kalkılır.
- **Durma:** Motorlar serbest bırakılır (PWM 0, IN1-IN4 LOW); fren yapılmaz.

## Asansör davranışı

- **Homing şart:** Açılışta konum bilinmez. `H` gelmeden `LU`, `LD` ve `G` `ER,4` döner (M6'da açılışta otomatik homing gelecek).
- **Homing adımları:**
  1. Limit zaten basılıysa önce 5 mm yukarı çıkılır ve limitin bırakılması beklenir.
  2. 8 mm/s ile aşağı inilir. Limit basılınca (RB değişim kesmesi) hareket kesilir.
  3. 2 mm yukarı çıkılır ve limitin bırakılması beklenir.
  4. 2 mm/s ile tekrar inilir. Limit basılınca konum = 0, durum `READY`.
- **Homing arızaları:**
  - Hızlı inişte 180 mm (150 mm + %20) içinde ya da yavaş inişte 10 mm içinde limit gelmezse `E02`.
  - Yukarı çıkıldıktan sonra limit 5 s içinde bırakılmazsa (kablo kopuk) `E01`.
- **Hızlar:** `G` 15 mm/s, jog 5 mm/s. Hızlanma ve yavaşlama 40 mm/s² rampa ile.
- **Yazılım sınırı:** 0-150 mm. `G151` `ER,2`; jog 0'ın altına ve 150 mm'nin üstüne çıkmaz.
- **Jog:** `LU`/`LD` 150 ms'de bir tekrarlanır. 500 ms gelmezse çatal yavaşlayarak durur. Ters yön gelirse önce durur, sonra döner.
- **Hareket izinleri:** `G` yalnız çatal dururken kabul edilir. Jog ya da `G` hareketi sürerken gelen `G`, `G` hareketi sürerken gelen jog `ER,4` döner. `LX` her zaman `OK`.
- **Hareket sırasında limit:** Çatal 5 mm'nin üstündeyken limit basılı görünürse (kablo kopuk ya da kayma) hareket kesilir, `E01`. 5 mm'nin altında ise yalnız durulur.
- **Dururken limit:** Çatal 5 mm'nin üstünde dururken limit 20 ms boyunca basılı görünürse `E01`.
- **Asansör arızasında (E01, E02):** Hareket hemen durur, step sürücü açık kalır (çatal kendi ağırlığıyla kaymasın). Konum geçersiz sayılır; `LU`/`LD`/`G`/`R`/`H` `ER,5` döner. Çıkış: önce `C` (ya da servis butonuna kısa basış), sonra `H`.

## Raf hafızası ve kalıcı ayarlar

- **Kaydetme:** Çatal jog ya da `G` ile istenen yüksekliğe getirilir, `S1`-`S3` ile kaydedilir. Yalnız homing yapılmış ve çatal dururken kabul edilir; hareket sırasında `ER,4`. Raf 0 mm olarak da kaydedilebilir.
- **Gitme:** `R1`-`R3` çatalı kayıtlı yüksekliğe götürür. Kaydedilmemiş raf → `ER,4`. Kabul edilen raf numarası **son hedef raf** olarak saklanır; enerji dönünce çatal homing'den sonra bu rafa çıkar (M6).
- **Son hedef raf:** `R<n>` ile `n` olur, `G` ile 0 olur (kayıtlı olmayan bir yüksekliğe enerji dönüşünde gidilmez). Jog ve `H` değiştirmez.
- **EEPROM'a ne zaman yazılır:** Yalnız değer **değiştiğinde**: raf kaydı, `V` hızı, son hedef raf, açılışta sayaç. Aynı değer tekrar gelirse (ör. aynı yükseklikte ikinci `S1`) yazılmaz. Çatalın konumu hiçbir zaman yazılmaz.
- **Yazma süresi:** Her bayt ~4 ms; firmware beklemeden, ana döngünün her turunda bir bayt yazar. Komutun `OK` cevabı yazma bitmeden gelir; birkaç bayt 20-50 ms içinde tamamlanır.
- **`FR`:** Ayarlar hemen değişmez. Reset ya da enerji kesip verme sonrası açılış `EE=NEW` gösterir: raflar silinir, hız %60, son hedef 0. Arıza günlüğü (M5) silinmez.

## Arızalar, günlük ve servis butonu

| Kod | Durum | Tepki | Nasıl kalkar |
|---|---|---|---|
| E01 | Limit switch kopuk / tutarsız (5 mm üstünde basılı görünüyor) | Asansör durur, homing iptal | `C`, sonra `H` |
| E02 | Homing'de limit bulunamadı | Asansör durur | `C`, sonra `H` |
| E03 | Hareket sırasında 500 ms komut gelmedi (bağlantı koptu) | Sürüş / jog durur | 3 s sonra kendiliğinden |
| E04 | Pil < 6.4 V | Uyarı, buzzer | Pil > 6.6 V olunca kendiliğinden |
| E05 | Pil < 6.0 V (ölçüm kablosu kopuksa da 0 V görünür) | Sürüş ve asansör durur, hareket komutları `ER,5` | Pil > 6.2 V iken `C` |
| E06 | Watchdog ile yeniden başlama | Açılışta günlüğe | — |
| E07 | Brown-out ile yeniden başlama | Açılışta günlüğe | — |
| E08 | EEPROM imza/checksum hatası, fabrika ayarı yüklendi | Açılışta günlüğe | — |

- `X` (acil durdurma) bir arıza kodu değildir; durum `ESTOP` olur, `C` ile kalkar.
- **Günlük:** Her yeni arıza (E01-E08) EEPROM'daki 10 kayıtlık halkaya yazılır; 11. kayıt en eskinin üstüne gelir. Elle testte her tek `DF`/`LU` 500 ms sonra E03 üretir; gerçek kullanımda uygulama buton bırakılınca `DS`/`LX` gönderdiği için yalnız bağlantı kopunca oluşur.
- **`LOG` çıktısı:** en yeni kayıt önce, her satır `LG,<sıra>,E<kod>,<açılış>,<saniye>`, sonunda `OK`. `<açılış>` kaydın oluştuğu açılışın sayacı (`BOOT` satırındaki `N`), `<saniye>` o açılıştan beri geçen süre. Örnek:
  ```
  LG,1,E03,7,42
  LG,2,E01,7,15
  LG,3,E08,5,0
  OK
  ```
- **LED'ler:** Yeşil READY'de sürekli yanar, aksi halde 1 Hz yanıp söner. Sarı homing ve asansör hareketinde yanar. Kırmızı aktif arıza kodu kadar yanıp söner (ör. E03: 3 kez, 1.5 s ara); `X`'te sürekli yanar.
- **Buzzer:** Her yeni arızada 150 ms bip. E04 ve E05'te kırmızı LED ile birlikte öter.
- **Servis butonu (RB1):** Kısa basış = `C`, 3 s basılı tutma = `H`. Terminale `BTN,C` ya da `BTN,H` satırı ve ardından komutun cevabı (`OK`/`ER,n`) yazılır.

## Durum satırı

```
ST,<durum>,<poz_mm>,<hedef_raf>,<vbat_mV>,<ariza>
```

| Alan | Açıklama | Değer |
|---|---|---|
| `durum` | Kullanıcının göreceği durum | `ESTOP` (X), `FAULT` (E01, E02, E05), `HOMING`, `BOOT` (homing yapılmadı), `READY`. Uyarılar (E03, E04) durumu değiştirmez. Sistem durum makinesinin `POST`, `RESUME` ve `SLEEP` durumları tek tur ya da uykuda olduğu için `?` ile görülmez; bunlar kendi satırlarıyla bildirilir (aşağıda). |
| `poz_mm` | Çatal yüksekliği, mm (adım / 50, kesirli kısım atılır) | Gerçek değer; homing sırasında geçici olarak eksi olabilir |
| `hedef_raf` | Son hedef raf, 0 = home | Gerçek değer (EEPROM) |
| `vbat_mV` | Pil gerilimi, mV (8 ölçümün ortalaması) | Gerçek değer; açılışta ilk 0.9 s `0` |
| `ariza` | Aktif arıza kodu, `E00` = arıza yok. Birden fazlaysa en ciddisi: E05, E01/E02, E03, E04 | Gerçek değer |

Örnekler: `ST,BOOT,0,2,7400,E00` (açılış, son hedef raf 2), `ST,READY,10,0,7400,E00` (G10 sonrası), `ST,FAULT,0,0,7400,E02`, `ST,ESTOP,30,1,7400,E00`

## Açılış satırları ve enerji dönüşü

Her açılışta önce `BOOT`, yaklaşık 0.8 s sonra (ilk 8 pil ölçümü dolunca) `POST` satırı gelir:

```
BOOT,FW=<aşama>,RST=<neden>,STA=<hex>,PCON=<hex>,N=<açılış>
POST,EE=<OK|NEW>,VB=<mV>,LIM=<0|1>,<OK|ER>
```

- `RST`: `POR` güç açılışı, `BOR` brown-out, `WDT` watchdog, `MCLR` reset butonu, `MCLRS` uykudayken reset butonu.
- `STA`, `PCON`: reset nedeninin ham bitleri (teşhis için). `STA` = STATUS & 0x18 (TO, PD), `PCON` = PCON & 0x03 (POR, BOR).
- `N`: açılış sayacı (EEPROM'da, her açılışta 1 artar).
- `EE`: `OK` = ayarlar EEPROM'dan okundu; `NEW` = imza, sürüm ya da checksum geçersizdi, fabrika ayarı yüklendi (günlüğe E08).
- `VB`: pil gerilimi, mV. `LIM`: limit switch (1 = basılı ya da kablo kopuk; ayrımı homing yapar).
- Son alan `OK`: test geçti, otomatik homing başlar. `ER`: hareketi durduran bir durum var (pil kritik / ölçüm kablosu kopuk → E05). Otomatik hareket yapılmaz; sorun giderilince `C`, sonra `H`.
- LCD projeden çıkarıldı (bellek), bu yüzden POST satırında LCD alanı yok. LED'ler açılışta 300 ms birlikte yanar (lamba testi).

**Enerji dönüşü (C1):** POST geçerse çatal otomatik olarak homing yapar, ardından son kabul edilen raf hedefi 0 değilse o rafa çıkar. Tekerlekler açılışta asla kendiliğinden hareket etmez. Terminalde görülenler:

```
BOOT,FW=M6,RST=POR,STA=18,PCON=00,N=14
POST,EE=OK,VB=7900,LIM=0,OK
AUTO,H
OK
AUTO,R2          (homing bitince; son hedef 0 ise bu iki satır yok)
OK
```

`AUTO,...` satırlarının ardından, o komut elle verilmiş gibi cevabı (`OK` / `ER,n`) gelir. Otomatik homing sırasında `X` ya da `LX` homing'i iptal eder; o zaman rafa dönüş de yapılmaz.

## Sleep (C5)

- **Uykuya girme:** 30 s boyunca hiç bayt ya da buton gelmezse **ve** çatal homing yapılmış, duruyor ve 0 mm'de ise, sürüş duruyorsa, hiç arıza/uyarı/acil durdurma yoksa, `LOG` dökümü ve EEPROM yazımı bitmişse. Çatal yukarıdayken asla uyunmaz (step sürücü kapanınca çatal kayar).
- Uyumadan önce `SLEEP` satırı gönderilir, 100 ms sonra: sürüş durur (PWM 0), step sürücü kapanır (EN=HIGH), LED'ler ve buzzer söner.
- **Uykudayken Bluetooth komutları kaybolur** (16F877A'da USART uykuda çalışmaz). Watchdog yaklaşık 2.3 s'de bir işlemciyi uyandırır; RB0 butonuna basılmamışsa tekrar uyunur.
- **Uyanma:** yalnız RB0 butonu. Uyanış kısa bir açılış gibi işler:
  1. `WAKE` gönderilir.
  2. Pil ortalaması sıfırlanır ve 8 yeni ölçüm beklenir (~0.8 s). Uykuda ADC çalışmadığı için eski ortalama uyku öncesini gösterir; pil bu arada bitmiş olabilir.
  3. `POST,...` satırı tekrar gönderilir.
  4. POST geçerse sürücü açılır ve homing yapılır (`AUTO,H`, `OK`). Sürücü kapalıyken motor kaymış olabilir, homing konumu yeniden doğrular. Pil kritikse `POST,...,ER` gelir ve hareket olmaz.
  5. Uyanışta rafa dönülmez; çatal zaten home'daydı.
- Proteus notu: Proteus'un USART modeli uykuda da bayt alabiliyor ve bunlar uyanınca işleniyor. Gerçek 16F877A'da uykuda gelen baytlar kaybolur.

## Akış kontrolü ve sınırlar

- Forklift bir satırı ancak cevabına yetecek gönderme tamponu yeri (32 bayt) varsa işler. Yer yoksa gelen karakterler alma tamponunda (32 bayt) bekler.
- Uygulama bir sonraki komutu önceki cevabı aldıktan sonra göndermelidir. Sürüş/jog tekrarları (150 ms'de bir, ~4 bayt) bu sınırın çok altındadır.
- Alma tamponu taşarsa fazla baytlar atılır ve sayılır; bozulan satır `ER,1` ya da `ER,3` ile cevaplanır, sistem çalışmaya devam eder.
