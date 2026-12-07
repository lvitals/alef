# Chapter 2. The Alef language

This chapter specifies the language as implemented by the toolchain. It follows the *Alef Language Reference Manual*; the differences that this implementation introduces (chiefly the acceptance of C constructs) are collected in Chapter 4. Notation: grammar fragments are given in an informal EBNF in which `_opt` marks an optional element.

## 2.1 Design overview

Alef is a compiled, statically typed systems language with these principal characteristics:

* C expression syntax with a *different type system*: fused integer names, tuples, abstract data types, polymorphic types, channels;
* concurrency built into the language: preemptively scheduled **processes** (`proc`), non-preemptive **tasks** (coroutines within a process), fork/join blocks (`par`), synchronous and asynchronous **channels** with typed and variant protocols, and a fair multi-way **select** (`alt`);
* exceptions in the form of `raise`/`rescue`/`check`;
* information hiding and static composition (no dynamic dispatch): abstract data types with `intern`/`extern` member access, and *unnamed members* that are promoted implicitly (static inheritance);
* explicit memory management (`alloc`/`unalloc`); there is no garbage collector.

## 2.2 Lexical structure

**Preprocessing.** Compilation begins with an ANSI C preprocessor pass. It performs file inclusion and macro substitution, and it consumes comments and lines beginning with `#`. The toolchain runs an external `cpp` with a fixed dialect (Section 3.1).

**Tokens.** The lexer classifies tokens as identifiers, typenames, keywords, constants and operators. It is greedy: the next token is the longest string that forms a legal token.

**Reserved words.**

```
adt    aggr   alloc  alt    become  break  byte   case   chan
check  continue default do   else    enum   extern float  for
goto   if     int    intern lint    nil    par    proc   raise
rescue return sint   sizeof switch  task   tuple  typedef typeof
uint   ulint  unalloc union usint   void   while  zerox
```

**Operators.** Single: `+ - / = > < ! % & | ? . " ' { } [ ] ( ) * ;`. Multi-character: `+= -= /= *= %= &= |= ^= <<= >>= == != -- <- -> ++ :: :=`.

**Comments** start at `/*` and end at `*/`; they do not nest.

**Identifiers** are sequences of letters, digits and `_` not starting with a digit; they are case sensitive and all characters are significant. Identifiers beginning with `ALEF` are reserved for the runtime.

**Constants.**

* *Integer*: decimal, `0x` hexadecimal, `0` octal.
* *Character*: one or more characters in single quotes; if two or more, the first is the escape `\` with the meanings `0 NUL`, `n NL`, `r CR`, `t HT`, `b BS`, `f FF`, `a BEL`, `v VT`, `\`, `"`. A character constant has type `int`; under Plan 9 it holds the 16-bit rune.
* *Floating*: integer part, period, fraction, `e`, exponent; parts may be omitted where unambiguous. Type `float`.
* *String*: characters in double quotes, type "static array of `byte`", a NUL appended by the compiler; `sizeof` includes the NUL.
* *Rune string*: `$"…"`, type "static array of `usint`", a zero rune appended.

## 2.3 Programs, scope and storage

A program is a list of declarations in one or more files. There are four levels of scope:

* **local** — from the declaration to the end of the enclosing block (an identifier may be declared once per block; an inner declaration suspends an outer one);
* **function** — exception identifiers (`rescue`) and labels are visible throughout the function, regardless of position; labels and exceptions have their own name space;
* **type** — the members of a complex type are in scope only after `.` or `->` applied to an object of the type; hidden members are visible only to member functions;
* **file** — everything outside a function body. Unqualified file-scope declarations are static (`extern` by default across compilation units; `intern` restricts to the file).

Storage classes are *automatic* (created at block entry with undefined value, destroyed at exit), *parameter* (created on call, destroyed on return) and *static* (exist for the lifetime of the program, zero-initialised).

## 2.4 Types

### 2.4.1 Basic types

| Name | Size | Meaning |
|---|---|---|
| `byte` | 8 bits | unsigned byte |
| `sint` | 16 | signed short integer |
| `usint` | 16 | unsigned short integer |
| `int` | 32 | signed integer |
| `uint` | 32 | unsigned integer |
| `lint` | 64 | signed long integer |
| `ulint` | 64 | unsigned long integer |
| `float` | 64 | floating point (highest-precision hardware format) |
| `chan` | pointer size | channel (a pointer to a runtime object) |
| polymorphic | pointer + tag | fat pointer (see 2.4.5) |

Sizes are minima; alignment is implementation-defined. `void` declares procedures returning no value and generic pointers and may not be used as a basic type. The integral types are `int uint sint usint byte lint ulint`; arithmetic types add `float`.

