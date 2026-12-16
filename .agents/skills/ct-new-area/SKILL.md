---
name: ct-new-area
description: Adicionar uma nova sala, área externa, NPC/visitante, party dinâmica ou encontro de combate ao pack Chrono Trigger (packs/chrono-trigger-us/). Use quando a tarefa envolver mapear um novo map_id, criar cenário 3D + AO, ligar novos membros da party ou adicionar um combate novo.
---

# Nova Área, Party ou Combate — Chrono Trigger

## Princípio fundamental

No Mesen3D, a colisão, gatilhos, IA, diálogos e áudio vêm 100% da ROM do SNES. O cenário 3D e os atores devem se alinhar exatamente às coordenadas observadas em WRAM/VRAM/OAM, nunca inventar lógica paralela.

## Passo 1 — Obter estado local e mapear memória

1. **Save state local (`.mss`):**
   - Guarde novos estados de teste em `work/chrono-trigger-us/demos/states/<nome>.mss` (nome curto ASCII: `[a-z0-9_-]`, nunca dentro de `packs/`).
   - Se precisar gerar um `.mss` sem interação manual, execute uma cópia descartável do `Mesen.exe --testRunner` com um script Lua temporário (em `work/studio/<sessao>/`) que conduza a partir de um estado existente até a nova área e salve via `emu.saveSavestate`, validando o arquivo gerado com `studio capture --original`.
2. **Descobrir `map_id`, party, formações e poses automaticamente:**
   ```powershell
   # Rodar captura com telemetria para descobrir map_id / actor_id / formation / pose_id
   python -m tools.studio capture --pack chrono-trigger-us --scene <cena> --frames 180 --step 6 --inputs "<movimentos>" --telemetry --wram
   python -m tools.studio telemetry "<PASTA-DA-CAPTURA>"
   ```
   - Se precisar investigar offsets novos de WRAM (ex.: novos estados de combate, objetos interativos ou altura/escada):
     ```powershell
     python -m tools.studio probe-ram --pack chrono-trigger-us --captures "<PASTA-DA-CAPTURA>"
     python -m tools.studio poses --pack chrono-trigger-us --scenes <cena> --frames 120 --inputs "<movimentos>"
     ```
   - Para salas internas (não-streaming), capture os 8 words de assinatura do tilemap BG (`RoomRegistry::interior`, células `{168, 169, 264, 360, 361, 277, 246, 330}` em `0x6800`) e verifique unicidade.

## Passo 2 — Declarar a sala no `RoomRegistry` (zero números mágicos)

1. Atualize **`packs/chrono-trigger-us/studio.json`**:
   - Adicione o rótulo amigável em `scenes`.
   - Adicione a nova entrada em `rooms` com: `id` único e estável, `map` (WRAM `0x100`), `mesh`, `ao` (obrigatório para exteriores), `hero_slot`, `terrain` / `interior` / `encounter`, `effects`, `sun`, `camera` (`[x, y, yaw, pitch, span, oblique]`), `lamps`, `signature` (se interior) e `visitors`/`motion` (se houver multidão).
   - Se for área externa (`outdoor`), inclua o `id` também em `page.rooms`.
   - Se precisar de um novo efeito de shader, adicione a flag em `packs/chrono-trigger-us/src/room_effects.h` e na whitelist `EFFECTS` em `packs/chrono-trigger-us/tools/registry.py`.
2. Declare todos os novos assets de runtime (`.mesh`, `.ao3`, `.bin`) em **`packs/chrono-trigger-us/pack.json`**.
3. **Nunca** adicione `if (room == N)` no C++ ou HLSL. Use predicados/enums/flags de `Room` e `RoomRegistry`.

## Passo 3 — Modelar cenário, AO e alinhamento de colisão

1. **Coordenadas do mundo:** `mapPos(x, y, h) = (x - 128, (112 - y) / 0.65, h)` — 1 px horizontal = 1 u (`0,05 m`), 1 px vertical no chão = `1,538 u`.
2. **Alinhamento 1:1 com a colisão do SNES:**
   - Use capturas SNES originais (`--original`) e capturas 3D com `--debug-view anchors` caminhando encostado em todas as paredes, entradas, escadas e obstáculos para verificar que os pés nunca atravessam paredes nem flutuam.
   - Se houver escadas/desníveis, adicione o perfil de altura em `src/terrain.h` (ou descritor de terreno limpo) e confirme visualmente em `anchors` e `joints`.
3. **Orçamento e materiais:**
   - Siga `packs/chrono-trigger-us/ART_GUIDE.md` (1.000–10.000 triângulos por módulo de cenário; evite repetir o excesso de subdivisão do antigo MSH3).
   - Para áreas externas, gere o volume de oclusão celeste `.ao3` (`AO31`) correspondente.
   - Se a área adicionar novos membros jogáveis na party (ex.: Marle, Lucca) ou inimigos/NPCs, use a skill **`ct-character-art`** e instancie cada ator com seu próprio `JointRange` no `StructuredBuffer` e `instanceFlags` (`CT_LIVING` / `CT_HERO`).

## Passo 4 — Expandir Party ou Combate (quando aplicável)

- **Party (`src/party.h` + `src/runtime.h`):** mantenha `PartySystem` rastreando os 3 slots da WRAM (`0x2980`). Quando um aliado ganhar modelo 3D (ex.: `Marle`), marque-o como `modeled()`, aloque sua instância no `SceneAssembler` e anime seu `PoseSolver` usando `field[heroSlot + slot]` (no campo) ou `fighter[slot]` (em combate). Aliados ainda sem modelo continuam exibindo o marcador âmbar sem derrubar a cena para 2D.
- **Combate (`src/combat.h`):** adicione novos estados/encontros em `CombatSystem` com detecção explícita de formação/inimigos; formações ainda não suportadas continuam retornando `UnknownFormation` com telemetria clara (nunca renderizar combate quebrado).

## Passo 5 — Regressão e verificação

1. Adicione ao menos um cenário completo da nova área/recurso em **`packs/chrono-trigger-us/tests/scenarios.json`** (com `inputs`, `rooms`, `min_travel`, `min_3d_ratio`, `max_brief_gaps`, `max_brief_turns`, `max_median_ms`, `allowed_fallbacks` explícitos e `expect_fields` quando aplicável).
2. Compile o candidato isolado e valide tudo:
   ```powershell
   python -m tools.studio build --pack chrono-trigger-us
   $build = "<ID-DO-CANDIDATO>"
   python packs/chrono-trigger-us/tools/validate.py --root "work/chrono-trigger-us/studio/builds/$build"
   python -m tools.studio capture --pack chrono-trigger-us --scene <nova-cena> --trial $build --debug-view anchors --frames 60 --step 6 --telemetry
   python -m tools.studio capture --pack chrono-trigger-us --scene <nova-cena> --trial $build --debug-view normals --frames 24 --step 6
   python -m tools.studio verify --pack chrono-trigger-us --trial $build
   ```
3. Confirme que os **5 cenários anteriores** continuam aprovados sem regressão (e rode `ab --fail-on-diff` nos cenários que não deviam mudar).
4. Inspecione visualmente `overview.png`, `anchors` e `normals` da nova área e grave vídeo 60 fps `SNES × 3D` para revisão do usuário.
