# Parte I — A linguagem

# Capítulo 1. Introdução: objetivos, escopo e visão geral da toolchain

## 1.1 Motivação

Alef foi distribuída com o Plan 9 do Bell Labs como sua linguagem concorrente de sistemas. Oferece, no nível da linguagem, recursos que programadores C normalmente obtêm de bibliotecas: processos leves, corrotinas, canais tipados de troca de mensagens com operação de seleção, exceções, tuplas e tipos abstratos de dados. A implementação original estava presa aos compiladores do Plan 9 (um gerador de código por arquitetura: `8`/i386, `k`/SPARC, `q`/PowerPC, `v`/MIPS) e ao runtime do Plan 9.

O objetivo deste trabalho é tornar a linguagem disponível em sistemas contemporâneos por meio de uma toolchain que seja:

* **autossuficiente** — depois que o próprio compilador foi construído (com qualquer compilador C99, como para qualquer compilador), transformar um programa-fonte em executável não chama `gcc`, `clang`, `as` nem `ld`;
* **agnóstica de sistema operacional** — nada no projeto prende a toolchain a um SO particular; a plataforma de desenvolvimento e validação é Linux amd64, mas qualquer sistema com compilador C99 e uma libc POSIX razoavelmente completa pode hospedá-la, e os alvos podem não ter sistema operacional algum;
* **redirecionável por dados** — suportar um novo conjunto de instruções é sobretudo escrever uma descrição declarativa dele, não um novo codificador;
* **um substituto real de compilador C** — `alefc` deve poder ser usado no lugar de `gcc`/`clang` para programas C reais, e não ser apenas um front-end decorativo na frente do compilador de sempre.

O último ponto moldou o projeto inteiro. Como programas C reais e os headers de sistema reais da glibc e da musl precisam compilar, o front-end é um front-end C substancial, e Alef passou a ser, no espírito de Objective-C sobre C, uma linguagem cujo front-end também aceita C: *Alef como superconjunto de C*.

## 1.2 Não-objetivos

Algumas coisas estão deliberadamente fora do escopo:

* os geradores de código originais do Plan 9 (mantidos apenas como material de leitura para o desenho do back-end nativo);
* suporte ao depurador Acid do Plan 9 (`gdb`/`lldb` cumprem o mesmo papel);
* Windows (exigiria trocar também a camada POSIX do runtime, não só o compilador);
* as bibliotecas gráficas e de autenticação do Plan 9 (`libg`, `libframe`, `libauth`);
* um port do runtime de concorrência do Plan 9, baseado em `rfork`, por cima do runtime POSIX (o runtime POSIX já cumpre esse papel; os dois definiriam os mesmos símbolos);
* um segundo substituto, local ao projeto, para os headers de sistema de C: a toolchain consome os headers reais da glibc, da musl ou da sua própria libc, e lacunas ao parseá-los são defeitos de front-end a corrigir, nunca motivo para manter substitutos.

## 1.3 Visão geral da toolchain

A toolchain é organizada como o trio clássico compilador/assembler/linker (`gcc`/`as`/`ld`, `clang`/`llvm-mc`/`lld`), mais um driver.

| Componente | Diretório | Papel |
|---|---|---|
| `alefc` | `alefc/` | Driver. Localiza as demais ferramentas ao seu lado (com override por variáveis de ambiente), despacha por tipo de entrada e é dono do link final. |
| `alef-cc` | `alef-cc/` | Compilador: front-end (`frontend/`), middle-end e Alef IR (`middle/`), back-ends (`backend/<arch>/`) e o emissor C99 (`cemit.c`). |
| `alef-as` | `alef-as/` | Assembler dirigido por tabelas. |
| `alef-ld` | `alef-ld/` | Linker; também leitor de bibliotecas estáticas e escritor de ELF. |
| modelo de alvo | `target/` | Resolução do *target* (Arch + ABI + Platform) e o modelo de dados de C (`TargetInfo`). |
| `isa` | `isa/` | Tabelas de arquitetura (`tables/<arch>.tab`) e a camada de consulta sobre elas (`isa_target.c`). |
| formatos de objeto | `objfmt/` | O formato de objeto próprio `Obj6`, ELF32/ELF64, DWARF. |
| runtimes | `libalef/rt/`, `runtime/` | Runtime de concorrência hospedado (`libalef`) com saída formatada, E/S com buffer e UTF-8; runtimes dos alvos bare metal e CP/M. |
| bibliotecas | `libc/`, `libalef/std/` | A biblioteca C da própria toolchain; a biblioteca padrão de Alef. |

