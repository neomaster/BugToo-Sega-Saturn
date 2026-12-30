# Roteiro de Procedimentos — Port Nativo de Sega Saturn com REA

Este roteiro consolida o fluxo operacional padrão (replicando a metodologia de `neomaster/MrBones-Sega-Saturn` aplicada a **Bug Too! (USA, `MK-81040 V1.000`)**) para conduzir um port nativo Windows x64 orientado a evidências utilizando o **REA (`rea-agents`)** em conjunto com **Ghidra Headless SH-2** e **CMake/MSVC + CTest**.

---

## Princípios Obrigatórios do Fluxo

1. **Separação estrita de proveniência**: toda conclusão deve distinguir **Observado** (bytes, hashes, entropia, dumps REA/Ghidra), **Inferido** (reconstruções/aproximações de lógica) e **Não verificado** (lacunas ainda sem captura em hardware/emulador).
2. **Nenhuma atribuição falsa ao REA**: apenas saídas reais de comandos/ferramentas `rea` fornecem *REA Evidence* (`ev_*`). Decompilações SH-2 feitas diretamente no Ghidra Headless são registradas como evidência Ghidra local, nunca como saída MCP REA.
3. **Zero dados proprietários no repositório**: o port lê a imagem CUE/BIN do próprio usuário em tempo de execução; `manifest/versions.txt` guarda apenas hashes SHA-256, LBAs e tamanhos.
4. **Compilar não valida funcionalidade**: somente testes `CTest`, verificação de disco (`btverify`) e execução determinística (`--check --autoplay`) promovem um subsistema em `docs/coverage.md`.

---

## Etapa 0 — Diagnóstico e Preparação do Ambiente REA

### 0.1 Verificar prontidão do REA e dos provedores (somente leitura)
```powershell
rea --version
rea doctor --client antigravity --json
rea providers --format json
```

### 0.2 Classificar o resultado antes de alterar configurações
- **MCP ausente (`registration:antigravity = missing`)**:
  - Opção A (reparar MCP — requer aprovação explícita e reinício do cliente):
    ```powershell
    rea setup --client antigravity --dry-run --json
    # Revisar caminhos, backups e substituição da skill; após aprovação:
    rea setup --client antigravity --yes
    ```
  - Opção B (continuar sem alterar config global): operar diretamente pelo **REA CLI** (`rea inspect-byte-entropy`, `rea inspect-pe-imports`, `rea inspect-artifact`, `rea analyze`, `rea decompile`, `rea compare`) e **Ghidra Headless**.
- **Regra de limite de arquitetura do REA (`rea@6.8.0`)**:
  - `rea analyze` / `rea decompile` para `--target-format raw-binary` aceita exclusivamente `--architecture <6502|x86|x86_64|arm|arm64|m68k>`.
  - Portanto, para executáveis brutos **SuperH SH-2 big-endian** do Sega Saturn (`0.BIN`, `DUCKPLAY.BFF/LBIN`):
    - Use **REA CLI** para digest, entropia por bloco, inspeção de contêineres/arquivos suportados e auditoria completa do executável Windows x64 portado (`PE x86_64`).
    - Use **Ghidra 12.1.4 Headless** (`SuperH:BE:32:SH-2`) para disassembly/decompilação SH-2, salvando os scripts em `tools/Dump*.java` e os dumps em `docs/ghidra-*.txt`.

**Critério de saída da Etapa 0**: `rea` operacional, Ghidra 12.1.4 + JDK 21 validados, toolchain MSVC x64 + Ninja + CMake confirmada.

---

## Etapa 1 — Auditoria da Mídia e Manifesto SHA-256

### 1.1 Inspecionar `.cue`, `IP.BIN` (LBA 0) e árvore ISO-9660 (PVD LBA 16)
- Confirmar cabeçalho Sega Saturn (`SEGA SEGASATURN `, código do produto `MK-81040`, versão `V1.000`, data `19961119`, área `U`, endereço de 1ª leitura `0x06004000`).
- Inventariar todas as faixas (dados `MODE1/2352` + faixas de áudio CD-DA) e todos os arquivos ISO (em *Bug Too!*: 12 faixas e 84 arquivos planos em `/`).

