# Parte II½ — O middle-end

# Capítulo 4A. O middle-end: a Alef IR, a redução (lowering) e a verificação

> **Onde este capítulo se encaixa.** Entre o front-end (Capítulos 3–4) e os
> back-ends (Capítulos 5–7) há uma representação intermediária, a
> **Alef IR**: todo back-end nativo gera código *somente* a partir dela.
> Este capítulo descreve essa camada. Leia-o antes da Parte III.

## 4A.1 O problema que uma IR resolve

Veja o compilador como um *pipeline* com *m* linguagens de origem de um lado
e *n* máquinas do outro. Sem uma camada intermediária compartilhada, cada
back-end precisa entender o front-end inteiro: cada tipo de nó da AST, cada
reescrita que o verificador de tipos já fez, cada caso especial de Alef *e*
de C. Com duas linguagens e oito processadores (amd64, RISC-V 64, 8080, Z80,
Z180, eZ80, R800, Z280), esse acoplamento é o custo dominante do compilador.

Uma **representação intermediária** corta o problema em dois:

```
        Alef (.l) ─┐                         ┌─► amd64
                   ├─► front-end ─► IR ─►────┼─► riscv64
           C (.c) ─┘                         └─► 8080 / Z80 / Z180 / eZ80 / R800 / Z280
```

* O front-end só precisa responder *"o que este programa significa?"*, e
  escreve a resposta na IR.
* Cada back-end só precisa responder *"como faço isto na minha máquina?"*, e
  não lê nada além da IR.

Esse é o desenho clássico de quase todo compilador de produção (GIMPLE e RTL
do GCC, LLVM IR, o SSA do compilador de Go, as listas `Prog` dos compiladores
do Plan 9). A Alef IR é propositalmente muito menor que qualquer um deles:
foi feita para ser lida, de ponta a ponta, por um aluno numa tarde
(`alef-cc/middle/ir.h` tem cerca de 400 linhas).

## 4A.2 Onde fica o código

| Arquivo | Papel |
|---|---|
| `alef-cc/middle/ir.h` | As estruturas de dados da IR: o contrato entre middle-end e back-end. |
| `alef-cc/middle/ir.c` | Construtores (`ir_function_new`, `ir_emit`, `ir_load`, …) e o *dump* textual (`ir_dump`). |
| `alef-cc/middle/lower.c` | **Redução (lowering)**: o único código que lê a AST e escreve IR. |
| `alef-cc/middle/verify.c` | O **verificador**: confere que cada função está bem formada antes que um back-end a veja. |
| `alef-cc/middle/inline.c` | *Inlining* das funções pequenas da unidade (só amd64). |
| `alef-cc/middle/opt.c` | O otimizador da IR: dobra de constantes, subexpressões comuns, slots privados, código morto (só amd64). |
| `alef-cc/backend/backend.h` | O que um back-end precisa implementar (`irfunc`, `irglobal`, `finish`, `print`). |
| `target/compilation_context.h` | O `CompilationContext` passado a cada estágio (alvo, modelo de dados, opções). |

As regras de dependência são estritas. A metade do front-end é garantida por
um teste (`make test-architecture`, `tools/check_compiler_architecture/`),
que reprova o build se algum arquivo do front-end citar um `Target`, um
`Backend`, uma arquitetura ou uma das antigas globais de estado de máquina:

```text
frontend -> TargetInfo (só o modelo de dados)
middle   -> AST do frontend (só dentro de lower.c) + IR + TargetInfo
backend  -> IR + Target + tabelas ISA
ISA      -> nenhuma camada do compilador

Frontend  -X->  Backend/Arch      (proibido)
Backend   -X->  Node / Type / Sym (proibido: o back-end nunca vê a AST)
```

A metade do back-end é garantida por construção: `backend.h` declara os tipos
da IR só como nomes `struct` opacos e nunca inclui um header do front-end.
Uma regra verificada por máquina sobrevive a refatorações; uma regra que só
vive num comentário, não. Essa já é uma boa lição em si.

## 4A.3 Decisões de projeto

A IR foi projetada a partir de uma lista curta de decisões explícitas. Cada
uma é um compromisso que vale discutir em aula.

1. **Não é SSA.** Um temporário pode ser atribuído mais de uma vez. Valores
   que se encontram num ponto de junção passam por um temporário ou por um
   slot de pilha. SSA (*static single assignment*) simplifica muitas
   otimizações, mas exige funções φ e uma passada de saída do SSA; este
   projeto escolheu primeiro correção e simplicidade, e mede antes de
   otimizar (ver 4A.8).