Dois caminhos de geração de código coexistem:

1. O **caminho C99**. O compilador traduz o programa Alef (ou C) para C99 e o `cc` do sistema o compila. É o caminho histórico; existe para que a linguagem inteira, inclusive recursos ainda não cobertos pela geração nativa, rode onde houver um compilador C.
2. O **caminho nativo** (`-6`). O compilador seleciona as instruções de máquina por si. Para amd64 ele as codifica diretamente; para as demais arquiteturas emite assembly textual, que o `alef-as` codifica usando a tabela da arquitetura. O `alef-ld` linka os objetos resultantes num executável ELF64 ou numa imagem binária crua.

O fluxo ponta a ponta do caminho nativo é:

```
fonte (.l ou .c)
   │  cpp (pré-processador externo, dialeto fixo)
   ▼
lexer ⇄ parser (LALR(1))        ─┐
   ▼                              │  front-end (alef-cc/frontend/):
AST + verificação de tipos       ─┘  compartilhado por todo alvo
   ▼
lowering ─► Alef IR ─► verificador ── middle-end (alef-cc/middle/, Capítulo 4A)
   ▼
registro de back-ends (alef-cc/backend/backend.c)
   ├─► backend/amd64   ─► código de máquina (codificador direto) ─► objeto Obj6
   ├─► backend/riscv64 ─► texto assembly ─► alef-as ─► objeto Obj6
   └─► backend/<família Z80> ─► texto assembly ─► alef-as ─► objeto Obj6
                                                        │
                                       alef-ld ◄────────┘  (+ bibliotecas)
                                          ▼
                          executável ELF  ou  imagem crua (.bin, .com)
```

As opções do driver seguem o `gcc`: `-c` compila e monta sem linkar, `-S` para no texto assembly, `-E` só pré-processa, e um nome de saída terminado em `.c` pede a tradução para C99 em vez de código de máquina. (No compilador original do Plan 9, `-c` significava outra coisa — desligava as checagens de canal e de tipo; o port adotou o significado do `gcc` para que o `alefc` possa substituir o `cc` diretamente; veja *Usando o `alefc`* na documentação de usuário.)

## 1.4 Duas linguagens-fonte, um front-end

O compilador escolhe seu modo pela extensão da entrada principal: arquivos `.l` são Alef; arquivos `.c` são C. O front-end é o mesmo; uma flag (`cmode` dentro do compilador) altera o punhado de regras em que as linguagens realmente discordam:

| Aspecto | Alef (`.l`) | C (`.c`) |
|---|---|---|
| `float` | 64 bits (a maior precisão que o hardware oferece) | IEEE de 32 bits; `double` é 64 bits; `long double` é x87 de 80 bits |
| Palavras reservadas | As palavras-chave de Alef são reservadas | Palavras-chave só de Alef (`alt`, `proc`, `task`, `par`, `become`, `rescue`, `alloc`, `unalloc`, `zerox`, `tuple`, `chan`, `private`, …) são identificadores comuns |
| Nomes de tag | um espaço de nomes compartilhado por tipos e identificadores | tags de struct/union/enum vivem em espaço de nomes próprio |
| Função `f()` | `f(void)` | sem informação de parâmetros |

Essas regras são detalhadas no Capítulo 4. A motivação comum é que um programa escrito em C deve manter seu significado C quando compilado por esta toolchain, e um programa Alef deve manter seu significado Alef.

## 1.5 Auto-hospedagem e bootstrap

A toolchain é construída em dois estágios. O *primeiro estágio* é construído pelo compilador C do sistema (`cc -std=c99 -pedantic`, com `bison` para o parser) e produz o `build/alefc-bootstrap`. O *segundo estágio* recompila o fonte do próprio compilador com o primeiro estágio, o linka com o `alef-ld` e produz o `build/alefc`, um compilador construído por si mesmo (`make selfhost`, parte do `make` padrão). Exige-se que o segundo estágio passe nas mesmas suítes de teste do primeiro (`make test-selfhost`). O único lugar em que se confia no `cc` do sistema é para compilar o fonte do próprio compilador; uma vez construída, a toolchain não chama `gcc`, `clang` nem binutils para compilar um programa pelos back-ends nativos. As ferramentas instaladas são as auto-hospedadas.

