# Parte II — O front-end

# Capítulo 3. Arquitetura do front-end: pré-processamento, léxico, parser, símbolos e tipos

O front-end transforma texto-fonte numa árvore sintática abstrata (AST) com tipos verificados. É compartilhado por todo alvo e pelas duas linguagens-fonte. Seus arquivos são `main.c` (driver), `lex.c` (lexer), `parl.y` (gramática), `tree.c` (construção de árvore, dobra de constantes), `type.c`, `type2.c`, `type3.c` (verificação de tipos), `decl.c` (declarações e escopo), `func.c` (verificação de chamadas), `init.c` (verificação de inicializadores), `pack.c` (name-mangling para transporte em canal), `misc.c` e `mpatof.c` (utilitários, conversão de constantes de ponto flutuante).

A dificuldade dominante deste front-end não é um algoritmo isolado; é que uma só gramática e uma só tabela de símbolos precisam servir a duas linguagens cujas regras léxicas e de declaração discordam, enquanto o parser continua sendo uma máquina LALR(1) comum. Grande parte deste capítulo trata de como isso é conseguido.

## 3.1 Pré-processamento

O front-end faz fork de um pré-processador C externo e lê sua saída. Três decisões tornam o processo reprodutível:

* **`-undef`.** Headers de sistema reais guardam extensões GNU atrás de `#if defined(__GNUC__)`; o compilador não implementa o caminho GNU, então o pré-processador roda com `-U__GNUC__` (e `-U__SIZEOF_INT128__`), que faz os headers tomarem seus ramos portáveis.
* **Um padrão de linguagem fixo.** O `-std` padrão do próprio pré-processador é um alvo móvel: quando o padrão do compilador do sistema mudou de `gnu17` para `gnu23`, `<stdarg.h>` passou a expandir `va_start` para outro builtin e `<string.h>` passou a definir `strchr` e afins por uma expressão `_Generic` (sintaxe C11/C23), só para imitar a sobrecarga const-correta de C++. O driver portanto sempre passa `-std=`: o valor da variável de ambiente `ALEFC_CSTD`, se definida, senão `gnu17` (C17 é C11 mais correções — um ponto fixo no tempo, em vez de o que o compilador local escolher).
* **Caminhos de include.** `ALEFINC` seleciona o diretório dos headers próprios de Alef (`alef.h`); `ALEF_SYSINC` seleciona os headers de sistema (uma glibc, uma musl ou a libc da própria toolchain). Não há substitutos locais ao projeto para headers de sistema.

O controle de linha/arquivo do compilador segue a saída `#line` do pré-processador; os diagnósticos são reportados contra o arquivo original, com a cadeia de includes.

## 3.2 Análise léxica

### 3.2.1 Estrutura

O lexer tem três camadas:

1. `rawlex()` — um scanner que lê caracteres e devolve um token, resolvendo identificadores na tabela de símbolos.
2. `yylex_()` — uma *camada de realimentação* com um pequeno buffer de pushback, que pode olhar vários tokens crus à frente e reclassificar ou mesclar tokens antes de o parser vê-los.
3. `yylex()` — um invólucro fino que registra os dois últimos tokens devolvidos (`lasttok`, `lasttok2`) e faz alguns últimos ajustes.

Um buffer de pushback de até quatro posições (`pushtok[]`/`pushval[]`, com o contador `npush`) guarda tokens lidos adiante mas ainda não entregues. Ele é consumido no início de `yylex_()`, o que tem uma consequência que governa o projeto: um token reproduzido do buffer **contorna** toda a lógica de classificação da camada. Qualquer regra de lookahead que devolve um token ao buffer deve portanto ter decidido antes sua classificação final, e quaisquer duas regras que compartilham um token-gatilho devem ser fundidas num só bloco de lookahead; se dois blocos fazem cada um seu `nextraw()`, o segundo perde silenciosamente o token que o primeiro devolveu.

### 3.2.2 Tokens e símbolos

A tabela de símbolos é uma tabela hash de registros `Sym` (nome, `lexval` — a classe de token que o nome denota no momento —, `ltype`, o tipo associado, um vínculo `instance` para o `Tinfo` da variável e algumas flags). As palavras-chave são inseridas na inicialização com suas classes de token. Resolver um identificador devolve:

* o token da palavra-chave;
* `Tid` para um identificador comum;
* `Ttypename` para um nome que denota um tipo no momento (carregando o `Type` e o `Sym` num agregado `Tysym`);
* `Tsname` para um membro de enumeração.

O valor semântico do token de um nome de tipo vive em `.ltype`, não em `.sym`; construir um token identificador a partir de um nome de tipo exige montar um valor novo com a forma do identificador.

### 3.2.3 Constantes

Literais inteiros aceitam sufixos de C (`u`, `l`, em qualquer combinação). Literais de ponto flutuante são convertidos por `mpatof()` (um port do conversor do original) em Alef, e por `strtod`/`strtof`/`strtold` da biblioteca C em fontes C, porque o conversor portado truncava por uma unidade na última casa; constantes de ponto flutuante hexadecimais (`0x1.8p3`) têm conversor próprio (`hexfloat()`). O campo do nó que carrega o valor de ponto flutuante é um `double` (já foi um `float`, truncando silenciosamente todo literal que passasse por ele). Literais `long double` carregam mantissa de 64 bits. Literais de string são inseridos como objetos nomeados sintéticos (`.sN`), para que possam receber endereços e relocações como qualquer dado. Literais de string adjacentes são concatenados no lexer (`mergestrings()`), porque a gramática não tem produção para dois tokens de string consecutivos; a fusão também deve ocorrer quando uma string é o token espiado após um `?` (Seção 3.2.5).

### 3.2.4 Por que realimentação no lexer

Um parser LALR(1) decide entre deslocar e reduzir olhando um token. Várias construções precisam de mais:

* `struct Tag` usada como *referência* a um tipo declarado versus `struct Tag { … }` *definindo* um — o token após `Tag` decide;
* `T [3]` como parâmetro de array anônimo versus `T [ variante ]` (a sintaxe própria de Alef para instanciar um ADT parametrizado) — o token após o `[` decide;
* `typedef struct Tag Alias;` em que uma tag nova é usada e declarada adiantada de uma só vez.

Tentativas de resolver isso na gramática produziram dezenas de conflitos shift/reduce e reduce/reduce (a saída de `-Wcounterexamples` confirmou que eram ambiguidades genuínas, não limitações da ferramenta). O lexer, ao contrário do parser, pode olhar quantos tokens crus precisar, e já detém a informação necessária (se um nome é atualmente um tipo). A regra de projeto é portanto: **resolver no lexer, antes de o parser ver o token, toda decisão que precise de mais de um token de lookahead**, e manter fixa a contagem de conflitos da gramática (`%expect 2`).

### 3.2.5 As regras de realimentação

As regras implementadas em `yylex_()` e nas funções que ela chama (`structword()`, `typeword()`, `question()`, …) são, na ordem em que surgem:

