# Chapter 4. Alef as a superset of C: compatibility mechanisms

Accepting real C is a design requirement (Section 1.1). The practical criterion is simple: large C programs written without this toolchain in mind — the musl C library, the toolchain's own source, real applications — must compile *without modification*. This chapter catalogues the C constructs the front-end supports, the semantic differences between modes, and the way each mechanism is implemented. Where a mechanism has a rationale worth stating, it is given.

## 4.1 Correspondence of basic notions

| C | Alef |
|---|---|
| `struct` | `aggr` (synonym) |
| `union` | `union` |
| `char` | `byte` (synonym) |
| `double` | `float` (in Alef `float` is the 64-bit type; in C mode `double` is the 64-bit type and `float` is 32-bit) |
| `_Bool` | `byte` |
| `enum` | `set`/enumeration |
| `long long` | fused into `lint` |
| `unsigned`, `signed`, `short`, `long` combinations, with or without `int`/`char`, in any order (`char unsigned`, `long unsigned int`) | mapped onto the fused types |

`bool`/`true`/`false` come from the header `<stdbool.h>` of the libc in use. `offsetof` and the other standard macros are those of the real system headers.

## 4.2 Type and declaration constructs

* **Struct/union/enum in all forms.** Reference to a declared tag (`struct Tag`), opaque or incomplete declarations (`struct Tag;`, `struct Tag *field;`), definitions with or without a tag, anonymous forms, `typedef struct Tag {…} Alias;`, `typedef struct Tag Alias;` before the body exists, a named `union {…} name;` as a member, `struct {…} name[N]` declared and instantiated together, and tag and variable of the same spelling (`union sa {…} sa;`).
* **Qualifiers** `const`, `volatile`, `register`, `static`, `restrict`/`__restrict`/`__restrict__`, `inline`/`__inline`, `_Noreturn` are accepted in any order, repetition and position (including in local declarations) and ignored: constness is not part of a type's identity, and const-correctness checking is out of scope. `static` at file scope is *not* ignored: it gives internal linkage (Section 10.5).
* **Function-type typedefs** and pointer-to-function members, called with or without an explicit `*` (`z->reader(…)`, `(*z->reader)(…)`); functions returning pointer-to-function, both declared and defined (`void (*sel(int))(int) {…}`); redundant parentheses around the declarator name.
* **Arrays.** Multidimensional arrays; `T (*p)[N]`; `char (*)[N]` abstract or named; array-to-pointer decay; `&array` has type pointer-to-array; empty-bracket parameters (`int f(T a[])`) as a pointer; anonymous array parameters (`double erand48(unsigned short [3]);`); `[static N]` and `[restrict]` parameters; tentative incomplete arrays (`static T tab[];`) completed later; array types with constant-expression size (including a constant ternary such as `sizeof(long)==8?14:9`, which `rewrite()` folds); `sizeof(T[n])` computed at run time for a variably sized `T[n]`.
* **Variable-length arrays.** `T a[n]` with a run-time `n`, with `sizeof` evaluated at run time and stack allocation; arithmetic on a pointer to a VLA (`char (*p)[width]`) scales by the run-time row size.
* **Function declarations.** Prototype lists (`static double f(double), g(double);`); the K&R unspecified-parameter form `T f();` (compatible with a later prototype; in C mode it means "no information", in Alef it remains `f(void)`); variadic functions (Chapter 6); `extern` prototypes really emitted.
* **Wide characters and strings**: `L"…"` with a 4-byte `wchar_t`.
* **Literals.** Integer suffixes, float suffixes, hexadecimal float constants, adjacent-string concatenation, `long double` literals with a 64-bit mantissa.

## 4.3 Initialisation and expressions

