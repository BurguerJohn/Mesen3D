---
name: mesen3d-delivery
description: Executar o portão final de qualidade antes de encerrar qualquer tarefa ou sprint no Mesen3D e apresentar o resultado ao usuário. Use sempre antes de concluir uma entrega de código, arte, área nova ou correção de bug.
---

# Portão de Entrega — Mesen3D

Execute este checklist **antes** de declarar qualquer tarefa concluída. Não pule etapas e não reporte números que você não tenha acabado de medir no candidato final.

## 1. Isolamento e higiene

- [ ] A instalação em `player/renderers/` e os assets promovidos em `packs/<id>/assets/` permanecem intactos (salvo pedido explícito do usuário para promover).
- [ ] O candidato final está isolado em `work/<pack>/studio/builds/<BUILD-ID>/`.
- [ ] Não há arquivos temporários, logs, scripts avulsos ou capturas soltos na raiz do repo nem dentro de `packs/`. Todo relatório/evidência desta entrega está organizado em `work/studio/<nome-da-entrega>/`.
- [ ] Confira `git status -s`: nenhum arquivo privado (`.sfc`, `.mss`, `.mmo`, `.mp4` de teste, `.blend1`, `.log`, `work/`) aparecendo como rastreado.

## 2. Validações automatizadas obrigatórias

Execute a partir da raiz do repositório no candidato final (`$build`):

```powershell
# 1. Validação dos assets do candidato isolado
python packs/chrono-trigger-us/tools/validate.py --root "work/chrono-trigger-us/studio/builds/$build"

# 2. Diagnóstico geral dos packs e ambiente
python -m tools.studio doctor

# 3. Suíte completa de testes automatizados (Python + Blender + nativos C++/D3D11)
python -m unittest discover -s tests -v

# 4. Cenários de regressão completos com telemetria
python -m tools.studio verify --pack chrono-trigger-us --trial $build
```

- Se tocou em `sdk/`, `tools/package.py` ou no formato de malha/asset, valide também `tests/test_distribution.py` e o pack `magical-quest-us-r1` (`packs/magical-quest-us-r1/tools/validate.py`).
- Se a tarefa **não** deveria alterar a imagem de cenários existentes, rode `ab --fail-on-diff` nesses cenários e confirme **zero diferenças de pixel e zero divergências de modo**.

## 3. Evidências visuais (quando houver mudança visual ou de arte)

- [ ] **Inspecione visualmente** as imagens geradas antes de entregar — nunca aprove às cegas.
- [ ] Para personagens/atores: anexe a prancha `preview.png` (D3D11) + contagens de triângulos antes/depois + debug views relevantes (`anchors`, `normals`, `wireframe`).
- [ ] Para novas áreas ou mudanças de cena/animação: anexe capturas `overview.png`, `anchors` e vídeo comparativo MP4 a 60 fps (`SNES × 3D` ou `Antes × Depois`).
- [ ] Informe o impacto medido pela telemetria (`render_ms`, `gpu_ms`, `triangles`, `draw_calls`, tamanho dos arquivos alterados).

## 4. Formato da resposta final ao usuário

Apresente um resumo curto e objetivo contendo:
1. **ID do candidato isolado** (`work/<pack>/studio/builds/<BUILD-ID>`) e como testar no Estúdio.
2. **Tabela de validações** (compilação, `validate.py`, `unittest`, `verify`, `ab` quando aplicável).
3. **Links diretos** para as evidências visuais (`preview.png`, vídeos `.mp4`, `verify` HTML, relatório se houver).
4. **Riscos, pendências ou trade-offs honestos** (ex.: custo em ms, tamanho em MiB, limitações conhecidas).
5. Confirmação explícita de que **não promoveu** o candidato (aguardando revisão/autorização do usuário).