A auto-hospedagem não é decorativa: compilar o próprio fonte C do compilador é em si um teste de conformidade substancial, e revelou defeitos como colisões de identificadores entre variáveis do compilador e palavras reservadas de Alef (uma variável C chamada `alt`, um membro de union chamado `byte`) que precisaram ser renomeados no fonte para que o front-end de Alef o lesse.

## 1.6 Organização do repositório

```
alef/
├── alefc/            o driver (alefc)
├── alef-cc/          o compilador
│   ├── frontend/     lex.c, parl.y, tree.c, type*.c, decl.c, func.c, init.c, symtab.c, …
│   ├── middle/       ir.[ch], lower.c, verify.c  (a Alef IR, Capítulo 4A)
│   ├── backend/      backend.[ch] + um diretório por arquitetura
│   └── cemit.c       o back-end C99
├── alef-as/          assembler (parser, codificador, asmlib)
├── alef-ld/          linker
├── target/           resolução do alvo e modelo de dados (Target, TargetInfo)
├── isa/              tables/<arch>.tab, tab_runtime.h, isa_target.[ch]
├── objfmt/           obj6, elf32, elf64, dwarf
├── products/         descritores de produto (<arch>-<plataforma>.mk)
├── machines/         descritores de placa e mapas de memória para imagens cruas
├── libalef/          as bibliotecas de Alef
│   ├── rt/           runtime hospedado: libalef (chan, proc, task, alt), fmt, utf, bio
│   └── std/          a biblioteca padrão de Alef (fontes .l)
├── runtime/          runtimes dos alvos bare metal e CP/M
├── libc/             a biblioteca C da toolchain (sources.mk, src/, config/, platforms/)
├── include/          alef/ (headers de Alef), compat/ (API C do runtime), priv/, hostshim/
├── tools/            tab2c, cpm (emulador Z80/CP-M), executores de teste, verificadores
├── samples/          um programa Alef por recurso da linguagem
├── tests/            unitários, IR, native, C99, libm, link, objeto, bare, CPU, …
├── docs/             toda a documentação (en/, pt-BR/, reference/)
└── man/              as páginas de manual originais do Plan 9
```

O front-end é um port dos fontes originais do Plan 9 (doze arquivos `.c`/`.y`, hoje em `alef-cc/frontend/`: `lex.c`, `parl.y`, `tree.c`, `type.c`, `type2.c`, `type3.c`, `decl.c`, `func.c`, `init.c`, `pack.c`, `misc.c`, `mpatof.c`, mais o `main.c` do compilador), modernizados para C99/POSIX e depois estendidos de forma muito substancial, principalmente para aceitar C real. O middle-end, os back-ends, o assembler, o linker e as bibliotecas foram escritos para este projeto.

## 1.7 Compilando e executando

```sh
make                      # compila alefc, alef-cc, alef-as, alef-ld (estágio 1)
make test                 # todos os testes unitários, native, C99, libm, libc, link, objeto, bare
make selfhost             # estágio 2: o compilador compilado por si mesmo
alefc -o prog arquivo.l   # compila + linka + executa um programa Alef
alefc -o prog.c arquivo.l # emite a forma intermediária C99
alefc -6 -o prog arquivo.c # geração de código nativa
```

Os requisitos de build são `gcc` ou `clang`, `bison`, `make` e `ar`. Nada mais é baixado em tempo de build. `make`, `make selfhost` e `make install` nunca executam testes como efeito colateral; só `make test*` os executa.

## 1.8 Proveniência e licenças

O compilador e a linguagem se originam da distribuição do Plan 9; o compilador é portado do arquivo preservado de Alef do Plan 9. A camada de suporte do runtime (saída formatada com verbos definidos pelo usuário, E/S com buffer, UTF-8) é adaptada de um backport reduzido das bibliotecas `lib9`/`libbio` do plan9port (licença MIT, Plan 9 Foundation). A biblioteca C tem a musl como referência de projeto. O *Alef User's Guide* de Bob Flandrena e o *Alef Language Reference Manual* de Phil Winterbottom estão incluídos, em forma convertida, em `docs/en/language/`.
