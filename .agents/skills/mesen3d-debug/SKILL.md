---
name: mesen3d-debug
description: Diagnosticar e corrigir bugs no Mesen3D — falhas de renderização 3D, fallbacks inesperados para SNES, desalinhamento de pés/câmera/poses, artefatos de shader ou UV, travamentos de hot-reload, regressões de desempenho ou falhas na cutscene. Use sempre que precisar investigar um bug ou regressão em qualquer pack ou no Estúdio.
---

# Diagnóstico e Correção de Bugs — Mesen3D

## Regra de ouro

**Reproduza com evidência antes de editar código.** Use telemetria, vistas de debug e capturas com intervalo 1 para isolar a causa raiz exata; depois da correção, adicione um teste que teria falhado antes do fix.

## Roteiro de triagem por sintoma

### 1. Tela caiu para SNES, piscou ou modo divergiu (`declined` / `native`)
```powershell
python -m tools.studio capture --pack chrono-trigger-us --scene <cena> --trial <BUILD-ID> --frames 90 --step 1 --inputs "<inputs>" --telemetry
python -m tools.studio telemetry "<PASTA-DA-CAPTURA>"
```
- Leia o motivo explícito em `Fallbacks`: `UnknownMap`, `MapNotReady`, `ScreenDark`, `UnsupportedParty`, `UnknownFormation`, `InvalidSample`, `AssetError`, `RendererDisabled`.
- Leia `Descobertas` (`map_id`, `pose_id`, `actor_id`, `formation`) para identificar novos IDs do jogo.
- Confira `timeline.csv` e `overview.png` no quadro exato da queda.

### 2. Pés flutuando, atravessando parede, ator desalinhado ou câmera estranha
```powershell
python -m tools.studio capture --pack chrono-trigger-us --scene <cena> --trial <BUILD-ID> --frames 48 --step 4 --debug-view anchors --telemetry
python -m tools.studio capture --pack chrono-trigger-us --scene <cena> --trial <BUILD-ID> --frames 48 --step 4 --debug-view joints
```
- `anchors`: compara as caixas/cruzes projetadas direto dos pés do SNES com a geometria 3D e o centro da câmera.
- `joints`: mostra onde cada pivô real do esqueleto está no mundo — ideal para achar escala dupla (`0,845`), pivô invertido ou junta oculta no lugar errado.

### 3. Artefato de iluminação, contorno estranho, rosto borrado ou geometria quebrada
```powershell
python -m tools.studio capture --pack chrono-trigger-us --scene <cena> --trial <BUILD-ID> --frames 24 --step 6 --debug-view normals
python -m tools.studio capture --pack chrono-trigger-us --scene <cena> --trial <BUILD-ID> --frames 24 --step 6 --debug-view depth
python -m tools.studio capture --pack chrono-trigger-us --scene <cena> --trial <BUILD-ID> --frames 24 --step 6 --debug-view wireframe
```
- `normals`: detecta faces invertidas, normais zeradas ou costuras de suavização.
- `wireframe`: detecta triângulos degenerados, subdivisão exagerada ou geometria cortando a câmera.
- Para atores MSH4, rode também `preview-actor` e inspecione `M3D_MASK` (canal R precisa ser inteiro `0..31` sem suavização; `Non-Color`).

### 4. Animação errada, giro breve ou estado de memória desconhecido
```powershell
python -m tools.studio poses --pack chrono-trigger-us --scenes <cena> --frames 120 --inputs "<inputs>"
python -m tools.studio capture --pack chrono-trigger-us --scene <cena> --frames 180 --step 6 --wram --inputs "<inputs>"
python -m tools.studio probe-ram --pack chrono-trigger-us --captures "<PASTA-DA-CAPTURA>"
python -m tools.studio sprites "<PASTA-DA-CAPTURA>/<FRAME>.objbin"
```
- Confirme offsets em **pelo menos duas sessões/cenas diferentes** antes de codificar em `FairFrame.h` ou `scene.h`.

### 5. Regressão silenciosa de pixel ou desempenho
```powershell
python -m tools.studio ab --pack chrono-trigger-us --scene <cena> --trial <BUILD-ID> --frames 96 --step 6 --inputs "<inputs>" --fail-on-diff
```
- Consulte `changed_frames` em `comparison.json` e a imagem `comparison.png` (modo diferença 4×).
- Confira `pose_ms`, `scene_ms`, `gpu_ms`, `readback_ms`, `render_ms`, `p95_ms`, `active_joints`, `draw_calls` e `triangles` no resumo de telemetria.
- Lembre: o `ab` usa `ab_settle_ms` no monitor; diferenças reais de 1 LSB em ponto flutuante costumam vir de reordenação sob `/fp:fast` (veja `#pragma float_control(precise, on, push)` em `camera.h` / `runtime.h`).

### 6. Falha de hot-reload ou cutscene de vitória
- Hot-reload: verifique `work/<pack>/studio/dev/<sessao>/reload.log`, `AssetWatcher` em `sdk/include/m3d/reload.h` e o teste nativo `tests/reload.cmd`.
- Cutscene: defina `M3D_TELEMETRY` em uma sessão de teste e inspecione os eventos `cutscene` (`start`, `playing`, `end`, `reason`, `position_ms`, `expected_ms`) via `python -m tools.studio telemetry <arquivo.jsonl>`.

## Fechamento obrigatório da correção

1. Escreva ou atualize um teste em `tests/` (ou um limite em `tests/scenarios.json`) que cubra o bug corrigido.
2. Rode a suíte completa (`python -m unittest discover -s tests -v`), `validate.py` e `verify` no candidato isolado.
3. Confirme que não houve efeito colateral nos outros cenários nem no pack `magical-quest-us-r1`.
