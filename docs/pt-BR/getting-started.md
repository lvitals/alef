# Primeiros passos

Este guia leva você de um checkout novo até compilar programas para três
máquinas muito diferentes: o seu PC com Linux, uma placa RISC-V e um
computador Z80 dos anos 1980 rodando CP/M. Todos os comandos abaixo foram
executados na árvore atual; a saída mostrada é real.

## 1. Do que você precisa

| Ferramenta | Para quê |
|---|---|
| um compilador C99 (`gcc` ou `clang`) | para construir o compilador de bootstrap; depois a toolchain reconstrói a si mesma |
| GNU `make` | o build inteiro é um único `Makefile` |
| `bison` | gera o parser a partir de `alef-cc/frontend/parl.y` |
| Linux em x86-64 | a plataforma hospedada do back-end nativo |
| *opcional* `qemu-riscv64` | executa a suíte de testes RISC-V (pulada sem ele) |
| *opcional* `valgrind`, `gcov` | `make valgrind`, `make coverage` |

Nenhum assembler ou linker do sistema é usado para produzir binários Alef: a
toolchain traz os seus (`alef-as`, `alef-ld`).

## 2. Construir

```sh
make -j$(nproc)
```

Tudo vai para `build/`. O build acontece em dois estágios, e vale entender
por quê:

1. O compilador C do sistema constrói um compilador de **bootstrap**,
   `build/alefc-bootstrap`.
2. O compilador de bootstrap, usando o seu próprio back-end nativo, compila
   de novo os fontes do compilador e produz `build/alefc`.

Um compilador que compila a si mesmo (*auto-hospedagem*) é o primeiro grande
teste clássico de um compilador: o próprio fonte do compilador é um dos
programas maiores e mais exigentes que ele vai ver.

Os resultados principais são:

| Arquivo | O que é |
|---|---|
| `build/alefc` | o **driver** — o comando que você usa, como o `gcc` |
| `build/alef-cc` | o compilador propriamente dito (front-end, IR, back-ends) |
| `build/alef-as` | o assembler dirigido por tabelas |
| `build/alef-ld` | o linker |
| `build/cpm` | um emulador de Z80 com um pequeno CP/M, para executar programas Z80 (gerado por `make test` ou `make build/cpm`) |

## 3. Testar

```sh
make -j$(nproc) test
```

Isto executa todas as suítes (cerca de oito minutos com jobs paralelos numa
máquina de mesa) e deve terminar sem falhas. O Capítulo 14 do livro explica o
que cada suíte verifica e por quê. Suítes individuais têm alvos próprios, por
exemplo `make test-samples` ou `make test-ir`; veja [Testes](testing.md).

## 4. Seu primeiro programa

`samples/01_hello.l` é o menor programa Alef:

```c
#include <alef.h>

void
main(void)
{
	print("hello world\n");
}
```

Compile-o duas vezes, pelas duas famílias de back-end:

```sh
build/alefc    -o hello  samples/01_hello.l   # back-end C99 + o compilador C do sistema
build/alefc -6 -o hello6 samples/01_hello.l   # back-end nativo amd64
./hello; ./hello6
```

```
hello world
hello world
```

A flag `-6` (uma homenagem ao `6c` do Plan 9, o compilador amd64) seleciona o
back-end nativo. Sem ela, o `alefc` traduz Alef para C99 e entrega o resultado
ao compilador C do sistema. Peça o próprio arquivo C e leia-o:

```sh
build/alefc -o hello.c samples/01_hello.l
```

## 5. Olhar dentro do compilador

A coisa mais instrutiva que se pode fazer com um compilador é olhar os seus
estágios intermediários. Tome esta função (`sum.l`):

```c
#include <alef.h>

int
sum(int n)
{
	int i, s;

	s = 0;
	for(i = 1; i <= n; i++)
		s += i;
	return s;
}

void
main(void)
{
	print("%d\n", sum(10));
}
```

**A IR** (Capítulo 4A) — a representação que todo back-end nativo consome:

```sh
build/alefc -6 -d R -S -o /dev/null sum.l
```

