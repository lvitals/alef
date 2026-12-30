# Capítulo 6. O back-end nativo amd64

> **Onde está o código.** `alef-cc/backend/amd64/` é dividido por
> responsabilidade: `select.c` (seleção de instruções a partir da IR),
> `emit.c` (fluxo de instruções, layout de dados, o descritor `Backend`),
> `listing.c` (texto assembly para o `alef-as`), `object.c` (objeto Obj6 e ELF
> autônomo), `peep.c` (o passo de *peephole*), `asm6.c` (o codificador) e `six.h`/`amd64.h` (declarações
> compartilhadas).

O back-end amd64 (`alef-cc/backend/amd64/`) é o mais antigo e mais exaustivamente validado dos back-ends e a referência dos demais. Seleciona instruções a partir da IR (Capítulo 4A), as codifica (prefixos REX, bytes ModRM/SIB) com um pequeno codificador escrito à mão e produz um executável ELF autônomo ou um objeto `Obj6` para o linker. Implementa a ABI System V AMD64. Este capítulo descreve seu projeto, decisão por decisão.

## 6.1 Visão geral e vocabulário

A seleção de instruções (`select.c`) produz uma cadeia de registros `Inst` (`six.h`): um opcode (`AMOV`, `AADD`, `AJLO`, …), um `Adres` destino e um origem (uma forma de endereçamento: registrador `Dreg`, memória `Dmem` com registrador-base arbitrário, registrador-índice escalado opcional e deslocamento, absoluto `Dabs`, constante `Dconst` e uma referência a símbolo para relocações). O codificador (`asm6.c`, `six_encode()`) transforma a cadeia em bytes em duas passadas. O banco de registradores são os dezesseis gerais `Rax…R15` (numerados como no hardware, de modo que "número do registrador" e "codificação" coincidem) mais `Xmm0…Xmm7` para SSE. Dois bancos nunca compartilham um slot de operando: o *opcode* sempre diz que banco um operando usa.

## 6.2 Layout de frame e o modelo de registradores

**Frame.** Cada função tem o prólogo padrão `push rbp; mov rbp,rsp; sub rsp,N` e o epílogo `mov rsp,rbp; pop rbp; ret`, com `N` arredondado ao alinhamento de pilha do alvo (16). Os locais vivem em deslocamentos negativos de `rbp` (calculados pelo mecanismo de escopo do front-end); parâmetros recebidos em registrador são imediatamente *derramados* (spilled) para seus próprios slots de frame (`spillparams()`), de modo que todo parâmetro é uma variável em memória como um local. Parâmetros passados na pilha do chamador (do sétimo em diante) são endereçados em deslocamentos positivos `[rbp+16]`, `[rbp+24]`, … — memória que nada no corpo da função escreve, estável durante toda a chamada e sem necessidade de cópia.

**Registradores como pilha de expressão.** A avaliação de expressões é uma descida recursiva (`gen_expr(nó, profundidade)`) em que o resultado de uma subexpressão fica no registrador `scratch[profundidade]`. `scratch[]` tem oito entradas: `Rax, Rcx, Rdx, Rbx, R8, R9, R10, R11`. `R8`/`R9` são também o quinto e o sexto registradores de argumento da ABI, mas os dois usos nunca se sobrepõem: `docall()` só carrega os registradores de argumento depois que cada argumento (e qualquer chamada aninhada de que precisou) terminou de usá-los como scratch. Os dois primeiros registradores de scratch são `Rax` e `Rcx`, o que não é acidente (ver 6.4).

**Pressão de registradores por spilling.** Isto não é um alocador de registradores (sem coloração de grafo, sem linear scan). Quando uma operação precisa do array scratch inteiro para si — uma chamada, uma divisão (`RAX`/`RDX` fixos), um deslocamento (contagem em `CL`), materializar uma comparação como valor, uma expressão condicional, um pós-incremento usado como valor — o gerador primeiro salva na pilha real todo registrador de scratch que uma expressão externa ainda mantém (`scratch[0..prof-1]`, `spillbelow()`), executa a operação usando os registradores fixos, move o resultado para `scratch[prof]` e restaura (`restorebelow()`). É a mesma disciplina de registradores salvos pelo chamador que uma chamada de função segue. É correta em qualquer profundidade, custa um `PUSH`/`POP` por nível aninhado e é aceitável para um back-end que não promete otimização. Expressões de ponto flutuante têm o par equivalente `fspillbelow()`/`frestorebelow()`, implementado com `SUB RSP` e `MOVSD` porque registradores SSE não podem ser empilhados.

