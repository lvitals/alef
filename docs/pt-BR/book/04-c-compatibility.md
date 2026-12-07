# Capítulo 4. Alef como superconjunto de C: mecanismos de compatibilidade

Aceitar C real é um requisito de projeto (Seção 1.1). O critério prático é simples: programas C grandes, escritos sem pensar nesta toolchain — a biblioteca C musl, o próprio fonte da toolchain, aplicações reais — precisam compilar *sem modificação*. Este capítulo cataloga as construções de C que o front-end suporta, as diferenças semânticas entre os modos e a forma como cada mecanismo é implementado. Quando um mecanismo tem uma justificativa que vale registrar, ela é dada.

## 4.1 Correspondência de noções básicas

| C | Alef |
|---|---|
| `struct` | `aggr` (sinônimo) |
| `union` | `union` |
| `char` | `byte` (sinônimo) |
| `double` | `float` (em Alef `float` é o tipo de 64 bits; no modo C `double` é o de 64 bits e `float` é o de 32) |
| `_Bool` | `byte` |
| `enum` | `set`/enumeração |
| `long long` | fundido em `lint` |
| combinações de `unsigned`, `signed`, `short`, `long`, com ou sem `int`/`char`, em qualquer ordem (`char unsigned`, `long unsigned int`) | mapeadas nos tipos fundidos |

`bool`/`true`/`false` vêm do header `<stdbool.h>` da libc em uso. `offsetof` e as demais macros padrão são as dos headers de sistema reais.

## 4.2 Construções de tipos e declarações

* **Struct/union/enum em todas as formas.** Referência a uma tag declarada (`struct Tag`), declarações opacas ou incompletas (`struct Tag;`, `struct Tag *campo;`), definições com ou sem tag, formas anônimas, `typedef struct Tag {…} Alias;`, `typedef struct Tag Alias;` antes de o corpo existir, um `union {…} nome;` nomeado como membro, `struct {…} nome[N]` declarada e instanciada juntas, e tag e variável de mesma grafia (`union sa {…} sa;`).
* **Qualificadores** `const`, `volatile`, `register`, `static`, `restrict`/`__restrict`/`__restrict__`, `inline`/`__inline`, `_Noreturn` são aceitos em qualquer ordem, repetição e posição (inclusive em declarações locais) e ignorados: constância não faz parte da identidade de um tipo, e a checagem de const-correctness está fora do escopo. `static` no escopo de arquivo *não* é ignorado: dá linkagem interna (Seção 10.5).
* **Typedefs de tipo de função** e membros ponteiro-para-função, chamados com ou sem `*` explícito (`z->reader(…)`, `(*z->reader)(…)`); funções que retornam ponteiro para função, declaradas e definidas (`void (*sel(int))(int) {…}`); parênteses redundantes em torno do nome do declarador.
* **Arrays.** Arrays multidimensionais; `T (*p)[N]`; `char (*)[N]` abstrato ou nomeado; decaimento de array para ponteiro; `&array` tem tipo ponteiro-para-array; parâmetros de colchetes vazios (`int f(T a[])`) como ponteiro; parâmetros de array anônimos (`double erand48(unsigned short [3]);`); parâmetros `[static N]` e `[restrict]`; arrays incompletos tentativos (`static T tab[];`) completados depois; tipos array com tamanho por expressão constante (inclusive um ternário constante como `sizeof(long)==8?14:9`, que `rewrite()` dobra); `sizeof(T[n])` calculado em tempo de execução para um `T[n]` de tamanho variável.
* **Arrays de tamanho variável.** `T a[n]` com `n` em tempo de execução, com `sizeof` avaliado em tempo de execução e alocação na pilha; aritmética sobre ponteiro para VLA (`char (*p)[width]`) escala pelo tamanho de linha em tempo de execução.
* **Declarações de função.** Listas de protótipos (`static double f(double), g(double);`); a forma K&R de parâmetros não especificados `T f();` (compatível com um protótipo posterior; no modo C significa "sem informação", em Alef continua `f(void)`); funções variádicas (Capítulo 6); protótipos `extern` realmente emitidos.
* **Caracteres e strings largos**: `L"…"` com `wchar_t` de 4 bytes.
* **Literais.** Sufixos inteiros, sufixos de float, constantes float hexadecimais, concatenação de strings adjacentes, literais `long double` com mantissa de 64 bits.

