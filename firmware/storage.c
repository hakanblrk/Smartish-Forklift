// =====================================================================
// storage.c : Kalici ayarlar ve ariza gunlugu (veri EEPROM'u)
//
// Ayar blogu (13 bayt, duzen config.h'ta) RAM'de bir kopya olarak
// tutulur: ee_cfg[]. Program ayarlari hep bu kopyadan okur ve yazar.
//
// Okuma : Yalniz acilista, storage_init() blogun tamamini okur. Imza,
//         surum ya da checksum tutmazsa fabrika ayarlari yuklenir.
// Yazma : Bir ayar DEGISTIGINDE kopya guncellenir ve "yazilacak var"
//         bayragi kalkar (C3: EEPROM'a dongude yazilmaz). storage_task()
//         her ana dongu turunda en fazla BIR bayt yazmayi baslatir ve
//         bitmesini beklemez. Bir bayt ~4 ms surer; CCS'nin write_eeprom()
//         fonksiyonu bu sure boyunca bekledigi icin kullanilmadi (B3).
//
// Checksum ayar blogunun SON baytidir ve en son yazilir. Yazma yarida
// kalirsa (enerji kesildi) toplam tutmaz; acilista fabrika ayari yuklenir.
// Bozuk bir raf yuksekligiyle catalin yanlis yere gitmesi boylece onlenir.
// =====================================================================

int8 ee_cfg[EE_CFG_SIZE];    // ayar blogunun RAM kopyasi
int8 ee_dirty = 0;           // 1 = kopya EEPROM'dan farkli olabilir
int8 ee_idx = 0;             // yazicinin siradaki karsilastirma adresi
int8 g_ee_factory = 0;       // 1 = acilista fabrika ayari yuklendi (E08)

// ---------------------------------------------------------------------
// Ic yardimcilar
// ---------------------------------------------------------------------

// Ayar blogunun checksum'i: checksum baytindan onceki tum baytlarin
// 8 bitlik toplami (tasma yok sayilir).
int8 ee_checksum(void)
{
   int8 i, sum;

   sum = 0;
   for (i = 0; i < EE_ADDR_SUM; i++)
      sum += ee_cfg[i];
   return sum;
}

// Kopyada bir sey degisti: checksum'i yenile, yaziciyi bastan baslat.
// Her ayar fonksiyonu degisiklikten sonra bunu cagirir.
void ee_changed(void)
{
   ee_cfg[EE_ADDR_SUM] = ee_checksum();
   ee_idx = 0;
   ee_dirty = 1;
}

// 16 bitlik ayar okuma/yazma (once dusuk bayt).
int16 ee_get16(int8 addr)
{
   return make16(ee_cfg[addr + 1], ee_cfg[addr]);
}

void ee_set16(int8 addr, int16 value)
{
   ee_cfg[addr] = make8(value, 0);
   ee_cfg[addr + 1] = make8(value, 1);
}

// Bir bayti yazmaya baslar, BITMESINI BEKLEMEZ. Sira datasheet'teki
// zorunlu yazma dizisidir: 0x55 ve 0xAA EECON2'ye yazilmadan WR biti
// kurulamaz. Bu "kilit", programin kazara EEPROM'a yazmasini onler.
// Dizi kesmeyle bolunurse yazma baslamaz; bu yuzden kesmeler yalniz
// bu birkac komut boyunca kapali.
void ee_write_start(int8 addr, int8 data)
{
   REG_EEADR = addr;
   REG_EEDATA = data;
   EECON1_EEPGD = 0;             // program flash'i degil, veri EEPROM'unu
   EECON1_WREN = 1;              // yazma izni
   disable_interrupts(GLOBAL);
   REG_EECON2 = 0x55;
   REG_EECON2 = 0xAA;
   EECON1_WR = 1;                // yazma basladi; donanim bitince 0 yapar
   enable_interrupts(GLOBAL);
   EECON1_WREN = 0;              // baslamis yazmayi etkilemez; kazara
                                 // ikinci bir yazmayi engeller
}

// Fabrika ayarlarini RAM kopyasina yukler (EEPROM'a storage_task yazar).
// Acilis sayaci korunmaz: bozuk EEPROM'daki sayaca guvenilemez.
void ee_load_defaults(void)
{
   int8 i;

   ee_cfg[EE_ADDR_SIG] = EE_SIGNATURE;
   ee_cfg[EE_ADDR_VER] = EE_VERSION;
   for (i = 1; i <= RACK_COUNT; i++)
      ee_set16(EE_ADDR_RACK1 + (i - 1) * 2, RACK_EMPTY);
   ee_cfg[EE_ADDR_SPEED] = DRIVE_SPEED_DEFAULT;
   ee_cfg[EE_ADDR_LAST] = 0;
   ee_set16(EE_ADDR_BOOTS, 0);
   ee_changed();
}

// ---------------------------------------------------------------------
// Ayarlar (diger moduller bunlari kullanir; hepsi RAM kopyasindan)
// ---------------------------------------------------------------------

