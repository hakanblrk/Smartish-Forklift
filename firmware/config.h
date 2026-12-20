// =====================================================================
// config.h : Fuse'lar, saat, seri port, pin tablosu, register tanimlari
//            ve sabitler. Tum moduller bu dosyayi ilk sirada gorur.
// Proje    : Raf Hafizali ve Ariza Korumali Kablosuz Akilli Forklift
// MCU      : PIC16F877A, 20 MHz kristal (HS)    Derleyici: CCS C (PCM)
// =====================================================================
#ifndef CONFIG_H
#define CONFIG_H

#include <16F877A.h>
#device ADC=10            // ADC sonucu 10 bit gelsin (pil olcumu, power.c)

// ---------------------------------------------------------------------
// Fuse'lar
//  HS        : 4 MHz ustu kristal icin yuksek hizli osilator surucusu
//  WDT       : Watchdog donanimda acik; yazilim kapatamaz (yonerge C4)
//  PUT       : Acilista ~72 ms bekler; besleme oturmadan kod baslamaz
//  BROWNOUT  : VDD ~4 V altina inerse reset; yarim gerilimde sacma
//              calismak yerine temiz baslangic (C1, ariza E07)
//  NOLVP     : Dusuk gerilim programlama kapali -> RB3 siradan pin olur
//  NOPROTECT, NOCPD, NOWRT : Kod/EEPROM korumasi yok (gelistirme)
//  NODEBUG   : ICD kapali -> RB6/RB7 programlayiciya bos kalir
// ---------------------------------------------------------------------
#fuses HS, WDT, PUT, BROWNOUT, NOLVP, NOPROTECT, NOCPD, NOWRT, NODEBUG

// delay_ms'nin dogru saymasi icin CPU frekansi. delay_ms yalniz kurulumda
// kullanilir (B3). restart_wdt secenegi bilerek YOK: watchdog sadece ana
// dongude beslensin (C4).
#use delay(clock=20000000)

// USART: 9600 8N1. 20 MHz'de BRGH=1, SPBRG=129 -> 9615 bps (%0.16 hata).
// ERRORS secenegi yok: getc() kullanilmiyor; alma hatalari (OERR, FERR)
// comm.c'deki RDA kesmesinde register uzerinden elle yonetiliyor.
#use rs232(baud=9600, xmit=PIN_C6, rcv=PIN_C7, bits=8, parity=N, stop=1)

// Kesme onceligi: ayni anda birden fazla bayrak kuruluysa CCS'nin kesme
// dagiticisi onlara bu sirayla bakar.
//  TIMER2 : zaman tabani; olculen 2 ms periyot kaymasin
//  TIMER1 : step darbeleri; gecikirse motor sarsilir
//  RB     : limit switch; hareketi durdurur
//  RDA    : alma; donanimda 2 baytlik yer var, bir sure bekleyebilir
//  TBE    : gonderme; beklemesinin tek zarari cevabin biraz gec gitmesi
#priority TIMER2, TIMER1, RB, RDA, TBE

// fast_io: output_x() her cagrida TRIS yazmasin. Pin yonleri io_init()'te
// bir kez, asagidaki TRIS_x_INIT degerleriyle kurulur. Boylece ISR icindeki
// pin islemleri tek komut olur ve yonler tek yerden okunur.
#use fast_io(A)
#use fast_io(B)
#use fast_io(C)
#use fast_io(D)
#use fast_io(E)