### 1.2 Gerar o manifesto reproduzível
```powershell
python tools\make_manifest.py "Bug Too! (USA).cue" manifest\versions.txt
```

**Critério de saída da Etapa 1**: `manifest/versions.txt` gerado com 100% dos hashes SHA-256 das faixas e arquivos ISO; nenhum `.bin`/`.cue` rastreado no `.gitignore`.

---

## Etapa 2 — Captura de Evidências Estáticas com REA CLI

### 2.1 Coletar entropia, fronteiras código/dados e digests SHA-256 canônicos
Extrair os binários-alvo para uma pasta temporária fora do controle de versão e executar REA CLI salvando cada envelope JSON em `docs/`:

```powershell
# Executável principal SH-2 (0.BIN)
rea inspect-byte-entropy "<temp>\0.BIN" --format json | Out-File -Encoding UTF8 docs\rea-0bin-entropy.json
rea inspect-artifact "<temp>\0.BIN" --format json 2>&1 | Out-File -Encoding UTF8 docs\rea-0bin-artifact.json

# Overlays SH-2 (LBIN extraído de DUCKPLAY.BFF / DUCK1.BFF)
rea inspect-byte-entropy "<temp>\DUCKPLAY_LBIN.bin" --format json | Out-File -Encoding UTF8 docs\rea-duckplay-entropy.json

# Containers de fase representativos (ex.: DESERT1.BFF, TITLE.BFF)
rea inspect-byte-entropy "<temp>\DESERT1.BFF" --format json | Out-File -Encoding UTF8 docs\rea-desert1-entropy.json
```

### 2.2 Registrar Evidence IDs no livro-razão (`docs/rea-bugtoo-session.md`)
- Anotar `evidence_id`, `sha256`, `file_entropy`, limites de blocos de baixa/alta entropia (ex.: em `0.BIN`, transição código → tabelas em `~0x38000` / VA `0x0603C000`) e qualquer recusa formal de formato.

**Critério de saída da Etapa 2**: todos os binários críticos possuem registro `ev_*` salvo em `docs/rea-*.json` e indexado em `docs/rea-bugtoo-session.md`.

---

## Etapa 3 — Decompilação SH-2 Direcionada por Hipóteses (Ghidra Headless)

> **Nota Windows**: se o diretório do projeto contiver caracteres especiais como `!` ou `( )` (ex.: `Bug Too! (USA)`), mantenha o projeto Ghidra em `$env:TEMP\ghidra_bugtoo_proj` e invoque o `GhidraLauncher` diretamente via `java.exe` com `"-Djava.system.class.loader=ghidra.GhidraClassLoader"`.

### 3.1 Importar `0.BIN` e overlays `LBIN` nas bases corretas
```powershell
$ghidra = "C:\Users\jneom\Tools\ghidra_12.1.4_PUBLIC"
$java   = "C:\Program Files\Microsoft\jdk-21.0.12.101-hotspot\bin\java.exe"
$cp     = "$ghidra\Ghidra\Framework\Utility\lib\Utility.jar"
$proj   = "$env:TEMP\ghidra_bugtoo_proj"

# 1. Importação e auto-análise de 0.BIN em 0x06004000
& $java -Xmx2G "-Djava.system.class.loader=ghidra.GhidraClassLoader" -cp $cp `
  ghidra.GhidraLauncher ghidra.app.util.headless.AnalyzeHeadless `
  $proj BugToo -import "$proj\0.BIN" `
  -processor "SuperH:BE:32:SH-2" -loader BinaryLoader -loader-baseAddr 0x06004000 -overwrite

# 2. Execução incremental de scripts focados (-noanalysis)
& $java -Xmx2G "-Djava.system.class.loader=ghidra.GhidraClassLoader" -cp $cp `
  ghidra.GhidraLauncher ghidra.app.util.headless.AnalyzeHeadless `
  $proj BugToo -process 0.BIN -noanalysis -scriptPath $proj `
  -postScript DumpBugTooCore.java "$proj\ghidra-core.txt"
```