1. **Colapso de tag.** Após `struct`/`union`/`enum` (`Taggregate`, `Tunion`, `Tset`), o lexer espia o próximo token. Se não for um tipo já conhecido, a tag é *nova* e a construção é (por ora) uma definição; se um `{` segue uma tag já conhecida, é a conclusão legítima de uma declaração adiantada; caso contrário é uma *referência* e o par colapsa no `Ttypename` da tag. Para uma tag nova seguida de outro identificador ou de `*` (`typedef struct T Alias;`, `struct T *p;`), a tag é declarada adiantada na hora (como tipo incompleto) e colapsada do mesmo modo.
2. **`struct Tag {…} Tag;`.** Após a chave de fechamento de uma definição, o lexer é armado com a tag recém-fechada (`armtag()`); o próximo identificador, se tiver a mesma grafia e for seguido de um `;` puro, é a repetição redundante da tag (estilo Alef) e é pulado; se for seguido do início de um declarador (`[`, `=`, …) é um nome de declarador real e é mantido. Em Alef, `typedef union V {…} V;` dá ao alias a mesma grafia da tag; uma exceção de uso único (`nextistid()`) faz o alias resolver como identificador simples na primeira vez em que é visto. (Em fontes C as tags estão em espaço de nomes separado e nenhum dos dois artifícios é necessário; Seção 3.5.)
3. **Parâmetros de array.** Após um nome de tipo ou palavra-chave de tipo, `[` seguido de constante é reclassificado para um token dedicado `Tarraylb`, e `[` seguido de `]` para `Tarrayelb`; nenhum dos dois pode iniciar uma lista de variantes, então o parse fica inambíguo. Uma base feita de dois modificadores C combináveis (`unsigned short [3]`) precisa de mais um token de lookahead, pois o primeiro modificador é reproduzido do buffer. `unsigned long long [N]` também é suportado.
4. **Identificadores de palavras fundidas.** Os nomes de tipo fundidos nativos de Alef (`uint`, `sint`, `lint`, `ulint`, `usint`) e a palavra-chave de comando `check` colidem com identificadores comuns de C (`typedef unsigned u_int, uint;`, `lua_Number check = …;`, `static void check(…)`). Um `check` de Alef só pode iniciar um comando, nunca seguir um nome de tipo; uma palavra fundida diretamente seguida de `,` ou `;` só pode ser declarador. O lexer portanto reclassifica esses casos para `Tid` nessas posições (permanentemente para `check`, por ocorrência para as palavras fundidas). Em fontes C todas as palavras-chave só de Alef são identificadores comuns.
5. **Desambiguação de `?`.** `?` é ao mesmo tempo o operador condicional de C e o teste pós-fixo "pode-enviar" de Alef. O lexer espia o token seguinte para decidir; se esse token inicia uma string literal de várias partes, o espia funde a string primeiro.
6. **Nomes colidentes.** Quando uma mesma grafia nomeia um tipo e também uma função ou variável (espaço de nomes unificado de Alef; Seção 3.5), um conjunto de heurísticas limitadas decide, pelos tokens seguintes, que um token de nome de tipo é na verdade um identificador nessa posição: um nome de tipo puro seguido de `(` é uma chamada ou declarador, a menos que o conteúdo entre parênteses seja exatamente um identificador seguido de `)` (o idioma `Tipo (nome)(args)`); um nome de tipo logo após uma palavra-chave de tipo base e seguido de `(`, `,`, `)`, `;`, `=` ou `[` é um nome declarado; e assim por diante. Essas heurísticas precisam de pushback de três tokens. São mantidas para fontes Alef; fontes C não precisam delas.

## 3.3 A gramática

A gramática (`parl.y`, ~3400 linhas incluindo ações) é processada por `bison -y -d` e tem exatamente dois conflitos esperados. Decisões estruturais notáveis:

* **Declarações e comandos se intercalam.** A gramática de referência exige todas as declarações de um bloco antes dos comandos (`autolist slist`). C99 permite intercalar. Acrescentar uma alternativa de declaração a `nlstmnt` mantendo `autolist` produziu 4 conflitos shift/reduce e 38 reduce/reduce, porque as alternativas vazias de `autolist` e de `slist` podiam ambas reduzir no mesmo ponto. `autolist` foi portanto removida: um bloco é um único `slist` e uma declaração é mais um comando. Duas consequências tiveram de ser tratadas: o `Tipo x = e;` combinado é desaçucarado numa atribuição *no ponto da declaração* (para que a atribuição fique no lugar certo da sequência), e a lista de locais do bloco (necessária ao layout de pilha e ao back-end C99) é reconstruída a partir da cadeia de `Tinfo` do bloco, que o `pushdcl()` de cada declaração preenche incrementalmente.
* **Comandos que definem tipos.** Um `struct S { … };` local (sem instância) é um comando de declaração: a alternativa `sclass typespec vardecllist ';'` espelha a regra do escopo de arquivo.
* **Classes de armazenamento antes de tipos.** `sclass` (que reduz de vazio) é o ponto de entrada único de toda alternativa de declaração que começa com `struct`/`union`, para que `static const struct { … } table[] = {…};` e o opaco `struct T;` concordem sobre onde está o ponto de decisão.
* **Vários nomes em typedef.** `typedef unsigned short u_short, ushort;` usa um `typedeflist` e um portador dedicado `curtypedef` para o tipo-base (separado de `curdecltype`, o portador das declarações comuns).
* **Cabeçalhos de laço de C.** As cláusulas de inicialização e incremento de `for` são `forexprlist`, que admite o operador vírgula de C sem parênteses; a mesma lista é usada nas condições de `while`, `do … while` e `if`, porque código real escreve `while (save(ls), isdigit(c))`.
* **Qualificadores.** `const`, `volatile` e `restrict` ficam em `Type.qual` e são exigidos em escritas e em conversões de ponteiro que descartariam qualificadores do apontado; `register`, `inline` e `_Noreturn` continuam aceitos e ignorados. Qualificadores iniciais são aceitos em casts (`(const char *)p`) via `Tcqual typecast`.
* **Bitfields.** Bitfields nomeados e anônimos são parseados como membros com largura.
* **Enumerações** mapeiam para a construção `set` de Alef.

