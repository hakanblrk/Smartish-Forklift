# EEPROM düzeni

Sürüm 1 (M4, 2026-12-19). Kod: `firmware/storage.c`, adresler `firmware/config.h`.

PIC16F877A'nın 256 baytlık veri EEPROM'u. 16 bitlik değerler önce düşük bayt.

## Ayar bloğu (0x00-0x0C)

| Adres | Boyut | İçerik | Fabrika değeri |
|---|---|---|---|
| `0x00` | 1 | İmza | `0xA5` |
| `0x01` | 1 | Düzen sürümü | `1` |
| `0x02` | 2 | Raf 1 yüksekliği, adım | `0xFFFF` (kaydedilmemiş) |
| `0x04` | 2 | Raf 2 yüksekliği, adım | `0xFFFF` |
| `0x06` | 2 | Raf 3 yüksekliği, adım | `0xFFFF` |
| `0x08` | 1 | Sürüş hızı % | `60` |
| `0x09` | 1 | Son hedef raf (0 = home) | `0` |
| `0x0A` | 2 | Açılış sayacı | `0` (açılışta 1 olur) |
| `0x0C` | 1 | Checksum: `0x00`-`0x0B` baytlarının 8 bitlik toplamı | hesaplanır |

## Arıza günlüğü

| Adres | Boyut | İçerik |
|---|---|---|
| `0x10` | 1 | Sıradaki yazma yeri (0-9) |
| `0x11` | 50 | 10 kayıt × 5 bayt: kod (1), açılış sayacı (2), açılıştan beri saniye (2) |

## Açılışta doğrulama

İmza `0xA5` değilse, sürüm `1` değilse ya da checksum tutmazsa fabrika ayarları yüklenir, açılış satırında `EE=NEW` görünür (günlüğe E08). Checksum doğru olsa bile sürüş hızı 100'den büyükse ya da son hedef raf 3'ten büyükse o değer varsayılana döner. 150 mm'den büyük raf kaydı "kaydedilmemiş" sayılır.

## Yazma olayları (yönerge C3)

EEPROM'a yalnız aşağıdaki anlarda ve yalnız değer **değiştiyse** yazılır. Çatalın konumu hiçbir zaman yazılmaz.

| Olay | Yazılan baytlar |
|---|---|
| Her açılış | Açılış sayacı (2) + checksum |
| Fabrika ayarı yüklendiğinde (açılışta) | Ayar bloğunun değişen baytları |
| `S1`-`S3` (yeni yükseklik) | Raf (2) + checksum |
| `V<n>` (yeni hız) | Hız (1) + checksum |
| `R<n>` kabul edildiğinde (yeni hedef) | Son hedef raf (1) + checksum |
| `G<mm>` kabul edildiğinde (son hedef 0 değilse) | Son hedef raf (1) + checksum |
| `FR` | İmza (1) + checksum |
| Arıza günlüğe eklendiğinde | Kayıt (5) + sıra (1) |
| `LOGC` | 10 kaydın kod baytı (`0xFF`) + sıra |

## Yazma yöntemi

Ayar bloğunun RAM'de bir kopyası tutulur. Bir ayar değişince kopya ve checksum güncellenir. `storage_task()` ana döngünün her turunda, önceki yazma bitmişse, kopyayla EEPROM'un farklı olduğu ilk baytı yazmaya başlar ve beklemez (bir bayt ~4 ms). Checksum bloğun son baytı olduğu için en son yazılır: yazma yarıda kalırsa açılışta toplam tutmaz ve bozuk değer kullanılmaz.

Ömür: her bayt en az 100.000 yazma. En sık yazılan bayt açılış sayacıdır (her açılışta bir kez).

## Yazma sırasında printf yasağı (M6'da bulundu)

CCS, `printf` içindeki uzun sabit metinleri program flash'ından okur ve bunun için veri EEPROM'unun register'larını (EEADR, EECON1) kullanır. Bir EEPROM baytı yazılırken (`EECON1.WR = 1`, ~4 ms) bu okuma yanlış veri döndürür. Terminalde `$$$$` görünür; EEPGD biti değiştiği için yazma da bozulabilir. Örnek: pil kritikken açılışta E05 günlüğe yazılırken POST satırı bozuk çıktı.

Çözüm: `printf` yapan görevler (`comm_task`, `comm_button`, `system_task_10ms`) `EECON1.WR = 1` iken o turu atlar. Gelen baytlar RX tamponunda bekler (4 ms'de en fazla 4 karakter gelir). `LOG` dökümü zaten `storage_busy()` bekliyordu.
