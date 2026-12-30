# Capítulo 9. O assembler

O `alef-as` transforma texto assembly num objeto `Obj6` (Capítulo 10). É pequeno por projeto porque tudo que é específico de arquitetura é dado na tabela de arquitetura (Capítulo 8). É usado de três maneiras: como programa independente (`alef-as -march=<arch> arquivo.s`), invocado pelo driver para entradas `.s` e para o texto produzido pelos back-ends que emitem assembly, e como biblioteca (`asmlib.c`) linkada ao compilador para codificar assembly inline.

## 9.1 Estrutura

| Arquivo | Papel |
|---|---|
| `alef-as/parse.c` | Parser de linhas: rótulos, diretivas, mnemônico e operandos num array de instruções. |
| `alef-as/encode.c` | Codificador: procura o mnemônico e as formas de operandos na tabela gerada, emite bytes e relocações, resolve rótulos em duas passadas. |
| `alef-as/asmlib.c` | A mesma maquinaria como biblioteca. |
| `<arch>.tab.h` gerado | A tabela compilada pelo `tab2c`. |

O codificador implementa os dois estilos de codificação da tabela (`bytes`, `fields`) e nada mais. O que ele sabe de um processador além da tabela é pouco: como se montam um prefixo REX e um byte ModRM, os nomes AT&T das subtrações e divisões x87 (Seção 9.2) e qual relocação do `Obj6` corresponde a cada nome de relocation da tabela.

## 9.2 Linguagem-fonte

**Instruções.** Uma por linha: `[rótulo:] [mnemônico operando, operando, …]` ou uma diretiva. Comentários começam com `;`, `#` ou `//` conforme a convenção da arquitetura. O texto-fonte é convertido para minúsculas antes da busca, então mnemônicos e nomes de registradores não distinguem maiúsculas.

Um operando de memória x86-64 é `[base]`, `[base+desl]` ou `[base+índice*escala+desl]`, com escala 1, 2, 4 ou 8 e qualquer índice menos `rsp`.

**Diretivas.** `.text`, `.data`, `.bss`, `.globl nome`, `.byte`, `.ascii`, `.zero`/`.space`/`.skip`, `.align`/`.p2align` e as diretivas GAS de que o assembly da biblioteca C precisa; comentários, rótulos locais e os prefixos que o GAS usa são aceitos. `.bss` tem seu próprio espaço de deslocamentos `Obj6Bss` e registra apenas o tamanho em memória no cabeçalho do objeto, sem bytes de payload. O linker alinha cada região BSS a uma página e a zera na imagem final. **A visibilidade de símbolo é local por padrão**: um rótulo só é exportado após `.globl`; um `main:` sem `.globl` faz o linker reportar "no `main` symbol found".

**Operandos.** Registradores, imediatos (expressões constantes), rótulos e referências de memória `[base + índice*escala + desl]` (estilo Intel, para o texto emitido pelo compilador) ou `desl(base,índice,escala)` (estilo AT&T, usado pelo assembly inline e pelos arquivos assembly da biblioteca C, junto com `%reg`, `$imm`, overrides de segmento `%fs:`, `%st(N)`, `%ah`/`%ch` e sufixos de tamanho). O byte SIB é gerado sempre que o registrador-base é `rsp`/`r12` (codificação 4), onde o ModRM sozinho não consegue expressá-lo. Saltos e chamadas indiretos, endereçamento RIP-relativo e expressões constantes no estilo GAS são suportados.

**Busca de instruções.** Todos os registros de um mnemônico são tentados na ordem da tabela; vence o primeiro cujos operandos casam — então um padrão mais específico (que exige um imediato) deve preceder um mais geral.

**x87 na sintaxe AT&T.** O fonte AT&T troca os nomes de `fsub`/`fsubr` e de `fdiv`/`fdivr` quando o destino é `st(i)`: `fsub %st,%st(1)` é o `fsubr st(1),st` da Intel. É um erro antigo do assembler original que o GNU `as` mantém e do qual os `.s` da biblioteca C dependem; o `alef-as` também o mantém, nas linhas AT&T e nas formas sem operando (`fsubrp`).

## 9.3 Duas passadas e relocações

O codificador atribui a cada rótulo um deslocamento numa primeira passada sobre o array de instruções, usando formas de tamanho fixo para desvios cujo alvo ainda não é conhecido, e codifica numa segunda passada com todos os deslocamentos de rótulos conhecidos. Uma referência a símbolo não definido no arquivo:

* num desvio ou chamada (um operando `rel8`/`rel32`) vira uma relocação do tipo declarado no registro (para x86-64 `RelPC32`, do tipo `R_X86_64_PC32`);
* num imediato que nomeia um rótulo (`mov reg64, imm64` carregando um *endereço*) sempre vira uma relocação absoluta (`RelAbs64`), **mesmo para um símbolo definido no mesmo arquivo**, porque um endereço absoluto só é conhecido depois que o linker posiciona as seções.

O placeholder de relocação escrito no fluxo de instruções é zero; esse é o contrato com o linker (Capítulo 10) e é verificado ao comparar objetos.

No estilo `fields` do RISC-V, o codificador percorre os campos do formato do registro (`walkfields()`), preenche os constantes e dá aos campos de cada operando os seus bits do valor. Um rótulo do arquivo, como destino de um desvio, é uma distância; qualquer outro símbolo é 0 mais a relocação que o registro nomeia, e a segunda instrução de um par `auipc` tem a que `next=` diz (Seção 8.6).

## 9.4 Imediatos espalhados

O RISC-V espalha os bits de um imediato pela palavra da instrução num padrão próprio de cada formato. A tabela o descreve, na notação do manual (Seção 8.8.2): um desvio tem `imm[12|10:5]` no alto da palavra e `imm[4:1|11]` perto do fim; `jal` tem `imm[20|10:1|11|19:12]`. `isa_field_bits()` (`isa/roles.c`) junta os bits de um campo.

O linker corrige os mesmos bits quando resolve uma relocação, com as funções de `objfmt/riscv_reloc.h`, já que não lê as tabelas. O teste de unidade `test_isa_fields` confere que os dois põem todo valor de todo formato no mesmo lugar.

## 9.5 Armadilhas de correção contra as quais o assembler se defende

São propriedades que a implementação impõe, cada uma aprendida com um defeito real.

* **Faixas de imediatos.** Um papel como `imm32` só deve casar um imediato se o valor *cabe em 32 bits* — a união das faixas com e sem sinal de 32 bits. Uma versão inicial casava qualquer imediato; como `mov reg64,imm32` precede `mov reg64,imm64` na tabela, uma constante de 64 bits tomava a forma de 32 bits e era truncada e estendida com sinal (virava −1). A mesma verificação vale para todo papel mais estreito que 64 bits.
* **Larguras de registradores.** Um sufixo de papel (`reg32`, `reg8`) deve ser verificado contra a *largura declarada* do operando registrador, não apenas contra "é um registrador"; senão `al` satisfaz `reg32` e toda instrução de 8 e 16 bits é codificada errado.
* **REX para registradores de byte.** Todo registro `reg8` deve forçar um prefixo REX (token `REX8`), pois as codificações 4–7 significam `SPL/BPL/SIL/DIL` somente quando há algum byte REX.
* **Leitura de números.** Um literal é lido como *magnitude* em aritmética sem sinal (faixa 0…2⁶⁴−1) e negado em aritmética sem sinal antes do cast final; ler primeiro um `long` positivo satura em `LONG_MAX` e transforma `−9223372036854775808` em `−9223372036854775807`.
* **Capacidade.** O array de instruções deve comportar a maior unidade de tradução realista (2¹⁸ instruções).
* **Bases de endereçamento.** Operandos de memória devem ser codificáveis com registrador-base arbitrário; uma base `rbp` fixada no código já corrompeu o frame pointer sempre que uma desreferência de ponteiro tinha deslocamento zero.

## 9.6 Verificação

O assembler é testado por programas assembly escritos à mão que montam, linkam, executam e têm o código de saída conferido (dados com `.data`/`.byte`/`.ascii`, endereçamento SIB via `rsp` e `r12`, `lea` com endereçamento RIP-relativo seguido de chamada indireta, referências entre seções), por codificações conferidas contra a especificação da ISA, pelo conjunto completo dos 30 arquivos assembly x86-64 da biblioteca C (todos montam) e pelas suítes ponta a ponta do Capítulo 14. Para RISC-V, pequenos programas exercitando instruções dos tipos I, R e B nos dois sentidos de desvio, chamadas (`jal`/`jalr`) e saltos incondicionais rodam sob `qemu-riscv64` e devolvem códigos de saída deliberadamente não triviais (42, 7), para que um defeito de "instrução toda zero" não passe por acaso; `addi a0,zero,5` codifica como `13 05 50 00`, `add a0,a0,a0` como `33 05 a5 00`, batendo com as codificações de referência. Programas Z80 cobrem prefixos CB/ED, deslocamentos IX/IY e os opcodes não documentados.