2. **Sem registradores, sem opcodes, sem ABI.** Nada na IR nomeia um
   registrador ou uma instrução de máquina. As *larguras* de inteiros e
   ponteiros são tipos; a largura do ponteiro vem do modelo de dados do alvo
   (`TargetInfo`); cada back-end reduz `CALL` e `RETURN` pela sua própria
   convenção de chamada.
3. **Variáveis locais moram em slots.** A redução põe toda variável local e
   todo parâmetro num *slot* de pilha e o acessa com `LOAD`/`STORE`.
   Temporários levam valores apenas dentro de uma expressão ou através de uma
   junção. Isso torna a redução trivialmente correta; promover slots a
   registradores é trabalho do back-end.
4. **Agregados moram na memória.** Um `struct`, `union` ou `aggr`/`adt` de
   Alef é manipulado por ponteiros. Um `IrAggregate` registra tamanho,
   alinhamento e as *folhas escalares* (cada campo escalar no seu
   deslocamento em bytes) — exatamente o que um back-end precisa para aplicar
   uma convenção de chamada como a classificação em *eightbytes* do System V.
5. **Uma construção que não pode ser reduzida é um erro, nunca um palpite.**
   Se `lower.c` encontra algo que não suporta, registra o motivo
   (`lower_why()`); para um back-end que gera a partir da IR isso é um erro de
   compilação. *Falhar alto, nunca gerar código errado* — o mesmo princípio da
   Seção 5.8.

## 4A.4 O vocabulário da IR

Um **módulo** possui globais, funções e descrições de agregados. Uma
**função** possui **temporários** tipados (`%0`, `%1`, …), **slots** de pilha
(`$0`, `$1`, …) e **blocos básicos** (`b0`, `b1`, …). Um bloco é uma lista
linear de **instruções** que termina numa transferência de controle.

Tipos (`IrType`):

| Tipo | Significado |
|---|---|
| `i8`, `i16`, `i32`, `i64` | inteiros; o sinal é propriedade da *operação*, não do tipo |
| `f32`, `f64` | ponto flutuante IEEE |
| `fx` | `long double` de C mais largo que `double` (o formato estendido do alvo) |
| `ptr` | um ponteiro; sua largura pertence ao modelo de dados do alvo |
| `void` | nenhum valor |

Operações (`IrOp`), agrupadas:

| Grupo | Operações |
|---|---|
| valores | `CONST`, `ADDRESS` (de um global, slot ou função), `CAST`, `NEG` |
| memória | `LOAD`, `STORE`, `COPY` (cópia de agregado), `ALLOCA` |
| aritmética | `ADD`, `SUB`, `MUL`, `DIV`, `MOD` |
| bits | `AND`, `OR`, `XOR`, `SHL`, `SHR` |
| comparação | `CMP` com um predicado (`eq`, `ne`, `lt`, `le`, `gt`, `ge`) |
| controle | `BRANCH`, `JUMP`, `SWITCH`, `RETURN`, `CALL` |
| variádicas | `VASTART`, `VAARG`, `VAEND`, `VACOPY` |
| outras | `ASM` (assembly inline GNU, guardado como escrito), `FRAME` (braços de `par` de Alef) |

O sinal (`IrSign`) é carregado apenas pelas operações cujo significado depende
dele: `DIV`, `MOD`, `SHR`, comparações de ordem e o lado inteiro de `CAST`. É
a mesma escolha do LLVM (`sdiv`/`udiv`, `icmp slt`/`icmp ult`): um padrão de
32 bits não é com nem sem sinal até que uma operação o interprete.

## 4A.5 Vendo a IR: um exemplo resolvido

O driver pode imprimir a IR de cada função que reduz: `-d R` pede ao
compilador o *dump* da IR. Tome este pequeno programa Alef:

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

```sh
build/alefc -6 -d R -S -o sum.s sum.l
```

imprime (resumido a `sum`):

