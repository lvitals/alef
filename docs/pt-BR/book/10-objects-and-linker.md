# Capítulo 10. Arquivos-objeto, relocação e o linker

## 10.1 O formato de objeto `Obj6`

Os compiladores e o assembler escrevem, e o linker lê, um formato relocável próprio do projeto chamado `Obj6` (`objfmt/obj6.[ch]`). Ele faz o papel do ELF `ET_REL`, à maneira da toolchain do Plan 9, em que o linker lê o formato de objeto da própria toolchain e só emite um formato executável real na outra ponta. Escolher um formato privado mantém compilador e linker de acordo sobre exatamente a informação de que precisam, sem a generalidade (nem a dependência de um `<elf.h>` do sistema) do ELF.

Um objeto contém:

* uma imagem de **código** e uma de **dados** (cada uma um array de bytes);
* um **modelo de código** (versão 6: nenhum, PIC ou PIE) e, desde a versão 7, um **tamanho** por símbolo;
* uma **tabela de símbolos**: nome, seção (código ou dados), deslocamento, uma **visibilidade** (default, hidden, protected) e uma flag **`global`**. Só símbolos com `global = 1` participam da resolução *entre arquivos*; símbolos locais só são visíveis dentro do seu objeto. Um atributo **weak** é registrado para definições fracas;
* uma **tabela de relocações**: para cada correção, a seção e o deslocamento do campo corrigido, o tipo da relocação, o símbolo-alvo e um **addend** (equivalente ao `r_addend` de uma entrada ELF RELA). O addend é zero, exceto quando a referência é a um *elemento* de um array global (`&arr[i]`): o deslocamento em bytes precisa sobreviver do tempo de compilação até o momento em que o linker fixa o endereço final do símbolo.

`obj6write()`/`obj6read()` implementam uma ida e volta completa, testada por um teste unitário que inclui o arquivo vazio e um número mágico inválido.

## 10.2 Tipos de relocação

`objfmt/reloc.h` enumera os tipos. Novos tipos são sempre acrescentados ao final, para que os valores dos existentes nunca mudem.

| Tipo | Significado | Usado para |
|---|---|---|
| `RelAbs32` | endereço absoluto de 32 bits | (reservado; o mecanismo existe, nenhum registro de tabela o exercita) |
| `RelPC32` | deslocamento de 32 bits a partir do fim do campo | chamadas, saltos, operandos RIP-relativos |
| `RelAbs64` | endereço absoluto de 64 bits | endereço de símbolo carregado num registrador; endereço de função num slot de dados |
| `RelAbs16` | endereço absoluto de 16 bits | `JP nn`, `CALL nn`, `LD (nn),rr` do Z80 — a largura nativa de ponteiro dessa ISA |
| RISC-V `HI20`/`LO12` | as duas metades de `lui`/`addi` | endereço de um global; o par carrega a regra de arredondamento |
| RISC-V `Jal` | offset de salto de 20 bits | `jal` externo |
| `RelTpoff32` | deslocamento de uma variável TLS em relação ao ponteiro de thread | TLS local-exec num executável |
| `RelPCRel32` | `S + A − P` (como `R_X86_64_PC32`) | referências `sym(%rip)` a dados em código PIC/PIE |
| `RelGotPCRel32` | `S + A − P`, `S` uma entrada da GOT (`R_X86_64_GOTPCREL`) | endereço de símbolo que pode estar em outro módulo; relaxado para `lea` quando não está |
| `RelPlt32` | `S + A − P`, `S` uma entrada da PLT (`R_X86_64_PLT32`) | chamadas saindo de um objeto PIC/PIE |
| `RelGotTpoff32` | `S + A − P`, `S` a entrada da GOT com um deslocamento TLS (`R_X86_64_GOTTPOFF`) | TLS initial-exec; relaxada para local-exec dentro do executável |
| RISC-V `PcrelHi20`/`PcrelLo12I` | as duas metades de `auipc`/`addi`, um único valor relativo ao PC | endereço de global em código PIC/PIE |

**Contrato do placeholder.** O codificador escreve zero no campo corrigido; o linker soma o valor resolvido. Um placeholder não nulo ou uma correção fora de faixa é um defeito (verificado ao comparar objetos).

