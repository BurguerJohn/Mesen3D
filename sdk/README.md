# SDK Mesen3D

O SDK separa o contrato do emulador das regras de cada cartucho. O [guia do Estúdio](../tools/studio/README.md) cobre as operações da janela. Para criar um exemplo compilável, use `python -m tools.studio new-pack --rom "roms/jogo.sfc" --id meu-jogo-us` com uma ROM local sem pack.

## DLL x64

Compile como C++17 com os diretórios `sdk/include` e `engine/Core/SNES` na busca de headers. Use `PackFrame.h` como definição única da ABI. O [exemplo mínimo](../tools/studio/templates/src/renderer.cpp.in) registra `M3D_PLUGIN(game::MemoryReader, game::Renderer)` em uma unidade de compilação.

| Ponto de entrada | Implementação no pack |
| --- | --- |
| `IdentifyScene` | `MemoryReader::identify` reconhece cenas suportadas. Uma seleção vazia deixa o SNES desenhar. |
| `SampleScene` | `MemoryReader::sample` copia os dados necessários da WRAM para o instantâneo corrente. |
| `ScrollScene` | `MemoryReader::scroll` completa a posição de câmera do mesmo quadro. |
| `DrawPack` | `MemoryReader::accepts` filtra o quadro. `Renderer::render` devolve um `m3d::Output` cujos pixels continuam válidos após a chamada. Uma saída vazia preserva a imagem nativa. |
| `ReleasePack` | O SDK descarta a instância do renderizador e seu estado de erro depois que o host encerra a decodificação. |

Mantenha os offsets e as estruturas do cartucho no leitor. O resolvedor de poses e a montagem de cena trabalham com o instantâneo, sem acessar a RAM em outro thread. Os últimos 8.192 bytes de `PackFrame` comportam a página opcional do pack. Reserve uma assinatura, documente as posições em `studio.json` e verifique os limites antes de ler.

* [plugin.h](include/m3d/plugin.h) encapsula o ciclo de vida da instância e impede que exceções atravessem a fronteira C da DLL.
* [d3d11.h](include/m3d/d3d11.h) oferece `m3d::d3d11::Device`, buffers, alvos de cor e profundidade, leitura em CPU, upload, viewport e passes de tela cheia. A posse dos recursos fica com os objetos RAII.
* [math.h](include/m3d/math.h) reúne vetores, interpolação, rotações e matrizes afins. `Transform` e `LocalTransform` mantêm a ordem das somas de cada pack. Alterá-la pode mudar a rasterização por arredondamento.
* [env.h](include/m3d/env.h) lê caminhos Unicode e opções inteiras. `M3D_ASSET_ROOT` aponta para a pasta que contém `assets/`. Os controles de qualidade continuam sendo definidos pelo pack.
* [reload.h](include/m3d/reload.h) habilita `Reloadable<T>` com `M3D_DEV_RELOAD=1`. Construa o substituto completo dentro da função passada a `refresh`. O monitor compara data e tamanho a cada 500 ms, aguarda o fim da escrita indicada por `assets/.m3d-writing` e troca os recursos somente se a revisão permanecer estável. Consulte `M3D_DEV_LOG`. Em modo normal o Mickey usa shaders embutidos, o Chrono lê os arquivos CSO do manifesto e nenhum dos packs monitora o diretório.
* [validation.h](include/m3d/validation.h) reúne verificações de números finitos e de bytecode de shader.

O comando de build de cada pack aceita `test` para produzir uma DLL privada. `tools/build.cmd` compila a engine e os packs instaláveis. Definir `M3D_BUILD_TEST=1` para esse comando mantém as DLLs antigas dos packs disponíveis para A/B. O Estúdio espelha o SDK e o pack em cada compilação.

## Contrato das fontes do Blender

Registre os modelos em `packs/<id>/blender/rig.json`. Use apenas assets listados em `pack.json`. Um exemplo do esquema para uma malha MSH3 é

```json
{
  "default": "Exemplo",
  "models": {
    "Exemplo": {
      "asset": "actors.mesh",
      "joints": { "root": 0, "head": 1 },
      "hidden": []
    }
  }
}
```

Em MQSTAGE3 inclua `"shape"` com o nome da malha no bundle. Em MSH3 os conjuntos de juntas dos atores que dividem o arquivo precisam ser disjuntos. O proprietário de um triângulo é a junta principal do primeiro vértice. Use `rest` com matrizes afins 3 × 4 por índice de junta, ou `"bind_pose": "bind_pose.json"` na raiz do rig com essas matrizes agrupadas por modelo. Sem matrizes, o repouso usa identidades. `hidden` indica peças ocultas no repouso.

