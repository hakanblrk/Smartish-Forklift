// =====================================================================
// lift.c : Asansor (NEMA 17 + TMC2208, STEP/DIR/EN)
//
// Iki katman:
//  1) Hareket motoru: "su konuma, en fazla su hizla git".
//     - Timer1 kesmesi her periyotta tek bir STEP darbesi uretir.
//     - Ana dongu 10 ms'de bir hizi rampaya gore gunceller ve hazir
//       periyodu ISR'ye verir. Bolme gibi uzun hesaplar ISR'de yapilmaz.
//     - RB degisim kesmesi limit switch HIGH olunca adimlari keser.
//  2) Durum makinesi (lift_task_10ms):
//     IDLE -> homing durumlari -> HOLD <-> JOG / MOVING, her yerden FAULT.
//     FAULT -(C)-> IDLE -(H)-> homing. Ariza kodlari fault.c icinde.
//
// Yon: DIR HIGH = yukari (varsayim; gercek devrede ters ise yalniz
// lift_move_to() icindeki output_bit satiri degisir).
// Konum: adim cinsinden signed int16; 0 = home (limit switch), 7500 = 150 mm.
// =====================================================================

// Asansor durumlari. DIKKAT: CCS buyuk/kucuk harf ayirt etmez; bu
// sabitlerle ayni adda (harf buyuklugu farkli) fonksiyon/degisken olamaz.
#define LIFT_IDLE              0   // homing yapilmadi, hareket yok
#define LIFT_HOMING_RAISE      1   // basta limit basiliydi: 5 mm yukari
#define LIFT_HOMING_FAST_DOWN  2   // limiti 8 mm/s ile ara
#define LIFT_HOMING_BACKOFF    3   // limit bulundu: 2 mm yukari
#define LIFT_HOMING_SLOW_DOWN  4   // limiti 2 mm/s ile tekrar bul
#define LIFT_MOVING            5   // G ya da raf (R) hareketi
#define LIFT_JOG               6   // LU/LD basili tutma
#define LIFT_HOLD              7   // homing yapildi, yerinde duruyor
#define LIFT_FAULT             8   // E01/E02: hareket yok, surucu acik

// ---------------------------------------------------------------------
// Kesmelerle paylasilan degiskenler (B5). 16 bitlik olanlar ana dongude
// yalniz kesmeler kapaliyken okunur/yazilir (asagidaki yardimcilar).
// ---------------------------------------------------------------------
volatile signed int16 lift_pos = 0;      // adim; ISR her darbede +/-1
volatile int16 lift_steps_left = 0;      // kalan adim; ISR azaltir
volatile int16 t1_reload = 0;            // Timer1 baslangic degeri
volatile int8  lift_dir_up = 0;          // 1 = yukari
volatile int8  lift_running = 0;         // 1 = darbe uretiliyor
volatile int8  lift_limit_armed = 0;     // 1 = limit HIGH olursa dur
volatile int8  lift_limit_hit = 0;       // RB ISR kurar: limit durdurdu

// Yalniz ana dongu
int8  lift_state = LIFT_IDLE;
int8  lift_homed = 0;                    // 1 = konum gecerli
int16 lift_v = 0;                        // su anki hiz, adim/s
int16 lift_vmax = 0;                     // bu hareketin tavan hizi
int16 lift_wait = 0;                     // limit birakilma bekleme, 10 ms
int8  lift_jog_up = 0;                   // jog yonu, 1 = yukari
int8  lift_jog_deadman = 0;              // kalan jog suresi, 10 ms
int8  lift_limit_cnt = 0;                // limit HIGH ardisik olcum sayaci (E01)

// =====================================================================
// Kesmeler
// =====================================================================

