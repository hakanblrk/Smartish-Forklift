// =====================================================================
// protokol.js : Forkliftten gelen metni satırlara ayırır ve anlamlandırır.
//
// İki parça:
//   1) SatirAyirici : parça parça gelen metni biriktirir, satır tamamlanınca
//                     haber verir.
//   2) mesajCoz     : tamamlanmış bir satırı alanlarına ayırır
//                     (ör. "ST,READY,40,2,7900,E00" -> durum, mm, raf ...).
//
// Bu dosya ekranı da Bluetooth'u da bilmez; bu yüzden tek başına test
// edilebilir (test.html). Satır biçimlerinin kaynağı: docs/PROTOCOL.md
// =====================================================================

// Forkliftin en uzun satırı (BOOT) 50 karakterden kısadır. Bu sınıra kadar
// satır sonu gelmediyse gelen şey protokol değildir (ör. yanlış baud hızı).
const EN_UZUN_SATIR = 100;

class SatirAyirici {
  // satirGeldi: her tamamlanan satır için çağrılacak fonksiyon
  constructor(satirGeldi) {
    this.satirGeldi = satirGeldi;
    this.tampon = "";            // henüz sonu gelmemiş yarım satır
  }

  // Bluetooth'tan gelen her paket buraya verilir. Paket yarım satır da,
  // birden fazla satır da taşıyabilir; satırın bittiğini yalnız '\n' söyler.
  ekle(metin) {
    for (const harf of metin) {
      if (harf === "\r") continue;     // forklift "\r\n" gönderir, '\r' gereksiz
      if (harf === "\n") {
        this.satiriBitir();
        continue;
      }
      this.tampon += harf;
      // Satır sonu hiç gelmezse tampon sonsuza kadar büyümesin.
      if (this.tampon.length >= EN_UZUN_SATIR) this.satiriBitir();
    }
  }

  satiriBitir() {
    const satir = this.tampon;
    this.tampon = "";            // önce boşalt: satirGeldi hata verse de temiz kalır
    if (satir !== "") this.satirGeldi(satir);
  }

  // Bağlantı kopunca çağrılır. Yarım kalan satır, yeni bağlantının ilk
  // satırına yapışmasın.
  temizle() {
    this.tampon = "";
  }
}

// ---------------------------------------------------------------------
// Kodların kullanıcıya gösterilecek karşılıkları
// ---------------------------------------------------------------------
const HATA_METNI = {
  1: "Tanımsız komut",
  2: "Değer aralık dışı",
  3: "Komut çok uzun",
  4: "Şu an izin yok",
  5: "Aktif arıza var",
};

const DURUM_METNI = {
  BOOT: "Homing yapılmadı",
  HOMING: "Homing yapılıyor",
  READY: "Hazır",
  FAULT: "Arıza",
  ESTOP: "Acil durdurma",
};

const ARIZA_METNI = {
  E00: "Arıza yok",
  E01: "Limit switch kablosu",
  E02: "Homing'de limit bulunamadı",
  E03: "Bağlantı koptu",
  E04: "Pil düşük",
  E05: "Pil kritik",
  E06: "Watchdog ile yeniden başlama",
  E07: "Gerilim düşmesiyle yeniden başlama",
  E08: "Fabrika ayarı yüklendi",
};

// ---------------------------------------------------------------------
// Satır çözücü. Her zaman "tur" alanı olan bir nesne döner. Kalıba tam
// uymayan satır BILINMEYEN sayılır: yarısı kaybolmuş bir ST satırından
// yanlış yükseklik ya da pil göstermek, hiç göstermemekten kötüdür.
// ---------------------------------------------------------------------
function mesajCoz(satir) {
  let p;                         // kalıbın yakaladığı parçalar: p[1], p[2] ...

  if (satir === "OK") return { tur: "OK" };
  if (satir === "SLEEP") return { tur: "SLEEP" };
  if (satir === "WAKE") return { tur: "WAKE" };

  p = satir.match(/^ER,([1-5])$/);
  if (p) return { tur: "ER", kod: Number(p[1]) };

  // ST,<durum>,<mm>,<son_raf>,<pil_mV>,<arıza>   (mm homing'de eksi olabilir)
  p = satir.match(/^ST,(BOOT|HOMING|READY|FAULT|ESTOP),(-?\d+),([0-3]),(\d+),(E0[0-8])$/);
  if (p) {
    return { tur: "ST", durum: p[1], mm: Number(p[2]), raf: Number(p[3]),
             pilMv: Number(p[4]), ariza: p[5] };
  }

  // LG,<sıra>,E<kod>,<açılış>,<saniye>
  p = satir.match(/^LG,(\d+),(E\d\d),(\d+),(\d+)$/);
  if (p) {
    return { tur: "LG", sira: Number(p[1]), ariza: p[2],
             acilis: Number(p[3]), saniye: Number(p[4]) };
  }

  // Forkliftin kendi başlattığı komutlar: AUTO,H  AUTO,R2  BTN,C  BTN,H
  p = satir.match(/^(AUTO|BTN),(H|C|R[1-3])$/);
  if (p) return { tur: p[1], komut: p[2] };

  p = satir.match(/^BOOT,FW=(\w+),RST=([A-Z?]+),STA=(\w+),PCON=(\w+),N=(\d+)$/);
  if (p) return { tur: "BOOT", surum: p[1], neden: p[2], acilis: Number(p[5]) };

  p = satir.match(/^POST,EE=(OK|NEW),VB=(\d+),LIM=([01]),(OK|ER)$/);
  if (p) {
    return { tur: "POST", eeprom: p[1], pilMv: Number(p[2]),
             limit: Number(p[3]), sonuc: p[4] };
  }

  return { tur: "BILINMEYEN" };
}

// Çözülen mesajın terminalde ham satırın yanında görünen Türkçe açıklaması.
function mesajAcikla(m) {
  switch (m.tur) {
    case "OK":    return "kabul edildi";
    case "ER":    return HATA_METNI[m.kod];
    case "ST":    return durumAcikla(m);
    case "LG":    return `${ARIZA_METNI[m.ariza] || m.ariza}, ${m.acilis}. açılış, ${m.saniye}. saniye`;
    case "AUTO":  return `forklift kendiliğinden ${m.komut} başlattı`;
    case "BTN":   return `servis butonu: ${m.komut}`;
    case "BOOT":  return `açılış no ${m.acilis}, neden ${m.neden}`;
    case "POST":  return m.sonuc === "OK" ? "açılış testi geçti" : "açılış testi kaldı, otomatik hareket yok";
    case "SLEEP": return "uykuya giriyor";
    case "WAKE":  return "uyandı";
    default:      return "tanınmayan satır";
  }
}

function durumAcikla(m) {
  return `${DURUM_METNI[m.durum]}, konum ${konumMetni(m)}, son raf ${m.raf}, pil ${pilMetni(m.pilMv)}, ${ARIZA_METNI[m.ariza]}`;
}

// Konum yalnız READY'de kesindir (homing yapılmış demektir).
function konumMetni(m) {
  return m.durum === "READY" ? `${m.mm} mm` : "bilinmiyor";
}

// Pil ortalaması dolana kadar forklift 0 gönderir; bu arıza değildir.
function pilMetni(mv) {
  return mv === 0 ? "ölçülüyor" : `${(mv / 1000).toFixed(2)} V`;
}
