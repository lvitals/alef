# Capítulo 7. Os back-ends Z80 e RISC-V e a anatomia de um novo alvo

O segundo e o terceiro back-ends nativos foram escritos depois do amd64 e existem para testar a afirmação de redirecionamento do Capítulo 5. São deliberadamente diferentes: RISC-V é uma arquitetura load/store de 64 bits com um banco de registradores grande; o Z80 é uma máquina de acumulador de 8 bits com endereços de 16 bits. Ambos são *geradores simples de pilha/acumulador*: trocam qualidade de código por um seletor pequeno e facilmente verificável, o que é a troca certa para um primeiro back-end.

Ambos emitem **texto assembly**, que o assembler compartilhado codifica a partir da tabela de arquitetura (Capítulo 9).

## 7.1 O back-end RISC-V (`alef-cc/backend/riscv64/`)

**Modelo.** Uma única máquina de acumulador: o registrador `a0` é o acumulador e `a1` o operando secundário; `s0` é o frame pointer; `sp` é usado livremente para push/pop de expressões. Não há alocador de propósito geral. `a0–a7` são os registradores de argumento reais da ABI (o `.ABI CALL_INT` da tabela), e por isso as chamadas são simples. A saída é um ELF64 com `e_machine = 243`, executado nos testes sob `qemu-riscv64`; um `--format=bin` cru não é necessário (ao contrário do Z80) porque a emulação de usuário do Linux é um alvo real.

**Seleção.**

* Comparações usam os desvios nativos do RV64I (`beq bne blt bge`; **`bltu bgeu`** para as reescritas sem sinal `OLO/OHI/OLOS/OHIS`) diretamente — mais simples que a aritmética de flags do x86, pois o RISC-V compara sinal nativamente.
* Uma expressão condicional como valor não tem equivalente a `SETcc`, então desvia (reutilizando `jumpfalse()`), como `OIF`.
* Multiplicação e divisão usam a extensão M: `mul`, `div` e — para dividendos sem sinal — `divu`, `rem`, `remu`. (`divu` em vez de `div` importa: o padrão todo-uns de `~(unsigned long)0` lido por `div` é −1.) Deslocamentos usam as formas de registrador `sll srl sra`, porque o otimizador de árvore reescreve `x*2`/`x*4` em deslocamentos e nem a tabela nem o seletor tinham inicialmente deslocamento algum.
* O endereço de um *local* ou parâmetro é `addi a0, s0, deslocamento` (sem load).
* `*p = valor` deve avaliar o ponteiro primeiro, empilhá-lo e só então avaliar o valor (que pode conter uma chamada que suja `a0`) — a mesma ordem que `binaryregs()` usa para operadores binários comuns.
* `++`/`--` em locais e `*p` são implementados; `switch`, variáveis globais e chamadas indiretas vêm em seguida.

**O problema hi20/lo12.** Carregar o *endereço absoluto de um global* exige duas instruções, `lui` (20 bits superiores) e `addi` (12 bits inferiores). Não é só mais uma entrada de tabela: precisa de dois novos tipos de relocação (o par `HI20`/`LO12_I`), porque nenhuma relocação existente expressa "uma *fatia* de bits de um valor absoluto, colocada no campo de uma instrução, com a outra fatia numa instrução *diferente*". Precisa também que o percorredor de campos do assembler aceite um *rótulo* como operando de um campo imediato puro, e que o linker calcule corretamente a divisão hi20/lo12, *incluindo o ajuste de arredondamento* que um `lo12` negativo exige (o `lui` deve ser incrementado quando a parte baixa, estendida com sinal, é negativa). Com isso, variáveis globais, literais de string e endereço-de-global funcionam, assim como funções variádicas e ponto flutuante por software.

**Chamadas externas.** Um `jal` para um símbolo em outro objeto precisa de seu próprio tipo de relocação (`RelRiscvJal`), para que uma biblioteca de vários objetos possa ser linkada.

**Entrada.** Num ELF o ponto de entrada é o símbolo `main` resolvido pelo linker; o back-end *não* deve emitir um salto-para-`main` no topo de toda unidade de tradução (um hábito herdado do layout de imagem do CP/M), pois um objeto de biblioteca sem `main` deixaria de montar.

**Resultados.** Os 146 programas nativos de teste passam sob `qemu-riscv64`.