Uma armadilha clássica, que tem regra própria: todo caminho que invoca outro avaliador de expressões (conversão inteiro → float, `va_arg` de um double dentro de uma soma inteira, uma chamada aninhada em expressão float) deve proteger o conjunto scratch *externo* com o par de spill apropriado antes de chamá-lo, porque o avaliador interno usa registradores fixos próprios.

## 6.3 Larguras de inteiros, promoções e conversões

Existem instruções de máquina em quatro larguras (8, 16, 32, 64 bits) e o codificador seleciona a forma pelo tamanho do tipo:

* **32/64**: os opcodes padrão, com `REX.W` para 64.
* **16**: o *mesmo* opcode da forma de 32 bits, prefixado por `0x66` (override de tamanho de operando). Os três codificadores compartilhados (`encregreg`, `encmem`, `encabs`) emitem o prefixo uma só vez, de modo que toda instrução o herda.
* **8**: opcodes distintos — sempre exatamente `opcode − 1` (`0x88`/`0x8A`/`0x00`/`0x28`/`0x38` para `0x89`/`0x8B`/`0x01`/`0x29`/`0x39`) — e um prefixo REX é **sempre** emitido, mesmo sem `R8+`, para que os registradores 4–7 signifiquem `SPL/BPL/SIL/DIL` e não os legados `AH/CH/DH/BH`. Isso importa porque `RDI` e `RSI` carregam argumentos de função.

**Alargamento.** As promoções integrais de C inserem conversões explícitas. O back-end deve implementar cada uma fielmente:

| De → para | Com sinal | Sem sinal |
|---|---|---|
| 8 ou 16 → 32 ou 64 | `MOVSX` (`0F BE/BF`) | `MOVZX` (`0F B6/B7`) |
| 32 → 64 | `MOVSXD` (`0x63` com `REX.W`) | grátis — uma escrita de 32 bits no registrador estende com zeros para a metade superior (garantia arquitetural) |
| estreitamento / mesma largura | nenhuma instrução (o consumidor lê/escreve na largura certa) | idem |

O caso "grátis" só vale para 32→64 sem sinal. Escrever 8 ou 16 bits de um registrador **não** limpa o resto desse registrador; uma promoção sem sinal de `byte`/`short` que reutilizasse o caminho grátis deixaria lixo nos bits superiores sempre que o registrador de destino guardasse algo anterior. Passava nos testes por acidente enquanto o registrador começava limpo; um teste que suja deliberadamente o registrador antes da promoção é hoje parte da suíte.

**Atribuição composta a um lvalue estreito.** Em `t->flags &= 7`, onde `flags` é um byte, o front-end envolve o lvalue numa promoção para `int` (`OCONV(OIND(…))`). O back-end desembrulha a conversão para achar o l-value real e sua largura real de armazenamento, executa a operação na largura *promovida* e grava só os bytes baixos: a aritmética de complemento de dois garante que o resultado é igual ao de uma operação genuinamente estreita, desde que a promoção tenha sido feita certo (estendida com sinal ou zero conforme o sinal do campo).

## 6.4 Operadores

**Soma, subtração, multiplicação, bit a bit.** `+ - * & | ^` compilam para operações de dois registradores (`ADD/SUB/IMUL/AND/OR/XOR` na largura apropriada) sobre `scratch[prof]` e `scratch[prof+1]`. A aritmética de ponteiros já foi escalada pelo front-end.

**Divisão e resto.** `IDIV` divide o par *fixo* `RDX:RAX` por um divisor explícito, produzindo quociente em `RAX` e resto em `RDX`. A sequência é `CWD/CDQ/CQO` (estender o sinal de `RAX` em `RDX:RAX`) e depois `IDIV`. Como `scratch[0]` e `scratch[1]` são `Rax` e `Rcx`, o layout natural — dividendo em `Rax`, divisor em `Rcx` — é o que `IDIV` quer na profundidade 0; nas demais, `spillbelow()` o fornece. As compostas `/=` e `%=` precisam do ponteiro de um l-value `OIND` fora de `Rax/Rcx/Rdx` (todos consumidos), então `Rbx` o guarda. A divisão de byte (a forma `AX`/`AL` do `IDIV`) não é implementada e é recusada.