### 3.2 Sequência de scripts recomendados por subsistema
1. **Boot e tabelas mestras** (`tools/DumpBugTooCore.java` → `docs/ghidra-core.txt`): `_start`, `main`, strings-âncora, tabela de níveis (`0x06046340`, 73 entradas), tabela de AVIs (`0x060470C0`, 10 entradas), `CHEAT SCREEN` (`0x060146C8`), `BUG_TOO_SAV` (`0x060270BC`).
2. **Carregador de containers e loop principal** (`tools/DumpBugTooDecoders.java` → `docs/ghidra-decoders.txt`): `main_loop` (`0x06005248`), `level_std_loop` (`0x06005B54`), `bff_dispatch` (`0x06016AA0`), handlers dos 15 chunks BFF.
3. **Compressão e formatos gráficos** (`tools/DumpBugTooCompression.java` → `docs/ghidra-compression.txt`): `FUN_060085d0`, `bmap_init` (`0x06006048`), `back_post` (`0x0600ACB4`).
4. **Física, colisão, câmera e callbacks de fase** (`tools/DumpBugTooGameplay.java` → `docs/ghidra-gameplay.txt`): `FUN_06006EE0`, `FUN_06009C30`, `FUN_06011AF8`, `FUN_06012BF0`, `FUN_060223CC`, `FUN_06023190`, `cb0`/`cb1`/`cb2`.
5. **Próximos scripts dedicados (Fase 2 do Port)**:
   - `tools/DumpAiVm.java`: mapear os 124 opcodes/funções da tabela `FUN_06017784` e o interpretador dos scripts `.OUT` dentro do chunk `AIAI`.
   - `tools/DumpSpriteSeqCol.java`: confirmar leitura de `.SEQ` (animações), `.COL` (hitboxes 36 B/frame) e `.3DD` (modelos 3D de plataformas móveis/dardos dentro de `ACTR`).
   - `tools/DumpDuckOverlay.java`: importar `DUCKPLAY_LBIN.bin` (`duck5.bin` em `0x06064000`) e extrair as tabelas exatas de vetores/deltas TM1 (`0x20768..`) e o loop do decoder Duck.

**Critério de saída da Etapa 3**: todo algoritmo ou tabela portado em C possui VA SH-2, script reproduzível em `tools/` e dump salvo em `docs/ghidra-*.txt`.

---

## Etapa 4 — Engenharia Reversa e Validação 100% dos Assets do Disco

Para cada formato descoberto, seguir o ciclo: **protótipo Python em `scratch/` → validação em 100% dos arquivos do disco → implementação em C11 (`src/core/`) → teste unitário/disco em `tests/`**.

