# Capítulo 12. A biblioteca C e o modelo de plataforma

Um compilador que pretende substituir o `gcc` precisa linkar programas com uma biblioteca C, e um compilador que pretende gerar código para uma máquina sem sistema operacional precisa fornecer uma. Este capítulo descreve a biblioteca que acompanha a toolchain, a `alef/libc`; as três maneiras pelas quais um programa pode obter sua biblioteca C; e a organização em camadas que permite a um único corpo de fontes servir a todo processador — de um Z80 de 16 bits a um x86 de 64 bits — e a todo ambiente, de um processo Linux a uma ROM sem sistema operacional nenhum.

A `alef/libc` tem a [musl](https://musl.libc.org/) como referência de projeto. A organização dos diretórios, a dos headers e, sobretudo, a separação entre um núcleo portável e o código que precisa de um sistema operacional seguem as da musl. Quem conhece a musl reconhecerá a forma; quem não conhece encontrará neste capítulo para que essa forma serve.

## 12.1 Três maneiras de obter uma biblioteca C

Um programa C compilado pelo `alefc` pode usar uma de três bibliotecas. A toolchain suporta as três, porque cada uma atende a uma necessidade diferente:

| Modo | Quando usar | Headers | Link |
|---|---|---|---|
| **glibc, hospedado** | um programa para o Linux do host — o padrão | os headers do próprio sistema | dinâmico, pelo loader do host |
| **musl, hospedado** | um host Linux com a musl instalada (por exemplo `/usr/lib/musl`) | `ALEF_SYSINC=/usr/lib/musl/include` | com a musl |
| **`alef/libc`** | qualquer outro alvo: programas Linux estáticos, CP/M, bare metal | os headers do próprio alvo | estático, pelo `alef-ld` |

Uma regra governa a escolha: **os headers e a biblioteca precisam pertencer ao mesmo modo.** Compilar com o `<stdio.h>` da glibc e linkar com a `alef/libc` produz um programa cujo `FILE` tem um layout no chamador e outro na biblioteca. Por isso não existe substituto local ao projeto para os headers de sistema.

Para um produto cruzado, o driver aplica a regra sozinho: `alefc --target=z80-cpm prog.c` compila com os headers preparados para `z80-cpm` (`lib/alef/targets/z80-cpm/include` depois de instalado) e proíbe o pré-processador de recorrer, em qualquer caso, ao `/usr/include` do host.

## 12.2 Três princípios

A `alef/libc` não é "a libc do amd64" nem "a libc do Linux". Um único conjunto de fontes serve a toda arquitetura e a todo ambiente, e três princípios tornam isso possível.

**Agnosticismo de arquitetura.** Os algoritmos — `strlen`, `memcpy`, a família `printf` — não codificam largura de ponteiro, ordem de bytes nem instrução alguma. O que difere entre processadores é *descrito*, não *programado*: uma arquitetura nova acrescenta um arquivo de configuração, `libc/config/<arch>.mk`, e um diretório de headers específicos da CPU, `libc/arch/<arch>/`. Nenhum algoritmo é copiado por CPU.

**Agnosticismo de plataforma.** Nada nos fontes portáveis chama `write(2)`, uma função do BDOS do CP/M ou um `ecall` do RISC-V. Console, término, heap e inicialização pertencem à *plataforma*, e a biblioteca os alcança por alguns poucos ganchos com nome (Seção 12.5).

**Todo modelo de dados de 16 a 64 bits.** Cada configuração declara as larguras dos ponteiros, de `size_t`, `ptrdiff_t`, `short`, `int` e `long`:

```make
# libc/config/z80.mk                  # libc/config/x86_64.mk
LIBC_POINTER_BITS := 16               LIBC_POINTER_BITS := 64
LIBC_SIZE_BITS    := 16               LIBC_SIZE_BITS    := 64
LIBC_PTRDIFF_BITS := 16               LIBC_PTRDIFF_BITS := 64
LIBC_LONG_BITS    := 32               LIBC_LONG_BITS    := 64
LIBC_INT_BITS     := 16               LIBC_INT_BITS     := 32
LIBC_SHORT_BITS   := 16               LIBC_SHORT_BITS   := 16
```

O `Makefile` da biblioteca confere a declaração antes de compilar qualquer coisa. Toda largura precisa ser 8, 16, 32 ou 64; um byte tem sempre 8 bits; `size_t` e `ptrdiff_t` precisam ser tão largos quanto um ponteiro, porque devem conseguir descrever qualquer objeto e qualquer diferença de endereços. Note que a largura dos *registradores* não aparece: o Z80 é um processador de 8 bits com ponteiros de 16 bits, e seu modelo de dados C é o que a tabela diz. O código admitido na biblioteca precisa estar correto em todos esses modelos; por isso usa `size_t` e `uintptr_t`, nunca uma largura literal.

Uma quarta regra, menor, mantém a árvore organizada: nenhum nome de arquivo em `libc/` começa com `_` (um `__cos.c` interno se chama `cos_internal.c`), e os fontes assembly que precisam do pré-processador C terminam em `.sx`, não em `.S`. Os nomes dizem o que os arquivos são sem depender das convenções da árvore de outro projeto.

## 12.3 A organização

```
libc/
  Makefile               um único construtor para toda combinação: ARCH= e PLATFORM=
  sources.mk             quais fontes formam cada parte da biblioteca (12.4)
  src/                   os fontes, agrupados por assunto (stdio/, string/, math/, thread/ …)
  include/               os headers públicos
  config/<arch>.mk       modelo de dados e flags de geração de código — nunca escolhe um SO
  arch/generic/, arch/<arch>/
                         headers específicos da CPU: bits/alltypes.h.in, atômicos,
                         convenções de chamada de sistema
  platforms/bare.mk      sem sistema operacional
  platforms/cpm.mk       CP/M
  platforms/unix.mk      Linux: a camada POSIX e o crt1
  platforms/noos/        o que uma plataforma sem SO precisa: exit, os três fluxos
                         do stdio, arquivos do CP/M, stubs vazios de chamada de sistema
  platforms/unix/crt1.s  o ponto de entrada do processo no Linux
  tools/mkalltypes.sed   gera o bits/alltypes.h de cada arquitetura
  VERSION                a versão da biblioteca
```

As configurações que existem hoje são `x86_64`, `riscv64` e `z80` (toda a família Z80 compartilha o modelo de dados `z80`; cada membro escolhe seu próprio conjunto de instruções com `LIBC_MARCH`, por exemplo `ARCH=z80 LIBC_MARCH=8080`).

`ARCH` e `PLATFORM` são **eixos independentes**. Um Z80 não é CP/M: `z80-cpm` e `z80-bare` são duas combinações da mesma arquitetura, assim como `x86_64-unix` e `x86_64-bare`. Manter os eixos separados é o que impede o console do CP/M de vazar para uma imagem de ROM, ou chamadas de sistema do Linux para um programa CP/M.

Alguns headers são *gerados* para cada alvo, em vez de escritos à mão. O `bits/alltypes.h`, que define `size_t`, `intptr_t`, `wchar_t` e seus parentes, é produzido a partir de `arch/<arch>/bits/alltypes.h.in` pelo `tools/mkalltypes.sed`, de modo que as definições de tipos sempre concordam com o modelo de dados da Seção 12.2.

## 12.4 Três conjuntos de fontes, três arquivos de biblioteca

O `sources.mk` divide os fontes em conjuntos de acordo com **o que eles exigem do ambiente**. Essa divisão é o coração do projeto.

| Conjunto | Tamanho | Exige | Construído para |
|---|---|---|---|
| `LIBC_CORE_SOURCES` — o **núcleo portável** | 16 arquivos (funções de string e memória, conversão de números) | nada | toda plataforma |
| `LIBC_NOOS_SOURCES` — **C99 sem SO** | 304 arquivos, mais `platforms/noos/` | os ganchos de console, término e heap da plataforma | CP/M, e bare metal onde o runtime da arquitetura fornece os ganchos |
| `LIBC_UNIX_SOURCES` — **a camada POSIX** | 1310 arquivos C e 28 arquivos assembly | um kernel Unix | Linux |

O núcleo é pequeno de propósito: um arquivo só entra nele depois de mostrado que compila e se comporta corretamente em todo modelo de dados, e ele não pode chamar nada fora de si. O conjunto sem SO completa o ISO C99 — stdio, `ctype`, locale, caracteres largos, o ambiente, números aleatórios, `exit` — sobre os ganchos da plataforma. A camada POSIX é tudo o que precisa de um kernel: arquivos e processos, sockets, sinais, threads, fusos horários, as bibliotecas completas de matemática e de números complexos, e o alocador `mallocng` (`src/malloc/mallocng/`).

Os conjuntos viram arquivos de biblioteca assim:

| Produto | `libc.a` | Arquivo da plataforma | Inicialização |
|---|---|---|---|
| `x86_64-unix` | o núcleo (16 objetos) | `libposix.a` (1338 objetos) | `crt1.o` |
| `z80-cpm` | núcleo + conjunto sem SO (330 objetos) | o runtime CP/M `libcpm-z80.a` (Capítulo 13) | do runtime |
| `z80-bare` | núcleo + conjunto sem SO (329 objetos) | nenhum | do runtime |

No Linux, os dois arquivos têm **membros disjuntos**: a `libc.a` é o núcleo portável e nada mais, e um teste verifica que um programa bare linka sem a `libposix.a` e que nenhum objeto aparece nos dois arquivos. Um programa hospedado construído com a `alef/libc` linka exatamente três peças:

```sh
alefc -6 -static -e _start -nostdlib crt1.o prog.c libc.a libposix.a
```

(O `alefc -static` escreve essa linha por você; ela aparece aqui para deixar as partes visíveis.)

**Linkar só o que é usado.** Numa máquina de 16 bits cada byte conta, por isso a configuração do Z80 constrói o stdio *sob demanda* (`-D__ALEF_STDIO_ON_DEMAND`). A metade de ponto flutuante do `printf` só é linkada se o programa passar um valor de ponto flutuante a uma função variádica — o gerador de código do Z80 então referencia o símbolo `__libc_fltused` —, e a metade de ponto flutuante do `scanf` só se passar um ponteiro para um (`__libc_fltscan`). Um programa que só imprime inteiros não carrega um formatador de ponto flutuante.

## 12.5 Os ganchos da plataforma

Uma plataforma sem sistema operacional ainda precisa deixar o `printf` imprimir e o `exit` terminar o programa. A `alef/libc` pede muito pouco a ela:

| Necessidade | Gancho | Quem fornece |
|---|---|---|
| terminar o programa | `__alef_exit(status)` | os arquivos de plataforma do runtime de Alef (`runtime/alef/<cpu>/`) |
| escrever e ler caracteres | `__alef_putc(c)`, `__alef_getc()` — `stdout`, `stderr` e `stdin` são construídos sobre eles (`platforms/noos/stdio.c`) | os mesmos arquivos de plataforma |
| alocar memória | `malloc`, `free` sobre uma região dada por `__alef_heapinit(base, limit)` | o heap do runtime de Alef (`runtime/alef/heap.c`) |
| abrir arquivos (só no CP/M) | `fopen` sobre os *file control blocks* do CP/M | `platforms/noos/cpmfile.c` |

São os mesmos ganchos de que o runtime de concorrência de Alef precisa (`runtime/alef/rt.h`), de modo que uma plataforma escrita uma vez serve tanto à biblioteca C quanto aos processos e canais de Alef.

O `exit` mostra como as camadas se encontram. A parte da biblioteca é portável:

```c
/* libc/platforms/noos/exit.c */
_Noreturn void exit(int code)
{
	__funcs_on_exit();     /* as funções registradas com atexit */
	__stdio_exit();        /* descarrega os fluxos */
	_Exit(code);
}

_Noreturn void _Exit(int code)
{
	__alef_exit(code);     /* a plataforma assume */
	for (;;);
}
```

e só o `__alef_exit` difere entre máquinas: no CP/M ele volta ao sistema operacional; num Z80 bare deixa o status em `HL` e executa `HALT`. As funções registradas com `atexit` e a descarga do stdio são símbolos *fracos* (*weak*): um programa que nunca chama `atexit` nem usa stdio não paga por eles.

No Linux, os ganchos são o próprio kernel. O `crt1.s` fornece `_start`, que chama `__libc_start_main`; essa função configura o ponteiro de thread e o armazenamento local de thread, inicializa o stdio e o `environ`, dá a cada thread seu próprio `errno`, executa `main` e faz o `exit` descarregar os fluxos. As threads são criadas com o `clone` do kernel. A inicialização e o término percorrem as seções `.init_array` e `.fini_array`, cujos limites o linker sintetiza (Capítulo 10). A biblioteca x86-64 é compilada com `-fPIE`, de modo que a mesma `libc.a` serve a programas de endereço fixo, PIE e PIE estático.

## 12.6 Matemática e `long double`

No Linux, a biblioteca matemática completa — versões `float`, `double` e `long double` de toda função — e a biblioteca de números complexos fazem parte da `libposix.a`, e os testes as executam **contra valores de referência**, não apenas as compilam. No x86-64, `long double` é o tipo x87 de 80 bits da ABI System V, de modo que valores passam inalterados entre código compilado pelo `alefc` e código compilado pelo `gcc`.

Nas plataformas sem SO, a biblioteca contém apenas as funções matemáticas auxiliares de que a entrada e saída formatadas precisam (`frexpl`, `scalbn`, `fmodl` e algumas outras). A aritmética de ponto flutuante propriamente dita, em processadores sem unidade de ponto flutuante como o Z80, vem do runtime de aritmética por software do Capítulo 13.

Uma diferença entre as duas linguagens merece nota: em C, `float` é o tipo IEEE de 32 bits; em Alef, `float` continua de 64 bits, como o manual da linguagem o define. O front-end sabe qual linguagem está compilando e escolhe de acordo.

## 12.7 Um teste exigente do compilador

Afora o fonte do próprio compilador, a biblioteca C é o maior e mais exigente programa C que a toolchain compila, e ela é compilada inteiramente pelo próprio `alefc`, para todo alvo. Ela exercitou, entre outros recursos: símbolos fracos e aliases, e `typeof`; campos de bits; arrays de tamanho variável; rótulos `case` dentro de comandos aninhados (o *Duff's device*); estruturas incompletas completadas depois; `_Complex`; literais compostos de todo tipo, inclusive `&(T[N]){…}`; inicializadores designados de profundidade arbitrária; `va_arg` de `long double` e de uniões; estruturas passadas e devolvidas por valor; aritmética de `long double`; e assembly inline para atômicos, chamadas de sistema e o ponteiro de thread. A regra aplicada sempre que um fonte não compilava foi que **corrige-se o compilador, não a biblioteca**: contornar uma lacuna na biblioteca só a esconderia do próximo programa.

## 12.8 Construir, instalar e testar

O build principal compila a biblioteca para cada produto selecionado (por exemplo `build/libc/z80-cpm/`) e prepara os headers de cada produto cruzado em `build/targets/<produto>/include`; o `make install` os copia para `lib/alef/targets/<produto>/`. A biblioteca também pode ser construída à mão:

```sh
make -C libc ARCH=x86_64 PLATFORM=unix
make -C libc ARCH=z80 PLATFORM=cpm
make -C libc ARCH=z80 PLATFORM=bare LIBC_MARCH=8080
```

Um sysroot para programas Linux estáticos é instalado com `make install-alef-libc DESTDIR=… PREFIX=/usr`. Sua forma é:

```
$(PREFIX)/lib/alef/
  include/           os headers C99; bits/alltypes.h do alvo;
                     sys/, arpa/, netinet/ … só na plataforma Unix
  include/alef/      os headers da linguagem Alef (alef.h)
  lib/libc.a         o núcleo portável
  lib/libposix.a     a camada POSIX (só Unix)
  lib/crt1.o         o ponto de entrada (só Unix)
```

A biblioteca é testada em vários níveis:

| Alvo | O que verifica |
|---|---|
| `make test-alef-libc` | prepara um sysroot e linka e executa programas estáticos com ele, sem biblioteca do host |
| `make test-libposix` | a separação entre `libc.a` e `libposix.a`, e um programa em execução que usa `malloc`, `printf`, um retorno de erro (`close(-1)` dando `EBADF`) e uma thread com `errno` próprio |
| `make test-libm` | as funções matemáticas e complexas contra valores de referência |
| `make test-libc-c` | recursos da linguagem C através da biblioteca: `_Complex`, `long double`, `__int128`, `<stdatomic.h>`, `<tgmath.h>`, armazenamento local de thread, `ucontext` |
| `make test-libc-asm` | os fontes assembly da biblioteca pelo `alef-as` |
| `make test-z80-native` | a biblioteca na família Z80, sob o emulador CP/M |

## 12.9 O que não é fornecido

Carga dinâmica não faz parte da `alef/libc`: num programa estático, `dlopen` reporta "Dynamic loading not supported". Fornecê-la exigiria um carregador dinâmico na biblioteca; programas que precisam de bibliotecas compartilhadas usam o modo glibc hospedado (Seção 12.1).

A configuração RISC-V (`config/riscv64.mk`, `arch/riscv64/`) descreve o modelo de dados LP64 e as convenções de chamada de sistema do Linux, mas os produtos RISC-V ainda não linkam um build RISC-V da `alef/libc`: seus programas usam o runtime de Alef (`libalef-riscv64.a`) e o próprio código. Completar esse build é trabalho futuro (veja o [Estado do projeto](../project-status.md#4-trabalhos-futuros)).

## 12.10 Construir programas externos

Um programa externo traz seu próprio sistema de build; o papel da toolchain é ser o compilador nele. Por isso o driver se comporta como qualquer driver de compilador C — `-I`, `-D`, `-c`, `-o`, `-static`, `-e`, arquivos de dependência —, de modo que o `Makefile`, o script `configure` ou o projeto CMake de um programa funcione com `CC=alefc`. Programas construídos assim podem usar qualquer um dos modos hospedados, ou a `alef/libc` para um binário totalmente estático. [Usar o `alefc`](../using-alefc.md) mostra como, com os sistemas de build mais comuns.

## Exercícios

1. Leia `libc/config/z80.mk` e `libc/config/x86_64.mk`. Escreva o `config/<arch>.mk` de um processador hipotético com ponteiros de 32 bits e `int` de 16 bits. Qual verificação do `libc/Makefile` rejeitaria `LIBC_SIZE_BITS := 16` para ele, e por que essa verificação está correta?
2. Compile um programa que imprime só um inteiro e outro que imprime um `double`, ambos com `alefc --target=z80-cpm`. Compare os tamanhos dos dois `.COM` e explique a diferença com a Seção 12.4.
3. Por que o núcleo portável não pode chamar nada fora de si? Encontre uma função do conjunto sem SO que não poderia estar no núcleo e diga de qual gancho ela depende.
4. No Linux, linke um programa com `libc.a` e `libposix.a` explicitamente (Seção 12.4). Depois tire a `libposix.a` do comando: quais símbolos ficam indefinidos, e de qual conjunto de fontes eles vêm?