## 4.3 Inicialização e expressões

* **Literais compostos** para structs, unions e arrays (`(struct S){…}`, `(int[]){…}`, `(struct S[]){…}`), como valores e como l-values (`&(T){…}`), com `.membro`, `->` e subscrito: `(T[3]){…}[i]`. Literais compostos de array com tamanho por expressão constante (`(long[N/(8*sizeof(long))]){…}`) e `&(T[N]){…}`.
* **Inicializadores designados** de profundidade arbitrária (`.a.b[2].c = v`), com fusão de designadores do mesmo campo; arrays esparsos.
* **Declarações misturadas com comandos**, e declarações no cabeçalho do `for` (`for (int i = 0; …)`).
* **O operador vírgula** como comando, em `return a, b;`, em `for` e em condições de `while`/`if`, em operandos entre parênteses, resolvido contra a tupla de Alef pelo mecanismo da Seção 3.7.3.
* **`switch` com comandos rotulados**, `case` e `default` como comandos rotulados em qualquer lugar (dispositivo de Duff; `else case 's':`), inclusive mais de 64 (na prática 256) cases num mesmo `switch`.
* **`goto` e rótulos** com escopo de função; um `goto` adiante funciona porque os rótulos são alocados preguiçosamente por nome.
* **Expressão-comando** `({ … })` (extensão GNU) *não* é suportada; `_Alignas`, `_Alignof`, `_Static_assert`, `_Generic` não foram confirmados contra headers reais.
* **Ternário** com ramos ponteiro, `0` e `void*`.

## 4.4 Bitfields

Bitfields, nomeados e anônimos, usam o layout System V: bit menos significativo primeiro, sem nunca cruzar a unidade de armazenamento do tipo declarado. O acesso é reduzido no back-end, a partir de um nó de árvore dedicado (`OBITF`), a deslocamentos e máscaras; leituras, escritas, atribuições compostas e `++`/`--` preservam os campos vizinhos. Nenhuma instrução de máquina nova é necessária.

## 4.5 Números complexos

`_Complex` para `float`, `double` e `long double` é um par `{__re, __im}` do tipo real correspondente. O compilador fornece `__builtin_complex`, `__builtin_cimag`, os operadores `+ - * /` e `==`, atribuição composta e conversões implícitas (atribuição, argumento, `return`); `long double _Complex` passa em memória e retorna em `st0` (real) e `st1` (imaginário) como na ABI System V. As macros auxiliares de complexos da libc usam os builtins do compilador.

## 4.6 Extensões GNU que headers e bibliotecas reais exigem

* **`__attribute__((…))`** é reconhecido em qualquer posição de declarador; a maioria dos atributos é descartada, mas `weak` e `alias` têm semântica real: um símbolo fraco é registrado como tal no formato de objeto e o linker deixa uma definição forte vencer uma fraca em qualquer ordem (o idioma `weak_alias` da musl depende disso).
* **`typeof`/`__typeof__`** (usado por `weak_alias`), **`__extension__`** (aceito e ignorado).
* **`__builtin_va_list`** e `va_start`/`va_arg`/`va_end`/`va_copy`: o tipo é pré-registrado como um nome de tipo que denota o mesmo agregado System V de 24 bytes (register-save-area) que o próprio compilador constrói para `va_list`, então `typedef __builtin_va_list va_list;` num header real simplesmente funciona. `va_list` usado como *parâmetro* decai para ponteiro (sua definição em C é um array de uma struct).
* **Assembly inline** na sintaxe GNU (Capítulo 6, Seção 6.9): `asm volatile (template : saídas : entradas : clobbers)`, `::`, operandos `[nome]`, `register T v __asm__("r10")`.
* **`_Noreturn`** é aceito e ignorado.
* Pragmas e `_Pragma` são ignorados.