## 10.3 O linker `alef-ld`

O linker é um binário separado (`alef-ld/link.c`, ~1700 linhas) porque tem seu próprio `main`, que colidiria com o do compilador se fosse linkado junto.

**Entradas.** Objetos passados diretamente e arquivos `ar(1)` — o `ar` e o `ranlib` do sistema são aceitáveis, pois empacotar objetos compilados não é geração de código. Membros de arquivo com nome longo são lidos pela tabela de nomes estendidos (`/123` referindo a tabela `//`). Os membros ficam pendentes e são selecionados por símbolo: uma relocation não resolvida puxa o membro que fornece sua definição global. A busca repete até um ponto fixo, portanto dependências entre membros do mesmo arquivo também são extraídas; membros não referenciados não entram na imagem.

**Algoritmo.**

1. Concatenar o código e os dados de cada objeto num buffer cada; cada objeto é deslocado pela soma acumulada dos tamanhos dos anteriores.
2. Resolver o símbolo de cada relocação: primeiro contra a tabela de símbolos do *objeto que gerou a relocação* (isso cobre uma autorreferência a um símbolo não `global`, por exemplo uma função `static` cujo endereço está numa tabela do mesmo arquivo), depois contra a tabela *global* de todos os objetos. Uma definição `global` duplicada em dois objetos é erro; um símbolo indefinido também (exceto como descrito abaixo para linkagem dinâmica). Uma definição forte vence uma fraca *em qualquer ordem*.
3. Aplicar cada relocação usando os deslocamentos finais pós-junção. `RelPC32` é `alvo − (base final do objeto + deslocamento + 4)`; os tipos absolutos somam o endereço final.
4. Achar `main` entre os símbolos exportados (ou o símbolo nomeado por `-e`) e escrever o executável.

**Opções.** `-march=<arch>` seleciona a marca de máquina ELF pela tabela de arquitetura (nunca por teste de nome); `-e <símbolo>` escolhe o símbolo de entrada (usado pelo `_start` da biblioteca C); `-d`/`-extralib` selecionam linkagem dinâmica; `--format=bin` e `--org=<endereço>` selecionam a imagem crua.

## 10.4 O escritor ELF64

`objfmt/elf64.c` escreve executáveis ELF64. Um executável autônomo tem um primeiro segmento `PT_LOAD` para código e um segundo, de leitura+escrita e não executável, `PT_LOAD` numa base fixa para dados; não são necessários cabeçalhos de seção para executar. `elf64hdrsize()` expõe o cálculo do tamanho do cabeçalho para que endereços de código embutidos em tempo de compilação (endereços de função em dados) concordem com o layout. As quatro funções de escrita recebem um parâmetro explícito `machine` (62 para x86-64, 243 para RISC-V); um defeito em que a máquina era fixada no código produziu binários que se declaravam x86-64 contendo código RISC-V, e qualquer mudança neste escritor deve passar pela tabela de arquitetura.

**Informação de depuração.** O DWARF é produzido por `objfmt/dwarf.c`; a opção do driver `-g` (padrão) o emite, `-g0` o desliga, `-s` remove símbolos.

**Imagem crua.** `--format=bin` escreve código seguido de dados sem cabeçalho e sem padding, carregados em `--org`. Deliberadamente não é construído sobre a maquinaria de resolução de símbolos, PLT e DWARF do caminho ELF; é um pequeno merge-resolve-patch-write próprio.

## 10.5 Semântica de linkagem da linguagem-fonte

O linker decide o que é exportado pela flag `global` do objeto, e o compilador decide essa flag a partir da declaração:

* `intern` — e o `static` de C — produzem `global = 0`. Isso importa: dois arquivos sem relação podem definir cada um um array `static` privado de mesmo nome (um header real incluído por dois arquivos fez exatamente isso).
* *Definições* globais e `extern` produzem `global = 1`. Um `extern` numa definição é redundante em C mas comum (`extern int api_push(…) {…}` por expansão de macro) e deve ainda assim exportar; o compilador testa a exportação como "global ou externo", sendo só `intern` privado. A mesma regra vale para uma variável declarada `extern int x = 5;`: um inicializador é o sinal inequívoco de que é uma definição.
* Símbolos nomeados pelo `weak_alias` de C são registrados como fracos.

