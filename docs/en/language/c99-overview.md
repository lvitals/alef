# C99 — Complete List of the Language and Standard Library

> **What this page is.** A checklist of everything the C99 standard
> (ISO/IEC 9899:1999) defines — language and library — used to audit how
> much of C `alefc` accepts. It is a map, not a tutorial: for the meaning of
> each item, read the standard or a C textbook. For how `alefc` treats C
> sources, see Chapter 4 of the book (*Alef as a superset of C*).


## 1. Overall structure of the language

C99 defines:

- lexical model
- types
- objects
- values
- expressions
- declarations
- statements
- functions
- storage
- scope
- linkage
- conversions
- preprocessor
- implementation behaviour
- standard library
- hosted environment
- freestanding environment

## 2. Lexical elements

### 2.1 Source characters

C99 defines a basic character set containing:

- upper-case letters `A-Z`
- lower-case letters `a-z`
- digits `0-9`
- space
- tab
- newline
- punctuation characters
- characters used by the syntax

### 2.2 Identifiers

Characteristics:

- case-sensitive
- may contain letters
- may contain digits
- may contain `_`
- cannot start with a digit
- may use universal character names
- have minimum significant-length rules imposed on the implementation

## 3. C99 keywords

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

## 4. Comments

- `/* ... */`
- `// ...`

## 5. Tokens

C99 recognises:

- keywords
- identifiers
- constants
- string literals
- operators
- punctuators
- preprocessing tokens
- header names

## 6. Integer constants

Bases:

- decimal
- octal
- hexadecimal

Suffixes:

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

## 7. Floating-point constants

- decimal
- scientific notation
- hexadecimal
- decimal exponent `e`/`E`
- binary exponent `p`/`P`
- suffixes `f`, `F`, `l`, `L`

## 8. Character constants

- plain characters
- wide characters
- escapes
- octal escapes
- hexadecimal escapes
- universal character names

## 9. String literals

- ordinary strings
- wide strings
- automatic concatenation
- escape sequences
- null-character termination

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

Also:

- octal escapes
- hexadecimal escapes
- universal character names

## 11. Universal Character Names

```text
\uXXXX
\UXXXXXXXX
```

## 12. Fundamental types

### Integers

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

### Complex

```text
float _Complex
double _Complex
long double _Complex
```

Optional support:

```text
_Imaginary
```

### Void

```text
void
```

## 13. Derived types

- pointers
- arrays
- multidimensional arrays
- variable length arrays
- functions
- pointers to functions
- structs
- unions
- enums
- incomplete types
- flexible array members

## 14. Enumerations

- `enum`
- automatic values
- explicit values
- integer constants

## 15. Structures

Support for:

- members of different types
- nested structures
- pointers to structures
- self-referential structures
- arrays inside structures
- bit-fields
- flexible array members
- initialisation
- structure assignment
- returning structures from functions

## 16. Unions

Characteristics:

- members share the same storage
- large enough for the largest member
- suitable alignment
- initialisation
- member access

## 17. Bit-fields

They support:

- limited width
- unnamed fields
- zero-width fields

## 18. Flexible Array Members

The last member of a `struct` may be an array without an explicit size.

## 19. Arrays

- constant size
- multidimensional arrays
- arrays of structs
- arrays of pointers
- arrays as parameters
- initialisation
- designated initializers

## 20. Variable Length Arrays

- size determined at run time
- block scope
- use in parameters
- `sizeof` at run time

## 21. Pointers

- pointer to object
- pointer to function
- pointer to pointer
- pointer to array
- pointer to incomplete type
- `void *`
- taking the address
- dereference
- arithmetic
- comparison
- subtraction
- conversions

## 22. Pointers to functions

They allow:

- callbacks
- function tables
- dispatch
- functions as arguments

## 23. Incomplete types

They include:

- `void`
- arrays of unknown size
- `struct` declared but not defined
- `union` declared but not defined

## 24. typedef

It can create aliases for:

- basic types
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

## 30. Lvalues and objects

- lvalues
- modifiable lvalues
- function designators
- objects
- values
- address
- alignment
- lifetime

## 31. Integer promotions

Smaller integer types may be promoted to:

- `int`
- `unsigned int`

## 32. Usual arithmetic conversions

Rules between:

- signed
- unsigned
- integer
- floating-point
- complex

## 33. Implicit conversions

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

Explicit conversions between compatible and convertible types.

## 35. Postfix operators

```text
[]
()
.
->
++
--
```

## 36. Unary operators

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

## 37. Multiplicative operators

```text
*
/
%
```

## 38. Additive operators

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

With short-circuit evaluation for `&&` and `||`.

## 44. Conditional operator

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

## 46. Comma operator

```text
,
```

## 47. sizeof

- size of types
- size of objects
- yields `size_t`
- may be evaluated at run time for a VLA

## 48. Operator precedence

From highest to lowest:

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

## 49. Sequencing

C99 uses the concept of sequence points.

## 50. Order of evaluation

It is not always defined. In function calls, for example, the order in which the arguments are evaluated may be unspecified.

## 51. Categories of behaviour

- defined behavior
- undefined behavior
- unspecified behavior
- implementation-defined behavior
- locale-specific behavior

## 52. Statements

Categories:

- labeled
- compound
- expression
- selection
- iteration
- jump

## 53. Compound statement

Blocks `{ ... }` with declarations and statements mixed.

## 54. Expression statement

Includes expressions terminated by `;` and the empty statement.

## 55. if

- `if`
- `if ... else`
- nested conditionals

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