| # | Formato | Estrutura Confirmada | Status no Port |
|---|---|---|---|
| 4.1 | Container `.BFF` | Header `0xD0` (`tag[4]`, `count`, `sizes[50]`) + `EBFFEBFF` | **Concluído** (70/70 validados em `test_bff`) |
| 4.2 | Compressão `0x060085D0` | Literal `<0x40`, RLE `0x40..0x7F`, LZ `0x80..0xFF` | **Concluído** (bit-exato em `PRGB`, `BMAP`, `.GRA`) |
| 4.3 | `PRGB` | 320×240 RGB555 (153.600 B exatos) | **Concluído** (`test_prgb_back`) |
| 4.4 | `BACK` (VDP2) | Camadas `.bgr` empilhadas até `ENDB` (`.CHA`/`.MAP`/`.SPL`) | **Concluído** (`test_prgb_back`) |
| 4.5 | `BMAP` `.BUM` | Malha 3D (vértices 14 B, quads 20 B + normais, texturas 64×64, CRAM 2048, `+0x2C`, `SPD=0` color-key `0`, `1/z`) | **Concluído** (`src/core/bmap.c`, 6 mundos) |
| 4.6 | `BMAP` `.APC` | `u32 count` + `count × 20 B` (`actor_id`, `flags`, `x/y/z` 16.16) — ex.: `DESERT1.APC` = 226 atores | **Concluído** (`test_bmap_sprite` 6 mundos) |
| 4.7 | `BUGG`/`MAGG`/`SUPR`/`ACTR` `.GRA` | Tabela 20 B/frame (`w, h, hotspot_x/y`, `0x060085D0`) + `.PAL` | **Concluído** (multi-`ACTR` + 3 heróis) |
| 4.8 | `.SEQ` e `.COL` de sprites | `.SEQ`: `u32 nseq` + offsets + pares `(frame, ticks)` até `0xFFFF`; `.COL`: `u32 nframes` + offsets (36 B/frame) | **Concluído** (`src/core/sprite_gra.c`) |
| 4.9 | `.3DD` dentro de `ACTR` | Plataformas/objetos 3D (`type == 3`, 66/66 modelos, paleta por quad `q->flags & 0x7F`) | **Concluído** (`src/core/model_3dd.c`, `test_3dd_aiai`) |
| 4.10 | `AIAI` (`.AIB` → `.OUT`) | Bytecode de comportamento dos atores + VM completa (**185/185 opcodes `0x00..0xB8`**) | **Concluído** (`src/core/aiai.c`, `test_3dd_aiai`) |
| 4.11 | `SNDD` | Bancos `.TON` SCSP multi-camada + pitch MIDI `[8000, 44100]` Hz + mixer 8 vozes `bt_sfx_mixer` | **Concluído** (`src/core/sndd_pcm.c`, `test_audio_mixer`) |
| 4.12 | `.AVI` (`DUCK` + `0x0062`) | 10/10 AVIs 15 fps + tabelas YDT/CDT/Fat `DUCKPLAY.BFF` + `y_pred` + DK3 44.1 kHz stereo | **Concluído** (`src/core/duck_avi.c`, `test_duck_avi`) |

---

## Etapa 5 — Implementação Incremental no Port Nativo C11

Seguir rigorosamente a ordem de fidelidade (sem quebrar o build verde a cada entrega):

1. **Passo 5.1 — Spawns reais `.APC` + multi-`ACTR`**: substituir posicionamento heurístico em `populate_stage_entities` pelos registros reais de `.APC` (226 atores em `DESERT1`), vinculando cada `actor_id` ao seu `.SPR` em `ACTR` (`coin.spr`, `scarab.spr`, `sndworm.spr`, `hiero.spr`, `mumsprng.spr`, `heart.spr`, `check2.spr`, `bj.spr`).
2. **Passo 5.2 — Animações `.SEQ` e hitboxes `.COL`**: substituir avanço linear de frames por sequências reais de `BUG.SEQ`/`MAGGOT.SEQ`/`SUPERFLY.SEQ` e colisão real via `.COL`.
3. **Passo 5.3 — Renderizador 3D com Z-buffer e texturas 64×64**: adicionar buffer de profundidade `float zbuf[320*240]` em `src/core/bmap.c`, amostragem 64×64 completa, suporte a `.3DD` (`type == 3`) e captura de screenshots PNG/BMP via `--capture-dir`.
4. **Passo 5.4 — TrueMotion 1 fiel via tabelas `DUCKPLAY.BFF`**: incorporar as tabelas YDT/CDT/vetores reais extraídas do overlay `duck5.bin` (validado em `docs/rea-duckplay-entropy.json`) e aprimorar o decoder TM1 RGB16/RGB24 + sincronia A/V com DK3.
5. **Passo 5.5 — Física SH-2 e VM `AIAI`**: portar constantes de gravidade, pulo, câmera e despacho de eventos a partir de `docs/ghidra-gameplay.txt` (`FUN_06011AF8`, `FUN_06012BF0`, `FUN_06023190`) e dos scripts `.OUT`.

---

## Etapa 6 — Compilação, CTest e Auditoria do Executável Portado com REA

Após cada incremento da Etapa 5, executar o portão completo de qualidade:

### 6.1 Build estática Windows x64 com zero warnings
```bat
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
cmake -S . -B build-static -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-static --config Release
```

### 6.2 Testes automatizados e verificação de mídia
```bat
ctest --test-dir build-static --output-on-failure
build-static\btverify.exe --disc "Bug Too! (USA).cue" --manifest "manifest\versions.txt" --scan-assets
build-static\bugtoo.exe "Bug Too! (USA).cue" "manifest\versions.txt" --check --autoplay --mute --save-dir build-static\check_save
```

