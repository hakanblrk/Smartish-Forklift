// =====================================================================
// arayuz.js : Ekran. Butonları bağlar, terminali yazar.
//
// Verinin yolu:
//   sahte forklift (A1'de HM-10) -> SatirAyirici -> satirGeldi -> terminal
//   terminal kutusu -> komutGonder -> sahte forklift
//
// A0 aşaması: yalnız simülasyon ve terminal çalışır. Kumanda butonları
// HTML'de pasif durur; A2 ve A3'te bağlanacak.
// =====================================================================

const TERMINAL_SINIRI = 300;     // ekranda tutulan satır; telefon yavaşlamasın

const el = (id) => document.getElementById(id);

let bagli = false;

// --- Alma --------------------------------------------------------------

const ayirici = new SatirAyirici(satirGeldi);
const forklift = new SahteForklift(paketGeldi);

// Ham paket: satırın neresinden bölündüğü belli değildir
function paketGeldi(metin) {
  // JSON.stringify görünmeyen \r ve \n karakterlerini yazıya çevirir
  if (el("hamPaket").checked) terminaleYaz("paket", "··", JSON.stringify(metin));
  ayirici.ekle(metin);
}

// Tamamlanmış satır
function satirGeldi(satir) {
  const mesaj = mesajCoz(satir);
  const sinif = mesaj.tur === "ER" || mesaj.tur === "BILINMEYEN" ? "hata" : "gelen";
  terminaleYaz(sinif, "←", satir, mesajAcikla(mesaj));
}

// --- Gönderme ----------------------------------------------------------

function komutGonder(komut) {
  if (!bagli) {
    terminaleYaz("bilgi", "!", "Bağlı değil: önce Simülasyon'u aç");
    return;
  }
  terminaleYaz("giden", "→", komut === "" ? "(boş satır)" : komut);
  forklift.yaz(komut + "\n");
}

// --- Bağlantı ----------------------------------------------------------

function simulasyonuAcKapat() {
  bagli = !bagli;
  if (bagli) {
    terminaleYaz("bilgi", "!", "Simülasyon başladı (enerji verildi)");
    forklift.baslat();
  } else {
    forklift.durdur();
    ayirici.temizle();           // yarım satır sonraki açılışa taşınmasın
    terminaleYaz("bilgi", "!", "Simülasyon durdu (enerji kesildi)");
  }
  el("baglanti").textContent = bagli ? "Simülasyon" : "Bağlı değil";
  el("baglanti").classList.toggle("acik", bagli);
  el("btnSimulasyon").textContent = bagli ? "Simülasyonu kapat" : "Simülasyon";
}

// --- Terminal ----------------------------------------------------------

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
}

// --- Olayları bağla ----------------------------------------------------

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
