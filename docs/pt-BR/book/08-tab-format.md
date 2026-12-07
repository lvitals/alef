# Parte IV — Montagem, objetos e linkagem

# Capítulo 8. Tabelas de descrição de arquitetura (`.tab`)

O compilador de tabelas é `tools/tab2c/`; as tabelas são consumidas por `alef-as`, `alef-ld` e pela camada de alvo do compilador (`isa/isa_target.[ch]`).

## 8.1 Por que um arquivo de tabela

O trabalho do assembler é mecânico: dado um mnemônico e um conjunto de operandos, achar a única regra de codificação que casa e emitir bytes (mais, possivelmente, uma relocation). Nada nessa lógica é específico de arquitetura — a busca, o empacotamento de bits ModRM/REX, o embaralhamento de campos do RISC-V e a contabilidade de relocations são um pequeno trecho de C escrito à mão (`encode.c` do `alef-as`, não gerado). O que é específico de arquitetura são *dados*: quais mnemônicos existem, para quais bytes/campos codificam, quais registradores existem e que papel têm na ABI. O `.tab` descreve esses dados e o `tab2c` os compila para uma tabela C `static const`. É a mesma divisão que o TASM usa (`tasm/rules.c` é o interpretador escrito à mão, `tasm/tables/*.tab` são dados), mas compilada antecipadamente em vez de lida em tempo de execução do assembler, e tipada em vez de colunas posicionais, para escalar a conjuntos de instruções para os quais o TASM nunca foi projetado: x86-64 de comprimento variável (REX/ModRM/SIB) e a codificação por campos de largura fixa do RISC-V — dois *formatos* de codificação genuinamente distintos, ambos cobertos abaixo (e o Z80, que exigiu um terceiro mecanismo, `/f`).

## 8.2 Estrutura do arquivo

- Comentários: linha cujo primeiro caractere não branco é `;` ou `#`. Linhas em branco são ignoradas.
- Toda outra linha é uma **diretiva** (`.NOME ...`) ou um **registro de instrução** (`.INSTR ...`, tecnicamente também uma diretiva, tratada à parte por ser o grosso do arquivo e ter sua própria sub-gramática).
- As diretivas são processadas estritamente na ordem do arquivo. Um `.REG`/`.ABI`/`.RELOC`/`.FORMAT`/`.CLASS` referenciado por nome num `.INSTR` posterior deve aparecer *antes* dele: o `tab2c` é deliberadamente uma passada única para frente (sem backpatching, sem segunda passada).
- Os campos são tokens separados por espaço em branco; nenhum token pode conter espaço. Isso mantém o tokenizador do `tab2c` como um divisor simples estilo `strtok`, sem maquinário de aspas, exceto pelo marcador literal `""` de operando vazio.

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
- `classe` — rótulo livre do banco de registradores (`GPR`, `XMM`, `RVGPR`). Dois operandos devem compartilhar `classe` para serem intercambiáveis num slot de `ARGS`; o `tab2c` não a interpreta além de agrupar/validar.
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

## 8.7 Classes de instrução — `.CLASS` (opcional)

Mantido do campo `CLASS` / opção `-x` do TASM: uma tabela pode descrever mais do que o assembler habilita por padrão (por exemplo SSE4 versus SSE2 básico), e `alef-as -x<máscara>` pode escolher.

```
.CLASS base=0x01
.CLASS sse2=0x02
```

