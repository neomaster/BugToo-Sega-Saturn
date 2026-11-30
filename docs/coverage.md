# Cobertura — Bug Too! Native Windows x64 Port

Estados (mesma convenção de `MrBones-Sega-Saturn`): **não testado**, **parcial**, **validado**. Compilar não marca nada como validado — apenas testes automatizados e evidência de disco/código.

| Subsistema / Fase | Carga / Parse | Jogabilidade | Imagem | Áudio | Save / Transição | Diferenças conhecidas vs SH-2 | Evidência |
|---|---|---|---|---|---|---|---|
| (infra) Identidade IP.BIN + Manifesto | **validado** | n/a | n/a | n/a | n/a | `MK-81040 V1.000 19961119 U`, 12 faixas, 84 arquivos ISO | `test_cdimage`; `btverify --quick` |
| (infra) Container `.BFF` + `FUN_060085d0` | **validado** | n/a | n/a | n/a | n/a | **70/70** arquivos `.BFF` lidos com 0 bytes sobrando | `test_bff`; `btverify --scan-assets` |
| (infra) `PRGB` (320×240 RGB555) | **validado** | n/a | **validado** | n/a | n/a | Descompressão exata 153.600 B | `test_prgb_back` |
| (infra) `BACK` VDP2 (`.CHA`/`.MAP`/`.SPL`) | **validado** | n/a | **validado** | n/a | n/a | Ordenação VDP2 `2×2` células `8×8` + índice `0` (`FUN_0600a510`) validada em `SEGA™` (`LEGALS`), `Bug Too!` (`TITLE`) e `DESERT1` | `test_prgb_back`; `bugtoo --capture-dir`; `docs/ghidra-backvdp2.txt` |
| (infra) `BMAP` `.BUM` 3D Mesh + Grid `+0x2C` + `.3DD` | **validado** | **parcial** | **validado** | n/a | n/a | Grade espacial `+0x2C` + paleta **2048 cores** + culling `0x0200`/`0x0080` + *near-plane clipping* (`z >= 16`) + interpolação perspectiva `1/z` + **66/66** `.3DD` | `test_bmap_sprite`; `test_3dd_aiai`; `bugtoo --capture-dir` |
| (infra) Sprites `BUGG`/`MAGG`/`SUPR` + multi-`ACTR` | **validado** | **parcial** | **validado** | n/a | n/a | `.GRA` bit-exato + `.SEQ` real (44 seqs em `BUG`) + `.COL` 3D AABB + banco completo de `ACTR` por `actor_id` | `test_bmap_sprite`; `test_game_state` |
| (infra) `AIAI` (`.AIB` → VM `-AICODE-` `.OUT`) | **validado** | **validado** | n/a | n/a | n/a | Parser `.AIB` + VM nativa completa (**185/185 opcodes `0x00..0xB8`**, 2 fibers, pilha, spawner `0x3C`/`0x4C`/`0x87`, vetores `0x7A..0x7D`/`0x9E..0x9F`, globals `0x68..0x6B`/`0xA8..0xA9`, piso `0xAD`/`0xB8`), validada nos 6 mundos | `test_3dd_aiai`; `test_game_state`; `docs/ghidra-aiops.txt` |
| (infra) FMV `DUCK` TM1 + `0x0062` DK3 AVI | **validado** | n/a | **validado** | **validado** | **validado** | Tabelas YDT/CDT/Fat extraídas de `DUCKPLAY.BFF` + propagação `y_pred = y2` em linha + delta clamping + DK3 44.1 kHz stereo com sanitização A/V | `test_duck_avi` |
| (infra) Áudio CD-DA + `SNDD` PCM8 | **validado** | n/a | n/a | **parcial** | n/a | Extrator multi-camada `.TON` + pacotes `.SND` (`ALL_BANK`/`DES_M1.B` + bancos de voz) com pitch MIDI `lay[24..25]` `[8000, 44100]` Hz ≠ SCSP DSP completo | `test_cdimage`; `test_bmap_sprite`; `host_audio.c` |
| (infra) Input Teclado + XInput + WinMM HID | **validado** | **parcial** | n/a | n/a | n/a | Mapeamento host equivalente ao controle Saturn | `test_upscale`; `host_input.c` |
| (infra) Upscaler (`nearest`..`xbr3x`) | **validado** | n/a | **validado** | n/a | n/a | 5 filtros (`F5` cicla), padrão `xbr3x` (`960×720`) | `test_upscale` |
| (infra) Save `BUG_TOO_SAV` + `bugtoo.ini` | **validado** | n/a | n/a | n/a | **validado** | Checksum FNV-1a + config INI/env | `test_save_config` |
| Boot (`LEGALS` → `INTRO2.AVI` → `TITLE`) | **validado** | **parcial** | **parcial** | **parcial** | **validado** | Menu nativo sobre `TITLE.BFF` (`titlec`+`titldrop`+`bugtitl`) | `test_game_state`; `bugtoo --check` |
| `CHEAT.BFF` (72 fases, 3 heróis, testes) | **validado** | **parcial** | **parcial** | **parcial** | **validado** | Espelha `0.BIN @ 0x060146C8` | `test_game_state` |
| 6 Mundos (Ruins, Haunted, Karnival, Water, Space, Psych) | **validado** | **parcial** | **validado** | **parcial** | **validado** | Malha `.BUM` (`+0x2C`, `1/z`, near-clip) + `.3DD` + VM `-AICODE-` `185/185` executados + `BUG_TOO_SAV` roundtrip em todos os 6 mundos | `test_bmap_sprite`; `test_3dd_aiai`; `test_game_state` |
| `SLIDESHW.BFF` / `CREDITS.BFF` | **validado** | **validado** | **validado** | **parcial** | **validado** | 14 slides em `SLIDESHW` e 48 slides em `CREDITS` decodificados de `PRGB` | `test_game_state` |
| Referência visual em emulador Saturn | **não testado** | **não testado** | **não testado** | **não testado** | **não testado** | Comparação frame-a-frame com emulador fica como próxima fase | — |
