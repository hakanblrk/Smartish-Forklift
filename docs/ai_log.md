# Yapay Zekâ Kullanım Günlüğü

Yönerge 9.2 gereği: kullanmak serbest, gizlemek değil. Her aşamada bir satır eklenir.
Araç: Claude Code (Anthropic, Claude Opus 5.5).

| Tarih | Aşama | Yapay zekânın ürettiği | Benim değiştirdiğim / doğruladığım |
|---|---|---|---|
| 2026-12-17 | M0 | `config.h` (fuse, pin tablosu, TRIS, `#byte`/`#bit` tanımları), `timebase.c` (Timer2 1 ms ISR, `PIN_TICK`, `PIN_ISR_PROBE`), `power.c` (STATUS/PCON ile reset nedeni), `ui.c` (lamba testi, kalp atışı LED), `main.c` (kurulum sırası, watchdog, ana döngü) | _(derleme ve Proteus testinden sonra doldurulacak)_ |