### 2.4.2 Derived types

Types derive as in C: `*` pointer, `&` address, `()` function returning, `[]` array of. The operators bind to the identifier being declared:

```
int  *ptr;      /* pointer to int */
byte c[10];     /* 10 bytes */
float *pow();   /* function returning pointer to float */
```

Complex types are `aggr` (a collection with separate storage per member), `union` (overlapping members; size of the largest), `adt` (storage as an aggregate plus member functions and protection attributes) and tuples. Declaring a complex type introduces a *typename*; `typedef` names arbitrary types. Complex types are compared by *structure*, not by name.

### 2.4.3 Conversions and promotions

The implicit conversions of ANSI C apply, plus **complex-type promotion**: under assignment, argument evaluation or `return`, an *unnamed member* of a complex type is promoted to the type of the destination.

### 2.4.4 Channels

`chan(T)` is a pointer to an anonymous runtime object. Channels cannot be defined in ordinary declarations; they are created with `alloc`. Without a buffer specification the channel is **synchronous**: sender and receiver rendezvous. `chan(T)[n]` gives an **asynchronous** channel with `n` buffers: a send completes at once while buffers are free and blocks otherwise; a receive blocks only when nothing is buffered. If the type list has several types, `chan(T1, T2, …)`, the channel carries a **variant protocol**: messages are demultiplexed by type in an `alt`.

### 2.4.5 Polymorphic types

A polymorphic type is a name introduced by `typedef Name;` (no base type) or by a type parameter of a parameterised ADT. A value is a *fat pointer*: an integer tag identifying the dynamic type and a pointer to storage allocated by the runtime. Distinct polymorphic names represent values of the same structure but are different for type checking. The pointer half may be assigned `nil` (the tag is unchanged).

## 2.5 Declarations

```
declaration:  simple-declarations | type-declaration | function-declaration | type-definition
simple-declarations: type-specifier simple-decl-list ;
simple-declaration:  pointer_opt identifier array-spec_opt [ = initializer-list ]
```

**Arrays** have bounds 0 … n−1, with `n` a positive constant expression; omitted dimensions are inferred from an initialiser.

**Scope keywords**: at file scope `intern` narrows visibility to the file; `extern` exports (default).

**Initialisers** are allowed for simple declarations at file scope. A brace level is required for every nesting level of arrays and complex types; unions may not be initialised; omitted elements are zero. Sparse arrays use bracketed indices; successive elements without an index continue in sequence:

```
byte a[256] = { ['a'] 'A', ['a'+1] 'B', 'C' };   /* a[97]='A', a[98]='B', a[99]='C' */
```

**Type declarations.**

```
complex { memberlist } ;
complex: adt typename [poly-spec] | aggr typename | union typename
member:  type ;                          /* unnamed member */
       | tname pointer_opt tag array-spec_opt ;
       | tname tag ( arglist ) ;         /* member function (adt) */
```

Arithmetic types, channels, tuples and complex types may be *unnamed*; unnamed complex members are referenced by type or by implicit promotion. Derived types may not be unnamed. Forward references between mutually dependent complex types use `typedef aggr A;`; mutually dependent types (as opposed to references) are not permitted.

**Enumerations**: `enum Name { a, b = 5, c };` — enumerators are integer constants, values increment from zero or from the last assigned value; enumeration variables are integers.

**Type definition**: `typedef tname identifier;` or `typedef polyname;`.

### 2.5.1 Tuples

A tuple is a collection of types forming one object, usable in place of an unnamed complex type. A parenthesised expression list is a *constructor*; a list of l-values on the left of `=` is a *destructor*. The keyword `tuple` disambiguates a declaration:

```
(int, byte*, byte) func() { return (10, "hello", 'c'); }
void main() { int a; byte *s; byte c; (a, s, c) = func(); }
```

Type checking matches the *shape* of the component types. A tuple assigned to a complex type must match its members exactly; a tuple *cast* to a complex type converts each member under the rules of assignment (`x = (X)(10, 1.5)` converts the `float` to `byte`). `nil` in a destructor discards a component: `(a, nil, c) = func();`. A compound assignment thus packs message fields in one statement: `filesys <-= (Readmsg)(fd, data, len);`.

### 2.5.2 Abstract data types

An ADT has aggregate storage plus member functions. Data members are private to member functions unless declared `extern`; member functions are public unless declared `intern` — the opposite defaults, so that the four combinations are expressible:

```
adt Point {
        int x;                     /* member functions only */
    extern int y;                  /* everybody */
        Point set(*Point);         /* public; receives &Point as first argument */
        Point clr(.Point);         /* public; receives Point by value */
    intern Point tst(Point);       /* member functions only */
};
Point Point.set(Point *a) { a->x = 0; a->y = 0; return *a; }
```

