// =====================================================================
// power.c : Reset nedeni tespiti ve pil olcumu
//           (Sleep M6'da bu dosyaya eklenecek)
// =====================================================================

// Reset nedenini STATUS ve PCON bitlerinden okur. main()'in ILK satirinda
// cagrilmali: restart_wdt() (CLRWDT) ve sleep() TO/PD bitlerini degistirir.
//
// Neden CCS'nin restart_cause() fonksiyonu degil de dogrudan register?
// 16F877A'da POR ve BOR bitlerini donanim yalniz 0'a ceker, 1'e geri
// cekmek YAZILIMIN isidir (datasheet, PCON register aciklamasi). Kurulmazsa
// sonraki her reset (or. reset butonu) yine "brown-out" ya da "guc acilisi"
// sanilir. Burada hem okuyup hem kurdugumuz icin davranis acikca gorulur.
//
// Datasheet Reset bolumundeki durum bitleri tablosuna gore sira:
//   POR=0                -> guc acilisi (bu durumda BOR degeri belirsiz)
//   POR=1, BOR=0         -> brown-out
//   TO=0                 -> watchdog reseti
//   TO=1, PD=0           -> uykudayken reset butonu
//   hepsi 1              -> calisirken reset butonu
// Teshis icin ham degerler: acilis satirinda yazdirilir (M0 teshisi).
// Yalniz ilgili bitler tutulur: STATUS & 0x18 -> TO(0x10), PD(0x08);
// PCON & 0x03 -> POR(0x02), BOR(0x01). Bit 1 ise "olmadi", 0 ise "oldu".
int8 g_rst_status_raw;
int8 g_rst_pcon_raw;

int8 power_read_reset_cause(void)
{
   int8 cause;

   // Bitler degistirilmeden once ham halleri saklanir.
   g_rst_status_raw = REG_STATUS & 0x18;
   g_rst_pcon_raw   = REG_PCON & 0x03;

   if (!PCON_POR)
      cause = RST_POR;
   else if (!PCON_BOR)
      cause = RST_BOR;
   else if (!STATUS_TO)
      cause = RST_WDT;
   else if (!STATUS_PD)
      cause = RST_MCLR_SLEEP;
   else
      cause = RST_MCLR;

   // Sonraki reseti dogru ayirt edebilmek icin bayraklari kur.
   PCON_POR = 1;
   PCON_BOR = 1;
   return cause;
}

// Reset nedenini seri porta kisa metin olarak yazar. Yalniz acilista
// cagrilir (printf bloklar; ana dongude kullanilmaz).
void power_print_reset_cause(int8 cause)
{
   switch (cause) {
      case RST_POR:        printf("POR");   break;
      case RST_BOR:        printf("BOR");   break;
      case RST_WDT:        printf("WDT");   break;
      case RST_MCLR:       printf("MCLR");  break;
      case RST_MCLR_SLEEP: printf("MCLRS"); break;
      default:             printf("?");     break;
   }
   // Ham bitler: ornek ",STA=18,PCON=00" -> TO=1, PD=1, POR=0 (guc acilisi)
   printf(",STA=%02X,PCON=%02X", g_rst_status_raw, g_rst_pcon_raw);
}

// =====================================================================
// Pil olcumu (RA0/AN0)
//
// 100 ms'de bir olculur, son 8 olcumun ortalamasi alinir. ADC beklenmez:
// her turda once ONCEKI turda baslatilan donusumun sonucu okunur, sonra
// yenisi baslatilir. Donusum ~20 us surer; 100 ms sonra coktan bitmistir.
// Hesaplar tamsayi (mV): float kullanilmaz.
//
// Kopuk kablo / olcum yok: RA0 0 V gorur -> E05 -> hareket durur (C6).
// =====================================================================
int16 vbat_buf[VBAT_SAMPLES];    // son 8 ham ADC degeri
int16 vbat_sum = 0;              // bunlarin toplami (en fazla 8 x 1023)
int8  vbat_idx = 0;              // siradaki yazilacak yer
int8  vbat_count = 0;            // toplanan olcum (8'e kadar)
int8  vbat_div = 0;              // 10 ms -> 100 ms bolucu
int8  vbat_started = 0;          // 1 = bir donusum baslatildi
int16 g_vbat_mv = 0;             // ortalama pil gerilimi, mV
int8  g_vbat_ready = 0;          // 1 = 8 olcum doldu, g_vbat_mv gecerli

// ADC'yi acar. Saat Fosc/32: 20 MHz'de 1.6 us/bit (datasheet en az 1.6 us).
void power_init(void)
{
   int8 i;

   // CCS RAM'i kendiliginden sifirlamaz; toplamdan cikarilacak eski
   // degerler 0 olmali.
   for (i = 0; i < VBAT_SAMPLES; i++)
      vbat_buf[i] = 0;
   vbat_sum = 0;
   setup_adc(ADC_CLOCK_DIV_32);
   set_adc_channel(0);           // kanal hep AN0; degismedigi icin
                                 // her olcumde bekleme gerekmez
}

void power_task_10ms(void)
{
   int16 x;

   if (++vbat_div < VBAT_PERIOD_10MS)
      return;
   vbat_div = 0;

   if (vbat_started) {
      x = read_adc(ADC_READ_ONLY);           // onceki donusumun sonucu
      vbat_sum -= vbat_buf[vbat_idx];        // en eski olcum cikar
      vbat_buf[vbat_idx] = x;
      vbat_sum += x;                         // yenisi girer
      vbat_idx = (vbat_idx + 1) & (VBAT_SAMPLES - 1);
      if (vbat_count < VBAT_SAMPLES)
         vbat_count++;
   }
   read_adc(ADC_START_ONLY);                 // sonraki olcumu baslat
   vbat_started = 1;

   if (vbat_count >= VBAT_SAMPLES) {
      // mV = ortalama x 5000 / 1023 x 2 = toplam x 10000 / (8 x 1023)
      g_vbat_mv = (int16)(((int32)vbat_sum * 10000) / (VBAT_SAMPLES * 1023L));
      g_vbat_ready = 1;
   }
}
