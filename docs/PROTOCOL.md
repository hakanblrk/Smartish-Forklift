# Bluetooth Komut Protokolü

Forklift ile telefon uygulaması arasındaki metin protokolü. Kod ile birebir tutarlıdır: [`firmware/comm.c`](../firmware/comm.c), sabitler [`firmware/config.h`](../firmware/config.h).

Sürüm: M2 (2026-12-18). Henüz yazılmamış komutların hangi aşamada geleceği tabloda belirtilmiştir.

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
| `?` | Durum sorgusu | `ST,...` satırı (aşağıda) | M1 ✔ (alanlar sabit) |
| `V<0-100>` | Sürüş hızı % (ileri/geri doluluk = V × 10, yerinde dönüş = V × 7) | `OK` / `ER,2` | M2 ✔ (RAM'de; EEPROM M4) |
| `DF` `DB` `DL` `DR` | İleri / geri / yerinde sola / sağa (150 ms'de bir tekrarlanır) | `OK` | M2 ✔ |
| `DS` | Sürüşü hemen durdur | `OK` | M2 ✔ |
| `LU` `LD` | Asansör jog yukarı / aşağı (tekrarlanır) | `OK` | M3 (şimdilik `ER,4`) |
| `LX` | Asansörü durdur | `OK` | M3 (şimdilik `ER,4`) |
| `H` | Homing | `OK` | M3 (şimdilik `ER,4`) |
| `R1` `R2` `R3` | Kayıtlı rafa git | `OK` | M4 (şimdilik `ER,4`) |
| `S1` `S2` `S3` | Şu anki yüksekliği rafa kaydet | `OK` | M4 (şimdilik `ER,4`) |
| `FR` | Fabrika ayarı (demo) | `OK` | M4 (şimdilik `ER,4`) |
| `X` | Acil durdurma, `C` gelene kadar kilit | `OK` | M5 (şimdilik `ER,4`) |
| `C` | Arızayı / acil durdurmayı temizle | `OK` | M5 (şimdilik `ER,4`) |
| `LOG` | Arıza günlüğünü dök | kayıt satırları | M5 (şimdilik `ER,4`) |
| `LOGC` | Günlüğü sil | `OK` | M5 (şimdilik `ER,4`) |

### Değer kuralları

- `V`: `V` harfinden sonra 1-3 rakam, değer 0-100.
  - Geçerli: `V50`, `V0`, `V100`, `V05`, `V007` → `OK`
  - `V` (değer yok), `V101`, `V1000`, `V0007` (4 rakam), `V5X` → `ER,2`
  - `VX` (V'den sonra rakam yok) → `ER,1`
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

## Durum satırı

```
ST,<durum>,<poz_mm>,<hedef_raf>,<vbat_mV>,<ariza>
```

| Alan | Açıklama | M1'deki değer |
|---|---|---|
| `durum` | Sistem durumu: `BOOT` `POST` `HOMING` `RESUME` `READY` `SLEEP` `FAULT` | `READY` (sabit; durum makinesi M6) |
| `poz_mm` | Çatal yüksekliği, mm | `0` (M3) |
| `hedef_raf` | Son hedef raf, 0 = home | `0` (M4) |
| `vbat_mV` | Pil gerilimi, mV | `0` (M5) |
| `ariza` | Aktif arıza kodu, `E00` = arıza yok | `E00` (M5) |

M1 örneği: `ST,READY,0,0,0,E00`

## Açılış satırı

Her açılışta bir kez gönderilir:

```
BOOT,FW=<aşama>,RST=<neden>,STA=<hex>,PCON=<hex>
```

- `RST`: `POR` güç açılışı, `BOR` brown-out, `WDT` watchdog, `MCLR` reset butonu, `MCLRS` uykudayken reset butonu.
- `STA`, `PCON`: reset nedeninin ham bitleri (teşhis için). `STA` = STATUS & 0x18 (TO, PD), `PCON` = PCON & 0x03 (POR, BOR).

M6'da bunun yerine/yanına POST raporu gelecek (ör. `POST,EE=OK,LCD=NO,VB=7900`).

## Akış kontrolü ve sınırlar

- Forklift bir satırı ancak cevabına yetecek gönderme tamponu yeri (32 bayt) varsa işler. Yer yoksa gelen karakterler alma tamponunda (32 bayt) bekler.
- Uygulama bir sonraki komutu önceki cevabı aldıktan sonra göndermelidir. Sürüş/jog tekrarları (150 ms'de bir, ~4 bayt) bu sınırın çok altındadır.
- Alma tamponu taşarsa fazla baytlar atılır ve sayılır; bozulan satır `ER,1` ya da `ER,3` ile cevaplanır, sistem çalışmaya devam eder.