**Deslocamentos.** A contagem deve estar em `CL` (grupo `D3`: `/4` SHL, `/5` SHR, `/7` SAR); `SAR` versus `SHR` segue o sinal do operando *esquerdo*. `<<`/`>>` explícitos e a reescrita, pelo otimizador de árvore, de multiplicações/divisões por potências de dois chegam como tipos de nó diferentes (`OLSH/ORSH` versus `OALSH/OARSH`) e são tratados por um só caminho de código. Para um l-value alcançado por ponteiro, o valor corrente vai em `Rdx` para que `Rcx` fique livre para a contagem.

**Comparações.** Não há `SETcc`. Uma comparação usada como *valor* (`int ok = x >= y;`, `!x`) reutiliza a máquina de saltos para escolher entre carregar `0` e `1`. Comparações com sinal usam os saltos baseados em `SF≠OF`; comparações **sem sinal** (que o verificador de tipos reescreve nos tipos de nó `OLO/OHI/OLOS/OHIS`) devem usar os saltos de flag de carry `JB/JA/JBE/JAE` (`0F 82/83/86/87`); sem eles toda comparação sem sinal seria silenciosamente com sinal (`0-1` como `uint` é `0xffffffff`, maior que 1 sem sinal e menor que 1 com sinal). Comparações de ponto flutuante usam `UCOMISD`, que ajusta as flags como um `CMP` sem sinal, então a mesma família de saltos sem sinal as atende.

**`&&`/`||` com curto-circuito.** `jumpfalse(n, rótulo)` e `jumptrue(n, rótulo)` são o par clássico mutuamente recursivo para gerar código de salto a partir de expressões booleanas (Aho–Ullman); tratam aninhamento arbitrário e preservam a avaliação em curto-circuito mesmo quando a expressão é usada como *valor* (a forma de valor os reutiliza para escolher entre duas cargas).

**Condicional `?:`.** Como comando, estruturalmente um `if`. Como valor, um desvio que carrega a subexpressão selecionada no mesmo registrador nos dois ramos.

**Vírgula e atribuição como valores.** `(a, b)` executa o lado esquerdo pelo efeito e produz o direito. Uma atribuição usada como valor (`a = b = c`, `while ((c = getc()) != EOF)`) faz o armazenamento e deixa o valor atribuído — no tipo do l-value — em `scratch[prof]`.

**Atribuição composta e `++`/`--`.** Uma família cobre `+= -= *= &= |= ^=`; os deslocamentos e divisões têm código próprio por causa dos registradores fixos. Como comandos o resultado é descartado; como valores o código devolve o valor *novo* nas formas prefixas e o valor *antigo* nas pós-fixas (o valor antigo fica em registrador próprio enquanto o novo é gravado). Um l-value `*p op= y` calcula o ponteiro uma só vez e o mantém vivo em vez de avaliá-lo duas vezes.

**Expressões descartadas.** Um comando-expressão solto (`*p;`, `a+b;`, `((void)L, check(…))`) é avaliado pelo caminho geral de expressões e seu valor ignorado, de modo que todo efeito colateral de toda subexpressão ainda ocorra; `*p;` sozinho não lê nada.

## 6.5 Chamadas, a convenção System V AMD64

**Emissor.** `docall()` classifica cada argumento por tipo na classe INTEGER (seis registradores `RDI RSI RDX RCX R8 R9`, que vêm da lista `.ABI CALL_INT` da tabela) ou na classe SSE (oito registradores `XMM0–7`). As duas classes contam de forma independente (`lua_pushnumber(L, x)`: um ponteiro e depois um `double` usa `RDI` e `XMM0`). Os argumentos são avaliados em ordem e empilhados, depois desempilhados na ordem inversa direto nos seus registradores; nenhuma avaliação posterior pode sobrescrever um registrador de argumento já carregado, sem precisar de um alocador de registradores para provar isso. Argumentos além do sexto registrador inteiro são empilhados **em ordem inversa** para que o primeiro argumento de pilha fique no endereço mais baixo (onde o chamado o espera); quando o número de argumentos de pilha é ímpar, uma palavra de padding mantém `RSP` alinhado a 16 bytes no `CALL`, como a ABI exige; depois da chamada o ponteiro de pilha é restaurado subtraindo um imediato negado. Uma chamada que misture overflow de inteiros e argumentos de ponto flutuante é recusada.