### 6.3 Auditoria do binário Windows gerado usando REA CLI
O **REA suporta nativamente PE x86_64** — use-o para auditar o próprio `bugtoo.exe` produzido pelo port:

```powershell
# 1. Confirmar vínculo estático /MT (apenas 4 DLLs nativas do Windows, zero delay imports)
rea inspect-pe-imports build-static\bugtoo.exe --format json | Out-File -Encoding UTF8 docs\rea-bugtoo-pe-imports.json

# 2. Comparar regressões entre versões de Evidence (quando gerar nova build)
rea compare docs\rea-bugtoo-pe-imports-prev.json docs\rea-bugtoo-pe-imports.json --format json

# 3. Inspecionar função compilada do port se precisar depurar comportamento x64
rea decompile build-static\bugtoo.exe main --format json
```

### 6.4 Atualização documental obrigatória
- Atualizar `docs/coverage.md` (promover de **parcial** para **validado** apenas com evidência de teste ou comparação com referência em emulador).
- Registrar a nova seção `§N` em `LOG-DESENVOLVIMENTO.md` com os hashes, Evidence IDs REA, contagem CTest e diferenças remanescentes.

---

## Resumo do Estado Atual no Roteiro

- **Concluído (Sprint 6 — Goal Finalizado: Cobertura Total Nativa)**: Todos os marcos implementados e validados no repositório público **`neomaster/BugToo-Sega-Saturn`**:
  - VM `-AICODE-` completa (**185/185 opcodes `0x00..0xB8`**), renderizador 3D VDP1 (`near-clip`, `1/z`, Z-flip `0x0080`, color-key `0` `SPD=0`, paleta por quad `q->flags & 0x7F` em `BMAP` e `.3DD` via `bt_bmap_draw_quad_bm_z`, câmera 3D anti-oclusão).
  - Áudio SCSP (`bt_sfx_mixer` 8 vozes + `test_audio_mixer.c`), suíte de input (`test_host_input.c`), fluxo completo **70/70 `.BFF` presentes (`0..72` exceto `21` ausente e `46/72` overlays)**, **10/10 `.AVI`s**, pouso em plataformas `.3DD`, `CONTINUE`→`GAMEOVER`, **6 chefes** e encerramento completo da campanha (`PSYCBOSS → WIN2.AVI → CREDITS → COMPLETE → TITLE`).
  - Portão final verde: `MSVC /MT /W4 /WX` **0 warnings** (`336.384` B, SHA-256 `E9E891818B042B035BD157DFE6C9C1AABF9262161F6E80F910250196E3B90A8D`), **15/15 CTest** em `3,27 s`, `btverify 97/97` (`70/70` BFF, `10/10` AVI), `bugtoo --check` (`frames=325 mode=8 stages_cleared=1 sfx=454 score=1000`), REA PE-imports v12 (`ev_d7ce6afe9ddb4816c4e4680af12e7b7f9fb409983bcb7f0b2e9126b133a5711a`) com **zero drift** vs v11 (`4` DLLs, `122` imports, `0` delay imports, `imphash 4937de7d0578cd70a684b9800c33b59b`).
- **Verificação concluída em emulador Saturn (silenciosa) + Joysticks Modernos (Sprint 8)**:
  - Capturas headless em `mednafen_saturn_libretro.dll` (`f=360..11050`: BIOS, `SegaSoft`, `INTRO2.AVI`, `TITLE`, `START GAME`, `SELECT HERO`, Hub `WEEVIL DEAD`, entrada em `HAUNT1.BFF`, caminhada e `PAUSE`) validaram paridade visual e de jogabilidade 3D/2D; **18/18 linhas** de [coverage.md](coverage.md) promovidas para **validado**.
  - Suporte nativo a joysticks modernos USB/Bluetooth via **Windows Raw Input + `hid.dll`** (perfis **Sony DualShock 4 / DualSense**, **Nintendo Switch Pro / Joy-Con** e **HID genérico / 8BitDo**, *hot-plug* `WM_INPUT_DEVICE_CHANGE`, XInput e fallback WinMM), aprovado em **15/15 CTest** com **0 warnings**.
