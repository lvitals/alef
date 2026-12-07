# CPUs da família Z80 no Alef

Referência dos seis processadores da família. Para cada CPU: o que ela
acrescenta ao processador de que descende, o que a toolchain usa disso hoje,
como o emulador `tools/cpm` se comporta nela e quais recursos ela oferece (ou
não) às bibliotecas `libalef` e `libc`.

Cada CPU é uma arquitetura própria no Alef: `isa/tables/<cpu>.tab`,
`alef-cc/backend/<cpu>/`, produtos `<cpu>-cpm` e `<cpu>-bare`,
`-march=<cpu>`. Tabela e back-end herdam do processador de que a CPU
descende: 8080 ← Z80 ← {Z180 ← eZ80, R800, Z280}.

```text
8080.tab   Intel 8080 (raiz: cabeçalho, registradores, relocações)
 └ z80.tab    Zilog Z80
    ├ z180.tab   Zilog Z180 / HD64180
    │  └ ez80.tab   Zilog eZ80 (modo Z80)
    ├ r800.tab   ASCII R800
    └ z280.tab   Zilog Z280
```

Cada tabela gerada contém exatamente as instruções que seu processador
executa (as herdadas que ele roda, nenhuma que não roda): 8080 = 89,
Z80 = 262, Z180 = 225, eZ80 = 308, R800 = 215, Z280 = 221 registros.

Fontes (ver [manuais externos](../../reference/external-manuals.md) e a pasta
[reference](../../reference/README.md)):

| CPU | Fonte | Observação |
|-----|-------|------------|
| Intel 8080 | Zilog UM0080 (o subconjunto 8080 do Z80) | mnemônicos Intel conferidos com o `n80` (`.8080`) |
| Zilog Z80 | Zilog UM0080 (*Z80 CPU User Manual*) | documenta só as instruções oficiais |
| Zilog Z180 | Zilog UM0050 (*Z8018x Family MPU User Manual*) | |
| Zilog eZ80 | Zilog UM0077 (*eZ80 CPU User Manual*) | modos Z80 e ADL |
| ASCII R800 | [notas técnicas do R800](../../reference/r800-technical-notes.md) | resumo do manual preliminar e do MSX Wiki |
| Zilog Z280 | [manual técnico do Z280](../../reference/z280-technical-manual/README.md) | o Apêndice E lista instruções e modos de endereçamento |

## Intel 8080

- **Conjunto:** a base da família. Registradores A, B, C, D, E, H, L e
  os pares BC, DE, HL, SP, PSW. Sem registrador de índice, sem saltos
  relativos, sem os prefixos `CB`/`DD`/`ED`/`FD`, sem registradores
  alternativos.
- **Flags:** F é `S Z 0 AC 0 P 1 CY`. Não há `N`, P/V é sempre paridade,
  e `AC` depois de uma subtração é "sem empréstimo".
- **Backend (`backend/8080/`):** como não há `IX`, o ponteiro de quadro
  fica em memória (`__z80_fp`) e cada função o salva na pilha. Os laços
  usam `DEC B`/`JP NZ`; cópia, subtração e comparação de 16 bits e
  deslocamentos são feitos byte a byte. Este diretório também guarda o
  *seletor da família* sobre o qual os outros cinco back-ends são
  construídos, a promoção de slots, o peephole e o *outliner* (código
  compartilhado por chamadas quando se otimiza para tamanho).
- **Runtime:** multiplicação, divisão e ponto flutuante em software, bit
  a bit (lento: uma conta de 64 bits custa milhares de instruções).
- **Emulador (`-m 8080`):** modo estrito, que para em qualquer opcode
  exclusivo do Z80, com as flags do 8080.

## Zilog Z80 (UM0080)

- **Acrescenta ao 8080:**
  - registradores `IX`/`IY` com modo indexado `(IX+d)`/`(IY+d)`;
    registradores alternativos (`EX AF,AF'`, `EXX`);
  - saltos relativos `JR`/`JR cc`/`DJNZ`;
  - página `CB`: `BIT`/`SET`/`RES`, rotações e deslocamentos de qualquer
    registrador ou `(HL)`/`(IX+d)`;
  - página `ED`: `ADC`/`SBC HL,rr`, `NEG`, `LD rr,(nn)` para qualquer
    par, `IN r,(C)`/`OUT (C),r`, `IM 0/1/2`, `RETI`/`RETN`, `RLD`/`RRD`,
    `LD A,I`/`LD A,R`;
  - blocos: `LDI`/`LDIR`/`LDD`/`LDDR`, `CPI`/`CPIR`/`CPD`/`CPDR`,
    `INI`/`INIR`/`IND`/`INDR`, `OUTI`/`OTIR`/`OUTD`/`OTDR`.
