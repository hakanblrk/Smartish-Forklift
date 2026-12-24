// =====================================================================
// arayuz.js : Ekran. Butonları bağlar, durum şeridini ve terminali yazar.
//
// Verinin yolu:
//   HM-10 ya da simülasyon -> paketGeldi -> SatirAyirici -> satirGeldi
//        -> durum şeridi + terminal
//   butonlar / terminal / yoklama -> KomutKuyrugu -> komutuYaz
//        -> hat.yaz -> HM-10 ya da simülasyon
//
// A2 aşaması: bağlantı, durum şeridi, sürüş, asansör, X ve C çalışır.
// Hız, raflar, homing ve mm'ye git HTML'de pasif durur; A3'te bağlanacak.
// =====================================================================

const SURUM = "A2.1";            // index.html'deki ?v= ile aynı olmalı

const TERMINAL_SINIRI = 300;     // ekranda tutulan satır; telefon yavaşlamasın
const YOKLAMA_MS = 1000;         // "?" gönderme aralığı
const BOSTA_SINIRI_MS = 10000;   // bu kadar dokunulmazsa yoklama durur
const CEVAPSIZ_SINIRI = 3;       // bu kadar "?" cevapsız kalırsa "cevap yok"
const CEVAP_SINIRI_MS = 1000;    // bu sürede cevaplanmayan komut beklenmez
const TEMIZLIK_MS = 200;         // bağlanınca gönderilen '\n' sonrası bekleme

const PIL_DUSUK_MV = 6400;       // firmware'deki E04 ve E05 eşikleri
const PIL_KRITIK_MV = 6000;

const BLUETOOTH_YOK = "Bu tarayıcı Bluetooth'a erişemiyor. iPhone'da sayfayı Bluefy ile ve https adresinden aç.";

const el = (id) => document.getElementById(id);
const bekle = (ms) => new Promise((bitti) => setTimeout(bitti, ms));

// --- Durum -------------------------------------------------------------

const ayirici = new SatirAyirici(satirGeldi);
const simulasyon = new SahteForklift(paketGeldi);
const ble = new BleBaglanti(paketGeldi, bleKoptu);
const kuyruk = new KomutKuyrugu(komutuYaz, yazmaHatasi);
const tutma = new BasiliTutma(kuyruk, tutmaBitti);

let hat = null;                  // komutların gittiği yer: ble, simulasyon ya da null
let baglaniyor = false;
let temizlikte = false;          // bağlantının ilk anı: hata cevapları yok sayılır
let sonDokunma = 0;              // yoklamayı durdurmak için
let cevapsiz = 0;                // cevabı gelmemiş yoklama sayısı
let hareketli = false;           // çatal hareket ediyor mu (son iki ST'ye göre)
let sonSt = null;                // son durum mesajı; null = durum bilinmiyor
let cevapBekleyen = [];          // gönderilmiş, cevabı gelmemiş komutlar
let kendiKomutu = false;         // sıradaki OK/ER bir AUTO/BTN satırına ait

// --- Alma --------------------------------------------------------------

// Ham paket: satırın neresinden bölündüğü belli değildir
function paketGeldi(metin) {
  // JSON.stringify görünmeyen \r ve \n karakterlerini yazıya çevirir
  if (el("hamPaket").checked) terminaleYaz("paket", "··", JSON.stringify(metin));
  ayirici.ekle(metin);
}

// Tamamlanmış satır
function satirGeldi(satir) {
  const mesaj = mesajCoz(satir);
  let sahibi;                    // bu cevabı bekleyen komut: {komut, sessiz}

  if (mesaj.tur === "AUTO" || mesaj.tur === "BTN") {
    kendiKomutu = true;
  } else if (mesaj.tur === "ST") {
    sahibi = sahibiniBul(true);
    cevapsiz = 0;
    seridiYaz(mesaj);
  } else if (mesaj.tur === "OK" || mesaj.tur === "ER") {
    if (temizlikte && mesaj.tur === "ER") return;   // bizim komutumuzun cevabı değil
    if (kendiKomutu) kendiKomutu = false;           // AUTO / BTN satırının cevabı
    else sahibi = sahibiniBul(false);
    if (mesaj.tur === "ER" && sahibi) hataCevabi(mesaj, sahibi);
  }

  // Yoklama ve basılı tutma cevapları terminali doldurmasın
  if (sahibi && sahibi.sessiz) return;
  const sinif = mesaj.tur === "ER" || mesaj.tur === "BILINMEYEN" ? "hata" : "gelen";
  terminaleYaz(sinif, "←", satir, mesajAcikla(mesaj));
}

