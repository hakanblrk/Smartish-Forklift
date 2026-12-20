// =====================================================================
// drive.c : Surus motorlari (L298N, 4 TT motor: sol 2 + sag 2 paralel)
//
//  Hiz    : CCP1 (RC2 -> ENA, sol) ve CCP2 (RC1 -> ENB, sag) PWM, 5 kHz.
//           Timer2 PR2=249 -> doluluk araligi 0-1000 (10 bit).
//           Ileri/geri doluluk = V x 10, yerinde donus = V x 7 (%70).
//  Yon    : IN1/IN2 sol taraf, IN3/IN4 sag taraf.
//  Durum  : STOP, FWD, BACK, LEFT, RIGHT (durum makinesi, switch ile).
//
// Kurallar:
//  1) Deadman: hareket komutu (DF/DB/DL/DR) 500 ms gelmezse durur.
//     Uygulama buton basiliyken komutu 150 ms'de bir tekrarlar; baglanti
//     koparsa tekrar gelmez ve arac kendiliginden durur.
//  2) Yumusak kalkis: doluluk her 10 ms'de en fazla DRIVE_RAMP_STEP artar.
//     Yavaslama ve durma ANINDA olur (guvenlik: dur komutu gecikmesin).
//  3) Yon degisimi: hareketten baska bir duruma gecerken motorlar once
//     50 ms serbest birakilir, sonra yeni yone sifirdan rampa ile kalkar.
//  4) Durma = serbest birakma: PWM 0 ve IN1-IN4 LOW.
// =====================================================================

#define DRV_STOP   0
#define DRV_FWD    1
#define DRV_BACK   2
#define DRV_LEFT   3
#define DRV_RIGHT  4

int8  g_drive_speed = DRIVE_SPEED_DEFAULT;  // V komutu (%); acilista storage_init EEPROM'dan yukler

int8  drv_state    = DRV_STOP;  // pinlere su an uygulanan yon
int8  drv_cmd      = DRV_STOP;  // istenen yon (son komut)
int8  drv_deadman  = 0;         // kalan sure, 10 ms birimi
int8  drv_pause    = 0;         // durmadan sonra bekleme, 10 ms birimi
int16 drv_duty     = 0;         // su anki PWM dolulugu (0-1000)

// Iki tarafin PWM dolulugunu yazar. Deger int16 olmali: CCS'de
// set_pwmX_duty() 8 bitlik degisken alirsa 8 bit kipine gecer ve
// 0-1000 araligi bozulur.
void drive_set_duty(int16 duty)
{
   set_pwm1_duty(duty);         // sol  (CCP1, RC2, ENA)
   set_pwm2_duty(duty);         // sag  (CCP2, RC1, ENB)
}

// Yon pinlerini verilen duruma gore kurar ve durumu kaydeder.
// Once PWM sifirlanir, sonra pinler degisir: yon pinleri degisirken
// motora bir an bile ters yonde guc gitmez.
void drive_apply(int8 state)
{
   drv_duty = 0;
   drive_set_duty(0);

   switch (state) {
      case DRV_FWD:             // iki taraf ileri
         output_high(PIN_IN1); output_low(PIN_IN2);
         output_high(PIN_IN3); output_low(PIN_IN4);
         break;
      case DRV_BACK:            // iki taraf geri
         output_low(PIN_IN1);  output_high(PIN_IN2);
         output_low(PIN_IN3);  output_high(PIN_IN4);
         break;
      case DRV_LEFT:            // sol geri, sag ileri -> yerinde sola
         output_low(PIN_IN1);  output_high(PIN_IN2);
         output_high(PIN_IN3); output_low(PIN_IN4);
         break;
      case DRV_RIGHT:           // sol ileri, sag geri -> yerinde saga
         output_high(PIN_IN1); output_low(PIN_IN2);
         output_low(PIN_IN3);  output_high(PIN_IN4);
         break;
      default:                  // DRV_STOP ve beklenmeyen her deger
         state = DRV_STOP;
         output_low(PIN_IN1);  output_low(PIN_IN2);
         output_low(PIN_IN3);  output_low(PIN_IN4);
         break;
   }
   drv_state = state;
}

// Hemen durdurur (DS ve X komutlari).
// Bekleme suresi kurulur ki hemen ardindan gelen hareket komutu motoru
// ters yone ani sekilde cevirmesin.
void drive_stop(void)
{
   drv_cmd = DRV_STOP;
   drv_deadman = 0;
   drive_apply(DRV_STOP);
   drv_pause = DRIVE_PAUSE_10MS;
}

// Hareket komutu (comm.c cagirir). Yalniz istegi ve deadman suresini
// gunceller; pinlere dokunmaz. Gecisi drive_task_10ms() yapar.
void drive_command(int8 dir)
{
   drv_cmd = dir;
   drv_deadman = DRIVE_DEADMAN_10MS;
}

// Su anki duruma gore hedef doluluk.
int16 drive_target_duty(void)
{
   switch (drv_state) {
      case DRV_FWD:
      case DRV_BACK:
         return (int16)g_drive_speed * 10;   // 100 x 10 = 1000
      case DRV_LEFT:
      case DRV_RIGHT:
         return (int16)g_drive_speed * 7;    // %70: 100 x 7 = 700
   }
   return 0;
}

// Her 10 ms'de bir ana donguden cagrilir. Bloklamaz.
void drive_task_10ms(void)
{
   int16 target;

   // 0) Acil durdurma ya da pil kritik: hareket istegi silinir; asagidaki
   //    gecis motorlari durdurur. Yeni komutu comm.c zaten reddeder.
   if (fault_motion_check() != ER_NONE)
      drv_cmd = DRV_STOP;

   // 1) Deadman: hareket istegi varken sure dolarsa istegi durdur.
   //    Uygulama buton birakilinca DS gonderir; sure ancak baglanti
   //    koparsa dolar -> E03 (uyari, gunluge yazilir).
   if (drv_cmd != DRV_STOP) {
      if (drv_deadman > 0) {
         drv_deadman--;
      } else {
         drv_cmd = DRV_STOP;
         fault_raise(FAULT_E03);
      }
   }

   // 2) Durum gecisi: istenen yon uygulanandan farkliysa.
   //    Hareket halindeysek once dur ve bekle; duruyorsak ve bekleme
   //    bittiyse yeni yone gec.
   if (drv_cmd != drv_state) {
      if (drv_state != DRV_STOP) {
         drive_apply(DRV_STOP);
         drv_pause = DRIVE_PAUSE_10MS;
      } else if (drv_pause == 0) {
         drive_apply(drv_cmd);
      }
   }
   if (drv_pause > 0)
      drv_pause--;

   // 3) Rampa: hedefe yukari dogru adim adim, asagi dogru hemen.
   target = drive_target_duty();
   if (drv_duty < target) {
      drv_duty += DRIVE_RAMP_STEP;
      if (drv_duty > target)
         drv_duty = target;
   } else {
      drv_duty = target;
   }
   drive_set_duty(drv_duty);
}

// PWM modullerini acar, motorlari durdurur. Timer2 timebase_init()'te
// kurulu oldugu icin once o cagrilmalidir (PWM frekansi Timer2'den gelir).
void drive_init(void)
{
   setup_ccp1(CCP_PWM);
   setup_ccp2(CCP_PWM);
   drv_pause = 0;
   drive_apply(DRV_STOP);
   drv_cmd = DRV_STOP;
}