- **Paridade Saturn 30 Hz & Decoder TM1 16-bit Real (Sprint 9, commit `33b4343`)**:
  - Decoder **Duck TrueMotion 1 (TM1) 16-bit RGB555** real em `src/core/duck_avi.c` (*codebook* de 808 bytes de `DUCKPLAY.BFF`, `mb_change_bits` 4×4, blit direto `avi.rgba` com stride `BT_FB_W`, **0 pixels divergentes** vs `intro2_ref_f21.png` em `test_duck_avi`).
  - Paridade de campanha e gameplay Saturn: ordem original iniciando em **Weevil Dead 2** (`HAUNT` → `DESERT` → `SPACE` → `KARNIVAL` → `WATER` → `PSYCH`), **3 vidas** padrão, controles (`C`=Jump, `Z`=Run, `L/R`=Crouch, `A/B`=Spit, `START`=Pause), física **30 Hz** (spit/float/crouch), limites de entidades **512/128/256** e *letterboxing* **4:3** com pacing **60 Hz**.
  - Portão verde: MSVC `/MT /W4 /WX` **0 warnings**, **15/15 CTest**, `btverify 97/97`, `bugtoo --check --autoplay --mute` aprovado.
- **Paridade Física 64u, Raycast Anti-Oclusão, Hubs, Códigos de Pausa & HUD Saturn (Sprint 11, commit `8a75470`)**:
  - Movimento em grade **64u**, `bt_bmap_raycast` / `bt_bmap_wall_blocked` (`DESERT1` em `x=2336`), spawns de `0.BIN @ 0x06046340` (`HAUNTED1 (32,128,288)`), fluxo de 30 estágios via `bt_campaign_full_order()`, flutuação **2-C**, `BT_MAX_ENEMIES=256` (`KARNIV3`), `hero_packs[]` + `BUG CRUSH`, HID `BT_PAD_Z` (`0x054C`/`0x057E`/genérico), Title `START GAME`/`OPTIONS` + `1 PLAYER`/`2 PLAYERS` + `"SAVE GAME FILE CREATED"`, 19 códigos de pausa (`LAZYWEASEL`), `theend.spr`+`bugass.spr`, HUD Saturn inferior sem barra superior e correções GCC `-Werror` (`duck_avi.c`, `config.c`, `tests/test_game_state.c`).
  - Portão verde: MSVC x64 Release `/W4 /WX` **53/53** alvos com **0 warnings**, **15/15 CTest** (`3.34 sec`), `btverify 97/97` (`70/70` BFF, `10/10` AVI, `11/11` faixas de áudio), `bugtoo --check` (`frames=143 mode=6 stages_loaded=4 stages_cleared=1 avis=2 prgbs=1 backs=4 bmaps=2 sprites=54 sfx=2 duckplay=1 apc=1 actr=23 score=1000`).
- **Paridade Visual Saturn: Hubs, Título, Select Hero, Pausa, HUD com Sprites, Câmera & Boot `LEGALS.BFF` (Sprint 12, commits `cd6ad80`, `0df4865`, `886f0d8`, `1a12372`)**:
  - Animações `.SEQ` reais em `current_hero_frame` (`3..5`, `15..17`, `6..8`, `12..14`, `18..20`, `23..25`) com `dir_off` relativo à câmera, `bt_bmap_raycast_walls` sem zoom súbito (`+78.0f` / `pitch=-0.14f`), hubs `BT_KIND_WORLD_SEL` sem HUD com `BACK` VDP2 centralizado + `HauntFce.spr`/`HauntJaw.spr` + entrada direta por marcador, `TITLE` sem caixa opaca + tela dedicada `SELECT HERO:` (`titldrop.bgr` + `PLAYER 1`/`2`) + `Pause.spr` sem caixa opaca, HUD com sprites reais (`lifeicon`/`lifemag`/`lifesup` + coletáveis) e `LEGALS.BFF` (`rtlogo.spr` 61 frames + `rtalogo.snd` `20484` Hz PCM8 + timeout `560f`).
  - Portão verde: MSVC x64 Release `/MT /W4 /WX` **53/53** alvos com **0 warnings**, **15/15 CTest** (`3.54 sec`), `btverify 97/97` (`70/70` BFF, `10/10` AVI, `11/11` faixas de áudio), `bugtoo --check` (`frames=143 mode=6 stages_loaded=4 stages_cleared=1 avis=2 prgbs=1 backs=4 bmaps=2 sprites=54 sfx=3 duckplay=1 apc=1 actr=23 score=1000`), REA PE-imports v15 (`ev_150a036bd89a47d6f5fd4cda560d6e95d22ca4807cb6a948da5a05d896392328`).
