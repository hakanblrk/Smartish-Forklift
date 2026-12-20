// =====================================================================
// system.c : Sistem durum makinesi, acilis testi (POST), enerji donusu
//            (C1) ve Sleep (C5)
//
// Durumlar ve gecisler:
//   BOOT    -> pil olcumu hazir (800 ms)                 -> POST
//   POST    -> test gecti: otomatik homing               -> HOMING
//              test kaldi (pil kritik, X): hareket yok   -> READY
//   HOMING  -> homing bitti, acilistan geliyorsa         -> RESUME
//              homing bitti, uyanistan geliyorsa         -> READY
//              homing iptal (LX, X) ya da ariza          -> READY / FAULT
//   RESUME  -> son hedef raf 0 degilse oraya git         -> READY
//   READY  <-> SLEEP : 30 s bos ve catal home'da ise uyu.
//   SLEEP   -> RB0 ile uyan: kisa acilis gibi BOOT'a don (yeni pil
//              olcumu, POST, homing). Uyanista rafa donulmez.
//   HOMING/RESUME/READY/SLEEP -> hareketi durduran ariza -> FAULT
//   FAULT   -> ariza temizlendi (C)                      -> READY
//
// Tekerlekler hicbir durumda kendiliginden hareket etmez; otomatik
// hareketin hepsi asansordur (homing + son raf).
// =====================================================================

#define SYS_BOOT     0   // acilis ya da uyanis: ilk 8 pil olcumu bekleniyor
#define SYS_POST     1   // acilis testi (tek tur)
#define SYS_HOMING   2   // otomatik homing suruyor
#define SYS_RESUME   3   // son hedef rafa donus (tek tur)
#define SYS_READY    4   // normal calisma, komut bekleniyor
#define SYS_SLEEP    5   // "SLEEP" yazildi, uyumadan once kisa bekleme
#define SYS_FAULT    6   // hareketi durduran ariza ya da acil durdurma

int8  sys_state = SYS_BOOT;
int8  sys_go_rack = 1;           // 1 = homing bitince son rafa don. Yalniz
                                 // acilista 1; uyanis 0 yapar.
int16 sys_idle_10ms = 0;         // bos gecen sure (Sleep icin)
volatile int8 sys_wake = 0;      // RB0 kesmesi kurar: uyan

// RB0/INT: uyandirma butonu. Yalniz uyku sirasinda aciktir. Isi sadece
// bayrak kurmak; uyanis isleri ana dongude yapilir (B4).
#int_ext
void ext_isr(void)
{
   sys_wake = 1;
}

// BOOT satiri: BOOT,FW=M6,RST=MCLR,STA=18,PCON=03,N=12
// Yazdirma TX tamponuna yapilir (bloklamaz). main, comm_init'ten sonra
// cagirir; satir kesmeler acilinca gonderilir.
void sys_print_boot(void)
{
   printf(comm_putc, "BOOT,FW=M6,RST=");
   switch (g_reset_cause) {
      case RST_POR:        printf(comm_putc, "POR");   break;
      case RST_BOR:        printf(comm_putc, "BOR");   break;
      case RST_WDT:        printf(comm_putc, "WDT");   break;
      case RST_MCLR:       printf(comm_putc, "MCLR");  break;
      case RST_MCLR_SLEEP: printf(comm_putc, "MCLRS"); break;
      default:             printf(comm_putc, "?");     break;
   }
   // Ham bitler: ornek ",STA=18,PCON=00" -> TO=1, PD=1, POR=0 (guc acilisi)
   printf(comm_putc, ",STA=%02X,PCON=%02X,N=%lu\r\n",
          g_rst_status_raw, g_rst_pcon_raw, storage_get_boots());
}

// Hareketi durduran bir durum var mi (acil durdurma, pil kritik, E01/E02)?
// Uyarilar (E03, E04) burada sayilmaz: onlarla calismaya devam edilir.
int8 sys_fault_now(void)
{
   return (flt_estop || flt_e05 || lift_state == LIFT_FAULT);
}

// Otomatik homing'i baslatir. Terminalde ne oldugu gorunsun diye
// "AUTO,H" ve komutun cevabi yazilir (servis butonundaki BTN satiri gibi).
void sys_start_homing(void)
{
   int8 r;

   printf(comm_putc, "AUTO,H\r\n");
   r = lift_cmd_home();
   comm_reply(r);
   if (r == ER_NONE)
      sys_state = SYS_HOMING;
   else
      sys_state = SYS_READY;
}

// POST: POST,EE=OK,VB=7900,LIM=0,OK
//  EE : EEPROM imza/checksum (NEW = bozuktu, fabrika ayari yuklendi)
//  VB : 8 olcumun ortalamasi, mV
//  LIM: limit switch (1 = basili ya da kablo kopuk; homing ayirt eder)
//  Son alan OK ise otomatik homing baslar. ER ise hareket yok (pil
//  kritik ya da kablo kopuk -> E05): kullanici sorunu giderir, C ve H.
// LED'ler zaten acilista lamba testinden gecti (ui_lamp_test).
void sys_run_post(void)
{
   int8 lim;

   lim = input(PIN_LIMIT);
   printf(comm_putc, "POST,EE=");
   if (g_ee_factory)
      printf(comm_putc, "NEW");
   else
      printf(comm_putc, "OK");
   printf(comm_putc, ",VB=%lu,LIM=%u,", g_vbat_mv, lim);

   if (fault_motion_check() != ER_NONE) {
      printf(comm_putc, "ER\r\n");
      sys_state = SYS_READY;     // sonraki turda FAULT'a gecer
      return;
   }
   printf(comm_putc, "OK\r\n");
   sys_start_homing();
}

