# Parte IV — Montagem, objetos e linkagem

# Capítulo 8. Tabelas de descrição de arquitetura (`.tab`)

O compilador de tabelas é `tools/tab2c/`; as tabelas são consumidas por `alef-as`, `alef-ld` e pela camada de alvo do compilador (`isa/isa_target.[ch]`).

## 8.1 Por que um arquivo de tabela

O trabalho do assembler é mecânico: dado um mnemônico e um conjunto de operandos, achar a única regra de codificação que casa e emitir bytes (mais, possivelmente, uma relocation). Nada nessa lógica é específico de arquitetura — a busca, o empacotamento de bits ModRM/REX, a distribuição de um número pelos campos de uma palavra e a contabilidade de relocations são um pequeno trecho de C escrito à mão (`encode.c` do `alef-as`, não gerado). O que é específico de arquitetura são *dados*: quais mnemônicos existem, para quais bytes/campos codificam, quais registradores existem e que papel têm na ABI. O `.tab` descreve esses dados e o `tab2c` os compila para uma tabela C `static const`. É a mesma divisão que o TASM usa (`tasm/rules.c` é o interpretador escrito à mão, `tasm/tables/*.tab` são dados), mas compilada antecipadamente em vez de lida em tempo de execução do assembler, e tipada em vez de colunas posicionais, para escalar a conjuntos de instruções para os quais o TASM nunca foi projetado: x86-64 de comprimento variável (REX/ModRM/SIB) e a codificação por campos de largura fixa do RISC-V — dois *formatos* de codificação genuinamente distintos, ambos cobertos abaixo (e o Z80, cujos opcodes levam números de registrador nos próprios bits).

## 8.2 Estrutura do arquivo

- Comentários: linha cujo primeiro caractere não branco é `;` ou `#`. Linhas em branco são ignoradas.
- Toda outra linha é uma **diretiva** (`.NOME ...`) ou um **registro de instrução** (`.INSTR ...`, tecnicamente também uma diretiva, tratada à parte por ser o grosso do arquivo e ter sua própria sub-gramática).
- As diretivas são processadas estritamente na ordem do arquivo. Um `.REG`/`.ABI`/`.RELOC`/`.FORMAT`/`.CLASS`/`.ROLE` referenciado por nome num `.INSTR` posterior deve aparecer *antes* dele: o `tab2c` é deliberadamente uma passada única para frente (sem backpatching, sem segunda passada).
- Os campos são tokens separados por espaço em branco; nenhum token pode conter espaço. A única exceção é a lista de operandos de `.INSTR`, cujas vírgulas podem ser seguidas de espaços.

## 8.3 Diretivas de cabeçalho

```
.ARCH        x86_64      ; nome livre; entra nos nomes de símbolos gerados
.ENDIAN      little      ; little | big
.WORDSIZE    8           ; largura nativa de GPR / ponteiro, em bytes
.INSNALIGN   1           ; 1 para x86_64 (alinhado a byte), 4 para RISC-V (palavra fixa)
.STACKALIGN  16          ; bytes; alinhamento exigido de SP numa fronteira call/jal
.REDZONE     128         ; bytes abaixo de SP que uma função folha pode usar sem ajustar SP (0 se não houver)
.ELFMACHINE  62          ; valor e_machine do ELF; 0 quando o alvo não emite ELF
.ENCSTYLE    bytes       ; bytes | fields — ver 8.8
```

Os oito são obrigatórios, em qualquer ordem, antes do primeiro `.REG`/`.INSTR`. O `tab2c` os emite literalmente numa struct `TabArchInfo` (`isa/tab_runtime.h`), para que ferramentas comuns consumam alinhamento de pilha e identidade de máquina ELF sem fixá-los por arquitetura.

## 8.4 Registradores — `.REG`

```
.REG <nome> <classe> <enc> <tamanho> [flag ...]
```

