# C99 — Lista Completa da Linguagem e Biblioteca Padrão

> **O que é esta página.** Uma lista de verificação de tudo o que o padrão
> C99 (ISO/IEC 9899:1999) define — linguagem e biblioteca — usada para
> auditar quanto de C o `alefc` aceita. É um mapa, não um tutorial: para o
> significado de cada item, leia o padrão ou um livro de C. Para como o
> `alefc` trata fontes C, veja o Capítulo 4 do livro (*Alef como
> superconjunto de C*).


## 1. Estrutura geral da linguagem

C99 define:

- modelo léxico
- tipos
- objetos
- valores
- expressões
- declarações
- statements
- funções
- armazenamento
- escopo
- linkage
- conversões
- preprocessador
- comportamento da implementação
- biblioteca padrão
- ambiente hosted
- ambiente freestanding

## 2. Elementos léxicos

### 2.1 Caracteres fonte

C99 define um conjunto básico de caracteres contendo:

- letras maiúsculas `A-Z`
- letras minúsculas `a-z`
- dígitos `0-9`
- espaço
- tabulação
- newline
- caracteres de pontuação
- caracteres usados pela sintaxe

### 2.2 Identificadores

Características:

- case-sensitive
- podem conter letras
- podem conter dígitos
- podem conter `_`
- não podem começar com dígito
- podem usar universal character names
- possuem regras de significância mínima impostas à implementação

## 3. Palavras-chave C99

```text
auto
break
case
char
const
continue
default
do
double
else
enum
extern
float
for
goto
if
inline
int
long
register
restrict
return
short
signed
sizeof
static
struct
switch
typedef
union
unsigned
void
volatile
while
_Bool
_Complex
_Imaginary
```

## 4. Comentários

- `/* ... */`
- `// ...`

## 5. Tokens

C99 reconhece:

- keywords
- identifiers
- constants
- string literals
- operators
- punctuators
- preprocessing tokens
- header names

## 6. Constantes inteiras

Bases:

- decimal
- octal
- hexadecimal

Sufixos:

- `u`
- `U`
- `l`
- `L`
- `ul`
- `UL`
- `ll`
- `LL`
- `ull`
- `ULL`

## 7. Constantes floating-point

- decimal
- notação científica
- hexadecimal
- expoente decimal `e`/`E`
- expoente binário `p`/`P`
- sufixos `f`, `F`, `l`, `L`

## 8. Character constants

- caracteres simples
- wide characters
- escapes
- escapes octais
- escapes hexadecimais
- universal character names

## 9. String literals

- strings normais
- wide strings
- concatenação automática
- escape sequences
- terminação por caractere nulo

## 10. Escape sequences

```text
\a
\b
\f
\n
\r
\t
\v
\\
\'
\"
\?
```

Também:

- escapes octais
- escapes hexadecimais
- universal character names

## 11. Universal Character Names

```text
\uXXXX
\UXXXXXXXX
```

## 12. Tipos fundamentais

### Inteiros

```text
_Bool
char
signed char
unsigned char
short
signed short
unsigned short
int
signed int
unsigned int
long
signed long
unsigned long
long long
signed long long
unsigned long long
```

### Floating-point

```text
float
double
long double
```

### Complexos

```text
float _Complex
double _Complex
long double _Complex
```

Suporte opcional:

```text
_Imaginary
```

### Void

```text
void
```

## 13. Tipos derivados

- ponteiros
- arrays
- arrays multidimensionais
- variable length arrays
- funções
- ponteiros para funções
- structs
- unions
- enums
- tipos incompletos
- flexible array members

## 14. Enumerações

- `enum`
- valores automáticos
- valores explícitos
- constantes inteiras

## 15. Structures

Suporte a:

- membros de tipos distintos
- estruturas aninhadas
- ponteiros para estruturas
- estruturas autorreferenciadas
- arrays dentro de estruturas
- bit-fields
- flexible array members
- inicialização
- atribuição de estruturas
- retorno de estruturas por função

