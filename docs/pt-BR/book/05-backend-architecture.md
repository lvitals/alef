# Parte III — Geração de código

# Capítulo 5. Arquitetura do back-end e a fronteira de redirecionamento

Os back-ends traduzem o programa numa forma executável. O back-end C99 ainda lê a AST com tipos verificados; os back-ends nativos leem apenas a Alef IR produzida pelo middle-end (Capítulo 4A). Este capítulo descreve como são organizados e — mais importante — onde se traça a linha entre código compartilhado e código específico de alvo, pois essa linha é o que torna a toolchain redirecionável.

## 5.1 Duas famílias de back-end

**O back-end C99** (`cemit.c`, com ganchos em `codegen_c.c`) reemite o programa como C99, que o compilador do sistema compila. São suportados tipos escalares, ponteiros, arrays, `aggr`/`union`/`adt` (emitidos como blobs opacos de bytes, porque o front-end já reduziu todo acesso a membro a aritmética de bytes), tuplas, todo o fluxo de controle inclusive o iterador `::`, `proc`/`task`/`chan`, `alt`, `par`, blocos guardados, `zerox`, ADTs polimórficos, `check`/`rescue`/`raise`. Chama a `libalef` para a concorrência (Capítulo 11). Existe para que a linguagem inteira rode onde houver um compilador C. Limites documentados remanescentes incluem `become` nesta rota e inicializadores estáticos mais complexos que uma constante escalar.

**Os back-ends nativos** geram código de máquina. São o assunto desta Parte. Há um por arquitetura, cada um no seu diretório `alef-cc/backend/<arch>/`.

## 5.2 A fronteira de redirecionamento

A regra organizadora é enunciada como um contrato:

> Adicionar uma arquitetura pode exigir um novo diretório de back-end — isso é esperado. O que não pode acontecer é duplicar o que é genuinamente compartilhado: todo o parser e o verificador de tipos, a camada de consulta ao alvo, a camada de descrição de máquina, o assembler, o linker e os formatos de objeto.

As partes compartilhadas e específicas são:

| Compartilhado por todos os alvos | Específico de um alvo |
|---|---|
| lexer, parser, verificador de tipos, reescrita de AST (`alef-cc/frontend/`) | seleção de instruções, modelo de registradores, redução da convenção de chamada (`alef-cc/backend/<arch>/`) |
| redução (lowering) para a Alef IR e seu verificador (`alef-cc/middle/`, Capítulo 4A) | (nada: a IR é neutra quanto ao alvo) |
| `isa/isa_target.[ch]` — consultas sobre a tabela de arquitetura | a própria tabela de arquitetura (`isa/tables/<arch>.tab`) |
| `target/` — resolução do alvo (`Target` = Arch + ABI + Platform) e modelo de dados de C (`TargetInfo`) | as entradas que descrevem a nova Arch/ABI/Platform |
| `alef-as` (codificador genérico dirigido por tabelas), `alef-ld`, `objfmt/` (formatos de objeto e executável por *formato*, nunca por CPU) | peças de runtime específicas de alvo (soft-float, startup: `runtime/`) |
| `libc/sources.mk`, `libc/src/` — algoritmos portáveis | `libc/config/<arch>.mk`, `libc/platforms/<platform>/` |

Duas regras mantêm compartilhados os módulos compartilhados:

1. Nenhum módulo compartilhado contém um `if (arch == X)` nem um `switch (arch)`; se um módulo compartilhado precisa saber algo sobre o alvo, esse fato é um campo da tabela de arquitetura (por exemplo o número de máquina ELF `.ELFMACHINE`, consumido pelo linker através da camada `Target` e não por um teste de nome).
2. Dentro de `alef-cc/backend/<arch>/` o código específico de arquitetura é o *ponto*, não um vazamento.

Uma alternativa de projeto que vale discutir: um único arquivo despachante com uma tabela operador-para-mnemônico parametrizada por alvo. Parece atraente, mas não se sustenta. Uma segunda arquitetura mostra que a seleção de instruções é onde as arquiteturas mais *diferem* (modelo de registradores, largura de ponteiro, convenção de chamada, disponibilidade de modos de endereçamento), e que um `switch(arch)` dentro de um arquivo é menos claro do que um arquivo por arquitetura. A infraestrutura compartilhada que realmente compensa é a *IR* (Capítulo 4A), a camada de *consulta* (`Target`, `IsaTarget`) e a camada de *modelo de dados* (`TargetInfo`), não a lógica de seleção. Se algum dia surgir um padrão um-para-um genuinamente repetitivo entre dois back-ends reais, promovê-lo a mecanismo compartilhado é uma nova decisão, a tomar com nova evidência.

## 5.3 A interface do back-end

