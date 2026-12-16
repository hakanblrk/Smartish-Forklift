// =====================================================================
// config.h : Fuse'lar, saat, seri port, pin tablosu, register tanimlari
//            ve sabitler. Tum moduller bu dosyayi ilk sirada gorur.
// Proje    : Raf Hafizali ve Ariza Korumali Kablosuz Akilli Forklift
// MCU      : PIC16F877A, 20 MHz kristal (HS)    Derleyici: CCS C (PCM)
// =====================================================================
#ifndef CONFIG_H
#define CONFIG_H

#include <16F877A.h>
#device ADC=10            // ADC sonucu 10 bit gelsin (pil olcumu M5'te)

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
// ERRORS: tasma (OERR) olursa CCS aliciyi kendisi sifirlar, port kilitlenmez.
#use rs232(baud=9600, xmit=PIN_C6, rcv=PIN_C7, bits=8, parity=N, stop=1, ERRORS)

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

// ---------------------------------------------------------------------
// Sabitler
// ---------------------------------------------------------------------
#define TICKS_PER_10MS      10     // 10 x 1 ms = 10 ms gorev dilimi
#define HEARTBEAT_HALF_10MS 50     // 50 x 10 ms = 500 ms -> yesil LED 1 Hz
#define LAMP_TEST_MS        300    // acilis LED testi suresi

// Reset nedeni kodlari (power.c doldurur). Ariza kodlariyla eslesmesi:
// RST_WDT -> E06, RST_BOR -> E07 (gunluge yazma M5/M6'da).
#define RST_POR         0   // guc ilk verildi
#define RST_BOR         1   // brown-out (besleme dustu)
#define RST_WDT         2   // watchdog tasmasi (ana dongu takildi)
#define RST_MCLR        3   // reset butonu (calisirken)
#define RST_MCLR_SLEEP  4   // reset butonu (uykudayken)

#endif