## 7.2 O back-end Z80 (`alef-cc/backend/z80/`)

O Z80 tensiona três suposições que o trabalho amd64 não tensionou: um caminho de dados de 8 bits com endereços de 16 bits (o modelo de dados C deve ser `char = 1`, `short = int = ponteiro = 2`, `lint = 8`), nenhum sistema operacional para carregar uma imagem e poucos registradores com pares sobrepostos (`BC = B:C`).

**Modelo.** Uma máquina de pilha/acumulador: toda expressão é avaliada em `HL`; valores intermediários vão para a pilha de hardware com `push`/`pop`; `BC` e `DE` são usados só dentro de uma sequência por vez (por exemplo, os laços de multiplicação/divisão usam `BC` inteiro como contador — nunca `B` e `C` guardando dois valores vivos independentes). Como o projeto mantém no máximo um valor vivo por registrador por vez, o problema de *sobreposição de registradores*, pelo qual o Z80 é famoso, não surge; um alocador futuro que mantivesse valores vivos entre instruções teria de tratar `BC` como interferindo com `B` e `C`, `DE` com `D` e `E`, e `HL` com `H` e `L`. Isso é uma decisão do projeto atual, não um problema resolvido.

**Frames.** Parâmetros e automáticos vivem num frame por invocação endereçado via `IX`: o prólogo preserva `IX`, automáticos usam deslocamentos negativos, parâmetros deslocamentos positivos acima do endereço de retorno, e todo `return` converge para um único epílogo que restaura `SP` e `IX`. Tipos mais largos que 16 bits reservam seu tamanho completo no frame. (Uma armadilha a conhecer: `tydot()` reescreve o acesso ao *primeiro* membro de uma struct no nó do objeto inteiro estreitado ao tipo do membro, de modo que um alocador de frames que usasse o tamanho do nó daria ao slot compartilhado o tamanho do *membro*. Os slots são por isso dimensionados pelo `Tinfo` declarado — Seção 5.8.)

**Chamadas.** Argumentos escalares de até 16 bits são empilhados da direita para a esquerda; o endereço de retorno permanece no topo durante o `CALL`; o prólogo do chamado consome os argumentos e reinstala o endereço de retorno. O resultado volta em `HL`. Chamadas antes e depois da definição, vários argumentos, recursão e chamadas indiretas funcionam.

**Fluxo de controle.** Todo o fluxo de controle de C, inclusive `switch` (tabela de cases até 256) e `goto`; `continue` num `switch` mira o laço envolvente mais próximo.

**Agregados.** A atribuição de struct inteira entre dois lvalues de até 255 bytes é um único `ldir` (a instrução de cópia de bloco do Z80). A atribuição composta por ponteiro mantém o endereço estável em `BC` enquanto a aritmética trabalha em `HL`; avalia a subexpressão do ponteiro uma vez nas formas ++/-- e duas vezes na atribuição composta (seguro quando a subexpressão não tem efeitos colaterais).

**Aritmética larga e ponto flutuante por software.** O Z80 não tem hardware para inteiros de 32/64 bits, multiplicação nem ponto flutuante. O compilador linka três objetos de runtime arquivados separadamente — `rtsoft_data` (células de scratch), `rtsoft_long` (divisão de 64 bits e demais operações largas) e `rtsoft_float` (ponto flutuante por software) — compilados pela própria toolchain em `rtsoft-z80.a`; o linker resolve membros de arquivo de forma preguiçosa, de modo que só o que um programa chama é linkado.

**Formato de saída e bring-up.** Uma imagem `.com` do CP/M não tem loader que escolha um ponto de entrada, então a imagem começa com um salto para `main` (ou, para uma imagem bare, o código `ld sp,<pilha>; jp main`). O `--format=bin` do linker grava código e depois dados sem padding, carregados a partir de `--org` (`0x100` para CP/M; `0` para bare metal). O emulador `tools/cpm/cpm` executa imagens CP/M (`-h`) e imagens bare (`-b[org]`).

**Particularidades da tabela.** O Z80 não tem equivalente a ModRM; a maioria dos opcodes embute um ou dois campos de 3 bits de registrador ou número de bit diretamente num byte de opcode literal (`LD r,r'` é `01DDDSSS`). O formato de tabela ganhou o token `/f=N:W@S` para isso (Capítulo 8). Como dobras assim são fáceis de errar (por exemplo, dobrar o operando errado de `LD (nn),HL`), toda tabela é testada de ponta a ponta contra codificações conhecidas.

