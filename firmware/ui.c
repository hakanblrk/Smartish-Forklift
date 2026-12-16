// =====================================================================
// ui.c : LED'ler ve buzzer (butonlar M5'te eklenecek)
//
// M0'da yesil LED "kalp atisi" olarak 1 Hz yanip soner: ana dongunun
// dondugunu gozle gosterir. Dongu takilirsa LED durur, ardindan watchdog
// sistemi resetler. (M6'da yesil LED READY durumunda surekli yanacak.)
// =====================================================================

int8 ui_hb_cnt = 0;   // kalp atisi icin 10 ms sayaci (yalniz ana dongu)

// Tum gostergeleri sondurur.
void ui_init(void)
{
   output_low(PIN_LED_R);
   output_low(PIN_LED_Y);
   output_low(PIN_LED_G);
   output_low(PIN_BUZZER);
   ui_hb_cnt = 0;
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

// Her 10 ms'de bir ana donguden cagrilir. Bloklamaz; sadece sayar.
void ui_task_10ms(void)
{
   if (++ui_hb_cnt >= HEARTBEAT_HALF_10MS) {
      ui_hb_cnt = 0;
      output_toggle(PIN_LED_G);
   }
}