C99 allows:

- initialisation expression
- declaration in the initialisation clause
- condition expression
- increment expression
- optional components

## 59. Jump statements

- `goto`
- `continue`
- `break`
- `return`

## 60. Labels

- user-defined labels
- `case`
- `default`

## 61. Functions

- declarations
- definitions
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

They allow the types of the arguments to be checked.

## 63. void parameter list

`func(void)` explicitly means no parameters.

## 64. Variadic functions

- the `...` parameter
- use with `<stdarg.h>`

## 65. inline

- `inline`
- `static inline`
- `extern inline`

## 66. main

In a hosted environment, the standard forms include:

- `int main(void)`
- `int main(int argc, char *argv[])`

## 67. Initialisation

- scalar
- arrays
- structs
- unions
- nested
- partial
- implicit zero
- designated initializers

## 68. Designated Initializers

- `.member`
- `[index]`
- combined designators
- initialisation out of declaration order

## 69. Compound Literals

- structs
- unions
- arrays
- file scope
- block scope

## 70. The C99 preprocessor

Directives:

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
- variadic macros
- stringification
- token pasting

## 72. Preprocessor operators

```text
#
##
defined
```

## 73. Variadic macros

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

## 75. File inclusion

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

Possible conditional macros:

```text
__STDC_IEC_559__
__STDC_IEC_559_COMPLEX__
__STDC_ISO_10646__
```

## 78. Hosted environment

Provides:

- complete implementation of the language
- entry through `main`
- standard library required for a hosted environment

## 79. Freestanding environment

Intended for:

- kernels
- firmware
- bootloaders
- embedded systems
- bare metal

## 80. The C99 standard library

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

Macros/types:

```text
complex
imaginary
I
_Complex_I
_Imaginary_I
```

Functions:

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

Types:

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

Functions:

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

General macros:

```text
FLT_RADIX
FLT_ROUNDS
FLT_EVAL_METHOD
DECIMAL_DIG
```

The `FLT_*` family:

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

The `DBL_*` family:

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

The `LDBL_*` family:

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

Types:

```text
imaxdiv_t
```

Functions:

```text
imaxabs
imaxdiv
strtoimax
strtoumax
wcstoimax
wcstoumax
```

`printf` macro families:

```text
PRIdN
PRIiN
PRIoN
PRIuN
PRIxN
PRIXN
```

`scanf` macro families:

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

Type:

```text
struct lconv
```

Functions:

```text
setlocale
localeconv
```

Categories:

```text
LC_ALL
LC_COLLATE
LC_CTYPE
LC_MONETARY
LC_NUMERIC
LC_TIME
```

Relevant fields of `struct lconv`:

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

Trigonometry:

```text
acos
asin
atan
atan2
cos
sin
tan
```

Hyperbolic:

```text
acosh
asinh
atanh
cosh
sinh
tanh
```

Exponentials:

```text
exp
exp2
expm1
```

Logarithms:

```text
log
log10
log1p
log2
logb
ilogb
```

Exponent:

```text
frexp
ldexp
scalbn
scalbln
```

Powers/roots:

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

Rounding:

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

Manipulation:

```text
copysign
nan
nextafter
nexttoward
```

Others:

```text
fdim
fmin
fmax
fma
```

Classification:

```text
fpclassify
isfinite
isinf
isnan
isnormal
signbit
```

Comparisons:

```text
isgreater
isgreaterequal
isless
islessequal
islessgreater
isunordered
```

These families have `f` and `l` variants where applicable.

## 92. setjmp.h

```text
jmp_buf
setjmp
longjmp
```

## 93. signal.h

Type:

```text
sig_atomic_t
```

Functions:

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

Based on `_Bool`.

## 96. stddef.h

Types:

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

Exact-width, when supported:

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

Limit macros include the families:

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

Macros for constants:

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

Types:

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

Important macros:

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

Numeric conversions:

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

Memory:

```text
malloc
calloc
realloc
free
```

Termination:

```text
abort
exit
_Exit
atexit
```

Environment/commands:

```text
getenv
system
```

Searching/sorting:

```text
bsearch
qsort
```

Arithmetic:

```text
abs
labs
llabs
div
ldiv
lldiv
```

Types:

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

Memory:

```text
memcpy
memmove
memcmp
memchr
memset
```

Copying:

```text
strcpy
strncpy
```

Concatenation:

```text
strcat
strncat
```

Comparison:

```text
strcmp
strncmp
strcoll
```

Transformation:

```text
strxfrm
```

Search:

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

Tokenisation:

```text
strtok
```

Length:

```text
strlen
```

Errors:

```text
strerror
```

## 101. tgmath.h

Type-generic math macros over the functions of:

- `math.h`
- `complex.h`

They automatically select the variants:

- `float`
- `double`
- `long double`
- corresponding complex ones

## 102. time.h

Types:

```text
clock_t
time_t
struct tm
```

Functions:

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

Fields of `struct tm`:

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

Types:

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

Concatenation:

```text
wcscat
wcsncat
```

Comparison:

```text
wcscmp
wcsncmp
wcscoll
wcsxfrm
```

Search:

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

Tokenisation:

```text
wcstok
```

Length:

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

Numeric conversions:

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

Types:

```text
wint_t
wctype_t
wctrans_t
```

Classification:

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

Generic classification:

```text
wctype
iswctype
```

Conversion:

```text
towlower
towupper
```

Generic transformation:

```text
wctrans
towctrans
```

## 105. Features introduced or formalised in C99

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

## 106. Conceptual structure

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