Valores de bit explícitos são opcionais. Qualquer nome de classe usado no campo `CLASS=` de um `.INSTR` que nunca foi declarado recebe automaticamente o próximo bit livre, na ordem do primeiro uso; toda instrução tem por padrão a classe `base` se `CLASS=` for omitido.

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
.INSTR djnz rel8 10 cb CLASS=z80
```

A família Z80: `8080.tab` é a raiz (cabeçalho, registradores básicos, relocações); `z80.tab` o inclui; `z180.tab`, `r800.tab` e `z280.tab` incluem `z80.tab`; `ez80.tab` inclui `z180.tab`. O caminho é relativo ao arquivo que inclui. O `.ARCH` de um ancestral é ignorado; as outras diretivas de cabeçalho dele valem para a família. Um arquivo é lido uma vez só, e seus registros mantêm a posição, então os do pai vêm antes na ordem "o primeiro que casa vence". Registradores que um processador declara são nomes só dele e dos descendentes; um que tiraria um nome comum dos símbolos do usuário (o `I` e o `MB` do eZ80) vira mnemônico próprio.

## 8.8 Os dois (três) estilos de codificação

O x86-64 é uma ISA de fluxo de bytes de comprimento variável (prefixos, bytes de opcode, ModRM/SIB opcionais, imediato opcional) — as instruções se descrevem naturalmente como "emita estes bytes nesta ordem, alguns calculados a partir dos operandos". O RISC-V é uma ISA de campos de bits de largura fixa (toda instrução tem exatamente 32 bits, divididos em campos nomeados cujo significado é fixado por um de seis formatos-base) — as instruções se descrevem naturalmente como "estes campos recebem estes valores". Forçar um formato sobre o outro produz ou uma tabela x86 ilegível (REX/ModRM fingidos de "apenas campos") ou uma tabela RISC-V ilegível (uma instrução tipo I fingida de "sequência de bytes", perdendo o fato de que `imm[11:0]` não começa em fronteira de byte). Uma diretiva escolhe, portanto, o formato por arquivo, definida uma vez perto do topo (`.ENCSTYLE bytes|fields`) e valendo para todo `.INSTR` do arquivo.

### 8.8.1 Estilo `bytes` (x86-64 e afins)

O campo `ENCODING` de `.INSTR` é uma lista de tokens separados por espaço, emitidos da esquerda para a direita:

| Token | Significado |
|---|---|
| `XX` (2 dígitos hex) | Byte literal (prefixo ou opcode) |
| `REX.W` | Força um prefixo REX com `W=1` (operando de 64 bits) |
| `REX?` | Emite um prefixo REX, `W=0`, só se necessário (um registrador `ext` é usado) |
| `REX8` | Força um prefixo REX, `W=0`, **incondicionalmente**. Peculiaridade real do x86-64: codificar 4–7 num operando ModRM de 8 bits significa `AH`/`CH`/`DH`/`BH` quando não há byte REX, mas `SPL`/`BPL`/`SIL`/`DIL` quando há qualquer byte REX (mesmo todo zero). Todo registro `reg8` precisa disso, não de `REX?`, mesmo sem registrador `ext` envolvido |
| `+rb` / `+rw` / `+rd` / `+rq` (opcionalmente `=N`, padrão operando 1) | Dobra os 3 bits baixos da codificação do operando `N` no byte de opcode literal *anterior*; seu bit alto (se `ext`) vai para REX.B |
| `/r=N,M` | Byte ModRM: campo `reg` = codificação do operando `N`, campo `rm` = operando `M` (registrador direto ou memória) |
| `/0` … `/7` (opcionalmente `:M`, padrão operando 1) | Byte ModRM com dígito **fixo** no campo `reg` (a clássica forma de "extensão de opcode") e campo `rm` = operando `M` |
| `/rip=N` | Byte ModRM: `reg` = codificação do operando `N`, `rm` **fixo** em `101` com `mod=00` — a forma RIP-relativa do x86-64. Não há segundo operando a procurar (diferente de `/r=N,M`); combine com um token `cd` comum no mesmo registro para o deslocamento, mecanicamente idêntico ao rel32 de um jump/call |
| `ib` / `iw` / `id` / `iq` (opcionalmente `=N`, padrão: o último operando) | Imediato de 1/2/4/8 bytes, com extensão de sinal a partir do operando `N` |
| `cb` / `cd` (opcionalmente `=N`, padrão: o último operando) | Deslocamento relativo ao PC (1 ou 4 bytes) para o rótulo/símbolo do operando `N` — resolvido localmente, ou convertido na `RELOC=` declarada do registro se o alvo é externo |
| `/f=N:W@S` | Dobra os `W` bits baixos do operando `N` no byte literal *anterior*, no deslocamento de bit `S` a partir do LSB desse byte (`S+W` deve caber em 8 bits). Adicionado para o Z80 (`isa/tables/z80.tab`), que não tem equivalente ao ModRM: a maioria dos opcodes embute um ou dois campos de registrador/número de bit de 3 bits diretamente num byte de opcode literal (`LD r,r'` = `01DDDSSS`, destino nos bits 5:3 e origem nos bits 2:0 do mesmo byte — dois tokens `/f` num registro com deslocamentos diferentes). Genérico quanto ao que preenche o campo: um operando registrador contribui sua `enc` (mesma convenção de `+r`), um imediato simples contribui seu valor literal (`BIT`/`RES`/`SET` do Z80 dobram um número de bit 0–7 assim). Distinto de `+r`: `+r` é fixo nos 3 bits baixos e um só campo por registro; `/f` permite deslocamento arbitrário e vários campos por byte |

