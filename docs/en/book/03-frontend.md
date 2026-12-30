# Part II — The front-end

# Chapter 3. Front-end architecture: preprocessing, lexing, parsing, symbols and types

The front-end turns source text into a type-checked abstract syntax tree (AST). It is shared by every target and by both source languages. Its files are `main.c` (driver), `lex.c` (lexer), `parl.y` (grammar), `tree.c` (tree construction, constant folding), `type.c`, `type2.c`, `type3.c` (type checking), `decl.c` (declarations and scope), `func.c` (call checking), `init.c` (initialiser checking), `pack.c` (channel-transport name mangling), `misc.c` and `mpatof.c` (utilities, floating-point constant conversion).

The dominant difficulty of this front-end is not any single algorithm; it is that one grammar and one symbol table must serve two languages whose lexical and declaration rules disagree, while the parser remains a plain LALR(1) machine. Most of this chapter is about how that is achieved.

## 3.1 Preprocessing

The front-end forks an external C preprocessor and reads its output. Three decisions make the process reproducible:

* **`-undef`.** Real system headers guard GNU extensions behind `#if defined(__GNUC__)`; the compiler does not implement the GNU path, so the preprocessor is run with `-U__GNUC__` (and `-U__SIZEOF_INT128__`), which makes the headers take their portable branches.
* **A pinned language standard.** The preprocessor's own default `-std` is a moving target: when the system compiler's default changed from `gnu17` to `gnu23`, `<stdarg.h>` began expanding `va_start` to a different builtin and `<string.h>` began defining `strchr` and friends through a `_Generic` expression (C11/C23 syntax), simply to imitate C++ const-correct overloading. The driver therefore always passes `-std=`: the value of the environment variable `ALEFC_CSTD` if set, otherwise `gnu17` (C17 is C11 plus corrections — a fixed point in time rather than whatever the local compiler chooses).
* **Include paths.** `ALEFINC` selects the directory of Alef's own headers (`alef.h`); `ALEF_SYSINC` selects the system headers (a glibc, a musl, or the toolchain's own libc). There are no project-local stand-ins for system headers.

The compiler's own line/file bookkeeping follows the preprocessor's `#line` output; diagnostics are reported against the original file, with the include chain.

## 3.2 Lexical analysis

### 3.2.1 Structure

The lexer has three layers:

1. `rawlex()` — a scanner that reads characters and returns one token, resolving identifiers against the symbol table.
2. `yylex_()` — a *feedback layer* with a small pushback buffer that may look several raw tokens ahead and reclassify or merge tokens before the parser sees them.
3. `yylex()` — a thin wrapper that records the last two tokens returned (`lasttok`, `lasttok2`) and performs a few last adjustments.

A pushback buffer of up to four slots (`pushtok[]`/`pushval[]`, with the count `npush`) holds tokens read ahead but not yet delivered. It is consumed at the very top of `yylex_()`, which has a consequence that governs the design: a token replayed from the buffer **bypasses** all classification logic of the layer. Any lookahead rule that pushes a token back must therefore have decided its final classification beforehand, and any two rules that share a trigger token must be merged into one lookahead block; if two blocks each perform their own `nextraw()` the second silently loses the token the first pushed back.

### 3.2.2 Tokens and symbols

The symbol table is a hash table of `Sym` records (name, `lexval` — the token class the name currently denotes — `ltype`, the associated type, an `instance` link to the variable `Tinfo`, and a few flags). Keywords are entered at start-up with their token classes. Resolving an identifier returns:

* the keyword's token;
* `Tid` for an ordinary identifier;
* `Ttypename` for a name that currently denotes a type (carrying the `Type` and `Sym` in an aggregate `Tysym`);
* `Tsname` for a member of an enumeration.

The token's semantic value for a typename lives in `.ltype`, not in `.sym`; constructing an identifier token from a typename must build a fresh value of the identifier's shape.

### 3.2.3 Constants