- **Não documentado (fora do UM0080):** `IXH`/`IXL`/`IYH`/`IYL` (classe
  `z80ix8` na tabela), `SLL`, as cópias `DD CB`, `IN (C)`/`OUT (C),0` e
  os aliases de `NEG`/`RETN`/`IM` na página `ED` (classe `z80u`).
- **Back-end (`backend/z80/`), o que usa hoje:** `IX` como ponteiro de
  quadro com operandos `(ix+d)`, `LDIR`, `DJNZ`, `SBC HL,DE`,
  `BIT`/`SET`/`RES` e os deslocamentos da página `CB`. Os saltos são
  escritos longos (`JP`); o assembler encurta para `JR` os que estão ao
  alcance (`.RELAX` em `z80.tab`). O `memchr` e o `strlen` da libc usam
  `CPIR`.
- **Ainda não usa** (oportunidades de otimização): `ADC HL`, `EX`/`EXX`,
  `LDDR` e `IY` no código gerado (esperam alocação de registradores no
  seletor da família).
- **Emulador (`-m z80`):** executa o documentado e o não documentado.

## Zilog Z180 / HD64180 (um0050)

- **Acrescenta ao Z80** (seção "Instruction Set" do manual):
  - `MLT ww`: multiplicação sem sinal 8×8 → 16 de `BC`, `DE`, `HL` ou
    `SP`;
  - `TST g`, `TST m`, `TST (HL)`: AND não destrutivo com A, só flags;
  - `TSTIO m`: AND não destrutivo de uma porta;
  - `IN0 g,(m)` e `OUT0 (m),g`: E/S na página 0 de portas;
  - `OTIM`, `OTIMR`, `OTDM`, `OTDMR`: saída em bloco com `C` contando
    junto com `HL`;
  - `SLP`: modo SLEEP.
- **No chip** (não é ISA, mas importa para o sistema): MMU com espaço de
  1 MB, dois canais de DMA, ASCI/CSIO, temporizadores.
- **Undefined op code TRAP:** todo opcode indefinido dispara TRAP (bit
  `TRAP` do registrador ITC, 34H). Isso inclui `IXH`/`IXL`, `SLL`, as
  cópias `DD CB` e os `ED` que o Z80 não documenta.
- **Backend (`backend/z180/`):** `MLT` nas multiplicações de 8 bits (uma)
  e de 16 bits (três, por produtos parciais). `TST` é candidata a
  peephole; E/S e `SLP` são do assembler e do runtime de sistema, não
  do gerador de código.
- **Runtime:** a multiplicação de 64 bits é por produtos parciais
  16×16→32, cada um feito de quatro `MLT`
  (`runtime/bare/z180/rtsoft_mul.s`).
- **Emulador (`-m z180`):** executa as instruções acima e para (TRAP)
  em qualquer opcode indefinido do Z180.

## Zilog eZ80 (UM0077)

