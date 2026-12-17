# Yapay Zekâ Kullanım Günlüğü

Yönerge 9.2 gereği: kullanmak serbest, gizlemek değil. Her aşamada bir satır eklenir.
Araç: Claude Code (Anthropic, Claude Opus 5.5).

| Tarih | Aşama | Yapay zekânın ürettiği | Benim değiştirdiğim / doğruladığım |
|---|---|---|---|
| 2026-12-17 | M0 | `config.h` (fuse, pin tablosu, TRIS, `#byte`/`#bit` tanımları), `timebase.c` (Timer2 1 ms ISR, `PIN_TICK`, `PIN_ISR_PROBE`), `power.c` (STATUS/PCON ile reset nedeni), `ui.c` (lamba testi, kalp atışı LED), `main.c` (kurulum sırası, watchdog, ana döngü) | CCS 5.112 ile derlendi (0 hata, ROM %6, RAM %8). Proteus: RC5 500 Hz, RST=POR/MCLR doğru, LED testi ve kalp atışı çalışıyor. Teşhis için açılış satırı lamba testinden önceye alındı, ham STATUS/PCON bitleri eklendi. Yorumlardaki Türkçe harfler ASCII yapıldı. |
| 2026-12-18 | M1 | `comm.c` (RDA/TBE kesmeleri, RX 32 / TX 64 baytlık halka tamponlar, OERR/FERR yönetimi, satır toplama, komut ayrıştırıcı, `?` ve `V` komutları, hata cevapları), `config.h` (USART register'ları, `#priority`, cevap kodları), `main.c` (comm bağlantısı), `docs/PROTOCOL.md` | Derlendi (ROM %19, RAM %44). Proteus: `?`, `V50`, `V150`, `V`, `ABC`, `R4`, `DF`, boş satır ve 20 karakterlik satır beklenen cevapları verdi. |