## 10.6 Linkagem estática e dinâmica

**Estática.** `alefc -static` (e os modos freestanding) linkam objetos e arquivos sem interpretador, sem bibliotecas compartilhadas e sem segmento dinâmico. Símbolos indefinidos no fim são erros. Um programa hospedado linkado estaticamente usa a libc e o código de partida da própria toolchain (Capítulo 12).

**Dinâmica (`-d`).** O linker implementa linkagem dinâmica ELF real contra os objetos compartilhados do sistema: `PT_INTERP`, `PT_DYNAMIC` com entradas `DT_NEEDED`, uma GOT e uma PLT. Uma *chamada* a função indefinida vira um stub PLT (`JMP [rip+disp32]` pelo seu próprio slot GOT, relocação `R_X86_64_JUMP_SLOT`); uma referência a *dado* vira um slot GOT (`R_X86_64_GLOB_DAT`; ver "Dados de outros módulos" abaixo). Num executável, `DF_1_NOW` força o loader a resolver tudo antes de a entrada do programa executar; um objeto compartilhado usa ligação sob demanda (Seção 10.6a). A busca de bibliotecas lê o `.dynsym` de qualquer objeto compartilhado ELF64 real, semeando `libc.so.6` primeiro e recorrendo a tudo que `ldconfig -p` lista. Símbolos fracos de biblioteca (como o `signal` da glibc) resolvem. A linkagem dinâmica é opt-in (`-d`): sem a flag, a resolução contra uma libc do sistema nem é tentada, por projeto.

Contra a musl o nome `DT_NEEDED` resultante é `libc.so`, que é a autorreferência da própria musl (seu loader fixa o soname no código); o `ldd` da glibc reporta um falso "invalid ELF header" para qualquer binário musl. Executar o binário funciona.

**Ciclo de vida estático.** O Obj6 v3 transporta `.init_array` e `.fini_array` separadamente, incluindo suas relocações. O linker concatena os payloads e sintetiza `__init_array_start/end` e `__fini_array_start/end`; a libc percorre esses intervalos no startup e no encerramento, e uma imagem dinâmica também os declara em `DT_INIT_ARRAY`/`DT_FINI_ARRAY`. `__attribute__((constructor))`/`((destructor))` os preenchem. `dlopen` numa imagem linkada estaticamente responde "Dynamic loading not supported", como na musl estática.

**Dados de outros módulos.** Toda referência a variável que o objeto não define passa pela GOT, em todos os modelos de código amd64 (o encoder carrega o endereço num registrador morto naquele ponto): o linker relaxa a carga para `lea` quando a variável entra no link, e a aponta para um slot da GOT ligado por `R_X86_64_GLOB_DAT` quando ela está numa biblioteca compartilhada. Isso substituiu uma lista fixa de imports conhecidos (`stdin`, `stdout`, …); qualquer outra variável de biblioteca (`optind`) era lida no endereço errado.

## 10.6a Código independente de posição, PIE e objetos compartilhados

**Código.** Com `-fPIE`/`-fPIC`, o encoder amd64 endereça um global como `[rip+disp32]` e toma seu endereço com `lea sym(%rip)`; uma forma sem codificação independente de posição é erro, citando o símbolo. RISC-V usa `auipc`+`addi`. Variáveis thread-local de outro módulo, ou de um objeto compartilhado, usam initial-exec (`add sym@gottpoff(%rip)`), que o linker transforma de volta em local-exec quando a variável acaba no executável.

**PIE.** `alef-ld -pie` escreve `ET_DYN` linkado no endereço 0, com `PT_PHDR` primeiro (o loader deduz dele o deslocamento de carga). Todo ponteiro guardado em dado gravável vira `R_X86_64_RELATIVE` (ou `R_X86_64_64` com símbolo, para símbolo de outro módulo); qualquer outra relocação absoluta — ponteiro em código ou `.rodata`, ou objeto compilado sem `-fPIE` — é recusada, citando o arquivo-fonte e o símbolo. `DT_FLAGS_1` leva `DF_1_PIE`.

