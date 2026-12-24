// =====================================================================
// tutma.js : Basılı tutma. Buton basılıyken hareket komutunu yineler,
//            bırakılınca durdurma komutunu gönderir.
//
// Forklift 500 ms hareket komutu almazsa kendiliğinden durur (deadman).
// 150 ms'de bir yinelemek, arada bir iki komut kaybolsa da hareketi sürdürür.
//
// Sürüş ve asansör iki ayrı gruptur, aynı anda ikisi de tutulabilir. Grubun
// adı onu durduran komuttur: DS sürüşü, LX asansörü durdurur.
// =====================================================================

const TEKRAR_MS = 150;
const GRUPLAR = { DS: ["DF", "DB", "DL", "DR"], LX: ["LU", "LD"] };

class BasiliTutma {
  // bitti(kayit): bir tutma sona erdi; kayit kaç komut gittiğini taşır
  constructor(kuyruk, bitti) {
    this.kuyruk = kuyruk;
    this.bitti = bitti;
    this.tutulan = { DS: null, LX: null };
  }

  basla(grup, komut) {
    this.bitir(grup);            // aynı grupta başka yön tutuluyorsa son basılan geçerli
    this.tutulan[grup] = {
      komut, sayi: 0, sonMs: 0, enUzunAra: 0,
      zamanlayici: setInterval(() => this.kuyruk.ekle(komut, true), TEKRAR_MS),
    };
    this.kuyruk.ekle(komut, true);     // ilk komut 150 ms beklemesin
  }

  // Buton bırakıldı: yalnız bu grup gerçekten tutuluyorsa durdurur
  birak(grup) {
    if (this.tutulan[grup]) this.durdur(grup);
  }

  // Koşulsuz durdurur ("Dur" butonları)
  durdur(grup) {
    this.bitir(grup);
    this.kuyruk.oneAl(grup, true);
  }

  // Yinelemeyi keser, durdurma komutu GÖNDERMEZ. X'te ve bağlantı koptuğunda
  // kullanılır.
  bitir(grup) {
    const kayit = this.tutulan[grup];
    this.kuyruk.sil(GRUPLAR[grup]);    // sırada bekleyen hareket komutu kalmasın
    if (!kayit) return;
    clearInterval(kayit.zamanlayici);
    this.tutulan[grup] = null;
    this.bitti(kayit);
  }

  hepsiniBirak() { for (const grup in GRUPLAR) this.birak(grup); }
  hepsiniBitir() { for (const grup in GRUPLAR) this.bitir(grup); }

  biriTutuluyor() {
    return this.tutulan.DS !== null || this.tutulan.LX !== null;
  }

  // Komut modüle ulaştı. İki komut arasındaki en uzun süre ölçülür: 500 ms'ye
  // yaklaşırsa Bluetooth yetişemiyor, araç kesik kesik gider demektir.
  gonderildi(komut) {
    for (const kayit of Object.values(this.tutulan)) {
      if (!kayit || kayit.komut !== komut) continue;
      const simdi = performance.now();
      if (kayit.sayi > 0) kayit.enUzunAra = Math.max(kayit.enUzunAra, simdi - kayit.sonMs);
      kayit.sonMs = simdi;
      kayit.sayi++;
    }
  }
}

// "DF" -> "DS", "LU" -> "LX"; hareket komutu değilse undefined
function grubuBul(komut) {
  return Object.keys(GRUPLAR).find((grup) => GRUPLAR[grup].includes(komut));
}
