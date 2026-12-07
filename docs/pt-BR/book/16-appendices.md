# Apêndices

# Apêndice A. Referência da linha de comando do driver

```
alefc [-6] [-c] [-static] [-ffreestanding] [-fstaticlibc] [-nostdlib]
      [-fPIC|-fpic|-fPIE|-fpie|-fno-pic|-fno-pie] [-fvisibility=v]
      [-fsanitize=checks] [-fno-sanitize=checks] [-f[no-]sanitize-recover[=checks]]
      [-pie|-no-pie|-static-pie|-shared] [-rdynamic]
      [-e entrada] [-mstack=end] [--format=bin] [--org=end]
      [-o arquivo[.c]] [-march=arch] [-mcpu=cpu] [-mabi=abi] [--target=tripla]
      [-std=padrão] [-g] [-g0] [-s] [-I dir] [-D def] entrada ...
```

| Opção | Significado |
|---|---|
| `-6` | Geração de código nativa (padrão: emitir C99 para o compilador do sistema). |
| `-c` | *Semântica Alef*: desliga as checagens de canal e de tipo. Não é "compilar sem linkar". Um nome de saída terminado em `.o` pede um objeto. |
| `-o arquivo` | Arquivo de saída. Um nome terminado em `.c` pede a forma intermediária C99; `.o` um objeto; caso contrário um executável. |
| `-S` (com `-6`) | Emitir texto assembly e parar (a rota assembly do back-end amd64). |
| `-static` | Link estático, sem interpretador e sem bibliotecas compartilhadas; passa `-f staticlibc`. |
| `-fstaticlibc` | A biblioteca C é a estática da própria toolchain (sem importações da libc do host; `exit()` é função de biblioteca). |
| `-ffreestanding` | Bare metal: sem entrada/saída específicas de SO, link estático, sem bibliotecas implícitas. Implícito numa tripla cujo SO é `none` ou `elf` e por `-mabi=bare`. |
| `-nostdlib` | Sem bibliotecas de runtime implícitas no link. |
| `-fPIE`, `-fpie` | Código independente de posição para executável: globais relativos a `rip`, chamadas para fora do arquivo pela PLT. **Padrão em amd64 Linux hospedado** (`__PIC__`/`__PIE__` = 2). |
| `-fPIC`, `-fpic` | Código independente de posição para objeto compartilhado: além disso, variável exportada de visibilidade `default` e chamada a função `default` do próprio arquivo passam pela GOT/PLT (interponíveis). Padrão quando a linha de comando tem `-shared`. |
| `-fno-pie`, `-fno-pic` | Código de endereço fixo. Um objeto assim não linka com `-pie`/`-shared`; combinar com `-no-pie`. |
| `-fvisibility=v` | Visibilidade padrão (`default`, `hidden`, `protected`, `internal`) de todo global que o arquivo define; `__attribute__((visibility("…")))` numa declaração tem precedência. |
| `-fsanitize=checks` | Verificações de comportamento indefinido em fontes C: `undefined` (todas), `signed-integer-overflow` (`+ - *`, `-` unário, `INT_MIN / -1`), `integer-divide-by-zero`, `shift` (= `shift-exponent`, `shift-base`), `null` (leitura/escrita por ponteiro nulo), `alignment` (por ponteiro desalinhado; membros de struct `packed` excetuados), `bool` (byte de `_Bool` diferente de 0/1), `bounds` (índice de array de tamanho conhecido; `&a[n]` válido, array como último membro de struct tratado como flexível), `float-cast-overflow`, `pointer-overflow` (volta no espaço de endereçamento, deslocamento não nulo em ponteiro nulo), `vla-bound`, `unreachable` (`__builtin_unreachable()` alcançado), `builtin` (`__builtin_ctz`/`clz` de zero), `enum` (aceito; nada a verificar em C). Uma verificação que falha chama a ABI comum do UBSan (`__ubsan_handle_*`), que o link obtém de `libalefubsan6.a`: um relatório `arquivo:linha:coluna: runtime error: …` por local em stderr (a coluna é omitida quando a construção vem de expansão de macro), e o programa continua; `UBSAN_OPTIONS=halt_on_error=1:exitcode=N` o interrompe. Outros sanitizers (`address`, `thread`, …) e `-fsanitize-trap` são recusados. |
| `-fno-sanitize=checks` | Remove verificações (nomes desconhecidos são ignorados). |
| `-fno-sanitize-recover[=checks]` | Essas verificações encerram o programa (`exitcode`, padrão 1) após o relatório; `-fsanitize-recover` restaura o padrão. |
| `-pie` | Linka executável independente de posição (`ET_DYN`, carregado em endereço aleatório). **Padrão em amd64 Linux hospedado.** |
| `-no-pie` | Linka executável de endereço fixo (`ET_EXEC`). |
| `-static-pie` | Executável estático independente de posição: sem intérprete; o código de partida aplica as próprias relocações (amd64 pelo `crt1.o`, RISC-V no início do `main`). |
| `-shared` | Linka objeto compartilhado (`.so`); valem `-Wl,-soname,nome` e `-Wl,--version-script=arquivo` (listas `global:`/`local:`, sem versões de símbolo). |
| `-rdynamic`, `-Wl,-E` | Executável dinâmico exporta os próprios globais, para as `.so` que ele carrega chamarem de volta. |
| `-e entrada` | Símbolo de entrada (padrão `main`; uma partida da biblioteca C usa `_start`). |
| `-mstack=end` | Ponteiro de pilha inicial definido pelo código de entrada de uma imagem freestanding. |
| `--format=bin` | Imagem binária crua em vez de ELF (o padrão para Z80). |
| `--org=end` | Endereço de carga de uma imagem crua (`0` para Z80 bare, `0x100` para CP/M). |
| `-march=arch` | Arquitetura-alvo (`x86_64`, `riscv64`, `z80` ou qualquer arquitetura com tabela). |
| `-mcpu=cpu`, `-mabi=abi` | Repassados ao assembler e ao linker; não interpretados. |
| `--target=arch-vendor-os-abi` | Tripla no estilo LLVM/GCC: grafia alternativa das três anteriores; vendor e SO são lidos e descartados (exceto `none`/`elf` ⇒ freestanding). |
| `-std=padrão` | Dialeto de C de um fonte `.c`: `c89`, `c99`, `c11`, `c17`, `c23`, `gnuNN` (Seção 4.6a). |
| `-g` / `-g0` | Emitir (padrão) / não emitir DWARF. |
| `-s` | Remover símbolos. |
| `-I dir`, `-D def` | Caminho de include e definições de macro para o pré-processador. |