`alef-cc/backend/backend.h` é o único contrato entre o middle-end e os back-ends. Cada back-end define um descritor `const Backend`: `irfunc` (gera uma função da IR), `irglobal` (emite um global), `finish` (escreve o objeto), `print` (escreve texto assembly) e os opcionais `irsupports` e `toplevelasm`. Tudo atravessa a fronteira como IR, junto com um `CompilationContext` (alvo, modelo de dados, opções de geração de código); um back-end nunca vê a AST. O registro `alef-cc/backend/backend.c` é o único arquivo que sabe quais back-ends um dado build contém. O front-end nunca inclui um header de arquitetura nem chama uma função de arquitetura diretamente (`make test-architecture` garante isso).

O alvo é selecionado no driver (`--target=<produto>`, ou `-march`/`-mcpu`/`-mabi`) e resolvido uma única vez, por `target_resolve()` em `target/target.c`, num `Target`: uma *Arch* (a ISA), uma *ABI* (que seleciona o modelo de dados) e uma *Platform* (Linux, CP/M, bare metal), mais *capacidades* nomeadas (`concurrency_runtime`, `elf`, `raw_binary`, `hosted`, `freestanding`, …). As decisões são tomadas a partir dessas capacidades, nunca por um teste como `arch == x86_64`. O back-end então carrega a descrição de ISA da Arch (`target_load()` em `isa/isa_target.c`, um `IsaTarget`), que empacota o `TabArchInfo` (largura de palavra, endianness, alinhamento de instrução, alinhamento de pilha, red zone, máquina ELF), a tabela de registradores e as listas nomeadas de registradores de ABI declaradas em `isa/tables/<arch>.tab`. Um defeito que vale lembrar explica a disciplina: num certo momento o driver perdia o alvo no passo de compilação C, gerava código amd64 por um literal `target_load("x86_64")` e só depois entregava o objeto a um linker Z80 — corrupção silenciosa do conjunto de instruções. O alvo agora é propagado por todos os estágios, e um alvo cuja redução está incompleta é recusado explicitamente, em vez de mal gerado.

## 5.4 Duas formas de chegar ao código de máquina

| | Codificação direta | Assembly textual |
|---|---|---|
| Usado por | amd64 (`six_encode()`/`asm6.c`) | RISC-V, Z80; também amd64 com `-S` |
| A seleção emite | bytes codificados num buffer | texto assembly |
| Codificador | escrito à mão (`asm6.c`) | `alef-as`, dirigido por `isa/tables/<arch>.tab` |
| Custo | nenhum extra | uma fronteira de processo/biblioteca e uma ida e volta em texto |
| Benefício | velocidade; o caminho mais antigo e mais testado | uma nova arquitetura precisa de uma tabela, não de um codificador |

Para amd64 as duas rotas existem para que possam ser conferidas uma contra a outra. O assembler também é linkado ao compilador como biblioteca (`alef-as/asmlib.c`), de modo que o texto de `-S` permanece disponível sem um segundo codificador, e o assembly inline (Seção 6.9) é codificado pela mesma tabela.

**Medição de equivalência.** Como provar que duas rotas geram código equivalente? As duas rotas amd64 são comparadas com quatro critérios: *paridade semântica* (mesmo status de saída pelas duas rotas em todo programa de teste nativo), *paridade externa* (programas reais grandes construídos pela rota de texto se comportam identicamente, inclusive nas suas próprias suítes de teste), *paridade de objeto* (símbolos, seções e relocações equivalentes entre os dois objetos) e *paridade de bytes* (bytes idênticos onde uma codificação tem forma canônica única). As paridades de objeto e de bytes não são, por projeto, idênticas byte a byte: as diferenças caem em duas classes benignas — o assembler registra um símbolo local para cada rótulo (o codificador direto resolve rótulos internos em memória) e não alinha slots de dados como o codificador direto faz; e o `mov reg,imm` da tabela usa a forma geral `C7 /0` (um byte mais longa que a curta `B8+r`) e referências a símbolos são RIP-relativas e não absolutas — diferenças de comprimento de instrução que se propagam pelos deslocamentos sem mudar o significado. Um gate permanente também compara status, stdout, stderr e um efeito persistente em arquivo em 14 pares de programas. A rota de texto custa um pouco mais de tempo de compilação que a codificação direta (ela formata e relê texto); `make measure-process-overhead` informa a razão sem transformar carga da máquina em falha de correção. O Capítulo 14 discute o método.

## 5.5 O modelo de dados

