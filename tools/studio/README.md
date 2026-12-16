# Estúdio Mesen3D

Abra [studio.cmd](../../studio.cmd) na raiz do projeto. A janela mostra as ROMs reconhecidas pelo conteúdo, os estados locais, as capturas e as versões de teste de cada jogo. Ao reabrir, o Estúdio destaca a cena nomeada da captura mais recente. Ele é uma ferramenta para desenvolvimento no Windows. O jogador continua usando o launcher normal.

## Primeiro teste

1. Escolha um jogo e selecione a cena na coluna esquerda. **Galeria** ou **Ctrl + G** mostra miniaturas dos estados e replays. Use a rodinha para mudar de página e busque pelo nome ou pela descrição, com ou sem acentos. Desative **Preferir capturas 3D** para ver as imagens do SNES. **Abrir estado local** lê um `.mss` no lugar em que está. Confirme que ele pertence ao cartucho selecionado.
2. Comece com 90 quadros e intervalo 6. Deixe o campo de botões vazio para não apertar nada ou use `right:30,right+b:12,-:5,left`. Clique em **Capturar**.
3. Arraste na linha do tempo ou use **←** e **→**. **Espaço** reproduz as imagens salvas. A prévia desacelera sequências muito rápidas. Passe o mouse sobre a linha para consultar o quadro da ROM, inclusive entre duas imagens.
4. Em **Dividir**, arraste a divisória entre SNES e 3D. Use a rodinha para ampliar e arraste com o botão direito para mover. **Pasta** abre a captura, com as imagens, o resumo e os dados.
5. Para comparar código novo, clique em **Criar versão de teste**. Se quiser regenerar modelos também, escolha primeiro um alvo do Blender. **A / B** repete os mesmos comandos na instalada e na versão de teste. Nesse modo, a divisória compara A e B. **Antes** mostra A, **Saída** mostra B e **Diferença** amplia a diferença de cor em 4×.

Os números após os botões são durações em quadros. Use `+` para combinar botões, vírgula para separar etapas e `-` para soltar o controle. Uma etapa final sem duração ocupa o tempo restante. Os nomes aceitos são `up down left right a b x y l r start select`. Um replay fornece os próprios comandos.

## Verifique várias cenas

Na **Galeria**, filtre as cenas pelo nome e clique em **Verificar lista**. O número no botão inclui todas as páginas filtradas. O Estúdio usa a versão selecionada no painel **Captura**. Cada cena roda por 24 quadros, com intervalo de 6, câmera padrão e controle neutro ou os comandos do replay. Se a prévia sair escura, o Estúdio repete essa cena com 180 quadros. Uma lista grande pode levar vários minutos. **Cancelar verificação** interrompe o trabalho entre cenas e preserva o relatório anterior.

O relatório abre no navegador e funciona offline. Os filtros separam 3D contínuo, primeiro quadro em SNES, transições, trechos inteiros em SNES, pontos para revisar e erros. Expanda **Ver quadros** para conferir os intervalos e a quantidade de telas pretas nos quadros sem 3D. Uma tela nativa na carga do estado ou em um menu pode ser esperada. Para investigar um caso, abra a cena e use **Capturar** com intervalo 1.

Cada verificação mantém uma miniatura por cena, o relatório HTML, uma planilha CSV e os dados JSON. Os demais arquivos são temporários. **Último relatório** reabre o resultado mais recente. A galeria prioriza capturas completas e usa como alternativa a prévia 3D mais recente de cada cena na versão instalada. Ao abrir essa prévia, o Estúdio recupera a duração e o intervalo usados. Faça uma captura para acessar a pose, os sprites e a exportação. A troca do estado invalida a miniatura correspondente.

## Editar um ator ou objeto no Blender

