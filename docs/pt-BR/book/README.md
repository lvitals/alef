# O livro: *A Linguagem Alef e sua Toolchain Nativa*

Um livro-texto de construção de compiladores, construído em torno de uma
toolchain completa e funcional. Cada capítulo explica uma parte do
compilador — o problema que ela resolve, as técnicas clássicas e as decisões
que esta implementação tomou — e aponta os arquivos-fonte onde você pode vê-la
funcionando.

Comece pelo [prefácio](00-preface.md): ele resume o livro e sugere roteiros
de leitura.

| Parte | Capítulo |
|---|---|
| | [Prefácio](00-preface.md) |
| **I — A linguagem** | [1. Introdução: objetivos, escopo e visão geral](01-introduction.md) |
| | [2. A linguagem Alef](02-language.md) |
| **II — O front-end** | [3. Pré-processamento, léxico, parser, símbolos e tipos](03-frontend.md) |
| | [4. Alef como superconjunto de C](04-c-compatibility.md) |
| **II½ — O middle-end** | [4A. A Alef IR, a redução e a verificação](04a-middle-end.md) |
| **III — Geração de código** | [5. Arquitetura do back-end e a fronteira de redirecionamento](05-backend-architecture.md) |
| | [6. O back-end nativo amd64](06-amd64-backend.md) |
| | [7. Os back-ends Z80 e RISC-V; anatomia de um novo alvo](07-other-backends.md) |
| **IV — Descrições de máquina, assembler, linker** | [8. Tabelas de descrição de arquitetura (`.tab`)](08-tab-format.md) |
| | [9. O assembler](09-assembler.md) |
| | [10. Arquivos-objeto, relocação e o linker](10-objects-and-linker.md) |
| **V — Runtime e bibliotecas** | [11. O runtime de concorrência](11-runtime.md) |
| | [12. A biblioteca C e o modelo de plataformas](12-libc.md) |
| | [13. Execução freestanding e bare metal](13-freestanding.md) |
| **VI — Avaliação** | [14. Como testar um compilador](14-validation.md) |
| | [15. Limitações e fronteiras do projeto](15-limitations.md) |
| | [Apêndices: referência do driver, palavras reservadas, glossário](16-appendices.md) |

Para um curso baseado neste livro, veja o [guia de estudo](../study-guide.md).
