// =====================================================================
// ui.c : LED'ler, buzzer ve servis butonu
//
// LED'ler:
//  Yesil   : READY (homing yapilmis, ariza ve acil durdurma yok) -> surekli.
//            Aksi halde 1 Hz yanip soner: ana dongunun dondugunu gosterir.
//  Sari    : homing ve asansor hareketi (lift.c surer).
//  Kirmizi : ariza kodu kadar kisa yanip sonme, sonra 1.5 s ara.
//            Ornek E03: 3 yanip sonme, ara, 3 yanip sonme ...
//            Acil durdurma (X): surekli yanar.
// Buzzer (aktif): yeni arizada 150 ms bip. Pil arizasinda (E04, E05)
// kirmizi LED ile birlikte oter.
//
// Servis butonu (RB1, basili = LOW): 10 ms'de bir orneklenir, 3 ayni
// ornek (20 ms'den uzun) gelince kabul edilir; kontak titresimi boylece
// sayilmaz. Kisa basis = C (ariza temizle), 3 s basili tutma = H (homing).
// =====================================================================

int8  ui_hb_cnt = 0;             // yesil yanip sonme sayaci (10 ms)
int16 ui_blink_cnt = 0;          // kirmizi desen icindeki zaman (10 ms)
int8  ui_beep_cnt = 0;           // kalan bip suresi (10 ms)

int8  btn_raw_last = 0;          // son ham ornek (1 = basili)
int8  btn_same_cnt = 0;          // ayni ham ornegin kac kez geldigi
int8  btn_state = 0;             // kararli durum (1 = basili)
int16 btn_hold_10ms = 0;         // basili kalma suresi
int8  btn_long_done = 0;         // 1 = bu basista uzun basis islendi
int8  g_btn_event = 0;           // 0 yok, 1 kisa (C), 2 uzun (H)

// Tum gostergeleri sondurur.
void ui_init(void)
{
   output_low(PIN_LED_R);
   output_low(PIN_LED_Y);
   output_low(PIN_LED_G);
   output_low(PIN_BUZZER);
}

// Acilis lamba testi: uc LED kisa sure birlikte yanar, boylece yanmayan
// LED (kopuk baglanti, ters takilmis LED) acilista fark edilir.
// delay_ms burada serbest: yalniz kurulumda cagrilir (B3).
// Watchdog bu sirada henuz acilis degerinde (~2.3 s), 300 ms'ye yeter.
void ui_lamp_test(void)
{
   output_high(PIN_LED_R);
   output_high(PIN_LED_Y);
   output_high(PIN_LED_G);
   delay_ms(LAMP_TEST_MS);
   output_low(PIN_LED_R);
   output_low(PIN_LED_Y);
   output_low(PIN_LED_G);
}

// Buton: titresim suzme ve kisa/uzun basis ayrimi.
void ui_button_10ms(void)
{
   int8 raw;

   raw = !input(PIN_BTN_SRV);    // pull-up: basili = LOW
   if (raw == btn_raw_last) {
      if (btn_same_cnt < BTN_STABLE_10MS)
         btn_same_cnt++;
   } else {
      btn_raw_last = raw;        // degisti: saymaya bastan basla
      btn_same_cnt = 1;
   }
   if (btn_same_cnt < BTN_STABLE_10MS)
      return;                    // henuz kararli degil

   if (raw) {                                   // kararli basili
      if (!btn_state) {
         btn_state = 1;                         // yeni basis
         btn_hold_10ms = 0;
         btn_long_done = 0;
      }
      if (btn_hold_10ms < BTN_LONG_10MS) {
         btn_hold_10ms++;
      } else if (!btn_long_done) {
         btn_long_done = 1;
         g_btn_event = 2;                       // 3 s doldu: homing
      }
   } else if (btn_state) {                      // kararli birakildi
      btn_state = 0;
      if (!btn_long_done)
         g_btn_event = 1;                       // kisa basis: temizle
   }
}

// Buton olayini bir kez verir (main -> comm_button).
int8 ui_take_button(void)
{
   int8 e;

   e = g_btn_event;
   g_btn_event = 0;
   return e;
}

// Her 10 ms'de bir ana donguden cagrilir. Bloklamaz.
void ui_task_10ms(void)
{
   int8 code, red;
   int16 len;

   ui_button_10ms();

   // Yesil: READY ise surekli, degilse 1 Hz yanip soner.
   if (lift_homed && !flt_estop && fault_active() == FAULT_NONE &&
       lift_state != LIFT_FAULT) {
      output_high(PIN_LED_G);
      ui_hb_cnt = 0;
   } else if (++ui_hb_cnt >= HEARTBEAT_HALF_10MS) {
      ui_hb_cnt = 0;
      output_toggle(PIN_LED_G);
   }

   // Kirmizi: kod kadar yanip sonme. Desen uzunlugu = kod x 500 ms + 1.5 s.
   // Zaman, 500 ms'lik dilimlere bolunur; her dilimin ilk 200 ms'si yanik.
   code = fault_active();
   red = 0;
   if (flt_estop) {
      red = 1;
      ui_blink_cnt = 0;
   } else if (code != FAULT_NONE) {
      len = (int16)code * BLINK_SLOT_10MS + BLINK_PAUSE_10MS;
      if (++ui_blink_cnt >= len)
         ui_blink_cnt = 0;
      if (ui_blink_cnt < (int16)code * BLINK_SLOT_10MS &&
          (ui_blink_cnt % BLINK_SLOT_10MS) < BLINK_ON_10MS)
         red = 1;
   } else {
      ui_blink_cnt = 0;
   }
   output_bit(PIN_LED_R, red);

   // Buzzer: yeni arizada kisa bip; pil arizasinda kirmiziyla birlikte.
   if (flt_beep) {
      flt_beep = 0;
      ui_beep_cnt = BEEP_10MS;
   }
   if (ui_beep_cnt > 0) {
      ui_beep_cnt--;
      output_high(PIN_BUZZER);
   } else {
      output_bit(PIN_BUZZER,
                 red && (code == FAULT_E04 || code == FAULT_E05));
   }
}
