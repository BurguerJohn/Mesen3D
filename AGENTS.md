# AGENTS.md — Mesen3D

Guia operacional permanente para agentes trabalhando neste repositório.

## O que é o projeto

**Mesen3D** é um fork Windows x64 do Mesen que executa ROMs de SNES intactas (lógica, colisão, IA, áudio e saves 100% originais), captura um snapshot imutável de VBlank (`PackFrame`, 17.176 bytes) e delega a renderização 3D Direct3D 11 a uma DLL plugável por jogo (`player/renderers/<pack-id>/renderer.dll`), identificada pelo SHA-256 da ROM.

## Mapa do repositório

| Caminho | Responsabilidade |
| --- | --- |
| `engine/` | Core C++ do Mesen e UI C#. **Não coloque lógica específica de jogo aqui.** |
| `sdk/` | SDK compartilhado C++ (`sdk/include/m3d/`: `d3d11.h`, `plugin.h`, `joints.h`, `msh4.h`, `reload.h`, `telemetry.h`, `debug.h`, `gpu_timer.h`, `math.h`, `env.h`, `validation.h`), codec `sdk/msh4.py` e compilador Blender (`sdk/blender/`). |
| `packs/<pack-id>/` | Tudo específico de um jogo (`pack.json`, `studio.json`, `ART_GUIDE.md`, `src/`, `assets/`, `blender/`, `tools/`, `tests/`). |
| `packs/chrono-trigger-us/` | Pack principal em produção ativa (Chrono Trigger USA). Leia `README.md` e `ART_GUIDE.md` antes de editar. |
| `packs/magical-quest-us-r1/` | Segundo pack (Mickey). Mantenha-o saudável ao alterar `sdk/`, `engine/` ou `tools/studio/`. |
| `launcher/` e `tools/studio/` | Launcher de jogador e Estúdio de desenvolvimento (build isolado, captura, A/B, telemetria, preview D3D11, regressão, vídeo, probe-ram, poses, promoção/rollback). |
| `work/` | Artefatos locais privados (builds, capturas, demos `.mss`/`.mmo`, previews, relatórios). Nunca versionar. |
| `player/` | Binários instalados do player e DLLs promovidas. **Não sobrescreva diretamente durante o desenvolvimento.** |

## Regras inegociáveis

1. **Nunca altere a lógica do jogo.** O renderizador apenas lê `PackFrame` / WRAM / VRAM / OAM. Nunca grave em memória emulada nem altere inputs do jogador.
2. **Mantenha o ABI estável.** `sizeof(PackFrame) == 17176`, exports C `IdentifyScene`, `SampleScene`, `ScrollScene`, `DrawPack`, `ReleasePack` (e opcionais `ReadPackPose`, `RenderActorPreview`, filme de vitória).
3. **Trabalhe sempre em candidatos isolados.** Compile com `python -m tools.studio build --pack <id>`. **Nunca** rode `tools/build.cmd` direto na instalação nem `promote` sem pedido explícito do usuário.
4. **Mantenha DLL e shaders do mesmo build.** Os `.cso` compilados e `renderer.dll` devem sempre corresponder; não contamine `packs/<id>/assets/*.cso` enquanto a DLL instalada for de uma versão anterior.
5. **Preserve o espelho do `Builder`.** Sempre que adicionar arquivos compartilhados em `sdk/` ou `engine/` usados pelo build de um pack, atualize `Builder._mirror()` em `tools/studio/project.py`.
6. **Zero vazamento de privados.** Nunca inclua ROMs, saves (`.srm`/`.sav`), estados (`.mss`), replays (`.mmo`), fontes `.blend`/`.glb`/`.fbx`, `models_src/`, `overrides/`, relatórios temporários ou `work/` no Git (exceto `models_src/*.blend` permitidos no `.gitignore`) nem no ZIP (`tools/package.py`).
7. **Nunca delete arquivos de `work/` sem pedido explícito.** `studio clean` é somente leitura por padrão.
8. **Qualidade visual exige inspeção real.** Para qualquer mudança de arte, câmera, iluminação ou cenário, abra e inspecione visualmente as imagens renderizadas em D3D11 (`preview.png`, `overview.png`, `anchors`/`normals`/`wireframe`) — nunca confie apenas em contagens ou hashes.
9. **Código limpo e declarativo.** No Chrono Trigger, declare salas em `packs/chrono-trigger-us/studio.json` (`RoomRegistry`), funções de iluminação via `instanceFlags` (`src/instance_flags.h`) e rigs em `blender/rig.json`. Não volte a colocar `room == N` ou faixas mágicas de junta no HLSL/C++.
10. **Não deixe lixo na raiz ou nos packs.** Scripts temporários, relatórios de auditoria e capturas avulsas ficam em `work/studio/<sessao>/`.

## Ambiente e comandos oficiais (Windows PowerShell 5.1)

Execute sempre da raiz do repositório:

```powershell
# Diagnóstico do ambiente e dos packs
python -m tools.studio doctor

# Compilar candidato isolado (aplica automaticamente fontes em blender/models_src/)
python -m tools.studio build --pack chrono-trigger-us

# Validar assets de um candidato isolado
python packs/chrono-trigger-us/tools/validate.py --root "work/chrono-trigger-us/studio/builds/<BUILD-ID>"

# Suíte de testes unitários (use sempre discover; tests/ não tem __init__.py)
python -m unittest discover -s tests -v

# Suíte de cenários de regressão com telemetria
python -m tools.studio verify --pack chrono-trigger-us --trial <BUILD-ID>

# Prancha de revisão D3D11 no shader real do pack
python -m tools.studio preview-actor --pack chrono-trigger-us --actor Crono --trial <BUILD-ID>

# Captura com debug visual e telemetria
python -m tools.studio capture --pack chrono-trigger-us --scene battle --trial <BUILD-ID> --frames 24 --step 6 --debug-view anchors --telemetry
python -m tools.studio telemetry "<PASTA-DA-CAPTURA>"

# Comparação A/B contra a versão instalada (código 2 se houver diferença)
python -m tools.studio ab --pack chrono-trigger-us --scene square --trial <BUILD-ID> --frames 90 --step 6 --fail-on-diff

# Vídeo comparativo MP4 60 fps (SNES x 3D ou Antes x Depois)
python -m tools.studio video --pack chrono-trigger-us --scene square --ab --trial <BUILD-ID> --frames 180
```

## Skills disponíveis neste repositório

Carregue a skill correspondente antes de iniciar cada tipo de tarefa:

- **`.agents/skills/ct-character-art/SKILL.md`** — criar ou melhorar personagens/atores do Chrono Trigger (`MSH4` + UV + `M3D_MASK`, direção Akira Toriyama, revisão D3D11).
- **`.agents/skills/ct-new-area/SKILL.md`** — adicionar novas salas, áreas externas, NPCs ou encontros de combate no Chrono Trigger.
- **`.agents/skills/mesen3d-debug/SKILL.md`** — investigar e corrigir bugs visuais, de memória/WRAM, câmera, animação, fallback ou desempenho.
- **`.agents/skills/mesen3d-delivery/SKILL.md`** — checklist obrigatório antes de encerrar e apresentar qualquer entrega ao usuário.