* **Compound literals** for structs, unions and arrays (`(struct S){…}`, `(int[]){…}`, `(struct S[]){…}`), as values and as l-values (`&(T){…}`), with `.member`, `->` and subscript: `(T[3]){…}[i]`. Array compound literals with a constant-expression size (`(long[N/(8*sizeof(long))]){…}`) and `&(T[N]){…}`.
* **Designated initialisers** of arbitrary depth (`.a.b[2].c = v`), merging designators of the same field; sparse arrays.
* **Declarations mixed with statements**, and declarations in the `for` header (`for (int i = 0; …)`).
* **The comma operator** as a statement, in `return a, b;`, in `for` and in `while`/`if` conditions, in parenthesised operands, resolved against Alef's tuple by the mechanism of Section 3.7.3.
* **`switch` with labelled statements**, `case` and `default` as labelled statements anywhere (Duff's device; `else case 's':`), including more than 64 (in practice 256) cases in one `switch`.
* **`goto` and labels** with function scope; a forward `goto` works because labels are allocated lazily by name.
* **Statement-expression** `({ … })` (a GNU extension) is *not* supported; `_Alignas`, `_Alignof`, `_Static_assert`, `_Generic` are not confirmed against real headers.
* **Ternary** with pointer, `0` and `void*` branches.

## 4.4 Bitfields

Bitfields, named and anonymous, use the System V layout: the least-significant bit first, never crossing the storage unit of the declared type. Access is lowered in the back-end from a dedicated tree node (`OBITF`) into shifts and masks; reads, writes, compound assignments and `++`/`--` preserve the neighbouring fields. No new machine instruction is needed.

## 4.5 Complex numbers

`_Complex` for `float`, `double` and `long double` is a pair `{__re, __im}` of the corresponding real type. The compiler provides `__builtin_complex`, `__builtin_cimag`, the operators `+ - * /` and `==`, compound assignment, and implicit conversions (assignment, argument, `return`); `long double _Complex` passes in memory and returns in `st0` (real) and `st1` (imaginary) as in the System V ABI. The complex-number helper macros of the libc use the compiler builtins.

## 4.6 GNU extensions that real headers and libraries require

* **`__attribute__((…))`** is recognised at any declarator position; most attributes are discarded, but `weak` and `alias` have real semantics: a weak symbol is recorded as such in the object format and the linker lets a strong definition win over a weak one in any order (the musl `weak_alias` idiom relies on this).
* **`typeof`/`__typeof__`** (used by `weak_alias`), **`__extension__`** (accepted and ignored).
* **`__builtin_va_list`** and `va_start`/`va_arg`/`va_end`/`va_copy`: the type is pre-registered as a typename denoting the same 24-byte System V register-save-area aggregate the compiler itself builds for `va_list`, so `typedef __builtin_va_list va_list;` in a real header simply works. `va_list` used as a *parameter* decays to a pointer (its C definition is an array of one struct).
* **Inline assembly** in the GNU syntax (Chapter 6, Section 6.9): `asm volatile (template : outputs : inputs : clobbers)`, `::`, `[name]` operands, `register T v __asm__("r10")`.
* **`_Noreturn`** is accepted and ignored.
* Pragmas and `_Pragma` are ignored.

## 4.6a Language standard selection (`-std=`)

`alefc -std=<std>` (also `ALEFC_CSTD`, default `gnu17`) selects the C dialect of a `.c` source. The value goes to the preprocessor (so `__STDC_VERSION__` is coherent) and to the front-end. Accepted: `c89`/`c90`/`iso9899:1990`, `c99`, `c11`, `c17`/`c18`, `c23`/`c2x`, and the `gnuNN` forms; anything else is an error.

| Feature | `c89` | `c99` | `c11`/`c17` | `gnuNN` |
|---|---|---|---|---|
| `inline`, `restrict` keywords | identifiers | keywords | keywords | keywords |
| `_Generic`, `_Static_assert`, `_Alignof`, `_Noreturn` | rejected | rejected | accepted | accepted |
| `__alignof__`, `__typeof__`, GNU spellings | accepted | accepted | accepted | accepted |
| C23 features | — | — | — | preprocessor only (warning) |

The strict `cNN` modes refuse a keyword introduced after the selected standard instead of silently accepting the newest dialect (an ISO compiler would only warn under `-pedantic`; here it is an error). `c23` selects only the preprocessor: `typeof`, `nullptr`, `constexpr`, `[[attributes]]` and `__builtin_c23_va_start` are not implemented and the driver warns. The test-suite runs every C program under `c11`, `c17`, `gnu11`, `gnu99` and `c99` (skipping, for `c99`, the programs that use C11 features), and checks that the strict-mode rejections above are diagnosed.

## 4.7 Semantic differences between the modes

**Float widths.** In `.l` sources `float` is 64-bit, preserving the meaning of existing Alef programs. In `.c` sources `float` is IEEE single precision (the type `TSFLOAT`), computed in SSE single-precision instructions and promoted to `double` in variadic calls; `double` is 64-bit and `long double` is 80-bit x87.

**Reserved words.** In C mode the following are ordinary identifiers: `alt`, `proc`, `task`, `par`, `become`, `rescue`, `alloc`, `unalloc`, `zerox`, `tuple`, `chan`, `private`, and the fused names. Real code uses them (`size_t *alt`, `char proc[…]`, `struct task`). `raise` is an identifier when directly followed by `(` (the C function), a statement otherwise.

**Tag namespace.** Described in Section 3.5.

**Linkage.** C `static` maps to Alef's `intern` (file-local); `extern` on a *definition* (`extern int api_push(…) {…}`, which API-export macros commonly produce) is redundant and must still count as an exported definition.

**Function-call semantics.** In C mode an empty parameter list is unspecified, not `void`. Calls to functions without a prototype pass arguments with the default promotions.

## 4.8 A worked example of front-end/language friction

`struct stat` (a tag) and `stat()` (a function) share a spelling in POSIX. In the unified Alef symbol table the first declaration marks the symbol as a type; the later call `att = stat(*arg, &sb);` starts, after the `(`, with `*arg`, which looks exactly like the function-pointer declarator `Type (*name)(…)`, and a lexer heuristic that recognised that shape misread it as a declaration. A local `struct statvfs stat;` had the same root cause. Each case had a local repair; the structural repair is the separate tag table of Section 3.5, after which all of them work by construction. The example illustrates the general principle of this chapter: *a compatibility feature implemented as recognition of a token pattern is a liability; the feature should be a property of the symbol tables and scopes.*
