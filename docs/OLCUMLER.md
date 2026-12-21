# Ölçümler: ISR süresi, register erişimi, bellek

Bu sayıların hepsi CCS'nin derleme listesinden (`firmware/main.lst`, M6 derlemesi) ve Proteus ölçümlerinden alındı. 20 MHz kristalde bir komut çevrimi **0.2 µs**'dir (Fosc/4 = 5 MHz).

## 1. Zaman tabanı (yönerge B1)

Timer2 kesmesi her 1 ms'de bir gelir ve `PIN_TICK` (RC5) pinini her kesmede tersler. Sonuç 2 ms periyotlu, **500 Hz** kare dalgadır. Proteus COUNTER TIMER ve logic analyser ile ölçüldü (M0): 500 Hz.

## 2. ISR süresi (yönerge B4)

`timer2_isr()` gövdesinin başında `PIN_ISR_PROBE` (RD7) HIGH, sonunda LOW yapılır. Bu iki satır `#bit` ile yazıldı, her biri tek komuttur (`BSF 08.7` / `BCF 08.7`), dolayısıyla ölçümün kendisi ölçülen süreyi neredeyse hiç uzatmaz.

**Derleme listesinden sayım** (BSF ile BCF arasındaki komutlar):

| Yol | Komut çevrimi | Süre |
|---|---|---|
| Normal kesme (9 kesmeden 9'u) | ~12 | **~2.4 µs** |
| 10. kesme (10 ms bayrağı da kurulur) | ~14 | **~2.8 µs** |

Bu, gövdenin süresidir. CCS ayrıca her kesmede kayıtları (W, STATUS, PCLATH, FSR, geçici değişkenler) saklayıp geri yükler. Giriş yaklaşık 50, çıkış yaklaşık 40 çevrim sürer. Kesmenin **toplam** maliyeti yaklaşık 100 çevrim, yani **~20 µs**. 1 ms'de bir geldiği için işlemci zamanının ~%2'si eder.

**Proteus'ta ölçüm (2026-12-22):** RD7 osiloskobun A kanalına bağlandı (1 µs/div, 1 V/div, yükselen kenar tetik). Darbe ~2.35 kare, yani **~2.4 µs** genişliğinde ve 5 V yüksekliğinde ölçüldü. Normal kesme için listeden sayılan ~12 çevrimle uyumlu. Ekran görüntüsünden okunduğu için hassasiyet yaklaşık ±0.1 µs'dir.

**Diğer kesmeler** (derleme listesindeki kelime sayısı; hiçbirinde döngü yok, çevrim sayısı yaklaşık bu kadardır):

| Kesme | Kelime | Ne yapar |
|---|---|---|
| Timer2 (zaman tabanı) | 19 | sayaç, RC5, 10 ms bayrağı |
| Timer1 (step) | 46 | STEP LOW, adım say, sonraki periyodu yükle, STEP HIGH |
| RB değişimi (limit) | 23 | limit HIGH ise kalan adımı sıfırla |
| RDA (USART alma) | 69 | FERR/OERR kontrolü, baytı halka tampona yaz |
| TBE (USART gönderme) | 51 | tampondan bir bayt gönder, tampon boşsa kesmeyi kapat |
| INT/RB0 (uyandırma) | 8 | uyanış bayrağı |

Hiçbir ISR'de `printf`, gecikme, bölme ya da bekleme döngüsü yok. Uzun işlerin hepsi (rampa için 32 bit bölme, komut ayrıştırma, EEPROM) ana döngüde yapılır.

## 3. `#byte` / `#bit` ile register erişimi (ek puan)

| İş | CCS fonksiyonuyla | Bu projede register ile | Sonuç |
|---|---|---|---|
| EEPROM'a bayt yazma | `write_eeprom()` yazmanın bitmesini **bekler**: bayt başına ~4 ms, yani ~20 000 çevrim boyunca işlemci kilitlenir. 13 baytlık ayar bloğu ~52 ms sürer; bu, watchdog'un en kötü durumdaki süresine (~56 ms) çok yakındır. | `ee_write_start()`: EEADR, EEDATA, EECON1 ve EECON2 (0x55/0xAA) doğrudan yazılır, **beklenmez**: 31 kelime, ~6 µs. Bitişi bir sonraki turda `EECON1_WR` bitinden okunur. | Ana döngü hiç bloklanmaz (B3), watchdog riski yok. |
| STEP darbesi (Timer1 ISR) | `output_high(PIN_STEP)`. CCS'nin varsayılan `standard_io` kipinde her çağrıda TRIS'i de yazar (birkaç ek komut). | `STEP_BIT = 1` → tek `BSF 08.4`. | `fast_io` kullandığımız için `output_high` da tek komuta iniyor; listede `output_high(PIN_STEP_EN)` = `BSF 08.6`. `#bit` ise kipten bağımsız olarak tek komutu garanti eder. ISR'de önemli. |
| ISR süresi ölçümü | `output_high(PIN_ISR_PROBE)` | `ISR_PROBE_BIT = 1` → tek `BSF 08.7` | Ölçüm aracı ölçülen süreyi uzatmaz. |
| USART alma (RDA ISR) | `getc()`: RCIF bayrağını bekleyen bir döngü içerir; hata bitlerini kullanıcıya göstermez. | `RCSTA_FERR` RCREG'den **önce**, `RCSTA_OERR` sonra okunur; OERR'de alıcı kapatılıp açılır. | ISR'de bekleme döngüsü olmaz; taşma (OERR) haberleşmeyi kilitlemez (C6). |
| Reset nedeni | `restart_cause()` | STATUS (TO, PD) ve PCON (POR, BOR) doğrudan okunur, POR/BOR yazılımla 1'e kurulur. | Sonraki reset doğru ayırt edilir; ham bitler BOOT satırında görünür. |

Bu karşılaştırma bir tuzağı da ortaya çıkardı (M6): CCS, `printf` içindeki uzun sabit metinleri program flash'ından **aynı EEADR/EECON1 register'larıyla** okuyor. EEPROM yazılırken yapılan bir `printf` bozuk karakter (`$$$$`) basıyordu. Çözüm: yazma sürerken (`EECON1_WR = 1`) printf yapan görevler o turu atlar. Ayrıntı: [EEPROM.md](EEPROM.md).

## 4. Bellek kullanımı (aşama aşama)

| Aşama | ROM | RAM (en kötü) | Not |
|---|---|---|---|
| M1 | %19 | %44 | halka tamponlar, ayrıştırıcı |
| M2 | %23 | %46 | sürüş |
| M3 | %44 | %60 | asansör, 32 bit rampa hesabı |
| M4 | %54 | %66 | EEPROM |
| M5 | %82 | %84 | arıza, günlük, pil, LED/buzzer |
| M6 | %91 | %85 | sistem durum makinesi, POST, Sleep |

PIC16F877A: 8192 kelime ROM, 368 bayt RAM. Bellek nedeniyle LCD sürücüsü ve CSV hız profili projeden çıkarıldı. En kötü durumda yığın 8 seviyenin 6'sını kullanıyor (5 ana döngü + 1 kesme).
