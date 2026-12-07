# Builds bare metal (freestanding)

> Complemento do Capítulo 13 do livro (*Execução freestanding e bare
> metal*). Esta página é a referência prática: opções, produtos, placas e
> mapas de memória.

O `alefc` consegue gerar programas para x86_64, riscv64 e z80 que não supõem
**nenhum sistema operacional e nenhum runtime**: sem libc, sem `libalefrt`,
sem loader dinâmico, sem CP/M. Só o código que você fornece é linkado.

A grafia preferida é um **produto** nomeado (`products/*.mk`):

```
alefc --target=z80-bare     -o out main.l [mais.l|.s|.o ...]
alefc --target=amd64-bare   [-mstack=ENDER] [--org=ENDER] -o out ...
alefc --target=riscv64-bare [-mstack=ENDER] [--org=ENDER] -o out ...
```

Formas equivalentes com flags (ainda suportadas):

```
alefc -march=<arch> -ffreestanding [-mstack=ENDER] [--format=bin [--org=ENDER]] -o out ...
alefc --target=<arch>-unknown-none  ...        # tripla LLVM ("-elf" também funciona)
```

### Aliases de tripla / arch

| Grafia | Resolve para |
|----------|-------------|
| `--target=z80-bare` | produto (preferido) |
| `--target=z80-unknown-none` | o mesmo que `z80-bare` |
| `--target=z80-unknown-elf` | z80 freestanding (`.bin` cru pela regra do z80; não é nome de produto) |
| `--target=z80-cpm` | produto (preferido para CP/M) |
| `--target=z80-unknown-cpm` | o mesmo que `z80-cpm` |
| `--target=amd64-bare` / `x86_64-bare` | produto |
| `--target=amd64-unknown-none` | o mesmo que `amd64-bare` (arch `amd64` → `x86_64`) |
| `--target=riscv64-bare` | produto (binário cru) |
| `--target=riscv64-unknown-none` | o mesmo que `riscv64-bare` |
| `--target=riscv64-unknown-elf` | ELF freestanding (qemu-user; não cru) |
| `-march=z80` sozinho (sem `--target`) | **compatibilidade:** continua gerando `.COM` de CP/M + `libcpm` (prefira `--target=z80-cpm`) |
| `-march=z80 -ffreestanding` / `-mabi=bare` | imagem bare da ISA (sem CP/M) |

Código novo deve nomear um **produto** (`--target=z80-cpm`, `--target=z80-bare`,
…). `-march=` é o controle da ISA; plataforma e runtime vêm de `--target=`, da
placa ou de `-ffreestanding`.

| opção / produto | significado |
|---|---|
| `--target=*-bare` | produto: freestanding + `--format=bin` por padrão. `z80-bare` também usa `--org=0` por padrão. |
| `--target=z80-cpm` | CP/M hospedado: `-march=z80`, `.COM` cru em `0x100`, linka `libcpm` (não é freestanding). |
| `-ffreestanding` | bare metal: a geração de código não supõe SO (abaixo) e o link é estático, sem bibliotecas implícitas. Implicado por `*-bare`, por uma tripla cujo campo de SO é `none`/`elf`/`bare` e por `-mabi=bare`. |
| `-nostdlib` | só a metade do link: nenhuma biblioteca de runtime implícita (`libcpm-z80.a`). |
| `-mstack=ENDER` | ponteiro de pilha inicial definido pelo código de entrada (`main`). Sem ele, x86_64/riscv64 mantêm o que o loader deu; o z80 usa `ld sp,0` (topo da RAM). |
| `--format=bin` | imagem crua (código, depois dados) em vez de ELF. Padrão em todo build z80 e nos produtos `*-bare`. Freestanding hospedado sem produto continua gerando ELF por padrão (útil para `qemu-user`). |
| `--org=ENDER` | endereço de carga de uma imagem crua. `z80-bare` usa `0` por padrão (vetor de reset); CP/M / `z80-cpm` mantêm `0x100`. Ignorado quando há `--script=` (o script dá as bases). |
| `--script=arquivo` | mapa de memória para imagens cruas (`machines/*.mem`). Coloca `.text` / `.data`/`.bss` em regiões MEMORY (ROM × RAM). Agnóstico de ISA — placas trazem scripts, não back-ends. Também `-T arquivo`. |
| `--board=nome` | descritor de máquina (`machines/<nome>.board`): seleciona um **produto** + um `--script=` opcional. Não acrescenta back-end ao compilador. |

## Placas (`--board=`)

Uma placa é metadado de hardware/máquina sobre um alvo existente:

```
# machines/z80-romram.board
target z80-bare
script z80-romram.mem
```

```
alefc --board=z80-romram -o fw.bin main.l exit.s
```

Lido dentro do `alefc` (em C). O driver faz parte do caminho auto-hospedado
(`make` o reconstrói com `alefc -6`); a descoberta de placas não usa
utilitários de texto do host. Busca: `ALEF_BOARDDIR`, `ALEF_ROOT/machines`, a
árvore ao lado de `ALEFINC`, `machines/` no diretório corrente. O `script` de uma placa é procurado primeiro ao lado do arquivo da placa.

## Mapas de memória (`--script=`)

Um binário cru sozinho não define ROM e RAM. Um script pequeno define:

```
MEMORY
{
    ROM  0x0000  32K
    RAM  0x8000  32K
}
STACK TOP
```

A primeira região recebe `.text`; a segunda, `.data`/`.bss`. `STACK TOP` é o
topo da última região (exportado como `__stack`). `LOAD ROM` (nomeando a
primeira região) faz da imagem uma ROM sozinha, como o `AT>ROM` do GNU ld:
código, `.rodata` e a imagem de carga de `.data` ficam nela, e o código de
partida do programa copia `__data_load_start` para
`__data_start`..`__data_end` e zera `__bss_start`..`__bss_end`
(`__load_end` é o primeiro byte depois da imagem; `machines/z80-romload.mem`,
`tests/bare/romload_crt0.S`). `FILL <byte>` (com `LOAD`) completa a imagem
com esse byte até o tamanho da primeira região, como o `FILL` do GNU ld: um
cartucho de tamanho fixo (`tests/bare/romfill.mem`). `IMAGE <tamanho>` torna
a imagem maior que a primeira região (uma ROM mapeada); `SEGMENT <offset>
<endereço> <tamanho> <objeto>...` põe o código e o `.rodata` desses objetos
no `<offset>` da imagem, linkados para executar em `<endereço>` (um segmento
de mapper, no mesmo link: os dois lados veem os símbolos um do outro);
`RAW <offset> <arquivo>` copia um arquivo para lá; `LOAD <região> AT
<offset>` põe a primeira região nesse offset de uma `IMAGE`
(`tests/bare/segment/`). O back-end Z80 põe dados `const` em `.rodata`, de
modo que ficam na ROM. Exemplos: `machines/z80-flat.mem`,
`machines/z80-romram.mem`, `machines/z80-cpm.mem`.

```
alefc --target=z80-bare --script=machines/z80-romram.mem -o fw.bin main.l
```

## O que muda com `-ffreestanding` / `*-bare`

* **`main` é o ponto de entrada** e não há para onde retornar. Sair do fim
  de `main` estaciona a CPU num laço (z80: `halt`; riscv64/x86_64: um salto
  para si mesmo). Com `-nostartfiles` (z80) nenhum código de entrada é
  emitido e `main` é uma função comum: o programa traz o código de partida
  que a chama (um cabeçalho de cartucho, um setor de boot).
* **`exit()` é uma função comum.** A syscall `exit` do Linux (x86_64,
  riscv64) e a convenção de código de saída do CP/M (z80) deixam de ser
  geradas; forneça a sua se chamá-la.
* **Imagens cruas começam no primeiro byte.** O objeto que define `main`
  começa com um salto para ela (`jp main`, `jal zero,main`, `jmp main`),
  então ponha esse arquivo primeiro na linha de comando. Saídas ELF usam
  `main` como `e_entry`.
* **Sem `print`/`sprint`/…** e sem as implementações de `<alef.h>`: elas
  moram nos runtimes específicos de SO. O z80 continua linkando
  `rtsoft-z80.a` de `runtime/bare/z80/` (aritmética long/float por software,
  incluída só quando usada).
* Console, término e acesso a dispositivos ficam por sua conta, tipicamente
  algumas linhas de assembly (entradas `.s` são montadas pelo `alef-as`), por
  exemplo um stub `bare_exit` — ver `tests/bare/`.

## Notas por arquitetura

* **z80** — a imagem começa com `ld sp,<pilha>` / `jp main`. Execute-a no
  modo bare do emulador, `tools/cpm/cpm -b[org] imagem.bin` (no build:
  `build/cpm`): sem página 0, BDOS ou BIOS do CP/M (os 64K são RAM, então
  `ld sp,0` é seguro), a execução começa em `org` (padrão 0; por exemplo
  `-b0x100` para `--org=0x100`), `OUT (0),A` / `IN A,(0)` são o console
  (`IN A,(1)` = entrada pronta), e `HALT` encerra a execução com código de
  saída = registrador L. Com `-i disco.img` uma imagem de disco crua é
  conectada: as portas `0x11`/`0x12` selecionam um setor de 512 bytes (`-j`
  conecta uma segunda imagem como drive 1: `OUT 0x15` seleciona o drive,
  `IN 0x15` = presente), `0x13` = 1 carrega o setor num buffer / 2 grava o
  buffer, `0x14` é o buffer (`INIR`/`OTIR` de 512 bytes). Fim da entrada no
  console encerra a execução. O projeto irmão `../cpm-msx` dá boot no CP/M
  2.2 dessa forma.
* **riscv64** — `-mstack` é materializado com `lui`/`addi` (uma sequência de
  64 bits para RAM acima de 2 GiB, por exemplo `0x80100000` no `virt` do
  QEMU). Não há configuração de `mhartid`, `.bss` nem traps: acrescente-a num
  stub de assembly se precisar.
* **x86_64** — sem configuração de GDT/paginação/modo; a entrada executa no
  modo em que o loader deixou a CPU (`-mstack` define `rsp`). Uma imagem crua
  serve a um loader de estágio 2 (`--target=amd64-bare`); a forma ELF
  (`-march=x86_64 -ffreestanding` sem produto bare) roda sob Linux/`qemu-user`
  para testes.

Testes: `make test-bare` (parte de `make test`).