## 16. Unions

Características:

- membros compartilham a mesma área de armazenamento
- tamanho suficiente para o maior membro
- alinhamento adequado
- inicialização
- acesso a membros

## 17. Bit-fields

Suportam:

- largura limitada
- campos sem nome
- campos de largura zero

## 18. Flexible Array Members

O último membro de uma `struct` pode ser um array sem tamanho explícito.

## 19. Arrays

- tamanho constante
- arrays multidimensionais
- arrays de structs
- arrays de ponteiros
- arrays como parâmetros
- inicialização
- designated initializers

## 20. Variable Length Arrays

- tamanho determinado em runtime
- escopo de bloco
- uso em parâmetros
- `sizeof` em runtime

## 21. Ponteiros

- pointer to object
- pointer to function
- pointer to pointer
- pointer to array
- pointer to incomplete type
- `void *`
- obtenção de endereço
- dereference
- aritmética
- comparação
- subtração
- conversões

## 22. Ponteiros para funções

Permitem:

- callbacks
- tabelas de funções
- dispatch
- funções como argumentos

## 23. Tipos incompletos

Incluem:

- `void`
- arrays de tamanho desconhecido
- `struct` declarada mas não definida
- `union` declarada mas não definida

## 24. typedef

Pode criar alias para:

- tipos básicos
- structs
- unions
- enums
- pointers
- arrays
- function types

## 25. Type qualifiers

```text
const
volatile
restrict
```

## 26. Storage-class specifiers

```text
auto
register
static
extern
typedef
```

## 27. Storage duration

- static storage duration
- automatic storage duration
- allocated storage duration

## 28. Linkage

- external linkage
- internal linkage
- no linkage

## 29. Scope

- file scope
- block scope
- function scope
- function prototype scope

## 30. Lvalues e objetos

- lvalues
- modifiable lvalues
- function designators
- objetos
- valores
- endereço
- alinhamento
- lifetime

## 31. Integer promotions

Tipos inteiros menores podem ser promovidos para:

- `int`
- `unsigned int`

## 32. Usual arithmetic conversions

Regras entre:

- signed
- unsigned
- integer
- floating-point
- complex

## 33. Conversões implícitas

- integer conversion
- floating conversion
- integer-to-floating
- floating-to-integer
- array-to-pointer
- function-to-pointer
- pointer conversion
- qualification conversion
- boolean conversion

## 34. Casts

Conversões explícitas entre tipos compatíveis e conversíveis.

## 35. Operadores postfix

```text
[]
()
.
->
++
--
```

## 36. Operadores unários

```text
++
--
&
*
+
-
~
!
sizeof
```

## 37. Operadores multiplicativos

```text
*
/
%
```

## 38. Operadores aditivos

```text
+
-
```

## 39. Shift operators

```text
<<
>>
```

## 40. Relational operators

```text
<
>
<=
>=
```

## 41. Equality operators

```text
==
!=
```

## 42. Bitwise operators

```text
&
^
|
~
<<
>>
```

## 43. Logical operators

```text
&&
||
!
```

Com short-circuit em `&&` e `||`.

## 44. Operador condicional

```text
?:
```

## 45. Assignment operators

```text
=
*=
/=
%=
+=
-=
<<=
>>=
&=
^=
|=
```

## 46. Operador vírgula

```text
,
```

## 47. sizeof

- tamanho de tipos
- tamanho de objetos
- retorna `size_t`
- pode ser avaliado em runtime para VLA

## 48. Precedência de operadores

Do maior para o menor:

- postfix
- unary
- multiplicative
- additive
- shift
- relational
- equality
- bitwise AND
- bitwise XOR
- bitwise OR
- logical AND
- logical OR
- conditional
- assignment
- comma

## 49. Sequenciamento

C99 usa o conceito de sequence points.