// Raf yuksekligi, adim. Kaydedilmemisse RACK_EMPTY (0xFFFF).
// n: 1-3 (comm.c denetler).
int16 storage_get_rack(int8 n)
{
   return ee_get16(EE_ADDR_RACK1 + (n - 1) * 2);
}

// Ayni deger tekrar kaydedilirse EEPROM'a yazilmaz (C3).
void storage_set_rack(int8 n, int16 steps)
{
   if (storage_get_rack(n) == steps)
      return;
   ee_set16(EE_ADDR_RACK1 + (n - 1) * 2, steps);
   ee_changed();
}

int8 storage_get_last_rack(void)
{
   return ee_cfg[EE_ADDR_LAST];
}

void storage_set_last_rack(int8 n)
{
   if (ee_cfg[EE_ADDR_LAST] == n)
      return;
   ee_cfg[EE_ADDR_LAST] = n;
   ee_changed();
}

void storage_set_speed(int8 pct)
{
   if (ee_cfg[EE_ADDR_SPEED] == pct)
      return;
   ee_cfg[EE_ADDR_SPEED] = pct;
   ee_changed();
}

// FR komutu: imza bozulur. Ayarlar HEMEN degismez; bir sonraki acilista
// imza gecersiz bulunur, fabrika ayari yuklenir ve E08 kaydedilir.
// Demoda C2'nin (imza ile dogrulama) gercekten calistigi boylece gorulur.
void storage_factory_request(void)
{
   ee_cfg[EE_ADDR_SIG] = 0x00;
   ee_changed();
}

// ---------------------------------------------------------------------
// Gorev ve kurulum
// ---------------------------------------------------------------------

// Ayar blogu: kopyayla EEPROM'un farkli oldugu ilk bayti bulur ve onu
// yazmaya baslar. Ayni olan baytlar yazilmaz (omur korunur). Hic fark
// kalmayinca biter.
void storage_cfg_step(void)
{
   int8 a;

   while (ee_idx < EE_CFG_SIZE) {
      a = ee_idx;
      ee_idx++;
      if (read_eeprom(a) != ee_cfg[a]) {
         ee_write_start(a, ee_cfg[a]);
         return;                 // bu turda bu kadar
      }
   }
   ee_dirty = 0;                 // kopya ile EEPROM ayni
}

// ---------------------------------------------------------------------
// Ariza gunlugu (EEPROM 0x10-0x42)
//
// 0x10: siradaki yazma yeri (0-9). Her kayit 5 bayt: kod, acilis sayaci
// (2), acilistan beri saniye (2). 10 kayit dolunca en eskinin ustune
// yazilir (halka). Bos kaydin kodu 0xFF'tir.
//
// Ariza aninda EEPROM'a hemen yazilamaz (bayt basina 4 ms). Kayit once
// kucuk bir kuyruga (4 kayit) girer; storage_task onu bayt bayt yazar.
// Kuyruk doluysa yeni kayit atilir: sistem kilitlenmez, yalniz gunluk
// eksik kalir (ayni anda 4'ten fazla ariza beklenmez).
// ---------------------------------------------------------------------
int8  logq_code[LOGQ_SIZE];      // bekleyen kayitlarin kodu
int16 logq_secs[LOGQ_SIZE];      // ve zamani (acilistan beri saniye)
int8  logq_head = 0;             // kuyruga yazma yeri
int8  logq_tail = 0;             // kuyruktan okuma yeri
int8  logq_n = 0;                // kuyruktaki kayit sayisi
int8  log_head = 0;              // EEPROM'daki siradaki kayit yeri (0-9)
int8  log_byte = 0;              // yazilan kaydin siradaki bayti (0-5)
int8  log_clr = 0;               // >0: LOGC silme isi suruyor (kalan adim)

// Yeni kayit (fault.c cagirir). Bekletmez.
void storage_log_push(int8 code, int16 secs)
{
   if (logq_n >= LOGQ_SIZE)
      return;                    // kuyruk dolu: kayit atilir
   logq_code[logq_head] = code;
   logq_secs[logq_head] = secs;
   logq_head = (logq_head + 1) & (LOGQ_SIZE - 1);
   logq_n++;
}

// LOGC: tum kayitlarin kodunu 0xFF yap, yazma yerini 0'a al.
// 10 kod bayti + 1 sira bayti = 11 adim. Bekleyen kayitlar da atilir.
void storage_log_clear(void)
{
   logq_n = 0;
   logq_tail = logq_head;
   log_byte = 0;
   log_clr = LOG_SIZE + 1;
}

// Bir EEPROM adresine yalniz deger farkliysa yazmaya basla.
void ee_write_if_diff(int8 addr, int8 data)
{
   if (read_eeprom(addr) != data)
      ee_write_start(addr, data);
}

