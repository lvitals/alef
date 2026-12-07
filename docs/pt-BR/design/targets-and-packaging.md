# Alvos, produtos e empacotamento

Este documento explica **como uma única árvore de fontes vira uma toolchain
para muitas máquinas**: o vocabulário (arch, ABI, plataforma, alvo, produto,
placa), onde cada peça mora, como um build escolhe o que entra nos binários e
como é o sysroot instalado. Ele substitui dois documentos de trabalho
anteriores (*Layout para suporte multi-arquitetura* e *Targets, bare metal,
features e empacotamento*), cujos planos já estão implementados.

Leia-o depois do Capítulo 5 do livro (*Arquitetura do back-end e a fronteira
de redirecionamento*).

## 1. Vocabulário

Quem trabalha com compiladores usa "alvo" (*target*) para várias coisas
diferentes. Este projeto dá a cada uma um nome próprio, e o código usa os
mesmos nomes (`target/target.h`):

| Termo | Significado | Exemplo | Onde mora |
|---|---|---|---|
| **Host** | A máquina onde o *compilador executa*. Não decide o código produzido. | `x86_64-linux` | — |
| **Arch** | Um conjunto de instruções (ISA). Uma tabela e um back-end cada. | `z80`, `amd64`, `riscv64` | `isa/tables/<arch>.tab`, `alef-cc/backend/<arch>/` |
| **ABI** | Convenção de chamada e modelo de dados de uma arch. Seleciona o `TargetInfo`. | SysV x86-64, RISC-V LP64, Alef Z80 | `target/target.c`, `target/target_info.c` |
| **Platform** | O ambiente em que o programa gerado executa. | `linux`, `cpm`, `bare` | `runtime/<plataforma>/`, `libc/platforms/` |
| **Target** (alvo) | Uma combinação resolvida Arch + ABI + Platform, com *capacidades* nomeadas. | o `Target` de Z80 + CP/M | `target/target.c` |
| **Product** (produto) | O *nome* do alvo visto pelo usuário, usado na linha de comando e nos builds. | `z80-cpm`, `z80-bare`, `amd64-linux` | `products/<produto>.mk`, `products[]` em `target/target.c` |
| **Format** | Formato de objeto ou de imagem que um produto gera. | `obj6`, `elf64`, `rawbin`, `com` | `objfmt/` |
| **Feature** | Uma capacidade da toolchain de que o produto precisa, explícita ou derivada dos formatos. | `cpm_rt`, `freestanding`, `dynlink`, `dwarf` | `products/*.mk` |
| **Board** (placa) | Uma máquina concreta sob um alvo bare: um produto mais um layout de memória. *Não* é um back-end. | `z80-romram` | `machines/<nome>.board` |
| **Layout** | Um mapa de memória para imagens cruas (`alef-ld --script=`). | `z80-romram.mem` | `machines/*.mem` |
| **Profile** | Uma linha de produto da própria toolchain (não um alvo). Só existe `host`. | `ALEF_PROFILE=host` | `Makefile` |

Regras que decorrem da tabela:

* arch ≠ alvo, alvo ≠ profile, plataforma ≠ formato, `bare` não é uma
  arquitetura;
* `z80` **não** significa "Z80 + CP/M": o mesmo back-end Z80 atende `z80-cpm`
  e `z80-bare`;
* existem grafias alternativas por razões históricas: o prefixo de produto
  `amd64` e o nome de ISA `x86_64` (`-march=x86_64`, `isa/tables/x86_64.tab`)
  designam a mesma arch.

> **Nota didática.** Quando um aluno diz "o alvo", pergunte *qual*: a ISA? o
> sistema operacional? o nome que ele digitou depois de `--target=`? A maior
> parte da confusão em compilação cruzada vem de misturar esses níveis.

## 2. O princípio

> Acrescentar uma arquitetura ou plataforma aumenta o conjunto que o
> *projeto* sabe construir e, opcionalmente, o *pacote instalado*; **não**
> deve aumentar todo binário da toolchain.

Uma árvore de fontes produz toolchains com conjuntos diferentes de produtos.
Não há plug-ins nem `dlopen`: a seleção acontece no link e na instalação.

```text
HOST
│ executa
▼
alefc ──► alef-cc, alef-as, alef-ld
          │ geram para
          ▼
ALVO = ARCH + ABI + PLATAFORMA
       + FORMATOS + FEATURES + RUNTIME
```

Exemplos (`alefc --print-target-info <produto>` imprime o registro real):

```text
z80-cpm        arch z80,     plataforma cpm,   formatos obj6 + com/raw,  runtime cpm
z80-bare       arch z80,     plataforma bare,  formatos obj6 + raw,      runtime freestanding
amd64-linux    arch amd64,   plataforma linux, formatos obj6 + elf64,    runtime posix
riscv64-bare   arch riscv64, plataforma bare,  formatos obj6 + raw,      runtime freestanding
```

## 3. Anatomia de um descritor de produto

Cada produto é um pequeno fragmento de make em `products/`. Por exemplo,
`products/z80-bare.mk`:

```make
ALEF_SELECT_TARGETS += z80-bare
ALEF_SELECT_ARCHES += 8080 z80
ALEF_SELECT_TABS += z80
ALEF_SELECT_FORMATS += obj6 rawbin
ALEF_SELECT_FEATURES += freestanding
ALEF_SELECT_RUNTIMES += rtsoft-z80.a
ALEF_SELECT_ARCH_DEFS += -DALEF_ARCH_Z80
```

* `ARCHES` — diretórios de back-end compilados no `alef-cc` (o back-end Z80 é
  construído sobre o seletor 8080, por isso os dois aparecem);
* `TABS` — tabelas ISA compiladas no `alef-as`/`alef-ld`;
* `FORMATS`/`FEATURES` — o que o linker e o runtime precisam suportar;
* `RUNTIMES` — arquivos instalados no sysroot do produto;
* `ARCH_DEFS` — as macros `ALEF_ARCH_*` que `alef-cc/backend/backend.c` testa
  para registrar um back-end.

O build faz a união dos produtos selecionados:

```sh
make                                   # ALEF_TARGETS=all (padrão)
make ALEF_TARGETS=z80-cpm              # só o que o z80-cpm precisa
make ALEF_TARGETS=z80-cpm,z80-bare
make ALEF_TARGETS=amd64-linux,riscv64-linux
make ALEF_TARGETS=z80-bare print-archobjs   # mostra o que seria linkado
```

Há verificações automáticas para garantir que o filtro é real e não
cosmético: `make test-size-gates` confere que um build enxuto não contém os
objetos das arches não selecionadas; `make test-target-matrix` e
`make test-install-filter` conferem combinações e a árvore instalada.

## 4. Onde mora o código multi-arquitetura

```text
alef-cc/
  frontend/                compartilhado por todos os alvos (nunca nomeia uma arch)
  middle/                  Alef IR: compartilhada por todos os alvos
  backend/backend.[ch]     o contrato Backend e o registro
  backend/<arch>/          seleção de instruções, ABI, modelo de registradores
target/                    resolução do alvo (Arch/ABI/Platform) + TargetInfo
isa/
  tables/<arch>.tab        registradores, listas de ABI, relocações, instruções
  isa_target.[ch]          camada de consulta sobre as tabelas geradas
alef-as/                   um único codificador genérico dirigido por tabelas
alef-ld/                   um único linker genérico (merge, símbolos, relocações)
objfmt/                    Obj6, ELF32/ELF64, DWARF — por *formato*, nunca por CPU
products/                  um descritor por produto
machines/                  placas e mapas de memória para imagens cruas
runtime/                   runtimes linkados nos programas *do alvo*:
  bare/<arch>/               aritmética e ponto flutuante por software, scratch (sem SO)
  cpm/<arch>/                BDOS e console do CP/M (nunca num pacote bare)
  alef/<arch>/               libalef portável (proc/task/chan) para alvos com corrotinas
libalef/                   as bibliotecas de Alef
  rt/                        o runtime *hospedado* (POSIX): libalef + fmt/utf/bio
  std/                       a biblioteca padrão de Alef (escrita em Alef)
libc/
  sources.mk, src/, include/   algoritmos C99 portáveis (musl como referência de projeto)
  config/<arch>.mk             larguras do modelo de dados/ABI — nunca escolhe um SO
  arch/<arch>/                 headers e primitivas específicos da CPU
  platforms/<plataforma>/      startup, console, arquivos, heap, término
```

Os testes de aceitação externos de cada arquitetura ficam fora do repositório
(um diretório irmão `alef-arch-tests/<arch>/`), para que `make test` nunca
exija hardware real.

## 5. A biblioteca C: três modos compatíveis

O `alefc` precisa funcionar com **os três**; nenhum substitui os outros.

| Modo | Quando | Headers | Link |
|---|---|---|---|
| **glibc** (hospedado) | host Linux, o padrão para desenvolvimento e `make test` | os headers reais do sistema (`ALEF_SYSINC`) | loader do host + glibc |
| **musl** (hospedado) | host Linux com musl instalada | `ALEF_SYSINC=/usr/lib/musl/include` | musl estática/compartilhada |
| **`alef/libc`** (cruzado / freestanding) | `-static`, qualquer arch, `PLATFORM=bare`, `cpm`, `unix` | os headers C99 do sysroot | `alef-ld`, estático |

**Não existe substituto local para os headers do sistema**: uma falha ao
analisar headers reais de glibc ou musl é um bug de front-end a corrigir,
nunca motivo para manter uma cópia própria.

A `alef/libc` é agnóstica de arquitetura *e* de sistema operacional:

* os algoritmos de `sources.mk` não codificam largura de ponteiro, endianness
  nem opcode; uma arch nova acrescenta `libc/config/<arch>.mk` (e, só se
  preciso, primitivas da CPU), nunca uma cópia de `strlen`;
* nada em `sources.mk` chama `write(2)`, BDOS ou `ecall`; E/S, heap, término e
  `crt0` moram em `libc/platforms/<plataforma>/`;