**Resultados.** Os 145 programas nativos da suíte que fazem sentido num alvo bare/CP-M passam sob o emulador (um teste que inclui deliberadamente os headers de sistema reais do host é excluído por ser irrelevante para um binário bare-metal).

### 7.2.1 A família Z80: um back-end por processador

O Intel 8080 e os Zilog Z80, Z180, eZ80 (modo Z80), ASCII R800 e Zilog Z280 são cada um uma arquitetura própria (`-march=8080`, `z80`, `z180`, `ez80`, `r800`, `z280`; produtos `<cpu>-cpm`/`<cpu>-bare`), descrita pela sua `isa/tables/<cpu>.tab` e gerada pelo seu back-end. Os back-ends herdam do jeito que os processadores descendem um do outro, como as tabelas (`.INCLUDE` da tabela do pai):

- `alef-cc/backend/8080/` tem o seletor de instruções da família (`select.c`), que sozinho emite código Intel 8080, e o back-end 8080 (`i8080.c`). O 8080 não tem registrador de índice, então o ponteiro de quadro fica em memória (`__z80_fp`), salvo na pilha por cada função como o Z80 empilha `IX`; o layout do quadro é o mesmo.
- Cada outro diretório (`z80/`, `z180/`, `ez80/`, `r800/`, `z280/`) define o seu `Backend` (com a sua `TargetArchId`) e preenche um `ZCpu` (`backend/8080/zsel.h`) a partir do do pai. O que cada processador acrescenta ao ISA está em `docs/pt-BR/design/z80-family-cpus.md`, a partir dos manuais de `docs/`; os back-ends usam por enquanto uma parte:
  - Z80: `IX` e `(ix+d)`, `LDIR`, `DJNZ`, `SBC HL,DE`, deslocamentos `CB`. Ainda não usados: `JR`, `ADC HL`, `EX`/`EXX`, `CPIR`, `LDDR`, `BIT`/`SET`/`RES`, `IY`.
  - Z180 (acrescenta `MLT`, `TST`, `TSTIO`, `IN0`/`OUT0`, `OTIM`..., `SLP`): `MLT` nos produtos de 8 e 16 bits; o resto é E/S e sistema, só no assembler.
  - eZ80 em modo Z80 (acrescenta `LEA`, `PEA`, `LD rr,(HL)`/`(IX+d)` de 16 bits, E/S em bloco, `LD I,HL`...): `LEA`, `LD HL/DE,(IX+d)`, `LD (IX+d),HL`, `PEA`. O modo ADL é outro modelo de dados e será uma arquitetura própria.
  - R800 (acrescenta `MULUB` 8x8 e `MULUW` 16x16): `MULUB A,B` e `MULUW HL,BC`, nas formas de operando mantidas como garantidas; nele `IXH`/`IXL` são oficiais e `SLL` age como `SLA`.
  - Z280 (acrescenta multiplicação e divisão com e sem sinal de 8/16 bits, `ADDW`/`SUBW`/`CPW`/`INCW`/`DECW`/`EXTS`/`NEG HL`/`LDW`/`LDA` e, principalmente, muitos modos de endereçamento: imediato, direto, `(IX+dddd)`, `(SP+dddd)`, relativo ao PC, base+índice): `MULTUW` e `DIVW`/`DIVUW`. Os modos estendidos são a maior oportunidade em aberto; os de 8 bits ainda não têm codificação verificada.
- O runtime segue a mesma herança: um processador pode trocar um membro do `rtsoft` pelo seu `runtime/bare/<cpu>/<membro>.s` (a multiplicação de 64 bits do Z180 com `MLT`, herdada pelo eZ80; a do R800 com `MULUW`; a multiplicação e a divisão do Z280), senão usa o do pai, senão o fonte Alef genérico. As bibliotecas de cada processador são compiladas com o seu `-march=`.
- Cada processador tem os seus testes, escritos a partir do seu manual (`tests/cpus/<cpu>/`), e a suíte nativa inteira roda para cada produto no emulador no modo daquele processador (`cpm -m <cpu>`; o modo 8080 para em qualquer opcode do Z80, os modos Z180/eZ80 nos não documentados).