// Uyumak serbest mi? Hepsi saglanmali:
//  - asansor homing yapilmis, duruyor ve catal home'da (0). Catal
//    yukaridayken uyunmaz: surucu kapaninca catal kayar.
//  - surus duruyor
//  - hic ariza / uyari / acil durdurma yok
//  - LOG dokumu ve EEPROM yazimi bitmis (yarim kalmasin)
int8 sys_can_sleep(void)
{
   if (lift_state != LIFT_HOLD || !lift_homed || lift_running)
      return 0;
   if (lift_get_pos() != 0)
      return 0;
   if (drv_state != DRV_STOP || drv_cmd != DRV_STOP)
      return 0;
   if (flt_estop || fault_active() != FAULT_NONE)
      return 0;
   if (dump_left > 0 || storage_busy())
      return 0;
   return 1;
}

// Uyku. 16F877A'da USART uykuda calismaz (saat durur); bu yuzden yalniz
// RB0 butonu uyandirir. Watchdog uykuda da sayar ve ~2.3 s'de bir
// uyandirir (reset degil, kaldigi yerden devam): buton basilmadiysa
// tekrar uyunur. SLEEP komutu watchdog'u kendisi sifirlar; bu dongu
// ana dongunun icinden cagrilir, ayrica restart_wdt() gerekmez.
void sys_do_sleep(void)
{
   // Guvenli ve dusuk akim: motorlar durur, surucu kapanir, gostergeler
   // soner. PWM 0 (drive_stop -> drive_apply).
   drive_stop();
   lift_sleep_prepare();             // EN HIGH
   output_low(PIN_LED_R);
   output_low(PIN_LED_Y);
   output_low(PIN_LED_G);
   output_low(PIN_BUZZER);

   sys_wake = 0;
   ext_int_edge(H_TO_L);             // buton pull-up'li: basinca LOW
   clear_interrupt(INT_EXT);
   enable_interrupts(INT_EXT);
   setup_wdt(WDT_2304MS);

   while (!sys_wake) {
      sleep();
      delay_cycles(1);               // NOP: uyanistan sonraki ilk komut
   }                                 // (datasheet onerisi)

   disable_interrupts(INT_EXT);
   restart_wdt();                    // once sayaci sifirla, sonra
   setup_wdt(WDT_144MS);             // calisma suresine don
}

// Her 10 ms'de bir ana donguden cagrilir (diger gorevlerden SONRA:
// bu turdaki ariza ve asansor durumunu gorur).
void system_task_10ms(void)
{
   int8 act, last;

   if (EECON1_WR)
      return;                        // EEPROM yaziliyor: printf bozulur (config.h)

   act = g_comm_activity;            // bu turda bayt/buton geldi mi
   g_comm_activity = 0;

   // Her calisma durumundan FAULT'a gecis
   if (sys_state >= SYS_HOMING && sys_state < SYS_FAULT && sys_fault_now())
      sys_state = SYS_FAULT;

   switch (sys_state) {

   case SYS_BOOT:                    // 8 pil olcumu dolsun (800 ms)
      if (g_vbat_ready)
         sys_state = SYS_POST;
      break;

   case SYS_POST:
      sys_run_post();
      break;

   case SYS_HOMING:
      if (lift_is_homing())
         break;
      if (lift_homed && sys_go_rack)
         sys_state = SYS_RESUME;
      else
         sys_state = SYS_READY;      // bitti, iptal edildi ya da ariza
      sys_go_rack = 0;
      break;

   // Enerji donusu (C1): son kabul edilen raf hedefine geri cik.
   // Hedef 0 (home ya da G komutu) ise catal home'da kalir.
   case SYS_RESUME:
      last = storage_get_last_rack();
      if (last != 0) {
         printf(comm_putc, "AUTO,R%u\r\n", last);
         comm_reply(lift_cmd_rack_go(last));
      }
      sys_state = SYS_READY;
      break;

   case SYS_READY:
      if (act || !sys_can_sleep()) {
         sys_idle_10ms = 0;
      } else if (++sys_idle_10ms >= SLEEP_IDLE_10MS) {
         printf(comm_putc, "SLEEP\r\n");
         sys_idle_10ms = 0;
         sys_state = SYS_SLEEP;
      }
      break;

   // "SLEEP" satiri gitsin diye 100 ms bekle. Bu arada komut gelirse
   // ya da kosul bozulursa uyumaktan vazgec.
   case SYS_SLEEP:
      if (act || !sys_can_sleep()) {
         sys_idle_10ms = 0;
         sys_state = SYS_READY;
      } else if (++sys_idle_10ms >= SLEEP_TX_WAIT_10MS) {
         sys_idle_10ms = 0;
         sys_do_sleep();             // buton basilana kadar burada uyur
         // Uyanis = kisa acilis. Uykuda ADC calismadi, pil ortalamasi
         // uyku oncesini gosteriyor; pil bu arada bitmis olabilir. Yeni
         // 8 olcum beklenir, POST tekrarlanir, gecerse homing yapilir.
         power_restart_avg();
         printf(comm_putc, "WAKE\r\n");
         sys_go_rack = 0;            // uyanista rafa donulmez: catal home'daydi
         sys_state = SYS_BOOT;
      }
      break;

   case SYS_FAULT:                   // C ile temizlenince normal calisma
      if (!sys_fault_now())
         sys_state = SYS_READY;
      break;
   }
}