**Retorno.** Inteiros e ponteiros em `RAX`; `double`/`float` em `XMM0`; `long double` em `st0`; um `_Complex long double` em `st0`/`st1`.

**Chamadas indiretas e endereços de função.** Um chamado que não é um nome simples (um parâmetro ponteiro para função, um membro de struct) é avaliado a um endereço e chamado com `CALL r/m64`; o endereço é mantido em `R10`, registrador salvo pelo chamador fora da lista de argumentos, empilhado por *último* e desempilhado imediatamente, para que nem a avaliação de argumentos nem a sequência de pops possa sobrescrevê-lo. O nome de uma função usado como valor (o verificador de tipos o faz decair em `&f`) é materializado com `LEA reg,[rip+rótulo]` — o mesmo mecanismo rel32-a-partir-do-rótulo que uma chamada usa.

**Struct por valor.** Agregados de até 16 bytes são classificados por *eightbyte* como INTEGER ou SSE e passados/retornados em registradores (`RAX:RDX`, `XMM0:XMM1` ou mistura); um agregado de até 8 bytes retorna inteiro em `RAX` e se comporta como escalar. Agregados maiores que 16 bytes são classe MEMORY: passados por cópia na pilha do chamador; retornados por um *ponteiro oculto* passado em `RDI` (e junto com argumentos de pilha quando ambos ocorrem). `return f(…)` repassa o ponteiro oculto. `gencopystruct()` trata as quatro fontes de um lado direito do tipo struct (condicional, literal composto, chamada em cada uma das três formas de ABI, e um membro extraído de um resultado de chamada sem destino nomeado, para o qual um slot de pilha é reservado na hora); `pushstructarg()` unifica a passagem das mesmas formas como argumentos. A atribuição de agregado inteiro `a = b;` copia por endereços calculados em pedaços de 8/4/2/1 bytes sem precisar conhecer os campos. Agregados com membros `long double` de até 16 bytes ainda não são classificados (Capítulo 15).

**Receptor.** `spillparams()` derrama os argumentos de registrador em slots de frame; um parâmetro do tipo `va_list` reserva 8 bytes (é um ponteiro por decaimento), não 24.

## 6.6 Funções variádicas

A convenção System V para chamados variádicos é implementada por inteiro porque o back-end nativo não tem um `<stdarg.h>` de sistema atrás de si para onde delegar.

* **Prólogo de uma função variádica.** Os seis registradores inteiros são gravados numa área fixa no topo do frame (a *register save area*) antes que o corpo possa perturbá-los; os registradores de ponto flutuante também são gravados. A área tem 176 bytes: 48 para os seis gerais mais 128 para oito slots `XMM` de 16 bytes cada (16 mesmo que um `double` use 8, porque é assim que a ABI os reserva). `gp_offset` começa em `8 × (número de parâmetros inteiros nomeados)`.
* **`va_list`** é um agregado de 24 bytes com os quatro campos `gp_offset` (u32 em +0), `fp_offset` (u32 em +4), `overflow_arg_area` (u64 em +8, inicialmente `rbp+16`, o primeiro argumento passado na pilha) e `reg_save_area` (u64 em +16).
* **`va_start`** inicializa os quatro campos; **`va_arg(ap, T)`** é fluxo de controle real: compara `gp_offset` (ou `fp_offset`) com o limite (48 para inteiros; 176 para floats) e ou lê de `reg_save_area + offset` e avança o offset (8 para inteiro, 16 para float), ou lê de `overflow_arg_area` e avança *esta* em 8. Todo slot é um eightbyte; a largura de `T` só decide quantos dos 8 bytes são lidos. **`va_copy`** copia os 24 bytes; ler pela cópia não avança o original.
* **`...`** numa lista de parâmetros chega como um marcador `OVARARG` puro (nunca verificado por tipos) — distinto do nó ponteiro que o front-end constrói para um protótipo sem corpo.
* `va_list` como parâmetro decai para ponteiro: `spillparams()` reserva 8 bytes e o registrador recebido já contém o ponteiro; um `va_list` local decai para o seu próprio endereço sempre que é lido.

## 6.7 Ponto flutuante