O `tab2c` valida cada índice de operando `=N`/`=M` contra a contagem de operandos do `ARGS` do próprio registro e rejeita a tabela em tempo de build se estiver fora do intervalo.

```
.INSTR mov  reg64,reg64  REX.W /r=2,1                    CLASS=base
.INSTR mov  reg64,imm32  REX.W C7 /0 id                   CLASS=base
.INSTR add  reg64,reg64  REX.W 01 /r=2,1                   CLASS=base
.INSTR call rel32        E8 cd                             CLASS=base RELOC=R_X86_64_PC32@1
.INSTR syscall ""        0F 05                             CLASS=base
```

(O documento original observa que este trecho é ilustrativo apenas do formato dos tokens; os bytes reais estão em `isa/tables/x86_64.tab`.)

### 8.8.2 Estilo `fields` (RISC-V e afins)

Primeiro declare cada formato-base uma vez:

```
.FORMAT R bits=32 layout=funct7:7 rs2:5 rs1:5 funct3:3 rd:5 opcode:7
.FORMAT I bits=32 layout=imm:12 rs1:5 funct3:3 rd:5 opcode:7
.FORMAT S bits=32 layout=imm_hi:7 rs2:5 rs1:5 funct3:3 imm_lo:5 opcode:7
.FORMAT B bits=32 layout=imm_hi:7 rs2:5 rs1:5 funct3:3 imm_lo:5 opcode:7
.FORMAT U bits=32 layout=imm:20 rd:5 opcode:7
.FORMAT J bits=32 layout=imm:20 rd:5 opcode:7
```

`layout` lista os campos do **MSB para o LSB**, `nome:largura-em-bits`, e deve somar `bits`. O embaralhamento real de bits do imediato em S/B/U/J (o RISC-V divide e reordena os bits do imediato pela palavra; por exemplo o `imm[12]` do tipo B cai no bit de sinal, não ao lado de `imm[11:1]`) **não** é descrito aqui: é um embaralhamento fixo, definido pela especificação, por nome de formato, implementado uma vez no encoder escrito à mão do `alef-as` (do mesmo modo que a nota sobre `AMOVSXD` em `six.h` trata "uma forma real e fixa" como algo a fixar no código em vez de parametrizar). O `tab2c` apenas carrega o *nome* do formato adiante.

O `ENCODING` de cada `.INSTR` é então composto de pares `campo=valor` mais um `FORMAT=<nome>` obrigatório:

```
.INSTR addi  rd,rs1,imm12 FORMAT=I opcode=0010011 funct3=000
.INSTR add   rd,rs1,rs2   FORMAT=R opcode=0110011 funct3=000 funct7=0000000
.INSTR jalr  rd,rs1,imm12 FORMAT=I opcode=1100111 funct3=000
.INSTR ecall ""           FORMAT=I opcode=1110011 funct3=000 rs1=00000 rd=00000 imm=000000000000
```

O valor de um campo é um padrão de bits **literal** (só caracteres `0`/`1`; largura verificada em tempo de build contra a largura declarada no `.FORMAT` para aquele campo) ou uma **referência a operando** `%N` (índice base 1 em `ARGS`). O `tab2c` associa `%N` a `rd`/`rs1`/`rs2`/`imm`/`shamt` pelo *nome* do campo, de modo que `rd=%1` significa "o operando 1 preenche o campo `rd`". Um campo de `.FORMAT` nunca definido por um registro `.INSTR` e que não seja referência a operando é erro de build (todo bit de uma instrução de largura fixa precisa vir de algum lugar).

## 8.9 `ARGS` — o que um registro de instrução casa

`ARGS` é uma lista de tokens de papel de operando separados por vírgula, ou o literal `""` para zero operandos — p. ex. `reg64,reg64`, `reg64,imm32`, `rd,rs1,imm12`. **O `tab2c` trata esses tokens como strings opacas**: divide por vírgulas para obter a *contagem* de operandos (para validar os índices `=N` de `ENCODING`) e armazena os tokens literalmente para o parser de linhas do próprio `alef-as` interpretar contra a sintaxe real do fonte. É um corte de escopo deliberado: mapear a sintaxe de superfície real do assembly (`mov rax, [rbp-8]`, `ld a0, 8(sp)`) para essa lista lógica de operandos é uma questão de parsing que pertence ao `alef-as`, não a um compilador de tabelas só de dados (mesmo raciocínio do curinga `*` do TASM ser interpretado por `tasm/parse.c`, não pela tabela).

