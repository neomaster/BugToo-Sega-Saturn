# Arquitetura de Bug Too! (USA, MK-81040) vs Mr. Bones (MK-81016)

## 1. Cotejo Metodológico e Arquitetural

| Dimensão | Mr. Bones (`neomaster/MrBones-Sega-Saturn`) | Bug Too! (`Bug Too! (USA)`, MK-81040 V1.000) |
|---|---|---|
| Mídia / Discos | 2 discos CD-ROM (20 faixas CD-DA no total) | 1 disco CD-ROM (1 faixa MODE1/2352 + 11 faixas CD-DA `Track 02..12`) |
| Estrutura ISO-9660 | Diretórios por fase (`/04RUNWAY/03CODE`, `15PAN`, `05SND1`…) + `MAPFILES.ZIP` | Árvore plana em `/`: `0.BIN` (277 KB) + 70 `.BFF` + 10 `.AVI` + 3 `.TXT` |
| Executável SH-2 | Carregador `/02` (`0x00200000`) + overlays `03CODE` por fase (`0x00232000`) | Executável monolítico `0.BIN` em High WRAM (`0x06004000`, `GFS_SBL 2.10`) + overlays `LBIN` (`DUCK1.BFF`, `DUCKPLAY.BFF` em `0x06064000`) |
| Compressão de dados | LZ próprio por fase (`scrl_decomp`) | Algoritmo único `FUN_060085d0` (literal `<0x40`, RLE `0x40..0x7F`, LZ 10-bit dist / 5-bit len `0x80..0xFF`) usado em `PRGB`, `BMAP` e `.GRA` |
| Formato de fases | `15PAN` (panoramas pré-renderizados) + `SCRL` (VDP2 2D) | **3D real em malha de quads `.BUM`** (vértices 14B, quads 20B com normais 8.8, até 110 texturas 64×64, paleta CRAM 256 cores) + fundo VDP2 `BACK` (`.CHA`/`.MAP`/`.SPL`) |
| Sprites / Personagens | Sprites 2D de Mr. Bones + inimigos | 3 heróis selecionáveis (`BUGG` = Bug, `MAGG` = Maggot Dog, `SUPR` = SuperFly) + `ACTR` em arquivos `.SPR` (`.GRA`/`.SEQ`/`.COL`/`.PAL`) |
| FMV / Cutscenes | Duck TrueMotion 1 (`DUCK`) + ADPCM IMA DK3 (`0x0062`) em `.AVI` | **Exatamente o mesmo stack**: 10 `.AVI` (`280×152` e `280×192` @ 15 fps, `DUCK` TM1 + `0x0062` DK3 44.1 kHz stereo) |
| Save / Backup RAM | `nvmshadow.bin` (0x28 B) | `BUG_TOO_SAV` (`bug_too_sav.bin` com checksum FNV-1a) |
| Port Windows Nativo | C11 + CMake + MSVC `/MT` `/W4` + Win32 GDI + XInput/WinMM + waveOut + xBR 3x + CTest | **Mesma arquitetura replicada**: C11 + CMake + MSVC `/MT` `/W4 /WX` + Win32 GDI + XInput/WinMM + waveOut + xBR 3x + CTest + zero dependências externas |

## 2. Especificação do Container `.BFF` (Validado em 70/70 arquivos)

```text
Offset   Tamanho  Campo
0x00     4 B      Tag ASCII (PRGB, SNDD, BACK, AIAI, BMAP, BUGG, MAGG, SUPR,
                             ACTR, LBIN, PAUS, PASS, PLAY, PSPS)
0x04     4 B      count (uint32_be, 0..50 sub-itens)
0x08     200 B    sizes[50] (uint32_be[], tamanho em bytes de cada sub-item)
0xD0     sum(...) Payloads contíguos dos sub-itens [0 .. count-1]
...
EOF-8    8 B      Sentinela "EBFFEBFF"
```

Curiosidade histórica descoberta via inspeção binária: o empacotador original da Realtime Associates deixava lixo de stack nos slots não usados de `sizes[count..49]`, preservando fragmentos de `ACTOR.INC` (`#define ACT_RAW 0`, `ACT_RLZ 1`, `ACT_RGB 2`, `ACT_3D 3`, `ACT_JAC 4`).

## 3. Decodificadores Implementados no Port Nativo

1. **`bt_decomp_85d0` (`src/core/bff.c`)**: réplica fiel de `FUN_060085d0` em `0.BIN`.
2. **`bt_prgb_decode` (`src/core/prgb.c`)**: decodifica `PRGB` para `320×240` RGBA8888 (telas de loading, 14 slides de `SLIDESHW.BFF`, 48 slides de `CREDITS.BFF`).
3. **`bt_back_decode` (`src/core/back_vdp2.c`)**: decodifica camadas `.bgr` empilhadas até `ENDB` (`.CHA` 16×16, `.MAP`, `.SPL` CRAM RGB555).
4. **`bt_bmap_decode` & `bt_bmap_render` (`src/core/bmap.c`)**: decodifica `.APC`+`.BUM`, extrai vértices/quads/normais/texturas/paleta, provê consulta de altura do piso (`bt_bmap_floor_y`) e rasteriza em software 3D com painter's sort, iluminação por normal e névoa de profundidade.
5. **`bt_sprite_load` & `bt_sprite_blit` (`src/core/sprite_gra.c`)**: decodifica `.GRA`/`.PAL` de `BUGG`, `MAGG`, `SUPR` e `ACTR` com hotspot e transparência no índice 0.
6. **`bt_duck_avi_open` & `bt_dk3_decode_packet` (`src/core/duck_avi.c`)**: demuxer RIFF/AVI em C puro + decodificador TrueMotion 1 + decodificador IMA ADPCM DK3 (`0x0062`) 44.1 kHz stereo.
7. **`bt_sndd_load` (`src/core/sndd_pcm.c`)**: extrai amostras PCM8/BE16 de bancos SCSP `.TON` presentes em `SNDD`.
