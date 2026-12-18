// =====================================================================
// comm.c : Bluetooth (USART) haberlesmesi
//
//  Alma  : RDA kesmesi gelen her bayti RX halka tamponuna yazar.
//  Gonder: Cevaplar TX halka tamponuna yazilir; TBE kesmesi ("gonderme
//          yazmaci bos") her geldiginde tampondan bir bayt gonderir.
//          Boylece ana dongu 9600 bps'yi (~1 ms/karakter) hic beklemez.
//  Satir : Ana dongu RX tamponundan karakterleri alir, satiri toplar,
//          satir bitince ayristirir ve cevabi TX tamponuna yazar.
//
// HALKA TAMPON (ikisi de ayni mantik):
//   head = yazanin siradaki yeri, tail = okuyanin siradaki yeri.
//   head == tail          -> tampon bos
//   (head + 1) == tail    -> tampon dolu (bir yer bilerek bos birakilir,
//                            yoksa "dolu" ile "bos" ayirt edilemez)
//   Boyut 2'nin kuvveti oldugu icin basa donme "& (BOYUT-1)" ile yapilir:
//   31 + 1 = 32 -> 32 & 31 = 0.
//   head'i yalniz yazan, tail'i yalniz okuyan degistirir ve ikisi de 8 bit
//   (tek komutta okunur). Bu yuzden kesme kapatmaya gerek yoktur.
// =====================================================================

// ---------------------------------------------------------------------
// RX halka tamponu (yazan: RDA ISR, okuyan: ana dongu)
// ---------------------------------------------------------------------
volatile int8 rx_buf[RX_BUF_SIZE];
volatile int8 rx_head = 0;
volatile int8 rx_tail = 0;
volatile int8 g_rx_lost = 0;     // kaybolan bayt sayisi (tampon dolu/OERR);
                                 // 255'te durur, basa donup sifir gorunmez

// ---------------------------------------------------------------------
// TX halka tamponu (yazan: ana dongu, okuyan: TBE ISR)
// ---------------------------------------------------------------------
volatile int8 tx_buf[TX_BUF_SIZE];
volatile int8 tx_head = 0;
volatile int8 tx_tail = 0;

// ---------------------------------------------------------------------
// Satir toplama (yalniz ana dongu kullanir)
// ---------------------------------------------------------------------
char  line[LINE_MAX + 1];        // +1: sona konan 0 (dizgi sonu) icin
int8  line_len = 0;
int1  line_too_long = FALSE;     // satir 16'yi astiysa sonuna kadar yut

// =====================================================================
// Kesmeler
// =====================================================================

// RDA: alma yazmacinda bayt var. Yalniz tampona yazar, ayristirmaz (B4).
// getc() yerine RCREG dogrudan okunur: hata bitleri burada elle
// yonetilir ve ISR icinde CCS'nin bekleyen fonksiyonu cagrilmaz.
#int_rda
void rda_isr(void)
{
   int8 c, next;
   int1 framing_err;

   framing_err = RCSTA_FERR;     // FERR, RCREG okunmadan ONCE okunmali
   c = REG_RCREG;                // okumak RCIF bayragini temizler

   // OERR: ana yazmac tasarsa USART yeni bayt almayi DURDURUR. Temizlemenin
   // tek yolu alicinin kapatilip acilmasidir; yapilmazsa haberlesme
   // kalici olarak kilitlenir (C6).
   if (RCSTA_OERR) {
      RCSTA_CREN = 0;
      RCSTA_CREN = 1;
      if (g_rx_lost < 255) g_rx_lost++;
   }

   if (framing_err)
      return;                    // bozuk bayt (gurultu, hiz uyusmazligi): at

   next = (rx_head + 1) & (RX_BUF_SIZE - 1);
   if (next != rx_tail) {
      rx_buf[rx_head] = c;
      rx_head = next;
   } else {
      if (g_rx_lost < 255) g_rx_lost++;   // tampon dolu: bayt kaybedildi
   }
}

// TBE: gonderme yazmaci bos, yeni bayt yazilabilir.
#int_tbe
void tbe_isr(void)
{
   if (tx_tail != tx_head) {
      REG_TXREG = tx_buf[tx_tail];
      tx_tail = (tx_tail + 1) & (TX_BUF_SIZE - 1);
   } else {
      // Gonderilecek bir sey yok. TXIF bayragi yazmac bos oldugu surece
      // 1 kalir; kesme kapatilmazsa ISR durmadan tekrar tekrar calisir.
      disable_interrupts(INT_TBE);
   }
}

// =====================================================================
// Gonderme tarafi (ana dongu)
// =====================================================================

