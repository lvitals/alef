# Guia de estudo: um curso de compiladores com código real

Livros-texto de compiladores ensinam cada fase com exemplos pequenos e
limpos. Compiladores de produção mostram como as fases se comportam quando a
entrada é uma linguagem real e a saída é uma máquina real — mas costumam ser
grandes demais para ler. Esta toolchain fica no meio: compila C real e roda
em CPUs reais, e ainda assim cada fase mora num punhado de arquivos que dá
para ler numa tarde.

Este guia liga os tópicos de um curso típico de compiladores ao livro e aos
arquivos-fonte, e propõe exercícios para cada um. Um cronograma sugerido de
14 semanas está no fim.

**Antes de começar:** construa e teste a árvore, e experimente os comandos de
[Primeiros passos](getting-started.md). Mantenha o
[tour pelo repositório](repository-tour.md) à mão.

## 1. A forma de um compilador

| Leia | Capítulo 1 do livro; o diagrama do pipeline |
|---|---|
| Código | `alefc/main.c` (o driver), `alef-cc/main.c` (a entrada do compilador) |
| Ideia central | um compilador é um pipeline de representações: texto → tokens → árvore → IR → instruções de máquina → bytes → executável |

**Exercícios.** Execute `strace -f -e trace=execve build/alefc -6 -o hello
samples/01_hello.l` (instale o `strace` se preciso) e liste todos os
programas que o driver inicia. Para cada um, diga qual é a sua representação
de entrada e de saída.

## 2. Análise léxica

| Leia | Capítulo 3.1–3.2 |
|---|---|
| Código | `alef-cc/frontend/lex.c` |
| Ideias centrais | casamento mais longo; palavras-chave como identificadores procurados numa tabela; por que o lexer de uma linguagem parecida com C precisa de realimentação do parser (*o problema do typedef*) |

**Exercícios.** Encontre onde os literais numéricos são lidos e acrescente um
separador de dígitos (`1'000'000`). Explique por que `T * x;` não pode ser
dividido em tokens corretamente sem saber se `T` é um tipo.

## 3. Análise sintática

| Leia | Capítulo 3.3; Capítulo 2 para a gramática da linguagem |
|---|---|
| Código | `alef-cc/frontend/parl.y` (bison, LALR(1)) |
| Ideias centrais | análise LALR(1); conflitos *shift/reduce* e como o `%expect` documenta os aceitos; declarações de precedência |

**Exercícios.** Execute `bison -Wcounterexamples` sobre `parl.y` e explique
um dos conflitos informados. Acrescente um operador novo com nível de
precedência próprio.

## 4. Análise semântica

| Leia | Capítulos 3.4–3.9 e 4 |
|---|---|
| Código | `decl.c`, `symtab.c`, `type.c`, `type2.c`, `type3.c`, `tree.c` |
| Ideias centrais | tabelas de símbolos com escopos e espaços de nomes separados (C tem quatro); verificação de tipos como percurso de árvore; conversões implícitas; a diferença entre declaração e definição |

**Exercícios.** Escreva um programa C em que o mesmo identificador é um
typedef, uma tag de struct, um rótulo e uma variável, e acompanhe como cada
um é resolvido. Encontre a regra que implementa as *conversões aritméticas
usuais* de C.

## 5. Representação intermediária

| Leia | Capítulo 4A (essencial) |
|---|---|
| Código | `alef-cc/middle/ir.h`, `lower.c`, `verify.c`; testes em `tests/ir/` |
| Ideias centrais | por que uma IR (o problema *m × n*); temporários, slots e blocos básicos; redução do fluxo de controle a desvios; um verificador como especificação executável da IR |

**Exercícios.** Gere a IR de um `switch`, de um laço `for` e de uma expressão
`&&` (`alefc -6 -d R -S`) e desenhe o grafo de fluxo de controle de cada um.
Faça os exercícios do fim do Capítulo 4A.

## 6. Geração de código

| Leia | Capítulos 5 e 6 |
|---|---|
| Código | `alef-cc/backend/backend.h` (o contrato de back-end), `alef-cc/backend/amd64/` |
| Ideias centrais | seleção de instruções; alocação de registradores e *spilling*; a convenção de chamada (System V AMD64: classes de argumento, o quadro de pilha); ponto flutuante em registradores separados |