// Kuyruktaki ilk kaydin bir baytini yazar. Sira: once 5 kayit bayti,
// en son sira bayti (0x10). Sira bayti yazilmadan enerji kesilirse
// kayit "yazilmamis" sayilir.
void storage_log_step(void)
{
   int8 addr, data;

   if (log_byte < LOG_REC_SIZE) {
      addr = EE_ADDR_LOG + log_head * LOG_REC_SIZE + log_byte;
      switch (log_byte) {
         case 0:  data = logq_code[logq_tail];             break;
         case 1:  data = ee_cfg[EE_ADDR_BOOTS];            break;
         case 2:  data = ee_cfg[EE_ADDR_BOOTS + 1];        break;
         case 3:  data = make8(logq_secs[logq_tail], 0);   break;
         default: data = make8(logq_secs[logq_tail], 1);   break;
      }
      log_byte++;
   } else {
      // Kayit bitti: yazma yerini ilerlet, kuyruktan cikar.
      log_head++;
      if (log_head >= LOG_SIZE)
         log_head = 0;
      addr = EE_ADDR_LOG_HEAD;
      data = log_head;
      log_byte = 0;
      logq_tail = (logq_tail + 1) & (LOGQ_SIZE - 1);
      logq_n--;
   }
   ee_write_if_diff(addr, data);
}

// LOGC isinin bir adimi.
void storage_clear_step(void)
{
   log_clr--;
   if (log_clr > 0) {
      ee_write_if_diff(EE_ADDR_LOG + log_clr * LOG_REC_SIZE - LOG_REC_SIZE,
                       0xFF);           // log_clr 10..1 -> kayit 9..0
   } else {
      log_head = 0;
      ee_write_if_diff(EE_ADDR_LOG_HEAD, 0);
   }
}

// Her ana dongu turunda cagrilir. Onceki bayt yaziliyorsa hemen doner;
// degilse en fazla bir bayt yazmaya baslar. Oncelik: ayarlar, gunluk
// silme, gunluk kaydi.
void storage_task(void)
{
   if (EECON1_WR)
      return;                    // onceki bayt hala yaziliyor: bekleme yok
   if (ee_dirty)
      storage_cfg_step();
   else if (log_clr > 0)
      storage_clear_step();
   else if (logq_n > 0)
      storage_log_step();
}

// EEPROM'a yazilacak is var mi? LOG dokumu bitmesini bekler; yazma
// surerken EEPROM okunmaz.
int8 storage_busy(void)
{
   return EECON1_WR || ee_dirty || log_clr || logq_n;
}

// LOG dokumu icin: kayit yerinin (0-9) bir bayti.
int8 storage_log_read(int8 slot, int8 b)
{
   return read_eeprom(EE_ADDR_LOG + slot * LOG_REC_SIZE + b);
}

int8 storage_log_head(void)
{
   return log_head;
}

int8 storage_get_speed(void)
{
   return ee_cfg[EE_ADDR_SPEED];
}

// Acilista bir kez (kesmeler acilmadan once). Ayar blogunu okur,
// gecersizse fabrika ayarini yukler, acilis sayacini artirir. Surus hizini
// main calisan degiskene verir (storage_get_speed).
void storage_init(void)
{
   int8 i;

   for (i = 0; i < EE_CFG_SIZE; i++)
      ee_cfg[i] = read_eeprom(i);

   if (ee_cfg[EE_ADDR_SIG] != EE_SIGNATURE ||
       ee_cfg[EE_ADDR_VER] != EE_VERSION ||
       ee_cfg[EE_ADDR_SUM] != ee_checksum()) {
      ee_load_defaults();
      g_ee_factory = 1;          // main gunluge E08 olarak yazar
   }

   // Gunlukte siradaki yazma yeri. Bos EEPROM'da 0xFF: 0'dan basla.
   log_head = read_eeprom(EE_ADDR_LOG_HEAD);
   if (log_head >= LOG_SIZE)
      log_head = 0;

   // Checksum dogru olsa da deger mantiksizsa kullanma (C6).
   if (ee_cfg[EE_ADDR_SPEED] > 100)
      storage_set_speed(DRIVE_SPEED_DEFAULT);
   if (ee_cfg[EE_ADDR_LAST] > RACK_COUNT)
      storage_set_last_rack(0);
   // Raf yukseklikleri burada denetlenmez: R komutu 150 mm'den buyuk
   // degeri (RACK_EMPTY dahil) "kayitli degil" sayar (lift.c).

   ee_set16(EE_ADDR_BOOTS, ee_get16(EE_ADDR_BOOTS) + 1);
   ee_changed();
}

// Acilis satirinin EEPROM kismi: ",EE=OK,N=12" ya da ",EE=NEW,N=1".
// printf bloklar; yalniz kurulumda cagrilir.
void storage_print_boot(void)
{
   if (g_ee_factory)
      printf(",EE=NEW");
   else
      printf(",EE=OK");
   printf(",N=%lu", ee_get16(EE_ADDR_BOOTS));
}