```
func export @sum(%0:i32) i32 {
	slot $0 size 4 align 4
	...
b1:
	%6:ptr = address $2
	%7:i32 = load %6
	%8:ptr = address $0
	%9:i32 = load %8
	%10:i32 = cmp.le.s %7, %9
	br %10, b2, b4
```

**O assembly** (Capítulos 6 e 9):

```sh
build/alefc -6 -S -o sum.s sum.l
```

```
sum:
	push rbp
	mov rbp,rsp
	sub rsp,64
	mov [rbp-64],rbx
	...
```

Compare as duas listagens: você está vendo a seleção de instruções e a
alocação de registradores em ação.

## 6. Outras máquinas

`alefc --print-targets` lista os **produtos** — combinações nomeadas de
arquitetura, ABI e plataforma (veja
[Alvos e empacotamento](design/targets-and-packaging.md)):

```
8080-bare  8080-cpm  amd64-bare  amd64-linux  ez80-bare  ez80-cpm
r800-bare  r800-cpm  riscv64-bare  riscv64-linux  z180-bare  z180-cpm
z280-bare  z280-cpm  z80-bare  z80-cpm
```

`alefc --print-target-info z80-cpm` descreve um deles.

### Um programa Alef num Z80 sob CP/M

```sh
make build/cpm
build/alefc --target=z80-cpm -o HELLO.COM samples/01_hello.l
build/cpm HELLO.COM
```

```
hello world
```

O mesmo fonte, o mesmo front-end e a mesma IR — só mudaram o back-end, o
runtime e o formato de saída. É isso que *redirecionável* (retargetable)
significa.

### Um programa C num Z80

Programas C incluem headers padrão (`<stdio.h>`), e eles precisam ser os
headers da biblioteca C do *alvo*, nunca os do host. O build prepara os
headers da `alef/libc` para cada produto cruzado, então não há nada a
preparar à mão:

```sh
build/alefc --target=z80-cpm -o HELLO.COM hello.c
build/cpm HELLO.COM
```

Para um produto com biblioteca C própria, o driver acrescenta os headers
dessa biblioteca (`build/targets/<produto>/include` na árvore de fontes,
`lib/alef/targets/<produto>/include` depois de instalado) e manda o
pré-processador nunca recorrer a `/usr/include`. Sem esse segundo passo, um
header do host, como a `struct _IO_FILE` da glibc, seria compilado para uma
máquina de 16 bits e recusado. Misturar headers do host e do alvo é um dos
erros mais comuns em compilação cruzada; um compilador cruzado o evita por
construção.

Uma toolchain instalada (`make install PREFIX=…`) traz, para cada produto,
as bibliotecas em `lib/alef/targets/<produto>/lib` e os headers C em
`lib/alef/targets/<produto>/include`.

### RISC-V

O produto RISC-V sempre linka estaticamente: o link dinâmico RISC-V ainda não
está implementado (veja o Capítulo 15), então o próprio driver escolhe o link
estático e recusa `-shared` e `-pie` com uma explicação. Este programa informa o resultado pelo
status de saída, o que não precisa de biblioteca nenhuma:

```c
int
sum(int n)
{
	int i, s = 0;

	for(i = 1; i <= n; i++)
		s += i;
	return s;
}

int
main(void)
{
	return sum(10);
}
```

```sh
build/alefc --target=riscv64-linux -o sum-rv sum.c
qemu-riscv64 ./sum-rv; echo "exit=$?"
```

```
exit=55
```

### Bare metal

Para programas sem sistema operacional nenhum — firmware, imagens de ROM,
carregadores de boot — leia [Builds bare metal](design/bare-metal.md).

## 7. Instalar

```sh
make install PREFIX=$HOME/.local        # ou /usr/local, como root
```

`ALEF_TARGETS="amd64-linux z80-cpm"` restringe o build e a instalação aos
produtos de que você precisa.

## Para onde ir depois

* Aprenda a linguagem: [Guia do usuário](language/users-guide.md).
* Aprenda como o compilador funciona: o [livro](book/README.md), a partir do
  Capítulo 1.
* Ache o caminho na árvore de fontes: [Tour pelo repositório](repository-tour.md).
* Acompanhe um curso de compiladores com este código:
  [Guia de estudo](study-guide.md).