1. Pare em um quadro 3D. **Exportar .blend** cria um estudo na pose da cena. **Exportar em repouso…** isola um modelo de `blender/rig.json`. Os dois incluem as imagens de referência do SNES e do renderizador. Guarde o estudo na pasta da captura. Pode mudar o nome do arquivo.
2. Ajuste, esculpa, remalhe, duplique ou substitua a geometria. O compilador avalia os modificadores na exportação. Para acrescentar uma peça, duplique outra da junta desejada ou crie a malha na coleção do ator. Defina a propriedade personalizada `m3d_joint` com o nome ou número da junta. Também pode usar grupos de vértices com os nomes do rig. Edite uma instância de cada modelo compartilhado por vez. A alteração se aplica a todas as instâncias. Se a junta estiver oculta, escolha outro quadro ou use o repouso.
3. Pinte a camada **Paint**, use uma cor base no Principled BSDF ou ligue uma imagem com UV à cor base. No Chrono Trigger, a imagem e a máscara opcional `M3D_MASK` ficam dentro da malha MSH4. As faces sem textura conservam a cor de vértice. MQSTAGE3 continua amostrando a imagem nos vértices. Se uma remalha apagar Paint, os novos estudos mantêm uma cor aproximada por peça. Veja os [formatos e limites do SDK](../../sdk/README.md).
4. Clique em **Testar .blend / GLB / FBX…** para compilar um candidato isolado. Em **Produção…** também é possível importar GLB ou FBX dentro de um estudo e conferir o encaixe antes de testar. O Blender converte os eixos e o Estúdio ajusta a escala e centraliza o modelo. Confira a orientação e as juntas antes de salvar.
5. Use **A / B** e **Testar 3D**. Para iterar com o Mesen aberto, selecione um candidato, marque **Recarga automática (dev)** e clique em **Testar 3D**. Teste outra edição ou recompile no mesmo pack. A sessão privada verifica as malhas e os shaders compilados a cada meio segundo. Se a leitura falhar, mantém a última versão válida e registra o aviso em `studio/dev/<sessão>/reload.log`. Mudanças no código da DLL exigem reabrir a sessão.
6. Para incorporar o trabalho, use **Salvar modelo no pack…** e selecione o ator. O Estúdio prepara uma fonte limpa em `packs/<id>/blender/models_src/<ator>.blend`, testa sua recompilação e guarda a fonte anterior em `studio/model-backups/`. Os geradores de cenário aplicam essas fontes nas próximas compilações. Salvar cria um candidato. Para trocar a versão do jogador, use **Promover**.

Se o player ainda usa uma DLL antiga, comece por **Criar versão de teste** com **Código e shaders**. Selecione essa versão antes de capturar e editar. O estudo conserva a DLL e os modelos da captura original. O Estúdio avisa quando não detecta a opção de recarga na DLL escolhida. Durante a sessão, a barra inferior mostra o resultado da última recarga e **Log da recarga** abre os detalhes.

### Revisar o modelo no D3D11

Escolha a versão de teste do Chrono Trigger e um ator em **Produção…**. Use **Prévia no shader do jogo · D3D11** para abrir a prancha. A CLI usa o último candidato por padrão. Sem nenhum candidato, compila uma versão local. A opção `--installed` exige que a DLL instalada ofereça `RenderActorPreview`.

```powershell
python -m tools.studio build --pack chrono-trigger-us
python -m tools.studio preview-actor --pack chrono-trigger-us --actor Crono
python -m tools.studio preview-actor --pack chrono-trigger-us --actor Gato --trial ID-DO-BUILD
```

O Estúdio abre a DLL do candidato em um processo separado e usa os shaders desse mesmo build. As cinco vistas de corpo inteiro e o detalhe são renderizados em repouso com iluminação externa fixa. O detalhe enquadra o rosto quando configurado em `preview.faces`. Nos objetos sem cabeça, enquadra a região central da geometria. A altura impressa é a da malha antes da escala da animação.

Para os visitantes da praça, selecione qualquer parte do personagem. A prancha reúne as peças de `preview.assemblies` em `studio.json` e registra os nomes em `actor.parts`. Cada peça continua editável em separado no rig. Use `preview.faces` e `preview.details` para escolher o centro XYZ e a largura do detalhe em unidades de jogo.

O recorte do SNES depende de uma captura compatível com OAM e VRAM e de um mapeamento em `pose_catalog` ou `preview.sprites`. Use `--capture PASTA` para fixar a origem. Sem essa opção o Estúdio procura nas capturas recentes. Guarde `preview.json` junto da prancha para identificar a GPU, o build, os hashes, os ângulos, as contagens e a origem do recorte. Veja o [guia de arte](../../packs/chrono-trigger-us/ART_GUIDE.md).

Ao testar a primeira edição com UV sobre uma versão antiga, o Estúdio recompila a DLL e os shaders na cópia de teste. Para atualizar o atlas durante o jogo, ative **Recarga automática (dev)** e teste outra edição da malha correspondente. O albedo e a máscara fazem parte da mesma revisão de `.mesh`. Uma revisão incompleta mantém a imagem anterior e gera um aviso no log.

