---
name: ct-character-art
description: Criar, remodelar ou texturizar personagens, aliados, inimigos e NPCs do Chrono Trigger em Blender (MSH4 com UV, albedo sRGB e máscara M3D_MASK) seguindo a direção artística Akira Toriyama e validando no shader real D3D11. Use sempre que a tarefa envolver modelagem 3D, pintura UV, expressões faciais, proporções ou atualização de modelos em packs/chrono-trigger-us/.
---

# Arte de Personagens — Chrono Trigger (MSH4 + D3D11)

## Pré-requisito obrigatório

Leia **`packs/chrono-trigger-us/ART_GUIDE.md`** inteiro antes de abrir ou gerar qualquer geometria. Ele é a fonte oficial de escala, câmera ortográfica, proporções Akira Toriyama, paleta sRGB, canais da máscara `M3D_MASK` e orçamentos.

## Regras de modelagem e orçamento

1. **Orçamento pós-modificadores (triângulos totais incluindo expressões/acessórios):**
   - Protagonista ou aliado (Crono, Marle, Lucca, etc.): **4.000–12.000 triângulos**, atlas **1024×1024** + máscara **1024×1024**.
   - Chefe em close (ex.: Gato): **8.000–18.000 triângulos**, **1024²**.
   - NPC próximo ou inimigo comum: **2.000–8.000 triângulos**, **512²**.
   - Figurante / animal pequeno: **500–2.500 triângulos**, **256²–512²**.
   - **Nunca** use subdivisão excessiva para compensar detalhe de pintura — use geometria limpa na silhueta/articulações e pinte costuras, olhos, sobrancelhas, reflexos, fivelas e hachuras no UV.
2. **Escala e eixo:**
   - Blender em metros (`1 u = 0,05 m`), Z para cima, frente em `-Y`, lado esquerdo em `+X`, solas em `Z = 0` (±0,1 u).
   - Altura de autoria para protagonistas/adultos: **48–56 u** (Crono = **51–54 u**, aplicado `0,845` na animação). Preserve a escala relativa ao Crono na prancha.
3. **Rig e propriedade de juntas (`packs/chrono-trigger-us/blender/rig.json`):**
   - Registre o ator, o arquivo `.mesh`, `role` (`hero` / `living` / `environment`), `joints`, `rest` (se necessário) e `hidden` (expressões alternativas / itens de combate ocultos em repouso).
   - Identifique o ator com `m3d_model` e cada peça com `m3d_joint` ou vertex groups (máximo 2 influências por vértice, pesos em `[0, 1]`).
   - Se o ator existir em duas malhas (ex.: casa e campo), use `source` no `rig.json` para compartilhar a mesma fonte `.blend` sem duplicação.
4. **UV e materiais (`MSH4`):**
   - Toda face projetada no atlas 1024² deve ocupar **pelo menos 1 texel²** (zero triângulos pinçados em linha, inclusive pontas de mecha e tampas) e ter margem ≥ 4 texels com bleed de cor para mipmaps.
   - Conecte `Image Texture` plana (sRGB, `EXTEND` para atlas) diretamente a `Base Color` do `Principled BSDF`.
   - Adicione `Image Texture` separada com nome ou label **`M3D_MASK`**, em **Non-Color**, mesma resolução e mesmo UV:
     - `R`: ID de material inteiro `0..31` (sem antialiasing/blur — `0` mantém `m3d_ink`; `2` metal, `4` tecido, `9` couro, `10` pele, `11` cabelo, `15` traço de olhos/boca).
     - `G`: rugosidade (`255` fosco, `0` máximo brilho).
     - `B`: força de contorno (`110–160` pele/cabelo, `150–200` botas, `15–40` traços já pintados).
     - `A`: `255`.
   - Salve a fonte limpa e autocontida (com imagens empacotadas via `pack()`) em `packs/chrono-trigger-us/blender/models_src/<Nome>.blend`.

## Fluxo de build e revisão obrigatória

```powershell
# 1. Compilar candidato isolado (o Builder compila automaticamente models_src/<Nome>.blend)
python -m tools.studio build --pack chrono-trigger-us
$build = "<ID-DO-CANDIDATO>"

# 2. Validar malhas, UVs, CRC32 MSH4 e shaders no candidato
python packs/chrono-trigger-us/tools/validate.py --root "work/chrono-trigger-us/studio/builds/$build"

# 3. Gerar prancha oficial no shader real D3D11 (6 vistas + silhueta/escala + sprite SNES)
python -m tools.studio preview-actor --pack chrono-trigger-us --actor "<Nome>" --trial $build

# 4. Capturar vistas de diagnóstico no jogo real
python -m tools.studio capture --pack chrono-trigger-us --scene "<cena>" --trial $build --debug-view anchors --frames 24 --step 6 --telemetry
python -m tools.studio capture --pack chrono-trigger-us --scene "<cena>" --trial $build --debug-view normals --frames 24 --step 6
python -m tools.studio capture --pack chrono-trigger-us --scene "<cena>" --trial $build --debug-view wireframe --frames 24 --step 6

# 5. Gravar comparativo 60 fps em movimento (cenas onde o personagem aparece)
python -m tools.studio video --pack chrono-trigger-us --scene "<cena>" --ab --trial $build --frames 120 --inputs "<inputs>"

# 6. Rodar verificação de regressão
python -m tools.studio verify --pack chrono-trigger-us --trial $build
```

## Critério de aprovação (auto-revisão obrigatória)

**Abra e inspecione visualmente os PNGs gerados antes de concluir:**

1. **`preview.png` (prancha D3D11):**
   - Confira leitura da silhueta no tamanho reduzido (34 px) e nitidez no close do rosto a 100%.
   - Compare proporções, cores e altura lado a lado com o Crono e com o sprite SNES.
   - Verifique as 6 vistas (`left`, `face`, `front`, `right`, `profile`, `back`) — procure furos na malha, distorção de UV atrás da cabeça/mangas/botas, ou contorno excessivo no rosto.
2. **Expressões e estados de animação:**
   - Se o ator tem olhos fechados, boca aberta/bocejo, arma ou acessórios alternativos, capture e inspecione esses estados isolados e em jogo.
3. **Diagnósticos no jogo:**
   - `anchors`: pés encostados no chão (`Z = 0`) e alinhados à cruz do SNES.
   - `normals`: sem facetas invertidas ou costuras bruscas de iluminação.
   - `wireframe`: densidade limpa dentro do orçamento, sem áreas pretas de excesso de triângulos.
   - Outros atores no mesmo `.mesh` (ex.: Gina e Cat em `actors.mesh`) permanecem 100% intactos.
4. **Cobertura de teste:** confirme que o teste automatizado verifica área UV mínima, normais unitárias, faces não degeneradas e contagem dentro do orçamento.
