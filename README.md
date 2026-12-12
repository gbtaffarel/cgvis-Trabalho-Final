# Computação Gráfica e Visualização I (INF01047) - INF/UFRGS

## Kula World

Foi desenvolvido um clone do jogo de Playstation Kula World em C++ e OpenGL. O jogador controla uma bola se movendo por plataformas flutuantes com a característica marcante de que essa adere às superfícies mudando o sentido da gravidade. Buscou-se manter a maior similaridade visual e funcional com o original fazendo algumas modernizações quanto ao modelo de iluminação. O projeto inclui modelos e textura originais e texturas importadas do ambientcg.com.

## Funcionalidade extra

Como funcionalidade extra foi implementado um sistema de sombras projetadas, as sombras da bola e "pickups" são projetadas de acordo com a visão ortográfica da luz principal e atenuadas por um filtro de poisson-disk PCF. Além disso foi implementada um interface gráfica(UI) com indicadores de progressão.

## Contribuições

### Gabriel

Implementação da movimentação da bola (gravidade dinâmica, salto com curva de Bézier, animação de squish e buffer de ações); sistema de câmeras (terceira pessoa, primeira pessoa e orbital); geometria chanfrada dos blocos das plataformas; lógica de gameplay e instanciamento dos objetos do nível (colecionáveis, espinhos, saída, pontuação e temporizador); testes de intersecção e detecção de colisões; skybox (cube map) e efeitos de brilho colorido na coleta de itens; sistema inicial de sombras projetadas (shadow mapping); interface gráfica/HUD 2D (renderizador ortográfico, texto com fonte bitmap, painel de ajuda e overlay de depuração);

### Pedro

Refinação do movimento; implementação do modelo de iluminação; mapeamento de texturas; criação de assets (modelos 3D e texturas); efeitos de shader (dithering e fog); sequencias de continuidade (animações de inicio/fim/derrota); ajuste nas sombras;

## Uso de IA generativa

Ferramentas de IA generativa foram utilizadas com assistentes durante todo o desenvolvimento implementando uma base inicial para o desenvolvimento e aplicando mudanças iterativamente conforme instruído pelos usuários. O uso de IA generativa foi limitado à geração de código sendo excluído a aplicação na conceptualização do projeto e criação de assets. As ferramentas foram imprescindíveis para implementação ágil do projeto, minimizando o tempo de consultas à documentação e permitindo que nos concentrássemos na lógica e conceitos.

As ferramentas utilizadas form: CoPilot(Microsoft) e Antigravity(Google).

## Imagens de demonstração

![Imagem 1](images/demo/demo1.png)
![Imagem 2](images/demo/demo2.png)

## Manual de utilização

O objetivo é coletar as duas chaves e alcançar a saída antes que o tempo
termine. Moedas e bananas aumentam a pontuação; evite os espinhos e não caia
das plataformas. Ao tocar em um espinho, cair ou esgotar o tempo, a fase é
reiniciada automaticamente. A HUD mostra o tempo restante, a pontuação, as
moedas e as chaves coletadas.

### Controles

| Tecla ou ação                          | Função                                                              |
| -------------------------------------- | ------------------------------------------------------------------- |
| `W` ou `↑`                             | Avançar                                                             |
| `S` ou `↓`                             | Recuar                                                              |
| `A` ou `←`                             | Girar 90° para a esquerda                                           |
| `D` ou `→`                             | Girar 90° para a direita                                            |
| `Espaço`                               | Saltar                                                              |
| `Q` / `E`                              | Orbitar a câmera em torno da bola                                   |
| `C`                                    | Alternar entre câmera em terceira pessoa, primeira pessoa e orbital |
| Arrastar com o botão esquerdo do mouse | Girar a câmera no modo orbital                                      |
| Roda do mouse                          | Aproximar ou afastar a câmera                                       |
| `Backspace`                            | Reiniciar a fase e a pontuação atual                                |
| `H`                                    | Mostrar ou ocultar a ajuda de controles na tela                     |
| `F2`                                   | Mostrar ou ocultar a HUD                                            |
| `F3`                                   | Mostrar ou ocultar informações técnicas de depuração                |
| `P` / `O`                              | Usar projeção perspectiva / ortográfica                             |
| `R`                                    | Recarregar os shaders                                               |
| `Esc`                                  | Fechar a aplicação                                                  |

## Compilação e execução

O projeto oferece instruções de instalação de dependências e compilação para
Linux, macOS e Windows no [guia de compilação](COMPILACAO.md). No Windows, a
execução pelo VS Code/CMake Tools configura o diretório de trabalho do
executável. Se iniciar o programa manualmente, execute-o com `bin/Debug` como
diretório de trabalho (ou `bin/Release` para uma compilação Release), pois os
caminhos dos shaders e dos assets são relativos a esse diretório. No Linux e
macOS, os comandos `run` dos guias já iniciam o programa no diretório esperado.

## Arquivos necessários

Não é necessário obter arquivos adicionais fora deste repositório.
