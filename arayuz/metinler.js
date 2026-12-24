// =====================================================================
// metinler.js : Kullanıcıya gösterilen açıklamalar.
//
// Forklift yalnız "ER,4" der, nedenini söylemez. Neden, son durum
// satırına (ST) bakılarak burada tahmin edilir. Kuralların kaynağı
// firmware'deki izin kontrolleridir (fault_motion_check, lift_check_ready).
// =====================================================================

const KOMUT_ADI = {
  DF: "İleri", DB: "Geri", DL: "Sola dön", DR: "Sağa dön",
  LU: "Çatal yukarı", LD: "Çatal aşağı", H: "Homing", X: "Acil durdurma",
  C: "Temizle", LOG: "Günlük", LOGC: "Günlüğü sil", FR: "Fabrika ayarı",
};

function komutAdi(komut) {
  if (/^R[1-3]$/.test(komut)) return `Raf ${komut[1]}'e git`.replace("2'e", "2'ye");
  if (/^S[1-3]$/.test(komut)) return `Raf ${komut[1]} kaydı`;
  if (/^G\d+$/.test(komut)) return `${komut.slice(1)} mm'ye git`;
  if (/^V\d+$/.test(komut)) return `Hız %${komut.slice(1)}`;
  return KOMUT_ADI[komut] || komut;
}

// Aktif arızada ne yapılacağı
const ARIZA_COZUMU = {
  E01: "Limit switch kablosunu kontrol et, sonra Temizle ve Homing.",
  E02: "Çatal limit switch'e ulaşamadı. Mekaniği kontrol et, sonra Temizle ve Homing.",
  E03: "Komut kesildiği için araç durdu. Kendiliğinden kalkar.",
  E04: "Pili yakında şarj et.",
  E05: "Hareket kapalı. Pili şarj et, sonra Temizle.",
};

// Durum değişince yazılan kısa yönlendirme
const DURUM_NOTU = {
  BOOT: "Çatalın yeri bilinmiyor: Homing'e bas.",
  HOMING: "Çatal sıfır noktasını arıyor. Açılışta bu kendiliğinden olur, ardından son rafa çıkabilir.",
  READY: "Hazır.",
  FAULT: "Arıza var, asansör durdu.",
  ESTOP: "Acil durdurma kilidi açık: devam etmek için Temizle'ye bas.",
};

// Reddedilen komutun nedeni. st: son durum mesajı, yoksa null.
function redNedeni(kod, komut, st) {
  if (kod === 5 && st && ARIZA_COZUMU[st.ariza]) return ARIZA_COZUMU[st.ariza];
  if (kod !== 4 || !st) return HATA_METNI[kod];

  if (st.durum === "ESTOP") return "acil durdurma aktif, önce Temizle'ye bas.";
  if (st.durum === "BOOT") return "önce homing yapılmalı.";
  if (st.durum === "HOMING") return "homing sürüyor, bitmesini bekle.";
  if (komut[0] === "R") return "raf kayıtlı değil ya da çatal hareket ediyor.";
  return "çatal hareket ediyor, durmasını bekle.";
}

// Kabul edilen komutun sonucu; boşsa ekrana bir şey yazılmaz
function kabulMetni(komut, st) {
  if (/^R[1-3]$/.test(komut) || /^G\d+$/.test(komut)) return `${komutAdi(komut)}: çatal hareket ediyor.`;
  if (/^S[1-3]$/.test(komut)) return `Raf ${komut[1]} kaydedildi${st ? ` (${st.mm} mm)` : ""}.`;
  if (/^V\d+$/.test(komut)) return `Sürüş hızı %${komut.slice(1)} olarak kaydedildi.`;
  return "";
}
