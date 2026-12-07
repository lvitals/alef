# Estado do projeto e roadmap

Esta página é a resposta única e atual para *"o que funciona, o que falta e o
que vem a seguir?"*. Ela descreve capacidades, não a história de como foram
construídas; para como cada parte funciona, leia o [livro](book/README.md).

*Última revisão: dezembro de 2026.*

## 1. Como o projeto trabalha

Quatro regras de engenharia governam todo o trabalho na toolchain. Vale
conhecê-las antes de ler o estado, porque explicam a sua ordem:

1. **Correção → cobertura → infraestrutura → otimização → novos alvos.** O
   trabalho é feito nessa ordem. Um bug de geração de código achado em
   qualquer passo volta imediatamente para o topo da fila.
2. **Todo bug fecha com um teste de regressão** que o reproduz (em
   `tests/`), e um item só é marcado como feito quando o que ele afirma é
   inteiramente verdade.
3. **Portão permanente.** Depois de cada passo relevante: `make test` (que
   inclui as suítes da família Z80 e do RISC-V), e `make test-selfhost`
   quando o gerador de código muda (o compilador auto-hospedado é o maior
   programa que o back-end amd64 compila).
4. **Falhar alto, nunca gerar código errado.** Uma construção não suportada
   é um erro de compilação com mensagem, nunca uma saída silenciosamente
   errada.

## 2. O que funciona hoje

| Área | Estado | Testes |
|---|---|---|
| **Linguagem Alef** | Toda produção da gramática do manual de referência compila e executa pelos dois back-ends (C99 e nativo). Concorrência (`proc`, `task`, `chan`, `alt`, `par`), blocos guardados, `become`, `rescue`/`raise`/`check`, ADTs polimórficos e parametrizados, tuplas. | `samples/` (31 programas), `tests/syntax/`, `tests/conc/`, `tests/stress/` |
| **Front-end C99** | Programas C reais e os headers reais de glibc e musl; seleção por `-std=`; `_Generic`, VLAs, inicializadores designados, `_Complex`, as extensões GNU que código real usa (expressões-comando, `typeof`, atributos, assembly inline). | `test-c99`, `test-alef-libc`, `test-libposix` |
| **Middle-end** | Todo back-end nativo gera código só a partir da Alef IR; redução, verificador, testes dourados. | `make test-ir`, `make test-architecture` |
| **Back-end amd64** | ABI System V completa (agregados, variádicas, `long double` x87, bitfields), tabelas de saltos, liveness e spilling, locais em registradores preservados; PIC/PIE/`-shared`; auto-hospedagem. | mais de 160 programas nativos, `test-selfhost`, `test-pipeline-parity` |
| **Back-end RISC-V 64** | Linux e bare metal; `-fPIC`/`-fPIE`/`-static-pie`. | suíte nativa sob `qemu-riscv64` |
| **Família Z80** | Seis processadores (8080, Z80, Z180, eZ80 em modo Z80, R800, Z280), cada um uma arquitetura própria com tabela, suporte no assembler, modo do emulador, back-end, runtime e testes ponta a ponta, em CP/M e bare metal. | `make test-cpus`, `test-z80-native`, `test-bare` |
| **Assembler e linker** | `alef-as` dirigido por tabelas; `alef-ld` com arquivos `.a` (seleção preguiçosa e transitiva), `.init_array`/`.fini_array`, executáveis ELF64 (estáticos, dinâmicos, PIE), objetos compartilhados, *entrada* de objetos ELF, imagens cruas com mapas de memória. | `test-asm`, `test-link`, `test-object`, `test-elf-input` |
| **`alef/libc`** | Biblioteca C99 com a musl como referência de projeto, agnóstica de arquitetura e de SO, para modelos de dados de 8/16/32/64 bits; `libposix.a` para Unix; `libm` conferida contra valores de referência. | `test-alef-libc`, `test-libm`, `test-libposix`, `test-libc-asm` |
| **Driver como `cc`** | O `alefc` substitui o `gcc` em builds com Makefile, autotools e CMake só por variáveis de ambiente. | `test-driver` |
| **Sanitizer** | `-fsanitize=undefined` com relatórios compatíveis com o clang e a ABI comum `__ubsan_handle_*`. | `test-driver` |
| **Endurecimento para produção** | Estresse do runtime com ThreadSanitizer; fuzzing diferencial contra o `gcc`; *soak* de horas de um servidor real; testes unitários por arquivo do front-end. | `test-tsan`, `test-fuzz`, `soak`, `test-units` |
| **Empacotamento** | Builds por produto (`ALEF_TARGETS`), instalação filtrada, manifesto instalado, portões de tamanho. | `test-target-matrix`, `test-install-filter`, `test-size-gates` |

## 3. Trabalho em aberto sobre o que já existe

Estes itens melhoram alvos que já funcionam; nenhum bloqueia a correção do
que existe.

**Otimização** (só onde a medição justificar)
- Peephole, CSE, eliminação de código morto e *inlining* no amd64; análise
  global de CFG e portões contínuos de tamanho.
- Família Z80: argumentos em registradores, funções-folha sem quadro,
  aritmética de 8 bits direto em `A`, laços de contagem com `DJNZ`,
  `IY`/`EXX` no código gerado (espera alocação de registradores); a
  diferença de densidade restante em relação ao SDCC.