// Timer1: her kesme = bir adim. Yontem (CLAUDE.md Bolum 3):
// ISR basinda STEP LOW, sonunda STEP HIGH. TMC2208 yukselen kenarda adim
// atar; LOW suresi ISR'nin kendisi kadardir (birkac us, surucunun istedigi
// en az 100 ns'den cok uzun). Boylece ISR icinde gecikme gerekmez.
#int_timer1
void timer1_isr(void)
{
   STEP_BIT = 0;
   if (lift_steps_left == 0) {           // hedefe varildi ya da durduruldu
      disable_interrupts(INT_TIMER1);
      lift_running = 0;
      return;
   }
   set_timer1(t1_reload);                // bir sonraki darbeye kalan sure
   lift_steps_left--;
   if (lift_dir_up)
      lift_pos++;
   else
      lift_pos--;
   STEP_BIT = 1;                         // yukselen kenar = bir adim
}

// RB degisim: RB4-RB7'den biri degisti. Limit HIGH ve izleniyorsa kalan
// adimlari sifirlar; bir sonraki Timer1 kesmesi hic darbe uretmeden durur.
// PORTB okumak zorunludur: okunmazsa uyumsuzluk surer ve kesme bitmez.
#int_rb
void rb_isr(void)
{
   int8 b;

   b = input_b();
   if (lift_limit_armed && bit_test(b, 4)) {    // RB4 = PIN_LIMIT
      lift_steps_left = 0;
      lift_limit_hit = 1;
   }
}

// =====================================================================
// Hareket motoru (ana dongu)
// =====================================================================

// 16 bitlik paylasilan degerleri guvenli okuma/yazma. Kesmeler yalniz
// birkac komut suresince kapali kalir.
signed int16 lift_get_pos(void)
{
   signed int16 p;
   disable_interrupts(GLOBAL);
   p = lift_pos;
   enable_interrupts(GLOBAL);
   return p;
}

void lift_set_pos(signed int16 p)
{
   disable_interrupts(GLOBAL);
   lift_pos = p;
   enable_interrupts(GLOBAL);
}

int16 lift_get_steps_left(void)
{
   int16 s;
   disable_interrupts(GLOBAL);
   s = lift_steps_left;
   enable_interrupts(GLOBAL);
   return s;
}

// Hizi Timer1 periyoduna cevirir. 32 bit bolme burada, ana dongude.
// Timer1 yukari sayar ve 0xFFFF -> 0 tasmasinda kesme verir; sayaci
// (65536 - N) ile baslatmak N sayim sonra kesme demektir. 16 bitte
// "0 - N" islemi tam olarak 65536 - N verir.
void lift_set_speed(int16 v)
{
   int16 ticks;

   ticks = (int16)(T1_TICKS_PER_S / (int32)v);
   disable_interrupts(GLOBAL);
   t1_reload = 0 - ticks;
   enable_interrupts(GLOBAL);
}

// Su anki hizla, ivme LIFT_ACCEL iken durmak icin gereken adim:
// v^2 / (2a). Ornek: 750^2 / 4000 = 140 adim (2.8 mm).
int16 lift_stop_distance(void)
{
   return (int16)(((int32)lift_v * lift_v) / (2 * (int32)LIFT_ACCEL));
}

// Hareketi baslatir. Yalniz motor dururken cagrilir.
// arm_limit: 1 ise limit HIGH olunca RB kesmesi hareketi keser.
void lift_move_to(signed int16 target, int16 vmax, int8 arm_limit)
{
   signed int16 pos;
   int16 steps;
   int8 up;

   pos = lift_get_pos();
   if (target > pos) {
      steps = target - pos;
      up = 1;
   } else {
      steps = pos - target;
      up = 0;
   }
   if (steps == 0)
      return;

   lift_vmax = vmax;
   lift_v = LIFT_V_MIN;                  // rampanin tabanindan kalk
   if (lift_v > vmax)
      lift_v = vmax;
   lift_set_speed(lift_v);

   output_bit(PIN_DIR, up);              // yon, ilk darbeden once
   lift_dir_up = up;
   lift_limit_hit = 0;
   lift_limit_armed = arm_limit;

   disable_interrupts(GLOBAL);
   lift_steps_left = steps;
   lift_running = 1;
   set_timer1(t1_reload);                // ilk darbe bir periyot sonra
   clear_interrupt(INT_TIMER1);
   enable_interrupts(INT_TIMER1);
   enable_interrupts(GLOBAL);
}

