# Usar o `alefc` como seu compilador C

O `alefc` é um *driver* de compilador, como o `gcc` ou o `clang`: um único
comando que executa o pré-processador, o compilador, o assembler e o linker na
ordem certa. Ele aceita as opções usuais do `gcc`, de modo que projetos C
existentes podem ser construídos com ele **mudando só variáveis de
ambiente** — sem editar o `Makefile`, o `configure.ac` ou o
`CMakeLists.txt` deles.

A lista completa de opções está em `alefc --help`, na página de manual
`alefc(1)` (`man alefc` depois de instalado, `man -l man/1/alefc` na árvore
de fontes) e no
[Apêndice A do livro](book/16-appendices.md). Esta página explica como o
driver se encaixa em sistemas de build reais.

## 1. Um driver é um contrato

Sistemas de build supõem muita coisa sobre um compilador C. Alguns exemplos
do que eles esperam, e como o `alefc` honra cada um:

| Sistemas de build esperam … | `alefc` |
|---|---|
| `cc -c foo.c` grava `foo.o` no diretório corrente | sim; com vários fontes, um `.o` para cada |
| `-I -D -U -std= -include -isystem` funcionam | sim |
| `-O2 -Wall -pipe -pthread …` são aceitos | aceitos; opções de aviso e de ajuste que não se aplicam são ignoradas |
| `-lm -lpthread -ldl` funcionam | as funções já estão na biblioteca C; as opções são aceitas |
| `-L dir -l nome` encontram bibliotecas | sim: `.a` preferida com `-static`, `.so` nos demais casos |
| `-Wl,…` chega ao linker | as opções comuns são traduzidas (`-s`, `-e`, `-T`, `-static`, `-rpath`); as inofensivas (`--as-needed`, `--gc-sections`, …) são ignoradas; as desconhecidas são ignoradas com um aviso |
| `-MD -MMD -MP -MF -MT` gravam arquivos de dependência | sim |
| `--version`, `-dumpversion`, `-dumpmachine`, `-E`, `-fsyntax-only` | sim |

A regra por trás dessas escolhas: **ignorar o que não pode mudar o
significado do programa, recusar o que poderia.** Um nível de otimização pode
ser ignorado; um sanitizer não suportado, não.

## 2. Variáveis de ambiente

| Variável | Significado |
|---|---|
| `CC=alefc` | o jeito padrão de escolher o compilador |
| `ALEFC_FLAGS` | opções **acrescentadas** a toda invocação — para projetos que fixam as suas flags |
| `ALEFC_CSTD` | dialeto C padrão quando não há `-std=` |
| `ALEF_SYSINC` | o diretório de includes do sistema (por exemplo, o `include` de um sysroot) |
| `ALEF_NOSTDINC=1` | nunca recorrer ao `/usr/include` do host (compilação cruzada) |
| `ALEF_ROOT` | a raiz de uma toolchain instalada |
| `ALEFINC` | o diretório dos headers de Alef |
| `ALEF_ARCH` | arquitetura padrão quando não há `--target` |

## 3. Três sistemas de build

**make**

```sh
make CC=alefc
# um projeto que fixa flags: acrescente as suas por ALEFC_FLAGS
make -e CC=alefc ALEFC_FLAGS=-static
```

**autotools**

```sh
CC=alefc ./configure && make
```

**CMake**

```sh
CC=alefc cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

**O meson não é suportado.** O meson reconhece compiladores por família
(gcc, clang, …) e recusa os demais. Suportá-lo exigiria que o `alefc` se
passasse pelo `gcc`, o que faria todo diagnóstico e todo teste de recurso
mentir. Use um dos sistemas de build acima.

## 4. Estático ou dinâmico, libc própria ou do host

Por padrão, um programa hospedado linka dinamicamente contra a biblioteca C
do sistema. Com um sysroot da `alef/libc` você pode construir programas
totalmente estáticos que não dependem de nada do host:

```sh
make install-alef-libc DESTDIR=$HOME/alef-sysroot PREFIX=/usr
ALEF_SYSINC=$HOME/alef-sysroot/usr/lib/alef/include ALEF_NOSTDINC=1 \
    alefc -static -o prog prog.c
```

Um programa que precisa de bibliotecas compartilhadas de terceiros
(`libncursesw.so`, …) tem de usar o modo dinâmico, porque essas bibliotecas
só existem para a biblioteca C do host.

Código independente de posição e bibliotecas compartilhadas funcionam como no
`gcc`: `-fPIC`, `-fPIE`, `-pie`, `-static-pie`, `-shared`, `-fvisibility=`
(Seção 10.6a do livro).

## 5. Encontrar comportamento indefinido

`-fsanitize=undefined` insere no código C verificações em tempo de execução
de comportamento indefinido e as relata no mesmo formato do clang:

```c
#include <limits.h>
int main(int c, char **v) { int x = INT_MAX; x += c; return x == 0; }
```

```sh
alefc -fsanitize=undefined -o ub ub.c && ./ub
```

```
ub.c:2: runtime error: signed integer overflow: 2147483647 + 1 cannot be represented in type 'int'
```

As verificações são inseridas durante a redução de C para a IR
(`alef-cc/middle/lower.c`) e relatadas por um pequeno runtime com a interface
padrão `__ubsan_handle_*`. Verificações individuais podem ser escolhidas:
`signed-integer-overflow`, `integer-divide-by-zero`, `shift`, `null`,
`vla-bound`, `alignment`, `bool`, `bounds`, `float-cast-overflow`,
`pointer-overflow`, `unreachable`, `builtin`. `-fno-sanitize-recover` para no
primeiro relatório; `UBSAN_OPTIONS=halt_on_error=1:exitcode=N` faz o mesmo
em tempo de execução.

AddressSanitizer, ThreadSanitizer e MemorySanitizer são recusados com uma
mensagem clara: precisam de outro runtime, com memória-sombra, que está fora
do projeto.

## 6. Compilação cruzada

`--target=<produto>` seleciona qualquer produto listado por
`alefc --print-targets`. Ao compilar C para um produto cruzado, o driver usa
os headers C do próprio produto (`lib/alef/targets/<produto>/include`) e
nunca os do host — veja
[Primeiros passos](getting-started.md#um-programa-c-num-z80). `ALEF_SYSINC`
substitui essa escolha por outra árvore de headers.