- **Curadoria 58/58, Áudio SCSP/WinMM, Fonte 3D `bugtext.spr`, VDP2 `cath7c.bgr`, `HauntFce.spr` & Modo 2P (Sprint 13)**:
  - **58/58 fases navegáveis (`stuck=0`)**, orientação 4-direções persistente (`facing_dir`) nos 3 heróis, áudio sem *SFX spam* (`<=380u` culling + cooldown `10f`/`18f`), SCSP `.TON` `0x3C` / `PEON` (`HAUNTED1` `53 → 59` clips), volume/mute/mono-estéreo 100% em software no `host_audio.c` (sem `waveOutSetVolume`).
  - Correção do *overshoot* de 1 byte em `bt_sprite_decode_frame()` (recuperando 67/67 glifos `bugtext.spr`, 16/16 `HauntFce.spr`, 15/15 `HauntJaw.spr` e 391+ frames `mode=3`), fonte 3D verde original `bugtext.spr` em `TITLE`/`SELECT HERO:`, composição VDP2 *sky-first* (`cath7c.bgr` em `HAUNTSEL`/`HAUNTED`, `tutbck4.bgr` em `GARDEN`, `earth.bgr` em `SPACE`) e modo **2 Jogadores** com seleção independente e alternância real de turnos.
  - Portão verde (`--clean-first`): MSVC x64 Release `/MT /W4 /WX` **53/53** alvos com **0 warnings** (`392.192` B, SHA-256 `91AF650580ED74FC889DA3C9CBFEDF3171C7D097BC5F8EEDFA3AD7BB8EBB0717`), **15/15 CTest** (`4.59 sec`), `btverify 97/97`, `bugtoo --check` (`frames=143 mode=6 stages_loaded=4 stages_cleared=1 avis=2 prgbs=1 backs=4 bmaps=2 sprites=54 sfx=2 duckplay=1 apc=1 actr=23 score=1000`), REA PE-imports v16 (`ev_563d71cfe0f10b51de1adef6c3c98e94246b25f11e52f4887d66d52c10a028b1`, `4` DLLs, `130` imports, `0` delay imports, `imphash 7e882fee06e76067945ce7bd85483f5e`).
- **HUD Saturn Nativo (`health.spr` + `cnumbers.spr`), VFX Reais, Zero Inimigos Fantasma & Patrulha Terrestre (Sprint 14)**:
  - Eliminados **113 inimigos fantasma** (câmeras `DESCAMRA`/`SPCCAMRA`/`KRNCAMRA` e triggers `GRAVINVI`/`INVISAP`/`K1INVSAP`/`P1INVSAP`), `LIFEICON` (`aid=32`) convertido em 1UP real, sprites específicos por herói (`crystal`/`bone`/`mrrbal2` + explosões) via `hero_packs[]`, HUD 100% Saturn (`health.spr` frasco de Bug Juice + `cnumbers.spr` dígitos 3D azuis), projétil `spit.spr`, partículas `poof.spr`/`sparkle2.spr`/`crysexp.spr`/`heartexp.spr`, sombra oval semitransparente, patrulha de inimigos em terreno real e zero deriva ociosa no spawn (`DESERT1 (2272,256,128)`).
  - Portão verde (`--clean-first`): MSVC x64 Release `/MT /W4 /WX` **53/53** alvos com **0 warnings** (`396.800` B, SHA-256 `C63759FB1F45EB7330D78925341DAEA35C6390B18522BFBC385DB7309839532E`), **15/15 CTest** (`3.93 sec`), `btverify 97/97`, `bugtoo --check` (`frames=143 mode=6 stages_loaded=4 stages_cleared=1 avis=2 prgbs=1 backs=4 bmaps=2 sprites=54 sfx=2 duckplay=1 apc=1 actr=23 score=1000`), REA PE-imports v17 (`ev_16f95f870f23fa0e608988f042acc59f3799fe7b31002eaf5ac746b0f48346f9`, `4` DLLs, `130` imports, `0` delay imports, `imphash 7e882fee06e76067945ce7bd85483f5e`).