**SSE2 para `float` e `double`.** `Xmm0–Xmm7` formam um banco de registradores separado; `AMOVSD` carrega/grava/move, `ADDSD/SUBSD/MULSD/DIVSD` fazem aritmética, `UCOMISD` compara, `CVTSI2SD`/`CVTTSD2SI` convertem entre inteiro e ponto flutuante. Uma instrução x86-64 não pode carregar um imediato num registrador `XMM`, então todo literal de ponto flutuante vive em memória (um dado sintético nomeado, `floataddr()`) e é carregado de lá. No modo C o `float` de 32 bits usa as formas de instrução `SS`; um `float` passado por `...` é promovido a `double`.

**Um avaliador separado.** `gen_fexpr()` é uma *função separada* de `gen_expr()`, não um caso dentro dela. As duas usam bancos de registradores diferentes (`fscratch[]` versus `scratch[]`); um valor de retorno inteiro não consegue dizer "isto é um índice XMM", então misturá-los codificaria errado em vez de falhar. Todo ponto de chamada que precisa saber que uma subexpressão é de ponto flutuante verifica `->t->type` e escolhe o avaliador. Expressões de ponto flutuante profundas são ordenadas pela numeração de Sethi–Ullman para manter a demanda de registradores dentro dos oito registradores XMM.

**Semântica.** A verdade de `if (x)` sobre valor de ponto flutuante é *diferente de zero*: `-0.0` é falso e NaN é verdadeiro; a divisão por zero na dobra de constantes segue o IEEE; incrementos, atribuição como valor, `?:` como valor, o operador vírgula e casts de mesmo tipo são todos tratados pelo avaliador de ponto flutuante (um cast de mesmo tipo é uma não-operação).

**`long double`** é o formato estendido x87 de 80 bits, o tipo real do System V, para que a biblioteca C compile sem modificação e interopere com código compilado por `gcc`: aritmética, conversões, comparações, `++/--` e atribuições compostas, retorno em `st0`, argumentos em memória alinhada a 16 bytes, globais e tabelas estáticas, literais com mantissa de 64 bits (`strtold`) e dobra de constantes em precisão estendida.

**Complexos.** Números complexos `float`, `double` e `long double` são agregados de dois reais; seus operadores e conversões são reduzidos às operações por componente; a classificação segue as regras de agregados acima.

## 6.8 Fluxo de controle

**Rótulos e saltos.** `six_encode()` usa duas passadas. Todo `JMP`/`Jcc` usa o tamanho fixo `rel32`, então o deslocamento de cada instrução é conhecido antes de resolver os alvos dos saltos, adiante ou atrás. Um rótulo sem definição no arquivo só é legítimo se declarado externo: o salto é codificado com deslocamento zero e uma relocação.

**`switch`.** O corpo é uma cadeia `OLIST` cujas *folhas* são nós `OCASE`/`ODEFAULT`, cada um com seus comandos próprios. `collectcases()` percorre esse formato numa primeira passada para atribuir um rótulo por case; emite-se uma cadeia linear de compara-e-desvia (ainda sem tabela de saltos); depois uma segunda passada emite cada rótulo seguido dos comandos do seu case — sem desvio entre um case e o próximo, então o fallthrough é grátis. A tabela de cases é um parâmetro local, de modo que um `switch` aninhado no corpo de um `case` tem a sua própria. Cada valor de case é uma expressão real (um enumerador, não só um literal). Pelo menos 128 cases por `switch` são suportados (256 no back-end Z80).

**`break`/`continue`.** Uma pilha de frames (`nest[]`) tem uma entrada por laço ou switch. `continue` procura só frames com rótulo de continue (o de um switch é ausente), então sempre mira o *laço* mais próximo. Num `do … while`, `continue` deve saltar para o *teste*, não para o topo; num `for`, para o *incremento*. `break N`/`continue N` são suportados para `N = 1`.

**`goto`.** Nomes de rótulo mapeiam preguiçosamente para ids de rótulo no primeiro uso, numa tabela por função, de modo que um `goto` adiante e um atrás se comportam do mesmo modo; rótulos têm escopo de função.

**Bitfields** (`OBITF`) são lidos com deslocamento e máscara; escritos por leitura-modificação-escrita com máscara, preservando os vizinhos.

## 6.9 Assembly inline