## 7.3 A anatomia de adicionar um alvo

Os dois back-ends dão uma lista de verificação concreta para a próxima arquitetura.

1. **Escrever a tabela** `isa/tables/<arch>.tab` (registradores com codificações e papéis, listas de ABI, tipos de relocação, estilo de codificação, instruções). Compilá-la; o `tab2c` a valida contra todas as verificações do Capítulo 8 em tempo de build.
2. **Escolher um estilo de codificação** (`bytes` para ISAs de fluxo de bytes, `fields` para ISAs de largura fixa). Se uma codificação não cabe em nenhum, estender a *gramática* do formato de tabela com um novo token — nunca adicionar código de arquitetura ao assembler.
3. **Descrever o alvo e seu modelo de dados**: acrescentar as entradas de Arch, ABI e Platform (e os nomes de produto) em `target/target.c`, um `TargetInfo` em `target/target_info.c` se nenhum modelo de dados existente servir, e `libc/config/<arch>.mk`, que declara as larguras de byte, ponteiro, `size_t`, `ptrdiff_t`, `short`, `int`, `long`, cada uma em {8,16,32,64}.
4. **Escrever `alef-cc/backend/<arch>/`** definindo um `const Backend` (`alef-cc/backend/backend.h`) que gera a partir da Alef IR (Capítulo 4A). Começar pela estratégia de acumulador/pilha deste capítulo: um temporário da IR, uma célula no frame; ela quase nada exige da tabela além da lista de ABI.
5. **Registrar o back-end** em `alef-cc/backend/backend.c`, escrever seus descritores de produto `products/<arch>-<plataforma>.mk` e acrescentá-lo a *ambas* as receitas de build (Seção 5.9).
6. **Estender o linker só por dados**: o número de máquina ELF é `.ELFMACHINE` na tabela; uma relocação que o formato não tem é um novo tipo de `Reloc` em `objfmt/reloc.h`, acrescentado ao final para que os valores existentes não mudem (um tipo absoluto de 16 bits foi acrescentado para o Z80).
7. **Fornecer o runtime** das operações ausentes (multiplicação/divisão/float por software) como fonte Alef ou C compilado pela própria toolchain e arquivado.
8. **Escolher uma plataforma** (bare, unix, cpm) para a biblioteca C (Capítulo 12); nada nos fontes portáveis da biblioteca deve mudar.
9. **Testar em três camadas**: testes de assembler contra codificações conhecidas (independentes do back-end C), a suíte de regressão nativa sob um emulador e testes de aceite externos fora do repositório (para que o `make test` do próprio repositório nunca precise de um emulador).

Um passo de auditoria tardio verifica vazamento de arquitetura nos módulos compartilhados: um grep no assembler, linker e formatos por nomes de arquitetura fora das tabelas e da camada `Target`, seguido de revisão manual — por exemplo, que `alef-as` não tem `encode_<arch>.c`, que `alef-ld` não tem um linker por arquitetura (só a aplicação de tipos de relocação e o formato final da imagem) e que `libc/sources.mk` nunca lista um algoritmo duas vezes para duas arquiteturas. Uma *contagem* de decisões encontradas fora das tabelas é acompanhada; a meta é zero, julgada por revisão e não apenas por grep (`if (t->wordsize == 64)` usado como proxy de "isto é amd64" conta como vazamento).

## 7.4 Outros alvos considerados

O 6502 foi analisado e deixado fora do escopo. Não tem endereçamento relativo a SP (a pilha de hardware é byte a byte via `PHA`/`PLA`) e seu acumulador tem 8 bits: uma soma de 16 bits é `CLC; ADC; ADC`, uma de 64 bits um `CLC` seguido de oito `ADC` encadeados (não há `ADD` simples; o `CLC` limpa o carry-in antes do primeiro byte). Um modelo de frame manteria um frame pointer simulado na zero page, escolhido como convenção de ABI dentro do próprio back-end 6502. A lição registrada para alvos futuros é que cada arquitetura pequena tensiona uma suposição *diferente* (ausência de endereçamento relativo a SP; pares de registradores sobrepostos; …) e não deve ser tratada como "alvos de 8 bits" intercambiáveis.