- **Dois modos:**
  - **Z80** (ADL=0): endereços de 16 bits dentro de um banco de 64 KB
    (`MBASE`);
  - **ADL** (ADL=1): registradores multibyte, `SP` e `PC` de 24 bits,
    espaço linear de 16 MB.

  O Alef implementa o modo Z80. O ADL é outro modelo de dados e terá
  arquitetura e ABI próprias (ver
  [estado do projeto](../project-status.md#4-trabalhos-futuros)).
- **Acrescenta ao Z180** (no modo Z80):
  - `LEA rr,IX/IY+d`, `PEA IX/IY+d`;
  - cargas de 16 bits `LD rr,(HL)`/`LD (HL),rr` e `LD rr,(IX/IY+d)`/
    `LD (IX/IY+d),rr`;
  - `LD I,HL`/`LD HL,I` (I de 16 bits; `LD HL,I` altera S e Z);
  - `STMIX`/`RSMIX`;
  - blocos `INI2`…`OTD2R` e `INIRX`/`INDRX`/`OTIRX`/`OTDRX`;
  - `IXH`/`IXL`/`IYH`/`IYL` como instruções documentadas.

  Vale também o que vem do Z180 (`MLT`, `TST`, `TSTIO`, `IN0`/`OUT0`,
  `OTIM`…, `SLP`).
- **Cuidados:**
  - `LD A,MB` e `LD MB,A` só têm efeito em ADL; no modo Z80 são NOPs de
    dois ciclos.
  - Os bytes `40`/`49`/`52`/`5B` são os sufixos `.SIS`/`.LIS`/`.SIL`/
    `.LIL`, não `LD B,B`/`C,C`/`D,D`/`E,E`.
  - Toda instrução ilegal dispara um trap (equivale a `RST 0`).
- **Backend (`backend/ez80/`):** herda o do Z180 e acrescenta
  `LEA HL,IX+d` para endereços no quadro, `LD HL/DE,(IX+d)` e
  `LD (IX+d),HL` para locais de 16 bits, e `PEA IX+d` para passar o
  endereço de um local.
- **Runtime:** herda o do Z180 (`MLT`).
- **Emulador (`-m ez80`):** executa o modo Z80 e para em qualquer
  instrução ilegal.

## ASCII R800

- **Acrescenta ao Z80:**
  - `MULUB A,r`: 8×8 sem sinal → `HL`, 14 ciclos;
  - `MULUW HL,rr`: 16×16 sem sinal → `DE:HL`, 36 ciclos.

  Flags das duas: S e P/V zerados, Z se o produto é zero, C se passa de
  8/16 bits, H e N preservados.
- **Formas garantidas:** a lista do MSX Wiki tem 11 codificações
  (`MULUB A,A/B/C/D/E/H/L`, `MULUW HL,BC/DE/HL/SP`). O datasheet marca
  em vermelho as que não são garantidas, mas o destaque se perdeu na
  transcrição. O Alef usa só
  `MULUB A,B/C/D/E` e `MULUW HL,BC/SP`; as outras cinco (`MULUB
  A,H/L/A`, `MULUW HL,DE/HL`) ficam fora da tabela e o assembler as
  recusa.
  - **Proveniência a confirmar:** essa divisão vem da página original
    do MSX Wiki como lembrada, não de um documento deste repositório. Deve
    ser conferida com o datasheet ou com teste em hardware antes de
    tratá-la como certa. Se alguma das cinco se mostrar garantida, ela
    entra na `r800.tab` com a sua codificação, que já é conhecida.
- **Compatibilidade com o Z80:**
  - `IXH`/`IXL`/`IYH`/`IYL` são oficiais;
  - `SLL` (`CB 30`) se comporta como `SLA`;
  - os bits de flag não documentados diferem.
- **No chip:** ALU de 16 bits, mapper com endereço físico de 24 bits
  (16 MB), DMA de dois canais. É hardware da plataforma MSX turbo R; os
  ponteiros do Alef continuam de 16 bits.
- **Backend (`backend/r800/`):** `MULUB A,B` na multiplicação de 8 bits
  e `MULUW HL,BC` na de 16 bits. Não há divisão em hardware.
- **Runtime:** a multiplicação de 64 bits é por produtos parciais com
  `MULUW HL,BC`.
- **Emulador (`-m r800`):** executa `MULUB`/`MULUW` com as flags acima;
  `SLL` age como `SLA`. Não modela os bits 3 e 5 de F do R800 (que
  diferem dos do Z80, sem descrição na fonte), o modo FAST de E/S em
  bloco, nem mapper e DMA.

## Zilog Z280 (Manual Técnico, Apêndice E)

- **Acrescenta ao Z80 instruções novas:**
  - 8 bits: `MULT`/`MULTU [A,]src`, `DIV`/`DIVU [HL,]src`, `EXTS A`,
    `EX A,src`, `EX H,L`, `TSET` (no lugar do `SLL`);
  - 16 bits: `MULTW`/`MULTUW`, `DIVW`/`DIVUW [DEHL,]src`, `ADDW`,
    `SUBW`, `CPW`, `INCW`, `DECW`, `EXTS HL`, `NEG HL`, `LDW`, `LDA`,
    `ADD HL/IX/IY,A`;
  - E/S de 16 bits: `INW`, `OUTW`, `INIW`…`OTDRW`, `TSTI (C)`;
  - controle: `JAF`, `JAR`, `SC nn`, `DI`/`EI mask`, `IM 3`, `LDCTL`,
    `LDUD`/`LDUP`, `PCACHE`, `RETIL`, instruções de EPU.
- **Acrescenta modos de endereçamento:** na maioria das instruções de
  8 bits, além de R (registrador) e IR (`(HL)`):
  - RX (`IXH`… oficiais);
  - IM (imediato), DA (direto `(nn)`);
  - X (`(IX/IY+dddd)`, deslocamento de 16 bits);
  - SX (`(SP+dddd)`), RA/SR (relativo ao PC);
  - BX (base+índice: `(HL+IX)`, `(HL+IY)`, `(IX+IY)`).

  Exceção: `DIV`/`DIVU` não têm o modo IR. É o maior ganho potencial
  para o gerador de código, porque os locais do quadro podem ser
  acessados por `(SP+dddd)` sem um registrador de quadro.
- **Sistema:** modos usuário/sistema, MMU (16 MB), cache, interrupções
  modo 3, trap de divisão.
- **No Alef hoje:**
  - **Assembler:** `MULT`/`MULTU`/`MULTW`/`MULTUW`, `DIV`/`DIVU` (sem
    `(HL)`), `DIVW`/`DIVUW`, as formas imediatas de 16 bits,
    `ADDW`/`SUBW`/`CPW` (registrador, imediato, `(nn)`), `INCW`/`DECW`,
    `EXTS`, `NEG HL`, `LDW` por `(HL)` e `(SP+dddd)`, `LDA` de
    `(SP+dddd)` e `(IX+dddd)`.
  - **Falta:** os demais modos de endereçamento nas instruções de 8 bits
    (o Apêndice E dá os modos mas não os bytes, e o `n80` é incoerente
    neles) e as instruções de sistema.
- **Backend (`backend/z280/`):** `MULTUW` na multiplicação de 16 bits,
  `DIVW`/`DIVUW` na divisão e no resto.
- **Runtime:** multiplicação de 64 bits com `MULTUW`; divisão de 64 bits
  por `DIVUW` quando o divisor cabe em 16 bits.
- **Emulador (`-m z280`):** executa o que o assembler monta; divisão por
  zero para com erro (o trap de divisão do Z280).

## Recursos para a libalef e a libc

A `libalef` (concorrência: `proc`, `task`, `chan`, `alt`, `par`) e a
`libc` têm de compilar para qualquer arquitetura, mas nem toda CPU tem
os recursos que uma implementação direta usaria. A regra é: **a
biblioteca descreve o que precisa como capacidades, e cada CPU (e cada
plataforma) diz o que oferece.** Quando um recurso falta:

- se existe alternativa mais lenta, ela é a implementação daquela CPU
  (software no lugar do hardware);
- se não existe, o recurso fica indisponível naquele alvo, com erro
  claro na compilação ou no link, nunca com código errado.

| Recurso | 8080 | Z80 | Z180 | eZ80 (Z80) | R800 | Z280 |
|---------|------|-----|------|------------|------|------|
| Ponteiro de quadro em registrador | não (`__z80_fp`) | `IX` | `IX` | `IX` | `IX` | `IX` (e `(SP+dddd)`) |
| Troca de contexto (salvar SP + quadro) | sim | sim | sim | sim | sim | sim |
| Seção crítica por `DI`/`EI` | sim | sim | sim | sim | sim | sim (com máscara) |
| Test-and-set atômico | não | não | não | não | não | `TSET` |
| Multiplicação em hardware | não | não | `MLT` 8×8 | `MLT` 8×8 | `MULUB`/`MULUW` | 8 e 16 bits |
| Divisão em hardware | não | não | não | não | não | 8 e 16 bits |
| Ponto flutuante | software | software | software | software | software | software (EPU externa opcional) |
| Espaço de endereço do programa | 64 KB | 64 KB | 64 KB (MMU: 1 MB físico) | 64 KB (ADL: 16 MB) | 64 KB (mapper: 16 MB) | 64 KB (MMU: 16 MB) |
| Modo usuário/sistema | não | não | não | não | não | sim |
| Trap de opcode indefinido | não | não | sim | sim | não | não |

Consequências para as bibliotecas:

- **Concorrência (`libalef`):** a troca de contexto cooperativa (salvar
  `SP` e o ponteiro de quadro, que é tudo o que uma função preserva) é
  possível nas seis CPUs. A `libalef` portável de `runtime/alef/`
  implementa `proc`, `task`, `chan`, `alt` e `par` como corrotinas, com o
  código de contexto por CPU em `runtime/alef/z80/` e
  `runtime/alef/8080/`; os testes de concorrência (`tests/conc/`) rodam
  sob CP/M em todos os processadores da família. A exclusão mútua é por
  `DI`/`EI` (em todas) ou por `TSET` (no Z280). Preempção depende de
  interrupção de temporizador, que é da plataforma (CP/M, placa bare), não
  da CPU; no bare metal ela espera uma placa que declare seu temporizador
  e vetor.
- **Aritmética (`libc`/`rtsoft`):** cada CPU troca os
  membros do runtime que o seu hardware acelera
  (`runtime/bare/<cpu>/*.s`) e herda os demais.
- **Memória:** o espaço de 64 KB vale para todas no modelo de dados
  atual. MMU, mapper ou ADL só entram por ABI explícita (outra
  arquitetura ou uma interface de bancos no runtime), nunca de forma
  implícita.
- **Ponto flutuante:** `double` funciona por software nas seis.