- `nome` — nome na sintaxe de assembly (`rax`, `x10`, `xmm3`). Caixa como escrita; o `alef-as` converte o texto-fonte para minúsculas antes da busca, então os autores de tabela escrevem em minúsculas.
- `classe` — rótulo livre do banco de registradores (`GPR`, `XMM`, `RVGPR`). Dois operandos devem compartilhar `classe` para serem intercambiáveis num operando; o `tab2c` não a interpreta além de agrupar/validar.
- `enc` — o número de codificação de máquina: o campo ModRM/REX de 4 bits do x86-64 (0–15), o campo de 5 bits do RISC-V (0–31). É o número que vai parar nos bytes/campos da instrução. O projeto trata "número do registrador É a codificação" como a representação natural (compare o enum de registradores de `six.h`).
- `tamanho` — largura em bytes (8 para `rax`; 4 para apelidos de 32 bits estilo `w0`, se algum dia adicionados; 8 para `xmm*`, já que o uso de SSE era só double escalar na época).
- `flag`s (zero ou mais): `caller` (salvo pelo chamador), `callee` (salvo pelo chamado), `sp` (este é o ponteiro de pilha), `fp` (ponteiro de frame), `ext` (precisa de um bit de extensão de codificação — R8–R15 do x86-64 precisam de REX.B/R/X; o RISC-V nunca o usa porque seu campo de 5 bits alcança os 32 registradores sem prefixo).

```
.REG rax GPR 0 8 caller
.REG rcx GPR 1 8 caller
.REG rdx GPR 2 8 caller
.REG rbx GPR 3 8 callee
.REG rsp GPR 4 8 callee sp
.REG rbp GPR 5 8 callee fp
.REG rsi GPR 6 8 caller
.REG rdi GPR 7 8 caller
.REG r8  GPR 8 8 caller ext
.REG r9  GPR 9 8 caller ext
```

(A numeração coincide exatamente com `Rax..R15` de `six.h`, de propósito: a lógica de seleção do back-end amd64 — a parte de correção duramente conquistada — pode então ser redirecionada da codificação direta para texto assembly sem renumerar nada, e saída idêntica byte a byte entre as duas rotas é o teste de aceite, Seção 5.4.)

## 8.5 Listas de registradores da ABI — `.ABI`

```
.ABI <nomedalista> <reg> [<reg> ...]
```

Listas nomeadas e ordenadas de nomes `.REG` já declarados: ordem de passagem de argumentos, ordem de syscall, ordem de valores de retorno. O `tab2c` apenas resolve cada nome para seu índice de `.REG`; nome desconhecido é erro fatal em tempo de build (em vez de aparecer na primeira execução do `alef-as` sobre código real).

```
.ABI CALL_INT   rdi rsi rdx rcx r8 r9
.ABI CALL_FLOAT xmm0 xmm1 xmm2 xmm3 xmm4 xmm5 xmm6 xmm7
.ABI SYSCALL    rax rdi rsi rdx r10 r8 r9
.ABI RET_INT    rax rdx
```

## 8.6 Tipos de relocation — `.RELOC`

```
.RELOC <nome> size=<bytes> pcrel=<0|1>
```

`nome` deve ser o nome real da constante ELF (`R_X86_64_PC32`, `R_X86_64_64`, `R_RISCV_CALL_PLT`, …) para que o escritor de objeto/ELF o mapeie direto, sem segunda tabela de tradução. `size` é quantos bytes do fluxo de instruções são corrigidos no link; `pcrel` diz se o valor corrigido é relativo ao fim do campo corrigido (`1`) ou absoluto (`0`).

```
.RELOC R_X86_64_PC32  size=4 pcrel=1
.RELOC R_X86_64_32    size=4 pcrel=0
.RELOC R_X86_64_64    size=8 pcrel=0
```

`next=<de>:<para>`, opcional, serve ao endereço montado por duas instruções: a que vem logo depois de uma instrução com esta relocation, sobre o mesmo símbolo, usa a relocation `<para>` onde o seu registro diz `<de>`. É assim que o `addi` do RISC-V sabe que completa um `auipc`, e não um `lui`:

```
.RELOC R_RISCV_PCREL_HI20 size=4 pcrel=1 next=R_RISCV_LO12_I:R_RISCV_PCREL_LO12_I
```

## 8.7 Classes de instrução — `.CLASS` (opcional)

Mantido do campo `CLASS` / opção `-x` do TASM: uma tabela pode descrever mais do que o assembler habilita por padrão (por exemplo SSE4 versus SSE2 básico), e `alef-as -x<máscara>` pode escolher.

```
.CLASS base=0x01
.CLASS sse2=0x02
```

