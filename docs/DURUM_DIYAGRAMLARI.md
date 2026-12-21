# Durum Diyagramları

Firmware'deki üç durum makinesi. Her biri koddaki bir `switch` bloğudur; diyagramdaki her ok koddaki bir geçiş satırına karşılık gelir. Diyagramlar Mermaid ile yazıldı: GitHub'da çizim olarak görünür, VS Code'da "Markdown Preview Mermaid Support" eklentisiyle açılır.

Ortak kural: ana döngü her 10 ms'de bir her makinenin `..._task_10ms()` fonksiyonunu bir kez çağırır. Fonksiyon durumuna bakar, gerekiyorsa geçiş yapar ve hemen döner. Hiçbiri beklemez (B3).

## 1. Sistem durum makinesi (`system.c`)

```mermaid
stateDiagram-v2
    [*] --> BOOT : reset / güç verildi (BOOT satırı)
    BOOT --> POST : 8 pil ölçümü hazır (~0.8 s)
    POST --> HOMING : test geçti (POST,...,OK) AUTO,H
    POST --> READY : test kaldı (POST,...,ER) otomatik hareket yok
    HOMING --> RESUME : homing bitti, açılıştan geliyor
    HOMING --> READY : homing bitti (uyanış) ya da LX/X ile iptal
    RESUME --> READY : son raf 0 değilse AUTO,Rn
    READY --> SLEEP : 30 s boşta, çatal 0 mm'de, arıza yok (SLEEP satırı)
    SLEEP --> READY : 100 ms içinde komut geldi
    SLEEP --> BOOT : uyku, RB0 ile uyanış (WAKE) pil ortalaması sıfırlanır
    HOMING --> FAULT : X / E05 / E01 / E02
    RESUME --> FAULT : X / E05 / E01 / E02
    READY --> FAULT : X / E05 / E01 / E02
    SLEEP --> FAULT : X / E05 / E01 / E02
    FAULT --> READY : C ile temizlendi
```

| Durum | Ne yapar | Kod |
|---|---|---|
| BOOT | İlk 8 pil ölçümünü bekler. Açılışta ve uyanışta buradan başlanır | `case SYS_BOOT` |
| POST | `POST` satırını yazar; hareketi durduran bir durum yoksa homing başlatır | `sys_run_post()` |
| HOMING | Asansör homing'i bitirene ya da iptal edene kadar bekler | `case SYS_HOMING` |
| RESUME | Enerji dönüşü (C1): EEPROM'daki son hedef rafa çıkar | `case SYS_RESUME` |
| READY | Normal çalışma. Uyku koşulları sağlanırsa 30 s sayar | `case SYS_READY`, `sys_can_sleep()` |
| SLEEP | `SLEEP` satırı gitsin diye 100 ms bekler, sonra uyur | `sys_do_sleep()` |
| FAULT | Hareketi durduran arıza; `C` ile temizlenince READY | `case SYS_FAULT` |

Tekerlekler hiçbir durumda kendiliğinden hareket etmez. Otomatik hareketlerin hepsi asansöre aittir: homing ve son rafa dönüş.

## 2. Asansör durum makinesi (`lift.c`)

```mermaid
stateDiagram-v2
    [*] --> IDLE : açılış (konum geçersiz)
    IDLE --> HOMING_RAISE : H, limit zaten basılı
    IDLE --> HOMING_FAST_DOWN : H, limit basılı değil
    HOMING_RAISE --> HOMING_FAST_DOWN : 5 mm çıktı, limit bırakıldı
    HOMING_RAISE --> FAULT : limit bırakılmadı (E01)
    HOMING_FAST_DOWN --> HOMING_BACKOFF : limit bulundu (RB kesmesi)
    HOMING_FAST_DOWN --> FAULT : yol bitti, limit yok (E02)
    HOMING_BACKOFF --> HOMING_SLOW_DOWN : 2 mm çıktı, limit bırakıldı
    HOMING_BACKOFF --> FAULT : limit bırakılmadı (E01)
    HOMING_SLOW_DOWN --> HOLD : limit bulundu, konum = 0
    HOMING_SLOW_DOWN --> FAULT : limit yok (E02)
    HOLD --> MOVING : G / R
    HOLD --> JOG : LU / LD
    MOVING --> HOLD : hedefe varıldı / LX
    JOG --> HOLD : LX / deadman doldu (E03)
    MOVING --> FAULT : 5 mm üstünde limit HIGH (E01)
    JOG --> FAULT : 5 mm üstünde limit HIGH (E01)
    HOLD --> FAULT : 5 mm üstünde limit HIGH (E01)
    FAULT --> IDLE : C
    HOLD --> IDLE : uyku öncesi (sürücü kapanır)
```

Notlar:
- Homing durumlarından herhangi birinde `LX`, `X` ya da E05 gelirse homing iptal edilir ve asansör IDLE'a döner (konum geçersiz). MOVING ya da JOG sırasında `X` veya E05 gelirse hareket anında kesilir ve asansör HOLD'a geçer (konum geçerli kalır). Kod: `lift_halt()`.
- FAULT durumunda step sürücü **açık** kalır, böylece çatal kendi ağırlığıyla kaymaz. Konum geçersiz sayılır; `C`'den sonra yeniden `H` gerekir.
- Adım darbelerini Timer1 kesmesi üretir. Durum makinesi yalnız hedefi ve hızı belirler; rampa hesabı ana döngüde yapılır.

## 3. Sürüş durum makinesi (`drive.c`)

```mermaid
stateDiagram-v2
    [*] --> STOP
    STOP --> FWD : DF (50 ms bekleme bittiyse)
    STOP --> BACK : DB
    STOP --> LEFT : DL
    STOP --> RIGHT : DR
    FWD --> STOP : DS / X / E05 / deadman 500 ms (E03) ya da başka yön istendi
    BACK --> STOP : aynı koşullar
    LEFT --> STOP : aynı koşullar
    RIGHT --> STOP : aynı koşullar
```

- Yön değişimi her zaman STOP üzerinden olur. Motorlar 50 ms serbest bırakılır, sonra yeni yöne sıfırdan rampa ile kalkılır. Böylece motora hiçbir an ters yönde güç gitmez.
- Hareket durumlarında PWM doluluğu her 10 ms'de bir adım artar (yumuşak kalkış). Durma ise anında olur.
- Deadman: uygulama, buton basılıyken komutu 150 ms'de bir tekrarlar. 500 ms komut gelmezse bağlantı kopmuş sayılır ve araç durur.