## 50. Ordem de avaliação

Nem sempre é definida. Em chamadas de função, por exemplo, a ordem de avaliação dos argumentos pode ser não especificada.

## 51. Categorias de comportamento

- defined behavior
- undefined behavior
- unspecified behavior
- implementation-defined behavior
- locale-specific behavior

## 52. Statements

Categorias:

- labeled
- compound
- expression
- selection
- iteration
- jump

## 53. Compound statement

Blocos `{ ... }` com declarações e statements misturados.

## 54. Expression statement

Inclui expressões terminadas por `;` e statement vazio.

## 55. if

- `if`
- `if ... else`
- condicionais aninhadas

## 56. switch

- `switch`
- `case`
- `default`
- fall-through

## 57. Loops

- `while`
- `do ... while`
- `for`

## 58. for

C99 permite:

- expressão de inicialização
- declaração na inicialização
- expressão de condição
- expressão de incremento
- componentes opcionais

## 59. Jump statements

- `goto`
- `continue`
- `break`
- `return`

## 60. Labels

- labels definidos pelo usuário
- `case`
- `default`

## 61. Funções

- declarações
- definições
- prototypes
- parameters
- return values
- `void`
- recursion
- static functions
- external functions
- inline functions
- variadic functions
- function pointers

## 62. Function prototypes

Permitem verificação de tipos dos argumentos.

## 63. void parameter list

`func(void)` significa explicitamente nenhum parâmetro.

## 64. Variadic functions

- parâmetro `...`
- uso com `<stdarg.h>`

## 65. inline

- `inline`
- `static inline`
- `extern inline`

## 66. main

Em ambiente hosted, formas padrão incluem:

- `int main(void)`
- `int main(int argc, char *argv[])`

## 67. Inicialização

- escalar
- arrays
- structs
- unions
- aninhada
- parcial
- zero implícito
- designated initializers

## 68. Designated Initializers

- `.member`
- `[index]`
- combinação de designadores
- inicialização fora da ordem original

## 69. Compound Literals

- structs
- unions
- arrays
- file scope
- block scope

## 70. Preprocessador C99

Diretivas:

```text
#include
#define
#undef
#if
#ifdef
#ifndef
#elif
#else
#endif
#line
#error
#pragma
```

## 71. Macros

- object-like macros
- function-like macros
- macros variádicas
- stringification
- token pasting

## 72. Operadores do preprocessador

```text
#
##
defined
```

## 73. Macros variádicas

- `...`
- `__VA_ARGS__`

## 74. Conditional preprocessing

- `#if`
- `#ifdef`
- `#ifndef`
- `#elif`
- `#else`
- `#endif`
- `defined`

## 75. Inclusão de arquivos

- `#include <...>`
- `#include "..."`

## 76. Pragmas

- `#pragma`
- `_Pragma`

## 77. Predefined macros

```text
__FILE__
__LINE__
__DATE__
__TIME__
__STDC__
__STDC_VERSION__
__STDC_HOSTED__
```

C99:

```text
__STDC_VERSION__ == 199901L
```

Macros condicionais possíveis:

```text
__STDC_IEC_559__
__STDC_IEC_559_COMPLEX__
__STDC_ISO_10646__
```

## 78. Hosted environment

Fornece:

- implementação completa da linguagem
- entrada por `main`
- biblioteca padrão exigida para ambiente hosted

## 79. Freestanding environment

Voltado para:

- kernels
- firmware
- bootloaders
- sistemas embarcados
- bare metal

## 80. Biblioteca padrão C99

Headers:

```text
assert.h
complex.h
ctype.h
errno.h
fenv.h
float.h
inttypes.h
iso646.h
limits.h
locale.h
math.h
setjmp.h
signal.h
stdarg.h
stdbool.h
stddef.h
stdint.h
stdio.h
stdlib.h
string.h
tgmath.h
time.h
wchar.h
wctype.h
```