### Instalar e desfazer

Confira o candidato em **A / B**, feche o player e use **Promover**. O Estúdio verifica o manifesto, os hashes e o validador do pack, guarda a DLL e os assets atuais em `studio/backups/<id>/` e instala os arquivos de execução. **Restaurar…** usa um desses backups. A restauração também guarda uma cópia do que estiver instalado. Fontes editáveis e saves ficam separados da instalação.

### Catálogos, investigação e vídeo

Abra **Produção…** e escolha uma cena, os destaques ou uma captura aberta. O **Catálogo de poses** agrupa pose, ação e sala, com contagem e recortes do mesmo quadro. Confira os alertas de sprite invisível, ausência de 3D, giro breve e pose desconhecida. Uma captura com intervalo maior que 1 pode contar uma pose sem ter salvo a imagem correspondente. Para obter todos os recortes, refaça o catálogo a partir da cena.

**Investigar WRAM** registra movimentos de teste quando o campo de botões está vazio. Escolha sessões curtas com deslocamentos, saltos e salas diferentes. Uma captura já gravada exige `--wram`. O relatório mostra candidatos em ordem de pontuação, inclusive empates. Confirme os offsets em outras sessões. O arquivo `fields.json` propõe uma página. É preciso copiar os campos da WRAM para a página estendida em `SampleScene` antes de usar a proposta em `studio.json`.

**SNES × 3D** e **Antes × depois** exportam MP4 H.264 a 60 fps. A partir de uma cena ou estado, o Estúdio grava todos os quadros. A partir de uma captura com intervalo, cada imagem permanece até a próxima amostra. Selecione a captura B para usar uma comparação já pronta. **Ficha e giro 360°** gera uma ficha de oito vistas e um vídeo do modelo selecionado em repouso, no Blender em segundo plano.

## Sprites e falhas no movimento

**Sprites** reconstrói a camada de objetos a partir das duas páginas de tiles, paletas e OAM do SNES. Um clique agrupa peças vizinhas. **Ctrl + clique** inclui ou exclui uma peça. Clique no fundo para limpar. **Exportar sprites** grava o grupo ou todos os objetos, além das posições, paletas, índices, espelhamentos e células de 8×8. A aproximação por vizinhança pode unir personagens encostados. O inspetor omite as máscaras de fundo, janelas e limites de sprites por linha.

A linha do tempo usa verde para 3D, azul para um quadro sem chamada ao renderizador e laranja quando a chamada retorna ao SNES. Os triângulos marcam interrupções de até três quadros e inversões breves entre esquerda e direita. Uma transição, um menu ou uma mudança de direção intencional também pode causar esses sinais. A análise de direção depende do indicador de herói válido do pack.

A captura comum permite de 1 a 1.200 quadros com até 60 imagens por sequência. Em `capture --video`, `ab --video` ou uma nova gravação de vídeo, o intervalo é 1 e o limite de 60 imagens deixa de valer. Reserve espaço para todas as imagens e dados intermediários. O intervalo filtra as imagens pelo número absoluto do quadro da ROM. Para ver cada imagem, use 60 quadros e intervalo 1. A comparação verifica os pixels da PPU e os dados de sprites em todos os quadros. Ela recusa percursos divergentes. O A/B mede o número de pixels diferentes nas imagens salvas. Entre elas, compara a resolução e o hash SHA-256 das cores RGB de cada quadro renderizado. Em capturas antigas sem esses hashes, a contagem de imagens verificadas pode ser menor. Consulte `changed_frames` em `comparison.json` para descobrir os números dos quadros e refaça o trecho com intervalo 1 para ver o recorte. O tempo de render indica somente a chamada a `DrawPack`, em uma sessão de teste.

## Diagnóstico e regressão do Chrono Trigger

Escolha a versão de teste na janela principal. Em **Produção…**, use **Verificar cenários** para testar todos os roteiros do pack. Para examinar uma cena, escolha a visualização e clique em **Capturar telemetria**. **Resumo da captura** abre o relatório de uma gravação existente. **Abrir JSONL…** também funciona com o arquivo gravado durante uma partida.

Na raiz do repositório, com a ROM e os cinco estados locais disponíveis, use o PowerShell.