// ---------------------------------------------------------------------
// Pin tablosu (CLAUDE.md Bolum 1; degisiklik once sorulur)
// ---------------------------------------------------------------------
// Surus (L298N)
#define PIN_L_PWM     PIN_C2   // CCP1 -> ENA (sol)
#define PIN_R_PWM     PIN_C1   // CCP2 -> ENB (sag)
#define PIN_IN1       PIN_D0
#define PIN_IN2       PIN_D1
#define PIN_IN3       PIN_D2
#define PIN_IN4       PIN_D3
// Asansor (TMC2208)
#define PIN_STEP      PIN_D4
#define PIN_DIR       PIN_D5
#define PIN_STEP_EN   PIN_D6   // LOW = surucu aktif
#define PIN_LIMIT     PIN_B4   // NC: basili/kopuk = HIGH
// Arayuz
#define PIN_BTN_WAKE  PIN_B0   // INT, Sleep'ten uyandirma
#define PIN_BTN_SRV   PIN_B1   // servis butonu
#define PIN_LED_R     PIN_E0   // ariza
#define PIN_LED_Y     PIN_E1   // homing / asansor hareketi
#define PIN_LED_G     PIN_E2   // calisma
#define PIN_BUZZER    PIN_C0
// Haberlesme: RC6 = TX, RC7 = RX (USART) ; RC3 = SCL, RC4 = SDA (I2C)
// Analog    : RA0/AN0 = pil gerilimi
// Olcum (yonerge B1 ve B4 icin osiloskop pinleri)
#define PIN_TICK      PIN_C5   // her 1 ms toggle -> 500 Hz kare dalga
#define PIN_ISR_PROBE PIN_D7   // Timer2 ISR govdesi boyunca HIGH

// ---------------------------------------------------------------------
// Acilis pin yonleri (1 = giris, 0 = cikis) ve guvenli cikis seviyeleri
// ---------------------------------------------------------------------
// PORTA: RA0 giris (pil bolucu). RA1-RA5 bos: bosta salinip akim
// cekmesinler diye cikis LOW yapilir (Sleep akimi icin de onemli).
#define TRIS_A_INIT   0x01
// PORTB: hepsi giris. RB0/RB1 buton, RB4 limit; RB2, RB3, RB5 bos,
// RB6/RB7 ICSP. Hepsi port_b_pullups() ile yukari cekilir, salinmaz.
#define TRIS_B_INIT   0xFF
// PORTC: bit7..0 = RX TX TICK SDA SCL PWM_L PWM_R BUZZER
//                   1  1   0    1   1    0     0      0   -> 0xD8
// 16F877A'da USART icin RC6 ve RC7'nin TRIS'i 1 olmali (datasheet, USART bolumu girisi);
// I2C icin RC3/RC4 de 1 olmali (modul pinleri kendisi surer).
#define TRIS_C_INIT   0xD8
// PORTD: hepsi cikis (L298N yon, STEP/DIR/EN, ISR probu)
#define TRIS_D_INIT   0x00
// PORTE: RE0-RE2 LED cikisi. Bit4 (PSPMODE) = 0 -> paralel port kapali.
#define TRIS_E_INIT   0x00

// PORTD acilis degeri: yalniz RD6 (STEP_EN) HIGH -> TMC2208 kapali kalir.
// Once bu deger latch'e yazilir, SONRA pin cikis yapilir; boylece pin
// giristen cikisa gecerken EN bir an bile LOW olmaz (donanimdaki 10k
// pull-up o ana kadar zaten HIGH tutuyor). IN1-IN4 LOW -> motorlar bosta.
#define PORTD_SAFE    0x40