```text
func export @sum(%0:i32) i32 {
	slot $0 size 4 align 4          ; n
	slot $1 size 4 align 4          ; s
	slot $2 size 4 align 4          ; i
b0:                                 ; entrada: guarda o parâmetro, s = 0, i = 1
	%1:ptr = address $0
	store.i32 %0, %1
	%2:i32 = const 0
	%3:ptr = address $1
	store.i32 %2, %3
	%4:i32 = const 1
	%5:ptr = address $2
	store.i32 %4, %5
	jump b1
b1:                                 ; teste do laço: i <= n (com sinal)
	%6:ptr = address $2
	%7:i32 = load %6
	%8:ptr = address $0
	%9:i32 = load %8
	%10:i32 = cmp.le.s %7, %9
	br %10, b2, b4
b2:                                 ; corpo: s += i
	%11:ptr = address $1
	%12:i32 = load %11
	%13:ptr = address $2
	%14:i32 = load %13
	%15:i32 = add %12, %14
	store.i32 %15, %11
	jump b3
b3:                                 ; passo: i++
	%16:ptr = address $2
	%17:i32 = load %16
	%18:i32 = const 1
	%19:i32 = add %17, %18
	store.i32 %19, %16
	jump b1
b4:                                 ; saída
	%20:ptr = address $1
	%21:i32 = load %20
	ret %21
}
ir: 2 lowered, 0 fell back
```

(Os comentários com `;` foram acrescentados para este livro; o dump real não
os tem.)

O que observar, na ordem em que o aluno costuma descobrir:

* O laço `for` virou **quatro blocos básicos**: entrada, teste, corpo, passo,
  mais o bloco de saída. É a tradução de livro-texto de fluxo de controle
  estruturado para um grafo de fluxo de controle (CFG).
* Todo acesso a variável é um `address` seguido de `load` ou `store`. É a
  decisão 3 da Seção 4A.3 em ação: a IR é deliberadamente ingênua.
* A comparação é `cmp.le.s`: menor-ou-igual *com sinal*, porque `i` e `n` são
  `int`.
* Nada diz "registrador", "`eax`" ou "`a0`".

A mesma IR vira então três programas muito diferentes. No amd64
(`alefc -6 -S`) o back-end mantém `s`, `i` e `n` nos registradores
preservados pelo chamado `r12`, `rbx` e `r13`; no RISC-V
(`--target=riscv64-linux -S`) o seletor carrega e grava pelo frame; no Z80
(`--target=z80-cpm -S`) um `int` de 16 bits mora em pares de registradores e
em células `(ix+d)` do frame, e a comparação vira `sbc hl,de` seguida de um
teste de sinal/overflow. Um significado, três máquinas: esse é o objetivo de
uma IR.

> **Exercício.** Compile o mesmo arquivo com `--target=z80-cpm -o SUM.COM` e
> execute-o no emulador CP/M incluído (`build/cpm SUM.COM`). Depois troque
> `int` por `lint` (o `long` de Alef) e compare o assembly Z80: o que acontece
> com o laço quando as variáveis não cabem mais num par de registradores?

## 4A.6 Redução: da AST para a IR

`alef-cc/middle/lower.c` é o único leitor da AST nas camadas de middle-end e
back-end. Sua estrutura acompanha a gramática:

* **Expressões** são reduzidas recursivamente e devolvem o temporário que
  guarda seu valor. Uma atribuição composta como `*p += x` avalia o l-value
  `*p` exatamente uma vez — propriedade fácil de quebrar quando cada
  back-end percorre a AST por conta própria, e que a IR garante num único
  lugar, para todos os alvos.
* **Comandos** criam blocos e desvios. `break` e `continue` (inclusive o
  `break N` de Alef) são resolvidos com uma pilha de registros de laço
  (`struct Loop`); rótulos, com uma tabela indexada pelo símbolo do rótulo.
* **A concorrência de Alef** (`proc`, `task`, `chan`, `alt`, `par`) é reduzida
  a chamadas à biblioteca de runtime `libalef` (Capítulo 11). Um braço de
  `par` vira uma função de IR separada cujas variáveis locais moram no frame
  da função que o contém (`IrFunction.frameof` e a operação `FRAME`).
* **Recursos exclusivos de C** — funções variádicas, `alloca`, assembly inline
  GNU, `__attribute__((constructor))`, aliases, visibilidade — têm
  representações explícitas na IR, em vez de casos especiais nos back-ends.
* **Verificações de comportamento indefinido** de `-fsanitize=undefined` são
  inseridas aqui, durante a redução, apenas para fontes C: testes de overflow,
  de ponteiro nulo e de alinhamento, verificações de limites viram desvios
  comuns da IR para chamadas ao runtime `__ubsan_handle_*`.

## 4A.7 Verificação