```powershell
python -m tools.studio build --pack chrono-trigger-us
python -m tools.studio verify --pack chrono-trigger-us
python -m tools.studio capture --pack chrono-trigger-us --trial --scene battle --frames 24 --step 6 --debug-view anchors --telemetry
python -m tools.studio telemetry "caminho/da/captura"
python -m tools.studio ab --pack chrono-trigger-us --trial --scene square --frames 90 --step 6 --inputs up+b --fail-on-diff
```

A CLI de `verify` usa o build mais recente por padrão. Fixe um candidato com `--trial ID` ou use `--installed`. A janela usa a seleção atual. A verificação exige uma DLL com telemetria. O código 0 indica aprovação e o código 2 indica falha em um cenário. O arquivo `studio/audits/<id>-verify/index.html` reúne as amostras, os limites, os eventos e a linha do tempo. Os estados de teste devem se chamar `bedroom`, `living-room`, `square`, `gato` e `battle`.

| Visualização | Como ler |
| --- | --- |
| `anchors` | Cruzes nos pés observados no SNES, caixas e números dos slots. O centro da câmera fica em branco. |
| `joints` | Pivôs das articulações projetados na tela. |
| `normals` | Direções das normais de superfície em RGB. |
| `depth` | Profundidade em tons de cinza. |
| `wireframe` | Arestas dos triângulos do passe de geometria. |

Para acompanhar a vitória, defina `$env:M3D_TELEMETRY = "$PWD\vitoria.jsonl"` antes de abrir o Estúdio, use **Testar 3D** e avance até a premiação. A sessão de teste respeita também `M3D_DEBUG_VIEW`. Remova essas variáveis do ambiente ao terminar. A CLI `telemetry` aceita o próprio arquivo ou a pasta de captura, inclusive sem a ROM. A duração da reprodução inclui a abertura do decodificador. A última posição é amostrada a cada 250 ms. Um término antecipado ou erro de reprodução aparece em **Anomalias**.

Os tempos da GPU vêm de consultas D3D11. Uma amostra indisponível fica fora da média. A leitura inclui a espera pela GPU, por isso esses tempos podem se sobrepor. A telemetria cobre a sessão inteira, inclusive os últimos quadros processados durante o encerramento do Mesen. O cálculo da proporção 3D considera apenas a janela pedida.

Os limites de `tests/scenarios.json` cobrem proporção 3D, interrupções, inversões, mediana em ms, deslocamento, ordem das salas e eventos como a redução de HP. Cada motivo de fallback tem um teto em quadros e motivos ausentes têm teto zero. O A/B mantém a comparação exata de todos os quadros. Para reduzir diferenças entre processos durante a inicialização da GPU, `ab_settle_ms` reserva uma pausa única após gravar a primeira imagem 3D de cada lado. Só o monitor de A/B aplica a pausa, fora da medição de `DrawPack`.

## Pastas e requisitos

A execução normal pelo botão **Jogar 3D** ou **SNES** usa o player instalado e seus saves. **Testar 3D** usa uma cópia do player com saves separados. Capturas são feitas com o Mesen em modo de teste, configuração padrão e pastas descartáveis. O estado ou replay selecionado é lido diretamente. Teste sempre o arquivo da revisão correta.

| Pasta dentro de `work/<id>/` | Conteúdo |
| --- | --- |
| `demos/states/`, `demos/replays/` | Estados `.mss` e replays `.mmo` locais. Para aparecerem na lista, use nomes únicos com letras minúsculas sem acentos, números, hífen ou sublinhado. |
| `studio/captures/` | Uma pasta por sessão. `report.json`, `timeline.csv`, `overview.png`, imagens e poses. As comparações ficam na pasta B. Os estudos editáveis ficam junto da captura. |
| `studio/audits/` | Relatórios de verificação em lote. Mantenha `index.html` com as imagens e tabelas da mesma pasta. |
| `studio/builds/` | Versões de teste com assets, DLL e log. Mantenha a versão associada aos estudos que pretende editar. |
| `studio/backups/`, `studio/model-backups/` | Instalações anteriores e fontes editáveis anteriores. |
| `studio/dev/` | Recursos e log de recarga das sessões de desenvolvimento. |
| `studio/probes/`, `studio/poses/` | Relatórios de investigação e catálogos offline. |
| `studio/videos/`, `studio/turnarounds/` | Vídeos comparativos, fichas e giros de modelos. |
| `studio/previews/` | Pranchas do shader D3D11, imagens individuais e metadados da revisão. |
| `studio/test-saves/` | Saves de sessões interativas da versão de teste. |
| `../studio/` | Cache compartilhado do monitor, cópias temporárias do player e exportações avulsas de OBJ. |