Coloque **uma única** fonte por modelo em `blender/models_src/<nome>.blend`, `.glb` ou `.fbx`. Para uma escultura de estudo, **Salvar modelo no pack** preserva a conversão entre a pose exibida e o espaço local do modelo. Um modelo independente usa coordenadas Blender, com 0,05 unidade por unidade de jogo. No arquivo externo use grupos de vértices por junta, ou `m3d_joint` no objeto ou na coleção. O nome da junta também pode ser usado como nome do objeto ou da coleção. Use `m3d_ignore` para excluir uma malha auxiliar.

* [binding.py](blender/binding.py) conserva a instância, as transformações e a associação das peças. As assinaturas ajudam a conservar edições anteriores sem depender da numeração dos vértices.
* [compiler.py](blender/compiler.py) usa o depsgraph, triangula a geometria avaliada e transforma normais com a inversa transposta. MQSTAGE3 usa a influência de maior peso. MSH3 e MSH4 combinam as duas maiores e normalizam os pesos.
* [paint.py](blender/paint.py) exporta a imagem e os UVs em MSH4 e conserva a cor por vértice nas peças sem imagem e no MQSTAGE3. Materiais procedurais complexos exigem conversão prévia para imagem ou cores de vértice.
* [formats.py](blender/formats.py) valida os limites de 4.000.000 de vértices e 20.000.000 de índices triangulados, as juntas, os atributos e a geometria. O formato MSH3 limita cada arquivo a 300 MB. Os formatos binários e os índices das instâncias continuam compatíveis com os packs existentes.
* [sources.py](blender/sources.py) aplica as fontes antes de finalizar a geração dos assets. Os geradores chamam `apply_overrides` depois de escrever as malhas base. O Estúdio também compila fontes no build comum. Uma falha deixa a instalação anterior intacta.

As juntas devem caber na pose do renderizador. Use índices de 0 a 72 em MQSTAGE3 e de 0 a 255 por instância em MSH3 e MSH4 do Chrono Trigger. Para cada alvo da seção `blender` em `studio.json`, liste em `model_assets` as malhas que o gerador já recompila com as fontes editáveis. O Estúdio inclui também as fontes das demais áreas. Assim, recompilar a casa preserva as edições salvas na feira.

Mantenha as fontes editáveis no projeto e distribua apenas os assets de execução. Os estudos, snapshots de memória, fontes de modelo e backups são privados. Para confirmar a seleção usada pelo empacotador, execute `python -m tools.studio doctor` e `python -m unittest discover -s tests -p test_distribution.py -v`.

## Malhas MSH4 com UV

O contrato está em [msh4.py](msh4.py) e [msh4.h](include/m3d/msh4.h). Os inteiros são `uint32` em ordem little-endian. Um arquivo com materiais texturizados tem estes blocos em sequência.

| Bloco | Conteúdo |
| --- | --- |
| Cabeçalho | `MSH4`, quantidade de vértices e quantidade de índices |
| Geometria | Vértices MSH3 de 44 bytes, seguidos pelos índices de 32 bits. A tripla procedural original continua disponível para efeitos e segundo peso de junta. |
| Extensão | `UV04`, quantidade de lotes, quantidade de atlas e CRC32 de todos os bytes restantes |
| Coordenadas | Dois `float32` por vértice. O exportador separa cantos quando os UVs divergem. |
| Lotes contíguos | Quantidade de índices, papel e índice do atlas. O índice 0 usa cor de vértice. Os demais começam em 1. A soma cobre todos os triângulos, na ordem original. |
| Cada atlas | Largura, altura, presença de máscara (0 ou 1) e endereço (0 estender, 1 repetir, 2 espelhar). Seguem o albedo RGBA8 sRGB e, se presente, a máscara RGBA8 linear. A primeira linha corresponde a V = 0. |

Use `role` no rig para indicar `environment` (0), `living` (1) ou `hero` (3). O campo `source` pode indicar outro modelo que contém todas as juntas do primeiro com os mesmos nomes e índices. Uma fonte própria tem precedência. Isso permite reutilizar o protagonista em um conjunto de atores com menos juntas sem atingir outros personagens.

O limite é de 300 MB por arquivo, 65.536 lotes, 128 atlas e 4.096 pixels por eixo. No Blender, ligue uma imagem plana à cor base do Principled BSDF. Ajuste `m3d_resolution` no material (padrão 1024). O nó opcional `M3D_MASK` usa Non-Color e os mesmos UVs. R seleciona um material (0 herda, 1–31 define), G controla a rugosidade e B a intensidade do contorno. A é reservado. Consulte a [tabela de materiais e a escala](../packs/chrono-trigger-us/ART_GUIDE.md).

O renderizador do Chrono lê `jointBase` e `instanceFlags` de `b1`. Os bits 0 e 1 identificam o papel, 2 identifica textura, 3 máscara, 4 recorte por alfa e 5 cenário. O albedo usa mipmaps e filtro anisotrópico. A máscara usa amostragem pontual para preservar IDs. O formato mantém imagens e geometria na mesma unidade de recarga. Com `M3D_DEV_RELOAD=1`, o SDK só troca os recursos depois de validar e enviar a revisão inteira à GPU.
