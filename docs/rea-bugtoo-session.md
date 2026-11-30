# REA + Ghidra Session — Bug Too! (USA, MK-81040 V1.000)

## 1. REA CLI Evidence (Windows x64)

Ambiente verificado via `rea doctor --client antigravity --json` (`rea@6.8.0`):
- **Ghidra 12.1.4** saudável em `C:\Users\jneom\Tools\ghidra_12.1.4_PUBLIC` (JDK 21.0.12.1 + `decompile.exe` win_x86_64).
- **MCP REA** não estava registrado na sessão ativa do cliente (`registration:antigravity = missing`); o trabalho foi conduzido via **REA CLI** (`rea inspect-byte-entropy`, `rea inspect-artifact`) e **Ghidra Headless local** (`SuperH:BE:32:SH-2`), preservando rigorosamente a separação entre Evidência REA e decompilação local no Ghidra (mesma disciplina de `MrBones-Sega-Saturn/docs/rea-runway-session.md`).

| Operação REA CLI | Alvo | Resultado | Evidence ID / Artefato |
|---|---|---|---|
| `rea inspect-byte-entropy` | `0.BIN` (277.564 B) | **Observado**: `file_entropy = 6.7787`; bloco de código SH-2 (`0x00000..0x38000`, entropia ~6,0–7,0) e região de dados/tabelas (`0x38000..0x43C3C`, entropia ~2,0–4,8) | `ev_28cace414ed02a50f21b27c51a1dfac6fa21363c733c84c4924e58e6186c3e3e` (`docs/rea-0bin-entropy.json`) |
| `rea inspect-byte-entropy` | `DESERT1.BFF` (3.077.684 B) | **Observado**: blocos de alta entropia (>7,2) confirmando sub-chunks comprimidos (`PRGB`, `BMAP`, `BUGG`/`ACTR`) e regiões de baixa entropia (<1,0) | `docs/rea-0bin-entropy.json` / saída da sessão |
| `rea inspect-artifact` | `0.BIN` (SH-2 raw) | **Recusado** (`target_unavailable / file_format_rejected`: binário bruto sem cabeçalho ELF/PE/Mach-O) | `docs/rea-0bin-artifact.json` |
| `rea inspect-byte-entropy` | `DUCKPLAY_LBIN.bin` (`duck5.bin`, 136.236 B) | **Observado**: `file_entropy = 6.9275`, SHA-256 `bb7f32341971750a455f447422f0bfe865857e758509bec7094277ffc453c2d7`; tabelas TM1 localizadas em `0x20768..0x207c8` | `ev_86fce58d65261531a2f750f05b2ad5afa8c370a93fe7055a2ce2def887341b19` (`docs/rea-duckplay-entropy.json`) |
| `rea inspect-pe-imports` | `build-static/bugtoo.exe` v1 (PE x86_64) | **Observado**: `examined_dlls = 4` (`USER32.dll`, `GDI32.dll`, `WINMM.dll`, `KERNEL32.dll`), `imports = 121`, `delay_imports = 0` | `ev_7732c26aba292f2b507c3a54062f7b957fde38ce0eece359c4f15f216738e3c5` (`docs/rea-bugtoo-pe-imports.json`) |
| `rea inspect-pe-imports` | `build-static/bugtoo.exe` v2 pós-Fase 5 (PE x86_64) | **Observado**: zero drift de importações (`examined_dlls = 4`, `imports = 121`, `delay_imports = 0`, SHA-256 `e6e90725e7b8fca9...`) | `ev_e164b83a884966204398a9e8a5be60ae6a78f0a66395b0e84107655daa46eb5e` (`docs/rea-bugtoo-pe-imports-v2.json`) |
| `rea inspect-byte-entropy` | `DESERT1.AIB` (51.228 B) | **Observado**: `file_entropy = 3.378` (diretório de `0x7D0` bytes + 47 scripts `-AICODE-` de baixo/médio conteúdo entrópico) | `ev_138f8114edb42a29f43530dc702784c39980051744da58ff44c3b1beeb039ac0` (`docs/rea-aiai-entropy.json`) |
| `rea inspect-pe-imports` | `build-static/bugtoo.exe` v3 pós-Passo 5.5A (PE x86_64) | **Observado**: `300.032` B, SHA-256 `7bc2332f310813311b34d898d7531fe15e185b2b46f02e16825b5cb5466afbc4`, zero drift vs v2 (`examined_dlls = 4`, `imports = 121`, `delay_imports = 0`, `imphash = a5304815df9eb76bcf72436e3526c033`) | `ev_8ee5a24162aedb79e73b9539e383722c094eaea49447f4857333e643096144ab` (`docs/rea-bugtoo-pe-imports-v3.json`) |
| `rea inspect-pe-imports` | `build-static/bugtoo.exe` v4 pós-Passo 5.5B (PE x86_64) | **Observado**: `316.928` B, SHA-256 `04308b638e85c54c561e2dfa948558487c57afe1015595765fcef8aa1ef0b8c8`, zero drift vs v3 (`examined_dlls = 4`, `imports = 121`, `delay_imports = 0`, `imphash = a5304815df9eb76bcf72436e3526c033`) | `ev_37eeab29e9a1158005d0583bdbfae01cf24c6a43b2a2f5a6a416df90b6094b22` (`docs/rea-bugtoo-pe-imports-v4.json`) |
| `rea inspect-pe-imports` | `build-static/bugtoo.exe` v5 pós-Etapa 7 VDP2 (PE x86_64) | **Observado**: `316.928` B, SHA-256 `6293b1f168445144abdcc23a2af026cd5e907ccedfd5b46ca2d31604b1fb6c23`, zero drift vs v4 (`examined_dlls = 4`, `imports = 121`, `delay_imports = 0`, `imphash = a5304815df9eb76bcf72436e3526c033`) | `ev_e6834350a474ba821d12243b8c2e8d9a2965d9c771c915dffee05b1b8066a0c0` (`docs/rea-bugtoo-pe-imports-v5.json`) |