// TX tamponunda kac bayt bos yer var.
int8 comm_tx_free(void)
{
   return (tx_tail - tx_head - 1) & (TX_BUF_SIZE - 1);
}

// Bir karakteri TX tamponuna koyar. printf(comm_putc, ...) seklinde
// kullanilir: CCS printf'i bicimlendirir, her karakteri bu fonksiyona verir.
// Siralama onemli: once bayt yazilir, sonra head ilerler, en son kesme
// acilir. ISR araya girerse ya bu bayti gorur ya da hic gormez; yarim
// yazilmis bir bayti asla gondermez.
void comm_putc(char c)
{
   int8 next;

   next = (tx_head + 1) & (TX_BUF_SIZE - 1);
   if (next == tx_tail)
      return;                    // dolu: olmamali, comm_task yer ayirir
   tx_buf[tx_head] = c;
   tx_head = next;
   enable_interrupts(INT_TBE);
}

// "OK" ya da "ER,<n>" cevabi.
void comm_reply(int8 code)
{
   if (code == ER_NONE)
      printf(comm_putc, "OK\r\n");
   else
      printf(comm_putc, "ER,%u\r\n", code);
}

// =====================================================================
// Komutlar
// =====================================================================

// "?" : durum satiri  ST,<durum>,<poz_mm>,<hedef_raf>,<vbat_mV>,<ariza>
// Durum: homing yapilmadiysa BOOT, homing suruyorsa HOMING, ariza varsa
// FAULT, aksi halde READY. Hedef raf EEPROM kopyasindan; pil (M5) simdilik 0.
void cmd_status(void)
{
   printf(comm_putc, "ST,");
   if (lift_state == LIFT_FAULT)
      printf(comm_putc, "FAULT");
   else if (lift_is_homing())
      printf(comm_putc, "HOMING");
   else if (!lift_homed)
      printf(comm_putc, "BOOT");
   else
      printf(comm_putc, "READY");
   printf(comm_putc, ",%ld,%u,0,E%02u\r\n",
          lift_get_pos() / LIFT_STEPS_PER_MM, storage_get_last_rack(),
          lift_fault_code);
}

// Komut harfinden sonraki sayiyi (line[1..]) okur; V ve G kullanir.
// Basariliysa ER_NONE doner ve sayi cmd_value'ya yazilir.
// Harften sonra rakam yoksa bu o komut degildir (ER,1). Rakam varsa ama
// deger kotuyse (bos, 3 haneden uzun, harf karisik, ustten buyuk) aralik
// disidir (ER,2).
int16 cmd_value;

int8 parse_value(int16 max)
{
   int8 i;

   if (line_len == 1)
      return ER_RANGE;                       // "V" tek basina: deger yok
   if (line[1] < '0' || line[1] > '9')
      return ER_UNKNOWN;                     // "VX" gibi: tanimsiz
   if (line_len > 4)
      return ER_RANGE;                       // "V1000" ve uzunu

   cmd_value = 0;                            // 16 bit: 999 bile tasmaz
   for (i = 1; i < line_len; i++) {
      if (line[i] < '0' || line[i] > '9')
         return ER_RANGE;                    // "V5X" gibi
      cmd_value = cmd_value * 10 + (line[i] - '0');
   }
   if (cmd_value > max)
      return ER_RANGE;
   return ER_NONE;
}

// "V<0-100>" : surus hizi %. Deger degistiyse EEPROM'a da yazilir.
int8 cmd_speed(void)
{
   int8 r;

   r = parse_value(100);
   if (r != ER_NONE)
      return r;
   g_drive_speed = (int8)cmd_value;
   storage_set_speed(g_drive_speed);
   return ER_NONE;
}

// "G<0-150>" : catali verilen mm yukseklige gotur.
int8 cmd_goto(void)
{
   int8 r;

   r = parse_value(LIFT_MAX_MM);
   if (r != ER_NONE)
      return r;
   return lift_cmd_goto(cmd_value);
}

// "R1-R3" (rafa git) ve "S1-S3" (rafa kaydet). Numara burada, izinler
// (homing, hareket, kayitli raf) lift.c'de denetlenir.
int8 cmd_rack(void)
{
   int8 n;

   if (line_len != 2 || line[1] < '0' || line[1] > '9')
      return ER_UNKNOWN;
   if (line[1] < '1' || line[1] > '3')
      return ER_RANGE;                       // "R0", "R4" ...
   n = line[1] - '0';
   if (line[0] == 'R')
      return lift_cmd_rack_go(n);
   return lift_cmd_rack_save(n);
}

