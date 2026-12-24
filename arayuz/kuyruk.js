// =====================================================================
// kuyruk.js : Forklifte giden bütün komutların geçtiği tek sıra.
//
// Neden gerekli: BLE'de bir yazma bitmeden diğeri başlayamaz ve HM-10 her
// yazmayı onayladığı için bu biraz zaman alır. Komutlar burada bekler.
// Güvenlik için iki kural var:
//   - Aynı hareket komutu sırada zaten varsa ikincisi eklenmez. Birikseydi
//     buton bırakıldıktan sonra araç sıradakiler bitene kadar giderdi.
//   - Durdurma komutları sıranın önüne geçer.
// =====================================================================

// Sürekli yinelenen komutlar: sırada bir tanesi yeter
const YINELENEN = ["DF", "DB", "DL", "DR", "LU", "LD", "?"];

class KomutKuyrugu {
  // yaz(is):     bir komutu gerçekten gönderir, bitince çözülen bir söz döner
  // hataOldu(hata, komut): gönderme başarısız oldu
  constructor(yaz, hataOldu) {
    this.yaz = yaz;
    this.hataOldu = hataOldu;
    this.bekleyen = [];          // {komut, sessiz}; sessiz = terminale yazma
    this.calisiyor = false;
  }

  // Sıranın sonuna ekler. Zaten bekliyorsa eklemez ve false döner.
  ekle(komut, sessiz = false) {
    const varMi = this.bekleyen.some((is) => is.komut === komut);
    if (YINELENEN.includes(komut) && varMi) return false;
    this.bekleyen.push({ komut, sessiz });
    this.gonder();
    return true;
  }

  // Sıranın önüne koyar (DS, LX, X). Önünde yalnız bekleyen bir X kalabilir:
  // acil durdurmayı hiçbir komut geciktiremez.
  oneAl(komut, sessiz = false) {
    const xBekliyor = this.bekleyen.length > 0 && this.bekleyen[0].komut === "X";
    this.bekleyen.splice(xBekliyor ? 1 : 0, 0, { komut, sessiz });
    this.gonder();
  }

  sil(komutlar) {
    this.bekleyen = this.bekleyen.filter((is) => !komutlar.includes(is.komut));
  }

  bosalt() {
    this.bekleyen = [];
  }

  async gonder() {
    if (this.calisiyor) return;  // zaten çalışan döngü yenileri de gönderecek
    this.calisiyor = true;
    while (this.bekleyen.length > 0) {
      const is = this.bekleyen.shift();
      try {
        await this.yaz(is);      // bitmeden sonrakine geçme
      } catch (hata) {
        this.bosalt();           // eski hareket komutları sonradan gitmesin
        this.hataOldu(hata, is.komut);
      }
    }
    this.calisiyor = false;
  }
}