`target/target_info.[ch]` define o modelo de dados de C — tamanho e alinhamento de `char`, `short`, `int`, `long`, ponteiros, `size_t`, canais e tipos de ponto flutuante, endianness e o sinal de `char` — como um `TargetInfo` imutável, selecionado pela ABI do alvo em vez de fixar LP64. O modelo de dados é propriedade da ABI, não da ISA: duas ABIs da mesma arquitetura podem expor `TargetInfo`s diferentes. É isso que permite que um Z80 com registradores de 8 bits e ponteiros de 16 bits seja um alvo legítimo: lá `char = 1`, `short = int = ponteiro = 2` e `lint = 8`. O modelo de dados é independente da largura da ISA; uma "CPU de 8 bits com ponteiro de 16 bits" e uma máquina "ILP32" são ambas expressáveis. As larguras aceitas são 8, 16, 32 e 64 bits, com `CHAR_BIT` sempre 8.

## 5.6 Consumindo a tabela de arquitetura

A tabela é a fonte de verdade para largura de palavra, alinhamento, registradores, listas de registradores de ABI, relocações e codificações. O compilador a consome onde tem uso: os registradores de argumento inteiros do back-end amd64 vêm da lista `.ABI CALL_INT`; o frame de pilha é arredondado ao `.STACKALIGN` da tabela. Dois campos deliberadamente *não* são consumidos ainda (`.REDZONE`, `.WORDSIZE`) porque nenhuma lógica dos back-ends depende deles (não há otimização de red zone para funções-folha, e a largura de palavra é implícita nos tipos `long`/ponteiro); inventar um uso artificial só para "consumir o campo" foi rejeitado. Os registradores de argumento de ponto flutuante (XMM0–7) também ainda são selecionados pelo back-end e não por `.ABI CALL_FLOAT`, porque na tabela de registradores suas posições no array não coincidem com suas codificações como ocorre com os dezesseis registradores gerais de 64 bits (a tabela declara esses primeiro, em ordem de codificação, de modo que um índice de array é igual ao número do registrador de hardware e pode ser usado diretamente como operando).

## 5.7 Roteamento do driver

O driver despacha pelo *alvo*, não por um teste de nome de arquitetura: qualquer arquitetura que não seja a de codificação nativa toma a rota "o compilador emite texto; `alef-as` codifica". Para um alvo sem runtime dinâmico — Z80, bare-metal — o driver omite a receita de link dinâmico (`-d` e o objeto compartilhado de runtime), apropriada apenas onde há um loader dinâmico. `--target=<arch>-<vendor>-<os>-<abi>` (uma tripla no estilo LLVM/GCC) é apenas grafia alternativa de `-march/-mcpu/-mabi`: os campos vendor e SO são lidos e descartados (um SO `none` ou `elf` implica `-ffreestanding`), o campo ABI é opcional. `-march`, `-mcpu` e `-mabi` são repassados ao assembler e — importante — ao linker; esquecer o linker uma vez produziu um ELF cujo cabeçalho declarava x86-64 contendo código de máquina RISC-V. `-mcpu` seleciona um processador de uma tabela que declara vários (registros `.CPU`, Seção 8.7); na família Z80 cada processador é uma arquitetura própria, então `-mcpu=r800` sozinho seleciona o R800 e `-march=z80 -mcpu=r800` é um erro que aponta para `-march=r800`. `alefc --target=x86_64-linux-gnu` e `alefc -march=x86_64` produzem executáveis idênticos byte a byte.

## 5.8 Princípios para geradores de código

Três princípios se repetem em todos os back-ends e vale enunciá-los uma vez:

1. **Falhar alto, nunca gerar código errado.** Uma construção que um back-end não implementa termina em `fatal()` com mensagem, nunca em saída silenciosamente errada. (O corolário vale para o compilador como um todo: nunca deve travar diante de qualquer entrada.)
2. **Decidir a partir do registro autoritativo.** Se um objeto é local, decide-se pelo seu `Tinfo`; se um símbolo é exportado, pela sua linkagem declarada; o tamanho de um objeto, pelo seu tipo declarado — nunca a partir de um nó que uma reescrita anterior estreitou.
3. **Seleção de instruções é separável da codificação.** A seleção é onde a correção é duramente conquistada (pressão de registradores, classificação de ABI, regras de promoção); a codificação é mecânica. Mantê-las separáveis é o que permite trocar o codificador por uma tabela.

## 5.9 Acrescentando um back-end ao build

Quais back-ends um build contém é decidido pelos descritores de produto `products/<produto>.mk` (selecionados com `make ALEF_TARGETS=…`; todos por padrão), que definem as macros `ALEF_ARCH_*` testadas por `backend.c`. Um novo back-end precisa ser adicionado a *ambas* as receitas de build: o build de bootstrap e o build auto-hospedado. Omitir a segunda deixa o compilador auto-hospedado com um erro de link por símbolo indefinido mesmo que o primeiro build passe; a receita de cada back-end é deliberadamente paralela para que a omissão seja visível.
