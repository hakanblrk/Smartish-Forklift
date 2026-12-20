// =====================================================================
// main.c : Giris noktasi. Tek derleme birimi: moduller buraya #include
//          edilir (CCS'te yaygin yontem). Derlenecek dosya budur.
//
// Asama M0: fuse'lar, Timer2 zaman tabani (PIN_TICK), watchdog,
//           LED gorevi, USART'tan acilis satiri.
// Asama M1: RDA/TBE kesmeleri, halka tamponlar, komut ayristirici.
// Asama M2: surus motorlari, PWM hiz, yumusak kalkis, deadman.
// Asama M3: asansor: Timer1 step, rampa, jog, homing, G komutu.
// Asama M4: EEPROM ayarlari, raf kaydet/git, imza, fabrika ayari.
// Asama M5: ariza yonetimi ve gunlugu, X/C, LED/buzzer, servis butonu,
//           pil olcumu.
// Asama M6: sistem durum makinesi, POST, enerji donusunde homing ve son
//           rafa donus, Sleep ve RB0 ile uyanis (system.c).
// =====================================================================
#include "config.h"
#include "timebase.c"
// Sira onemli: bir modul yalniz kendinden ONCE eklenenleri cagirabilir.
#include "power.c"     // reset nedeni, pil (g_vbat_mv)
#include "storage.c"   // EEPROM ayarlari ve ariza gunlugu
#include "fault.c"     // storage (gunluk) ve power (pil) kullanir
#include "drive.c"     // fault_* kullanir
#include "lift.c"      // fault_*, storage_* kullanir
#include "ui.c"        // lift durumu ve fault_* ile LED'leri surer
#include "comm.c"      // komutlar hepsini cagirir
#include "system.c"    // sistem durum makinesi: komutlari ve gorevleri kullanir

// Tum pinleri ve kullanilmayan cevre birimlerini guvenli baslangic
// durumuna getirir. Sira onemli: once cikis seviyeleri (latch), sonra
// yonler (TRIS); boylece pin cikis oldugu anda dogru seviyededir.
void io_init(void)
{
   // RA0 analog, geri kalan tum pinler (PORTE dahil) dijital. Reset
   // sonrasi PORTA/PORTE analogdur; dijital yapilmazsa LED pinleri
   // okunurken 0 gorunur ve oku-degistir-yaz islemleri bozulur.
   setup_adc_ports(AN0);
   setup_adc(ADC_OFF);              // power_init() acar
   setup_comparator(NC_NC_NC_NC);   // karsilastiricilar PORTA'yi kullanmasin
   setup_psp(PSP_DISABLED);         // PORTD siradan G/C olsun

   output_a(0x00);
   output_b(0x00);                  // PORTB giris; deger onemsiz
   output_c(0x00);                  // PWM 0 (L298N EN LOW), buzzer kapali
   output_d(PORTD_SAFE);            // step surucu kapali, yon pinleri LOW
   output_e(0x00);                  // LED'ler sonuk

   set_tris_a(TRIS_A_INIT);
   set_tris_b(TRIS_B_INIT);
   set_tris_c(TRIS_C_INIT);
   set_tris_d(TRIS_D_INIT);
   set_tris_e(TRIS_E_INIT);

   // RB4 degisim kesmesi RB4-RB7'nin hepsini izler; dahili pull-up'lar
   // bostaki RB5-RB7'nin salinip sahte kesme uretmesini onler. Limit
   // switch (NC) icin de gerekli pull-up budur.
   port_b_pullups(TRUE);
}

void main(void)
{
   // 1) Reset nedeni: baska hicbir kod TO/PD/POR/BOR'u degistirmeden once.
   g_reset_cause = power_read_reset_cause();

   // 2) Donanimi guvenli duruma al, modulleri baslat.
   //    Bu noktada watchdog acilis degerinde: OPTION_REG reset sonrasi
   //    0xFF -> on bolucu WDT'de, 1:128 -> ~2.3 s. Kurulum bunun icinde biter.
   io_init();
   ui_init();
   timebase_init();
   drive_init();                 // PWM Timer2'ye bagli: timebase'den sonra
   lift_init();
   power_init();                 // ADC: pil olcumu
   storage_init();               // ayarlari oku
   g_drive_speed = storage_get_speed();

   // Acilis olaylari gunluge (EEPROM'a ana dongude yazilir).
   if (g_reset_cause == RST_WDT)
      fault_raise(FAULT_E06);
   else if (g_reset_cause == RST_BOR)
      fault_raise(FAULT_E07);
   if (g_ee_factory)
      fault_raise(FAULT_E08);

   // 3) Acilis lamba testi (POST'un gorsel kismi).
   ui_lamp_test();

   // 4) Watchdog'u calisma degerine al: 18 ms x 8 = ~144 ms (nominal).
   //    Once sayac sifirlanir ki on bolucu degisirken erken tasma olmasin.
   //    Not: WDT temel suresi sicaklik/gerilimle 7-33 ms arasi degisebilir;
   //    en kotu durumda ~56 ms. Ana dongu turu bunun cok altinda kalmali.
   restart_wdt();
   setup_wdt(WDT_144MS);

   // 5) Haberlesme en son baslatilir, ardindan kesmeler acilir. Kurulum
   //    sirasinda gelen baytlar donanimda (en fazla 2) bekler; fazlasi
   //    OERR'e yol acar, onu da ilk RDA kesmesi temizler (comm.c).
   //    Seri porta yalniz comm_putc (TX tamponu) ile yazilir; bekleyen
   //    printf() hic kullanilmaz. BOOT satiri tampona yazilir, kesmeler
   //    acilinca gider.
   comm_init();
   sys_print_boot();
   enable_interrupts(GLOBAL);

   // 6) Ana dongu: hicbir gorev bloklamaz; her biri isi varsa yapar, yoksa
   //    hemen doner. Watchdog yalniz burada, turun SONUNDA beslenir (C4):
   //    bir gorev takilirsa bu satira ulasilamaz ve watchdog resetler.
   while (TRUE) {
      comm_task();               // her turda: komutlara hizli cevap
      storage_task();            // her turda: varsa bir EEPROM baytini baslat
      if (tb_take_10ms()) {
         power_task_10ms();      // pil olcumu (100 ms'de bir)
         fault_task_10ms();      // pil esikleri, E03 suresi, saniye
         drive_task_10ms();      // deadman, yon degisimi, rampa
         lift_task_10ms();       // homing/jog durum makinesi, step rampasi
         ui_task_10ms();
         if (g_btn_event && !EECON1_WR)   // olay EEPROM yazimi bitince
            comm_button(ui_take_button()); // islenir (printf, config.h)
         system_task_10ms();     // POST, otomatik homing/raf, Sleep (en son)
      }
      restart_wdt();
   }
}