A member function is defined by the pair *type.name*; the same member name can occur in many types. If the first parameter is written `*typename` a pointer to the receiver is passed implicitly (like `self`); with `.typename` the value is passed. A member call may name the type instead of an object: `((X*)nil)->f()` ≡ `.X.f()` (legal only for by-reference receivers). In the symbol table of an executable a member function is named `Type_member`.

### 2.5.3 Parameterised ADTs

An ADT may take type parameters:

```
adt Stack[T] { int tos; T data[100]; void push(*Stack, T); T pop(*Stack); };
Stack[int] s;     /* bound: type-checked as if T were int */
Stack any;        /* unbound: elements are polymorphic */
```

In the bound form an actual argument of type `T` is promoted automatically to the polymorphic parameter as if by `(alloc T)v`; explicit `(alloc T)` is then illegal. In the unbound form values must be explicitly converted. Reading a polymorphic member of a bound instance into a variable of the bound type **narrows** the type: `j = s.data[i]` moves the value and unallocates the storage; `j := s.data[i]` copies without unallocating.

## 2.6 Functions

Three forms: definition (`type name(args) block`), prototype, and function pointer. A formal parameter without an identifier creates no variable. `...` denotes variadic arguments; the primary expression `...` yields a `void*` pointing just past the named parameters. A function type must be declared (by prototype or definition) before it is called.

## 2.7 Expressions

Evaluation order is unspecified except where an operator guarantees it (`&&`, `||`: left to right, short-circuit). The behaviour of division by zero, overflow and floating-point exceptions is undefined.

**Pointer generation.** References to "function returning T" and "array of T" become pointers to the function and to the first element.

**Primary**: identifiers, constants, `nil`, `( expression )`, tuples, `...`. `nil` is a `void*` zero guaranteed not to designate an object; it may also initialise channels and polymorphic values, which then admit only equality tests against `nil`.

**Postfix**: `a[i]` ≡ `*(a+i)` (one operand a pointer, the other integral); calls; `.` and `->` member selection (by name or, for unnamed members, by *type*, searching unnamed substructures breadth-first when the type is not found directly); `++ --`; `?` (can-send).

**Unary**: prefix `<-` (receive), prefix `?` (can-receive), `++ --`, `* & ! + - ~`, `sizeof`, `zerox`.

* `<-c` blocks until a value is available and yields type `T` for `chan(T)`; `c <-= v` sends. `?c` is 1 if a receive would not block; `c?` is 1 if a send would not block. The test is reliable only for channels shared between tasks of a single process (another process may race).
* `zerox p` (polymorphic operand only) yields a new fat pointer to a *copy* of the value.
* `sizeof` yields the size in bytes of an expression (not evaluated) or a parenthesised type; applied to a string constant it counts the terminator.
* **Casts**: `(type)expr`, `(alloc P)expr` (allocates storage, copies the value, yields a fat pointer of polymorphic name `P`), and tuple-to-complex casts. The only other polymorphic cast converts one polymorphic name into another.

**Binary operators** follow C with these rules: `*` `/` on arithmetic types, `%` on integral; pointer ± integer scales by the pointee size; shifts are logical for unsigned and arithmetic for signed first operands; relational and equality operators accept arithmetic and same-typed (or `void*`) pointers, and channels/polymorphic values against `nil`; `& ^ |` are integral; `&&`/`||` accept any mix of arithmetic and pointer operands.

**Constant expressions** are those fully evaluable at translation time: no calls, assignment, send/receive, increments; addresses of static objects are allowed.

**Assignment**: `= := += -= *= /= %= &= |= ^= <<= >>= <-=`. `:=` is the polymorphic *value* assignment (copies the pointed-to value between variables of the same polymorphic name and type; the destination must already own storage). `=` on polymorphic values copies the fat pointer. `<-=` sends. A compound assignment from a tuple cast assigns members in turn.

**Iterators.** `a :: b` makes the enclosing statement execute repeatedly with an implicit or explicit counter in `[a, b)`:

```
void copy(byte *to, byte *from) { to[0::strlen(from)+1] = *from++; }
void copy(byte *to, byte *from) { int i; to[i] = from[i=0::strlen(from)+1]; }
```

**Precedence** (high to low): `() [] -> .` | `! ~ ++ -- <- ? + - * & (cast) sizeof zerox` | `* / %` | `+ -` | `<< >>` | `::` | `< <= > >=` | `== !=` | `&` | `^` | `|` | `&&` | `||` | assignments.

## 2.8 Statements

`expression;`, labelled statements, blocks, selection, loops, jumps, exceptions, process control, allocation.