O comando `clean` mede o tamanho lógico dos arquivos de `work/`. Por padrão ele só mostra o uso do disco. A remoção exige **tanto** `--apply` **quanto** uma categoria explícita. A opção `--pack` limita o alcance. Estudos em andamento, capturas e versões de que eles dependem, backups, saves e categorias desconhecidas ficam protegidos. Confira a simulação antes de remover qualquer arquivo. O histórico de capturas e os relatórios não vão para o ZIP.

Use Windows x64 com Direct3D 11, Python 3.9 ou mais recente com Tk, Pillow 9.1 ou mais recente, o player compilado e as ferramentas C++ do Visual Studio 2022 com Windows SDK. O monitor é compilado automaticamente na primeira captura 3D. Blender 5.2 foi usado nos testes. O Blender inclui NumPy para a edição de malhas. Para a análise de memória e os catálogos instale também NumPy no Python externo. Os vídeos usam ffmpeg com libx264. O Estúdio procura `FFMPEG_EXE`, o PATH e o binário de `imageio-ffmpeg`. Se necessário, defina `BLENDER_EXE` com o caminho do executável. A janela interativa aberta no Blender é independente do processo de exportação.

## Terminal

Execute na raiz. Os exemplos com `--scene` dependem dos estados privados de mesmo nome. Use `--rom` para distinguir cópias do mesmo cartucho e `--state` para usar outro arquivo. Para iniciar no primeiro quadro da ROM, omita ambos os argumentos de cena.

```powershell
python -m pip install "Pillow>=9.1" numpy imageio-ffmpeg
python -m tools.studio doctor
python launch.py --list
python -m tools.studio audit --pack magical-quest-us-r1 --all --extend-dark
python -m tools.studio audit --pack chrono-trigger-us --scenes battle gato --frames 90 --step 6
python -m tools.studio capture --scene walk --frames 120 --step 6 --inputs right
python -m tools.studio build --pack magical-quest-us-r1 --blender stage
python -m tools.studio ab --scene swat --frames 84 --step 7
python -m tools.studio build --pack chrono-trigger-us --blender house
python -m tools.studio capture --scene battle --camera 7 --trial
python -m tools.studio capture --rom "roms/example.sfc" --original
```

Para escolher um teste anterior, use `--trial` seguido do nome da pasta da versão em `studio/builds/` com `capture`, `ab` ou `audit`. Sem o nome, `--trial` usa o mais recente. Sem `--scenes` ou `--all`, `audit` verifica as cenas em destaque ou as primeiras doze do pack. A opção `--extend-dark` permite repetir cenas com prévia escura em 180 quadros. Sem ela, o terminal respeita a duração exata.

Para trabalhar com uma captura já gravada, substitua os exemplos pelos caminhos locais e pelo número de um quadro salvo.

```powershell
python -m tools.studio study "pasta-da-captura" --frame 2310
python -m tools.studio edit "pasta-da-captura/personagem.blend"
python -m tools.studio sprites "pasta-da-captura/2310.objbin" --slot 2
python -m tools.studio compare "pasta-A" "pasta-B" --fail-on-diff
```

`capture`, `ab` e `audit` aceitam `--require-3d` e retornam código 2 se algum quadro ficou em SNES. Use essa opção em trechos de 3D contínuo. A própria carga de certos estados pode produzir um primeiro quadro nativo. `compare --fail-on-diff` e `ab --fail-on-diff` devolvem 2 para mudanças de imagem, resolução ou modo. Erros de leitura, compilação e sincronia devolvem 1. `sprites --index N` também lê um registro de um `.objbin` longo de `python launch.py --capture`.

## Comandos de produção

Ajuste os caminhos, o nome do ator, o ID do build e o ID do backup aos arquivos locais. O ID é o nome da pasta que o Estúdio mostra ao terminar. A etapa de instalação é separada do teste.