`.CLASS nome=bit` declara uma classe. `.CLASS nome`, sem valor, abre um bloco: toda instrução abaixo é dessa classe, até o próximo bloco ou o fim do arquivo, de modo que a classe é escrita uma vez para o grupo inteiro:

```
.CLASS z80u
.INSTR sll  r:r8 = CB 00110rrr
.INSTR in0       = ED 70
```

Um campo `CLASS=` num `.INSTR` vale mais que o bloco, só para aquele registro. Fora de qualquer bloco, a instrução é da classe `base`. O bloco termina com o seu arquivo: um `.INCLUDE` não herda nem altera o bloco do arquivo que o inclui. Uma classe precisa ser declarada antes de ser usada.

### Operandos literais — `.KEYWORD` (opcional)

Um operando que não é papel (Seção 8.9), registrador, `(registrador)` nem número é uma palavra da sintaxe de assembly: a condição de `jp nz,nn`, o `i` de `ld a,i`. A tabela declara essas palavras, de modo que um papel com erro de digitação (`reg46`) é um erro, e não mais uma palavra:

```
.KEYWORD nz z nc po pe p m
```

### Famílias de instruções — `.EACH` / `.END` (opcional)

Muitas instruções diferem só por um nome e alguns bits. `.EACH` as escreve uma vez:

```
.EACH op,n  add,000  adc,001  sub,010  sbc,011  and,100  xor,101  or,110  cp,111
.INSTR {op} a, r:r8   = 10{n}rrr
.INSTR {op} a, n:imm8 = 11{n}110 n
.END
```

O primeiro campo dá nome a uma até quatro variáveis; cada campo seguinte dá um valor a cada uma. Toda linha até o `.END` é lida uma vez por grupo de valores, na ordem, com `{nome}` trocado pelo valor — em qualquer lugar da linha: um mnemônico, um operando, os bits de um byte. A tabela é a mesma que com as linhas escritas uma a uma. Um bloco não contém outro `.EACH` nem um `.INCLUDE`.

### Saltos mais curtos — `.RELAX` (opcional)

`.RELAX <longo> <curto>` nomeia dois mnemônicos do mesmo salto. O assembler dispõe o código com a forma longa e depois reescreve na curta todo salto cujo destino ela alcança (`.relax off` no fonte os mantém como escritos). O par é ignorado por um processador que não tem uma das formas (o 8080 não tem `jr`).

```
.RELAX jp   jr
.RELAX jpnz jrnz
```

### Desvios distantes — `.FAR` (opcional)

`.FAR <desvio> <oposto> <salto> [<registrador>]` diz o que fazer com um desvio para um rótulo do mesmo arquivo fora do seu alcance: o desvio oposto, por cima de um salto até o rótulo. O registrador é o operando do salto que vem antes do destino.

```
.FAR beq bne jal zero
```

`beq a0,a1,x`, com `x` a mais de 4 KiB, vira `bne a0,a1` por cima de um `jal zero,x`.

### Processadores — `.CPU` (opcional)

Uma tabela que descreve um processador de uma família diz, com `.CPU`, quais classes de instrução esse processador executa. A tabela gerada fica só com os registros dessas classes, então um processador nunca carrega uma instrução herdada que ele não roda (o R800 herda a tabela do Z80, mas não as formas não documentadas).

```
.CLASS i8080=0x1
.CLASS z80=0x2
.CPU z80 classes=i8080,z80
```

As classes citadas precisam ter sido declaradas antes com `.CLASS`; vale o `.CPU` com o nome do `.ARCH` da tabela, e o `tab2c` recusa uma instrução cuja classe nenhum `.CPU` executa.

### Arquivos por processador — `.INCLUDE` (opcional)

O TASM mantém um arquivo de tabela por processador (`tasm85.tab`, `tasm80.tab`). Uma família de processadores faz o mesmo aqui: cada processador tem o seu `.tab`, e cada `.tab` é uma arquitetura própria (`-march=8080`, `-march=ez80`, ...). A tabela de um processador se nomeia com `.ARCH`, inclui a tabela do processador de que ele descende historicamente e com o qual é compatível, e acrescenta seus registradores, classes, `.CPU` e instruções:

```
; z80.tab
.ARCH z80
.INCLUDE 8080.tab
.CLASS z80=0x2
.CPU z80 classes=i8080,z80
.CLASS z80
.INSTR djnz e:rel8 = 10 e
```

