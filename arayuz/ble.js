// =====================================================================
// ble.js : HM-10 ile Bluetooth (BLE) bağlantısı.
//
// HM-10, UART'ını tek bir BLE karakteristiği (FFE1) olarak gösterir:
//   FFE1'e yazılan baytlar  -> HM-10 TXD -> PIC'in RX pini
//   PIC'in gönderdiği baytlar -> HM-10 RXD -> FFE1 bildirimi (notify)
//
// Simülasyondaki SahteForklift ile aynı biçimde kullanılır: yaz(metin) ile
// gönderilir, gelen paketler paketGeldi(metin) ile alınır. Ekran kodu bu
// yüzden karşısında gerçek modül mü simülasyon mu olduğunu bilmek zorunda
// değildir.
// =====================================================================

const SERVIS_UUID = "0000ffe0-0000-1000-8000-00805f9b34fb";
const KARAKTERISTIK_UUID = "0000ffe1-0000-1000-8000-00805f9b34fb";
const BLE_PAKET_BOYU = 20;       // BLE 4.0'da bir yazmada güvenle giden en fazla bayt
const BAGLANMA_SINIRI_MS = 10000;

// İş belirtilen sürede bitmezse hata verir. Modülün enerjisi kesikse
// telefon bağlanmayı süresiz bekleyebilir; ekran takılı kalmasın.
function sureSinirla(is, ms) {
  const sure = new Promise((_, reddet) =>
    setTimeout(() => reddet(new Error("cevap gelmedi (zaman aşımı)")), ms));
  return Promise.race([is, sure]);
}

class BleBaglanti {
  // paketGeldi(metin): modülden veri geldi
  // koptu():           açık bağlantı kapandı
  // yazmaHatasi(hata): gönderme başarısız oldu
  constructor(paketGeldi, koptu, yazmaHatasi) {
    this.paketGeldi = paketGeldi;
    this.koptu = koptu;
    this.yazmaHatasi = yazmaHatasi;
    this.cihaz = null;
    this.karakteristik = null;
    this.acik = false;
    this.kuyruk = [];            // gönderilmeyi bekleyen paketler
    this.yaziyor = false;
    this.adim = "";              // hata mesajında "nerede kaldı" bilgisi
  }

  // Yalnız kullanıcı dokunuşuyla çağrılabilir (tarayıcının güvenlik kuralı).
  // tumCihazlar: modül FFE0 servisini yayınlamıyorsa listeyi süzmeden göster
  async baglan(tumCihazlar) {
    try {
      this.adim = "Cihaz seçimi";
      this.cihaz = await navigator.bluetooth.requestDevice(tumCihazlar
        ? { acceptAllDevices: true, optionalServices: [SERVIS_UUID] }
        : { filters: [{ services: [SERVIS_UUID] }] });
      this.cihaz.addEventListener("gattserverdisconnected", this.kapandi);

      this.adim = "Bağlantı";
      const sunucu = await sureSinirla(this.cihaz.gatt.connect(), BAGLANMA_SINIRI_MS);
      this.adim = "FFE0 servisi";
      const servis = await sureSinirla(sunucu.getPrimaryService(SERVIS_UUID), BAGLANMA_SINIRI_MS);
      this.adim = "FFE1 karakteristiği";
      const k = await sureSinirla(servis.getCharacteristic(KARAKTERISTIK_UUID), BAGLANMA_SINIRI_MS);
      this.adim = "Bildirim açma";
      k.addEventListener("characteristicvaluechanged", this.veriGeldi);
      await sureSinirla(k.startNotifications(), BAGLANMA_SINIRI_MS);

      this.karakteristik = k;
      this.acik = true;
    } catch (hata) {
      // Yarım kalan (ya da hâlâ denenen) bağlantıyı bırak: bağlı kalan
      // modül yeni aramada listeye çıkmaz.
      if (this.cihaz) this.cihaz.gatt.disconnect();
      throw hata;
    }
  }

  kes() {
    if (this.cihaz && this.cihaz.gatt.connected) this.cihaz.gatt.disconnect();
    this.kapandi();              // tarayıcı olayı göndermezse de durum doğru kalsın
  }

  // Ok (=>) ile yazıldı: tarayıcı çağırdığında "this" yine bu nesne olsun.
  kapandi = () => {
    if (!this.acik) return;      // aynı kopma iki kez bildirilmesin
    this.acik = false;
    this.kuyruk = [];            // eski komutlar yeni bağlantıya taşınmasın
    this.koptu();
  };

  veriGeldi = (olay) => {
    if (this.acik) this.paketGeldi(new TextDecoder().decode(olay.target.value));
  };

  // --- Gönderme -------------------------------------------------------

  // Metni kuyruğa koyar ve hemen döner. BLE'de aynı anda tek işlem
  // yapılabildiği için her yazma bu tek kuyruktan geçer.
  yaz(metin) {
    const baytlar = new TextEncoder().encode(metin);
    for (let i = 0; i < baytlar.length; i += BLE_PAKET_BOYU) {
      this.kuyruk.push(baytlar.slice(i, i + BLE_PAKET_BOYU));
    }
    this.kuyruguGonder();
  }

  async kuyruguGonder() {
    if (this.yaziyor) return;    // zaten çalışan döngü yenileri de gönderecek
    this.yaziyor = true;
    try {
      while (this.acik && this.kuyruk.length > 0) {
        await this.paketYaz(this.kuyruk.shift());   // bitmeden sonrakine geçme
      }
    } catch (hata) {
      this.kuyruk = [];
      if (this.acik) this.yazmaHatasi(hata);
    } finally {
      this.yaziyor = false;
    }
  }

  // Modülün desteklediği yazma yöntemi. "WithoutResponse" onay beklemez,
  // en hızlısıdır; klon modüller ya da tarayıcı desteklemeyebilir.
  paketYaz(baytlar) {
    const k = this.karakteristik;
    if (k.properties.writeWithoutResponse && k.writeValueWithoutResponse) {
      return k.writeValueWithoutResponse(baytlar);
    }
    if (k.properties.write && k.writeValueWithResponse) {
      return k.writeValueWithResponse(baytlar);
    }
    return k.writeValue(baytlar);          // eski tarayıcılardaki tek yöntem
  }

  // Terminalde görünür: klon modülün neyi desteklediği böyle anlaşılır
  ozellikler() {
    const p = this.karakteristik.properties;
    return ["writeWithoutResponse", "write", "notify"].filter((ad) => p[ad]).join(", ");
  }
}
