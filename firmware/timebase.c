// =====================================================================
// timebase.c : Timer2 ile 1 ms'lik sabit zaman tabani (yonerge B1)
//
// Hesap (20 MHz kristal):
//   Komut saati   = 20 MHz / 4        = 5 MHz     (0.2 us)
//   On bolucu /4  -> Timer2 saati     = 1.25 MHz  (0.8 us)
//   PR2 = 249     -> 250 sayim x 0.8 us = 200 us  = 5 kHz
//                    (bu ayni zamanda CCP1/CCP2 PWM periyodu, M2)
//   Son bolucu /5 -> 5 x 200 us = 1 ms kesme periyodu
//   PIN_TICK her kesmede yon degistirir -> periyot 2 ms, 500 Hz kare dalga
//
// ISR yalniz sayac artirir, pin degistirir, bayrak kurar (B4). Isin
// kendisi ana dongude, bayragi goren gorevlerde yapilir.
// =====================================================================

// ISR ile ana dongunun paylastigi degiskenler volatile (B5).
volatile int16 g_tick_ms   = 0;  // 1 ms'de bir artar; 65.5 s'de basa doner.
                                 // Zaman farki (simdi - once) isaretsiz
                                 // alindigi icin basa donme sorun olmaz.
volatile int8  g_flag_10ms = 0;  // ISR 1 yapar, ana dongu gorup 0 yapar

// Yalniz ISR kullanir; ana dongu hic okumaz, bu yuzden paylasilmis sayilmaz.
int8 tb_div10 = 0;               // 1 ms'leri 10'a kadar sayar

#int_timer2
void timer2_isr(void)
{
   ISR_PROBE_BIT = 1;            // olcum: ISR govdesi basladi (tek BSF)
   output_toggle(PIN_TICK);      // zaman tabanini disari ver (B1)
   g_tick_ms++;

   if (++tb_div10 >= TICKS_PER_10MS) {
      tb_div10 = 0;
      g_flag_10ms = 1;           // 10 ms'lik gorevler calisabilir
   }
   ISR_PROBE_BIT = 0;            // olcum: ISR govdesi bitti (tek BCF)
   // TMR2IF bayragini CCS, ISR donusunde kendisi temizler.
}

// Timer2'yi kurar ve kesmesini acar. Global kesme (GIE) main'de, tum
// kurulum bittikten sonra acilir; yarim kurulmus sistemde kesme gelmesin.
void timebase_init(void)
{
   setup_timer_2(T2_DIV_BY_4, 249, 5);
   clear_interrupt(INT_TIMER2);
   enable_interrupts(INT_TIMER2);
}

// 16 bitlik sayaci guvenli okur. PIC16 bir seferde 8 bit okur: dusuk bayt
// okunduktan sonra kesme gelip sayac 0x00FF -> 0x0100 olursa yanlis deger
// (0x01FF gibi) cikar. Okuma suresince yalniz Timer2 kesmesi kapatilir;
// GIE'ye dokunulmaz ki diger kesmeler (RDA, step) gecikmesin. Bu arada
// gelen tick kaybolmaz: TMR2IF kurulu kalir, kesme acilinca ISR calisir.
int16 tb_millis(void)
{
   int16 t;
   disable_interrupts(INT_TIMER2);
   t = g_tick_ms;
   enable_interrupts(INT_TIMER2);
   return t;
}

// 10 ms bayragi kurulmussa temizler ve TRUE doner. Ana dongu 10 ms'den
// uzun takilirsa iki dilim tek dilime duser; tick sayaci yine dogru kalir.
// (Ana dongunun bu kadar takilmamasi zaten watchdog'un garantisinde.)
int1 tb_take_10ms(void)
{
   if (g_flag_10ms) {
      g_flag_10ms = 0;
      return TRUE;
   }
   return FALSE;
}