// Cevaplarda komut adı yoktur, ama forklift komutları sırayla cevaplar: gelen
// cevap en eski bekleyen komutundur. Durum satırı yalnız "?" komutuna, OK/ER
// diğerlerine aittir; aradakiler cevabı kaybolmuş sayılıp atlanır.
function sahibiniBul(durumSatiri) {
  const simdi = Date.now();
  while (cevapBekleyen.length > 0) {
    const is = cevapBekleyen.shift();
    if (simdi - is.zaman > CEVAP_SINIRI_MS) continue;      // çok eski
    if ((is.komut === "?") === durumSatiri) return is;
  }
  return undefined;
}

// Forklift komutu reddetti
function hataCevabi(mesaj, sahibi) {
  const grup = grubuBul(sahibi.komut);
  // Reddedilen hareketi yinelemenin anlamı yok. Buton zaten bırakıldıysa
  // geriden gelen aynı hatalar bir daha yazılmaz.
  if (grup && sahibi.sessiz) {
    if (!tutma.tutulan[grup]) return;
    // ER,4 ve ER,5: hareket hiç başlamadı, durdurulacak bir şey yok. LX
    // gönderilseydi o sırada süren G ya da raf hareketini keserdi.
    if (mesaj.kod >= 4) tutma.bitir(grup);
    else tutma.birak(grup);
  }
  bilgiVer(`${sahibi.komut} reddedildi: ${HATA_METNI[mesaj.kod]}`);
}

// --- Gönderme ----------------------------------------------------------

// Kuyruğun sıradaki işi: komutu açık olan hatta yazar
async function komutuYaz(is) {
  if (!hat) return;
  // Cevap, yazma onayından önce gelebilir; bu yüzden önce listeye eklenir.
  // Boş satırın cevabı yoktur.
  if (is.komut !== "") cevapBekleyen.push({ ...is, zaman: Date.now() });
  if (!is.sessiz) terminaleYaz("giden", "→", is.komut === "" ? "(boş satır)" : is.komut);
  await hat.yaz(is.komut + "\n");
  tutma.gonderildi(is.komut);
}

function yazmaHatasi(hata, komut) {
  bilgiVer(`${komut} gönderilemedi: ${hata.message}`);
  tutma.hepsiniBirak();
}

// Terminalden ya da tek dokunuşlu butondan gelen komut
function komutGonder(komut) {
  if (!hat) {
    bilgiVer("Bağlı değil: önce Bağlan ya da Simülasyon'a bas");
    return;
  }
  if (komut.trim().toUpperCase() === "X") acilDurdur();   // elle yazılsa da öncelikli
  else kuyruk.ekle(komut);
}

// X her şeyin önüne geçer: tutmalar biter, bekleyen bütün komutlar silinir.
function acilDurdur() {
  tutma.hepsiniBitir();
  kuyruk.bosalt();
  if (!hat) {
    bilgiVer("Bağlı değil: acil durdurma GÖNDERİLEMEDİ, enerjiyi kes");
    return;
  }
  kuyruk.oneAl("X");
  kuyruk.ekle("?", true);        // yeni durum bir sonraki yoklamayı beklemeden görünsün
}

// Bir tutma bitti: Bluetooth'un tekrar hızına yetişip yetişmediği görünsün
function tutmaBitti(kayit) {
  butonIsaretle();
  if (kayit.sayi < 2) return;    // tek komutta ölçülecek ara yok
  terminaleYaz("bilgi", "!", `${kayit.komut} bitti: ${kayit.sayi} kez gönderildi, en uzun ara ${Math.round(kayit.enUzunAra)} ms`);
}

