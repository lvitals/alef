# Capítulo 2. A linguagem Alef

Este capítulo especifica a linguagem tal como implementada pela toolchain. Segue o *Alef Language Reference Manual*; as diferenças que esta implementação introduz (principalmente a aceitação de construções de C) estão reunidas no Capítulo 4. Notação: trechos de gramática são dados numa EBNF informal em que `_opt` marca um elemento opcional.

## 2.1 Visão geral do projeto da linguagem

Alef é uma linguagem de sistemas compilada e estaticamente tipada, com estas características principais:

* sintaxe de expressões de C com um *sistema de tipos diferente*: nomes de inteiros fundidos, tuplas, tipos abstratos de dados, tipos polimórficos, canais;
* concorrência embutida na linguagem: **processos** escalonados de forma preemptiva (`proc`), **tarefas** não preemptivas (corrotinas dentro de um processo), blocos fork/join (`par`), **canais** síncronos e assíncronos com protocolos tipados e variantes, e uma **seleção** justa de várias vias (`alt`);
* exceções na forma de `raise`/`rescue`/`check`;
* ocultação de informação e composição estática (sem despacho dinâmico): tipos abstratos de dados com acesso de membros `intern`/`extern`, e *membros sem nome* promovidos implicitamente (herança estática);
* gerência explícita de memória (`alloc`/`unalloc`); não há coletor de lixo.

## 2.2 Estrutura léxica

**Pré-processamento.** A compilação começa com uma passada de pré-processador ANSI C. Ele faz inclusão de arquivos e substituição de macros, e consome comentários e linhas iniciadas por `#`. A toolchain executa um `cpp` externo com dialeto fixo (Seção 3.1).

**Tokens.** O lexer classifica tokens em identificadores, nomes de tipo, palavras-chave, constantes e operadores. É guloso: o próximo token é a maior cadeia que forma um token válido.

**Palavras reservadas.**

```
adt    aggr   alloc  alt    become  break  byte   case   chan
check  continue default do   else    enum   extern float  for
goto   if     int    intern lint    nil    par    proc   raise
rescue return sint   sizeof switch  task   tuple  typedef typeof
uint   ulint  unalloc union usint   void   while  zerox
```

**Operadores.** Simples: `+ - / = > < ! % & | ? . " ' { } [ ] ( ) * ;`. Multicaractere: `+= -= /= *= %= &= |= ^= <<= >>= == != -- <- -> ++ :: :=`.

**Comentários** começam em `/*` e terminam em `*/`; não aninham.

**Identificadores** são sequências de letras, dígitos e `_` que não começam por dígito; distinguem maiúsculas de minúsculas e todos os caracteres são significativos. Identificadores iniciados por `ALEF` são reservados ao runtime.

**Constantes.**

* *Inteira*: decimal, hexadecimal com `0x`, octal com `0`.
* *Caractere*: um ou mais caracteres entre aspas simples; se dois ou mais, o primeiro é o escape `\` com os significados `0 NUL`, `n NL`, `r CR`, `t HT`, `b BS`, `f FF`, `a BEL`, `v VT`, `\`, `"`. Uma constante de caractere tem tipo `int`; no Plan 9 guarda a runa de 16 bits.
* *Ponto flutuante*: parte inteira, ponto, fração, `e`, expoente; partes podem ser omitidas quando não ambíguo. Tipo `float`.
* *String*: caracteres entre aspas duplas, tipo "array estático de `byte`", com NUL acrescentado pelo compilador; `sizeof` inclui o NUL.
* *String de runas*: `$"…"`, tipo "array estático de `usint`", com runa zero acrescentada.

## 2.3 Programas, escopo e armazenamento

Um programa é uma lista de declarações em um ou mais arquivos. Há quatro níveis de escopo:

* **local** — da declaração ao fim do bloco envolvente (um identificador só pode ser declarado uma vez por bloco; uma declaração interna suspende a externa);
* **função** — identificadores de exceção (`rescue`) e rótulos são visíveis em toda a função, independentemente da posição; rótulos e exceções têm espaço de nomes próprio;
* **tipo** — os membros de um tipo complexo só estão em escopo após `.` ou `->` aplicado a um objeto do tipo; membros ocultos só são visíveis às funções-membro;
* **arquivo** — tudo fora de um corpo de função. Declarações sem qualificador no escopo de arquivo são estáticas (`extern` por padrão entre unidades de compilação; `intern` restringe ao arquivo).