```powershell
python -m tools.studio study "pasta-da-captura" --frame 2310 --actor Mickey
python -m tools.studio study "pasta-da-captura" --frame 2310 --actor Mickey --import-model modelo.glb
python -m tools.studio test-model modelo.glb --pack magical-quest-us-r1 --actor Mickey
python -m tools.studio save-model "pasta-da-captura/personagem.blend" --actor Mickey
python -m tools.studio ab --scene walk --trial ID-DO-BUILD --inputs right --fail-on-diff
python -m tools.studio promote ID-DO-BUILD
python -m tools.studio rollback ID-DO-BACKUP
```

```powershell
python -m tools.studio poses --pack magical-quest-us-r1 --scenes walk lake swat --inputs right
python -m tools.studio poses --pack chrono-trigger-us --scenes bedroom square battle
python -m tools.studio capture --scene walk --frames 280 --step 7 --wram --inputs="-:30,right:90,right+b:30,left"
python -m tools.studio probe-ram --pack magical-quest-us-r1 --scenes walk jump1 treetops
python -m tools.studio probe-ram --captures "captura-1" "captura-2"
python -m tools.studio video --scene walk --frames 180 --inputs right
python -m tools.studio video --scene walk --ab --trial ID-DO-BUILD --frames 180
python -m tools.studio video --capture "pasta-B" --ab
python -m tools.studio turnaround --pack magical-quest-us-r1 --actor Mickey
python -m tools.studio clean
python -m tools.studio clean --category studio/phases --dry-run
python -m tools.studio clean --pack magical-quest-us-r1 --category studio/audits studio/builds --dry-run
```

Somente pastas com manifesto válido em `packs/<id>/pack.json` recebem categorias de pack. Árvores soltas como `work/clean/` entram em `work/outros` e ficam protegidas. A categoria global `studio/phases` considera cada item direto de `work/studio/phase-AAAAMMDD-HHMM/`, exceto `baseline`. A remoção dessa categoria pode excluir relatórios e seus anexos. O filtro `--pack` exclui sessões globais. Pastas com fontes do Blender continuam protegidas, inclusive em `legacy`.

`poses` e `probe-ram` aceitam também `--states` com caminhos de estados e `--captures` com sessões do mesmo cartucho. Use `--trial` no catálogo, no vídeo ou no giro para conferir um candidato. Guarde os arquivos HTML com as respectivas imagens e dados JSON.

## Para desenvolver outro pack

```powershell
python -m tools.studio new-pack --rom "roms/jogo.sfc" --id meu-jogo-us --title "Meu jogo"
python launch.py --list
python -m tools.studio doctor --pack meu-jogo-us
python -m tools.studio build --pack meu-jogo-us
```

O gerador rejeita IDs e hashes já usados, cria o pack, compila o exemplo com o [SDK compartilhado](../../sdk/README.md) e instala uma DLL mínima. Mantenha a ROM particular em `roms/`. Confira os avisos do diagnóstico antes de empacotar. O comando `doctor` verifica o rastreamento Git de todos os packs, inclusive os que não têm ROM local. Use `--pack` ou `--rom` para restringir a análise. Só os arquivos de execução rastreados no Git entram na seleção de packs do distribuidor.

O launcher resolve cartuchos por SHA-256. `Library`, `Session` e `Player` cuidam da seleção, configuração e execução. O Estúdio usa `Project` e `Builder` para isolar arquivos, `Console` e `Capture` para medir o Mesen e `Study` para conversar com os scripts do pack.

O arquivo opcional `packs/<id>/studio.json` define cenas em destaque, câmeras, alvos de exportação e campos da página estendida. Os offsets de `page.fields` são relativos aos últimos 8.192 bytes de `PackFrame`, condicionados à assinatura e às salas indicadas. A captura usa o OAM real do PPU para recuperar as duas páginas de sprites.

O adaptador `tools/frame.py` ou `tools/frame.cmd` recebe `input.frames` com os instantâneos 3D até a pose escolhida e grava `scene.bin` na pasta temporária. `blender/frame_scene.py` reconstrói geometria e câmera. Os estudos usam a pose por junta e a identificação de instância para converter geometria avaliada para o espaço do jogo. O adaptador de estudos antigos recupera esses vínculos a partir do quadro salvo. Só execute scripts e DLLs de packs confiáveis.

Rode `python -m unittest discover -s tests` na raiz. Os testes sintéticos de imagens usam Pillow. Os testes matemáticos de edição usam NumPy no Python externo se disponível.
