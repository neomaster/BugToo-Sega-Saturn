# Cobertura — Bug Too! Native Windows x64 Port

Estados (mesma convenção de `MrBones-Sega-Saturn`): **não testado**, **parcial**, **validado**. Compilar não marca nada como validado — apenas testes automatizados e evidência de disco/código.

| Subsistema / Fase | Carga / Parse | Jogabilidade | Imagem | Áudio | Save / Transição | Diferenças conhecidas vs SH-2 | Evidência |
|---|---|---|---|---|---|---|---|
| (infra) Identidade IP.BIN + Manifesto | **validado** | n/a | n/a | n/a | n/a | `MK-81040 V1.000 19961119 U`, 12 faixas, 84 arquivos ISO | `test_cdimage`; `btverify --quick` |
| (infra) Container `.BFF` + `FUN_060085d0` | **validado** | n/a | n/a | n/a | n/a | **70/70** arquivos `.BFF` lidos com 0 bytes sobrando | `test_bff`; `btverify --scan-assets` |
| (infra) `PRGB` (320×240 RGB555) | **validado** | n/a | **validado** | n/a | n/a | Descompressão exata 153.600 B | `test_prgb_back` |
| (infra) `BACK` VDP2 (`.CHA`/`.MAP`/`.SPL`) | **validado** | n/a | **validado** | n/a | n/a | Ordenação VDP2 `2×2` células `8×8` + índice `0` (`FUN_0600a510`) validada em `SEGA™` (`LEGALS`), `Bug Too!` (`TITLE`) e `DESERT1` | `test_prgb_back`; `bugtoo --capture-dir`; `docs/ghidra-backvdp2.txt` |
| (infra) `BMAP` `.BUM` 3D Mesh + Grid `+0x2C` + `.3DD` | **validado** | **parcial** | **parcial** | n/a | n/a | Grade espacial `+0x2C` + paleta completa de **2048 cores** (4bpp/8bpp) + culling `flags16 & 0x0200` (`dot > -256`) + **66/66** modelos `.3DD` | `test_bmap_sprite`; `test_3dd_aiai`; `bugtoo --capture-dir` |
| (infra) Sprites `BUGG`/`MAGG`/`SUPR` + multi-`ACTR` | **validado** | **parcial** | **validado** | n/a | n/a | `.GRA` bit-exato + `.SEQ` real (44 seqs em `BUG`) + `.COL` 3D AABB + banco completo de `ACTR` por `actor_id` | `test_bmap_sprite`; `test_game_state` |
| (infra) `AIAI` (`.AIB` → VM `-AICODE-` `.OUT`) | **validado** | **parcial** | n/a | n/a | n/a | Parser `.AIB` + VM nativa alinhada a `0x0601A334` / `0x060467B4` (**123/185 opcodes**, 2 fibers, pilha, balística `0x7A..0x7D`, controle `0x8C..0x94`, seq `0x98`/`0x9B`, `op_A4`), validada em scripts reais e sintéticos | `test_3dd_aiai`; `test_game_state`; `docs/ghidra-aiops.txt` |
| (infra) FMV `DUCK` TM1 + `0x0062` DK3 AVI | **validado** | n/a | **parcial** | **parcial** | **validado** | Tabelas YDT/CDT/Fat extraídas direto de `DUCKPLAY.BFF` (`duck5.bin @ 0x20768`, REA `ev_86fce58d...`) + DK3 44.1 kHz stereo | `test_duck_avi` |
| (infra) Áudio CD-DA + `SNDD` PCM8 | **validado** | n/a | n/a | **parcial** | n/a | Extrator multi-camada `.TON` + pacotes `.SND` (`ALL_BANK`/`DES_M1.B` + bancos de voz) deduplicado (`test_bmap_sprite`) ≠ SCSP DSP completo | `test_cdimage`; `test_bmap_sprite`; `host_audio.c` |
| (infra) Input Teclado + XInput + WinMM HID | **validado** | **parcial** | n/a | n/a | n/a | Mapeamento host equivalente ao controle Saturn | `test_upscale`; `host_input.c` |
| (infra) Upscaler (`nearest`..`xbr3x`) | **validado** | n/a | **validado** | n/a | n/a | 5 filtros (`F5` cicla), padrão `xbr3x` (`960×720`) | `test_upscale` |
| (infra) Save `BUG_TOO_SAV` + `bugtoo.ini` | **validado** | n/a | n/a | n/a | **validado** | Checksum FNV-1a + config INI/env | `test_save_config` |
| Boot (`LEGALS` → `INTRO2.AVI` → `TITLE`) | **validado** | **parcial** | **parcial** | **parcial** | **validado** | Menu nativo sobre `TITLE.BFF` (`titlec`+`titldrop`+`bugtitl`) | `test_game_state`; `bugtoo --check` |
| `CHEAT.BFF` (72 fases, 3 heróis, testes) | **validado** | **parcial** | **parcial** | **parcial** | **validado** | Espelha `0.BIN @ 0x060146C8` | `test_game_state` |
| 6 Mundos (Ruins, Haunted, Karnival, Water, Space, Psych) | **validado** | **parcial** | **parcial** | **parcial** | **parcial** | Malha `.BUM` com culling `+0x2C` + plataformas `.3DD` + classificação `AIAI` (`MUMSPRNG`, `CHECK2`, `BUGSTOP`, `DSWITCH`) | `test_bmap_sprite`; `test_3dd_aiai`; `test_game_state` |
| `SLIDESHW.BFF` / `CREDITS.BFF` | **validado** | **validado** | **validado** | **parcial** | **validado** | 14 slides em `SLIDESHW` e 48 slides em `CREDITS` decodificados de `PRGB` | `test_game_state` |
| Referência visual em emulador Saturn | **não testado** | **não testado** | **não testado** | **não testado** | **não testado** | Comparação frame-a-frame com emulador fica como próxima fase | — |