// "DF" "DB" "DL" "DR" : hareket (tekrarlanir, deadman'i yeniler)
// "DS"                : hemen dur
int8 cmd_drive(void)
{
   if (line_len != 2)
      return ER_UNKNOWN;
   switch (line[1]) {
      case 'F': drive_command(DRV_FWD);   return ER_NONE;
      case 'B': drive_command(DRV_BACK);  return ER_NONE;
      case 'L': drive_command(DRV_LEFT);  return ER_NONE;
      case 'R': drive_command(DRV_RIGHT); return ER_NONE;
      case 'S': drive_stop();             return ER_NONE;
   }
   return ER_UNKNOWN;
}

// "LU" "LD" : asansor jog (tekrarlanir), "LX" : asansoru durdur
// "LOG" "LOGC" : ariza gunlugu (M5)
int8 cmd_lift(void)
{
   if (line_len == 2) {
      switch (line[1]) {
         case 'U': return lift_cmd_jog(1);
         case 'D': return lift_cmd_jog(0);
         case 'X': return lift_cmd_stop();
      }
      return ER_UNKNOWN;
   }
   if (line_len >= 3 && line_len <= 4 &&
       line[1] == 'O' && line[2] == 'G' &&
       (line_len == 3 || line[3] == 'C'))
      return ER_DENIED;
   return ER_UNKNOWN;
}

// Toplanan satiri yorumlar ve cevabi doner. Once ilk harfe, sonra
// uzunluga ve geri kalan harflere bakilir (iki seviyeli secim).
// Henuz yazilmamis islevler ER_DENIED ("su an izin yok") doner.
int8 comm_execute(void)
{
   switch (line[0]) {
      case '?':
         if (line_len != 1) return ER_UNKNOWN;
         cmd_status();
         return ER_SILENT;                   // cevap zaten yazildi

      case 'V':
         return cmd_speed();

      case 'G':                              // asansor: mm yukseklige git
         return cmd_goto();

      case 'R':
      case 'S':
         return cmd_rack();

      case 'D':                              // surus (drive.c)
         return cmd_drive();

      case 'L':                              // asansor jog/dur, gunluk
         return cmd_lift();

      case 'H':                              // homing (lift.c)
         if (line_len != 1) return ER_UNKNOWN;
         return lift_cmd_home();

      case 'X':                              // acil durdurma (M5)
      case 'C':                              // ariza temizle (M5)
         if (line_len != 1) return ER_UNKNOWN;
         return ER_DENIED;

      case 'F':                              // FR: imzayi boz (storage.c)
         if (line_len != 2 || line[1] != 'R') return ER_UNKNOWN;
         storage_factory_request();
         return ER_NONE;
   }
   return ER_UNKNOWN;
}

// =====================================================================
// Gorev ve kurulum
// =====================================================================

// Her ana dongu turunda cagrilir. RX tamponundaki karakterleri satira
// ekler, satir bitince komutu calistirir. Bloklamaz.
//
// Akis kontrolu: TX tamponunda en uzun cevaba yetecek yer yoksa yeni
// karakter alinmaz; karakterler RX tamponunda bir sonraki turu bekler.
// Boylece comm_putc hicbir zaman beklemek ya da cevap kirpmak zorunda
// kalmaz.
void comm_task(void)
{
   int8 c;
   int8 result;

   while (rx_tail != rx_head && comm_tx_free() >= TX_RESERVE) {
      c = rx_buf[rx_tail];
      rx_tail = (rx_tail + 1) & (RX_BUF_SIZE - 1);

      // Satir sonu: hem '\n' hem '\r' kabul edilir. Telefon "\r\n"
      // gonderirse '\r' satiri bitirir, ardindan gelen '\n' bos satir
      // olur ve sessizce yok sayilir. Proteus terminali Enter'da yalniz
      // '\r' gonderir; o da boylece calisir.
      if (c == '\n' || c == '\r') {
         if (line_too_long) {
            comm_reply(ER_TOOLONG);
         } else if (line_len > 0) {
            line[line_len] = 0;
            result = comm_execute();
            if (result != ER_SILENT)
               comm_reply(result);
         }
         // bos satir: cevap yok
         line_len = 0;
         line_too_long = FALSE;
         continue;
      }

      if (line_len < LINE_MAX) {
         if (c >= 'a' && c <= 'z')
            c -= 32;                         // kucuk harfi buyuge cevir
         line[line_len++] = c;
      } else {
         line_too_long = TRUE;               // fazlasi saklanmaz, satir sonu beklenir
      }
   }
}

// Alma kesmesini acar. TBE kesmesi burada acilmaz: gonderilecek bayt
// geldiginde comm_putc acar. GIE main'de acilir.
void comm_init(void)
{
   rx_head = 0;
   rx_tail = 0;
   tx_head = 0;
   tx_tail = 0;
   line_len = 0;
   line_too_long = FALSE;
   enable_interrupts(INT_RDA);
}