**Exercícios.** Compile uma função com nove parâmetros `double` e encontre,
no assembly (`-S`), quais argumentos viajam em registradores e quais na
pilha. Compare um `switch` com 3 casos e outro com 30: onde aparece a tabela
de saltos?

## 7. Redirecionamento (retargeting)

| Leia | Capítulo 7, Capítulo 8 |
|---|---|
| Código | `alef-cc/backend/riscv64/`, `alef-cc/backend/z80/`, `isa/tables/*.tab`, `target/target.c` |
| Ideias centrais | o que muda entre máquinas (registradores, tamanho da palavra, convenção de chamada) e o que não muda (front-end, IR); descrever um conjunto de instruções como dados |

**Exercícios.** Compile a mesma função para `amd64-linux`, `riscv64-linux` e
`z80-cpm` e compare o tamanho do código. Leia uma instrução em
`isa/tables/riscv64.tab` e decodifique à mão o seu layout de bits.

## 8. Montagem e link

| Leia | Capítulos 9 e 10 |
|---|---|
| Código | `alef-as/`, `objfmt/obj6.c`, `objfmt/elf64.c`, `alef-ld/link.c` |
| Ideias centrais | montagem em duas passadas e resolução de rótulos; relocações (o que o assembler não tem como saber); resolução de símbolos e seleção em arquivos `.a`; segmentos ELF; PIC, a GOT e a PLT |

**Exercícios.** Compile com `-c` dois arquivos que chamam um ao outro e
encontre a relocação que os liga. Explique por que uma função de biblioteca
só é puxada de um arquivo `.a` quando algo a referencia.

## 9. Sistemas de tempo de execução

| Leia | Capítulos 11, 12 e 13 |
|---|---|
| Código | `libalef/rt/posix/alef/`, `runtime/alef/`, `libc/`, `runtime/bare/` |
| Ideias centrais | o que o compilador espera do runtime; canais e escalonamento; código de partida (`crt1`); execução freestanding sem sistema operacional |

**Exercícios.** Construa uma imagem Z80 bare metal com um mapa de memória
([Builds bare metal](design/bare-metal.md)) e execute-a no emulador.
Acompanhe como um envio por `chan` vira uma chamada ao runtime.

## 10. Testes e engenharia

| Leia | Capítulos 14 e 15; [Testes](testing.md) |
|---|---|
| Código | `tests/`, `tools/testrun/` |
| Ideias centrais | oráculos de teste; auto-hospedagem; teste diferencial; transformar todo defeito em teste de regressão |

**Exercícios.** Acrescente um teste nativo (veja [Testes](testing.md)) para
um recurso de C à sua escolha. Execute `make test-fuzz` e explique por que o
gerador precisa evitar comportamento indefinido.

## Um cronograma de 14 semanas

| Semana | Tópico | Leitura | Laboratório |
|---|---|---|---|
| 1 | Visão geral, construir a toolchain | Cap. 1 | build, testes, primeiros programas |
| 2 | A linguagem-fonte | Cap. 2 | escrever programas Alef a partir de `samples/` |
| 3 | Análise léxica | Cap. 3.1–3.2 | estender o lexer |
| 4 | Análise sintática | Cap. 3.3 | um operador novo em `parl.y` |
| 5 | Símbolos e tipos | Cap. 3.4–3.9 | acompanhar a resolução de nomes |
| 6 | C como segunda linguagem de entrada | Cap. 4 | compilar uma função da biblioteca C |
| 7 | Representação intermediária | Cap. 4A | dumps de IR e CFGs |
| 8 | Seleção de instruções | Cap. 5, 6.1–6.3 | ler `select.c` |
| 9 | Convenções de chamada, ponto flutuante | Cap. 6.4–6.8 | exercícios de ABI |
| 10 | Redirecionamento e descrições de máquina | Cap. 7, 8 | comparar três back-ends |
| 11 | Assembler e arquivos-objeto | Cap. 9, 10.1–10.2 | relocações |
| 12 | Link, PIC, link dinâmico | Cap. 10.3–10.7 | um programa de dois arquivos, uma biblioteca compartilhada |
| 13 | Runtimes e bare metal | Cap. 11–13 | uma imagem de ROM Z80 |
| 14 | Como testar um compilador | Cap. 14–15 | acrescentar um teste de regressão |