A família Z80: `8080.tab` é a raiz (cabeçalho, registradores básicos, relocações); `z80.tab` o inclui; `z180.tab`, `r800.tab` e `z280.tab` incluem `z80.tab`; `ez80.tab` inclui `z180.tab`. O caminho é relativo ao arquivo que inclui. O `.ARCH` de um ancestral é ignorado; as outras diretivas de cabeçalho dele valem para a família. Um arquivo é lido uma vez só, e seus registros mantêm a posição, então os do pai vêm antes na ordem "o primeiro que casa vence". Registradores que um processador declara são nomes só dele e dos descendentes; um que tiraria um nome comum dos símbolos do usuário (o `I` e o `MB` do eZ80) vira mnemônico próprio.

## 8.8 Os dois estilos de codificação

O x86-64 é uma ISA de fluxo de bytes de comprimento variável (prefixos, bytes de opcode, ModRM/SIB opcionais, imediato opcional) — as instruções se descrevem naturalmente como "emita estes bytes nesta ordem, alguns calculados a partir dos operandos". O RISC-V é uma ISA de campos de bits de largura fixa (toda instrução tem exatamente 32 bits, divididos em campos nomeados cujo significado é fixado por um de seis formatos-base) — as instruções se descrevem naturalmente como "estes campos recebem estes valores". Forçar um formato sobre o outro produz ou uma tabela x86 ilegível (REX/ModRM fingidos de "apenas campos") ou uma tabela RISC-V ilegível (uma instrução tipo I fingida de "sequência de bytes", perdendo o fato de que `imm[11:0]` não começa em fronteira de byte). Uma diretiva escolhe, portanto, o formato por arquivo, definida uma vez perto do topo (`.ENCSTYLE bytes|fields`) e valendo para todo `.INSTR` do arquivo.

### 8.8.1 Estilo `bytes` (x86-64, Z80 e afins)

Um registro se lê como no manual: a instrução, `=` e seus bytes da esquerda para a direita. Um operando se escreve `nome:papel`; o nome, escolhido por quem escreve a tabela, diz para onde o operando vai.

```
.INSTR ld   d:r8, s:r8        = 01dddsss
.INSTR ld   r:r8, n:imm8      = 00rrr110 n
.INSTR bit  b:imm3, m:ixmem   = DD CB m 01bbb110
.INSTR mov  d:reg64, s:reg64  = REX.W 89 modrm(s,d)
.INSTR mov  r:reg64, n:imm32  = REX.W C7 modrm(0,r) n
.INSTR push r:reg64           = REX? 50+r
.INSTR call e:rel32           = E8 e@R_X86_64_PC32
.INSTR syscall                = 0F 05
```

| Depois do `=` | Significado |
|---|---|
| `C9` | Um byte: dois dígitos hexadecimais, em maiúsculas |
| `01dddsss` | Um byte bit a bit: `0` e `1` são eles mesmos; uma sequência da mesma letra guarda os bits baixos do operando com esse nome — o número de codificação de um registrador ou um número (`BIT 5,a`) |
| `n` | Os bytes do operando `n`, do mais baixo ao mais alto, tantos quantos o papel diz: `imm8` e o deslocamento de `(ix+d)`, um; `imm16`, dois; `imm32`, quatro; um endereço (`addr16`, `ripmem`), uma palavra da máquina. Um operando `rel8` ou `rel32` é a distância a partir do fim da instrução |
| `n.b` `n.w` `n.d` `n.q` | O mesmo em 1, 2, 4 ou 8 bytes. O `alef-as` recusa um número que não cabe (`mov al,256`) |
| `n@R_X86_64_PC32` | O mesmo, mais a relocation (`.RELOC`) que o `alef-as` escreve quando o destino é um símbolo de outro arquivo. Vale também depois de um `modrm()` com operando RIP-relativo |
| `50+r` | O byte mais os 3 bits baixos do registrador `r`; o quarto bit vai para REX.B |
| `modrm(r,m)` | O byte ModRM, com o SIB e o deslocamento de que precisar: `r` no campo `reg`, `m` — registrador ou memória — em `rm`. Quando `m` é um operando `ripmem` ou `rel32`, a forma é RIP-relativa e o deslocamento de 4 bytes já está incluído |
| `modrm(4,m)` | O mesmo com uma constante em `reg` (o `/4` da Intel) |
| `REX.W` | Um prefixo REX com `W=1` (operando de 64 bits) |
| `REX?`, `REX8` | Um prefixo REX com `W=0` quando os operandos precisam dele: um registrador de número 8–15, ou `spl`/`bpl`/`sil`/`dil`, que sem ele seriam `ah`/`ch`/`dh`/`bh`. `REX8` marca os registros de operandos de um byte |

