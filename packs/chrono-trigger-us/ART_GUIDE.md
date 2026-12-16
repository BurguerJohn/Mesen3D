# Direção de arte · Chrono Trigger

A silhueta tem de funcionar quando o personagem ocupa só 34 pixels de altura no enquadramento do quarto. Faça o primeiro teste nessa escala. O close serve para revisar o desenho das curvas, a pintura e as expressões.

A principal referência é a arte de personagens de Akira Toriyama para Chrono Trigger. Use a pose do sprite como referência de ação e de contato com o chão. Compare com o desenho de corpo inteiro para decidir volume de cabelo, proporção, distribuição das dobras e cor.

## Escala e câmera

- No Blender, trabalhe em metros, com Z para cima, frente em −Y, lado esquerdo do personagem em +X. Uma unidade de malha (u) equivale a **0,05 m** no arquivo. Mantenha a sola em Z = 0, com tolerância de 0,1 u.
- A posição de tela do SNES usa 256 × 224. Antes da rotação de câmera, `mapPos(x, y, h) = (x − 128, (112 − y) / 0,65, h)`. Um pixel horizontal vale 1 u (5 cm) e um pixel vertical de deslocamento no piso vale 1,538 u (7,69 cm). A altura é um eixo independente.
- Crono em repouso, da sola à ponta mais alta, deve medir **51–54 u** (2,55–2,70 m no arquivo). Mire em 40–43 u até a faixa. A animação aplica 0,845 uma única vez. Uma fonte de 52,85 u resulta em 44,66 u no mundo. Conserve o tamanho de autoria ao salvar. Aplique a escala de cada outro personagem conforme o respectivo rig.
- Use 48–56 u para adultos de porte semelhante, 32–41 u para crianças e 62–72 u para um adversário grande como Gato. Em silhuetas incomuns, registre a altura aprovada junto da referência.
- A projeção é ortográfica. O estudo coloca a câmera **700 u (35 m)** atrás do alvo ao longo do eixo de visão. A largura do quadro controla a escala aparente. Uma haste vertical de altura `H` ocupa aproximadamente `H × cos(inclinação) × 256 / largura` pixels na referência de 256 px.

| Enquadramento inicial | Giro | Inclinação | Largura em u |
| --- | ---: | ---: | ---: |
| Quarto | −7° | 40,54° | 256 |
| Sala | +6° | 40,54° | 260 |
| Praça | −8,4° | 32,45° | 217 |
| Sino | −5,4° | 32,61° | 224 |
| Arena | −12° | 32,1° | 217 |
| Duelo, referência com 50 u entre atores | −55,4° | 16,8° | 162 |

Os valores iniciais vêm de [studio.json](studio.json). Escadas, deslocamento, golpe e reação alteram a câmera em [camera.h](src/camera.h). Revise o personagem de costas na praça, de frente no quarto e de perfil na luta. A prancha usa 5° nas vistas de corpo inteiro e 1° no detalhe. O giro de três quartos é ±36°.

## Desenho e proporções

- **Cabeça e expressão.** Em Crono, reserve 39–43% da altura total para o conjunto que vai do queixo à ponta do cabelo. Deixe as maçãs largas, queixo curto, nariz com duas ou três facetas. Os dois olhos juntos ocupam 76–84% da largura do rosto. Incline a sobrancelha em direção à ponte do nariz. Mantenha uma área clara entre pálpebra e íris. Desenhe o brilho, os cílios e o sorriso no UV. Inspecione olhos abertos e fechados, boca neutra e bocejo.
- **Cabelo.** Agrupe mechas grandes em leques assimétricos que se leem de frente, de perfil e de cima. Faça as raízes se sobreporem, separe as pontas no contorno e varie o comprimento dos reflexos. A faixa clara separa a massa vermelha dos olhos. As duas pontas de tecido acompanham a junta `band`.
- **Corpo.** Mantenha punhos ou luvas com 3,5–4,5 u de largura. Agrupe as falanges em volumes que continuem legíveis a distância. Botas de 4,8–5,5 u de largura e 7–8 u de comprimento dão peso à passada. Confira os tornozelos de perfil na escada.
- **Roupa.** Dê volume ao lenço e à gola. Separe as dobras maiores por duas famílias de sombra quente e fria. Deixe a cintura presa ao tronco e aumente o peso das coxas até a barra. Confira a perna levantada no primeiro passo, a bolsa de costas e o lenço durante a corrida e o golpe.