## 3.4 Símbolos, escopos e declarações

`decl.c` mantém a pilha de escopos. Cada nível de bloco tem uma cadeia de registros `Tinfo`, um por objeto declarado: seu tipo, classe de armazenamento (automática, parâmetro, global, interna, externa), deslocamento na pilha e vínculos. `pushdcl()` declara um nome no escopo corrente, `pushi()` acrescenta à cadeia do nível, `scopeis()` atribui deslocamentos de pilha e `scopelocals()` extrai os locais do bloco. A verdade dominante sobre a classe de armazenamento de uma variável é `Tinfo->class`; o campo `class` de um *tipo* não é confiável para nomes de tipo agregado, que às vezes carregam uma classe `External` obsoleta — toda decisão "esta variável é local?" nos back-ends portanto consulta o `Tinfo`.

Dois detalhes de representação merecem registro porque afetam o que os back-ends podem assumir:

* **Agregados são blobs opacos** para o back-end. O front-end resolve todo acesso a membro em aritmética de ponteiro (`x.f` vira `*(&x + deslocamento)`), de modo que valores `aggr`, `union` e `adt` chegam aos back-ends como faixas de bytes de tamanho e alinhamento conhecidos. Uma consequência: `tydot()` reescreve o acesso ao primeiro membro (deslocamento 0) *destrutivamente* no nó do objeto inteiro estreitado ao tipo do membro; o tamanho do objeto deve portanto ser tomado do `Tinfo` declarado, nunca do nó (estreitado).
* **Tipos incompletos** são placeholders `TXXX` completados depois; `typedef struct S X; struct S { … }; X x = {…};` funciona porque o placeholder é resolvido quando o inicializador é expandido.

Declarações de função podem ser verificadas duas vezes (uma pelo nome e outra pelo protótipo); a alocação do registro por declaração deve portanto zerar todas as flags (uma flag "placeholder temporário" não inicializada já fez a segunda visita reinserir o mesmo nó na cadeia do bloco, criando um ciclo e um laço infinito em arquivos com algumas centenas de declarações de topo).

## 3.5 Espaços de nomes e o problema das tags

C tem vários espaços de nomes: identificadores comuns (variáveis, funções, nomes de typedef, enumeradores), tags (nomes de `struct`/`union`/`enum`), membros e rótulos. A tabela de símbolos original de Alef tem um só: um símbolo é um nome com um significado. Em Alef `aggr Foo { … }` *define o tipo* `Foo`; não há tag separada.

Para fontes C isso é errado: `struct stat` e `int stat(const char *, struct stat *)` são declarados lado a lado no POSIX; `struct tm *tm` é um parâmetro nomeado como a própria tag; `typedef struct Foo Foo;` dá a uma tag e a um alias a mesma grafia; uma variável pode ter o nome da tag do seu tipo. Duas soluções foram usadas, em ordem:

* **Heurísticas** (Seção 3.2.5, regra 6), que reconhecem pelos tokens seguintes que um token de nome de tipo é na verdade um identificador nessa posição. Funcionam para as colisões encontradas, mas são reconhecimento de padrões.
* **Uma tabela de tags separada** (solução estrutural). No modo C o identificador logo após `struct`, `union` ou `enum` é procurado numa segunda tabela hash (`entertag()`); todo outro identificador usa a tabela comum. O lexer conhece o token cru anterior (`rawprev`) quando resolve um nome. Símbolos de tag e símbolos comuns passam a ser `Sym`s distintos, e `struct stat` versus `stat()`, `struct statvfs stat;`, `struct tm tm;` e `typedef struct Foo Foo;` funcionam por construção. Tipos sintetizados pelo compilador com nomes de tipo tag (o agregado de 24 bytes de `va_list`, os agregados de números complexos) são colocados na tabela de tags no modo C. Os artifícios de repetição redundante e de mesma grafia ficam desligados no modo C. Fontes Alef mantêm o espaço de nomes unificado — que *é* a semântica de Alef — e mantêm as heurísticas.