## 8.10 Gramática completa de `.INSTR`

```
.INSTR <mnemônico> <ARGS> <ENCODING...> [CLASS=<nome>] [RELOC=<nome>@<índice-do-operando>]
```

- `mnemônico` — minúsculas; casado sem distinção de caixa pelo `alef-as` (o texto-fonte é convertido para minúsculas antes da busca).
- Vários registros `.INSTR` podem compartilhar um mnemônico (`ARGS` diferentes — modos de endereçamento/formas de operando diferentes). **A ordem importa**: como no TASM, o primeiro registro que casa vence, então um padrão `ARGS` mais específico (por exemplo, um que exige imediato) deve preceder um mais geral que o sombrearia.
- `RELOC=<nome>@<N>` é opcional e só faz sentido junto de um token `cb`/`cd`/`id`/`iq` (estilo bytes) ou de um campo `imm` (estilo fields) que referencia o operando `N`: quando esse operando é um símbolo externo não resolvido na montagem, o `alef-as` emite uma relocation do tipo nomeado em vez de falhar.

## 8.11 Exemplos completos

`isa/tables/x86_64.tab` (estilo fluxo de bytes: o subconjunto que `six.h`/`asm6.c` codificam à mão, ampliado com `in`/`out`/`ins`/`outs`, instruções x87 e SSE, formas com `lock` e toda instrução usada pelos 30 arquivos assembly x86-64 da biblioteca C) e `isa/tables/riscv64.tab` (estilo campos; o núcleo RV64I mais as operações da extensão M que o back-end usa). `isa/tables/z80.tab` usa o token `/f`.

## 8.12 O que o `tab2c` verifica

Além de converter texto em literais C, o `tab2c` rejeita em tempo de build, com diagnósticos `arquivo:linha` e saída diferente de zero — e deliberadamente **nunca escreve um `.h` parcial/corrompido** em caso de erro:

- uma diretiva que referencia um nome `.REG`/`.ABI`/`.RELOC`/`.FORMAT`/`.CLASS` não declarado;
- um índice de operando de `ENCODING` (`=N`, `%N`) fora de `1..nargs` para o `ARGS` do próprio registro;
- (estilo fields) um literal de campo cuja largura em bits excede a largura declarada no `.FORMAT` para aquele campo, e um campo de `.FORMAT` deixado sem associação por um registro `.INSTR`;
- qualquer diretiva que apareça antes de o bloco de cabeçalho obrigatório (`.ARCH`/`.ENDIAN`/`.WORDSIZE`/`.INSNALIGN`/`.STACKALIGN`/`.REDZONE`/`.ELFMACHINE`/`.ENCSTYLE`) estar completo.

O ganho de compilar tabelas antecipadamente em vez de lê-las em tempo de execução do assembler (como o TASM faz): cada um desses erros é pego uma vez, em tempo de `make`, contra as tabelas de todas as arquiteturas de uma só vez — e não na primeira vez que um `.s` por acaso exercita o registro quebrado.

Verificação de build relacionada: `isa/check_six_coverage.sh` (`make check-six-coverage`, parte de `make test`) impede que `isa/tables/x86_64.tab` divirja silenciosamente do conjunto real de opcodes em `alef-cc/backend/amd64/six.h`.

**Medição de cobertura.** O script extrai a enumeração de opcodes de `six.h`, mantém um mapa explícito de cada opcode para o seu mnemônico (ou uma marca `EXEMPT` com o motivo) e falha se `six.h` ganhar um opcode que o mapa não conhece ou se um mnemônico esperado sumir da tabela. O resultado atual é 48 de 50 opcodes cobertos, 2 isentos (`ALABEL`, uma pseudo-operação marcadora de posição que não emite bytes, e `ASUBI`, um alias cuja codificação é a de um registro `sub reg64,imm32` existente), 0 faltando. Uma comparação apenas pelo *nome* do mnemônico subconta e sobreconta ao mesmo tempo (`ACALLR` e `ASUBI` compartilham codificações com registros sob outros nomes, enquanto `AMOVSXD` e `AXORPD` eram lacunas reais), e por isso o mapa é por opcode.