- **SHA-256 observado de `/0.BIN`**: `63c2cb99dc2ecabe73b18e772150eb860c26badaf01a54594cf174afa0f9ea6f`.

## 2. Decompilação SH-2 via Ghidra 12.1.4 Headless (`SuperH:BE:32:SH-2`)

- **Base de carga (`IP.BIN` offset `0xF0`)**: `0x06004000` (High Work RAM do Sega Saturn).
- **Intervalo em memória**: `0x06004000 .. 0x06047C3C`; `BSS = 0x06047C40 .. 0x06062D38`; `SP = 0x06100000`.
- **Funções descobertas**: 659 funções (`docs/ghidra-core.txt`).

### Endereços-chave confirmados em `0.BIN`

| VA SH-2 | Papel | Evidência / Dump |
|---|---|---|
| `0x06004000` | `_start` (zera BSS, chama `main`) | `docs/ghidra-core.txt` |
| `0x060051AC` | `main()` → `main_init` (`0x060051F4`) + `main_loop` (`0x06005248`) | `docs/ghidra-decoders.txt` |
| `0x06005248` | `main_loop()` (inicia no nível `0x46` = 70 = `LEGALS.BFF`) | `docs/ghidra-decoders.txt` |
| `0x06005B54` | Loop padrão de fase jogável (`level_std_loop`) | `docs/ghidra-decoders.txt` |
| `0x06005CE8` | Callback da `CHEAT.BFF` (`FUN_060146C8`: `LEVEL`, `HERO`, `SOUND TEST`, `MUSIC TEST`, `FLY CHEAT`) | `docs/ghidra-core.txt` |
| `0x06005D84` | Callback de FMV (`level_duck_avi`: lê tabela AVI `@ 0x060470C0`) | `docs/ghidra-decoders.txt` |
| `0x06005E58` / `0x06005E80` | Callbacks de `SLIDESHW.BFF` e `CREDITS.BFF` | `docs/ghidra-decoders.txt` |
| `0x06006048` | `bmap_init` (carrega `.BUM`: quads 20B, vértices 14B, texturas 12B, paleta CRAM 512B) | `docs/ghidra-compression.txt` |
| `0x06006B4C` / `0x06006EE0` | Submit/culling `.BUM` VDP1 (`CMDPMOD` `0x18A0`/`0x0888` com `SPD=0` → índice `0` transparente; `CMDCOLR` usando `q->flags & 0x7F`; bit `0x0080` invertendo delta Z) | `docs/ghidra-aiinterp.txt`; `docs/ghidra-gameplay.txt` |
| `0x060085D0` | Descompressor LZ/RLE compartilhado (`PRGB`, `BMAP`, `.GRA`) | `docs/ghidra-compression.txt` |
| `0x0600A510` / `0x06016BF0` | Carregador VDP2 `.MAP`/`.CHA` (`16×16` em células `2×2` de `8×8`, `tid * 2` no Pattern Name) e parser `bff_BACK` | `docs/ghidra-backvdp2.txt` |
| `0x06016AA0` | `bff_dispatch` (despacha os 15 tags BFF: `MAGG`, `BMAP`, `AIAI`, `ACTR`, `BACK`, `EBFF`, `BUGG`, `LBIN`, `PRGB`, `PAUS`, `PASS`, `PLAY`, `SNDD`, `PSPS`, `SUPR`) | `docs/ghidra-subsystems.txt` |
| `0x06017784` | Tabela de dispatch de callbacks de engine (`124` ponteiros em RAM `0x060FDC00`) | `docs/ghidra-subsystems.txt`; `docs/ghidra-aivm.txt` |
| `0x0601A334` / `0x060467B4` | Interpretador `-AICODE-` (2 fibers) + tabela de **185 opcodes** (`0x00..0xB8`) | `docs/ghidra-aiinterp.txt`; `docs/ghidra-aiops.txt` |
| `0x06018D34` | Colisão 3D AABB + bounce vertical/lateral e integração com malha/props | `docs/ghidra-aivm.txt` |
| `0x060270BC` | Rotina de Backup RAM (`BUG_TOO_SAV`) | `docs/ghidra-core.txt` |
| `0x06046340` | Tabela literal de ponteiros de níveis (73 entradas: `0..72`, structs de `0x60` bytes em `0x06044960..0x060462E0`) | `tools/DumpBugTooCore.java` |
| `0x060470C0` | Tabela literal dos 10 vídeos `.AVI` (`INTRO2`..`DEMO`) | `docs/ghidra-core.txt` |