O que faltava à tabela de tags original — escopo de tags e de nomes de typedef — é agora provido por `symtab.c` no modo C: cada vínculo é (grafia, namespace, escopo, kind, declaração), com entrada/saída de escopo. O lookup comum classifica typedef versus objeto pelo vínculo corrente; uma definição de `struct T` num bloco interno instala um Sym de tag fresco que esconde o externo; grafias de membro e de rótulo que colidem com typedefs são rebaixadas a identificadores onde a gramática as exige. Alef mantém o espaço de nomes unificado e suas heurísticas. A hash imortal `enter()`/`lookup()` continua como identidade `Sym` na AST.

## 3.6 A árvore sintática abstrata

Os nós carregam um operador (`ONAME`, `OCONST`, `OADD`, `OIND`, `OADDR`, `OCALL`, `OASGN`, `OCOND`, `OCOMMA`, `OLIST`, `OILIST`, `OCONV`, `OBITF`, `OSWITCH`, …), filhos, um tipo, um símbolo e `Tinfo` opcionais e um valor constante. A reescrita de árvore se concentra em `tree.c` (`rewrite()`), que faz dobra de constantes (inclusive de `?:` constante e de deslocamentos a partir de multiplicações e divisões por potências de dois), transforma `*&x` em `x` e normaliza operadores. Os locais de dobra de constantes são `long` para que constantes de 64 bits sobrevivam (um local de 32 bits já transformou `1UL << 52` em zero e reportou uma "divisão por zero" espúria).

## 3.7 Verificação de tipos

### 3.7.1 Representação de tipos

Um `Type` tem um tipo-base (`TINT`, `TUINT`, …, `TFLOAT`, `TSFLOAT`, `TIND`, `TARRAY`, `TFUNC`, `TAGGREGATE`, `TUNION`, `TADT`, `TCHAN`, `TPOLY`, `TXXX`, …), tamanho e alinhamento (do modelo de dados do alvo, `TargetInfo` — Seção 5.5), um símbolo de tag (e a tag original, mantida porque o re-etiquetamento de agregados perderia o nome), membros e o tipo-alvo de ponteiros e arrays.

### 3.7.2 Verificação

`typechk()` (`type.c`) percorre uma expressão, anota-a com tipos, insere conversões implícitas (`OCONV`) e diagnostica erros. Pontos de projeto selecionados:

* **Tabelas de conversão aritmética.** `moptype[][]` e `logtype[][]` (em `tcom.h`) dão o tipo-resultado de uma operação binária para cada par de tipos de operandos. Devem ser simétricas: uma tabela inicial tinha `long + float` válido e `float + long` inválido, porque a linha de `TFLOAT` não tinha as entradas que sua coluna tinha.
* **Promoções integrais.** Operandos mais estreitos que `int` são promovidos antes da aritmética por nós `OCONV` explícitos, que os back-ends devem implementar fielmente (Seção 6.3).
* **`&&`/`||`.** Cada operando é verificado independentemente como valor de verdade (`MBOOL`); *nenhum* tipo comum é exigido — `ponteiro && int` é C comum —, ao contrário dos operadores relacionais, que o exigem.
* **Conversões de ponteiro.** Um cast explícito entre um tipo inteiro e um ponteiro aceita qualquer tipo integral (máscara `MCONVIND = MINTEGRAL|MIND`); tipos de ponto flutuante são excluídos.
* **Constantes de ponteiro nulo.** Em C uma expressão constante inteira de valor zero converte para qualquer tipo de ponteiro. `isnil()` reconhece o `nil` de Alef (e `NULL`, definido como `nil`); `isnullconst()` reconhece adicionalmente um inteiro `0` puro. É consultada em todo ponto onde se espera um ponteiro: `return`, atribuição, inicializadores (globais e de membros de agregado), comparação de igualdade e argumentos de chamada.
* **Chamadas.** `tycall()`/`tyarg()` verificam listas de argumentos contra protótipos com as promoções de atribuição, inclusive a promoção de tipo complexo de membros sem nome.
* **Robustez.** Verificar um nó cujo subnó falhou e não deixou tipo não deve desreferenciar um `Type` nulo; `typeval()` e `promote()` tratam um tipo nil como "combinação inválida, já diagnosticada". O compilador nunca deve travar diante de entrada errônea.
* **Tipos de literais inteiros** seguem C99 (sufixos `u`/`l`); a divisão com sinal por potência de dois não deve ser reduzida a um deslocamento aritmético (que arredonda para menos infinito).