## 81. assert.h

- `assert`
- `NDEBUG`

## 82. complex.h

Macros/tipos:

```text
complex
imaginary
I
_Complex_I
_Imaginary_I
```

Funções:

```text
cacos cacosf cacosl
casin casinf casinl
catan catanf catanl
ccos ccosf ccosl
csin csinf csinl
ctan ctanf ctanl

cacosh cacoshf cacoshl
casinh casinhf casinhl
catanh catanhf catanhl
ccosh ccoshf ccoshl
csinh csinhf csinhl
ctanh ctanhf ctanhl

cexp cexpf cexpl
clog clogf clogl

cpow cpowf cpowl
csqrt csqrtf csqrtl

cabs cabsf cabsl
carg cargf cargl
cimag cimagf cimagl
conj conjf conjl
cproj cprojf cprojl
creal crealf creall
```

## 83. ctype.h

```text
isalnum
isalpha
isblank
iscntrl
isdigit
isgraph
islower
isprint
ispunct
isspace
isupper
isxdigit
tolower
toupper
```

## 84. errno.h

```text
errno
EDOM
EILSEQ
ERANGE
```

## 85. fenv.h

Tipos:

```text
fenv_t
fexcept_t
```

Exceptions:

```text
FE_DIVBYZERO
FE_INEXACT
FE_INVALID
FE_OVERFLOW
FE_UNDERFLOW
FE_ALL_EXCEPT
```

Rounding modes:

```text
FE_DOWNWARD
FE_TONEAREST
FE_TOWARDZERO
FE_UPWARD
```

Funções:

```text
feclearexcept
fegetexceptflag
feraiseexcept
fesetexceptflag
fetestexcept
fegetround
fesetround
fegetenv
feholdexcept
fesetenv
feupdateenv
```

## 86. float.h

Macros gerais:

```text
FLT_RADIX
FLT_ROUNDS
FLT_EVAL_METHOD
DECIMAL_DIG
```

Família `FLT_*`:

```text
FLT_MANT_DIG
FLT_DIG
FLT_MIN_EXP
FLT_MIN_10_EXP
FLT_MAX_EXP
FLT_MAX_10_EXP
FLT_MAX
FLT_EPSILON
FLT_MIN
```

Família `DBL_*`:

```text
DBL_MANT_DIG
DBL_DIG
DBL_MIN_EXP
DBL_MIN_10_EXP
DBL_MAX_EXP
DBL_MAX_10_EXP
DBL_MAX
DBL_EPSILON
DBL_MIN
```

Família `LDBL_*`:

```text
LDBL_MANT_DIG
LDBL_DIG
LDBL_MIN_EXP
LDBL_MIN_10_EXP
LDBL_MAX_EXP
LDBL_MAX_10_EXP
LDBL_MAX
LDBL_EPSILON
LDBL_MIN
```

## 87. inttypes.h

Tipos:

```text
imaxdiv_t
```

Funções:

```text
imaxabs
imaxdiv
strtoimax
strtoumax
wcstoimax
wcstoumax
```

Famílias de macros `printf`:

```text
PRIdN
PRIiN
PRIoN
PRIuN
PRIxN
PRIXN
```

Famílias de macros `scanf`:

```text
SCNdN
SCNiN
SCNoN
SCNuN
SCNxN
```

## 88. iso646.h

```text
and
and_eq
bitand
bitor
compl
not
not_eq
or
or_eq
xor
xor_eq
```

## 89. limits.h

```text
CHAR_BIT
SCHAR_MIN
SCHAR_MAX
UCHAR_MAX
CHAR_MIN
CHAR_MAX
MB_LEN_MAX
SHRT_MIN
SHRT_MAX
USHRT_MAX
INT_MIN
INT_MAX
UINT_MAX
LONG_MIN
LONG_MAX
ULONG_MAX
LLONG_MIN
LLONG_MAX
ULLONG_MAX
```