- Opcional: omitir `mov $0,%al` antes de chamadas a funções não variádicas.

**Atomics de C11** (`<stdatomic.h>` funciona com semântica `seq_cst` para
inteiros e ponteiros de 1/2/4/8 bytes)
- semântica real de `memory_order` até `__alef_atomic_*`, CAS `weak`/`strong`
  e ordens de sucesso/falha, `atomic_signal_fence`;
- `*=`, `/=`, `%=`, `<<=`, `>>=` sobre atômicos (laço de CAS);
- fallback por lock para objetos que não são lock-free; `ATOMIC_*_LOCK_FREE`
  correto por alvo;
- redução para AMO/LR-SC no RISC-V e um modelo de atomicidade para o Z80.

**Confiança para produção**
- campanhas mais longas de fuzzing diferencial e um gerador mais rico (ponto flutuante, aritmética de
  ponteiros, tuplas, agregados em chamadas, canais);
- execuções de *soak* medidas em dias nos dois back-ends;
- levar acima de 80% de cobertura de linhas os arquivos do front-end abaixo
  disso (`init.c`, `main.c`, `pack.c`, `type2.c`).

**Cantos da ABI amd64**
- mais de 8 parâmetros de ponto flutuante junto com conversões `uint64` →
  x87; agregados com `long double` ≤ 16 bytes e retorno de
  `_Complex long double` em `st0:st1`.

**Família Z80**
- Z280: cargas de 8 bits com os modos de endereçamento estendidos (o manual
  dá os modos, mas não os bytes);
- sintaxe Zilog ainda ausente no assembler: `in f,(c)`, `out (c),0`, `$`;
  `.rept`/`.org` com valor adiado;
- assembly inline com operandos de 32 bits;
- preempção no bare metal (exige uma placa que declare seu temporizador);
- ponto flutuante de `printf`/`strtod` no 8080;
- depuração: variáveis e tipos no DWARF, tabelas de linhas de funções de
  headers, o desenrolador Z80 no `gdb`.

**Linker e objetos**
- link dinâmico RISC-V (PLT/GOT e relocações dinâmicas `R_RISCV_*`) —
  pré-requisito para PIE RISC-V com intérprete e `.so`;
- política formal para intervalos de alias sobrepostos na `.symtab`;
  `.data.rel.ro`.

**Biblioteca C**
- um build RISC-V da `alef/libc` (o modelo de dados e as convenções de
  chamada de sistema do Linux já estão descritos em `libc/config/riscv64.mk`
  e `libc/arch/riscv64/`); veja a Seção 12.9 do livro.

**Limitações conhecidas e deliberadas** estão listadas no Capítulo 15 do
livro.

## 4. Trabalhos futuros

Planejados, não iniciados. Cada um vira um documento de design em
`docs/*/design/` quando o trabalho começar.

- **eZ80 em modo ADL** — uma arquitetura e ABI de 24 bits separadas (espaço
  linear de 16 MB, sufixos `.SIS`/`.LIL`, relocações de 24 bits no Obj6 e no
  linker, pontes explícitas de chamada Z80↔ADL). Fonte normativa: Zilog
  UM0077.
- **RISC-V 32 (ILP32) e i386** — os modelos de dados (`ALEF_DM_ILP32`,
  `ALEF_DM_I386`), ELF32 no assembler e no linker, `riscv32.tab` e
  `i386.tab`, dois seletores novos (inteiros de 64 bits em pares de
  registradores; cdecl no i386), runtimes e libc, testes sob
  `qemu-riscv32`/`qemu-i386`.
- **Compilar o kernel Linux** (`tinyconfig`, amd64, boot no QEMU), em três
  passos de integração: `alefc` + `as`/`ld` do GNU, depois `alef-as`, depois
  `alef-ld`. Exige o restante do GNU C (expressões-comando, `asm goto`,
  modelo de código do kernel `-mcmodel=kernel`, `-mno-red-zone`, o
  subconjunto de linker script do `vmlinux.lds`).
- **Um back-end novo** (um entre aarch64, i386 e 6502) e, depois, uma decisão
  empírica sobre se uma IR de máquina genérica/legalizador compensa.
- **Infraestrutura de alvos** só quando algo a consumir: variantes de
  `-mabi`, `.REDZONE` e `.WORDSIZE` nas tabelas, aliases de registradores.

## 5. Não-objetivos permanentes

- os geradores de código originais do Plan 9 (`8`, `k`, `q`, `v`) — só
  material de leitura;
- o depurador Acid (use `gdb`/`lldb`);
- Windows (exigiria substituir a camada de runtime POSIX);
- as bibliotecas gráfica e de autenticação do Plan 9 (`libg`, `libframe`,
  `libauth`);
- meson como sistema de build de programas compilados com o `alefc` (ele só
  aceita compiladores que reconhece; suportá-lo exigiria que o `alefc` se
  passasse pelo `gcc`);
- AddressSanitizer, ThreadSanitizer, MemorySanitizer para programas do
  *usuário* (outros runtimes, com memória-sombra; recusados com mensagem
  clara);
- CI hospedada: a validação é local (`make test`), por decisão.