// ---------------------------------------------------------------------
// Dogrudan register erisimi (#byte / #bit). Adresler: PIC16F877A
// datasheet, Tablo 2-1 (Special Function Register Summary).
// ---------------------------------------------------------------------
#byte REG_STATUS  = 0x03
#bit  STATUS_TO   = REG_STATUS.4   // 0 = watchdog tasmasi oldu
#bit  STATUS_PD   = REG_STATUS.3   // 0 = SLEEP komutu calisti
#byte REG_PCON    = 0x8E
#bit  PCON_POR    = REG_PCON.1     // 0 = guc acilis reseti (yazilim 1 yapar)
#bit  PCON_BOR    = REG_PCON.0     // 0 = brown-out reseti (yazilim 1 yapar)
#byte REG_PORTD   = 0x08
#bit  ISR_PROBE_BIT = REG_PORTD.7  // PIN_ISR_PROBE; tek komutla (BSF/BCF)
// USART (comm.c kesmeleri kullanir)
#byte REG_RCSTA   = 0x18
#bit  RCSTA_CREN  = REG_RCSTA.4    // 1 = alici acik
#bit  RCSTA_FERR  = REG_RCSTA.2    // 1 = cerceve hatasi (stop biti yok)
#bit  RCSTA_OERR  = REG_RCSTA.1    // 1 = tasma, alici durdu
#byte REG_TXREG   = 0x19           // gonderilecek bayt buraya yazilir
// Step darbesi (lift.c Timer1 kesmesi): tek komutla BSF/BCF
#bit  STEP_BIT    = REG_PORTD.4    // PIN_STEP
#byte REG_RCREG   = 0x1A           // alinan bayt buradan okunur
// EEPROM (storage.c). EECON2 fiziksel bir register degil: yalniz yazma
// kilidini acan 0x55/0xAA dizisi icin kullanilir.
#byte REG_EEDATA  = 0x10C          // yazilacak bayt
#byte REG_EEADR   = 0x10D          // EEPROM adresi (0-255)
#byte REG_EECON1  = 0x18C
#bit  EECON1_EEPGD = REG_EECON1.7  // 0 = veri EEPROM'u, 1 = program flash
#bit  EECON1_WREN  = REG_EECON1.2  // 1 = yazmaya izin
#bit  EECON1_WR    = REG_EECON1.1  // 1 = yazma suruyor (donanim sifirlar)
#byte REG_EECON2  = 0x18D
// DIKKAT (M6'da bulundu): CCS uzun sabit metinleri ("OK\r\n", "POST,EE="
// gibi) printf sirasinda PROGRAM FLASH'tan okur ve bunun icin AYNI
// register'lari kullanir: EEADR, EECON1 (EEPGD=1, RD=1). Veri EEPROM'una
// yazma surerken (EECON1_WR = 1, ~4 ms) bu okuma yanlis veri getirir
// (terminalde "$$$$" gorulur) ve EEPGD'yi degistirip yazmayi da bozabilir.
// Kural: printf yapan her gorev (comm_task, comm_button, system_task)
// EECON1_WR = 1 iken o turu atlar. LOG dokumu zaten storage_busy() bekler.

// ---------------------------------------------------------------------
// Sabitler
// ---------------------------------------------------------------------
#define TICKS_PER_10MS      10     // 10 x 1 ms = 10 ms gorev dilimi
#define HEARTBEAT_HALF_10MS 50     // 50 x 10 ms = 500 ms -> yesil LED 1 Hz
#define LAMP_TEST_MS        300    // acilis LED testi suresi

// Sleep (system.c): 30 s komut yoksa ve catal home'da bos duruyorsa uyu.
// "SLEEP" satiri gonderilsin diye uyumadan once 100 ms beklenir
// (7 karakter x ~1 ms).
#define SLEEP_IDLE_10MS     3000   // 3000 x 10 ms = 30 s
#define SLEEP_TX_WAIT_10MS  10     // 10 x 10 ms = 100 ms

// Reset nedeni kodlari (power.c doldurur). Ariza kodlariyla eslesmesi:
// RST_WDT -> E06, RST_BOR -> E07 (gunluge yazma M5/M6'da).
#define RST_POR         0   // guc ilk verildi
#define RST_BOR         1   // brown-out (besleme dustu)
#define RST_WDT         2   // watchdog tasmasi (ana dongu takildi)
#define RST_MCLR        3   // reset butonu (calisirken)
#define RST_MCLR_SLEEP  4   // reset butonu (uykudayken)

// Haberlesme tamponlari. Boyutlar 2'nin kuvveti: basa donme "& (N-1)".
// RX 32: 9600 bps'de 32 bayt ~33 ms eder; ana dongu bundan cok sik doner.
// TX 64: en uzun cevap (~26 bayt) iki kez sigar.
#define RX_BUF_SIZE     32
#define TX_BUF_SIZE     64
#define TX_RESERVE      32  // yeni satir islemek icin gereken bos TX yeri
#define LINE_MAX        16  // bir komut satirinin en fazla karakteri