As classes de armazenamento são *automática* (criada na entrada do bloco com valor indefinido, destruída na saída), *parâmetro* (criada na chamada, destruída no retorno) e *estática* (existe durante todo o programa, inicializada com zero).

## 2.4 Tipos

### 2.4.1 Tipos básicos

| Nome | Tamanho | Significado |
|---|---|---|
| `byte` | 8 bits | byte sem sinal |
| `sint` | 16 | inteiro curto com sinal |
| `usint` | 16 | inteiro curto sem sinal |
| `int` | 32 | inteiro com sinal |
| `uint` | 32 | inteiro sem sinal |
| `lint` | 64 | inteiro longo com sinal |
| `ulint` | 64 | inteiro longo sem sinal |
| `float` | 64 | ponto flutuante (formato de maior precisão do hardware) |
| `chan` | tamanho de ponteiro | canal (ponteiro para objeto do runtime) |
| polimórfico | ponteiro + tag | ponteiro gordo (ver 2.4.5) |

Os tamanhos são mínimos; o alinhamento é definido pela implementação. `void` declara procedimentos sem retorno e ponteiros genéricos e não pode ser usado como tipo básico. Os tipos integrais são `int uint sint usint byte lint ulint`; os aritméticos acrescentam `float`.

### 2.4.2 Tipos derivados

Os tipos se derivam como em C: `*` ponteiro, `&` endereço, `()` função que retorna, `[]` array de. Os operadores se ligam ao identificador declarado:

```
int  *ptr;      /* ponteiro para int */
byte c[10];     /* 10 bytes */
float *pow();   /* função que retorna ponteiro para float */
```

Tipos complexos são `aggr` (coleção com armazenamento separado por membro), `union` (membros sobrepostos; tamanho do maior), `adt` (armazenamento como o de um agregado, mais funções-membro e atributos de proteção) e tuplas. Declarar um tipo complexo introduz um *nome de tipo*; `typedef` nomeia tipos arbitrários. Tipos complexos são comparados por *estrutura*, não por nome.

### 2.4.3 Conversões e promoções

Aplicam-se as conversões implícitas do ANSI C, mais a **promoção de tipo complexo**: em atribuição, avaliação de argumentos ou `return`, um *membro sem nome* de um tipo complexo é promovido ao tipo do destino.

### 2.4.4 Canais

`chan(T)` é um ponteiro para um objeto anônimo do runtime. Canais não podem ser definidos em declarações comuns; são criados com `alloc`. Sem especificação de buffer o canal é **síncrono**: emissor e receptor se encontram (rendezvous). `chan(T)[n]` dá um canal **assíncrono** com `n` buffers: o envio completa imediatamente enquanto houver buffers livres e bloqueia caso contrário; o recebimento só bloqueia quando nada está em buffer. Se a lista de tipos tem vários tipos, `chan(T1, T2, …)`, o canal carrega um **protocolo variante**: as mensagens são demultiplexadas por tipo num `alt`.

### 2.4.5 Tipos polimórficos

Um tipo polimórfico é um nome introduzido por `typedef Nome;` (sem tipo-base) ou por um parâmetro de tipo de um ADT parametrizado. Um valor é um *ponteiro gordo*: uma tag inteira que identifica o tipo dinâmico e um ponteiro para armazenamento alocado pelo runtime. Nomes polimórficos distintos representam valores de mesma estrutura, mas são diferentes para a verificação de tipos. A metade ponteiro pode receber `nil` (a tag permanece).

## 2.5 Declarações

```
declaration:  simple-declarations | type-declaration | function-declaration | type-definition
simple-declarations: type-specifier simple-decl-list ;
simple-declaration:  pointer_opt identifier array-spec_opt [ = initializer-list ]
```

**Arrays** têm limites 0 … n−1, com `n` uma expressão constante positiva; dimensões omitidas são inferidas de um inicializador.

**Palavras de escopo**: no escopo de arquivo, `intern` restringe a visibilidade ao arquivo; `extern` exporta (padrão).

**Inicializadores** são permitidos para declarações simples no escopo de arquivo. Exige-se um nível de chaves para cada nível de aninhamento de arrays e tipos complexos; unions não podem ser inicializadas; elementos omitidos são zero. Arrays esparsos usam índices entre colchetes; elementos sucessivos sem índice continuam em sequência:

```
byte a[256] = { ['a'] 'A', ['a'+1] 'B', 'C' };   /* a[97]='A', a[98]='B', a[99]='C' */
```

