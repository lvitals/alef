# Um tour pelo repositório

Um compilador é um pipeline, e a árvore de fontes segue esse pipeline. Esta
página a percorre na ordem em que um programa viaja: do comando que você
digita, pelo compilador, pelo assembler e pelo linker, até as bibliotecas
linkadas no resultado. Mantenha o [Capítulo 1 do livro](book/01-introduction.md)
aberto ao lado — ele mostra o mesmo pipeline como diagrama.

## 1. A viagem de um programa, pasta por pasta

```
 você digita ──▶ alefc/         o driver: lê as opções, executa as etapas
                  │
                  ▼
               alef-cc/         o compilador
                 frontend/        lexer, parser, tabelas de símbolos, verificador de tipos
                 middle/          a Alef IR: redução e verificação
                 backend/<arch>/  seleção de instruções por arquitetura
                 cemit.c          o back-end C99 (Alef → C)
                  │       ▲
                  │       └── target/   qual máquina? (Target, TargetInfo)
                  │       └── isa/      como é a máquina? (tabelas .tab)
                  ▼
               alef-as/         o assembler, dirigido por isa/tables/*.tab
                  │
                  ▼
               objfmt/          formatos de objeto e executável (Obj6, ELF, DWARF)
                  │
                  ▼
               alef-ld/         o linker
                  │
                  ▼
   bibliotecas linkadas no seu programa:
               libalef/rt/      runtime de programas hospedados (Linux)
               libalef/std/     biblioteca padrão de Alef (escrita em Alef)
               runtime/         runtimes dos alvos cruzados (CP/M, bare metal)
               libc/            alef/libc, a biblioteca C (musl como referência de projeto)
```

## 2. Todas as pastas do primeiro nível

| Pasta | O que contém | Leia junto com |
|---|---|---|
| `alefc/` | o **driver** (`main.c`): interpreta opções no estilo do `gcc`, resolve o alvo, executa `alef-cc`, `alef-as` e `alef-ld` | Apêndice A |
| `alef-cc/` | o **compilador** propriamente dito | Capítulos 3–7 |
| `alef-cc/frontend/` | lexer (`lex.c`), gramática (`parl.y`), declarações (`decl.c`), tabela de símbolos de C (`symtab.c`), verificação de tipos (`type*.c`), árvores (`tree.c`) | Capítulos 3–4 |
| `alef-cc/middle/` | a **Alef IR** (`ir.h`), redução a partir da AST (`lower.c`), verificador (`verify.c`) | Capítulo 4A |
| `alef-cc/backend/` | uma pasta por arquitetura (`amd64`, `riscv64`, `z80`, `8080`, `z180`, `ez80`, `r800`, `z280`) e o registro `backend.c` | Capítulos 5–7 |
| `target/` | o **modelo de alvo**: `Target` = arquitetura + ABI + plataforma, suas capacidades e o modelo de dados `TargetInfo` (tamanhos e alinhamentos dos tipos C) | Capítulo 5 |
| `isa/` | a **camada de conjunto de instruções**: as tabelas de arquitetura `isa/tables/*.tab` e o código que as consulta (`isa_target.c`, `roles.c`) | Capítulo 8 |
| `alef-as/` | o **assembler**: lê texto assembly e o codifica a partir das tabelas | Capítulo 9 |
| `objfmt/` | **formatos de objeto**: Obj6 (o formato relocável próprio da toolchain), escritores ELF32/ELF64, informação de depuração DWARF | Capítulo 10 |
| `alef-ld/` | o **linker**: resolução de símbolos, arquivos `.a`, relocação, mapas de memória para imagens cruas | Capítulo 10 |
| `libalef/rt/` | runtime de programas **hospedados**: compatibilidade Plan 9 sobre POSIX (`posix/`), impressão formatada, UTF-8 e E/S bufferizada (`common/`), o runtime de concorrência sobre threads (`posix/alef/`) | Capítulo 11 |
| `libalef/std/` | a **biblioteca padrão** de Alef, escrita em Alef (`*.l`): expressões regulares, `strtoi`, números aleatórios… | Guia do usuário |
| `runtime/` | runtimes dos **alvos cruzados**, por plataforma × arquitetura: `bare/<arch>` (aritmética por software), `cpm/<arch>` (console do CP/M), `alef/` (concorrência portável sobre corrotinas) | Capítulos 11, 13 |
| `libc/` | **alef/libc**, a biblioteca C própria da toolchain (musl como referência de projeto), organizada por arquitetura (`arch/`, `config/`) e plataforma (`platforms/`) | Capítulo 12 |
| `include/` | headers: `alef/` (a interface da biblioteca Alef: `alef.h`, `bio.h`, `regexp.h`), `compat/` (headers do Plan 9 para a rota C99), `hostshim/` (pequenos adaptadores do host) | — |
| `products/` | um descritor `.mk` por **produto** (`z80-cpm.mk`, `amd64-linux.mk`, …): o que construir e instalar para ele | [Alvos e empacotamento](design/targets-and-packaging.md) |
| `machines/` | máquinas concretas: descritores de **placas** (`*.board`, um produto mais um mapa de memória) e **mapas de memória** (`*.mem`, onde ficam ROM e RAM) | [Bare metal](design/bare-metal.md) |
| `tools/` | programas usados **pelo build**, construídos com o compilador do host: `tab2c` (compila as tabelas `.tab`), o emulador de CP/M `cpm/`, os executores de teste `testrun/`, verificações de arquitetura | Capítulo 14 |
| `tests/` | as suítes de teste, uma pasta por tipo (veja [Testes](testing.md)) | Capítulo 14 |
| `samples/` | um programa Alef por recurso da linguagem, com a saída esperada | Guia do usuário |
| `docs/` | esta documentação | — |
| `man/` | páginas de manual em troff: `man/1/alefc` para o driver (instalada como `alefc(1)`) e as páginas originais do Plan 9 de Alef e de suas bibliotecas (`man/1`, `man/2`, `man/4`) | [Usando o alefc](using-alefc.md) |
| `build/` | tudo o que o build produz (não faz parte do fonte) | — |