Um operando que o registro escreve por extenso (`a`, `hl`, `nz`, `0x38`) não precisa de nome: ele já está nos bytes. `modrm()` pode citá-lo por ele mesmo, como em `mov ah, m:mem = 8A modrm(ah,m)`. Por convenção, `d` e `s` são destino e origem, `r` um registrador único, `n` um número ou endereço, `m` memória, `e` o destino de um salto e `b` um número de bit.

Um registro sem token `REX` que recebe um registrador que precisa dele é erro do `alef-as` (`mov ah,[r9]` não existe).

### 8.8.2 Estilo `fields` (RISC-V e afins)

Primeiro declare cada formato-base uma vez:

```
.FORMAT R  bits=32 layout=funct7:7 rs2:5 rs1:5 funct3:3 rd:5 opcode:7
.FORMAT I  bits=32 layout=imm[11:0] rs1:5 funct3:3 rd:5 opcode:7
.FORMAT SH bits=32 layout=funct6:6 shamt:6 rs1:5 funct3:3 rd:5 opcode:7
.FORMAT S  bits=32 layout=imm[11:5] rs2:5 rs1:5 funct3:3 imm[4:0] opcode:7
.FORMAT B  bits=32 layout=imm[12|10:5] rs2:5 rs1:5 funct3:3 imm[4:1|11] opcode:7
.FORMAT U  bits=32 layout=imm[19:0] rd:5 opcode:7
.FORMAT J  bits=32 layout=imm[20|10:1|11|19:12] rd:5 opcode:7
```

`layout` lista os campos do **bit mais alto para o mais baixo**. `rd:5` é um campo de 5 bits. `imm[12|10:5]` diz quais bits do valor `imm` o campo guarda, a partir do seu próprio bit mais alto, na notação do manual do RISC-V: o bit 12, depois os bits 10 a 5. Um valor pode se espalhar por vários campos com o mesmo nome. As larguras devem somar `bits`, e nenhum bit de um valor pode estar em dois lugares.

Depois do `=` vêm o formato, os campos constantes e, para um operando que pode ser um símbolo de outro arquivo, a sua relocation:

```
.INSTR addi  rd, rs1, imm:imm12      = I opcode=0010011 funct3=000 imm@R_RISCV_LO12_I
.INSTR add   rd, rs1, rs2            = R opcode=0110011 funct3=000 funct7=0000000
.INSTR srai  rd, rs1, shamt:shamt6   = SH opcode=0010011 funct3=101 funct6=010000
.INSTR beq   rs1, rs2, imm:rel13     = B opcode=1100011 funct3=000 imm@R_RISCV_BRANCH
.INSTR ecall                         = I opcode=1110011 funct3=000 rs1=00000 rd=00000 imm=000000000000
```

Todo operando preenche o campo com o seu nome; `rd` equivale a `rd:rd`, um papel que é o próprio nome, e `imm:imm12` é um número de 12 bits para o campo `imm`, ou para todos os campos com esse nome. Juntos, eles precisam guardar todos os bits do papel; só uma distância (`rel13`) pode deixar de fora os bits baixos, sempre 0, o que o `alef-as` então confere. `imm@R_RISCV_LO12_I` é a relocation do operando `imm`. Uma constante é um padrão de bits com exatamente a largura do campo, um número decimal ou um `0x`. Todo campo do formato precisa receber um valor, uma vez: um campo esquecido, ou definido dos dois modos, é um erro.

## 8.9 Papéis de operando

O papel diz o que o programador pode escrever ali. Cada tabela declara os seus, com `.ROLE <nome> <tipo> [opções]`, antes do primeiro registro que os usa; uma tabela que inclui outra tem também os papéis dela.