**Declarações de tipo.**

```
complex { memberlist } ;
complex: adt typename [poly-spec] | aggr typename | union typename
member:  type ;                          /* membro sem nome */
       | tname pointer_opt tag array-spec_opt ;
       | tname tag ( arglist ) ;         /* função-membro (adt) */
```

Tipos aritméticos, canais, tuplas e tipos complexos podem ser *sem nome*; membros complexos sem nome são referenciados por tipo ou por promoção implícita. Tipos derivados não podem ser sem nome. Referências adiantadas entre tipos complexos mutuamente dependentes usam `typedef aggr A;`; tipos mutuamente dependentes (em oposição a referências) não são permitidos.

**Enumerações**: `enum Nome { a, b = 5, c };` — enumeradores são constantes inteiras, com valores incrementados a partir de zero ou do último valor atribuído; variáveis de enumeração são inteiros.

**Definição de tipo**: `typedef tname identificador;` ou `typedef polyname;`.

### 2.5.1 Tuplas

Uma tupla é uma coleção de tipos que forma um só objeto, usável no lugar de um tipo complexo sem nome. Uma lista de expressões entre parênteses é um *construtor*; uma lista de l-values à esquerda de `=` é um *destrutor*. A palavra `tuple` desambigua uma declaração:

```
(int, byte*, byte) func() { return (10, "hello", 'c'); }
void main() { int a; byte *s; byte c; (a, s, c) = func(); }
```

A verificação de tipos casa a *forma* dos tipos componentes. Uma tupla atribuída a um tipo complexo deve casar exatamente com seus membros; um *cast* de tupla para tipo complexo converte cada membro pelas regras de atribuição (`x = (X)(10, 1.5)` converte o `float` em `byte`). `nil` num destrutor descarta um componente: `(a, nil, c) = func();`. Uma atribuição composta assim empacota os campos de uma mensagem numa instrução: `filesys <-= (Readmsg)(fd, data, len);`.

### 2.5.2 Tipos abstratos de dados

Um ADT tem armazenamento de agregado mais funções-membro. Membros de dados são privados às funções-membro, salvo se declarados `extern`; funções-membro são públicas, salvo se declaradas `intern` — os padrões opostos, de modo que as quatro combinações são expressáveis:

```
adt Point {
        int x;                     /* só funções-membro */
    extern int y;                  /* todos */
        Point set(*Point);         /* pública; recebe &Point como 1º argumento */
        Point clr(.Point);         /* pública; recebe Point por valor */
    intern Point tst(Point);       /* só funções-membro */
};
Point Point.set(Point *a) { a->x = 0; a->y = 0; return *a; }
```

Uma função-membro é definida pelo par *tipo.nome*; o mesmo nome pode ocorrer em muitos tipos. Se o primeiro parâmetro é escrito `*nomedotipo`, um ponteiro para o receptor é passado implicitamente (como `self`); com `.nomedotipo` o valor é passado. Uma chamada de membro pode nomear o tipo em vez de um objeto: `((X*)nil)->f()` ≡ `.X.f()` (legal só para receptores por referência). Na tabela de símbolos de um executável a função-membro se chama `Tipo_membro`.

### 2.5.3 ADTs parametrizados

Um ADT pode receber parâmetros de tipo:

```
adt Stack[T] { int tos; T data[100]; void push(*Stack, T); T pop(*Stack); };
Stack[int] s;     /* ligado: verificado como se T fosse int */
Stack any;        /* desligado: os elementos são polimórficos */
```

Na forma ligada, um argumento real do tipo `T` é promovido automaticamente ao parâmetro polimórfico como se por `(alloc T)v`; um `(alloc T)` explícito é então ilegal. Na forma desligada os valores precisam ser convertidos explicitamente. Ler um membro polimórfico de uma instância ligada para uma variável do tipo ligado **estreita** o tipo: `j = s.data[i]` move o valor e libera o armazenamento; `j := s.data[i]` copia sem liberar.

## 2.6 Funções

Três formas: definição (`tipo nome(args) bloco`), protótipo e ponteiro de função. Um parâmetro formal sem identificador não cria variável. `...` denota argumentos variádicos; a expressão primária `...` produz um `void*` apontando logo após os parâmetros nomeados. O tipo de uma função deve ser declarado (por protótipo ou definição) antes de ela ser chamada.

## 2.7 Expressões

