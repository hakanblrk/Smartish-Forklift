// =====================================================================
// fault.c : Ariza yonetimi (yonerge C6)
//
// Tek kural tablosu (config.h'taki ariza kodlari):
//  E01, E02 asansor arizasi : asansor durur. C ile temizlenir, sonra H.
//  E03 baglanti koptu       : surus/jog durur. 3 s sonra kendiliginden kalkar.
//  E04 pil dusuk            : uyari. Pil 6.6 V ustune cikinca kalkar.
//  E05 pil kritik           : TUM hareket durur. Pil 6.2 V ustundeyken C ile.
//  X  acil durdurma         : TUM hareket durur. C ile.
//  E06, E07, E08            : acilis olayi, yalniz gunluge yazilir.
//
// Her yeni ariza gunluge (EEPROM) eklenir ve kisa bir bip istenir.
// Hareketi durdurma isi ilgili modulde yapilir: surus ve asansor gorevleri
// her 10 ms'de fault_motion_check()'e bakar.
// =====================================================================

int8  flt_estop = 0;             // 1 = X acil durdurma kilidi
int8  flt_lift = FAULT_NONE;     // E01/E02 ya da yok
int8  flt_e05 = 0;               // 1 = pil kritik (kilitli, C bekler)
int8  flt_e04 = 0;               // 1 = pil dusuk uyarisi
int16 flt_e03_10ms = 0;          // >0: E03 uyarisi gorunuyor (kalan sure)
int8  flt_beep = 0;              // 1 = ui bir bip calsin (ui temizler)

int16 g_uptime_s = 0;            // acilistan beri saniye (gunluk zamani)
int8  flt_sec_div = 0;           // 10 ms -> 1 s bolucu

// Yeni ariza ya da olay: durumu kur, gunluge ekle, bip iste.
void fault_raise(int8 code)
{
   switch (code) {
      case FAULT_E01:
      case FAULT_E02: flt_lift = code;              break;
      case FAULT_E03: flt_e03_10ms = E03_SHOW_10MS; break;
      case FAULT_E04: flt_e04 = 1;                  break;
      case FAULT_E05: flt_e05 = 1;                  break;
      default:                                      break;  // E06-E08
   }
   storage_log_push(code, g_uptime_s);
   flt_beep = 1;
}

// Su an gosterilen ariza kodu (? satiri, kirmizi LED). Birden fazla
// varsa en ciddisi: once hareketi durduranlar, sonra uyarilar.
int8 fault_active(void)
{
   if (flt_e05)            return FAULT_E05;
   if (flt_lift)           return flt_lift;
   if (flt_e03_10ms > 0)   return FAULT_E03;
   if (flt_e04)            return FAULT_E04;
   return FAULT_NONE;
}

// Hareket komutlari icin genel izin (surus ve asansor).
// Acil durdurma: ER,4 (su an izin yok). Pil kritik: ER,5 (ariza var).
int8 fault_motion_check(void)
{
   if (flt_estop)
      return ER_DENIED;
   if (flt_e05)
      return ER_FAULT;
   return ER_NONE;
}

// X komutu: kilidi kur. Motorlari comm.c hemen durdurur; gorevler de
// her 10 ms'de bu kilidi gorup hareketi engeller.
void fault_estop(void)
{
   flt_estop = 1;
}

// C komutu / servis butonu kisa basis. Kosulu bitmis arizalari temizler.
// Pil hala kritikse hicbir sey temizlenmez ve ER,5 doner.
int8 fault_clear(void)
{
   if (flt_e05 && g_vbat_mv < VBAT_E05_CLEAR_MV)
      return ER_FAULT;
   flt_e05 = 0;
   flt_estop = 0;
   flt_lift = FAULT_NONE;        // asansor IDLE'a doner, H gerekir (comm.c)
   flt_e03_10ms = 0;
   return ER_NONE;
}

// Her 10 ms: saniye sayaci, E03 suresi, pil esikleri.
void fault_task_10ms(void)
{
   if (++flt_sec_div >= 100) {
      flt_sec_div = 0;
      g_uptime_s++;
   }

   if (flt_e03_10ms > 0)
      flt_e03_10ms--;

   if (!g_vbat_ready)
      return;                    // ilk 8 olcum (800 ms) dolmadan karar yok
   if (!flt_e05 && g_vbat_mv < VBAT_E05_MV)
      fault_raise(FAULT_E05);
   if (!flt_e04 && g_vbat_mv < VBAT_E04_MV)
      fault_raise(FAULT_E04);
   else if (flt_e04 && g_vbat_mv > VBAT_E04_CLEAR_MV)
      flt_e04 = 0;               // uyari kendiliginden kalkar
}
