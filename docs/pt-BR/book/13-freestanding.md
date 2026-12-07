# Capítulo 13. Execução freestanding e bare metal

O `alefc` consegue compilar programas para x86_64, riscv64 e z80 que assumem **nenhum sistema operacional e nenhum runtime implícito**: sem libc do host, sem `libalefrt`, sem loader dinâmico, sem CP/M. Só o código fornecido (e qualquer biblioteca nomeada, como o perfil bare da `alef/libc`) é linkado.

```
alefc -march=<arch> -ffreestanding [-mstack=ADDR] [--format=bin [--org=ADDR]] -o saida main.l [mais.l|.s|.o ...]
alefc --target=<arch>-unknown-none  ...        # o mesmo ("-elf" também funciona)
```

## 13.1 Opções

| Opção | Significado |
|---|---|
| `-ffreestanding` | Bare metal: a geração de código assume nenhum SO (13.2) e o link é estático, sem bibliotecas implícitas. Implícito num `--target` cujo campo de SO seja `none` ou `elf` (p. ex. `--target=z80-unknown-none`) e por `-mabi=bare`. |
| `-nostdlib` | Só a metade do link: sem bibliotecas de runtime implícitas (`libcpm-z80.a`). |
| `-mstack=ADDR` | Ponteiro de pilha inicial definido pelo código de entrada (`main`). Sem ele, x86_64/riscv64 mantêm o que o loader deixou; z80 usa `ld sp,0` (topo da RAM). |
| `--format=bin` | Imagem crua (código, depois dados) em vez de ELF. Sempre o padrão para z80. |
| `--org=ADDR` | Endereço de carga de uma imagem crua. O z80 bare tem padrão `0` (vetor de reset); o CP/M mantém `0x100`. |

(A linha de uso do driver também lista `-6`, `-c`, `-static`, `-fstaticlibc`, `-e entrada`, `-march/-mcpu/-mabi`, `--target=triple`, `-g`, `-g0`, `-s`, `-I dir`, `-D def`. `--target=<arch>-<vendor>-<os>-<abi>` segue a convenção de triplas do LLVM/GCC e é apenas uma grafia alternativa de `-march/-mcpu/-mabi`: os campos vendor e SO são lidos e — exceto que `none`/`elf` implicam `-ffreestanding` — descartados; o campo ABI é opcional, como em triplas do tipo `riscv64-unknown-elf`. `-g` é padrão e `-g0` desliga o DWARF; `-s` remove símbolos.)

## 13.2 O que muda com `-ffreestanding`

- **`main` é o ponto de entrada** e não há para onde retornar. Cair no fim de `main` estaciona a CPU num laço (z80: `halt`; riscv64/x86_64: um salto para si mesmo).
- **`exit()` é uma função comum.** A syscall `exit` do Linux (x86_64, riscv64) e a convenção de código de saída do CP/M (z80) deixam de ser geradas; forneça a sua se a chamar.
- **Imagens cruas começam no primeiro byte.** O objeto que define `main` começa com um salto para ela (`jp main`, `jal zero,main`, `jmp main`), então esse arquivo deve vir primeiro na linha de comando. Saídas ELF usam `main` como `e_entry`.
- **Sem `print`/`sprint`/…** e sem implementações de `<alef.h>`: elas vivem nos runtimes específicos de SO. O z80 ainda linka `rtsoft-z80.a` (a aritmética soft long/float do próprio compilador, incluída só quando usada).
- Console, saída e acesso a dispositivos ficam a cargo do programador, tipicamente em algumas linhas de assembly (entradas `.s` são montadas com o `alef-as`), p. ex. um stub `bare_exit` — ver `tests/bare/`.

## 13.3 Notas por arquitetura

- **z80** — a imagem começa com `ld sp,<pilha>` / `jp main`. Execute no modo bare do emulador, `tools/cpm/cpm -b[org] imagem.bin`: sem página 0, BDOS ou BIOS do CP/M (os 64K são todos RAM, então `ld sp,0` é seguro); a execução começa em `org` (padrão 0; p. ex. `-b0x100` para `--org=0x100`); `OUT (0),A` / `IN A,(0)` são o console (`IN A,(1)` = entrada pronta); `HALT` encerra a execução com código de saída = registrador L. Com `-i disco.img` uma imagem de disco crua é anexada: as portas `0x11`/`0x12` selecionam um setor de 512 bytes (`-j` anexa uma segunda imagem como drive 1: `OUT 0x15` seleciona o drive, `IN 0x15` = presente); a porta `0x13` = 1 carrega o setor num buffer, = 2 grava o buffer; `0x14` é o buffer (`INIR`/`OTIR` de 512 bytes). Fim da entrada no console encerra a execução. `../cpm-msx` inicializa o CP/M 2.2 dessa forma.
- **riscv64** — `-mstack` é materializado com `lui`/`addi` (uma sequência de 64 bits para RAM acima de 2 GiB, p. ex. `0x80100000` no QEMU `virt`). Nenhuma configuração de `mhartid`, `.bss` ou trap é feita: adicione-a num stub de assembly se precisar.
- **x86_64** — sem configuração de GDT/paginação/modo; a entrada roda no modo em que o loader deixou a CPU (`-mstack` define `rsp`). Uma imagem crua serve a um loader de estágio 2; a forma ELF roda sob Linux/`qemu-user` para testes.

Testes: `make test-bare` (parte de `make test`).

## 13.4 Notas de projeto

* **O que "freestanding" significa aqui.** A geração de código do compilador assume nenhum sistema operacional (entrada, saída e ausência de serviços de runtime como em 13.2), o link é estático sem bibliotecas implícitas, e a biblioteca C usada é o perfil bare da `alef/libc` (Capítulo 12), cujo núcleo portável só precisa do que a camada de plataforma do próprio programa fornece. Um programa bare que queira `printf` linka a biblioteca C e fornece os poucos hooks (saída de console, término, heap) que o perfil bare deixa para a placa ou a aplicação.
* **Três maneiras de encerrar um programa** são fornecidas pelos perfis: um laço ou `halt` (bare), a convenção de código de saída do CP/M (perfil `cpm`) e a chamada de sistema `exit` do Linux (perfil `unix`); a escolha é decisão da camada de plataforma e nunca aparece na biblioteca portável.
* **Verificação.** Os testes bare constroem uma imagem no endereço zero e uma imagem CP/M em `0x100` para o Z80 e conferem saída de console e código de saída no emulador; RISC-V e x86-64 produzem executáveis estáticos e imagens cruas que rodam sob emulação de modo usuário ou como ELF sob Linux. Um programa C99 linkado apenas com a `libc.a` do alvo e o runtime bare é exercitado pelo teste da biblioteca que monta o sysroot. O emulador Z80 pode ainda anexar imagens de disco cruas (portas `0x11`–`0x15`), o que basta para inicializar o CP/M 2.2 a partir de uma imagem de disco num Z80 bare.