```
.ROLE r8     reg    class=R8
.ROLE r8n    reg    class=R8:0,1,2,3,4,5,7
.ROLE rr     reg    class=RR16 class=SP16
.ROLE reg64  reg    class=GPR bits=64
.ROLE ixmem  mem    base=ix bits=8
.ROLE imm3   count  bits=3
.ROLE imm16  imm    bits=16 label
.ROLE rel8   rel    bits=8
```

| Tipo | O operando | Opções |
|---|---|---|
| `reg` | Um registrador | `class=` — uma ou duas classes de registradores (`.REG`), cada uma com os números de codificação a que se limita depois de `:`; sem ela, qualquer registrador. `bits=` — a largura |
| `imm` | Um número | `bits=` — a largura. `label` — também o endereço de um símbolo. `unsigned` — de 0 para cima (estilo `fields`). `signed` — a CPU estende o sinal, então de 2^(bits − 1) para cima não cabe; sem ele as duas faixas cabem |
| `count` | Um número de 0 a 2^bits − 1: um número de bit, um deslocamento | `bits=` |
| `rel` | Um destino, codificado como a distância até ele | `bits=` — da distância com sinal: o alcance |
| `mem` | `(base)`, `(base+d)`, `(base+índice)` | `base=`, `index=`; `bits=` — do deslocamento com sinal; sem ela, qualquer um |
| `regoff` | `base+d` sem parênteses: o próprio endereço | `base=`, `bits=` |
| `sized` | Qualquer forma de memória, como no ModRM do x86-64 | `bits=` — o tamanho da memória; sem ela, qualquer um |
| `abs` | `(símbolo)`, `[símbolo]`: a memória num endereço | |
| `port` | `(n)`: uma porta de E/S, de 0 a 255 | |

Qualquer outra coisa precisa ser um registrador da tabela, `(registrador)`, um número ou uma `.KEYWORD`, e só casa consigo mesma. Levar a sintaxe do fonte (`mov rax, [rbp-8]`, `movq -8(%rbp),%rax`) a essa lista é trabalho do parser do `alef-as`. A ordem dos operandos é a da tabela (destino primeiro), seja qual for a sintaxe do fonte.

## 8.10 Gramática completa de `.INSTR`

```
.INSTR <mnemônico> [<operando>, ...] = <codificação> [CLASS=<nome>]

operando    : [nome:]papel | registrador | (registrador) | número | palavra-chave
codificação : { byte | padrão | byte+nome | valor | modrm | REX.W | REX? | REX8 }     (bytes)
            | formato { campo=constante | nome@relocation }                           (fields)
byte        : dois dígitos hexadecimais maiúsculos
padrão      : oito entre 0, 1 e letras minúsculas
valor       : nome[.b|.w|.d|.q][@relocation]
modrm       : modrm(nome,nome)[@relocation] | modrm(0-7,nome)
```

- `mnemônico` — minúsculas; casado sem distinção de caixa pelo `alef-as` (o texto-fonte é convertido para minúsculas antes da busca).
- Nomes são letras minúsculas; o que é usado num `padrão` é uma letra só. O `=` fica sozinho, entre espaços; `modrm()` não tem espaços dentro.
- Vários registros `.INSTR` podem compartilhar um mnemônico (operandos diferentes). **A ordem importa**: como no TASM, o primeiro registro que casa vence, então um registro mais específico deve preceder um mais geral que o sombrearia.

## 8.11 Exemplos completos

`isa/tables/x86_64.tab` (estilo fluxo de bytes: o subconjunto que `six.h`/`asm6.c` codificam à mão, ampliado com `in`/`out`/`ins`/`outs`, instruções x87 e SSE, formas com `lock` e toda instrução usada pelos 30 arquivos assembly x86-64 da biblioteca C) e `isa/tables/riscv64.tab` (estilo campos; o núcleo RV64I mais as operações da extensão M que o back-end usa). `isa/tables/8080.tab` é a mais curta para começar.

## 8.12 O que o `tab2c` verifica

Além de converter texto em literais C, o `tab2c` rejeita em tempo de build, com diagnósticos `arquivo:linha` e saída diferente de zero — e deliberadamente **nunca escreve um `.h` parcial/corrompido** em caso de erro:

- uma diretiva que referencia um nome `.REG`/`.ABI`/`.RELOC`/`.FORMAT`/`.CLASS` não declarado;
- um nome na codificação que nenhum operando tem, ou dois operandos com o mesmo nome;
- (estilo fields) um literal de campo cuja largura em bits excede a largura declarada no `.FORMAT` para aquele campo, e um campo de `.FORMAT` deixado sem valor por um registro `.INSTR`, ou definido duas vezes;
- (estilo fields) um bit de um valor em dois lugares de um `.FORMAT`, campos que não guardam todos os bits do operando, uma relocation num operando que nunca é símbolo;
- um `.ROLE` de tipo desconhecido, sem uma opção obrigatória ou com uma que não faz sentido para ele, ou que cita uma classe ou registrador que a tabela não tem; um `.FAR` que cita uma instrução que ela não tem;
- qualquer diretiva que apareça antes de o bloco de cabeçalho obrigatório (`.ARCH`/`.ENDIAN`/`.WORDSIZE`/`.INSNALIGN`/`.STACKALIGN`/`.REDZONE`/`.ELFMACHINE`/`.ENCSTYLE`) estar completo.
- um número que não é número (`.REG b R8 xyz 1`), um byte em minúsculas, uma classe ou palavra-chave que ninguém declarou;
- um operando que não é papel, registrador, número nem `.KEYWORD`, ou um papel de registrador em que nenhum registrador da tabela cabe;
- um operando que o programador escreve e a codificação não usa (`add n:imm8 = C6`, sem o `n`);
- um registrador escrito como bytes, ou um número que não é um número inteiro de bytes (`imm3`) fora de um padrão;
- uma letra de um padrão em duas sequências separadas, uma sequência estreita demais para as codificações dos seus registradores, ou de largura diferente da do seu número; um `+r` sobre bits já ligados;
- um `.EACH` sem o seu `.END`, um grupo com valor a mais ou a menos, um `{nome}` que não é variável do bloco;
- um segundo registro com o mnemônico e os operandos de um anterior: o primeiro sempre vence, então ele nunca seria usado.

Essas verificações usam o mesmo código do assembler (`isa/roles.c`), de modo que os dois leem um registro do mesmo jeito. `make test-tab2c` roda o `tab2c` sobre uma tabela com cada erro (`tests/tab2c/bad/`).

O ganho de compilar tabelas antecipadamente em vez de lê-las em tempo de execução do assembler (como o TASM faz): cada um desses erros é pego uma vez, em tempo de `make`, contra as tabelas de todas as arquiteturas de uma só vez — e não na primeira vez que um `.s` por acaso exercita o registro quebrado.

Verificação de build relacionada: `isa/check_six_coverage.sh` (`make check-six-coverage`, parte de `make test`) impede que `isa/tables/x86_64.tab` divirja silenciosamente do conjunto real de opcodes em `alef-cc/backend/amd64/six.h`.

**Medição de cobertura.** O script extrai a enumeração de opcodes de `six.h`, mantém um mapa explícito de cada opcode para o seu mnemônico (ou uma marca `EXEMPT` com o motivo) e falha se `six.h` ganhar um opcode que o mapa não conhece ou se um mnemônico esperado sumir da tabela. O resultado atual é 48 de 50 opcodes cobertos, 2 isentos (`ALABEL`, uma pseudo-operação marcadora de posição que não emite bytes, e `ASUBI`, um alias cuja codificação é a de um registro `sub reg64,imm32` existente), 0 faltando. Uma comparação apenas pelo *nome* do mnemônico subconta e sobreconta ao mesmo tempo (`ACALLR` e `ASUBI` compartilham codificações com registros sob outros nomes, enquanto `AMOVSXD` e `AXORPD` eram lacunas reais), e por isso o mapa é por opcode.

**Dois codificadores, os mesmos bytes.** O compilador mantém o seu próprio codificador (`asm6.c`): ele escreve o código objeto direto dos registros `Inst`, sem passar por texto. A tabela atende o `alef-as` e não é gerada a partir dele. O que prende um ao outro é `tests/unit/test_encoders.c`: ele toma toda forma de todo opcode, com todos os registradores e com imediatos e deslocamentos nos limites de cada tamanho, imprime como o `-S`, monta com a tabela e exige os bytes que o `asm6.c` deu. Um opcode acrescentado a `six.h` sem as suas formas ali faz o teste falhar.