Integer literals accept C suffixes (`u`, `l`, in any combination). Floating literals are converted by `mpatof()` (a port of the original's own converter) for Alef, and by the C library's `strtod`/`strtof`/`strtold` for C sources, because the ported converter truncated by one unit in the last place; hexadecimal floating constants (`0x1.8p3`) have their own converter (`hexfloat()`). The node field that carries a floating value is a `double` (it was once a `float`, silently truncating every literal that flowed through it). `long double` literals carry a 64-bit mantissa. String literals are entered as synthetic named objects (`.sN`) so that they can be given addresses and relocations like any datum. Adjacent string literals are concatenated in the lexer (`mergestrings()`), because the grammar has no production for two consecutive string tokens; the merge must also run when a string is the token peeked after a `?` (Section 3.2.5).

### 3.2.4 Why feedback in the lexer

An LALR(1) parser decides between shifting and reducing by looking at one token. Several constructs need more:

* `struct Tag` used as a *reference* to a declared type versus `struct Tag { … }` *defining* one — the token after `Tag` decides;
* `T [3]` as an anonymous array parameter versus `T [ variant ]` (Alef's own syntax for instantiating a parameterised ADT) — the token after the `[` decides;
* `typedef struct Tag Alias;` where a fresh tag is used and forward-declared in one stroke.

Attempts to solve these in the grammar produced dozens of shift/reduce and reduce/reduce conflicts (the `-Wcounterexamples` output confirmed they were genuine ambiguities, not tool limitations). The lexer, unlike the parser, can look as many raw tokens ahead as needed, and it already holds the information required (whether a name is currently a type). The design rule is therefore: **resolve in the lexer, before the parser sees the token, every decision that needs more than one token of lookahead**, and keep the grammar's conflict count fixed (`%expect 2`).

### 3.2.5 The feedback rules

The rules implemented in `yylex_()` and the functions it calls (`structword()`, `typeword()`, `question()`, …) are, in the order they arise:

1. **Tag collapse.** After `struct`/`union`/`enum` (`Taggregate`, `Tunion`, `Tset`), the lexer peeks the next token. If it is not an already-known type, the tag is *fresh* and the construct is (so far) a definition; if a `{` follows an already-known tag, it is a legitimate completion of a forward declaration; otherwise it is a *reference* and the pair collapses into the tag's `Ttypename`. For a fresh tag followed by another identifier or a `*` (`typedef struct T Alias;`, `struct T *p;`), the tag is forward-declared on the spot (as an incomplete type) and collapsed likewise.
2. **`struct Tag {…} Tag;`.** After the closing brace of a definition, the lexer is armed with the tag just closed (`armtag()`); the next identifier, if it is the same spelling and is followed by a bare `;`, is the (Alef-style) redundant repetition of the tag and is skipped; if it is followed by a declarator start (`[`, `=`, …) it is a real declarator name and is kept. In Alef, `typedef union V {…} V;` gives the alias the same spelling as the tag; a one-shot exception (`nextistid()`) makes the alias resolve as a plain identifier the first time it is seen. (In C sources tags are in a separate namespace and neither device is needed; Section 3.5.)
3. **Array parameters.** After a typename or type keyword, `[` followed by a constant is reclassified to a dedicated token `Tarraylb`, and `[` followed by `]` to `Tarrayelb`; neither can start a variant list, so the parse is unambiguous. A base made of two combinable C modifiers (`unsigned short [3]`) needs one more token of lookahead, since the first modifier is replayed from the buffer. `unsigned long long [N]` is likewise supported.
4. **Fused-word identifiers.** Alef's native fused type names (`uint`, `sint`, `lint`, `ulint`, `usint`) and the statement keyword `check` collide with common C identifiers (`typedef unsigned u_int, uint;`, `lua_Number check = …;`, `static void check(…)`). An Alef `check` can only begin a statement, never follow a type name; a fused word directly followed by `,` or `;` can only be a declarator. The lexer therefore reclassifies these to `Tid` in those positions (permanently for `check`, per occurrence for the fused words). In C sources all Alef-only keywords are ordinary identifiers.
5. **`?` disambiguation.** `?` is both C's conditional operator and Alef's postfix "can-send" test. The lexer peeks the following token to decide; if that token begins a multi-part string literal the peek merges the string first.
6. **Colliding names.** When one spelling names both a type and a function or variable (Alef's unified namespace; Section 3.5) a set of bounded heuristics decide, from the tokens that follow, that a typename token is really an identifier in this position: a bare typename followed by `(` is a call or declarator unless the parenthesised content is exactly one identifier followed by `)` (the idiom `Type (name)(args)`); a typename right after a base-type keyword followed by `(`, `,`, `)`, `;`, `=` or `[` is a declared name; and so on. These heuristics need a pushback of three tokens. They are retained for Alef sources; C sources do not need them.

## 3.3 The grammar

The grammar (`parl.y`, ~3400 lines including actions) is processed by `bison -y -d` and has exactly two expected conflicts. Notable structural decisions:

* **Declarations and statements interleave.** The reference grammar demands all declarations of a block before its statements (`autolist slist`). C99 allows interleaving. Adding a declaration alternative to `nlstmnt` while keeping `autolist` produced 4 shift/reduce and 38 reduce/reduce conflicts, because the empty alternatives of `autolist` and `slist` could both reduce at the same point. `autolist` was therefore removed: a block is a single `slist` and a declaration is one more statement. Two consequences had to be handled: the combined `Type x = e;` is desugared into an assignment *at the point of the declaration* (so the assignment lands at the right place in the sequence), and the list of a block's locals (needed for stack layout and by the C99 backend) is reconstructed from the block's `Tinfo` chain, which every declaration's `pushdcl()` fills incrementally.
* **Type-defining statements.** A local `struct S { … };` (with no instance) is a declaration statement: the alternative `sclass typespec vardecllist ';'` mirrors the file-scope rule.
* **Storage classes before types.** `sclass` (which reduces from empty) is the single entry point of every declaration alternative that begins with `struct`/`union`, so that `static const struct { … } table[] = {…};` and opaque `struct T;` agree on where the decision point is.
* **Multiple typedef names.** `typedef unsigned short u_short, ushort;` uses a `typedeflist` and a dedicated carrier `curtypedef` for the base type (kept apart from `curdecltype`, the carrier for ordinary declarations).
* **C loop headers.** The initialisation and increment clauses of `for` are `forexprlist`, which admits the C comma operator without parentheses; the same list is used for the conditions of `while`, `do … while` and `if`, because real code writes `while (save(ls), isdigit(c))`.
* **Qualifiers.** `const`, `volatile` and `restrict` are stored on `Type.qual` and enforced on writes and on pointer conversions that would discard pointee qualifiers; `register`, `inline` and `_Noreturn` remain accepted and ignored. Leading qualifiers are accepted in casts (`(const char *)p`) via `Tcqual typecast`.
* **Bitfields.** Named and anonymous bitfields are parsed as members with a width.
* **Enumerations** map onto Alef's `set` construct.

## 3.4 Symbols, scopes and declarations

`decl.c` maintains the scope stack. Each block level has a chain of `Tinfo` records, one per declared object: its type, storage class (automatic, parameter, global, internal, external), stack offset, and links. `pushdcl()` declares a name in the current scope, `pushi()` appends to the level's chain, `scopeis()` assigns stack offsets and `scopelocals()` extracts the block's locals. The dominant storage-class truth for a variable is `Tinfo->class`; the `class` field of a *type* is not reliable for aggregate type names, which sometimes carry a stale `External` class — every decision "is this variable local?" in the back-ends therefore consults the `Tinfo`.

Two representation details are worth stating because they affect what back-ends can assume:

* **Aggregates are opaque blobs** to the back-end. The front-end resolves every member access into pointer arithmetic (`x.f` becomes `*(&x + offset)`), so `aggr`, `union` and `adt` values reach the back-ends as byte ranges of known size and alignment. A consequence: `tydot()` rewrites access to the first member (offset 0) *destructively* into the node of the whole object narrowed to the member's type; the size of the object must therefore be taken from the declared `Tinfo`, never from the (narrowed) node.
* **Incomplete types** are `TXXX` placeholders completed later; `typedef struct S X; struct S { … }; X x = {…};` works because the placeholder is resolved when the initialiser is expanded.

Function declarations may be checked twice (once by name and once by prototype); allocation of the per-declaration record must therefore zero every flag (an uninitialised "temporary placeholder" flag once made the second visit re-insert the same node into the block chain, creating a cycle and an infinite loop in files with a few hundred top-level declarations).

## 3.5 Namespaces and the tag problem

C has several namespaces: ordinary identifiers (variables, functions, typedef names, enumerators), tags (`struct`/`union`/`enum` names), members, and labels. The original Alef symbol table has one: a symbol is one name with one meaning. In Alef `aggr Foo { … }` *defines the type* `Foo`; there is no separate tag.

For C sources this is wrong: `struct stat` and `int stat(const char *, struct stat *)` are declared side by side in POSIX; `struct tm *tm` is a parameter named after its own tag; `typedef struct Foo Foo;` gives a tag and an alias the same spelling; a variable may be named like the tag of its own type. Two solutions were used, in order:

* **Heuristics** (Section 3.2.5, rule 6), which recognise from following tokens that a typename token is really an identifier in this position. They work for the collisions met but are pattern recognition.
* **A separate tag table** (structural solution). In C mode the identifier right after `struct`, `union` or `enum` is looked up in a second hash table (`entertag()`); every other identifier uses the ordinary table. The lexer knows the previous raw token (`rawprev`) when it resolves a name. Tag symbols and ordinary symbols are then distinct `Sym`s, and `struct stat` versus `stat()`, `struct statvfs stat;`, `struct tm tm;` and `typedef struct Foo Foo;` work by construction. Compiler-synthesised types with tag-like names (the 24-byte `va_list` aggregate, the complex-number aggregates) are placed in the tag table in C mode. The redundant-repetition and same-spelling devices are disabled in C mode. Alef sources keep the unified namespace — it *is* Alef's semantics — and keep the heuristics.

What the original tag table lacked — scoping of tags and of typedef names — is now provided by `symtab.c` in C mode: each binding is (spelling, namespace, scope, kind, declaration), with enter/leave scope. Ordinary lookup classifies typedef versus object from the current binding; a definition of `struct T` in an inner block installs a fresh tag Sym that hides the outer one; member and label spellings that collide with typedefs are demoted to identifiers where the grammar requires them. Alef keeps the unified namespace and its heuristics. The immortal `enter()`/`lookup()` hash remains the AST's Sym identity.

## 3.6 The abstract syntax tree

Nodes carry an operator (`ONAME`, `OCONST`, `OADD`, `OIND`, `OADDR`, `OCALL`, `OASGN`, `OCOND`, `OCOMMA`, `OLIST`, `OILIST`, `OCONV`, `OBITF`, `OSWITCH`, …), children, a type, an optional symbol and `Tinfo`, and a constant value. Tree rewriting is concentrated in `tree.c` (`rewrite()`), which performs constant folding (including folding of constant `?:` and of shifts from multiplications and divisions by powers of two), turns `*&x` into `x`, and normalises operators. The constant-folding locals are `long` so that 64-bit constants survive (a 32-bit local once turned `1UL << 52` into zero and reported a spurious "division by zero").

## 3.7 Type checking

### 3.7.1 Type representation

A `Type` has a kind (`TINT`, `TUINT`, …, `TFLOAT`, `TSFLOAT`, `TIND`, `TARRAY`, `TFUNC`, `TAGGREGATE`, `TUNION`, `TADT`, `TCHAN`, `TPOLY`, `TXXX`, …), size and alignment (from the target's data model, `TargetInfo` — Section 5.5), a tag symbol (and the original tag, kept because aggregate re-tagging would otherwise lose the name), members, and the target type of pointers and arrays.

### 3.7.2 Checking

`typechk()` (`type.c`) traverses an expression, annotates it with types, inserts implicit conversions (`OCONV`) and diagnoses errors. Selected design points:

* **Arithmetic conversion tables.** `moptype[][]` and `logtype[][]` (in `tcom.h`) give the result type of a binary operation on each pair of operand types. They must be symmetric: an early table had `long + float` valid and `float + long` invalid, because the `TFLOAT` row lacked the entries its column had.
* **Integral promotions.** Operands narrower than `int` are promoted before arithmetic by explicit `OCONV` nodes, which the back-ends must implement faithfully (Section 6.3).
* **`&&`/`||`.** Each operand is checked independently as a truth value (`MBOOL`); *no* common type is required — `pointer && int` is ordinary C — unlike relational operators, which require one.
* **Pointer conversions.** An explicit cast between an integer type and a pointer accepts any integral type (mask `MCONVIND = MINTEGRAL|MIND`); floating types are excluded.
* **Null pointer constants.** In C an integer constant expression with value zero converts to any pointer type. `isnil()` recognises Alef's `nil` (and `NULL`, defined as `nil`); `isnullconst()` additionally recognises a bare integer `0`. It is consulted at every site where a pointer is expected: `return`, assignment, initialisers (global and aggregate members), equality comparison, and call arguments.
* **Calls.** `tycall()`/`tyarg()` check argument lists against prototypes with the promotions of assignment, including complex-type promotion of unnamed members.
* **Robustness.** Checking a node whose sub-node failed and left no type must not dereference a null `Type`; `typeval()` and `promote()` treat a nil type as "invalid combination, already diagnosed". The compiler must never crash on erroneous input.
* **Integer literal types** follow C99 (`u`/`l` suffixes); signed division by a power of two must not be lowered to an arithmetic shift (which rounds toward minus infinity).

### 3.7.3 Tuples, commas and the parse-time guess

Alef's `( expr, expr, … )` is a tuple; C's is the comma operator. The parser cannot tell them apart: it decides at *parse* time, from the syntactic form of the first element (an obviously `void` first element means comma), long before the types exist. In a real C program the first element is usually a call or an assignment — `(check(L), value)`, `(*p = v, 1)`, `savestate(L,ci)` — and the guess is wrong.

The remedy rests on one observation: **in a context that provably cannot hold a real tuple, undoing the guess is always safe.** `detuple()` retags a misguessed tuple (`OILIST`) as a comma expression (`OCOMMA`), *recursively into every child* (a nested list is also wrong: `Protect(exp) = (savestate(L,ci), (exp), updatetrap(ci))` contains a parenthesised two-element list inside a three-element one). It is applied wherever a tuple is impossible: the whole of an expression statement (its value is discarded), each branch of `?:` (which needs a common scalar type), each operand of `&&`/`||`, the right-hand side of an assignment to a scalar or pointer l-value, the initialiser of a scalar variable, and the operand of a cast to `void`. The places that genuinely expect a tuple — `return` in a function whose declared type is a tuple, and destructuring assignment `(a,b) = (b,a)` — are untouched.

Initialiser lists (`{…}`) have the same node kind and a related problem: the initialiser of an aggregate variable must be checked against the variable's declared type, so the parser seeds the initialiser's type from the declaration before checking it. For a scalar target that seed is empty, which is why the scalar case needs `detuple()`.

## 3.8 Declarations and initialisers

* **Array sizing.** `applyarray()` completes the size of an empty-bracket array from its initialiser (a brace list is counted; a string literal contributes its length including the terminator), so that `sizeof` on such an array is right wherever it is used. Empty brackets are legal without an initialiser only as the outermost dimension of a *parameter* (where they mean a pointer); a later dimension of a parameter still needs a size.
* **Initialiser checking** (`init.c`, `tasgninit()`) walks the declared type in parallel with the initialiser list, handling arrays, ADTs, unions and aggregates recursively and skipping member-function prototypes stored in the member list; C99 designators (`.a.b[2].c = v`, `[i] = v`) of arbitrary depth are supported, with merging of designators that address the same field.
* **Local initialisation.** `localinit()`/`expandinit()` expand a brace initialiser of an automatic variable into per-element assignments (`ODOT` for aggregates, `*(base + index*size)` for arrays), recursively for nested lists, each time duplicating the base node (sharing a node between parents would let one type check corrupt another). An array local initialised from a string literal is rewritten to the equivalent brace list of characters.
* **Compound literals** `(T){…}` and array compound literals `(int[]){…}` are supported as l-values (`&(T){…}`), with `.member`, `->` and subscript.
* **Function-type typedefs** (`typedef int fn_t(int);`) are supported; `fn_t *p` and `static fn_t g;` work.
* **Redundant parentheses** around a declarator name (`Type (name)(args)`), function definitions returning pointer-to-function, `T (*p)[N]`, `char (*)[N]`, `[static N]`, `[restrict]` parameters are accepted.

## 3.9 Diagnostics and driver behaviour

Diagnostics carry the file:line chain of the include stack. The driver forks `cpp`, selects mode by extension, applies the pinned dialect, sets the native-object mode flag (`nativeobjmode`) early — before parsing — whenever the output name ends in `.o`, because code generation decisions (whether an address may be embedded or must be relocated; Chapter 6) depend on whether the result will be linked with other objects.