// Saniyede bir çalışır. Forklift aldığı her baytta 30 s'lik uyku sayacını
// sıfırlar; durmadan "?" gönderilirse hiç uyuyamaz (C5). Bu yüzden kimse
// dokunmuyorsa ve çatal duruyorsa yoklama kesilir, dokununca sürer.
function yokla() {
  if (!hat || temizlikte) return;
  if (tutma.biriTutuluyor()) sonDokunma = Date.now();
  if (cevapsiz >= CEVAPSIZ_SINIRI) {
    hareketli = false;           // bilinmiyor: yalnız kullanıcı varken sormaya devam
    if (el("durum").textContent !== "cevap yok") {         // yalnız ilk seferde
      bilgiVer("Modül bağlı ama forklift cevap vermiyor. LED'ler sönükse uykudadır: üzerindeki uyandırma butonuna (RB0) bas.");
    }
    seridiBosalt("cevap yok");
  }
  if (Date.now() - sonDokunma > BOSTA_SINIRI_MS && !hareketli) return;
  if (kuyruk.ekle("?", true)) cevapsiz++;
}

// --- Bağlantı ----------------------------------------------------------

async function bluetoothAcKapat() {
  if (hat === ble) {
    ble.kes();
    return;
  }
  if (!navigator.bluetooth) {
    bilgiVer(BLUETOOTH_YOK);
    return;
  }
  baglaniyor = true;
  butonlariYaz();
  bilgiVer("Bağlanıyor…");
  try {
    await ble.baglan(el("tumCihazlar").checked);
    await hattiAc(ble);
    if (hat === ble) bilgiVer(`Bağlandı: ${ble.cihaz.name || "adsız cihaz"} (FFE1: ${ble.ozellikler()})`);
  } catch (hata) {
    // Telefonda konsol olmadığı için hatanın adı ve yeri ekrana yazılır
    let ipucu = "";
    if (ble.adim === "Cihaz seçimi") {
      ipucu = " Modül listede yoksa Servis'te \"Tüm Bluetooth cihazlarını listele\"yi işaretle.";
    }
    bilgiVer(`${ble.adim} başarısız: ${hata.name}, ${hata.message}.${ipucu}`);
  }
  baglaniyor = false;
  butonlariYaz();
}

function simulasyonuAcKapat() {
  if (hat === simulasyon) {
    simulasyon.durdur();
    hattiKapat();
    bilgiVer("Simülasyon durdu (enerji kesildi)");
  } else {
    bilgiVer("Simülasyon başladı (enerji verildi)");
    simulasyon.baslat();
    hattiAc(simulasyon);
  }
}

// Bağlantı kurulunca yapılacaklar. Forkliftin durumu yalnız sorularak
// öğrenilir; hiçbir hareket komutu ya da C kendiliğinden gönderilmez.
async function hattiAc(yeniHat) {
  hat = yeniHat;
  sonDokunma = Date.now();
  cevapsiz = 0;
  butonlariYaz();

  // HM-10 bağlanınca PIC'e "OK+CONN" yazabilir; bu, firmware'in satır
  // tamponunda yarım satır olarak kalır. '\n' o satırı bitirir, cevabı
  // (ER) yok sayılır. Tampon boşsa '\n' etkisizdir.
  temizlikte = true;
  kuyruk.ekle("", true);
  await bekle(TEMIZLIK_MS);
  temizlikte = false;
  yokla();                       // beklerken koptuysa yokla() bir şey yapmaz
}

function hattiKapat() {
  hat = null;
  // Eski bağlantıdan hiçbir şey yenisine taşınmasın. Hareket komutu artık
  // gönderilemez; aracı firmware'in 500 ms zaman aşımı durdurur.
  tutma.hepsiniBitir();
  kuyruk.bosalt();
  ayirici.temizle();
  cevapBekleyen = [];
  kendiKomutu = false;
  hareketli = false;
  seridiBosalt("–");
  butonlariYaz();
}

function bleKoptu() {
  hattiKapat();
  bilgiVer("Bluetooth bağlantısı kapandı");
}

function butonlariYaz() {
  let yazi = "Bağlı değil";
  if (baglaniyor) yazi = "Bağlanıyor…";
  if (hat === ble) yazi = "Bluetooth";
  if (hat === simulasyon) yazi = "Simülasyon";
  el("baglanti").textContent = yazi;
  el("baglanti").classList.toggle("acik", hat !== null);

  // Aynı anda yalnız biri açık olabilir
  el("btnBaglan").textContent = hat === ble ? "Bağlantıyı kes" : "Bağlan";
  el("btnBaglan").disabled = baglaniyor || hat === simulasyon;
  el("btnSimulasyon").textContent = hat === simulasyon ? "Simülasyonu kapat" : "Simülasyon";
  el("btnSimulasyon").disabled = baglaniyor || hat === ble;
}