A ordem de avaliação é não especificada, exceto onde um operador a garante (`&&`, `||`: da esquerda para a direita, com curto-circuito). O comportamento de divisão por zero, overflow e exceções de ponto flutuante é indefinido.

**Geração de ponteiro.** Referências a "função que retorna T" e "array de T" viram ponteiros para a função e para o primeiro elemento.

**Primárias**: identificadores, constantes, `nil`, `( expressão )`, tuplas, `...`. `nil` é um `void*` zero garantido de não designar objeto; também pode inicializar canais e valores polimórficos, que passam a admitir apenas testes de igualdade com `nil`.

**Pós-fixas**: `a[i]` ≡ `*(a+i)` (um operando ponteiro, o outro integral); chamadas; seleção de membro `.` e `->` (por nome ou, para membros sem nome, por *tipo*, procurando subestruturas sem nome em largura quando o tipo não é achado diretamente); `++ --`; `?` (pode-enviar).

**Unárias**: prefixo `<-` (receber), prefixo `?` (pode-receber), `++ --`, `* & ! + - ~`, `sizeof`, `zerox`.

* `<-c` bloqueia até haver valor e produz o tipo `T` para `chan(T)`; `c <-= v` envia. `?c` é 1 se um recebimento não bloquearia; `c?` é 1 se um envio não bloquearia. O teste só é confiável para canais compartilhados entre tarefas de um único processo (outro processo pode competir).
* `zerox p` (só operando polimórfico) produz um novo ponteiro gordo para uma *cópia* do valor.
* `sizeof` produz o tamanho em bytes de uma expressão (não avaliada) ou de um tipo entre parênteses; aplicado a uma string constante conta o terminador.
* **Casts**: `(tipo)expr`, `(alloc P)expr` (aloca armazenamento, copia o valor, produz um ponteiro gordo do nome polimórfico `P`) e casts de tupla para complexo. O único outro cast polimórfico converte um nome polimórfico em outro.

**Operadores binários** seguem C com estas regras: `*` `/` em tipos aritméticos, `%` em integrais; ponteiro ± inteiro escala pelo tamanho do apontado; deslocamentos são lógicos para primeiro operando sem sinal e aritméticos para com sinal; operadores relacionais e de igualdade aceitam ponteiros aritméticos e do mesmo tipo (ou `void*`), e canais/valores polimórficos contra `nil`; `& ^ |` são integrais; `&&`/`||` aceitam qualquer mistura de operandos aritméticos e ponteiros.

**Expressões constantes** são as totalmente avaliáveis em tempo de tradução: sem chamadas, atribuição, envio/recebimento, incrementos; endereços de objetos estáticos são permitidos.

**Atribuição**: `= := += -= *= /= %= &= |= ^= <<= >>= <-=`. `:=` é a atribuição de *valor* polimórfica (copia o valor apontado entre variáveis do mesmo nome polimórfico e tipo; o destino já deve ter armazenamento). `=` em valores polimórficos copia o ponteiro gordo. `<-=` envia. Uma atribuição composta a partir de um cast de tupla atribui os membros em sequência.

**Iteradores.** `a :: b` faz o comando envolvente executar repetidamente com um contador implícito ou explícito em `[a, b)`:

```
void copy(byte *to, byte *from) { to[0::strlen(from)+1] = *from++; }
void copy(byte *to, byte *from) { int i; to[i] = from[i=0::strlen(from)+1]; }
```

**Precedência** (da maior para a menor): `() [] -> .` | `! ~ ++ -- <- ? + - * & (cast) sizeof zerox` | `* / %` | `+ -` | `<< >>` | `::` | `< <= > >=` | `== !=` | `&` | `^` | `|` | `&&` | `||` | atribuições.

## 2.8 Comandos

`expressão;`, comandos rotulados, blocos, seleção, laços, saltos, exceções, controle de processos, alocação.

**Blocos.** `{ declarações comandos }`. O símbolo `!{` introduz um **bloco guardado**: no máximo uma thread o executa por vez.

**Seleção.**

