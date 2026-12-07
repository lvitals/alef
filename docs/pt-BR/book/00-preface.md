# A Linguagem Alef e sua Toolchain Nativa

### Projeto, Especificação e Implementação de uma Linguagem de Sistemas Concorrente e de um Compilador Redirecionável Dirigido por Tabelas

---

## Resumo

Alef é uma linguagem de programação concorrente para sistemas, projetada por Phil Winterbottom para o Plan 9 do Bell Labs. Combina expressões no estilo de C com um sistema de tipos substancialmente diferente (tuplas, tipos abstratos de dados, tipos polimórficos, canais), concorrência no nível da linguagem (processos, tarefas-corrotina, canais síncronos e com buffer, um `alt` justo) e primitivas de exceção, sem coleta de lixo.

Este livro descreve uma reimplementação completa de Alef como uma toolchain nativa, auto-hospedada e agnóstica de sistema operacional, escrita em C99 portável. A toolchain aceita Alef *e* um subconjunto amplo e validado na prática de C99 como entrada; gera código para amd64, RISC-V e Zilog Z80 por meio de backends por arquitetura que compartilham um único front-end; e monta e linka sem invocar `gcc`, `clang` ou o GNU binutils. Os codificadores de instruções não são escritos à mão por arquitetura: são dirigidos por *tabelas de arquitetura* declarativas (arquivos `.tab`), compiladas antecipadamente e validadas em tempo de build. Uma biblioteca C com a musl como referência de projeto, um assembler dirigido por tabelas, um formato de arquivo-objeto, um linker, um escritor de ELF64 com suporte a linkagem dinâmica e um runtime para as primitivas de concorrência de Alef completam o sistema.

O texto é organizado como um livro-texto de compiladores. A Parte I especifica a linguagem. A Parte II trata do front-end: análise léxica com realimentação do parser, uma gramática LALR(1), tabelas de símbolos com espaços de nomes separados de C, verificação de tipos e os problemas de desambiguação que surgem quando um só front-end serve a duas linguagens. O Capítulo 4A trata do middle-end: a Alef IR, a redução da AST para ela e seu verificador. A Parte III trata da geração de código: seleção de instruções, gerência de registradores por *spilling*, convenções de chamada (System V AMD64 em detalhe), ponto flutuante, agregados, funções variádicas, bitfields e o desenho da fronteira de redirecionamento. A Parte IV trata do formato de tabelas, do assembler, do formato de objeto e do linker. A Parte V trata do runtime e da biblioteca C, incluindo builds freestanding para máquinas sem sistema operacional. A Parte VI explica como se testa um compilador e onde o projeto traça as suas fronteiras.

Ao longo de todo o texto, o projeto é verificado como um compilador pronto para produção precisa ser: contra código C grande de terceiros compilado sem modificação, contra a biblioteca C da própria toolchain e sua biblioteca matemática completa (executada contra valores de referência), contra o próprio fonte da toolchain (ela compila a si mesma) e contra uma suíte de regressão de programas nativos que roda em amd64, em RISC-V sob emulação e na família Z80 sob um emulador de CP/M. O Capítulo 14 explica como se constrói uma estratégia de testes assim.

**Palavras-chave:** Alef, programação concorrente, construção de compiladores, geração de código redirecionável, assembler dirigido por tabelas, ABI System V, C99, execução freestanding, linker.

---

## Como ler este livro

Os capítulos são independentes o bastante para leitura seletiva.

| Se você quer … | Leia |
|---|---|
| saber o que é Alef e o que ela consegue expressar | Capítulos 1–2 |
| entender como um front-end serve a Alef e a C | Capítulos 3–4 |
| ver como o fonte vira código de máquina | Capítulos 4A–7 |
| adicionar uma nova arquitetura de CPU | Capítulos 7–8 (e 12 para a libc dela) |
| entender montagem, objetos e linkagem | Capítulos 8–10 |
| entender a concorrência no runtime | Capítulo 11 |
| construir programas para bare metal | Capítulos 12–13 |
| aprender como se testa um compilador | Capítulo 14 |

Convenções. Código em `monoespaçado` é fonte, saída ou identificador da implementação. Nomes de arquivos-fonte são dados relativos à raiz do repositório (`alef-cc/frontend/lex.c`). Números de testes e de unidades de tradução são valores medidos pelas suítes do projeto na época da escrita; caracterizam a escala da validação, não um limite superior. A notação *(Alef)* marca comportamento de fontes `.l` e *(C)* de fontes `.c` quando os dois diferem.

## Sumário

**Parte I — A linguagem**
1. Introdução: objetivos, escopo e visão geral da toolchain
2. A linguagem Alef

**Parte II — O front-end**
3. Arquitetura do front-end: pré-processamento, léxico, parser, símbolos e tipos
4. Alef como superconjunto de C: mecanismos de compatibilidade

**Parte II½ — O middle-end**
4A. A Alef IR, a redução e a verificação

**Parte III — Geração de código**
5. Arquitetura do back-end e a fronteira de redirecionamento
6. O back-end nativo amd64
7. Os back-ends Z80 e RISC-V e a anatomia de um novo alvo

**Parte IV — Montagem, objetos e linkagem**
8. Tabelas de descrição de arquitetura (`.tab`)
9. O assembler
10. Arquivos-objeto, relocação e o linker

**Parte V — Runtime e bibliotecas**
11. O runtime de concorrência
12. A biblioteca C e o modelo de plataformas
13. Execução freestanding e bare metal

**Parte VI — Avaliação**
14. Como testar um compilador
15. Limitações e fronteiras do projeto

**Apêndices**
A. Referência da linha de comando do driver
B. Palavras reservadas e tabela de operadores de Alef
C. Glossário
