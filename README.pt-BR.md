# Alef — uma toolchain de compilação nativa e redirecionável

[![CI](https://github.com/lvitals/alef/actions/workflows/ci.yml/badge.svg)](https://github.com/lvitals/alef/actions/workflows/ci.yml)

*[Read in English](README.md)*

Este repositório contém uma toolchain de compilação completa para
[Alef](https://en.wikipedia.org/wiki/Alef_(programming_language)), a
linguagem de sistemas concorrente que Phil Winterbottom projetou para o
Plan 9 do Bell Labs, e para **C** (de C89 a C11, com as extensões GNU que
código real usa). Ela é escrita em C99 portável, compila a si mesma e não
precisa de assembler nem linker externos.

Ela é feita para dois públicos ao mesmo tempo:

* **Projetos prontos para produção** — um compilador pronto para uso em
  produção: compila grandes bases de código C sem modificação, funciona como
  substituto direto do `cc` em make, autotools e CMake, e gera código para
  várias máquinas.
* **Ensino** — um compilador que se pode ler: toda fase de um compilador de
  livro-texto (lexer, parser, verificador de tipos, IR, seleção de
  instruções, alocação de registradores, assembler, linker, runtime) está
  aqui, em poucos arquivos cada, e é explicada num livro que acompanha o
  código.

## O que ela faz

```
   .l (Alef) / .c (C99)
      │
┌─────┼─ alefc (driver) ─────────────────────┐
│     v                                      │
│   pré-processador                          │
│     v                                      │
│   front-end        Alef + C                │
│     v                                      │
│   Alef IR                                  │
│     v                                      │
│   back-end         um por arch             │
│     v                                      │
│   alef-as          tabelas de codificação  │
│     v                                      │
│   alef-ld                                  │
└─────┼──────────────────────────────────────┘
      v
   executável (ELF / imagem crua)
```

| Máquinas | Plataformas |
|---|---|
| amd64 (x86-64) | Linux (estático, dinâmico, PIE, bibliotecas compartilhadas), bare metal |
| RISC-V 64 | Linux (estático, PIE), bare metal |
| Família Z80: 8080, Z80, Z180, eZ80, R800, Z280 | CP/M, bare metal (imagens de ROM, mapas de memória) |

Destaques:

* **Duas linguagens de entrada, um front-end** — Alef (com canais,
  processos, tasks, `alt`, tuplas, ADTs) e C99.
* **Uma representação intermediária** (a Alef IR) compartilhada por todos os
  back-ends nativos, com verificador.
* **Descrições de máquina como dados** — as codificações de instruções ficam
  em `isa/tables/*.tab`, compiladas no build; o assembler não contém código
  específico de arquitetura.
* **Assembler, formato de objeto, linker e escritor de ELF próprios**;
  biblioteca C própria para alvos cruzados (`alef/libc`, com a musl como referência de projeto).
* **`-fsanitize=undefined`**, compatível com os relatórios do clang.

## Início rápido

Requisitos: um compilador C99 (`gcc` ou `clang`), GNU `make`, `bison`, Linux
em x86-64. Opcional: `qemu-riscv64` para os testes RISC-V.

```sh
make -j$(nproc)                 # construir (o compilador se reconstrói num segundo estágio)
make -j$(nproc) test            # executar todas as suítes de teste

build/alefc -6 -o hello samples/01_hello.l && ./hello          # amd64 nativo
build/alefc --target=z80-cpm -o HELLO.COM samples/01_hello.l   # um Z80 sob CP/M
make build/cpm                                                 # compilar o emulador CP/M
build/cpm HELLO.COM                                            # executar no emulador
```

Os próximos passos estão em [Primeiros passos](docs/pt-BR/getting-started.md).

## Documentação

Toda a documentação está em [`docs/`](docs/README.md), em inglês e em
português do Brasil.

| Se você quer … | leia |
|---|---|
| construir e experimentar a toolchain | [Primeiros passos](docs/pt-BR/getting-started.md) |
| achar o caminho na árvore de fontes | [Tour pelo repositório](docs/pt-BR/repository-tour.md) |
| aprender como o compilador funciona | [O livro](docs/pt-BR/book/README.md) |
| dar ou acompanhar um curso de compiladores | [Guia de estudo](docs/pt-BR/study-guide.md) |
| aprender a linguagem Alef | [Guia do usuário](docs/pt-BR/language/users-guide.md), [manual de referência](docs/pt-BR/language/reference-manual.md) |
| construir um projeto C existente com o `alefc` | [Usar o `alefc` como seu compilador C](docs/pt-BR/using-alefc.md) |
| escrever firmware ou imagens de ROM | [Builds bare metal](docs/pt-BR/design/bare-metal.md) |
| executar ou escrever testes | [Testes](docs/pt-BR/testing.md) |
| saber o que funciona e o que está planejado | [Estado do projeto](docs/pt-BR/project-status.md) |

## Organização do repositório

| Pasta | Conteúdo |
|---|---|
| `alefc/` | o driver |
| `alef-cc/` | o compilador: `frontend/`, `middle/` (IR), `backend/<arch>/`, emissor C99 |
| `target/`, `isa/` | o modelo de alvos e as tabelas de arquitetura |
| `alef-as/`, `objfmt/`, `alef-ld/` | assembler, formatos de objeto, linker |
| `libalef/` | as bibliotecas de Alef: o runtime hospedado (`rt/`) e a biblioteca padrão (`std/`) |
| `runtime/`, `libc/` | runtimes e a biblioteca C para alvos cruzados |
| `products/`, `machines/` | alvos construíveis; máquinas (placas e mapas de memória) |
| `tools/`, `tests/`, `samples/` | ferramentas de build e emulador, suítes de teste, programas de exemplo |
| `docs/`, `man/` | documentação e páginas de manual |

O [tour pelo repositório](docs/pt-BR/repository-tour.md) explica cada pasta.

## Créditos

* O front-end do compilador é um port dos fontes originais de Alef do
  Plan 9, preservados em
  [`Plan9-Archive/alef`](https://github.com/Plan9-Archive/alef).
* Os manuais da linguagem são o *Alef Language Reference Manual*, de Phil
  Winterbottom, e o *Alef User's Guide*, de Bob Flandrena, convertidos para
  Markdown a partir dos fontes troff originais; as páginas em `man/` (todas
  menos `man/1/alefc`) são as páginas de manual originais do Plan 9.
* A biblioteca de suporte hospedada (`libalef/rt/common`) é adaptada de
  [`anton2920/alef-plan9port`](https://github.com/anton2920/alef-plan9port),
  um backport de `lib9` e `libbio` do [plan9port](https://github.com/9fans/plan9port)
  (MIT; veja [`include/compat/LICENSE-plan9port`](include/compat/LICENSE-plan9port)).
  Seus pacotes `fmt` e `utf` mantêm o aviso da Lucent Technologies de Rob
  Pike e Ken Thompson.
* A `alef/libc` tem a [musl](https://musl.libc.org/) como referência de
  projeto: a organização
  por arquitetura e plataforma, os headers e a separação entre o núcleo
  portável e o sistema operacional seguem os da musl. Nosso agradecimento aos
  autores da musl por uma biblioteca C clara o bastante para se aprender com
  ela.
* O emulador CP/M usado pelos testes (`tools/cpm/`) é o executor de
  programas CP/M de K. Murakami; seu aviso está em `tools/cpm/cpm.c`.

## Licença

O toolchain Alef é distribuído sob a [licença MIT](LICENSE). As partes
adaptadas de outros projetos, listadas acima, mantêm os avisos de seus
autores.
