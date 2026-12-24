// =====================================================================
// simulasyon.js : Bluetooth yerine geçen sahte forklift.
//
// Donanım olmadan arayüzü denemek için komutlara firmware gibi cevap verir.
// Cevap kuralları firmware/comm.c, lift.c ve system.c'den alındı.
//
// Bilerek basit bırakılanlar:
//   - Hızlanma rampası yok, çatal sabit hızla gider.
//   - Sleep (A4'te) henüz yok.
//   - Pil gerilimi ve limit kablosu elle değiştirilir (Servis'teki butonlar).
//   - LOG dökümü sırasında firmware komut işlemez; burada döküm anlıktır.
//
// Kullanım:  baslat() = enerji ver,  durdur() = enerjiyi kes,
//            yaz(metin) = Bluetooth'tan veri gönder.
// =====================================================================

const TIK_MS = 20;               // simülasyonun adımı
// Her adımda en çok 20 bayt gönderilir. Bu hem HM-10'un paket boyudur hem de
// 20 ms'de 9600 bps'nin taşıyabildiği kadardır. Sonuç: uzun satırlar bölünür,
// kısa satırlar tek pakette birleşir; gerçek modülde de böyle olacaktır.
const PAKET_BOYU = 20;

const SATIR_SINIRI = 16;         // firmware LINE_MAX
const HAREKET_SURESI_MS = 500;   // komut tekrarlanmazsa dur (deadman)
const E03_SURESI_MS = 3000;      // E03 uyarısı bu kadar görünür
const PIL_HAZIR_MS = 800;        // ilk 8 pil ölçümünün süresi

class SahteForklift {
  // paketGeldi: forkliftten telefona giden her paket için çağrılır
  constructor(paketGeldi) {
    this.paketGeldi = paketGeldi;
    this.zamanlayici = null;

    // EEPROM: enerji kesilse de korunur. Raf 3 bilerek kayıtsız (ER,4 denemek için).
    this.eeprom = { raflar: [40, 90, null], sonRaf: 1, hiz: 60, acilis: 13,
                    gunluk: [], imzaBozuk: false };
    this.fiziksel = 30;          // çatalın gerçek yüksekliği, mm (0 = limit switch)

    // Denemek için dışarıdan değiştirilen "donanım"
    this.gercekPilMv = 7900;
    this.kabloKopuk = false;     // limit switch NC: kopuk kablo "basılı" görünür
  }

  // --- Enerji ---------------------------------------------------------

  baslat() {
    // RAM: her açılışta sıfırdan
    this.alinan = "";            // telefondan gelen yarım satır
    this.gidecek = "";           // gönderilmeyi bekleyen cevaplar
    this.gecenMs = 0;            // açılıştan beri geçen süre
    this.postBitti = false;
    this.pilMv = 0;
    this.acilDurum = false;      // X kilidi
    this.e03BitisMs = 0;
    this.asansorArizasi = null;  // E01 / E02
    this.pilKritik = false;      // E05: C gelene kadar kilitli
    this.pilDusuk = false;       // E04: gerilim yükselince kalkar
    this.asansor = "IDLE";       // IDLE, HOMING, MOVING, JOG, HOLD, FAULT
    this.homingYapildi = false;
    this.sifir = 0;              // konumun ölçüldüğü nokta (homing bunu düzeltir)
    this.adimlar = [];           // yapılacak hareketler: {hedef, hiz}
    this.jogBitisMs = 0;
    this.surusVar = false;
    this.surusBitisMs = 0;
    this.rafaDon = true;         // açılıştaki homing'den sonra son rafa çık

    const e = this.eeprom;
    this.fabrika = e.imzaBozuk;
    if (this.fabrika) {          // FR: ayarlar silinir, günlük kalır
      e.raflar = [null, null, null];
      e.sonRaf = 0;
      e.hiz = 60;
      e.acilis = 0;
      e.imzaBozuk = false;
    }
    e.acilis++;
    if (this.fabrika) this.gunlugeYaz("E08");

    this.gonder(`BOOT,FW=M6,RST=POR,STA=18,PCON=00,N=${e.acilis}`);
    this.sonTik = performance.now();
    this.zamanlayici = setInterval(() => this.tik(), TIK_MS);
  }

  durdur() {
    clearInterval(this.zamanlayici);
    this.zamanlayici = null;
  }