// --- Durum şeridi ------------------------------------------------------

function seridiYaz(st) {
  // Çatal iki yoklama arasında yer değiştirdiyse hareket ediyordur
  hareketli = st.durum === "HOMING" || (sonSt !== null && sonSt.mm !== st.mm);
  sonSt = st;

  const durumRengi = { READY: "iyi", HOMING: "uyari", BOOT: "uyari", FAULT: "kotu", ESTOP: "kotu" };
  degerYaz("durum", DURUM_METNI[st.durum], durumRengi[st.durum]);
  degerYaz("yukseklik", konumMetni(st));
  degerYaz("sonRaf", st.raf === 0 ? "yok" : st.raf);

  let pilRengi = "";
  if (st.pilMv > 0 && st.pilMv < PIL_DUSUK_MV) pilRengi = "uyari";
  if (st.pilMv > 0 && st.pilMv < PIL_KRITIK_MV) pilRengi = "kotu";
  degerYaz("pil", pilMetni(st.pilMv), pilRengi);

  if (st.ariza === "E00") degerYaz("ariza", "yok");
  else degerYaz("ariza", `${st.ariza} ${ARIZA_METNI[st.ariza]}`, "kotu");
  izinleriYaz();
}

// Eski değerler ekranda kalıp güncel sanılmasın
function seridiBosalt(durum) {
  sonSt = null;
  degerYaz("durum", durum, durum === "cevap yok" ? "kotu" : "");
  for (const id of ["yukseklik", "sonRaf", "pil", "ariza"]) degerYaz(id, "–");
  izinleriYaz();
}

function degerYaz(id, metin, renk = "") {
  el(id).textContent = metin;
  el(id).className = renk;
}

// --- Kumanda butonlarının durumu ---------------------------------------

// Forkliftin kabul etmeyeceği butonlar pasif olur. X, DS ve LX burada yoktur:
// durdurma butonları hiçbir zaman pasif olmaz.
function izinleriYaz() {
  // Sürüş yalnız X'te ve pil kritikken yasak (firmware: fault_motion_check)
  const surus = sonSt !== null && sonSt.durum !== "ESTOP" && sonSt.ariza !== "E05";
  // Asansör için ayrıca homing yapılmış olmalı
  const asansor = sonSt !== null && sonSt.durum === "READY";
  grubaIzin("DS", surus);
  grubaIzin("LX", asansor);
  el("btnTemizle").disabled = hat === null;
}

function grubaIzin(grup, izinli) {
  // Önce bırak, sonra pasif yap: pasif butona "parmak kalktı" olayı gelmeyebilir,
  // o zaman yineleme hiç durmazdı.
  if (!izinli) tutma.birak(grup);
  for (const dugme of document.querySelectorAll(`[data-tut][data-grup="${grup}"]`)) {
    dugme.disabled = !izinli;
  }
}

// Basılı tutulan buton renkli görünsün
function butonIsaretle() {
  for (const dugme of document.querySelectorAll("[data-tut]")) {
    const kayit = tutma.tutulan[dugme.dataset.grup];
    dugme.classList.toggle("basili", kayit !== null && kayit.komut === dugme.dataset.tut);
  }
}

// --- Terminal ----------------------------------------------------------

// Kullanıcıya bilgi: hem Kumanda sekmesinde hem terminalde görünür
function bilgiVer(metin) {
  el("mesaj").textContent = metin;
  terminaleYaz("bilgi", "!", metin);
}

function terminaleYaz(sinif, ok, metin, aciklama = "") {
  const terminal = el("terminal");
  // Kullanıcı eski satırlara bakıyorsa yeni satır gelince onu aşağı çekme
  const enAltta = terminal.scrollHeight - terminal.scrollTop - terminal.clientHeight < 30;

  // textContent kullanılır: gelen veri HTML olarak yorumlanmasın
  const satir = document.createElement("div");
  satir.className = sinif;
  satir.textContent = `${ok} ${metin}`;
  if (aciklama !== "") {
    const not = document.createElement("span");
    not.className = "aciklama";
    not.textContent = aciklama;
    satir.append(not);
  }
  terminal.append(satir);

  while (terminal.childElementCount > TERMINAL_SINIRI) terminal.firstElementChild.remove();
  if (enAltta) terminal.scrollTop = terminal.scrollHeight;
}