// Cevap kodlari (docs/PROTOCOL.md ile birebir ayni)
#define ER_NONE         0   // "OK"
#define ER_UNKNOWN      1   // tanimsiz komut
#define ER_RANGE        2   // aralik disi / eksik deger
#define ER_TOOLONG      3   // satir 16 karakterden uzun
#define ER_DENIED       4   // su an izin yok (henuz yok, homing yok, kilit)
#define ER_FAULT        5   // aktif ariza var
#define ER_SILENT       0xFF // cevap komutun kendisi tarafindan yazildi

// Surus (drive.c)
#define DRIVE_SPEED_DEFAULT 60  // surus hizi % (fabrika degeri; calisan deger EEPROM'dan)
#define DRIVE_DEADMAN_10MS  50  // 50 x 10 ms = 500 ms komut gelmezse dur
#define DRIVE_PAUSE_10MS    5   // yon degisiminde 5 x 10 ms = 50 ms bekle
#define DRIVE_RAMP_STEP     40  // her 10 ms'de en fazla +40 doluluk:
                                // 0 -> 1000 yaklasik 250 ms'de

// ---------------------------------------------------------------------
// Asansor (lift.c). Mekanik: T8 vidali mil 8 mm/tur, NEMA 17 200 adim/tur,
// yarim adim -> 400 adim/tur -> 400 / 8 = 50 adim/mm.
// Hizlar adim/s cinsinden: mm/s x 50.
// ---------------------------------------------------------------------
#define LIFT_STEPS_PER_MM     50
#define LIFT_MAX_MM           150
#define LIFT_MAX_STEPS        7500  // 150 mm: hicbir komut bunu gecemez
#define LIFT_SEARCH_STEPS     9000  // homing hizli inis: 7500 + %20, yoksa E02
#define LIFT_SLOW_SEARCH_STEPS 500  // yavas yaklasma en fazla 10 mm, yoksa E02
#define LIFT_BACKOFF_STEPS    100   // limit bulununca 2 mm yukari
#define LIFT_RAISE_STEPS      250   // basta limit basiliysa once 5 mm yukari
#define LIFT_E01_MIN_STEPS    250   // 5 mm ustunde limit HIGH -> E01

#define LIFT_V_NORMAL         750   // 15 mm/s (G ve raf hareketi)
#define LIFT_V_JOG            250   //  5 mm/s (LU/LD)
#define LIFT_V_HOME_FAST      400   //  8 mm/s
#define LIFT_V_HOME_SLOW      100   //  2 mm/s
#define LIFT_V_MIN            100   // rampanin taban hizi: buradan kalkar,
                                    // buraya inince durur (step motor bu
                                    // hizda rampasiz kalkabilir)
#define LIFT_ACCEL            2000  // adim/s^2 = 40 mm/s^2
#define LIFT_ACCEL_10MS       20    // her 10 ms'de hiz degisimi: 2000 x 0.01

#define LIFT_JOG_DEADMAN_10MS 50    // 500 ms LU/LD gelmezse yavaslayip dur
#define LIFT_RELEASE_WAIT_10MS 500  // yukari cikinca limitin birakilmasini
                                    // 5 s bekle, birakilmazsa E01. (Gercek
                                    // devrede aninda birakilir; Proteus'ta
                                    // switch'i elle kapatmak icin zaman.)

// Timer1 saati: 20 MHz / 4 / 8 (on bolucu) = 625 kHz -> 1.6 us/sayim.
// Periyot (sayim) = 625000 / hiz. 16 bit sayacla en yavas ~9.5 adim/s,
// 750 adim/s'de 833 sayim (%0.1 cozunurluk). On bolucu 1 olsaydi en yavas
// hiz 76 adim/s olurdu ve 2 mm/s (100 adim/s) sinira cok yakin kalirdi.
#define T1_TICKS_PER_S        625000