**Ambiente.**

| Variável | Significado |
|---|---|
| `ALEFINC` | Diretório dos headers próprios de Alef (`alef.h`). |
| `ALEF_SYSINC` | Diretório dos headers de sistema (glibc, musl ou a libc da toolchain). |
| `ALEFC_CSTD` | O `-std=` passado ao pré-processador (padrão `gnu17`). |

**Programas relacionados.** `alef-as -march=<arch> [-x<máscara>] arquivo.s` monta; `alef-ld [-march=<arch>] [-d] [-pie] [-shared] [-soname nome] [-version-script arquivo] [-E] [-extralib lib] [-runpath dirs] [-e sim] [--format=bin] [--org=end] objetos… -o saída` linka; `tab2c` compila uma tabela de arquitetura num header C (executado pelo build).

**Alvos de make.** `make` (estágio 1), `make selfhost` (estágio 2), `make install` / `make install-alef-libc`, `make test` e seus componentes (`test-samples`, `test-native`, `test-pipeline-parity`, `test-object`, `test-link`, `test-c99`, `test-libm`, `test-libposix`, `test-libc-asm`, `test-alef-libc`, `test-bare`, `test-data-model`, `test-native-diag` e os opt-in `test-z80-native`, `test-riscv64-native`), os alvos focados `test-runtime-sanitize` e `valgrind-runtime`, o alvo informativo `make measure-process-overhead` e `make coverage`.

# Apêndice B. Palavras reservadas e comportamento dependente do modo

Palavras reservadas de Alef:

```
adt aggr alloc alt become break byte case chan check continue default do else enum
extern float for goto if int intern lint nil par proc raise rescue return sint
sizeof switch task tuple typedef typeof uint ulint unalloc union usint void while zerox
```

Palavras-chave de C aceitas nos dois modos (mapeadas ou ignoradas): `struct union enum typedef static extern const volatile register restrict inline signed unsigned short long char double _Bool _Complex _Noreturn __attribute__ __extension__ typeof __typeof__ __builtin_va_list va_start va_arg va_end va_copy sizeof`.

No *modo C* as seguintes palavras só de Alef são identificadores comuns: `alt proc task par become rescue alloc unalloc zerox tuple chan private` e os nomes inteiros fundidos `uint sint lint ulint usint` onde o contexto mostra um identificador; `check` é identificador após um nome de tipo; `raise` é identificador quando seguido de `(`.

# Apêndice C. Glossário

| Termo | Significado |
|---|---|
| **ABI** | Interface binária de aplicação: convenção de chamada, layout de dados, papéis de registradores. A implementação segue a System V AMD64 no amd64. |
| **ADT** | Tipo abstrato de dados: armazenamento de agregado mais funções-membro e controle de acesso (`adt`). |
| **alt** | A seleção justa e de várias vias de Alef sobre operações de canal. |
| **AST** | Árvore sintática abstrata. |
| **`Adres`** | O registro de forma de endereçamento do codificador de instruções amd64. |
| **Bootstrap / auto-hospedagem** | Construir o compilador com o compilador do sistema (estágio 1) e depois consigo mesmo (estágio 2). |
| **`cmode`** | A flag interna que seleciona as regras de C para um fonte `.c`. |
| **Promoção de tipo complexo** | Conversão implícita de um membro sem nome de um tipo complexo para o tipo do destino. |
| **`detuple()`** | Re-etiquetamento, recursivo, de uma tupla mal adivinhada como expressão vírgula. |
| **Eightbyte** | Uma unidade de oito bytes de um agregado, classificada INTEGER/SSE/MEMORY pela ABI System V. |
| **Ponteiro gordo** | Uma tag mais um ponteiro: a representação de um valor polimórfico. |
| **Freestanding** | Execução sem sistema operacional nem runtime implícito. |
| **Realimentação do lexer** | Reclassificação ou fusão de tokens pelo lexer, usando lookahead, antes de o parser vê-los. |
| **`Obj6`** | O formato de objeto relocável do projeto. |
| **Proc / task** | Um processo preemptivo / uma corrotina não preemptiva dentro de um processo. |
| **Reloc** | Um registro de relocação: uma correção a ser aplicada pelo linker. |
| **Fronteira de redirecionamento** | A linha entre front-end/módulos compartilhados e back-ends por arquitetura (Capítulo 5). |
| **Spill** | Salvar um registrador vivo na pilha em torno de uma operação que precisa dele. |
| **`Target`** | A visão em memória do compilador sobre uma tabela de arquitetura. |
| **`.tab`** | Uma tabela de descrição de arquitetura compilada antecipadamente pelo `tab2c`. |
| **`Tinfo`** | O registro por declaração de uma variável ou função num escopo. |
| **Tupla** | Uma coleção de tipos que forma um só objeto; construtor e destrutor. |
| **Protocolo variante** | Um canal que carrega vários tipos de mensagem, demultiplexados por `alt`. |