// --- Sekmeler ----------------------------------------------------------

function sekmeAc(ad) {
  for (const bolum of document.querySelectorAll("main > section")) {
    bolum.hidden = bolum.id !== ad;
  }
  for (const dugme of document.querySelectorAll("[data-sekme]")) {
    dugme.setAttribute("aria-pressed", dugme.dataset.sekme === ad);
  }
  // Gizliyken kaydırma çalışmaz; Servis açılınca en yeni satır görünsün
  el("terminal").scrollTop = el("terminal").scrollHeight;
}

// --- Olayları bağla ----------------------------------------------------

el("btnBaglan").addEventListener("click", bluetoothAcKapat);
el("btnSimulasyon").addEventListener("click", simulasyonuAcKapat);
el("btnTerminalSil").addEventListener("click", () => el("terminal").replaceChildren());

for (const dugme of document.querySelectorAll("[data-sekme]")) {
  dugme.addEventListener("click", () => sekmeAc(dugme.dataset.sekme));
}

// Durdurma butonları parmak değer değmez çalışır. "click" parmağın kalkmasını
// beklerdi, parmak kayarsa hiç gelmezdi.
el("btnAcil").addEventListener("pointerdown", acilDurdur);
for (const dugme of document.querySelectorAll("[data-durdur]")) {
  dugme.addEventListener("pointerdown", () => { if (hat) tutma.durdur(dugme.dataset.durdur); });
}
el("btnTemizle").addEventListener("click", () => {
  komutGonder("C");
  kuyruk.ekle("?", true);
});

// Basılı tutma butonları
for (const dugme of document.querySelectorAll("[data-tut]")) {
  const { tut, grup } = dugme.dataset;
  let parmak = null;             // butona basan parmağın numarası

  dugme.addEventListener("pointerdown", (olay) => {
    if (olay.button !== 0 || !hat) return;       // farenin sağ tuşu hareket başlatmasın
    parmak = olay.pointerId;
    dugme.setPointerCapture(parmak);             // parmak kaysa da kalkışını bu buton duysun
    tutma.basla(grup, tut);
    butonIsaretle();
  });

  // Parmak kalktı, sistem dokunmayı iptal etti ya da takip kayboldu: hepsi "bırak"
  for (const ad of ["pointerup", "pointercancel", "lostpointercapture"]) {
    dugme.addEventListener(ad, (olay) => {
      if (olay.pointerId !== parmak) return;     // aynı butona değen ikinci parmak
      parmak = null;
      // Bu arada gruptaki başka yöne basıldıysa o tutma sürsün
      if (tutma.tutulan[grup] && tutma.tutulan[grup].komut === tut) tutma.birak(grup);
    });
  }
  dugme.addEventListener("contextmenu", (olay) => olay.preventDefault());  // uzun basış menüsü
}

// Sayfa arka plana geçti ya da kapanıyor: parmağın kalktığı duyulmayabilir
document.addEventListener("visibilitychange", () => { if (document.hidden) tutma.hepsiniBirak(); });
window.addEventListener("pagehide", () => tutma.hepsiniBirak());

// Hazır komutlar: telefonda klavye açmadan denemek için
for (const dugme of document.querySelectorAll("[data-komut]")) {
  dugme.addEventListener("click", () => komutGonder(dugme.dataset.komut));
}

el("komutFormu").addEventListener("submit", (olay) => {
  olay.preventDefault();         // form göndermek sayfayı yenilemesin
  komutGonder(el("komutKutusu").value);
  el("komutKutusu").value = "";
});

// Ekrana her dokunuş ve tuş "kullanıcı burada" demektir
for (const olay of ["pointerdown", "keydown"]) {
  document.addEventListener(olay, () => { sonDokunma = Date.now(); });
}

setInterval(yokla, YOKLAMA_MS);

// Buraya gelindiyse bütün olaylar bağlandı: durdurma butonları açılabilir
for (const dugme of document.querySelectorAll("#btnAcil, [data-durdur]")) dugme.disabled = false;
bilgiVer(`Sürüm ${SURUM}: sürüş, asansör, Acil durdur ve Temizle çalışır. Hız, raflar, homing ve mm'ye git henüz pasif.`);

if (!navigator.bluetooth) bilgiVer(BLUETOOTH_YOK + " Simülasyon yine de çalışır.");