// Yavaslayarak dur: kalan adim, durma mesafesine indirilir. Rampa
// (lift_ramp_10ms) kalan adim azaldikca hizi dusurur.
void lift_stop_soft(void)
{
   int16 d;

   d = lift_stop_distance();
   disable_interrupts(GLOBAL);
   if (lift_steps_left > d)
      lift_steps_left = d;
   enable_interrupts(GLOBAL);
}

// Hemen dur: darbe uretimi o anda kesilir (ariza, acil durdurma).
void lift_stop_now(void)
{
   disable_interrupts(INT_TIMER1);
   lift_steps_left = 0;
   lift_running = 0;
   lift_limit_armed = 0;
   STEP_BIT = 0;
}

// Rampa: her 10 ms. Kalan yol durma mesafesine indiyse yavasla, yoksa
// tavan hiza kadar hizlan. Hiz her adimda LIFT_ACCEL_10MS degisir.
void lift_ramp_10ms(void)
{
   if (!lift_running)
      return;

   if (lift_get_steps_left() <= lift_stop_distance()) {
      if (lift_v > LIFT_V_MIN + LIFT_ACCEL_10MS)
         lift_v -= LIFT_ACCEL_10MS;
      else
         lift_v = LIFT_V_MIN;
   } else if (lift_v < lift_vmax) {
      lift_v += LIFT_ACCEL_10MS;
   }
   if (lift_v > lift_vmax)               // tavan hiz V_MIN'den dusukse
      lift_v = lift_vmax;                // (ornek: 2 mm/s yaklasma)
   lift_set_speed(lift_v);
}

// =====================================================================
// Durum makinesi
// =====================================================================

// Arizaya gec: hareket hemen durur, surucu ACIK kalir (catal kendi
// agirligiyla kaymasin). Konuma artik guvenilmez: homing gerekir.
void lift_enter_fault(int8 code)
{
   lift_stop_now();
   lift_homed = 0;
   lift_state = LIFT_FAULT;
   fault_raise(code);                    // gunluk, bip, ? satiri
}

int8 lift_is_homing(void)
{
   return (lift_state >= LIFT_HOMING_RAISE &&
           lift_state <= LIFT_HOMING_SLOW_DOWN);
}

// Acil durdurma / pil kritik: hareketi hemen kes (rampasiz). Homing
// yarim kaldiysa konum gecersiz: IDLE (yeni H gerekir). G, raf ya da jog
// ise konum gecerli kalir: HOLD. Surucu acik kalir, catal kaymaz.
void lift_halt(void)
{
   if (lift_is_homing()) {
      lift_stop_now();
      lift_state = LIFT_IDLE;
   } else if (lift_state == LIFT_MOVING || lift_state == LIFT_JOG) {
      lift_stop_now();
      lift_state = LIFT_HOLD;
   }
}

// Hizli inis: bulundugu yerden en fazla LIFT_SEARCH_STEPS asagi.
void lift_start_fast_down(void)
{
   lift_state = LIFT_HOMING_FAST_DOWN;
   lift_move_to(lift_get_pos() - LIFT_SEARCH_STEPS, LIFT_V_HOME_FAST, TRUE);
}