### 3.7.3 Tuplas, vírgulas e o palpite em tempo de parse

O `( expr, expr, … )` de Alef é uma tupla; o de C é o operador vírgula. O parser não consegue distingui-los: decide em tempo de *parse*, pela forma sintática do primeiro elemento (um primeiro elemento obviamente `void` significa vírgula), muito antes de os tipos existirem. Num programa C real o primeiro elemento costuma ser uma chamada ou uma atribuição — `(check(L), value)`, `(*p = v, 1)`, `savestate(L,ci)` — e o palpite erra.

O remédio se apoia numa observação: **num contexto que comprovadamente não pode conter uma tupla real, desfazer o palpite é sempre seguro.** `detuple()` re-etiqueta uma tupla mal adivinhada (`OILIST`) como expressão vírgula (`OCOMMA`), *recursivamente em todo filho* (uma lista aninhada também está errada: `Protect(exp) = (savestate(L,ci), (exp), updatetrap(ci))` contém uma lista de dois elementos entre parênteses dentro de uma de três). É aplicada onde uma tupla é impossível: todo o comando-expressão (seu valor é descartado), cada ramo de `?:` (que exige tipo escalar comum), cada operando de `&&`/`||`, o lado direito de uma atribuição a l-value escalar ou ponteiro, o inicializador de uma variável escalar e o operando de um cast para `void`. Os lugares que genuinamente esperam uma tupla — `return` numa função cujo tipo declarado é tupla, e a atribuição destrutora `(a,b) = (b,a)` — não são tocados.

Listas de inicialização (`{…}`) têm o mesmo tipo de nó e um problema relacionado: o inicializador de uma variável agregada precisa ser verificado contra o tipo declarado da variável, então o parser semeia o tipo do inicializador a partir da declaração antes de verificá-lo. Para um alvo escalar essa semente é vazia, e por isso o caso escalar precisa de `detuple()`.

## 3.8 Declarações e inicializadores

* **Dimensionamento de arrays.** `applyarray()` completa o tamanho de um array de colchetes vazios a partir do inicializador (uma lista de chaves é contada; uma string literal contribui com seu comprimento incluindo o terminador), de modo que `sizeof` sobre tal array esteja certo onde for usado. Colchetes vazios são legais sem inicializador apenas como a dimensão mais externa de um *parâmetro* (onde significam um ponteiro); uma dimensão posterior de um parâmetro ainda precisa de tamanho.
* **Verificação de inicializadores** (`init.c`, `tasgninit()`) percorre o tipo declarado em paralelo com a lista de inicialização, tratando recursivamente arrays, ADTs, unions e agregados e pulando protótipos de funções-membro guardados na lista de membros; designadores C99 (`.a.b[2].c = v`, `[i] = v`) de profundidade arbitrária são suportados, com fusão de designadores que endereçam o mesmo campo.
* **Inicialização local.** `localinit()`/`expandinit()` expandem um inicializador em chaves de uma variável automática em atribuições por elemento (`ODOT` para agregados, `*(base + índice*tamanho)` para arrays), recursivamente para listas aninhadas, duplicando cada vez o nó base (compartilhar um nó entre pais deixaria uma verificação de tipos corromper outra). Um array local inicializado por string literal é reescrito na lista de chaves equivalente de caracteres.
* **Literais compostos** `(T){…}` e literais compostos de array `(int[]){…}` são suportados como l-values (`&(T){…}`), com `.membro`, `->` e subscrito.
* **Typedefs de tipo de função** (`typedef int fn_t(int);`) são suportados; `fn_t *p` e `static fn_t g;` funcionam.
* **Parênteses redundantes** em torno de um nome de declarador (`Tipo (nome)(args)`), definições de função que retornam ponteiro para função, `T (*p)[N]`, `char (*)[N]`, parâmetros `[static N]`, `[restrict]` são aceitos.

## 3.9 Diagnósticos e comportamento do driver

Os diagnósticos carregam a cadeia arquivo:linha da pilha de includes. O driver faz fork do `cpp`, seleciona o modo pela extensão, aplica o dialeto fixo e liga cedo a flag de modo de objeto nativo (`nativeobjmode`) — antes do parse — sempre que o nome de saída termina em `.o`, porque decisões de geração de código (se um endereço pode ser embutido ou precisa ser relocado; Capítulo 6) dependem de o resultado ser ou não linkado com outros objetos.