**Blocks.** `{ declarations statements }`. The symbol `!{` introduces a **guarded block**: at most one thread executes it at a time.

**Selection.**

* `if`/`else` (the dangling else binds to the nearest `if`).
* `switch expr { case k: … default: … }`; case expressions are unique integer constants; `break` terminates; absent `break`, control falls through.
* `typeof expr { case int: … default: … }` on a polymorphic expression; the *only* way to narrow a polymorphic value; within a case the (simple-variable) expression has the case's type.
* `alt { case m = <-c1: … case c2 <-= v: … }` — a fair select. Each case must contain a send or receive. The thread blocks until some case can proceed without blocking; if several are ready one is chosen at random; case expressions may be evaluated more than once, so side effects should be avoided. A `break` ends a case; without it execution continues into the next case's communication regardless of readiness. A channel may take part in at most one `alt` at a time. On channels with **variant protocols** each case is an assignment whose l-value type selects the protocol member; the set of cases must be exhaustive over the union of the channels' types.

**Loops.** `while`, `do … while`, `for(e1;e2;e3)` (all expressions optional; omitted `e2` means true).

**Jumps.** `goto label`; `continue [n]`, `break [n]` (multi-level: skip *n* enclosing loops/compounds); `return [expr]`; `become expr`.

* `become` replaces the current activation by the evaluation of *expr*. If it is a call, only the return type must agree; the caller's frame is overwritten by the callee's — mutual tail calls run in constant stack space.

**Exceptions.**

* `raise [id]` transfers control to the closest previously defined `rescue` in the function (or the named one). `rescue [id] { … }` is not executed in normal flow; execution falls through its end. Cascaded rescue blocks perform layered cleanup (see the example: allocate `a,b`; rescue { unalloc a,b; return 0 }; allocate `c`; rescue { unalloc c; raise }).
* `check expr [, "message"]` asserts; if `expr` compares equal to zero the runtime calls `ALEFcheck(location, message)` (default: print to stderr and exit). The location string has the form `file:line: func()`.

**Process control.**

* `proc f(args)` creates a new preemptively scheduled process running `f`; arguments are evaluated by the creator. What a process shares with its parent is defined by the implementation.
* `task f(args)` creates a coroutine in the same process. Tasks share memory (including each other's stacks) and are scheduled only at communication (`alt`, send, receive) and synchronisation (`QLock.lock`, `Rendez.sleep`) points. A process lives until all its tasks have exited; the program lives until all processes have.
* `par { s1; s2; … }` is fork/join: one process per statement, joined at the end; processes share the automatics and parameters of the enclosing function; the process that entered the `par` is the one that leaves it.

**Allocation.** `alloc a, b, …` reserves zeroed storage for each pointer l-value in left-to-right order (failure raises a `check` with "no memory"); for `chan` operands it also initialises the channel (and its buffers). `unalloc` releases; `nil` is accepted; a double or invalid release raises `check` "arena corrupted".

**Library synchronisation types.** `Lock` (spin lock, stateless, may be allocated dynamically, need not be released by its claimant) and `QLock` (blocking mutual exclusion with runtime state; must be unallocated only when unlocked).

## 2.9 Implementation notes for the Plan 9 runtime model

The reference implementation places all processes of a program in one address space; when a task performs a system call, all tasks of its process block. `lint`/`ulint` are defined but were not supported by the original compiler (this implementation supports them). Here `ALEFstack` sets the requested size of each new task stack (256 KiB by default, 16 KiB minimum), protected by guard pages. Channels may be involved in at most one `alt`. In an executable's symbol table, ADT member functions are named `Type_member`. `pragma lib` directs the loader to the needed library.

## 2.10 Grammar

The language has an LALR(1) grammar suitable for `yacc`; the implementation uses `bison` on `alef-cc/frontend/parl.y` with `%expect 2`. Its principal productions:

```
prog:      decllist
decl:      tname vardecllist ';'
         | tname vardecl '(' arglist ')' block
         | tname adtfunc '(' arglist ')' block
         | tname vardecl '(' arglist ')' ';'
         | typespec ';'
         | TYPEDEF ztname vardecl zargs ';'
         | TYPEDEF IDENTIFIER ';'
typespec:  AGGR ztag '{' memberlist '}' | UNION ztag '{' memberlist '}'
         | ADT ztag zpolytype '{' memberlist '}' | ENUM ztag '{' setlist '}'
adtfunc:   TYPENAME '.' name | indsp TYPENAME '.' name
block:     '{' autolist slist '}' | '!' '{' autolist slist '}'
```

(The implementation's grammar differs from this reference grammar chiefly in accepting C forms — mixed declarations and statements, comma expressions in loop headers, qualifiers, designated initialisers — described in Chapter 4.)