void lift_task_10ms(void)
{
   int8 limit;

   limit = input(PIN_LIMIT);             // 1 = basili ya da kablo kopuk
   lift_ramp_10ms();

   // Acil durdurma ya da pil kritik: hareket varsa hemen kes.
   if (fault_motion_check() != ER_NONE)
      lift_halt();

   // Kablo izleme (homing yapilmis durumlarda): catal 5 mm ustundeyken
   // limit iki ardisik olcumde (20 ms) HIGH ise E01. Tek olcum gurultuyle
   // tetiklenmesin. RB kesmesi yalniz DEGISIMI yakalar; hareket basinda
   // limit zaten HIGH ise (kablo onceden kopmus) kesme gelmez. Bu yuzden
   // seviye hareket sirasinda da burada denetlenir.
   if (lift_state == LIFT_MOVING || lift_state == LIFT_JOG ||
       lift_state == LIFT_HOLD) {
      if (limit && lift_get_pos() > LIFT_E01_MIN_STEPS) {
         if (++lift_limit_cnt >= 2)
            lift_enter_fault(FAULT_E01);   // durum FAULT: switch atlanir
      } else {
         lift_limit_cnt = 0;
      }
   }

   switch (lift_state) {

   case LIFT_IDLE:                       // homing komutu bekleniyor
   case LIFT_FAULT:                      // H ile yeniden denenir
      break;

   // Yukari cik, sonra limitin birakilmasini bekle. Birakilirsa sonraki
   // adima gec; LIFT_RELEASE_WAIT_10MS icinde birakilmazsa kablo kopuk.
   case LIFT_HOMING_RAISE:
   case LIFT_HOMING_BACKOFF:
      if (lift_running)
         break;
      if (!limit) {
         if (lift_state == LIFT_HOMING_RAISE) {
            lift_start_fast_down();
         } else {
            lift_state = LIFT_HOMING_SLOW_DOWN;
            lift_move_to(lift_get_pos() - LIFT_SLOW_SEARCH_STEPS,
                         LIFT_V_HOME_SLOW, TRUE);
         }
      } else if (lift_wait > 0) {
         lift_wait--;
      } else {
         lift_enter_fault(FAULT_E01);
      }
      break;

   // Asagi in; limit gelince RB kesmesi durdurur. Limit gelmeden yol
   // biterse limit bulunamamistir: E02.
   case LIFT_HOMING_FAST_DOWN:
      if (lift_running)
         break;
      if (lift_limit_hit) {
         lift_state = LIFT_HOMING_BACKOFF;
         lift_wait = LIFT_RELEASE_WAIT_10MS;
         lift_move_to(lift_get_pos() + LIFT_BACKOFF_STEPS,
                      LIFT_V_HOME_FAST, FALSE);
      } else {
         lift_enter_fault(FAULT_E02);
      }
      break;

   case LIFT_HOMING_SLOW_DOWN:
      if (lift_running)
         break;
      if (lift_limit_hit) {
         lift_set_pos(0);                // sifir noktasi burasi
         lift_homed = 1;
         lift_state = LIFT_HOLD;
      } else {
         lift_enter_fault(FAULT_E02);
      }
      break;

   // Normal hareket: limit HIGH olursa RB kesmesi durdurur. 5 mm'nin
   // ustunde ve limit hala HIGH ise kablo kopuk ya da kayma: E01.
   // Altindaysa catal home'a degmistir; sadece durulur.
   case LIFT_MOVING:
   case LIFT_JOG:
      if (lift_limit_hit) {
         if (lift_running)
            break;
         if (limit && lift_get_pos() > LIFT_E01_MIN_STEPS)
            lift_enter_fault(FAULT_E01);
         else
            lift_state = LIFT_HOLD;
         break;
      }
      if (lift_state == LIFT_MOVING) {
         if (!lift_running)
            lift_state = LIFT_HOLD;
         break;
      }
      // JOG: deadman dolarsa ya da yon degistiyse yavaslayip dur;
      // durunca istek hala varsa (yeni yone) yeniden kalk.
      // Sure tekrar komutu gelmeden dolarsa baglanti kopmus demektir
      // (uygulama birakinca LX gonderir; LX sureyi dogrudan sifirlar).
      if (lift_jog_deadman > 0) {
         lift_jog_deadman--;
         if (lift_jog_deadman == 0)
            fault_raise(FAULT_E03);
      }
      if (lift_running) {
         if (lift_jog_deadman == 0 || lift_dir_up != lift_jog_up)
            lift_stop_soft();
      } else if (lift_jog_deadman > 0) {
         if (lift_jog_up)
            lift_move_to(LIFT_MAX_STEPS, LIFT_V_JOG, TRUE);
         else
            lift_move_to(0, LIFT_V_JOG, TRUE);
      } else {
         lift_state = LIFT_HOLD;
      }
      break;

   case LIFT_HOLD:                       // kablo izleme yukarida
      break;
   }

   // Sari LED: homing ya da asansor hareketi (diger LED'ler ui.c'de)
   output_bit(PIN_LED_Y, lift_is_homing() || lift_running);
}

