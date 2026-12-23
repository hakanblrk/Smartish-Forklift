// =====================================================================
// arayuz.js : Ekran. Butonları bağlar, durum şeridini ve terminali yazar.
//
// Verinin yolu:
//   HM-10 ya da simülasyon -> paketGeldi -> SatirAyirici -> satirGeldi
//        -> durum şeridi + terminal
//   terminal kutusu / yoklama -> hat.yaz -> HM-10 ya da simülasyon
//
// A1 aşaması: bağlantı, "?" yoklaması ve durum şeridi çalışır. Kumanda
// butonları HTML'de pasif durur; A2 ve A3'te bağlanacak.
// =====================================================================

const TERMINAL_SINIRI = 300;     // ekranda tutulan satır; telefon yavaşlamasın
const YOKLAMA_MS = 1000;         // "?" gönderme aralığı
const BOSTA_SINIRI_MS = 10000;   // bu kadar dokunulmazsa yoklama durur
const CEVAPSIZ_SINIRI = 3;       // bu kadar "?" cevapsız kalırsa "cevap yok"
const TEMIZLIK_MS = 200;         // bağlanınca gönderilen '\n' sonrası bekleme

const PIL_DUSUK_MV = 6400;       // firmware'deki E04 ve E05 eşikleri
const PIL_KRITIK_MV = 6000;

const BLUETOOTH_YOK = "Bu tarayıcı Bluetooth'a erişemiyor. iPhone'da sayfayı Bluefy ile ve https adresinden aç.";

const el = (id) => document.getElementById(id);
const bekle = (ms) => new Promise((bitti) => setTimeout(bitti, ms));

// --- Durum -------------------------------------------------------------

const ayirici = new SatirAyirici(satirGeldi);
const simulasyon = new SahteForklift(paketGeldi);
const ble = new BleBaglanti(paketGeldi, bleKoptu, (hata) =>
  bilgiVer(`Gönderilemedi: ${hata.message}`));

let hat = null;                  // komutların gittiği yer: ble, simulasyon ya da null
let baglaniyor = false;
let temizlikte = false;          // bağlantının ilk anı: hata cevapları yok sayılır
let sonDokunma = 0;              // yoklamayı durdurmak için
let cevapsiz = 0;                // cevabı gelmemiş yoklama sayısı
let hareketli = false;           // çatal hareket ediyor mu (son iki ST'ye göre)
let sonSt = null;                // son durum mesajı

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
  if (temizlikte && mesaj.tur === "ER") return;   // bizim komutumuzun cevabı değil

  if (mesaj.tur === "ST") {
    const yoklamaCevabi = cevapsiz > 0;
    cevapsiz = 0;
    seridiYaz(mesaj);
    if (yoklamaCevabi) return;   // saniyede bir gelen cevap terminali doldurmasın
  }
  const sinif = mesaj.tur === "ER" || mesaj.tur === "BILINMEYEN" ? "hata" : "gelen";
  terminaleYaz(sinif, "←", satir, mesajAcikla(mesaj));
}

// --- Gönderme ----------------------------------------------------------

function komutGonder(komut) {
  if (!hat) {
    bilgiVer("Bağlı değil: önce Bağlan ya da Simülasyon'a bas");
    return;
  }
  terminaleYaz("giden", "→", komut === "" ? "(boş satır)" : komut);
  hat.yaz(komut + "\n");
}

// Saniyede bir çalışır. Forklift aldığı her baytta 30 s'lik uyku sayacını
// sıfırlar; durmadan "?" gönderilirse hiç uyuyamaz (C5). Bu yüzden kimse
// dokunmuyorsa ve çatal duruyorsa yoklama kesilir, dokununca sürer.
function yokla() {
  if (!hat || temizlikte) return;
  if (cevapsiz >= CEVAPSIZ_SINIRI) {
    hareketli = false;           // bilinmiyor: yalnız kullanıcı varken sormaya devam
    seridiBosalt("cevap yok");
  }
  if (Date.now() - sonDokunma > BOSTA_SINIRI_MS && !hareketli) return;
  hat.yaz("?\n");
  cevapsiz++;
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
  hat.yaz("\n");
  await bekle(TEMIZLIK_MS);
  temizlikte = false;
  yokla();                       // beklerken koptuysa yokla() bir şey yapmaz
}

function hattiKapat() {
  hat = null;
  ayirici.temizle();             // yarım satır sonraki bağlantıya taşınmasın
  sonSt = null;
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
}

// Eski değerler ekranda kalıp güncel sanılmasın
function seridiBosalt(durum) {
  degerYaz("durum", durum, durum === "cevap yok" ? "kotu" : "");
  for (const id of ["yukseklik", "sonRaf", "pil", "ariza"]) degerYaz(id, "–");
}

function degerYaz(id, metin, renk = "") {
  el(id).textContent = metin;
  el(id).className = renk;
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

if (!navigator.bluetooth) bilgiVer(BLUETOOTH_YOK + " Simülasyon yine de çalışır.");