  // --- Haberleşme -----------------------------------------------------

  // Telefondan gelen metin (comm_task). Satır '\n' ya da '\r' ile biter.
  yaz(metin) {
    for (const harf of metin) {
      if (harf !== "\n" && harf !== "\r") {
        this.alinan += harf;
        continue;
      }
      // Firmware gibi yalnız a-z büyütülür (Türkçe i/İ karışmasın)
      const satir = this.alinan.replace(/[a-z]/g, (h) => h.toUpperCase());
      this.alinan = "";
      if (satir === "") continue;                  // boş satır: cevap yok
      const sonuc = satir.length > SATIR_SINIRI ? 3 : this.calistir(satir);
      if (sonuc !== null) this.cevapla(sonuc);
    }
  }

  gonder(satir) {
    this.gidecek += satir + "\r\n";
  }

  cevapla(kod) {
    this.gonder(kod === 0 ? "OK" : `ER,${kod}`);
  }

  // Bir komutu çalıştırır. Dönüş: 0 = OK, 1-5 = ER kodu,
  // null = cevap zaten yazıldı (? ve LOG).
  calistir(satir) {
    if (satir === "?") { this.durumYaz(); return null; }
    if (satir === "X") {
      this.acilDurum = true;
      this.surusVar = false;
      this.asansoruKes();
      return 0;
    }
    if (satir === "C") return this.temizle();
    if (satir === "H") return this.homing();
    if (satir === "LX") { this.asansoruKes(); return 0; }
    if (satir === "LU") return this.jog(150);
    if (satir === "LD") return this.jog(0);
    if (satir === "LOG") { this.gunluguDok(); return null; }
    if (satir === "LOGC") { this.eeprom.gunluk = []; return 0; }
    if (satir === "FR") { this.eeprom.imzaBozuk = true; return 0; }
    if (satir === "DS") { this.surusVar = false; return 0; }
    if (/^D[FBLR]$/.test(satir)) {
      const izin = this.genelIzin();
      if (izin !== 0) return izin;
      this.surusVar = true;
      this.surusBitisMs = this.gecenMs + HAREKET_SURESI_MS;
      return 0;
    }
    if (satir[0] === "V" || satir[0] === "G") return this.degerliKomut(satir);
    if (/^[RS]\d$/.test(satir)) return this.rafKomutu(satir[0], Number(satir[1]));
    return 1;
  }

  // V<0-100> ve G<0-150>
  degerliKomut(satir) {
    const rakamlar = satir.slice(1);
    if (rakamlar !== "" && !/^\d/.test(rakamlar)) return 1;    // "VX": tanımsız
    if (!/^\d{1,3}$/.test(rakamlar)) return 2;                 // "V", "V5X", "V1000"
    const deger = Number(rakamlar);
    if (satir[0] === "V") {
      if (deger > 100) return 2;
      this.eeprom.hiz = deger;
      return 0;
    }
    if (deger > 150) return 2;
    const sonuc = this.git(deger);
    if (sonuc === 0) this.eeprom.sonRaf = 0;     // G, son hedef rafı siler
    return sonuc;
  }

  // R<n> = rafa git, S<n> = rafa kaydet
  rafKomutu(harf, n) {
    if (n < 1 || n > 3) return 2;
    const izin = this.hareketIzni();
    if (izin !== 0) return izin;
    if (harf === "S") {
      if (this.asansor !== "HOLD") return 4;     // hareket halinde kaydedilmez
      this.eeprom.raflar[n - 1] = this.konum();
      return 0;
    }
    const yukseklik = this.eeprom.raflar[n - 1];
    if (yukseklik === null) return 4;            // kaydedilmemiş raf
    const sonuc = this.git(yukseklik);
    if (sonuc === 0) this.eeprom.sonRaf = n;
    return sonuc;
  }