// =====================================================================
// Komutlar (comm.c cagirir). Donus degeri cevap kodudur.
// =====================================================================

// H: homing. Arizadan (E01/E02) sonra once C gerekir: ariza nedeni
// gorulmeden catal yeniden hareket etmesin.
int8 lift_cmd_home(void)
{
   int8 r;

   r = fault_motion_check();
   if (r != ER_NONE)
      return r;
   if (lift_state == LIFT_FAULT)

      return ER_FAULT;
   lift_stop_now();
   output_low(PIN_STEP_EN);              // surucu aktif (tork var)
   lift_homed = 0;
   lift_limit_cnt = 0;
   lift_set_pos(0);                      // gecici sifir: bagil hareket icin

   if (input(PIN_LIMIT)) {               // zaten basili (ya da kopuk)
      lift_state = LIFT_HOMING_RAISE;
      lift_wait = LIFT_RELEASE_WAIT_10MS;
      lift_move_to(LIFT_RAISE_STEPS, LIFT_V_HOME_FAST, FALSE);
   } else {
      lift_start_fast_down();
   }
   return ER_NONE;
}

// Hareket komutlari icin ortak izin kontrolu.
int8 lift_check_ready(void)
{
   int8 r;

   r = fault_motion_check();             // acil durdurma, pil kritik
   if (r != ER_NONE)
      return r;
   if (lift_state == LIFT_FAULT)

      return ER_FAULT;
   if (!lift_homed)
      return ER_DENIED;                  // once homing
   return ER_NONE;
}

// LU / LD: jog. HOLD ya da JOG'dayken kabul edilir; tekrarlandikca
// deadman yenilenir. Hareketi lift_task_10ms baslatir.
int8 lift_cmd_jog(int8 up)
{
   int8 r;

   r = lift_check_ready();
   if (r != ER_NONE)
      return r;
   if (lift_state != LIFT_HOLD && lift_state != LIFT_JOG)
      return ER_DENIED;                  // G hareketi suruyor
   // HOLD'da motor durmus: limit bayragi bitmis bir harekete aittir
   // (or. homing sonu). Temizlenmezse task jog'u baslamadan HOLD'a dondurur.
   if (lift_state == LIFT_HOLD)
      lift_limit_hit = 0;
   lift_jog_up = up;
   lift_jog_deadman = LIFT_JOG_DEADMAN_10MS;
   lift_state = LIFT_JOG;
   return ER_NONE;
}

// G ve R'nin ortak kismi: catal duruyorsa hedefe 15 mm/s ile git.
// target: adim, 0-7500 (cagiran denetler).
int8 lift_start_move(int16 target)
{
   int8 r;

   r = lift_check_ready();
   if (r != ER_NONE)
      return r;
   if (lift_state != LIFT_HOLD)
      return ER_DENIED;                  // jog ya da baska hareket var
   lift_state = LIFT_MOVING;
   lift_move_to((signed int16)target, LIFT_V_NORMAL, TRUE);
   return ER_NONE;
}

