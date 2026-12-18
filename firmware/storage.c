// =====================================================================
// storage.c : Kalici ayarlar (veri EEPROM'u)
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

// Her ana dongu turunda cagrilir. Onceki yazma surmuyorsa, kopyayla
// EEPROM'un farkli oldugu ilk bayti bulur ve onu yazmaya baslar.
// Ayni olan baytlar yazilmaz (omur korunur). Hic fark kalmayinca biter.
void storage_task(void)
{
   int8 a;

   if (!ee_dirty)
      return;                    // yazilacak bir sey yok
   if (EECON1_WR)
      return;                    // onceki bayt hala yaziliyor: bekleme yok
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

// Acilista bir kez (kesmeler acilmadan once). Ayar blogunu okur,
// gecersizse fabrika ayarini yukler, acilis sayacini artirir ve surus
// hizini calisan degiskene verir.
void storage_init(void)
{
   int8 i;

   for (i = 0; i < EE_CFG_SIZE; i++)
      ee_cfg[i] = read_eeprom(i);

   if (ee_cfg[EE_ADDR_SIG] != EE_SIGNATURE ||
       ee_cfg[EE_ADDR_VER] != EE_VERSION ||
       ee_cfg[EE_ADDR_SUM] != ee_checksum()) {
      ee_load_defaults();
      g_ee_factory = 1;          // M5'te gunluge E08 olarak yazilacak
   }

   // Checksum dogru olsa da deger mantiksizsa kullanma (C6).
   if (ee_cfg[EE_ADDR_SPEED] > 100)
      storage_set_speed(DRIVE_SPEED_DEFAULT);
   g_drive_speed = ee_cfg[EE_ADDR_SPEED];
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