## 3. Palavras parecidas

Alguns nomes num projeto de compilador são fáceis de confundir. Este glossário
fixa o significado deles nesta árvore.

| Palavra | Significado aqui | Onde |
|---|---|---|
| **arquitetura** (arch) | um conjunto de instruções: `x86_64`, `riscv64`, `z80` | `isa/tables/`, `alef-cc/backend/` |
| **tabela de ISA** | a descrição das instruções, registradores e relocações de uma arquitetura | `isa/tables/<arch>.tab` |
| **ABI** | as regras de convenção de chamada e de layout de dados numa arquitetura | `target/` |
| **plataforma** | onde o programa roda: Linux, CP/M ou nada (bare) | `target/`, `runtime/`, `libc/platforms/` |
| **alvo** (target) | a tripla *arquitetura + ABI + plataforma*, com suas capacidades; aquilo para que o compilador gera código | `target/` |
| **produto** | um alvo *nomeado e construível* (`z80-cpm`): que bibliotecas construir e instalar para ele | `products/*.mk` |
| **placa** (board) | uma máquina concreta: um produto mais um layout de memória | `machines/*.board` |
| **layout** | um mapa de memória com regiões de ROM e RAM | `machines/*.mem` |
| **runtime** | código linkado no *seu* programa para dar suporte à linguagem | `libalef/rt/` (hospedado), `runtime/` (cruzado) |
| **biblioteca padrão** | funções de biblioteca comuns | `libalef/std/` (Alef), `libc/` (C) |
| **formato de objeto** | o formato de arquivo do código compilado | `objfmt/` |

Versão curta: *isa* descreve uma CPU, *alvo* a combina com uma ABI e uma
plataforma, *produto* torna um alvo construível, *placa* põe um produto numa
máquina real.

## 4. Onde olhar quando você quer …

| … | olhe |
|---|---|
| ver como uma palavra-chave é reconhecida | `alef-cc/frontend/lex.c` |
| mudar a gramática | `alef-cc/frontend/parl.y` |
| entender um erro de tipo | `alef-cc/frontend/type.c`, `type2.c`, `type3.c` |
| seguir uma construção da AST até a IR | `alef-cc/middle/lower.c` |
| ver como uma operação da IR vira código amd64 | `alef-cc/backend/amd64/select.c` |
| acrescentar ou corrigir a codificação de uma instrução | `isa/tables/<arch>.tab` |
| entender um erro de link | `alef-ld/link.c` |
| acrescentar um alvo | Seção 7.3 do livro, `products/`, `target/target.c` |
| acrescentar uma função da biblioteca C para uma plataforma | `libc/` (Capítulo 12) |

## 5. Nomes que mudaram

Se você ler material mais antigo (mensagens de commit, discussões, os
registros de desenvolvimento arquivados), vai encontrar os nomes anteriores.
Eles foram trocados para que cada nome diga o que a pasta é:

| Nome antigo | Nome novo | Por quê |
|---|---|---|
| `targets/` | `products/` | guardava descritores de *produtos*, e `targets/` ao lado de `target/` confundia |
| `libc/targets/` | `libc/config/` | *configuração* da biblioteca C por arquitetura |
| `isa/target.{c,h}` | `isa/isa_target.{c,h}` | é a visão de ISA de um alvo, distinta de `target/target.c` |
| `fmt/` | `objfmt/` | formatos de *objeto*, não formatação de texto (`fmt` também é a biblioteca de `print` do Plan 9) |
| `tools/alefc/` | `alefc/` | o driver é um produto da toolchain, não uma ferramenta de build |
| `alef-cc/runtime/`, depois `libalefrt/` | `libalef/rt/` | as bibliotecas de Alef ficam juntas em `libalef/`; `rt` constrói a `libalefrt` |
| `alef-cc/lib/`, depois `libalefstd/` | `libalef/std/` | `std` constrói a `libalefstd` |
| `doc/`, `docs/` | `docs/en/`, `docs/pt-BR/` | uma árvore de documentação, uma pasta por idioma |