// G<mm>: verilen yukseklige git. mm araligi (0-150) comm.c'de denetlenir.
// Son hedef raf 0 olur: enerji donunce catal kayitli olmayan bir
// yukseklige degil, home'da kalir.
int8 lift_cmd_goto(int16 mm)
{
   int8 r;

   r = lift_start_move(mm * LIFT_STEPS_PER_MM);
   if (r == ER_NONE)
      storage_set_last_rack(0);
   return r;
}

// R<n>: kayitli rafa git. Raf kaydedilmemisse (RACK_EMPTY) ya da kayit
// 150 mm'den buyukse (bozuk deger) ER,4. Kabul edilince son hedef raf
// EEPROM'a yazilir: enerji donunce catal bu rafa geri cikar (M6).
int8 lift_cmd_rack_go(int8 n)
{
   int16 target;
   int8 r;

   r = lift_check_ready();
   if (r != ER_NONE)
      return r;
   target = storage_get_rack(n);
   if (target > LIFT_MAX_STEPS)
      return ER_DENIED;                  // raf kaydedilmemis
   r = lift_start_move(target);
   if (r == ER_NONE)
      storage_set_last_rack(n);
   return r;
}

// S<n>: catalin su anki yuksekligini rafa kaydet. Yalniz catal homing
// yapilmis ve duruyorken: hareket halindeki konum anlamli bir kayit olmaz.
int8 lift_cmd_rack_save(int8 n)
{
   signed int16 pos;
   int8 r;

   r = lift_check_ready();
   if (r != ER_NONE)
      return r;
   if (lift_state != LIFT_HOLD)
      return ER_DENIED;
   pos = lift_get_pos();
   if (pos < 0 || pos > LIFT_MAX_STEPS)
      return ER_DENIED;                  // olmamali; yine de kayda gecmesin
   storage_set_rack(n, (int16)pos);
   return ER_NONE;
}

// LX: dur. Hareket varsa yavaslayarak durur; homing suruyorsa homing
// iptal olur (konum gecersiz kalir).
int8 lift_cmd_stop(void)
{
   if (lift_is_homing()) {
      lift_stop_now();
      lift_state = LIFT_IDLE;
   } else if (lift_state == LIFT_JOG) {
      lift_jog_deadman = 0;              // task yavaslatip HOLD'a gecer
   } else if (lift_state == LIFT_MOVING) {
      lift_stop_soft();                  // durunca task HOLD'a gecer
   }
   return ER_NONE;
}

// C: asansor arizasi temizlendi (fault_clear basarili). Konum hala
// gecersiz: IDLE, yani yeni bir H gerekir.
void lift_clear_fault(void)
{
   if (lift_state == LIFT_FAULT)
      lift_state = LIFT_IDLE;
}

// Sleep oncesi (system.c): surucuyu kapat (EN HIGH), akim ve isinma
// biter. Tork da kalkar; catal home'da (alt dayanakta) oldugu icin
// dusemez, ama motor bir iki adim kayabilir: konum artik kesin degil,
// uyaninca homing yapilir.
void lift_sleep_prepare(void)
{
   lift_stop_now();
   output_high(PIN_STEP_EN);
   lift_homed = 0;
   lift_state = LIFT_IDLE;
}

// =====================================================================
// Kurulum
// =====================================================================

// Timer1 surekli sayar; kesmesi yalniz hareket varken acik. Surucu
// kapali baslar (EN HIGH, io_init'te): homing komutuyla acilir.
void lift_init(void)
{
   setup_timer_1(T1_INTERNAL | T1_DIV_BY_8);
   disable_interrupts(INT_TIMER1);
   lift_state = LIFT_IDLE;

   input_b();                            // RB uyumsuzlugunu temizle
   clear_interrupt(INT_RB);
   enable_interrupts(INT_RB);
}