## 90. locale.h

Tipo:

```text
struct lconv
```

Funções:

```text
setlocale
localeconv
```

Categorias:

```text
LC_ALL
LC_COLLATE
LC_CTYPE
LC_MONETARY
LC_NUMERIC
LC_TIME
```

Campos relevantes de `struct lconv`:

```text
decimal_point
thousands_sep
grouping
int_curr_symbol
currency_symbol
mon_decimal_point
mon_thousands_sep
mon_grouping
positive_sign
negative_sign
int_frac_digits
frac_digits
p_cs_precedes
p_sep_by_space
n_cs_precedes
n_sep_by_space
p_sign_posn
n_sign_posn
```

## 91. math.h

Trigonometria:

```text
acos
asin
atan
atan2
cos
sin
tan
```

Hiperbólicas:

```text
acosh
asinh
atanh
cosh
sinh
tanh
```

Exponenciais:

```text
exp
exp2
expm1
```

Logaritmos:

```text
log
log10
log1p
log2
logb
ilogb
```

Expoente:

```text
frexp
ldexp
scalbn
scalbln
```

Potências/raízes:

```text
pow
sqrt
cbrt
hypot
```

Error/gamma:

```text
erf
erfc
tgamma
lgamma
```

Arredondamento:

```text
ceil
floor
trunc
round
lround
llround
rint
lrint
llrint
nearbyint
```

Remainder:

```text
fmod
remainder
remquo
```

Manipulação:

```text
copysign
nan
nextafter
nexttoward
```

Outras:

```text
fdim
fmin
fmax
fma
```

Classificação:

```text
fpclassify
isfinite
isinf
isnan
isnormal
signbit
```

Comparações:

```text
isgreater
isgreaterequal
isless
islessequal
islessgreater
isunordered
```

Essas famílias possuem variantes `f` e `l` quando aplicável.

## 92. setjmp.h

```text
jmp_buf
setjmp
longjmp
```

## 93. signal.h

Tipo:

```text
sig_atomic_t
```

Funções:

```text
signal
raise
```

Macros:

```text
SIG_DFL
SIG_ERR
SIG_IGN
SIGABRT
SIGFPE
SIGILL
SIGINT
SIGSEGV
SIGTERM
```

## 94. stdarg.h

```text
va_list
va_start
va_arg
va_copy
va_end
```

## 95. stdbool.h

```text
bool
true
false
__bool_true_false_are_defined
```

Baseado em `_Bool`.

## 96. stddef.h

Tipos:

```text
ptrdiff_t
size_t
wchar_t
```

Macros:

```text
NULL
offsetof
```

## 97. stdint.h

Exact-width, quando suportados:

```text
int8_t
int16_t
int32_t
int64_t
uint8_t
uint16_t
uint32_t
uint64_t
```

Minimum-width:

```text
int_least8_t
int_least16_t
int_least32_t
int_least64_t
uint_least8_t
uint_least16_t
uint_least32_t
uint_least64_t
```

Fast-width:

```text
int_fast8_t
int_fast16_t
int_fast32_t
int_fast64_t
uint_fast8_t
uint_fast16_t
uint_fast32_t
uint_fast64_t
```

Pointer-sized:

```text
intptr_t
uintptr_t
```

Maximum-width:

```text
intmax_t
uintmax_t
```

Macros de limites incluem famílias:

```text
INT*_MIN
INT*_MAX
UINT*_MAX
INT_LEAST*_MIN
INT_LEAST*_MAX
UINT_LEAST*_MAX
INT_FAST*_MIN
INT_FAST*_MAX
UINT_FAST*_MAX
INTPTR_MIN
INTPTR_MAX
UINTPTR_MAX
INTMAX_MIN
INTMAX_MAX
UINTMAX_MAX
```

Macros para constantes:

```text
INT8_C
UINT8_C
INT16_C
UINT16_C
INT32_C
UINT32_C
INT64_C
UINT64_C
INTMAX_C
UINTMAX_C
```