  durumYaz() {
    let durum = "READY";
    if (this.acilDurum) durum = "ESTOP";
    else if (this.asansor === "FAULT" || this.pilKritik) durum = "FAULT";
    else if (this.asansor === "HOMING") durum = "HOMING";
    else if (!this.homingYapildi) durum = "BOOT";
    // Birden fazla arıza varsa en ciddisi yazılır
    let ariza = "E00";
    if (this.pilDusuk) ariza = "E04";
    if (this.gecenMs < this.e03BitisMs) ariza = "E03";
    if (this.asansorArizasi) ariza = this.asansorArizasi;
    if (this.pilKritik) ariza = "E05";
    // Math.trunc: firmware'deki tamsayı bölme gibi kesirli kısmı atar
    this.gonder(`ST,${durum},${Math.trunc(this.konum())},${this.eeprom.sonRaf},${this.pilMv},${ariza}`);
  }

  // --- Arızalar -------------------------------------------------------

  // Bütün hareketler için ortak izin (firmware: fault_motion_check)
  genelIzin() {
    if (this.acilDurum) return 4;
    return this.pilKritik ? 5 : 0;
  }

  temizle() {
    if (this.pilKritik && this.pilMv < 6200) return 5;     // pil hâlâ kritik
    this.pilKritik = false;
    this.acilDurum = false;
    this.asansorArizasi = null;
    this.e03BitisMs = 0;
    if (this.asansor === "FAULT") this.asansor = "IDLE";   // yeniden homing gerekir
    return 0;
  }

  asansorArizasiVer(kod) {
    this.adimlar = [];
    this.homingYapildi = false;
    this.rafaDon = false;
    this.asansor = "FAULT";
    this.asansorArizasi = kod;
    this.gunlugeYaz(kod);
  }

  arizalariDenetle() {
    if (!this.postBitti) return;                 // ilk ölçümler dolmadı
    this.pilMv = this.gercekPilMv;
    if (!this.pilKritik && this.pilMv < 6000) {
      this.pilKritik = true;
      this.surusVar = false;
      this.asansoruKes();
      this.gunlugeYaz("E05");
    }
    if (!this.pilDusuk && this.pilMv < 6400) {
      this.pilDusuk = true;
      this.gunlugeYaz("E04");
    } else if (this.pilMv > 6600) {
      this.pilDusuk = false;
    }
    // Çatal 5 mm'nin üstündeyken limit basılı görünemez: kablo kopuk
    const izleniyor = ["MOVING", "JOG", "HOLD"].includes(this.asansor);
    if (izleniyor && this.kabloKopuk && this.konum() > 5) this.asansorArizasiVer("E01");
  }

  // --- Arıza günlüğü --------------------------------------------------

  gunlugeYaz(kod) {
    const kayit = { kod, acilis: this.eeprom.acilis, saniye: Math.floor(this.gecenMs / 1000) };
    this.eeprom.gunluk.unshift(kayit);           // en yeni başa
    this.eeprom.gunluk.splice(10);               // en çok 10 kayıt
  }

  gunluguDok() {
    this.eeprom.gunluk.forEach((k, i) =>
      this.gonder(`LG,${i + 1},${k.kod},${k.acilis},${k.saniye}`));
    this.cevapla(0);
  }

  // --- Asansör --------------------------------------------------------

  konum() {
    return this.fiziksel - this.sifir;
  }

  // Asansör hareketleri için izin (firmware: lift_check_ready)
  hareketIzni() {
    const izin = this.genelIzin();
    if (izin !== 0) return izin;
    if (this.asansor === "FAULT") return 5;
    return this.homingYapildi ? 0 : 4;
  }

  homing() {
    const izin = this.genelIzin();
    if (izin !== 0) return izin;
    if (this.asansor === "FAULT") return 5;      // önce C gerekir
    this.homingYapildi = false;
    this.sifir = this.fiziksel;  // geçici sıfır: inerken konum bu yüzden eksi görünür
    this.asansor = "HOMING";
    this.adimlar = [
      { hedef: 0, hiz: 8 },      // hızlı in, limiti bul
      { hedef: 2, hiz: 8 },      // 2 mm geri çık
      { hedef: 0, hiz: 2 },      // yavaş in
    ];
    // Limit zaten basılıysa önce 5 mm yukarı çıkılır
    if (this.fiziksel <= 0 || this.kabloKopuk) {
      this.adimlar.unshift({ hedef: this.fiziksel + 5, hiz: 8 });
    }
    return 0;
  }

  git(mm) {
    const izin = this.hareketIzni();
    if (izin !== 0) return izin;
    if (this.asansor !== "HOLD") return 4;       // başka hareket sürüyor
    this.asansor = "MOVING";
    this.adimlar = [{ hedef: mm, hiz: 15 }];
    return 0;
  }