Antes que qualquer back-end veja um módulo, `ir_verify()` (`verify.c`) o
confere: todo operando se refere a um temporário existente e do tipo certo,
todo bloco termina num terminador, todo alvo de desvio pertence à mesma
função, os agregados citados por chamadas pertencem ao módulo, alinhamentos
são potências de dois, e assim por diante. Uma falha é um erro interno do
compilador com mensagem precisa — o equivalente na IR de uma asserção, mas
para uma estrutura de dados inteira.

Verificadores são baratos de escrever e pegam bugs no momento em que uma
passada quebra as invariantes, e não três passadas depois, num programa que
trava. O LLVM roda seu verificador entre passadas nos builds de depuração
pelo mesmo motivo.

## 4A.8 Da IR ao código de máquina: o lado do back-end

Um back-end implementa o descritor `Backend` de `alef-cc/backend/backend.h`:

```c
struct Backend {
	TargetArchId arch;
	int  (*irsupports)(const CompilationContext*, const struct IrFunction*);
	void (*irfunc)(const CompilationContext*, const struct IrFunction*);
	void (*irglobal)(const CompilationContext*, const struct IrGlobal*);
	void (*finish)(const CompilationContext*, const struct IrModule*, char*);
	void (*print)(const CompilationContext*, const struct IrModule*, char*);
	void (*toplevelasm)(const CompilationContext*, const char*);
};
```

`backend.c` é o *registro*: o único arquivo que sabe quais back-ends um dado
build do compilador contém (selecionados pelos descritores de produto em
`products/*.mk`, Seção 5.9).

Como a redução é deliberadamente ingênua, os primeiros seletores baseados em
IR produziam código cerca de 2,4× maior que o antigo seletor sobre a AST no
amd64 (cerca de 2× no Z80). O projeto então reduziu esse custo em passos
pequenos e medidos — sem mudar a IR nem o contrato `Backend`:

| Marco | `.text` do `alef-cc` auto-hospedado | `.text` de `tests/native` (161 programas) |
|---|---|---|
| Primeiro seletor sobre a IR (referência) | 4.233.889 | 215.298 |
| Etapa 1: rematerialização e endereçamento direto de slots | 2.970.538 (−29,8%) | 154.090 (−28,4%) |
| Etapa 2: valor em registrador, fusão `cmp`/`jcc`, *fallthrough* | 2.316.350 (−45,3%) | 134.726 (−37,4%) |
| Etapa 3: variáveis locais em registradores preservados pelo chamado | 2.002.941 (−52,7%) | 124.924 (−42,0%) |

| `tests/bench/bench.c` (tempo de CPU de usuário) | tempo |
|---|---|
| Etapa 2 (antes da alocação de locais) | 0,63 s |
| Etapa 3 | 0,32 s |
| `gcc -O0`, mesma máquina | 0,23 s |

No RISC-V, só a rematerialização reduziu o `.text` dos 143 programas de teste
nativos de 137.283 para 105.923 bytes (−22,8%). Os comandos que produzem esses
números fazem parte do build: `make measure-code-size` e `make measure-speed`.

Depois disso o back-end amd64 ganhou mais cinco passos, nesta ordem no
pipeline:

1. ***Inlining*** (`ir_inline()`). A chamada direta de uma função `static`
   pequena, já vista na unidade, é trocada pelo corpo dela. Funções
   variádicas, recursão, assembly inline, `alloca`, `setjmp` e agregados
   passados por valor continuam sendo chamadas.
2. **Otimização da IR** (`ir_optimize()`). Constantes são dobradas; uma
   expressão pura calculada duas vezes *no mesmo bloco* é calculada uma só;
   um slot cujo endereço nunca escapa é trocado pelo último valor gravado
   nele; o que ninguém lê é removido. As leituras de qualquer outra memória
   ficam, porque a IR não diz quais são `volatile`.
3. **Imediatos.** Uma constante que cabe num campo de 32 bits com extensão de
   sinal é codificada na própria instrução.
4. **Endereços indexados.** `base + índice*escala + deslocamento` vira o
   operando de memória.
5. ***Peephole*** (`peep.c`). Cópias, recargas de uma palavra do frame que
   ainda está em registrador e movimentos mortos saem da cadeia de instruções.

`make measure-speed` executa os programas de `tests/bench/` e confere o que
eles imprimem. Tempo de CPU de usuário, mesma máquina:

| Programa | antes destes passos | depois |
|---|---|---|
| `bench` | 0,313 s | 0,151 s |
| `fib` | 0,169 s | 0,102 s |
| `hash` | 0,119 s | 0,035 s |
| `matmul` | 0,094 s | 0,021 s |
| `nbody` | 0,138 s | 0,053 s |
| `primes` | 0,079 s | 0,026 s |
| `sort` | 0,156 s | 0,053 s |
| `tree` | 0,135 s | 0,102 s |

Duas técnicas do amd64 valem o estudo no código-fonte, porque são material de
livro-texto implementado em poucas centenas de linhas:

* **Redução de `switch`.** Depois de coletar todos os rótulos `case`, o
  back-end amd64 escolhe uma tabela de saltos quando há ao menos quatro casos
  constantes, a faixa tem no máximo 1024 posições e ao menos 50% delas estão
  ocupadas. O valor é normalizado pelo menor caso e conferido com uma única
  comparação *sem sinal* (que também rejeita valores abaixo da faixa). Cada
  entrada da tabela é um `jmp rel32` de cinco bytes, de modo que não são
  necessárias relocações de dados. Caso contrário, mantém-se a cadeia linear
  `cmp`/`je`. `make test-switch-lowering` confere as duas decisões; num
  `switch` de 70 casos o objeto encolheu 15% e o número de instruções `cmp`
  caiu de 71 para 2.
* **Liveness e spilling.** Antes da codificação, o fluxo de instruções amd64
  ("Six", `six.h`) executa uma análise de *liveness* para trás, em ponto
  fixo, sobre seu CFG: cada instrução registra máscaras `use`, `def`,
  `livein` e `liveout` para os bancos de registradores gerais e XMM; chamadas
  modelam os registradores de argumento do System V e os registradores
  destruídos pela chamada; assembly inline é uma barreira conservadora.
  Valores vivos através de uma operação com registrador fixo são salvos
  explicitamente (pares `push`/`pop` balanceados para registradores gerais,
  slots de 8 bytes na pilha para XMM — o amd64 não tem `push` de XMM), e o
  gerador prova, em cada fronteira de função, que o saldo de *spills* é zero.

## 4A.9 Como a IR é testada

| Teste | O que verifica |
|---|---|
| `tests/ir/<nome>.{l,c}` + `<nome>.ir` | *Arquivos dourados*: o dump de um fonte deve ser exatamente igual à IR esperada. Um nome com `.z80.` é reduzido para o modelo de dados de 16 bits. |
| varredura de `tests/native`, `tests/c99`, `samples` | todo fonte é reduzido sem *fallback*, sem falha do verificador e sem travar |
| `tests/ir/abi`, `tests/ir/abi-wide` | chamador e chamado compilados um pela IR e o outro pelo compilador C do host, ligados e executados juntos: uma verificação independente da convenção de chamada |
| `tests/unit/test_ir.c` | testes unitários da própria biblioteca da IR |

Tudo isso roda com `make test-ir` (e como parte de `make test`).

## 4A.10 Resumo e leituras adicionais

* A IR é o contrato entre "o que o programa significa" e "como uma máquina o
  faz"; é pequena, tipada, não é SSA e não contém conceitos de máquina.
* A redução (`lower.c`) é o único leitor da AST; a verificação (`verify.c`)
  protege todo back-end de entradas malformadas.
* A otimização foi acrescentada *depois* da correção, em passos medidos,
  dentro dos back-ends.

Leituras sugeridas: A. Aho, M. Lam, R. Sethi, J. Ullman, *Compiladores:
Princípios, Técnicas e Ferramentas*, 2ª ed., capítulos 6 (código
intermediário) e 8–9 (geração de código, análise de fluxo de dados);
K. Cooper, L. Torczon, *Construindo Compiladores*, capítulo 5
(representações intermediárias).

> **Exercícios.**
> 1. Escreva uma função C de três linhas com um `if`/`else` e preveja sua IR
>    antes de rodar `alefc -6 -d R -S`. Onde você errou?
> 2. Encontre, em `lower.c`, onde `break N` é resolvido. Por que é preciso uma
>    pilha de laços, e não uma única variável "laço atual"?
> 3. A IR não é SSA. Pegue o dump de `sum` acima e reescreva-o à mão em forma
>    SSA. Onde você precisa de funções φ?
> 4. Introduza um bug proposital: pule o verificador e quebre uma invariante
>    em `lower.c`. Qual teste falha primeiro, e a que distância da causa?
