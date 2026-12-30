# Log de Desenvolvimento — Port Nativo Windows x64 de Bug Too! (Sega Saturn)

**Base metodológica:** replicação fiel da metodologia orientada a evidências de [`neomaster/MrBones-Sega-Saturn`](https://github.com/neomaster/MrBones-Sega-Saturn).  
**Alvo:** *Bug Too!* (USA, `MK-81040 V1.000`, `1996-11-19`, Realtime Associates / Sega).  
**Objetivo:** port nativo em C11 para Windows x64, sem emulação de CPU SH-2 no executável final e sem dados proprietários versionados no repositório (o usuário fornece sua própria imagem CUE/BIN).

---

## §1 — Auditoria do Disco e Manifesto SHA-256

- Imagem analisada: `D:\Emulation\roms\saturn\Bug Too! (USA)\Bug Too! (USA).cue` (1 faixa de dados `MODE1/2352` de 293.442.576 bytes / 124.763 setores + 11 faixas de áudio CD-DA `Track 02..12`).
- Cabeçalho `IP.BIN` (LBA 0): `SEGA SEGASATURN`, `MK-81040`, `V1.000`, `19961119`, `CD-1/1`, região `U`, título `BUG TOO!`, `1st read address = 0x06004000`.
- Sistema de arquivos ISO-9660 (`Volume ID = BUG_TOO`): **84 arquivos planos em `/`**:
  - `0.BIN` (277.564 bytes, executável SH-2 principal com `GFS_SBL Version 2.10`).
  - **70 arquivos `.BFF`** (fases, bosses, hubs de seleção de mundo, bonus, telas de título/legais/cheat/continue/gameover/score, slideshow, créditos, overlays Duck).
  - **10 arquivos `.AVI`** (`DEMO`, `HAUNT`, `INTRO2`, `KARNIVAL`, `PSYCH`, `RUINS`, `SPA`, `SPACE2`, `VACUUM`, `WIN2`) — todos em **Duck TrueMotion 1 (`DUCK`)** + **ADPCM IMA DK3 (`0x0062`, 44.1 kHz stereo)**, idêntico ao pipeline FMV de *Mr. Bones*.
  - `ABS.TXT`, `BIB.TXT`, `CPY.TXT`.
- Manifesto gerado em `manifest/versions.txt` via `tools/make_manifest.py` (98 linhas: metadados do disco, hashes SHA-256 das 12 faixas e dos 84 arquivos ISO).

## §2 — Sessão REA CLI + Ghidra 12.1.4 SH-2 Headless

- Executado `rea doctor --client antigravity --json` (`rea@6.8.0`): confirmou **Ghidra 12.1.4** saudável (`C:\Users\jneom\Tools\ghidra_12.1.4_PUBLIC` + JDK 21) e `registration:antigravity = missing` (portanto operado via REA CLI + Ghidra Headless local).
- **REA CLI Evidence (`docs/rea-0bin-entropy.json`)**:
  - `rea inspect-byte-entropy 0.BIN` → Evidence ID `ev_28cace414ed02a50f21b27c51a1dfac6fa21363c733c84c4924e58e6186c3e3e`, SHA-256 `63c2cb99dc2ecabe73b18e772150eb860c26badaf01a54594cf174afa0f9ea6f`, entropia global `6.7787` (código SH-2 até `~0x38000`, tabelas `.rodata`/`.data` em `0x38000..0x43C3C`).
  - `rea inspect-artifact 0.BIN` → recusado (`file_format_rejected`, limitação documentada para binários raw SuperH no Windows, exatamente como em *Mr. Bones*).
- **Ghidra 12.1.4 Headless (`SuperH:BE:32:SH-2`, base `0x06004000`)**:
  - 659 funções descobertas (`docs/ghidra-core.txt`, `docs/ghidra-subsystems.txt`, `docs/ghidra-decoders.txt`, `docs/ghidra-compression.txt`).
  - Mapeados: `_start` (`0x06004000`), `main` (`0x060051AC`), `main_loop` (`0x06005248`), `bff_dispatch` (`0x06016AA0`), `FUN_060085d0` (descompressor LZ/RLE), `bmap_init` (`0x06006048`), `CHEAT SCREEN` (`0x060146C8`), `BUG_TOO_SAV` (`0x060270BC`), tabela literal de 73 níveis (`0x06046340`) e tabela literal de 10 AVIs (`0x060470C0`).

## §3 — Engenharia Reversa Completa dos Formatos de Assets

- **BFF (`0xD0` header)**: `tag[4]`, `count` (`u32_be`), `sizes[50]` (`u32_be[50]`), payload contíguo, sentinela `EBFFEBFF`. Validado em **70/70** arquivos `.BFF` do disco com 0 bytes residuais.
- **`FUN_060085d0`**: validado com tamanho exato em:
  - `PRGB` → `320×240×2 = 153.600` bytes RGB555 (telas de loading, 14 slides de `SLIDESHW.BFF`, 48 slides de `CREDITS.BFF`).
  - `BMAP` → `.APC` + `.BUM` (malha 3D real de quads com 3.800–7.950 quads e 5.600–9.560 vértices por fase).
  - `.GRA` → sprites de `BUGG` (312 frames), `MAGG`, `SUPR` e `ACTR` (descompressão exata byte-a-byte: `56×67 = 3752`, `56×66 = 3696`, `48×61 = 2928`).
- **`BACK`**: camadas `.bgr` empilhadas até `ENDB` com `.CHA` (tiles 16×16), `.MAP` (`tw, th, mw, mh`) e `.SPL` (paleta CRAM 256 cores RGB555).

## §4 — Implementação do Port Nativo Windows x64

- Biblioteca `btcore` em C11 (`src/core/*` + `src/platform/*`), sem dependências externas (zero DLLs de terceiros; link estático `/MT` em Release).
- Executáveis: `bugtoo.exe` (jogo nativo com janela Win32 GDI, `xbr3x` 960×720, teclado + XInput + WinMM HID/Saturn gamepad, `waveOut` CD-DA/PCM16/PCM8, Cheat Screen, World Select, 3 heróis, `--check --autoplay --mute`) e `btverify.exe` (verificador de disco/manifesto/BFF/AVI).
- Suíte de testes `CTest` em `tests/` cobrindo SHA-256, CD/ISO/manifesto, 70/70 BFFs, `PRGB`/`BACK`, `BMAP` 3D nos 6 mundos + sprites `BUGG`/`MAGG`/`SUPR`, `DUCK` AVI + `DK3` audio, catálogo de 73 níveis, `BUG_TOO_SAV` + `bugtoo.ini`, upscalers + input e simulação ponta a ponta `bt_game`.

## §5 — Compilação, Testes e Verificação

- **Build MSVC 2022 x64 + Ninja** (`Release`, `-std:c11`, `/MT`, `/W4 /WX`, **0 warnings**): gerados `build-static\bugtoo.exe` e `build-static\btverify.exe`.
- **Importações estáticas (`dumpbin /IMPORTS build-static\bugtoo.exe`)**: apenas 4 DLLs nativas do Windows (`USER32.dll`, `GDI32.dll`, `WINMM.dll`, `KERNEL32.dll`) — zero dependências externas de runtime ou FFmpeg.
- **CTest (`ctest --test-dir build-static --output-on-failure`)**: **12/12 testes aprovados** (100%, 3,05s).
- **Verificação integral do disco (`btverify --scan-assets`)**: `MK-81040 V1.000 (BUG TOO!): 97/97 checks passed, 11/11 audio tracks`, `BFF parsed 70/70, AVI headers 10/10`.
- **Verificação headless (`bugtoo --check --autoplay --mute`)**: `frames=293 mode=8 stages_loaded=4 stages_cleared=1 avis=1 prgbs=1 backs=4 bmaps=1 sprites=6 sfx=8 score=7000`.

## §6 — Execução do Roteiro REA (Passos 5.1–5.4 + Etapa 6)

- **Passo 5.1 (`.APC` real + banco multi-`ACTR`)**: `bt_bmap_decode` agora decodifica todos os registros `.APC` (`4 + count * 20 B` em ponto fixo 16.16 — validado nos 6 mundos: `DESERT1=226`, `HAUNTED1=209`, `KARNIV1=239`, `WATER1=364`, `SPACE1=349`, `PSYCH1=267`), e `bt_game_load_level` carrega todos os pacotes `.SPR` de `ACTR` indexados por `actor_id` (`coin.spr`, `heart.spr`, `scarab.spr`, `sndworm.spr`, `hiero.spr`, etc.).
- **Passo 5.2 (`.SEQ` + `.COL`)**: `bt_sprite_load` decodifica sequências `.SEQ` (`44` sequências em `BUG.SEQ`) e caixas de colisão 3D `.COL` (`312` frames em `BUG.COL`, AABB 16.16), aplicados na animação do herói/inimigos e na colisão AABB em `step_playing`.
- **Passo 5.3 (Z-buffer 3D + texturas 64×64 + `--capture-dir`)**: `bt_bmap_render_z` e `bt_sprite_blit_z` utilizam Z-buffer `float[320*240]` com texturas 64×64 completas; `bugtoo --check --autoplay --mute --capture-dir build-static\captures` gerou 6 capturas BMP 320×240 (`mode_00`..`mode_08`, 230.454 B cada) em execução 100% idempotente (`frames=325`, `stages_cleared=1`, `avis=2`, `sprites=35`, `duckplay=1`, `apc=1`).
- **Passo 5.4 (TM1 via `DUCKPLAY.BFF`)**: tabelas reais YDT/CDT/Fat extraídas diretamente de `DUCKPLAY.BFF/LBIN` (`duck5.bin @ 0x20768..0x20817`, REA `ev_86fce58d65261531a2f750f05b2ad5afa8c370a93fe7055a2ce2def887341b19`) e validadas em `test_duck_avi`.
- **Etapa 6 (Build + CTest + Auditoria REA PE)**: `MSVC /MT /W4 /WX` com **0 warnings**, **12/12 CTest aprovados** em 1,62s, e auditoria REA PE (`ev_e164b83a884966204398a9e8a5be60ae6a78f0a66395b0e84107655daa46eb5e`) confirmando **zero drift** (exatamente 4 DLLs nativas e 121 imports).

---

## §7 — Passo 5.5A: Decodificador `.3DD`, Parser `AIAI` (`-AICODE-`), Culling `+0x2C` e Integração em Cena

- **Engenharia Reversa (`tools/DumpAiVm.java` → `docs/ghidra-aivm.txt` + REA `DESERT1.AIB`)**:
  - Ghidra 12.1.4 Headless (`SuperH:BE:32:SH-2`) mapeou a inicialização da tabela de 124 ponteiros da VM de AI em `0x06017784` → RAM `0x060FDC00`, o marcador `"-AICODE-"` em `0x0601A2C4`, a física AABB 3D em `FUN_06018d34` e a busca em 50 slots de ator em `FUN_060112e0`.
  - REA CLI (`rea inspect-byte-entropy`) registrou `DESERT1.AIB` (51.228 B, `file_entropy = 3.378`, `docs/rea-aiai-entropy.json`, `ev_138f8114edb42a29f43530dc702784c39980051744da58ff44c3b1beeb039ac0`).
- **Módulo `.3DD` (`src/core/model_3dd.h/.c`)**:
  - Decodifica sub-itens `ACTR` com `actor_type == 3`, incluindo tratamento do offset de contagem em `spcplat8/9.3dd` (`SPACE1.BFF`, clamp `vcnt <= (payload_sz - voff) / 14`).
  - Validado em `tests/test_3dd_aiai.c` sobre todos os **66/66** modelos `.3DD` dos 6 mundos (`DESERT1=15`, `HAUNTED1=6`, `KARNIV1=16`, `WATER1=4`, `SPACE1=10`, `PSYCH1=15`), consulta `bt_model_3dd_top_y` e renderização Z-buffer `bt_model_3dd_render_z`.
- **Parser `AIAI` (`src/core/aiai.h/.c`)**:
  - Decodifica diretório `.AIB` (`first_off = 0x7D0`, entradas de 20 B) e scripts `-AICODE-` (validado nos 6 mundos: `DESERT1=48`, `HAUNTED1=37`, `KARNIV1=53`, `WATER1=43`, `SPACE1=47`, `PSYCH1=46`), classificando papéis (`BT_AI_CRYSTAL`, `SPRING`, `GOAL`, `CHECKPOINT`, `SWITCH`, `PLATFORM_3D`, etc.).
- **Upgrade `BMAP` (`src/core/bmap.h/.c`) & Integração (`src/core/game_state.h/.c`)**:
  - Extraída `cell_grid` de `.BUM +0x2C` (`grid_x * grid_z` `u16_be`, terminador `flags & 0x80` — espelhando `FUN_06006ee0`), culling de normal back-face, e helper compartilhado `bt_bmap_draw_quad_z(...)`.
  - `bt_game` integra `props_3dd` com colisão `query_world_floor_y`, props interativos (`MUMSPRNG`, `CHECK2`, `BUGSTOP`, `DSWITCH`) via `aiai_bank` e renderização `.3DD` no Z-buffer.
- **Portões de Verificação pós-Passo 5.5A**:
  - Build MSVC `/MT /W4 /WX` **0 warnings** (`build-static\bugtoo.exe` 300.032 B, SHA-256 `7bc2332f310813311b34d898d7531fe15e185b2b46f02e16825b5cb5466afbc4`).
  - **13/13 CTest aprovados** (100% em 2,21s, incluindo `test_3dd_aiai` e `test_game_state` atualizado).
  - `btverify --scan-assets`: `97/97 checks passed, 11/11 audio tracks`, `BFF parsed 70/70, AVI headers 10/10`.
  - `bugtoo --check --autoplay --mute`: `frames=325 mode=8 stages_loaded=4 stages_cleared=1 avis=2 prgbs=1 backs=4 bmaps=1 sprites=35 sfx=1 duckplay=1 apc=1 actr=1 score=1000`.
  - Auditoria REA PE (`docs/rea-bugtoo-pe-imports-v3.json`, `ev_8ee5a24162aedb79e73b9539e383722c094eaea49447f4857333e643096144ab`): zero drift vs v2 (`4` DLLs, `121` imports, `0` delay imports, `imphash a5304815df9eb76bcf72436e3526c033` idêntico).

---

## §8 — Passo 5.5B: Correção Visual `.BUM` (Paleta 2048 + Backface/Pitch) e VM Completa de Bytecode `-AICODE-`

- **Engenharia Reversa Complementar (`tools/DumpAiInterp.java` + `tools/DumpAiOps.java` → `docs/ghidra-aiinterp.txt`, `docs/ghidra-aiops.txt`)**:
  - Ghidra 12.1.4 Headless decompilou `FUN_06006048` (`bmap_init`), `FUN_06006b4c`, `FUN_06006ee0`, o interpretador `-AICODE-` (`FUN_0601a334`, 2 fibers por ator com pilha de 6 níveis e `op_55` / `op_56` para troca de ator-alvo) e todos os **185 handlers de bytecode (`0x00..0xB8`)** na tabela `0x060467B4`.
  - Varredura estática em todos os 6 mundos (`DESERT1`..`PSYCH1`) validou a decodificação de operandos em **256 / 268** scripts `.OUT`.
- **Correções de Renderização `BMAP` `.BUM` (`src/core/bmap.h/.c` + `src/core/game_state.c`)**:
  - Expandida paleta de `.BUM` de 256 para **2048 cores** (`4096` bytes em `pal_off`), corrigido indexamento sem truncar `pal_bank` (4bpp `w0 * 16 + nib`, 8bpp `w0 * 256 + byte`), corrigido culling de normal (`flags16 & 0x0200` + `dot <= -256.0f` espelhando `FUN_06006ee0`) e corrigido `cam.pitch` (`-0.22f`) trazendo chão arenoso e Bug para o quadro de câmera.
- **VM de Bytecode `-AICODE-` (`src/core/aiai.h/.c` + `src/core/game_state.h/.c`)**:
  - Implementado `bt_ai_world` / `bt_ai_actor` executando 2 fibers, variáveis `vars[32]` (`+0xB0`), flags (`0x800` toque), troca de alvo (`op_55`/`op_56`), cinemática (`op_06..09`), branches (`op_29/2A/2C/3B/7E..81`), sub-rotinas (`op_52/90`), áudio (`op_95/AB/AF/B0/B1`) e transição real de fase (`op_A4 #0x44` = `LEVSCORE.BFF`).
- **Portões de Verificação pós-Passo 5.5B**:
  - Build MSVC `/MT /W4 /WX` **0 warnings** (`build-static\bugtoo.exe` `316.928` B, SHA-256 `04308b638e85c54c561e2dfa948558487c57afe1015595765fcef8aa1ef0b8c8`).
  - **13/13 CTest aprovados** em 2,31s (incluindo execução real de `MUMSPRNG.OUT` e `BUGSTOP.OUT` em `test_3dd_aiai` + `opcodes_executed > 100` em `test_game_state`).
  - `btverify --scan-assets`: `97/97 checks passed, 11/11 audio tracks`, `BFF parsed 70/70, AVI headers 10/10`.
  - `bugtoo --check --autoplay --mute`: `frames=325 mode=8 stages_loaded=4 stages_cleared=1 avis=2 prgbs=1 backs=4 bmaps=1 sprites=35 sfx=453 duckplay=1 apc=1 actr=1 score=1000`.
  - Auditoria REA PE (`docs/rea-bugtoo-pe-imports-v4.json`, `ev_37eeab29e9a1158005d0583bdbfae01cf24c6a43b2a2f5a6a416df90b6094b22`): **zero drift** vs v3 (`4` DLLs, `121` imports, `0` delay imports, `imphash a5304815df9eb76bcf72436e3526c033`).

---

## §9 — Repositório GitHub e Etapa 7 (Decodificação de Células VDP2 `2×2` `8×8`)

- **Repositório GitHub criado (`neomaster/BugToo-Sega-Saturn`, Public)**: commit inicial `52699ee` (`92` arquivos de código, scripts Ghidra, manifesto e evidências REA JSON; zero assets comerciais do disco).
- **Engenharia Reversa VDP2 (`tools/DumpBackVdp2.java` → `docs/ghidra-backvdp2.txt`)**:
  - `FUN_0600a510` confirmou que os padrões `16×16` dos 27 layers `BACK` (todos `16×16`, `spl=512` B, índice baseado em `0`) utilizam layout de hardware Sega Saturn VDP2 **2×2 de células `8×8`** (`64` bytes por célula = `256` bytes por tile).
- **Correção em `src/core/back_vdp2.c` & `tests/test_prgb_back.c`**:
  - Substituída a leitura linear `py * tw + px` pela indexação em blocos `2×2` row-major `((py >> 3) * 2 + (px >> 3)) * 64 + (py & 7) * 8 + (px & 7)` e removida a omissão de `tid == 0` / fallback `tid - 1`.
  - Adicionada asserção de pixels verdes do logotipo na tela-título em `tests/test_prgb_back.c`.
- **Verificação pós-Etapa 7**:
  - Build MSVC `/MT /W4 /WX` **0 warnings** (`build-static\bugtoo.exe` `316.928` B, SHA-256 `6293b1f168445144abdcc23a2af026cd5e907ccedfd5b46ca2d31604b1fb6c23`).
  - **13/13 CTest aprovados** (2,55s), `btverify --scan-assets` **97/97**, `bugtoo --check` (`sfx=453`, `stages_cleared=1`) com capturas limpas (`SEGA™`, `Bug Too!`, estátuas de Anúbis e colunas em `DESERT1`).
  - Auditoria REA PE v5 (`docs/rea-bugtoo-pe-imports-v5.json`, `ev_e6834350a474ba821d12243b8c2e8d9a2965d9c771c915dffee05b1b8066a0c0`): **zero drift** vs v4 (`4` DLLs, `121` imports, `imphash a5304815df9eb76bcf72436e3526c033`).

---

## §10 — Etapas 7, 8 e 9 (VM `-AICODE-` Estendida, HUD/Inimigos e Áudio `.SND`/`.TON` Multi-Camada)

- **Tentativa de delegação ao Claude (`claude -p`)**:
  - Testado nos modos `acceptEdits` (Opus 5.5) e `--model sonnet` (leitura) para atualização do parser `.TON` em `src/core/sndd_pcm.c`; ambas as chamadas falharam no filtro da API Anthropic (`Details: [reasoning_extraction]`, exit code `1`), seguindo então diretamente no fluxo principal.
- **Etapa 9 — Áudio `SNDD` Real (`src/core/sndd_pcm.h`, `src/core/sndd_pcm.c`, `tests/test_bmap_sprite.c`)**:
  - Corrigida a leitura do cabeçalho de voz SCSP `.TON` (`n_layers = (int8_t)ton[voff + 2] + 1`, ignorando sentinelas `0xFF`/`0x80`), com iteração de múltiplas camadas `0x20` B, deduplicação `(sa, length)` e aumento de `BT_SNDD_MAX_CLIPS` para `128`.
  - Adicionado suporte ao diretório interno de contêineres `.SND` de fase (ex.: `des_m1.snd`, extraindo `all\ALL_BANK`, `all\DES_M1.B` e bancos embarcados), removendo o antigo fallback que tocava código Motorola 68K do driver como PCM.
  - Teste de regressão em `tests/test_bmap_sprite.c` validando `sndd.clip_count >= 40` em `DESERT1.BFF`.
- **Etapa 7 (continuação) — Opcodes Secundários `-AICODE-` (`src/core/aiai.h`, `src/core/aiai.c`, `tests/test_3dd_aiai.c`)**:
  - `BT_AI_EXT_COUNT` ampliado para `128` (`+0x000..+0x1FC`, preservando `+0x138..+0x1DA` como gravidade em `+0x164`).
  - Implementados **+32 opcodes** a partir de `docs/ghidra-aiops.txt` + pools `0.BIN` (totalizando **123/185**): `0x4D..0x51`, `0x57..0x59`, `0x64..0x66`, `0x6C`, `0x71..0x73`, `0x75..0x79`, `0x7A..0x7D` (velocidade 3D e arco balístico com gravidade `+0x164`), `0x83`/`0x84` (conversão 16.16 ↔ inteiro), `0x8B` (comparação hero-self), `0x8C..0x8F` / `0x91..0x94` (desvios e sub-rotinas por botões do controle), `0x98`/`0x9B` (sequência de animação), `0xA5` (cópia da posição do herói) e `0xB5`/`0xB6`.
  - Adicionado teste sintético determinístico em `tests/test_3dd_aiai.c` cobrindo `0xA5`, `0x83`/`0x84`, `0x4E`, `0x7C`, `0x8C`, `0x98`/`0x9B`.
- **Etapa 8 — Integração Gameplay & HUD (`src/core/game_state.c`)**:
  - Injeção de `pad.held`/`pad.pressed` em `ai_world`, sincronia bidirecional de velocidades/sequências `-AICODE-` nos inimigos e props, e barra HUD com indicadores visuais de HP (`5` pips) e contadores alinhados.
- **Verificação Pós-Edição Final**:
  - Rebuild limpo MSVC `/MT /W4 /WX` **0 warnings** (`build-static\bugtoo.exe` `320.512` B, SHA-256 `9A199D888F51EFFD13E2A0AE8608D526064005C33148C8F01D7230EE1DBB98FC`).
  - **13/13 CTest** aprovados em `2,43 s`; `btverify --scan-assets` **97/97** (`70/70` BFF, `10/10` AVI); `bugtoo --check --autoplay --mute` (`frames=325 mode=8 stages_loaded=4 stages_cleared=1 sfx=453 score=1000`).
  - Auditoria REA PE v6 (`docs/rea-bugtoo-pe-imports-v6.json`, `ev_d3eb6bac58a170f6d6075981397bc5e928fad49911e9f4c907bb3bc6217c5e8f`): **zero drift** vs v5 (`4` DLLs, `121` imports, `0` delay imports, `imphash a5304815df9eb76bcf72436e3526c033`).

---

## §11 — Conclusão do Roteiro REA (Marcos A–D: VM 185/185, Clipping 3D/`1/z`, Marco C via Grok e Suíte 6 Mundos)

- **Marco C (delegado e executado pelo Grok CLI `--prompt-file`)**:
  - `src/core/sndd_pcm.c`: implementada `ton_sample_rate_from_layer` usando escala exponencial inteira `2^(semis/12)` (`105946/100000`) sobre `lay[24]==0xE0` / `lay[25]`, neutros `0x50`/`0x54` em `11025` Hz, clampada em `[8000, 44100]` Hz.
  - `src/core/duck_avi.c`: corrigida propagação `y_pred = y2` ao longo da linha em `decode_tm1_frame`, clamping no blending interframe, proteção `avail < 2` no DK3 e sanitização de `us_per_frame`/`pcm_rate`/`pcm_channels`.
  - `tests/test_bmap_sprite.c` e `tests/test_duck_avi.c`: reforçadas asserções de taxa `[8000, 44100]`, integridade dos bancos `SNDD`, `us_per_frame > 0`, `pcm_rate == 44100`, PCM não nulo e pixels RGB vivos.
- **Marco A — VM `-AICODE-` 185/185 (`src/core/aiai.h`, `src/core/aiai.c`, `tests/test_3dd_aiai.c`)**:
  - Portados todos os **54 opcodes restantes** (`0x2F..0x32`, `0x37`, `0x3C`, `0x3F`, `0x41`, `0x4C`, `0x5A..0x63`, `0x67..0x6B`, `0x6E..0x70`, `0x74`, `0x82`, `0x87..0x89`, `0x97`, `0x99..0x9A`, `0x9C`, `0x9E..0xA3`, `0xA6..0xAE`, `0xB2..0xB3`, `0xB7..0xB8`), atingindo **185/185 opcodes (`0x00..0xB8`, missing=[])** verificados estaticamente e por testes sintéticos + reais em 6 mundos.
- **Marco B — Renderizador 3D VDP1 (`src/core/bmap.c`, `src/core/game_state.c`)**:
  - Implementado *near-plane clipping* em espaço de câmera (`z >= 16.0`), interpolação perspectiva exata em `1/z` em `fill_tri_tex_z`, Z-flip por bit `0x0080` (`DAT_06007174 = 0x0080` em `FUN_06006ee0`) e fallback do marcador `GOAL` condicionado à ausência de sprite `BT_AI_GOAL`.
- **Marco D — Portão Final & Auditoria REA (`tests/test_game_state.c`, `build-static\bugtoo.exe`)**:
  - `tests/test_game_state.c` ampliado para executar ciclos reais de VM + Z-buffer nos **6 mundos** (`DESERT1`, `HAUNTED1`, `KARNIV1`, `WATER1`, `SPACE1`, `PSYCH1`) e roundtrip `BUG_TOO_SAV`.
  - Rebuild limpo MSVC `/MT /W4 /WX` **0 warnings** (`build-static\bugtoo.exe` `325.632` B, SHA-256 `23DE5E20090BE304405EBD8527E3214697002DBE7822809E8086EAC454E4E5E5`).
  - **13/13 CTest aprovados** em `4,62 s`; `btverify --scan-assets` **97/97** (`70/70` BFF, `10/10` AVI); `bugtoo --check --autoplay --mute` (`frames=325 mode=8 stages_loaded=4 stages_cleared=1 sfx=454 score=1000`).
  - Auditoria REA PE v7 (`docs/rea-bugtoo-pe-imports-v7.json`, `ev_c4e21f3367602942e0c902647f1a1a856b9d4a96eae3395d7111cecd56b6747e`): **zero drift** (`4` DLLs, `121` imports, `0` delay imports, `imphash a5304815df9eb76bcf72436e3526c033`).

---

## §12 — Sprint 2: Refinos Marco C (Grok Bot), Mixer Polifônico 8 Vozes WinMM (Grok CLI — Marco E), Captura 6 Mundos (Marco F) e Transparência Color-Key VDP1 + Paleta Por Quad

- **Refinos Marco C (Grok Bot)**:
  - `src/core/duck_avi.c`: clamp do preditor luma/croma TM1 ampliado para `[0, 255]`, guarda `us_per_frame > 1000000u` e garantia de `44100u` para AVIs DK3 (`0x0062`).
  - `src/core/sndd_pcm.c`: guarda contra ponteiro nulo `if (!lay) return k_neutral;` e limpeza de contadores em `ton_sample_rate_from_layer`.
  - `tests/test_bmap_sprite.c` e `tests/test_duck_avi.c`: liberação garantida com `bt_sndd_free(&sndd)` nos caminhos de erro e asserções explícitas para PCM, faixa `[8000, 44100]` Hz, `us_per_frame > 0u`, `pcm_rate == 44100u` e presença de PCM estéreo.
- **Marco E — Mixer Polifônico WinMM de 8 Vozes (delegado ao Grok CLI, `task-1023`, `src/platform/host_audio.h/.c`)**:
  - Substituída a abertura de thread + `waveOutOpen` por SFX por um mixer de software persistente de **8 vozes** em `44100` Hz estéreo 16-bit sobre `waveOutOpen`, com inicialização preguiçosa (*lazy init* apenas quando não mutado), `CRITICAL_SECTION` + máquina de estados atômica e `g_sfx_play_users`, buffer máximo de `65536` amostras/voz (falas completas sem truncamento em 16k), resampling linear em ponto fixo `16.16`, *voice-stealing* do slot mais antigo, envelope linear de ataque/release de 32 amostras e `bt_audio_shutdown_sfx()`.
- **Marco F — Captura Visual nos 6 Mundos (`src/tools/bugtoo.c`)**:
  - Encerramento limpo do mixer SFX via `bt_audio_shutdown_sfx()` nos dois pontos de saída (`--check` e janela principal) e loop de captura `world1_desert.bmp` .. `world6_psych.bmp` avançando até `mode == BT_MODE_PLAYING && sf >= 12` em `--capture-dir`.
- **Correção VDP1 `SPD=0` Color-Key `0` e Paleta Por Quad (`src/core/bmap.h`, `src/core/bmap.c`, `tests/test_bmap_sprite.c`)**:
  - A inspeção visual das 6 capturas PNG revelou recortes opacos (azul/preto/magenta) sobre tumbas, tendas e arcos em `HAUNTED1`, `KARNIV1`, `SPACE1` e `PSYCH1`. Conferência direta em `0.BIN` (`FUN_06006b4c @ 0x06006B4C`) confirmou que `CMDPMOD` (`0x18A0` / `0x0888`) mantém o bit `SPD` (`0x0040`) zerado (índice `0` sempre transparente no hardware VDP1) e que `CMDCOLR` seleciona o banco de paleta por quad (`q->flags & 0x7F`).
  - Passou-se a armazenar `indices` (64×64 brutos), marcar `raw == 0` com `alpha = 0` sem contaminar `avg_rgba`, usar `q->flags & 0x7F` no `bt_bmap_render_z`, e testar transparência **antes** de atualizar `zbuf[pidx]` em `fill_tri_tex_z`. Teste sintético + verificação em `HAUNTED1.BFF` adicionados em `tests/test_bmap_sprite.c`.
- **Verificação Pós-Edição Final**:
  - Rebuild limpo (`--clean-first`) MSVC `/MT /W4 /WX` **0 warnings** (`build-static\bugtoo.exe` `330.752` B, SHA-256 `371C0674649FF33D4099052C88BA88475F90E96D69E1BECA8F34823F97C93AB6`).
  - **13/13 CTest aprovados** em `2,68 s`; `btverify --scan-assets` **97/97** (`70/70` BFF, `10/10` AVI); `bugtoo --check --autoplay --mute --save-dir build-static\check_save --capture-dir build-static\captures` (`frames=325 mode=8 stages_loaded=4 stages_cleared=1 avis=2 prgbs=1 backs=4 bmaps=1 sprites=35 sfx=454 duckplay=1 apc=1 actr=1 score=1000`).
  - Todas as **6 capturas PNG** (`world1_desert.png` .. `world6_psych.png`) reinspecionadas visualmente sem nenhum recorte chroma-key opaco.
  - Auditoria REA PE v8 (`docs/rea-bugtoo-pe-imports-v8.json`, `ev_887b4696321a9898cef4daecb6972c564c6a411a49ebda6044f78371b051fd98`): `4` DLLs, `122` imports (`+1` referente à `CRITICAL_SECTION` do mixer SFX), `0` delay imports, `imphash 4937de7d0578cd70a684b9800c33b59b`.

---

## §13 — Sprint 3: Núcleo Testável `bt_sfx_mixer` (Grok CLI — Marco G), Menu de Pausa, 3 Heróis e Câmera Anti-Oclusão (Marco H)

- **Marco G — Núcleo Puro `bt_sfx_mixer` + `tests/test_audio_mixer.c` (delegado ao Grok CLI, `task-1251`)**:
  - `src/platform/host_audio.h` & `src/platform/host_audio.c`: extraído o DSP de 8 vozes para a API pública independente de SO (`bt_sfx_mixer_create`, `bt_sfx_mixer_destroy`, `bt_sfx_mixer_play_pcm8`, `bt_sfx_mixer_render`, `bt_sfx_mixer_active_count`), reutilizada diretamente pelo backend WinMM sob `CRITICAL_SECTION`.
  - `tests/test_audio_mixer.c` + integração em `CMakeLists.txt`: suíte unitária sem dispositivo de áudio validando resampling linear `16.16` (`11025`/`22050` Hz → `44100` Hz, ajustado `drain_frames` para granularidade de 1 frame), envelope ataque/release de 32 frames, polifonia 8 vozes + saturação `[-32767, 32767]`, *voice-stealing*, `muted`/`vol == 0` e clipes longos (`32768` amostras).
- **Marco H — UX de Pausa, 3 Heróis & Câmera Anti-Oclusão (`src/core/game_state.h/.c`, `tests/test_game_state.c`)**:
  - Menu de Pausa interativo em jogo (`RESUME`, `OPTIONS`, `RESTART STAGE`, `RETURN TO TITLE`) com preservação do fluxo `OPTIONS → RETURN TO PAUSE`.
  - Perfis distintos para os 3 heróis em `step_playing`: `BUG` (base `6.5`/`12.0`), `MAGGOT DOG` (`7.4` velocidade + `+14.0` alcance melee) e `SUPERFLY` (`6.8` velocidade + glide aéreo `vy >= -1.8` segurando `BT_PAD_B`).
  - Câmera 3D anti-oclusão em `bt_game_render`: quando geometria `.BUM` bloqueia o Z-buffer na frente do tronco do herói (como a ponte inicial de `PSYCH 1`), reposiciona a câmera mais próxima e elevada (`dist = 135`, `cam_y = py + 148`, `pitch = -0.36`).
- **Verificação Pós-Edição Final**:
  - Rebuild limpo (`--clean-first`) MSVC `/MT /W4 /WX` **0 warnings** (`build-static\bugtoo.exe` `333.824` B, SHA-256 `D91D341B9E9CC06366257BB90D8394FAE5D262D252576E898FE2E4A40DEB90D3`).
  - **14/14 CTest aprovados** em `2,98 s` (incluindo `test_audio_mixer`); `btverify --scan-assets` **97/97** (`70/70` BFF, `10/10` AVI); `bugtoo --check --autoplay --mute --capture-dir` (`frames=325 mode=8 stages_cleared=1 sfx=454 score=1000`).
  - Inspeção visual da captura regenerada `world6_psych.png` confirmando Bug e inimigos visíveis à frente da ponte.
  - Auditoria REA PE v9 (`docs/rea-bugtoo-pe-imports-v9.json`, `ev_197fe60bbe7229db626e466cf642298aec74c34e79a3d3cf21afd4cc4678d1bb`): **zero drift vs v8** (`4` DLLs, `122` imports, `0` delay imports, `imphash 4937de7d0578cd70a684b9800c33b59b`).

---

## §14 — Sprint 4: Suíte `test_host_input` (Grok CLI — Marco I), Dano `BT_AI_HAZARD`, 6 Chefes e Menus Completos (Marco J)

- **Refinos Pré-existentes em Áudio (`src/platform/host_audio.c`, `tests/test_audio_mixer.c`)**:
  - Clareza do fold dual-mono (`stereo_on`) em `bt_sfx_mixer_render` e escopos em bloco / constante `PCM_SCALE` em `test_audio_mixer.c`.
- **Marco I — Suíte Unitária de Input Host + `saturn_pad` (`tests/test_host_input.c`, delegada ao Grok CLI, `task-1332`)**:
  - Validação completa e independente de dispositivo dos mapeamentos de teclado (`18` teclas mapeadas + `3` nulas), XInput (`11` bits digitais, triggers no limiar `64`/`65`, zona morta ±12000/±12001), WinMM joy (`terços X/Y`, faixas degeneradas, POV `0xFFFF`/`36000` + `8` direções, `7` máscaras) e máquina de estados multi-frame `bt_pad_reset`/`bt_pad_update`.
- **Marco J — Dano de Hazard, 6 Chefes & Cobertura Total de Menus (`src/core/game_state.c`, `CMakeLists.txt`, `tests/test_game_state.c`)**:
  - `src/core/game_state.c`: extraído helper `damage_hero(bt_game *g)` reutilizado no contato com inimigos e em `BT_AI_HAZARD` (respeitando `invuln_timer` e `fly_cheat`).
  - `CMakeLists.txt`: adicionada `test_host_input` ao `CTest` (totalizando **15 suítes**).
  - `tests/test_game_state.c`: limpeza hermética `remove(sav)` antes do `bt_game_init`, espião `spy_audio_cb`, testes para `BT_AI_HAZARD` + `invuln_timer`, todas as 5 linhas de `CHEAT.BFF`, navegação `TITLE → WORLDSEL → OPTIONS` com renders não pretos, e todos os **6 chefes** (`5, 57, 30, 58, 7, 60`) incluindo transição final `PSYCBOSS → WIN2.AVI`.
- **Verificação Pós-Edição Final**:
  - Rebuild limpo (`--clean-first`) MSVC `/MT /W4 /WX` **0 warnings** (`build-static\bugtoo.exe` `333.824` B, SHA-256 `90A22F573D2E38C125E848F6D788E058FD75CEF0A241817991E698985B42861B`).
  - **15/15 CTest aprovados** em `2,35 s` (incluindo `test_host_input` e `test_audio_mixer`); `btverify --scan-assets` **97/97** (`70/70` BFF, `10/10` AVI); `bugtoo --check --autoplay --mute` (`frames=325 mode=8 stages_cleared=1 sfx=454 score=1000`).
  - Auditoria REA PE v10 (`docs/rea-bugtoo-pe-imports-v10.json`, `ev_3610ec67bf8e27f7ac47fa86509de149faf0b1053960e88f68aa817795681baf`): **zero drift vs v9** (`4` DLLs, `122` imports, `0` delay imports, `imphash 4937de7d0578cd70a684b9800c33b59b`).

---

## §15 — Sprint 5: Fluxo `CONTINUE`/`GAMEOVER`, Gamepad Ao Vivo, Sync de Áudio/INI e Cobertura de Hubs/Bônus

- **Continue / Game Over (`src/core/game_state.h`, `src/core/game_state.c`)**:
  - Adicionados modos `BT_MODE_CONTINUE` (`id=55`, `CONTINUE.BFF`) e `BT_MODE_GAMEOVER` (`id=56`, `GAMEOVER.BFF`) com campos `continue_level_id` e `continue_cursor`.
  - Em `damage_hero`, quando `g->save.lives` chega a `0`, aciona `CONTINUE.BFF` (`YES - RETRY STAGE` restaura 3 vidas e recarrega a fase; `NO - GAME OVER` avança para `GAMEOVER.BFF` e retorna ao `TITLE`).
- **Loop Win32 Ao Vivo (`src/tools/bugtoo.c`)**:
  - Conectado `bt_host_input_joystick_buttons()` (XInput + WinMM) ao `pad` do loop principal.
  - Sincronização ao vivo de `game->volume` e `game->stereo_on` para `host_audio`, persistência em `bugtoo.ini` via `bt_config_save_ini` ao sair e ajuste `cap_seen[13]`.
- **Testes Integrados (`tests/test_game_state.c`)**:
  - Validação determinística do ciclo `vidas=0 → BT_MODE_CONTINUE → Retry → BT_MODE_GAMEOVER → BT_MODE_TITLE`.
  - Carregamento, step e renderização não-preta dos **6 hubs de mundo** (`40..45`), `RACING.BFF` (`31`), `SHOOT1.BFF` (`53`), `SHOOT2.BFF` (`54`) e `BONUS1..6` (`62..67`).
- **Verificação Pós-Edição Final**:
  - Rebuild limpo (`--clean-first`) MSVC `/MT /W4 /WX` **0 warnings** (`build-static\bugtoo.exe` `336.384` B, SHA-256 `E6E90987A3795E9D305226B130D239485C66F779DD6D17D89647687D366760D3`).
  - **15/15 CTest aprovados** em `3,91 s`; `btverify --scan-assets` **97/97** (`70/70` BFF, `10/10` AVI); `bugtoo --check --autoplay --mute` (`frames=325 mode=8 stages_cleared=1 sfx=454 score=1000`).
  - Auditoria REA PE v11 (`docs/rea-bugtoo-pe-imports-v11.json`, `ev_09e754c3998554c6fe8d337e9f4652dc8a12f560e0c0a3fc5140b4dc7e039cff`): **zero drift vs v10** (`4` DLLs, `122` imports, `0` delay imports, `imphash 4937de7d0578cd70a684b9800c33b59b`).

---

## §16 — Sprint 6 (`/goal`): Paleta `.3DD` Por Quad, Varredura Exaustiva dos 70 `.BFF`s + 10 `.AVI`s e Encerramento da Campanha

- **Paleta Por Quad em Modelos `.3DD` (`src/core/bmap.h`, `src/core/bmap.c`, `src/core/model_3dd.c`)**:
  - Adicionada `bt_bmap_draw_quad_bm_z(...)` passando `bm->palette`/`bm->pal_count` para `bmap_draw_quad_pal_z`, garantindo que `bt_model_3dd_render_z` respeite `q->flags & 0x7F` e color-key `0` sobre a paleta CRAM do estágio.
- **Varredura Exaustiva em `tests/test_game_state.c`**:
  - **70/70** estágios presentes na tabela de `0.BIN` (`0..72`, exceto `21=E3LEVEL.BFF` ausente do disco e `46/72` overlays AVI) carregados, avançados e renderizados com pixels válidos;
  - **10/10** arquivos `.AVI` (`0..9`) iniciados com vídeo não-preto e emissão confirmada de `BT_AUDIO_AVI_PCM16`;
  - Pouso físico em plataforma `.3DD` (`props_3dd[0]` em `DESERT1.BFF`) e encerramento completo `PSYCBOSS → WIN2.AVI → CREDITS.BFF → BT_MODE_COMPLETE → BT_MODE_TITLE`, com verificação de todos os tipos de áudio (`CDDA`, `SFX`, `AVI_PCM16`, `STOP`) via `spy_audio_cb`.
- **Verificação Pós-Edição Final**:
  - Rebuild limpo (`--clean-first`) MSVC `/MT /W4 /WX` **0 warnings** (`build-static\bugtoo.exe` `336.384` B, SHA-256 `E9E891818B042B035BD157DFE6C9C1AABF9262161F6E80F910250196E3B90A8D`).
  - **15/15 CTest aprovados** em `3,27 s`; `btverify --scan-assets` **97/97** (`70/70` BFF, `10/10` AVI); `bugtoo --check --autoplay --mute` (`frames=325 mode=8 stages_cleared=1 sfx=454 score=1000`).
  - Auditoria REA PE v12 (`docs/rea-bugtoo-pe-imports-v12.json`, `ev_d7ce6afe9ddb4816c4e4680af12e7b7f9fb409983bcb7f0b2e9126b133a5711a`): **zero drift vs v11** (`4` DLLs, `122` imports, `0` delay imports, `imphash 4937de7d0578cd70a684b9800c33b59b`).

---

## §17 — Sprint 7: Logo/Ícone Win32 + Validação Silenciosa no Beetle Saturn (`mednafen_saturn_libretro.dll`)

- **Ícone Win32 & Banner SVG (`src/platform/bugtoo.ico`, `src/platform/bugtoo.rc`, `docs/bugtoo-logo.svg`, `README.md`)**:
  - Embutido ícone multi-resolução (`16×16`, `32×32`, `48×48`) no `bugtoo.exe` via `LoadIconA(..., MAKEINTRESOURCEA(101))` (`REA PE v13`: `ev_2c80efc443d2f26eda55dd91b7b2d74bd7e47cf31218abded768b1555401de08`, `351.744` B, `123` imports, `0` delay imports).
- **Testes Silenciosos em Emulador Sega Saturn (`RetroArch 1.22.2` + `mednafen_saturn_libretro.dll`)**:
  - Executado em modo totalmente silencioso (`video_driver="null"`, `audio_driver="null"`, `-WindowStyle Hidden`, `--max-frames-ss`) usando a BIOS `D:\Emulation\bios`, capturando referência real nos frames `360` (BIOS), `1200` (`SegaSoft`), `1900`/`3200`/`3800`/`4400`/`5600` (`INTRO2.AVI` TM1) e `6600` (`TITLE.BFF`).
  - A comparação contra `f=6600` mostrou os 3 heróis (`magtitl.spr`, `bugtitl.spr`, `suptitl.spr`) pousados simultaneamente sobre `B`, `u`, `G` do logo VDP2 `Bug Too!`. Atualizada `BT_MODE_TITLE` em `src/core/game_state.c` para reproduzir exatamente essa composição acima do menu nativo.
- **Verificação Pós-Edição Final**:
  - Build MSVC `/MT /W4 /WX` **0 warnings**; **15/15 CTest** aprovados em `5,98 s`; `bugtoo --check --capture-dir` validado visualmente em `title_logo_updated.png`.

---

## §18 — Sprint 8: Paridade de Jogabilidade no Saturn Real + Joysticks Modernos (`Raw Input + hid.dll`)

- **Teste de Jogabilidade Comparativo (ROM `mednafen_saturn_libretro.dll` vs Port `bugtoo.exe`, commit `e88455e`)**:
  - Fluxo completo injetado quadro a quadro na ROM (`f=6600..11050`): `TITLE.BFF` → `START GAME` → `ONE PLAYER` → `SELECT HERO` → `SAVE GAME FILE CREATED` → Hub `WEEVIL DEAD` → `WEEVIL DEAD 2 SCENE 1 LOADING` → `HAUNT1.BFF` jogável (caminhada, ações e `PAUSE`), validando paridade 3D/2D com `port_world2_haunted.png` e promovendo todas as **18 linhas** de `docs/coverage.md` para **validado**.
- **Suporte Nativo a Joysticks Modernos (commit `f8be420`, `src/platform/host_input.c/.h`, `src/tools/bugtoo.c`, `tests/test_host_input.c`)**:
  - Adicionado **Windows Raw Input + `hid.dll`** (`WM_INPUT` + *hot-plug* `WM_INPUT_DEVICE_CHANGE`), ignorando dispositivos XInput (`IG_`) para evitar duplicidade com `XInputGetState` e mantendo fallback WinMM (`joyGetPosEx`).
  - Perfis automáticos por `VID/PID` (`bt_host_input_hid_profile` / `bt_host_input_map_hid`): **Sony DualShock 4 / DualSense (`0x054C`)**, **Nintendo Switch Pro / Joy-Con / NSO (`0x057E`)** e **HID genérico (8BitDo / Logitech / USB HID)**, com *hat switch* 8 direções (`0..7` e `1..8`), gatilhos analógicos e *deadzone* de 25% normalizada.
  - Build MSVC `/MT /W4 /WX` **0 warnings** e **15/15 CTest** aprovados em `4,19 s` (incluindo `test_map_hid` em `test_host_input`).

---

## §19 — Sprint 9: Paridade Saturn 30 Hz, TM1 16-bit Real, Controles Originais & Ordem Weevil Dead 2

- **Decoder Duck TrueMotion 1 (TM1) 16-bit RGB555 Real (commits `5da15c2`, `1c23b5c`, `src/core/duck_avi.c`, `src/core/game_state.c`, `tests/test_duck_avi.c`)**:
  - Substituído o stub de `decode_tm1_frame` pelo decoder TM1 16-bit RGB555 real utilizando o *codebook* de 808 bytes extraído de `DUCKPLAY.BFF`, decodificação de blocos 4×4 via `mb_change_bits` e *blit* direto de `avi.rgba` com stride `BT_FB_W` em `BT_MODE_FMV`.
  - Validado em `tests/test_duck_avi.c` com **0 pixels divergentes** em relação à captura de referência `intro2_ref_f21.png` do Saturn real, promovendo `Imagem` de `FMV DUCK TM1 + 0x0062 DK3 AVI` para **validado** em `docs/coverage.md`.
- **Ordem de Campanha, Vidas, Controles & Apresentação Saturn (commit `496ecd0`, `src/core/level_catalog.c`, `src/core/save_bup.c`, `src/platform/host_input.c`, `src/tools/bugtoo.c`, `tests/test_host_input.c`)**:
  - Reordenada a campanha em `k_campaign` / `k_worlds` para a sequência original do Saturn iniciando em **Weevil Dead 2** (`HAUNT` → `DESERT` → `SPACE` → `KARNIVAL` → `WATER` → `PSYCH`), e restaurado o padrão de **3 vidas** em `save_bup.c`.
  - Alinhado o mapeamento de controles Saturn (`C`=Jump, `Z`=Run, `L/R`=Crouch, `A/B`=Spit, `START`=Pause) em `host_input.c` + `test_host_input.c`, e adicionado *letterboxing* **4:3** com *frame pacing* **60 Hz** em `bugtoo.c`.
- **Paridade de Física 30 Hz, Entidades & Autoplay (commits `608fb09`, `5aa2797`, merge `33b4343`, `src/core/game_state.h/.c`, `tests/test_game_state.c`)**:
  - Ajustada a física em `step_playing` para paridade Saturn **30 Hz** (spit/float/crouch), spawn em `DESERT1`, limites de entidades **512/128/256**, renderização FMV/menu e navegação de *autoplay* compatível tanto com `HAUNTED 1` (fase 1 do Saturn) quanto com `DESERT 1`.
- **Verificação Pós-Edição Final (commit `33b4343`)**:
  - Build MSVC `/MT /W4 /WX` **0 warnings**; **15/15 CTest** aprovados; `btverify --scan-assets` **97/97** (`70/70` BFF, `10/10` AVI); `bugtoo --check --autoplay --mute` aprovado.

---

## §20 — Sprint 11: Paridade de Movimento em Grade 64u, Câmera Anti-Oclusão, Hubs, BUG CRUSH, Códigos de Pausa e HUD Saturn

- **Física 64u, Raycast BMAP, Spawns `0.BIN`, 2-C Float & `KARNIV3` (commit `d488dd5`, `src/core/bmap.c/.h`, `src/core/game_state.c/.h`)**:
  - Movimento com *snap* em grade de **64u**, flutuação **2-C** (*2-C float*) e ampliação de `BT_MAX_ENEMIES=256` para comportar os **178** inimigos de `KARNIV3`.
  - Adicionados `bt_bmap_raycast` e `bt_bmap_wall_blocked` em `bmap.c/.h` para câmera 3D anti-oclusão e colisão de parede (validada em parede de `DESERT1` em `x=2336`).
  - Carregamento da tabela de spawn por fase a partir de `0.BIN @ 0x06046340` (incluindo `HAUNTED1 (32,128,288)`), além de `hero_packs[]` e sequência/aviso `BUG CRUSH`.
- **HID `BT_PAD_Z`, Hubs na Campanha & Correções GCC `-Werror` (commit `4b329d7`, `src/platform/host_input.c`, `src/platform/config.c`, `src/core/duck_avi.c`, `src/core/level_catalog.c/.h`, `tests/test_host_input.c`, `tests/test_level_catalog.c`)**:
  - Mapeamento HID de `BT_PAD_Z` nos perfis Sony (`0x054C`), Nintendo (`0x057E`) e HID genérico.
  - Fluxo completo de **30 estágios** iniciando pelos hubs via `bt_campaign_full_order()`.
  - Correções de compatibilidade GCC `-Werror` em `duck_avi.c`, `config.c` e `tests/test_game_state.c`.
- **Polimento UI/HUD Saturn, Códigos de Pausa & Autoplay `DESERT1` (commit `8a75470`, `src/core/game_state.c/.h`, `tests/test_game_state.c`)**:
  - Menu Title de 2 itens (`START GAME`/`OPTIONS`), seleção `1 PLAYER`/`2 PLAYERS`, aviso `"SAVE GAME FILE CREATED"`, remoção de textos de debug e `GAMEOVER` com `theend.spr` + `bugass.spr`.
  - Suporte a todos os **19** códigos de pausa originais de `0.BIN` (incluindo `LAZYWEASEL`).
  - HUD estilo Saturn no canto inferior esquerdo/direito sem barra superior nem caixas de debug, e ajuste de *autoplay* em `DESERT1`.
- **Verificação Pós-Edição Final (commit `8a75470` / `main`)**:
  - Build limpo MSVC x64 Release `/W4 /WX`: **53/53** alvos, **0** warnings.
  - **CTest**: **15/15** aprovados (`3.34 sec`).
  - **`btverify`**: **97/97** (`70/70` BFF, `10/10` AVI, `11/11` faixas de áudio).
  - **`bugtoo --check`**: `frames=143 mode=6 stages_loaded=4 stages_cleared=1 avis=2 prgbs=1 backs=4 bmaps=2 sprites=54 sfx=2 duckplay=1 apc=1 actr=23 score=1000`.

---

## §21 — Sprint 12: Paridade Visual Saturn (Hubs, Título, Select Hero, Pausa, HUD com Sprites, Câmera e Boot `LEGALS.BFF`)

- **Animações `.SEQ` Reais, Câmera Anti-Zoom & Direção Relativa à Câmera (commits `cd6ad80`, `0df4865`, `src/core/bmap.c/.h`, `src/core/game_state.c`, `docs/rea-bugtoo-pe-imports-v14.json`)**:
  - `current_hero_frame` passou a usar os índices reais de `.SEQ` (`3..5` walk, `15..17` run, `6..8` jump, `12..14` spit, `18..20` float, `23..25` crouch) com `dir_off` relativo à câmera (`v_fwd`/`v_side` via `cam_yaw`).
  - Adicionado `bt_bmap_raycast_walls` em `bmap.c/.h` para evitar zoom súbito em pisos/props, com enquadramento da câmera em `+78.0f` e `pitch=-0.14f`.
  - Registrado envelope REA PE-imports v14 (`docs/rea-bugtoo-pe-imports-v14.json`).
- **Paridade Saturn em Hubs, Título, Select Hero, Pausa e HUD com Sprites Reais (commit `886f0d8`, `src/core/game_state.c/.h`, `tests/test_game_state.c`)**:
  - **Hubs (`BT_KIND_WORLD_SEL`)**: HUD suprimido no hub, fundo VDP2 `BACK` do castelo centralizado, `HauntFce.spr`/`HauntJaw.spr` renderizados no arco do hub e entrada direta no estágio ao confirmar próximo ao marcador (`flags == 1`).
  - **Título, Select Hero e Pausa**: `TITLE` com heróis sobre `B u g` sem caixa opaca; tela dedicada `SELECT HERO:` com `titldrop.bgr` + `PLAYER 1`/`PLAYER 2`; overlay de pausa com `Pause.spr` sem caixa opaca central.
  - **HUD em Jogo**: uso de sprites reais (`lifeicon`/`lifemag`/`lifesup` + sprites de coletáveis) no lugar de placeholders geométricos.
- **Boot `LEGALS.BFF` Animado, `rtalogo.snd` e Timeout `560f` (commit `1a12372`, `src/core/game_state.c`, `tests/test_game_state.c`)**:
  - `BT_MODE_LEGALS` reproduz a animação de 61 frames de `rtlogo.spr` (`bt_sprite_seq_frame` com `mode_timer`), decodifica e toca o SFX *one-shot* `rtalogo.snd` (`20484` Hz PCM8, tag `"ONE\0"`) e estende o timeout automático para `560` frames.
- **Verificação Pós-Edição Final (commit `1a12372`)**:
  - Build limpo MSVC x64 Release `/MT /W4 /WX`: **53/53** alvos, **0** warnings.
  - **CTest**: **15/15** aprovados (`3.54 sec`).
  - **`btverify`**: **97/97** (`70/70` BFF, `10/10` AVI, `11/11` faixas de áudio).
  - **`bugtoo --check`**: `frames=143 mode=6 stages_loaded=4 stages_cleared=1 avis=2 prgbs=1 backs=4 bmaps=2 sprites=54 sfx=3 duckplay=1 apc=1 actr=23 score=1000`.
  - **REA PE-imports v15** (`docs/rea-bugtoo-pe-imports-v15.json`): `ev_150a036bd89a47d6f5fd4cda560d6e95d22ca4807cb6a948da5a05d896392328`.

---

## §22 — Sprint 13: Curadoria de Jogabilidade, Orientação 3-Heróis, Áudio SCSP/WinMM, Fonte 3D `bugtext.spr`, VDP2 `cath7c.bgr`, `HauntFce.spr` e Modo 2 Jogadores

- **Navegabilidade 58/58, Orientação 4-Direções nos 3 Heróis & Overhaul de Áudio (commits `ec55f66`, `e5d75bb`, `b55faaa`, `bac4ad3`, `0dbbf47`, `src/core/game_state.c/.h`, `src/core/aiai.c`, `src/core/sndd_pcm.c`, `src/core/audio_mixer.h`, `src/platform/host_audio.c/.h`, `src/main.c`)**:
  - **58/58 fases navegáveis (`stuck=0`)**: guarda de parede fora do centro em `can_step_to()`, acompanhamento suave de descidas (`down_slope` até `-20u`), parada no tile `64u` mais próximo, movimento cardinal 4 direções e segurança de borda em hubs (`is_hub`).
  - **Orientação dos 3 Heróis (`bug.spr`, `maggot.spr`, `superfly.spr`)**: verificado visualmente que todas as tripletas `.SEQ` seguem `(0=BACK/+Z, 1=FRONT/-Z, 2=SIDE/+X com flip_x)`; adicionado `facing_dir` persistente em `bt_game`.
  - **Áudio SCSP & WinMM**: eliminado *SFX spam* (`310` SFX/120f → `2` SFX/120f) via *culling* espacial `<=380u` e deduplicação em `aiai.c`, *cooldown* `10f` por clip e *throttle* `18f` de AI SFX; corrigido pitch neutro `0x3C` (`11025 Hz`) e recuperação de vozes `PEON` (`lay[2] & 0x80`, `HAUNTED1` `53 → 59` clips) em `sndd_pcm.c`; elevado `SFX_MAX_SAMPLES` para `262144` (`rtalogo.snd`); adicionado `bt_audio_clear_sfx()` nas transições; substituído `waveOutSetVolume` em `host_audio.c` por escalonamento PCM em software (CD-DA, FMV PCM16, SFX) com suporte real a volume/mute/mono-estéreo.
- **Paridade Visual Saturn (`bugtext.spr`, `HauntFce.spr`, `BACK` VDP2) & Alternância 2 Jogadores (`src/core/sprite_gra.c`, `src/core/back_vdp2.c`, `src/core/game_state.c/.h`, `tests/test_game_state.c`)**:
  - **Fix global do *overshoot* de 1 byte em `bt_sprite_decode_frame()` (`sprite_gra.c`)**: o packer original Realtime Associates emite 1 byte `0x00` extra ao final de ~18% dos sprites `mode=3`; alocar `npix + 64` e validar `got >= npix` recuperou **67/67** glifos não vazios de `bugtext.spr`, **16/16** frames de `HauntFce.spr` (`aid=84`), **15/15** de `HauntJaw.spr` (`aid=182`) e **391+** frames de inimigos/props antes invisíveis.
  - **Fonte 3D verde original `bugtext.spr`**: implementado `draw_bugtext_centered()` com kerning proporcional (`ch - 33`) para `PRESS START`, `START GAME`, `OPTIONS`, `1 PLAYER`, `2 PLAYERS`, `SELECT HERO:` e `PLAYER 1`/`PLAYER 2`.
  - **Composição VDP2 `BACK` (`back_vdp2.c`)**: detectada ordem *sky-first* em `HAUNTED`/`HAUNTSEL`, `GARDEN` e `SPACE` (revelando a catedral gótica roxa `cath7c.bgr` sobre `sky02f.bgr` e `haunt.bgr`, `tutbck4.bgr` sobre `sky.bgr`, e `earth.bgr`/`earthglw.bgr` sobre `space4.bgr`), suprimindo planos RBG0 auxiliares opacos (`cld1.bgr`/`gardwtr.bgr`) e alinhando `cath7c.bgr` (`sy=34`) e escala de `HauntFce.spr` (`240/depth`) em `HAUNTSEL.BFF`.
  - **Modo 2 Jogadores (`player_count == 2`)**: seleção sequencial de herói para P1 e P2 em `SELECT HERO:`, estados independentes (`p_hero[2]`, `p_lives[2]`, `p_score[2]`, `p_coins[2]`), alternância automática de turno após perda de vida (`BUG CRUSH`), indicador `P1`/`P2` no HUD + banner `PLAYER X READY!`, e `CONTINUE` apenas quando ambos zeram as vidas.
- **Verificação Pós-Edição Final (build limpo `--clean-first`)**:
  - Build MSVC x64 Release `/MT /W4 /WX` (`--clean-first`): **53/53** alvos, **0** warnings (`build-static/bugtoo.exe`: `392.192` B, SHA-256 `91AF650580ED74FC889DA3C9CBFEDF3171C7D097BC5F8EEDFA3AD7BB8EBB0717`).
  - **CTest**: **15/15** aprovados (`4.59 sec`), incluindo cobertura de `bugtext.spr` (67/67), `HauntFce.spr` (16/16), `HauntJaw.spr` (15/15) e alternância 2P em `test_game_state`.
  - **`btverify`**: **97/97** (`70/70` BFF, `10/10` AVI, `11/11` faixas de áudio).
  - **`bugtoo --check`**: `frames=143 mode=6 stages_loaded=4 stages_cleared=1 avis=2 prgbs=1 backs=4 bmaps=2 sprites=54 sfx=2 duckplay=1 apc=1 actr=23 score=1000`.
  - **REA PE-imports v16** (`docs/rea-bugtoo-pe-imports-v16.json`): `ev_563d71cfe0f10b51de1adef6c3c98e94246b25f11e52f4887d66d52c10a028b1` (`4` DLLs nativas Windows, `130` imports — `waveOutSetVolume` removido, `0` delay imports, `imphash 7e882fee06e76067945ce7bd85483f5e`).

---

## §23 — Sprint 14: HUD Saturn Nativo (`health.spr` + `cnumbers.spr`), VFX Reais (`spit.spr`/`poof.spr`/`sparkle2.spr`), Eliminação de 113 Inimigos Fantasma & Patrulha Terrestre

- **Eliminação de Inimigos Fantasma & Coletáveis Específicos por Herói (`src/core/aiai.c`, `src/core/game_state.c/.h`)**:
  - Auditoria nas 6 fases de abertura revelou **113 atores não visuais** classificados erroneamente como `BT_AI_ENEMY` (causando dano invisível ao jogador): câmeras (`DESCAMRA`/`SPCCAMRA`/`KRNCAMRA`), volumes invisíveis (`GRAVINVI`/`INVISAP1`/`SPCINVI1`/`K1INVSAP`/`P1INVSAP`) e pickups 1UP (`LIFEICON` `aid=32`).
  - Reclassificados em `bt_aiai_classify_name()` (`CAMRA`/`CAMERA` em filename+actor_name, `INVI`/`INVS`, `DEMO`, `CONTINUE` → `BT_AI_UI`; `LIFEICON` → `BT_AI_HEART` dando `+1 vida` e `+1000` pts) e bloqueado o spawn de inimigos sem sprite nem `.3DD` fora de chefes (**0 inimigos fantasma** nos 6 hubs e 6 mundos).
  - `bt_game_find_actor_sprite()` passou a consultar `g->hero_packs[0..active_hero_pack_count-1]` (exceto `aid=1`), habilitando sprites reais específicos de cada herói: `crystal.spr`/`bone.spr`/`mrrbal2.spr` (`aid=30`), `crysexp.spr`/`boneexp.spr`/`mrrblexp.spr` (`aid=31`), `lifeicon.spr`/`lifemag.spr`/`lifesup.spr` (`aid=32`) e `banshee.spr`/`bnshmggt.spr`/`bnshsupr.spr` (`aid=60`).
- **HUD 100% Saturn & Partículas/Projéteis Reais (`src/core/game_state.c/.h`)**:
  - **HUD inferior-esquerdo**: frasco de vidro real `health.spr` (`aid=179`, frame 0) com enchimento dinâmico verde (e vermelho em HP crítico) de Bug Juice + dígitos 3D azuis reais `cnumbers.spr` (`aid=321`) para vidas (com indicador `P1`/`P2` em modo 2 Jogadores).
  - **HUD inferior-direito**: sprite giratório real do coletável do herói (`crystal`/`bone`/`mrrbal2`) + dígitos 3D azuis `cnumbers.spr` para coletáveis e pontuação (`draw_cnumbers()`), eliminando o texto ASCII pequeno do HUD.
  - **Projéteis, Sombra & VFX**: substituído quadrado verde de cuspe por `spit.spr` (`aid=95`), removida a barra amarela de debug de ataque, aplicada sombra oval semitransparente estilo VDP1 sob o herói e adicionado pool `bt_vfx[16]` exibindo `poof.spr` (`256`), `sparkle2.spr` (`294`), `crysexp.spr` (`31`) e `heartexp.spr` (`39`) em impactos e coletas.
- **Spawn sem Deriva Ociosa & Patrulha Terrestre de Inimigos (`src/core/game_state.c`)**:
  - Ajuste do *grid-settle* de 64u para atuar somente no eixo efetivamente caminhado (`grid_dir_x`/`grid_dir_z != 0`), eliminando o deslize ocioso `+Z` e giro para trás no spawn de `DESERT1 (2272,256,128)`, `WATER1` e `PSYCH1`.
  - Inimigos terrestres (`E->grounded`) agora respeitam paredes (`bt_bmap_wall_blocked`), invertem direção em beiradas sem piso e acompanham rampas suavemente.
- **Verificação Pós-Edição Final (build limpo `--clean-first`)**:
  - Build MSVC x64 Release `/MT /W4 /WX` (`--clean-first`): **53/53** alvos, **0** warnings (`build-static/bugtoo.exe`: `396.800` B, SHA-256 `C63759FB1F45EB7330D78925341DAEA35C6390B18522BFBC385DB7309839532E`).
  - **CTest**: **15/15** aprovados (`3.93 sec`), incluindo verificação de zero inimigos fantasma, zero deriva ociosa em `DESERT1` e resolução de sprites HUD/VFX/`hero_packs[]` em `test_game_state`.
  - **`btverify`**: **97/97** (`70/70` BFF, `10/10` AVI, `11/11` faixas de áudio).
  - **`bugtoo --check`**: `frames=143 mode=6 stages_loaded=4 stages_cleared=1 avis=2 prgbs=1 backs=4 bmaps=2 sprites=54 sfx=2 duckplay=1 apc=1 actr=23 score=1000`.
  - **REA PE-imports v17** (`docs/rea-bugtoo-pe-imports-v17.json`): `ev_16f95f870f23fa0e608988f042acc59f3799fe7b31002eaf5ac746b0f48346f9` (`4` DLLs nativas Windows, `130` imports, `0` delay imports, `imphash 7e882fee06e76067945ce7bd85483f5e`, zero drift de imports vs v16).

---

## §24 — Sprint 15: Auditoria 6/6 Chefes & 60/60 Fases, `hurt_timer` em Chefes, `points.spr` Ascendente & Menus 3D `bugtext.spr`

- **Auditoria Completa de 60 Fases Jogáveis & 6 Chefes (`src/core/game_state.c/.h`, `tests/test_game_state.c`)**:
  - Varredura de todas as 60 fases jogáveis (`BT_KIND_WORLD_SEL`/`STAGE`/`BOSS`/`BONUS`) confirmou **0 estágios sem som** (`snd0=0`, `58..60` clips em cada fase) e isolou **8 inimigos fantasma remanescentes em `SPACEBOS.BFF`** (`lids 7 e 52`, `en=10 miss=8`).
  - Removida a exceção `!is_boss` ao filtrar atores sem sprite nem `.3DD` em `populate_stage_entities()`, zerando inimigos fantasma em **60/60** fases jogáveis (`ghost_stages=0`), com inicialização explícita de `grounded=1` e `hurt_timer=0` no fallback de chefes.
  - Adicionado `hurt_timer` (`20` frames) com piscar visual em inimigos/chefes para impedir abate instantâneo em múltiplos frames consecutivos, barra de HP emoldurada para chefes e `sync_active_player_save(g)` em `complete_current_stage()` para consistência de placar/coletáveis no modo 2P.
- **Popups de Pontuação `points.spr` & Polimento de Menus Saturn (`src/core/game_state.c/.h`)**:
  - Adicionados `vy` e `seq_idx` em `bt_vfx` + `spawn_vfx_ex()`: coletas (`100`/`250`/`1000`) e abates (`250`/`2500`) disparam `points.spr` (`aid=174`) ascendente usando sequências reais `.SEQ`.
  - Cabeçalhos de `WORLD SELECT`, `OPTIONS`, `STAGE CLEAR!` e `CONTINUE?` atualizados para `draw_bugtext_centered()` (com fallback automático quando `bugtext.spr` não está carregado) e dígito regressivo de `CONTINUE?` via `draw_cnumbers()`.
- **Verificação Pós-Edição Final (build limpo `--clean-first`)**:
  - Build MSVC x64 Release `/MT /W4 /WX` (`--clean-first`): **53/53** alvos, **0** warnings (`build-static/bugtoo.exe`: `398.848` B, SHA-256 `58EC6767C60A9AC2350B6347F53F08FA340F086EE0767B50CF0BF943EDD94572`).
  - **CTest**: **15/15** aprovados (`2.81 sec`), cobrindo zero inimigos fantasma nos 6/6 chefes, `hurt_timer` em `DSUBOSS` e spawn de VFX na coleta em `DESERT1`.
  - **`btverify`**: **97/97** (`70/70` BFF, `10/10` AVI, `11/11` faixas de áudio).
  - **`bugtoo --check`**: `frames=143 mode=6 stages_loaded=4 stages_cleared=1 avis=2 prgbs=1 backs=4 bmaps=2 sprites=54 sfx=2 duckplay=1 apc=1 actr=23 score=1000`.
  - **Auditoria visual pós-fix (`bosses_sheet_v7_after.png`)**: `6/6` arenas de chefes limpas, **0** barras flutuantes fantasma em `SPACEBOS` (`en=10 → 2`, `miss=0`).
  - **Nota de auditoria**: em `audit_sprint15`, `GARDEN1 (3)` reportou `gnd=0` (`pos=(9696,192,1696)`) junto com `FALLING2 (33)` e `BONUS1..6 (62..67)` (fases de queda livre/bônus); `GARDEN1` mantida para investigação dedicada caso necessário.
  - **REA PE-imports v18** (`docs/rea-bugtoo-pe-imports-v18.json`): `ev_4e192f70cb6beb50c4f55ace855a3318497e98268d045154ecb6e49379837621` (`4` DLLs nativas Windows, `130` imports, `0` delay imports, `imphash 7e882fee06e76067945ce7bd85483f5e`, zero drift vs v17).

---

## §25 — Sprint 16: Spawn Aterrado 59/60 (`GARDEN1` + `BONUS1..6`) & Telas Saturn Autênticas (`LEVSCORE`/`CONTINUE`/`GAMEOVER`/`COMPLETE`/`PAUSE`)

- **Correção de Spawn no Frame 1 (`72aec9c`, origem `spawn-fix` `321a082`)**:
  - `src/core/game_state.c` e `tests/test_game_state.c`: **59/60** fases jogáveis `BMAP` agora nascem aterradas (`grounded=1`) no frame 1 — incluindo `GARDEN1` e `BONUS1..6` — sem regressões em `HAUNTED1` ou `DESERT1`; apenas `FALLING2` (lid `33`, queda livre intencional) permanece no ar.
- **Telas Saturn Autênticas & Suíte `test_ui_screens` (`43f9167`, origem `ui-screens` `ee437b1`)**:
  - `src/core/game_state.c`, `CMakeLists.txt` e novo teste `tests/test_ui_screens.c`:
    - **`LEVSCORE`**: `bugship1.spr` + `bugtext.spr`.
    - **`CONTINUE`**: `producer.spr` + `continue.spr` + `yesno.spr` + `cnumbers.spr`.
    - **`GAMEOVER`**: `theend.spr` + `bugass.spr` completo (`320×174`).
    - **`COMPLETE`**: fonte 3D verde-dourada biselada.
    - **`PAUSE`**: `Pause.spr` em escala `1.0x` e sem barra inferior de debug.
- **Verificação Pós-Integração na `main` (build limpo `--clean-first`)**:
  - Build MSVC x64 Release `/MT /W4 /WX` (`--clean-first`): **55/55** alvos, **0** warnings (`build-static/bugtoo.exe`: `402.432` B, SHA-256 `CF92333E9722138EC23D812043ED6F2044E9BA83DAC48AD789F9E22BAD607E00`).
  - **CTest**: **16/16** aprovados (`4.15 sec`, incluindo `test_ui_screens` em `0.08 sec`).
  - **`btverify`**: `btverify: MK-81040 V1.000 (BUG TOO!): 97/97 checks passed, 11/11 audio tracks` / `btverify: BFF parsed 70/70, AVI headers 10/10`.
  - **`bugtoo --check`**: `bugtoo --check: frames=143 mode=6 stages_loaded=4 stages_cleared=1 avis=2 prgbs=1 backs=4 bmaps=2 sprites=54 sfx=2 duckplay=1 apc=1 actr=23 score=1000`.
  - **REA PE-imports v19** (`docs/rea-bugtoo-pe-imports-v19.json`, UTF-8 sem BOM): `ev_40addd295b5bc32700e53653b0f452940c55e2677d04ae03c92dab07668ff89c` (`4` DLLs nativas Windows, `130` imports, `0` delay imports, `imphash 7e882fee06e76067945ce7bd85483f5e`, zero drift vs v18).