## 98. stdio.h

Tipos:

```text
FILE
fpos_t
size_t
```

Streams:

```text
stdin
stdout
stderr
```

File access:

```text
fopen
freopen
fclose
```

Buffering:

```text
fflush
setbuf
setvbuf
```

Formatted output:

```text
printf
fprintf
sprintf
snprintf
vprintf
vfprintf
vsprintf
vsnprintf
```

Formatted input:

```text
scanf
fscanf
sscanf
vscanf
vfscanf
vsscanf
```

Character I/O:

```text
fgetc
getc
getchar
fputc
putc
putchar
```

String I/O:

```text
fgets
fputs
puts
```

Binary I/O:

```text
fread
fwrite
```

Positioning:

```text
fseek
ftell
rewind
fgetpos
fsetpos
```

Error handling:

```text
clearerr
feof
ferror
perror
```

File operations:

```text
remove
rename
tmpfile
tmpnam
```

Macros importantes:

```text
EOF
BUFSIZ
_IOFBF
_IOLBF
_IONBF
FILENAME_MAX
FOPEN_MAX
L_tmpnam
TMP_MAX
SEEK_SET
SEEK_CUR
SEEK_END
```

## 99. stdlib.h

Conversões numéricas:

```text
atof
atoi
atol
atoll
strtod
strtof
strtold
strtol
strtoll
strtoul
strtoull
```

Memória:

```text
malloc
calloc
realloc
free
```

Finalização:

```text
abort
exit
_Exit
atexit
```

Ambiente/comandos:

```text
getenv
system
```

Busca/ordenação:

```text
bsearch
qsort
```

Aritmética:

```text
abs
labs
llabs
div
ldiv
lldiv
```

Tipos:

```text
div_t
ldiv_t
lldiv_t
```

Pseudo-random:

```text
rand
srand
RAND_MAX
```

Multibyte/wide:

```text
mblen
mbtowc
wctomb
mbstowcs
wcstombs
```

Status:

```text
EXIT_SUCCESS
EXIT_FAILURE
```

## 100. string.h

Memória:

```text
memcpy
memmove
memcmp
memchr
memset
```

Cópia:

```text
strcpy
strncpy
```

Concatenação:

```text
strcat
strncat
```

Comparação:

```text
strcmp
strncmp
strcoll
```

Transformação:

```text
strxfrm
```

Busca:

```text
strchr
strrchr
strpbrk
strstr
```

Span:

```text
strspn
strcspn
```

Tokenização:

```text
strtok
```

Comprimento:

```text
strlen
```

Erros:

```text
strerror
```

## 101. tgmath.h

Macros matemáticas type-generic sobre funções de:

- `math.h`
- `complex.h`

Selecionam automaticamente variantes:

- `float`
- `double`
- `long double`
- complexas correspondentes

## 102. time.h

Tipos:

```text
clock_t
time_t
struct tm
```

Funções:

```text
clock
time
difftime
mktime
gmtime
localtime
asctime
ctime
strftime
```

Campos de `struct tm`:

```text
tm_sec
tm_min
tm_hour
tm_mday
tm_mon
tm_year
tm_wday
tm_yday
tm_isdst
```

Macro:

```text
CLOCKS_PER_SEC
```

## 103. wchar.h

Tipos:

```text
wchar_t
wint_t
mbstate_t
```

Formatted output:

```text
fwprintf
swprintf
wprintf
vfwprintf
vswprintf
vwprintf
```

Formatted input:

```text
fwscanf
swscanf
wscanf
vfwscanf
vswscanf
vwscanf
```

Wide character I/O:

```text
fgetwc
getwc
getwchar
fgetws
fputwc
putwc
putwchar
fputws
```

Stream orientation:

```text
fwide
```

Multibyte conversion:

```text
btowc
wctob
mbrlen
mbrtowc
wcrtomb
mbsrtowcs
wcsrtombs
```

Wide string copy:

```text
wcscpy
wcsncpy
```

Concatenação:

```text
wcscat
wcsncat
```

Comparação:

```text
wcscmp
wcsncmp
wcscoll
wcsxfrm
```

Busca:

```text
wcschr
wcsrchr
wcspbrk
wcsstr
```

Span:

```text
wcsspn
wcscspn
```

Tokenização:

```text
wcstok
```

Comprimento:

```text
wcslen
```

Wide memory:

```text
wmemchr
wmemcmp
wmemcpy
wmemmove
wmemset
```

Conversões numéricas:

```text
wcstod
wcstof
wcstold
wcstol
wcstoll
wcstoul
wcstoull
```

## 104. wctype.h

Tipos:

```text
wint_t
wctype_t
wctrans_t
```

Classificação:

```text
iswalnum
iswalpha
iswblank
iswcntrl
iswdigit
iswgraph
iswlower
iswprint
iswpunct
iswspace
iswupper
iswxdigit
```

Classificação genérica:

```text
wctype
iswctype
```

Conversão:

```text
towlower
towupper
```

Transformação genérica:

```text
wctrans
towctrans
```

## 105. Recursos introduzidos ou formalizados no C99

```text
// comments
_Bool
stdbool.h
long long
inline
restrict
Variable Length Arrays
flexible array members
designated initializers
compound literals
declarations mixed with statements
declaration inside for
variadic macros
__VA_ARGS__
_Pragma
hexadecimal floating-point constants
complex numbers
complex.h
tgmath.h
fenv.h
stdint.h
inttypes.h
universal character names
snprintf
vsnprintf
va_copy
strtof
strtold
strtoll
strtoull
llabs
lldiv
atoll
_Exit
isblank
floating-point classification
fma
rounding functions
cbrt
hypot
erf
erfc
gamma functions
wide-character enhancements
```

## 106. Estrutura conceitual

```text
C99
├── lexical model
│   ├── tokens
│   ├── identifiers
│   ├── keywords
│   ├── constants
│   ├── strings
│   └── preprocessing tokens
│
├── type system
│   ├── integer
│   ├── floating
│   ├── complex
│   ├── pointer
│   ├── array
│   ├── function
│   ├── struct
│   ├── union
│   ├── enum
│   ├── void
│   └── incomplete types
│
├── object model
│   ├── objects
│   ├── lvalues
│   ├── alignment
│   ├── storage duration
│   ├── scope
│   └── linkage
│
├── expressions
│   ├── arithmetic
│   ├── pointer operations
│   ├── comparisons
│   ├── logical
│   ├── bitwise
│   ├── assignment
│   ├── casts
│   └── function calls
│
├── declarations
│   ├── variables
│   ├── functions
│   ├── typedef
│   ├── qualifiers
│   ├── storage classes
│   └── initializers
│
├── statements
│   ├── blocks
│   ├── if
│   ├── switch
│   ├── loops
│   ├── goto
│   ├── break
│   ├── continue
│   └── return
│
├── functions
│   ├── prototypes
│   ├── parameters
│   ├── recursion
│   ├── variadic
│   ├── pointers
│   └── inline
│
├── preprocessor
│   ├── include
│   ├── macros
│   ├── conditional compilation
│   ├── pragmas
│   └── predefined macros
│
└── standard library
    ├── assert
    ├── complex
    ├── character classification
    ├── errors
    ├── floating environment
    ├── floating limits
    ├── integer types
    ├── integer formatting
    ├── locale
    ├── mathematics
    ├── non-local jumps
    ├── signals
    ├── variadic arguments
    ├── boolean
    ├── basic definitions
    ├── standard I/O
    ├── allocation/conversion
    ├── strings/memory
    ├── type-generic mathematics
    ├── time
    ├── wide characters
    └── wide character classification
```