## 3. Separação entre Observações, Inferências e Lacunas

- **Observado (estático)**: estrutura ISO-9660 (84 arquivos, 12 faixas), parser de 70/70 arquivos `.BFF`, algoritmo bit-exato `FUN_060085d0`, layout binário de `PRGB` (320×240 RGB555), `BACK` (`.CHA`/`.MAP`/`.SPL` + ordenação VDP2 `2×2` células `8×8` em `FUN_0600a510`), `BMAP` (`.APC` + `.BUM` 3D), `BUGG`/`MAGG`/`SUPR`/`ACTR` (`.GRA`/`.SEQ`/`.COL`/`.PAL`), contêineres `.SND` (`des_m1.snd` com diretório 20 B `ALL_BANK`/`DES_M1.B` + cabeçalhos `.TON` multi-camada `n_layers = (int8_t)hdr[2]+1`), tabela de 73 níveis, tabela de 10 AVIs (`DUCK` + `0x0062` DK3 44.1 kHz stereo), nome de save `BUG_TOO_SAV`.
- **Inferido / Aproximado no host nativo**: renderizador 3D software (substitui VDP1/VDP2 com *near-plane clipping* e interpolação `1/z`), VM nativa de scripts `-AICODE-` `.OUT` (**185/185 opcodes** `0x00..0xB8` portados a partir de `0x0601A334`/`0x060467B4`), mixagem `SNDD` PCM8 extraída das ondas reais de `.SND`/`.TON` com taxa derivada de `lay[24..25]` (substitui SCSP DSP completo), decodificação TM1 em C puro com propagação `y_pred = y2` sem FFmpeg externo.
- **Evidências PE mais recentes**: `docs/rea-bugtoo-pe-imports-v6.json` (`ev_d3eb6bac...`), `docs/rea-bugtoo-pe-imports-v7.json` (`ev_c4e21f33...`, `4` DLLs, `121` imports, `imphash a5304815df9eb76bcf72436e3526c033`), `docs/rea-bugtoo-pe-imports-v8.json` (`ev_887b4696...`, `4` DLLs, `122` imports) e **`docs/rea-bugtoo-pe-imports-v9.json`** (`ev_197fe60bbe7229db626e466cf642298aec74c34e79a3d3cf21afd4cc4678d1bb`, `333.824` B, SHA-256 `D91D341B9E9CC06366257BB90D8394FAE5D262D252576E898FE2E4A40DEB90D3`, `4` DLLs, `122` imports, `0` delay imports, **zero drift vs v8**, `imphash 4937de7d0578cd70a684b9800c33b59b`).
- **Não observado em emulador**: captura frame-a-frame de execução em hardware/emulador Saturn (Ymir/Mednafen) permanece como etapa futura de validação visual pixel-a-pixel.