### Paleta de referência em sRGB

| Região | Sombra | Cor local | Luz |
| --- | --- | --- | --- |
| Cabelo | `#622135` | `#CA301B` | `#FF934B` |
| Pele | `#C07C68` | `#FFCC9E` | `#FFDAB2` |
| Íris e traço | `#291521` | `#237497` | `#D5FFF4` |
| Lenço | `#AA4318` | `#FFCD3A` | `#FFF0A3` |
| Túnica | `#20374A` | `#52889B` | `#C5D3CC` |
| Calça | `#A47051` | `#E4CA9F` | `#F8E1BB` |
| Couro | `#462333` | `#A54527` | `#FFBE6B` |

Use traço marrom-violeta nos encontros e uma cor de sombra local nos vincos. Limite o branco puro a reflexos pequenos. Deixe sombra projetada, oclusão, contato e contorno externo para os passes do jogo. Evite uma sombra de nariz pintada sobre a própria sombra da geometria.

## Orçamento por ativo

Conte os triângulos **depois dos modificadores**, somando todos os objetos, trocas de expressão e acessórios do ator. Meça a malha uma vez na prancha. A telemetria do quadro inclui várias malhas e pode contar a mesma geometria em mais de um passe.

| Categoria | Triângulos | Albedo sRGB | Máscara opcional |
| --- | ---: | ---: | ---: |
| Protagonista ou aliado | 4.000–12.000 | 1024² | 1024² |
| NPC próximo | 2.000–6.000 | 512² | 512² |
| Figurante ou animal pequeno | 500–2.500 | 256²–512² | mesma resolução |
| Inimigo comum | 2.000–8.000 | 512² | 512² |
| Chefe em close | 8.000–18.000 | 1024² | 1024² |
| Objeto recorrente | 100–2.000 | 256²–512² compartilhado | conforme material |
| Módulo de cenário | 1.000–10.000 | 512²–1024² | conforme material |

Priorize o contorno, articulações e mudanças de plano. Reserve cerca de 40% dos triângulos do protagonista para rosto e cabelo. Use pintura UV para costuras, emblemas, hachuras e reflexos. Reutilize ilhas quando a simetria ajudar. Preserve ao menos 4 texels de separação em 1024² e prolongue a cor além da borda para os níveis de mipmap. Um par de imagens RGBA8 em 1024² ocupa 8 MiB no arquivo de malha. Prefira um atlas por ator e confira o número de chamadas na telemetria.

Na fonte do Crono, cada triângulo projetado no atlas de 1024² ocupa ao menos um texel quadrado. Verifique essa área depois de triangular, inclusive nos fechamentos das peças. Pinçar toda a ponta de uma mecha na mesma linha do UV impede pintar o acabamento. Use as emendas marcadas no Blender para abrir essas regiões sem deslocar a pintura do rosto. A malha de campo soma 11.278 triângulos, dos quais 4.602 formam a cabeça, o cabelo, a faixa e as feições em repouso. A variante da casa usa 10.626 triângulos.

## Fonte editável e materiais