O front-end parseia a sintaxe GNU (`asm volatile (template : saídas : entradas : clobbers)`, a forma abreviada `::`, operandos nomeados `[nome]`, `register T v __asm__("r10")`). O `asmlower` do back-end suporta as restrições `a b c d S D r m i`, restrições de dígito (amarrar uma entrada a uma saída), `t`/`u` (pilha x87), `x` (um registrador SSE) e `N` (um imediato sem sinal de 8 bits). O template é montado pelo mesmo assembler dirigido por tabelas que tudo o mais, aceitando sintaxe AT&T (`%reg`, `$imm`, `disp(base,idx,scale)`, overrides de segmento `%fs:`, sufixos de tamanho), o prefixo `lock`, `cmpxchg/xchg/xadd/inc/dec/bsf/bsr/pause/hlt/mfence`, `in/out/ins/outs` e as instruções x87 e SSE de que a biblioteca C precisa. Os templates exatos dos atômicos, stubs de syscall, acesso ao thread pointer e rotinas `math/x86_64` da biblioteca C executam corretamente. Como RISC-V e Z80 usam o assembler compartilhado, herdam o assembly inline por suas próprias tabelas.

## 6.10 Dados, globais e inicializadores

**Layout.** Num executável autônomo, um segundo segmento `PT_LOAD` (leitura+escrita) numa base fixa guarda os dados. Todo o layout é decidido *antes* de qualquer instrução ser codificada (uma unidade de tradução), então o endereço absoluto final de cada global é uma constante conhecida quando a instrução que o referencia é montada; a forma de endereçamento `Dabs` (`[disp32]`, sem base) resolve leituras e escritas. As funções de layout são preguiçosas e idempotentes, de modo que uma função definida antes da declaração textual de um global que ela usa funciona.

**Inicializadores.** `writeinit()` grava o valor inicial de um global diretamente na imagem de dados e desce recursivamente por listas de chaves aninhadas (struct de arrays de structs, arrays esparsos); um array sem tamanho toma seu tamanho da contagem de elementos; um inicializador de string de `char a[] = "…";` copia os bytes para o array, ao passo que `char *p = "…";` grava o *endereço* do literal; o preenchimento com zeros do resto vem de graça da imagem zerada. Uma variável global `struct`/`union`/`adt` com ou sem inicializador reserva seu tamanho completo. Os elementos de uma lista de inicialização podem ser constantes, literais de string, o endereço de outro global nomeado, o endereço de um elemento de um array global (`&arr[i]`: um símbolo mais um addend), uma referência pura a um array inteiro (decaimento implícito) ou o endereço de uma função.

**Endereços e relocações em objetos.** O endereço de um dado definido no mesmo arquivo só pode ser embutido como imediato se esse arquivo for o *primeiro* do link (senão o linker desloca seus dados por uma base não nula). O compilador portanto toma o endereço como símbolo mais relocação sempre que a saída é um objeto (`nativeobjmode`, conhecido antes do parse): `dataref()` para operandos de código (a instrução carrega `.sym` em vez de um valor) e `queuedatareloc()` para bytes de dados gravados na imagem. O endereço de uma *função* guardado num slot de dados é um endereço de código, conhecido só depois da codificação; para um executável autônomo é resolvido diretamente após a codificação a partir dos deslocamentos de rótulos mais o tamanho do cabeçalho ELF; para um objeto vira uma relocação absoluta de 64 bits.

**Exportações.** Uma definição é exportada se sua linkagem é global ou externa; só `intern` (o `static` de C) é local ao arquivo. Um `extern` redundante numa definição ainda exporta. Variáveis externas são alcançadas por uma relocação simbólica (`Dabs` com símbolo).

## 6.11 Limites de implementação

Os geradores usam tabelas de tamanho fixo, dimensionadas para programas reais grandes: funções por unidade de tradução 4096; buffer de código 1 MiB; relocações 4096; rótulos 65536; instruções do assembler 2¹⁸ (uma única amálgama no estilo suckless compila para cerca de 197 500 instruções); cases de switch 128 (256 no back-end Z80). Exceder uma tabela dá um diagnóstico, nunca truncamento silencioso.

## 6.12 Uma nota sobre defeitos contra os quais o projeto precisa se proteger

Três famílias de defeito são típicas de um gerador de código, e o projeto carrega uma regra para cada: (1) *faixas implícitas* — um imediato deve ser verificado contra a união das faixas com e sem sinal da largura-alvo antes de escolher uma forma estreita (senão uma constante de 64 bits pode casar com a forma de 32 bits e virar −1 silenciosamente), e o parse de `LLONG_MIN` deve negar a magnitude em aritmética sem sinal; (2) *higiene de registradores* — as operações de registradores fixos e os avaliadores aninhados da Seção 6.2; (3) *fatos autoritativos* — Seção 5.8.