  jog(hedef) {
    const izin = this.hareketIzni();
    if (izin !== 0) return izin;
    if (this.asansor === "MOVING") return 4;
    this.asansor = "JOG";
    this.jogBitisMs = this.gecenMs + HAREKET_SURESI_MS;
    this.adimlar = [{ hedef, hiz: 5 }];
    return 0;
  }

  // Hareketi keser. Yarım kalan homing'den sonra konum bilinmez: IDLE.
  asansoruKes() {
    this.adimlar = [];
    if (this.asansor === "HOMING") {
      this.asansor = "IDLE";
      this.rafaDon = false;
    } else if (this.asansor !== "IDLE" && this.asansor !== "FAULT") {
      this.asansor = "HOLD";
    }
  }

  // --- Zaman ----------------------------------------------------------

  tik() {
    // Gerçek geçen süre ölçülür: arka plandaki sekmede tarayıcı
    // zamanlayıcıyı seyrekleştirir, sabit 20 ms varsaymak yanlış olurdu.
    const simdi = performance.now();
    const farkMs = simdi - this.sonTik;
    this.sonTik = simdi;
    this.gecenMs += farkMs;

    if (!this.postBitti && this.gecenMs >= PIL_HAZIR_MS) this.post();
    this.zamanAsimi();
    this.arizalariDenetle();
    this.hareketEt(farkMs / 1000);
    this.paketGonder();
  }

  // Açılış testi, ardından otomatik homing
  post() {
    this.postBitti = true;
    this.arizalariDenetle();
    const ee = this.fabrika ? "NEW" : "OK";
    const limit = this.fiziksel <= 0 || this.kabloKopuk ? 1 : 0;
    const izin = this.genelIzin();
    this.gonder(`POST,EE=${ee},VB=${this.pilMv},LIM=${limit},${izin === 0 ? "OK" : "ER"}`);
    if (izin !== 0) return;
    this.gonder("AUTO,H");
    this.cevapla(this.homing());
  }

  // Hareket komutu 500 ms tekrarlanmadıysa dur ve E03 yaz
  zamanAsimi() {
    let doldu = false;
    if (this.surusVar && this.gecenMs > this.surusBitisMs) {
      this.surusVar = false;
      doldu = true;
    }
    if (this.asansor === "JOG" && this.gecenMs > this.jogBitisMs) {
      this.asansoruKes();
      doldu = true;
    }
    if (doldu) {
      this.gunlugeYaz("E03");
      this.e03BitisMs = this.gecenMs + E03_SURESI_MS;
    }
  }

  // Çatalı sıradaki hedefe doğru bir adım ilerletir
  hareketEt(saniye) {
    if (this.adimlar.length === 0) return;
    const { hedef, hiz } = this.adimlar[0];
    const kalan = hedef - this.fiziksel;
    const yol = hiz * saniye;
    if (Math.abs(kalan) > yol) {
      this.fiziksel += Math.sign(kalan) * yol;
      return;
    }
    this.fiziksel = hedef;       // hedefe vardı
    this.adimlar.shift();
    // Yukarı çıkıldı ama limit hâlâ basılı görünüyor: kablo kopuk
    if (this.asansor === "HOMING" && this.kabloKopuk) {
      this.asansorArizasiVer("E01");
      return;
    }
    if (this.adimlar.length > 0) return;

    if (this.asansor === "HOMING") this.homingBitti();
    else if (this.asansor === "MOVING") this.asansor = "HOLD";
    // JOG'da sınıra varınca durum değişmez: buton bırakılınca HOLD olur
  }

  homingBitti() {
    this.sifir = 0;
    this.homingYapildi = true;
    this.asansor = "HOLD";
    const raf = this.eeprom.sonRaf;
    if (this.rafaDon && raf !== 0) {             // enerji dönüşü (C1)
      this.gonder(`AUTO,R${raf}`);
      this.cevapla(this.rafKomutu("R", raf));
    }
    this.rafaDon = false;
  }

  paketGonder() {
    if (this.gidecek === "") return;
    const paket = this.gidecek.slice(0, PAKET_BOYU);
    this.gidecek = this.gidecek.slice(PAKET_BOYU);
    this.paketGeldi(paket);
  }
}