1. Salve a cena em `blender/models_src/<nome>.blend`, com imagens empacotadas. Use o nome exato em [rig.json](blender/rig.json). A fonte [Crono.blend](blender/models_src/Crono.blend) alimenta `crono.mesh` e o papel `Crono-house` em `actors.mesh`. A casa preserva Gina e o gato. Só crie uma fonte independente de `Crono-house` se a diferença for intencional.
2. Identifique o ator com `m3d_model` e cada peça com `m3d_joint` ou grupos de vértices com nomes de juntas. Até duas influências são preservadas por vértice. No Crono, a coleção de expressões e combate fica oculta em repouso. O compilador inclui suas peças. Para editar uma expressão, oculte a alternativa enquanto revisa.
3. Desdobre o UV com emendas atrás da cabeça, dentro das mangas e sob as solas. Ligue a saída Color de uma Image Texture plana em sRGB diretamente a Base Color do Principled BSDF. Para materiais compostos, asse a cor antes da exportação. Albedo com alfa menor que 0,5 é recortado, inclusive no mapa de sombras. Use `EXTEND` para um atlas. Também há repetição normal e espelhada.
4. Para controlar o acabamento, adicione uma Image Texture com nome ou rótulo `M3D_MASK`, em **Non-Color**, com mesmo UV e dimensões do albedo. Deixe esse nó separado da cor base. A máscara usa dados inteiros de 8 bits. Desative suavização e mistura ao pintar IDs de material.
5. A propriedade inteira `m3d_resolution` no material limita o maior lado da imagem, com padrão de 1024. Em peças sem imagem, use `Paint` ou cor simples. A malha inteira pode continuar em MSH3 quando todas as peças usam cor de vértice.

| Canal da máscara | Valor e uso |
| --- | --- |
| R | 0 preserva `m3d_ink`. De 1 a 31 define o material. Use 2 para metal, 4 para tecido, 9 para couro, 10 para pele, 11 para cabelo e 15 para os traços dos olhos e boca. |
| G | Rugosidade. 255 deixa o pigmento fosco, 0 dá o máximo de brilho adicional. Use 220–255 para tecido ou pele e 80–180 para metal ou couro. |
| B | Força do contorno de 0 a 255. Use 110–160 em pele e cabelo, 150–200 em botas e 15–40 nos traços já pintados. |
| A | Reservado. Mantenha 255. |

## Como aprovar uma revisão

Execute a partir da raiz do repositório. Use o mesmo identificador em todas as etapas. O build fica em `work/chrono-trigger-us/studio/builds/`.

```powershell
python -m tools.studio build --pack chrono-trigger-us
$build = "ID-DO-CANDIDATO"
python packs/chrono-trigger-us/tools/validate.py --root "work/chrono-trigger-us/studio/builds/$build"
python -m tools.studio preview-actor --pack chrono-trigger-us --actor Crono --trial $build
python -m tools.studio capture --pack chrono-trigger-us --scene bedroom --trial $build --debug-view anchors --frames 24 --step 4
python -m tools.studio capture --pack chrono-trigger-us --scene battle --trial $build --debug-view normals --frames 24 --step 4
python -m tools.studio capture --pack chrono-trigger-us --scene square --trial $build --debug-view wireframe --frames 24 --step 4
python -m tools.studio ab --pack chrono-trigger-us --scene bedroom --trial $build --frames 96 --inputs "down:29,left:25,down" --video
python -m tools.studio verify --pack chrono-trigger-us --trial $build
```

- [ ] Na prancha, confira seis vistas, tamanho relativo a Crono, triângulos totais, atlas e contorno. Amplie o PNG do rosto a 100%.
- [ ] Em `anchors`, confira sola e chão. Em `normals`, procure costuras de iluminação e faces invertidas. Em `wireframe`, procure subdivisões sem efeito na silhueta.
- [ ] Em A/B, use os mesmos estados e comandos de [scenarios.json](tests/scenarios.json) no quarto, praça e combate. Compare o personagem em movimento a 60 fps. Preserve o HUD, a orientação e o modo de renderização.
- [ ] Verifique as cinco cenas, o dano ao Gato e os tempos. Só aceite o escurecimento previsto nas transições. Anexe `preview.json`, os comparativos e o resultado de `verify` à revisão antes de instalar.
