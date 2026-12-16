// =====================================================================
// power.c : Reset nedeni tespiti
//           (pil olcumu M5'te, Sleep M6'da bu dosyaya eklenecek)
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