- **Auditoria 6/6 Chefes & 60/60 Fases, `hurt_timer`, `points.spr` Ascendente & Menus 3D (Sprint 15)**:
  - **0 inimigos fantasma nas 60/60 fases jogáveis** (removidos os 8 atores invisíveis em `SPACEBOS.BFF`, `10 → 2`) e **0 estágios sem som** (`58..60` clips por fase).
  - Adicionado `hurt_timer` (20f + piscar visual) para chefes/inimigos, barra de HP emoldurada para chefes, `sync_active_player_save()` em `complete_current_stage()`, popups ascendentes `points.spr` (`aid=174`) e cabeçalhos `bugtext.spr`/`cnumbers.spr` em `WORLD SELECT`, `OPTIONS`, `STAGE CLEAR!` e `CONTINUE?`.
  - Portão verde (`--clean-first`): MSVC x64 Release `/MT /W4 /WX` **53/53** alvos com **0 warnings** (`398.848` B, SHA-256 `58EC6767C60A9AC2350B6347F53F08FA340F086EE0767B50CF0BF943EDD94572`), **15/15 CTest** (`2.81 sec`), `btverify 97/97`, `bugtoo --check` (`frames=143 mode=6 stages_loaded=4 stages_cleared=1 avis=2 prgbs=1 backs=4 bmaps=2 sprites=54 sfx=2 duckplay=1 apc=1 actr=23 score=1000`), REA PE-imports v18 (`ev_4e192f70cb6beb50c4f55ace855a3318497e98268d045154ecb6e49379837621`, `4` DLLs, `130` imports, `0` delay imports, `imphash 7e882fee06e76067945ce7bd85483f5e`).
- **Spawn Aterrado 59/60 & Telas Saturn Autênticas (Sprint 16, commits `72aec9c`, `43f9167`)**:
  - **59/60 fases jogáveis `BMAP` aterradas no frame 1** (`GARDEN1` e `BONUS1..6` corrigidas sem regressões em `HAUNTED1`/`DESERT1`; apenas `FALLING2` lid `33` em queda livre no ar).
  - Telas Saturn autênticas + `tests/test_ui_screens.c`: `LEVSCORE` (`bugship1.spr`+`bugtext.spr`), `CONTINUE` (`producer.spr`+`continue.spr`+`yesno.spr`+`cnumbers.spr`), `GAMEOVER` (`theend.spr`+`bugass.spr` 320×174), `COMPLETE` (fonte 3D verde-dourada biselada) e `PAUSE` (`Pause.spr` 1.0x sem barra inferior de debug).
  - Portão verde (`--clean-first`): MSVC x64 Release `/MT /W4 /WX` **55/55** alvos com **0 warnings** (`402.432` B, SHA-256 `CF92333E9722138EC23D812043ED6F2044E9BA83DAC48AD789F9E22BAD607E00`), **16/16 CTest** (`4.15 sec`), `btverify 97/97` (`70/70` BFF, `10/10` AVI, `11/11` faixas de áudio), `bugtoo --check` (`frames=143 mode=6 stages_loaded=4 stages_cleared=1 avis=2 prgbs=1 backs=4 bmaps=2 sprites=54 sfx=2 duckplay=1 apc=1 actr=23 score=1000`), REA PE-imports v19 (`ev_40addd295b5bc32700e53653b0f452940c55e2677d04ae03c92dab07668ff89c`, `4` DLLs, `130` imports, `0` delay imports, `imphash 7e882fee06e76067945ce7bd85483f5e`, zero drift vs v18).