* todo `config/<arch>.mk` declara as larguras de ponteiro/`size_t`/`ptrdiff_t`,
  `short`, `int` e `long` em **{8, 16, 32, 64}**, com `CHAR_BIT = 8`; o
  `Makefile` da libc recusa qualquer outro valor. Largura da ISA ≠ modelo de
  dados: um Z80 é uma CPU de 8 bits com ponteiros de 16 bits.

```sh
make -C libc ARCH=x86_64 PLATFORM=bare
make -C libc ARCH=z80 PLATFORM=cpm
make install-alef-libc LIBCARCH=x86_64 LIBCPLATFORM=bare PREFIX=/usr
make test-alef-libc
```

## 6. A toolchain instalada

`make install` instala as ferramentas auto-hospedadas e um sysroot por produto
selecionado (`DESTDIR` e `PREFIX` funcionam como de costume):

```text
$(PREFIX)/bin/{alefc,alef-cc,alef-as,alef-ld}
$(PREFIX)/bin/libalefrt.so                    # só para *-linux (link dinâmico)
$(PREFIX)/lib/alef/toolchain.conf             # manifesto: profile=…, targets=…
$(PREFIX)/lib/alef/targets/<produto>/lib/     # runtimes por produto (bare ≠ cpm)
$(PREFIX)/lib/alef/{boards,layouts,include}/
$(PREFIX)/lib/alef/include/alef/              # headers da linguagem Alef (ALEFINC)
$(PREFIX)/lib/alef/lib/libc.a                 # alef/libc
```

O driver lê o `toolchain.conf` em vez de adivinhar o que está instalado:
`alefc --print-targets` lista exatamente os produtos instalados.

> O diretório *instalado* continua se chamando `targets/<produto>/` por
> compatibilidade com sysroots existentes; na *árvore de fontes* os
> descritores ficam em `products/`.

## 7. Regras

1. `isa/tables/<arch>.tab` é a única fonte de verdade para largura de palavra,
   alinhamento, registradores, listas de registradores de ABI e relocações.
   Os demais módulos a consultam por meio do `IsaTarget`; ninguém mantém uma
   segunda tabela equivalente.
2. O `alef-as` não ganha um `encode_<arch>.c` se a diferença puder ser
   descrita na tabela. Código de codificador específico de arquitetura só é
   aceitável quando uma nova *forma* de codificação provar que a linguagem de
   tabelas não consegue expressá-la.
3. O `alef-ld` não ganha um linker por arquitetura. Só a aplicação de
   relocações e detalhes da imagem final realmente específicos ficam à parte.
4. `objfmt/` é organizado por formato (`obj6`, `elf32`, `elf64`, cru), nunca
   por ISA.
5. `alef-cc/backend/<arch>/` contém só código de back-end: nenhum parser ou
   verificador de tipos é copiado. O único arquivo do núcleo que nomeia uma
   arch é o registro `alef-cc/backend/backend.c`; a tabela de produtos em
   `target/target.c` nomeia produtos.
6. Módulos compartilhados nunca testam `arch == X`; consultam as
   *capacidades* do alvo (`concurrency_runtime`, `elf`, `raw_binary`,
   `hosted`, `freestanding`, `position_independent`, `dynamic_link`, …).
7. A descoberta de produtos, placas e layouts é feita em C ou em fragmentos de
   make — nunca com geradores `sed`/`awk`/shell — para que o build
   auto-hospedado (`alefc -6` compilando a toolchain) continue funcionando.

## 8. Lista de verificação: acrescentando uma nova arquitetura

1. `isa/tables/<arch>.tab` (Capítulo 8) — o `tab2c` a valida em tempo de
   build.
2. `alef-cc/backend/<arch>/` definindo um `const Backend` que gera a partir
   da Alef IR (Capítulo 4A).
3. Uma linha em `alef-cc/backend/backend.c` sob `#ifdef ALEF_ARCH_<ARCH>`.
4. As entradas de Arch, ABI, Platform e produto em `target/target.c` (e um
   `TargetInfo` em `target/target_info.c` se nenhum modelo de dados servir).
5. `products/<arch>-<plataforma>.mk` para cada produto.
6. Opcional: rotinas em `runtime/bare|cpm/<arch>/`, `libc/config/<arch>.mk`,
   placas e layouts.
7. Testes: codificações do assembler (no estilo de `tests/cpus/<cpu>/`), a
   suíte nativa sob um emulador e testes de aceitação externos.

O Makefile deriva as listas de objetos das arches selecionadas
(`ALEF_RESOLVED_ARCHES`): não há uma lista fixa de CPUs para editar.

## 9. Não-objetivos

* plug-ins ou `dlopen` de back-ends;
* profiles diferentes de `host`;
* trocar silenciosamente o padrão `ALEF_TARGETS=all` por "só a arch do host".

## Veja também

* [Builds bare metal](bare-metal.md) — `-ffreestanding`, placas, mapas de memória.
* [A família Z80](z80-family-cpus.md) — seis processadores, uma família de back-ends.
* Livro, [Capítulo 5](../book/05-backend-architecture.md) e
  [Capítulo 12](../book/12-libc.md).