* `if`/`else` (o else pendente liga ao `if` mais próximo).
* `switch expr { case k: … default: … }`; as expressões de case são constantes inteiras únicas; `break` termina; sem `break` o controle cai para o próximo.
* `typeof expr { case int: … default: … }` sobre expressão polimórfica; é a *única* maneira de estreitar um valor polimórfico; dentro de um case a expressão (variável simples) tem o tipo do case.
* `alt { case m = <-c1: … case c2 <-= v: … }` — seleção justa. Cada case deve conter um envio ou recebimento. A thread bloqueia até que algum case possa prosseguir sem bloquear; se vários estão prontos, um é escolhido ao acaso; as expressões de case podem ser avaliadas mais de uma vez, então efeitos colaterais devem ser evitados. Um `break` encerra um case; sem ele a execução continua na comunicação do próximo case independentemente de prontidão. Um canal pode participar de no máximo um `alt` por vez. Em canais de **protocolo variante** cada case é uma atribuição cujo tipo do l-value seleciona o membro do protocolo; o conjunto de cases deve ser exaustivo sobre a união dos tipos dos canais.

**Laços.** `while`, `do … while`, `for(e1;e2;e3)` (todas as expressões opcionais; `e2` omitida significa verdadeiro).

**Saltos.** `goto rótulo`; `continue [n]`, `break [n]` (multinível: pula *n* laços/compostos envolventes); `return [expr]`; `become expr`.

* `become` substitui a ativação corrente pela avaliação de *expr*. Se for uma chamada, só o tipo de retorno precisa concordar; o frame do chamador é sobrescrito pelo do chamado — chamadas finais mútuas rodam em pilha constante.

**Exceções.**

* `raise [id]` transfere o controle ao `rescue` previamente definido mais próximo na função (ou ao nomeado). `rescue [id] { … }` não é executado no fluxo normal; a execução atravessa o seu fim. Blocos rescue em cascata fazem limpeza em camadas (exemplo: aloca `a,b`; rescue { unalloc a,b; return 0 }; aloca `c`; rescue { unalloc c; raise }).
* `check expr [, "mensagem"]` afirma; se `expr` é igual a zero o runtime chama `ALEFcheck(local, mensagem)` (padrão: imprime em stderr e sai). A string de local tem a forma `arquivo:linha: func()`.

**Controle de processos.**

* `proc f(args)` cria um novo processo escalonado de forma preemptiva executando `f`; os argumentos são avaliados pelo criador. O que um processo compartilha com o pai é definido pela implementação.
* `task f(args)` cria uma corrotina no mesmo processo. Tarefas compartilham memória (inclusive as pilhas umas das outras) e só são escalonadas em pontos de comunicação (`alt`, envio, recebimento) e sincronização (`QLock.lock`, `Rendez.sleep`). Um processo vive até que todas as suas tarefas terminem; o programa vive até que todos os processos terminem.
* `par { s1; s2; … }` é fork/join: um processo por comando, reunidos no fim; os processos compartilham os automáticos e parâmetros da função envolvente; o processo que entrou no `par` é o que sai dele.

**Alocação.** `alloc a, b, …` reserva armazenamento zerado para cada l-value ponteiro, da esquerda para a direita (falha gera um `check` com "no memory"); para operandos `chan` também inicializa o canal (e seus buffers). `unalloc` libera; `nil` é aceito; liberação dupla ou inválida gera `check` "arena corrupted".

**Tipos de sincronização da biblioteca.** `Lock` (spin lock, sem estado, pode ser alocado dinamicamente, não precisa ser liberado por quem o obteve) e `QLock` (exclusão mútua bloqueante com estado de runtime; só deve ser desalocado quando destravado).

## 2.9 Notas de implementação do modelo de runtime do Plan 9

A implementação de referência coloca todos os processos de um programa em um só espaço de endereçamento; quando uma tarefa faz uma chamada de sistema, todas as tarefas do seu processo bloqueiam. `lint`/`ulint` são definidos mas não eram suportados pelo compilador original (esta implementação os suporta). Aqui `ALEFstack` define o tamanho solicitado da pilha de cada nova tarefa (256 KiB por padrão, mínimo de 16 KiB), protegida por páginas de guarda. Canais podem participar de no máximo um `alt`. Na tabela de símbolos de um executável, funções-membro de ADT se chamam `Tipo_membro`. `pragma lib` orienta o loader sobre a biblioteca necessária.

## 2.10 Gramática

A linguagem tem uma gramática LALR(1) adequada ao `yacc`; a implementação usa `bison` sobre `alef-cc/frontend/parl.y` com `%expect 2`. Suas produções principais:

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

(A gramática da implementação difere desta gramática de referência principalmente por aceitar formas de C — declarações misturadas com comandos, expressões vírgula em cabeçalhos de laço, qualificadores, inicializadores designados — descritas no Capítulo 4.)