## 4.6a Seleção do padrão de linguagem (`-std=`)

`alefc -std=<padrão>` (ou `ALEFC_CSTD`, padrão `gnu17`) seleciona o dialeto de C de um fonte `.c`. O valor vai ao pré-processador (então `__STDC_VERSION__` é coerente) e ao front-end. Aceitos: `c89`/`c90`/`iso9899:1990`, `c99`, `c11`, `c17`/`c18`, `c23`/`c2x` e as formas `gnuNN`; qualquer outro valor é erro.

| Recurso | `c89` | `c99` | `c11`/`c17` | `gnuNN` |
|---|---|---|---|---|
| palavras-chave `inline`, `restrict` | identificadores | palavras-chave | palavras-chave | palavras-chave |
| `_Generic`, `_Static_assert`, `_Alignof`, `_Noreturn` | rejeitados | rejeitados | aceitos | aceitos |
| `__alignof__`, `__typeof__`, grafias GNU | aceitos | aceitos | aceitos | aceitos |
| recursos de C23 | — | — | — | só pré-processador (aviso) |

Os modos estritos `cNN` recusam uma palavra-chave introduzida depois do padrão escolhido, em vez de aceitar em silêncio o dialeto mais novo (um compilador ISO só avisaria com `-pedantic`; aqui é erro). `c23` seleciona apenas o pré-processador: `typeof`, `nullptr`, `constexpr`, `[[atributos]]` e `__builtin_c23_va_start` não estão implementados e o driver avisa. A suíte roda todo programa C sob `c11`, `c17`, `gnu11`, `gnu99` e `c99` (pulando, em `c99`, os programas que usam recursos de C11) e verifica que as rejeições dos modos estritos acima são diagnosticadas.

## 4.7 Diferenças semânticas entre os modos

**Larguras de float.** Em fontes `.l`, `float` tem 64 bits, preservando o significado de programas Alef existentes. Em fontes `.c`, `float` é IEEE de precisão simples (o tipo `TSFLOAT`), calculado em instruções SSE de precisão simples e promovido a `double` em chamadas variádicas; `double` tem 64 bits e `long double` tem 80 bits (x87).

**Palavras reservadas.** No modo C os seguintes são identificadores comuns: `alt`, `proc`, `task`, `par`, `become`, `rescue`, `alloc`, `unalloc`, `zerox`, `tuple`, `chan`, `private` e os nomes fundidos. Código real os usa (`size_t *alt`, `char proc[…]`, `struct task`). `raise` é identificador quando seguido diretamente de `(` (a função C), comando caso contrário.

**Espaço de nomes de tags.** Descrito na Seção 3.5.

**Linkagem.** O `static` de C mapeia para o `intern` de Alef (local ao arquivo); `extern` numa *definição* (`extern int api_push(…) {…}`, que macros de exportação de API costumam produzir) é redundante e deve ainda assim contar como definição exportada.

**Semântica de chamada de função.** No modo C uma lista de parâmetros vazia é não especificada, não `void`. Chamadas a funções sem protótipo passam argumentos com as promoções padrão.

## 4.8 Um exemplo trabalhado de atrito entre front-end e linguagem

`struct stat` (uma tag) e `stat()` (uma função) compartilham grafia no POSIX. Na tabela de símbolos unificada de Alef a primeira declaração marca o símbolo como tipo; a chamada posterior `att = stat(*arg, &sb);` começa, depois do `(`, com `*arg`, que se parece exatamente com o declarador de ponteiro para função `Tipo (*nome)(…)`, e uma heurística do lexer que reconhecia esse formato a lia como declaração. Um `struct statvfs stat;` local tinha a mesma causa raiz. Cada caso teve um reparo local; o reparo estrutural é a tabela de tags separada da Seção 3.5, depois da qual todos funcionam por construção. O exemplo ilustra o princípio geral deste capítulo: *um recurso de compatibilidade implementado como reconhecimento de um padrão de tokens é um passivo; o recurso deveria ser uma propriedade das tabelas de símbolos e dos escopos.*