**PIE estático.** Sem intérprete, o linker dispõe as relocações relativas em `.data` entre `__alef_rela_start` e `__alef_rela_end`, depois de uma palavra `__alef_rela_base` que guarda o próprio endereço de link; o código de partida a compara com onde a encontra e aplica a tabela antes de qualquer outra coisa (amd64: `crt1.o`; RISC-V: as primeiras instruções do `main`). Uma `.dynamic` mínima (`DT_FLAGS_1 = DF_1_PIE`) e um `PT_DYNAMIC` deixam as ferramentas reconhecerem o arquivo e a libc achar seu endereço de carga por `_DYNAMIC`, que o linker define.

**Objetos compartilhados.** `alef-ld -shared` escreve `ET_DYN` sem intérprete. Toda definição global que não é `hidden` é exportada (`.dynsym`, `.hash` SysV), com tipo, tamanho e a seção real. Funções são ligadas sob demanda (PLT0 chamando o resolvedor do loader), como faz o linker padrão. Uma variável de visibilidade `default` que o código alcança pela GOT mantém um slot ligado contra o próprio export, de modo que a cópia do executável (*copy relocation*) é a que os dois usam; uma chamada a função `default` passa pela PLT, então uma definição do executável ou de uma biblioteca pré-carregada tem precedência. Símbolos `hidden` e `protected` ficam ligados dentro do objeto. Variáveis thread-local ganham uma entrada da GOT preenchida por `R_X86_64_TPOFF64`, com `DF_STATIC_TLS`. Um objeto compartilhado depende só das bibliotecas que sua linha de link nomeia (e da libc); um símbolo não definido em lugar nenhum fica para o loader. `DT_RUNPATH` guarda só os caminhos pedidos, mais o diretório do runtime Alef quando o objeto depende dele.

## 10.7 Como o linker é testado

O linker é testado por pares de arquivos que linkam uma chamada entre arquivos, uma variável global entre arquivos, uma tabela de ponteiros para função entre arquivos e arquivos `.a` reais. Os testes de archive incluem extração simples, exclusão de um membro não referenciado que causaria definição duplicada se entrasse e uma dependência transitiva `main` → `first` → `second` em três objetos. Os testes de modo objeto compilam um arquivo só com referências `extern`, conferem seu número mágico e confirmam que o *mesmo* fonte com `main` é recusado como executável autônomo. Em escala, o linker une os objetos do próprio compilador self-host e os objetos da camada POSIX da biblioteca C. Dois defeitos que só existiam quando mais de um arquivo era linkado são instrutivos: `static` estava mapeado para um qualificador ignorado (então os globais privados de todo arquivo eram exportados e colidiam), e o endereço de dado do mesmo arquivo escrito como imediato estava errado para qualquer arquivo que não fosse o primeiro do link, sem diagnóstico — o programa linkava e lia o endereço errado em tempo de execução. Ambos estão hoje cobertos por testes permanentes de link.

A independência de posição tem dois programas de teste próprios. `tests/unit/test_pcrel.c` linka objetos codificados à mão com cada relocação nova, compila C com todos os modelos de código e verifica que nenhuma referência absoluta em código sobrevive, e executa PIE e PIE estático (duas vezes, para ver o endereço de carga mudar) em amd64 e, sob `qemu-riscv64`, em RISC-V. `tests/unit/test_shared.c` constrói objetos compartilhados com o `alefc` e os carrega por `dlopen` e a partir de programas do compilador do host e do `alefc`: dados exportados e ponteiros para função, *copy relocation* de uma variável que a biblioteca altera, interposição de função `default` (não de uma `protected`, e via `LD_PRELOAD`), atributos de visibilidade e `-fvisibility=hidden`, version scripts, construtores, variáveis thread-local entre threads e via `dlopen`, uma biblioteca escrita em Alef, *lazy binding* e as recusas. O próprio compilador self-host é construído como PIE, de modo que toda execução dos testes exercita código independente de posição em escala real.