// ---------------------------------------------------------------------
// Ariza kodlari (fault.c). Kod numarasi LED'de o kadar yanip sonme olur.
//  Asansor arizasi (E01, E02) : asansor durur; C, sonra H gerekir
//  Uyari (E03, E04)           : kosul bitince kendiliginden kalkar
//  Durdurucu (E05)            : tum hareket durur; pil duzelince C ile kalkar
//  Acilis olayi (E06-E08)     : yalniz gunluge yazilir, aktif ariza olmaz
// ---------------------------------------------------------------------
#define FAULT_NONE            0
#define FAULT_E01             1     // limit switch kopuk / tutarsiz
#define FAULT_E02             2     // homing zaman asimi
#define FAULT_E03             3     // hareket sirasinda deadman doldu (baglanti)
#define FAULT_E04             4     // pil dusuk (< 6.4 V)
#define FAULT_E05             5     // pil kritik (< 6.0 V)
#define FAULT_E06             6     // watchdog ile yeniden baslama
#define FAULT_E07             7     // brown-out ile yeniden baslama
#define FAULT_E08             8     // EEPROM gecersiz, fabrika ayari yuklendi

#define E03_SHOW_10MS         300   // E03 uyarisi 3 s gorunur, sonra kalkar

// Pil (power.c). Olcum RA0, 10k/10k bolucu: Vbat = ADC x 5000/1023 x 2.
// Esiklerde 200 mV histerezis: gerilim esik civarinda dalgalaninca ariza
// surekli acilip kapanmasin (her acilis gunluge yazilir).
#define VBAT_E04_MV           6400  // altinda E04 (uyari)
#define VBAT_E04_CLEAR_MV     6600  // ustune cikinca E04 kalkar
#define VBAT_E05_MV           6000  // altinda E05 (hareket durur)
#define VBAT_E05_CLEAR_MV     6200  // C ile E05 ancak bunun ustunde kalkar
#define VBAT_SAMPLES          8     // hareketli ortalama (2'nin kuvveti)
#define VBAT_PERIOD_10MS      10    // 100 ms'de bir olcum

// Ariza gunlugu (storage.c): EEPROM'da 10 kayit, halka yapisi.
#define LOG_SIZE              10
#define LOG_REC_SIZE          5     // kod, acilis sayaci (2), saniye (2)
#define LOGQ_SIZE             4     // EEPROM'a yazilmayi bekleyen kayit

// Arayuz (ui.c)
#define BTN_STABLE_10MS       3     // 3 ayni ornek (20 ms+) -> kararli
#define BTN_LONG_10MS         300   // 3 s basili tutma -> homing
#define BLINK_SLOT_10MS       50    // kirmizi LED: her yanip sonme 500 ms
#define BLINK_ON_10MS         20    //   bunun 200 ms'si yanik
#define BLINK_PAUSE_10MS      150   //   kod bitince 1.5 s ara
#define BEEP_10MS             15    // yeni arizada 150 ms bip

// ---------------------------------------------------------------------
// EEPROM duzeni (storage.c). Ayar blogu 0x00-0x0C; RAM'de kopyasi tutulur.
// 16 bitlik degerler once dusuk bayt (little endian).
// ---------------------------------------------------------------------
#define EE_ADDR_SIG       0x00  // imza: EE_SIGNATURE degilse EEPROM gecersiz
#define EE_ADDR_VER       0x01  // duzen surumu: duzen degisirse artar
#define EE_ADDR_RACK1     0x02  // raf 1-3 yuksekligi, adim (2'ser bayt)
#define EE_ADDR_SPEED     0x08  // surus hizi %
#define EE_ADDR_LAST      0x09  // son hedef raf (0 = home)
#define EE_ADDR_BOOTS     0x0A  // acilis sayaci (2 bayt)
#define EE_ADDR_SUM       0x0C  // checksum: 0x00-0x0B baytlarinin toplami
#define EE_CFG_SIZE       13    // ayar blogunun bayt sayisi (0x00-0x0C)
#define EE_ADDR_LOG_HEAD  0x10  // ariza gunlugu sirasi
#define EE_ADDR_LOG       0x11  // ariza gunlugu: 10 kayit x 5 bayt

#define EE_SIGNATURE      0xA5  // 1010 0101: bos (0xFF) ve sifir (0x00)
                                // EEPROM'dan kolayca ayrilir
#define EE_VERSION        1
#define RACK_COUNT        3
#define RACK_EMPTY        0xFFFF // kaydedilmemis raf (bos EEPROM degeri)

#endif
