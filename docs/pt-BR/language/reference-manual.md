# Manual de Referência da Linguagem Alef

*Phil Winterbottom*  
*philw@plan9.bell-labs.com*

*Tradução para português do Brasil do arquivo `reference_manual.md`, convertido da edição em HTML do manual em [doc.cat-v.org](http://doc.cat-v.org/plan_9/2nd_edition/papers/alef/ref). Em caso de dúvida, o original em inglês (`reference_manual.md`) prevalece. Código, gramática, identificadores e palavras-chave da linguagem foram mantidos como no original. Guia complementar: [guia_usuario.md](users-guide.md).*

## Introdução

O Alef é uma linguagem de programação concorrente projetada para software de sistemas. O tratamento de exceções, o gerenciamento de processos e as primitivas de sincronização são implementados pela própria linguagem. Os programas podem ser escritos tanto no paradigma de variáveis compartilhadas quanto no de troca de mensagens. As expressões usam a mesma sintaxe do C, mas o sistema de tipos é substancialmente diferente. O Alef oferece programação orientada a objetos por meio de herança estática e ocultação de informação. A linguagem não fornece coleta de lixo, portanto espera-se que os programas gerenciem a própria memória. Este manual apresenta uma descrição concisa da sintaxe e da semântica da implementação atual.

Grande parte da terminologia usada neste manual é emprestada do manual de referência da linguagem ANSI C e do manual do Plan 9. O manual pressupõe familiaridade com ambos.

## 1 Léxico

A compilação começa com uma fase de pré-processamento. Usa-se um pré-processador ANSI C. O pré-processador realiza a inclusão de arquivos e a substituição de macros. Os comentários e as linhas que começam com o caractere `#` são consumidos pelo pré-processador. O pré-processador produz uma sequência de tokens para o compilador.

### 1.1 Tokens

O analisador léxico classifica os tokens em: identificadores, nomes de tipo (typenames), palavras-chave, constantes e operadores. Os tokens são separados por espaço em branco, que é ignorado no código-fonte, exceto quando necessário para separar sequências de tokens que de outra forma seriam ambíguas. O analisador léxico é guloso (greedy): se os tokens foram consumidos até um determinado caractere, o próximo token será a maior cadeia de caracteres subsequente que forme um token válido.

### 1.2 Palavras Reservadas

As palavras-chave a seguir são reservadas pela linguagem e não podem ser usadas como identificadores:

```
adt			aggr		alloc
alt			become		break
byte		case		chan
check		continue	default
do			else		enum
extern		float		for
goto		if			int
intern		lint		nil
par			proc		raise
rescue		return		sint
sizeof		switch		task
tuple		typedef		typeof
uint		ulint		unalloc
union		usint		void
while		zerox
```

Os símbolos a seguir são usados como separadores e operadores na linguagem:

```
+	-	/	=
>	<	!	%
&	|	?	.
"	'	{	}
[	]	(	)
*	;
```

As seguintes sequências de vários caracteres são usadas como operadores:

```
+=	-=	/=	*=
%=	&=	|=	^=
<<=	>>=	==	!=
--	<-	->	++
::	:=
```

### 1.3 Comentários

Os comentários são removidos pelo pré-processador. Um comentário começa com os caracteres `/*` e termina nos caracteres `*/`. Um comentário pode conter qualquer sequência de caracteres, inclusive `/*`. Os comentários não se aninham.

### 1.4 Identificadores

Um identificador, também chamado de nome léxico, é qualquer sequência de caracteres alfanuméricos e do caractere de sublinhado `_`. Os identificadores não podem começar com um dígito. Os identificadores diferenciam maiúsculas de minúsculas. Todos os caracteres são significativos. Os identificadores que começam com a cadeia `ALEF` são reservados para uso do sistema de tempo de execução.

### 1.5 Constantes

Há cinco tipos de constante:

```
	constant:
		integer-const
		character-const
		floating-const
		string-const
		rune-string-const
```

Uma constante inteira é uma sequência de dígitos. Um prefixo pode ser usado para modificar a base de um número. Os prefixos, as bases e os conjuntos de dígitos definidos são:

```
none	decimal		0-9
0x		hexadecimal	0-9 a-f A-F
0		octal		0-7
```

Uma constante de caractere contém um ou mais caracteres entre aspas simples `'`. Se a constante contém dois ou mais caracteres, o primeiro deve ser o caractere de escape `\`. A tabela a seguir mostra os caracteres válidos após um escape e o valor da constante:

```
0	NUL	Caractere nulo
n	NL	Nova linha
r	CR	Retorno de carro
t	HT	Tabulação horizontal
b	BS	Retrocesso
f	FF	Avanço de página
a	BEL	Bipe
v	VT	Tabulação vertical
\	\	Barra invertida
"	"	Aspas duplas
```

As constantes de caractere têm o tipo `int`. A faixa de valores que elas comportam depende do conjunto de caracteres. No Plan 9, o texto de entrada está em UTF e as constantes de caractere guardam a representação de 16 bits do caractere Unicode (veja [*rune*(6)](http://man.cat-v.org/plan_9_2nd_ed/6/rune) no Volume 1 do Plan 9 Programmer's Manual).

Uma constante de ponto flutuante consiste em uma parte inteira, um ponto, uma parte fracionária, a letra `e` e uma parte de expoente. As partes inteira, fracionária e de expoente devem consistir em dígitos decimais. A parte inteira ou a fracionária pode ser omitida. O ponto decimal ou a letra `e` e o expoente podem ser omitidos. A parte inteira ou o ponto e a parte de expoente podem ser precedidos pelos operadores unários `+` ou `-`. As constantes de ponto flutuante têm o tipo `float`.

Uma constante de string é uma sequência de caracteres entre aspas duplas `"`. Uma string tem o tipo \`static array of byte' (array estático de byte). Um caractere NUL (zero) é acrescentado automaticamente à string pelo compilador. O efeito de modificar uma constante de string depende da implementação. O operador `sizeof` aplicado a uma constante de string produz o número de bytes, incluindo o NUL acrescentado.

Uma constante de string de runes é uma sequência de caracteres Unicode introduzida por `$"` e terminada por `"`. Uma string de runes tem o tipo \`static array of usint' (array estático de usint). Um caractere rune zero é acrescentado automaticamente à string pelo compilador. O operador `sizeof` aplicado a uma constante de string de runes produz o número de runes, incluindo o zero acrescentado, multiplicado por `sizeof` `(usint)`.

### 1.6 Programas

Um programa Alef é uma lista de declarações armazenadas em um ou mais *arquivos* de código-fonte. As declarações introduzem identificadores. Os identificadores podem definir variáveis, tipos, funções, protótipos de função ou enumeradores. Os identificadores têm *classes de armazenamento* e *escopo* associados (veja a Seção 2). Para funções e variáveis declaradas no escopo de arquivo, a classe de armazenamento determina se uma definição pode ser acessada a partir de outro arquivo.

### 1.7 Processos e Tarefas

O termo *processo* é usado para se referir a um *thread* de execução escalonado de forma preemptiva. Um processo pode conter várias tarefas. Uma *tarefa* é uma co-rotina, escalonada de forma não preemptiva, dentro de um processo. O modelo de memória não define o compartilhamento de memória entre processos. Em um computador de memória compartilhada, os processos tipicamente compartilham o mesmo espaço de endereçamento. Em um multicomputador, os processos podem estar em nós fisicamente distantes, com acesso apenas à memória local. Em um sistema assim, os processos não compartilhariam o mesmo espaço de endereçamento e precisariam se comunicar por troca de mensagens.

Um grupo de tarefas que executam no contexto de um processo é definido como estando no mesmo espaço de endereçamento. As tarefas são escalonadas durante operações de comunicação e sincronização. O termo *thread* é usado sempre que a distinção entre processo e tarefa é irrelevante.

## 2 Definições e Declarações

Uma declaração introduz um identificador e especifica seu tipo. Uma definição é uma declaração que também reserva armazenamento para um identificador. Um objeto é uma área de memória de tipo conhecido produzida por uma definição. Os protótipos de função, as declarações de variáveis precedidas por `extern` e os especificadores de tipo são declarações. As declarações de função com corpo e as declarações de variáveis são exemplos de definições.

### 2.1 Escopo

Os identificadores dentro de um programa têm escopo. Há quatro níveis de escopo: local, de função, de tipo e de arquivo:

- Um identificador local é declarado no início de um bloco. Um local tem escopo que vai de sua declaração até o fim do bloco em que foi declarado.

- Os identificadores de exceção e os rótulos têm o escopo de uma função. Esses identificadores podem ser referenciados do início ao fim da função, independentemente da posição da declaração.

- Um membro de um tipo complexo está no escopo apenas quando um operador de desreferência `.` ou `->` é aplicado a um objeto do tipo. Os membros ocultos do tipo têm escopo especial e só podem ser referenciados por funções membro do tipo.

- Todas as definições fora do corpo de uma função têm o escopo de arquivo. As declarações não qualificadas no escopo de arquivo têm classe de armazenamento estática.

### 2.2 Classes de armazenamento

Há três classes de armazenamento: automática, de parâmetro e estática. Os objetos automáticos são criados na entrada do bloco em que foram declarados. O valor de um automático é indefinido na criação. As variáveis automáticas são destruídas na saída do bloco. Os parâmetros são criados pela invocação da função e destruídos na saída da função. Os objetos estáticos existem desde a invocação do programa até seu término. Os objetos estáticos que não foram inicializados têm o valor 0.

## 3 Tipos

A linguagem define um pequeno conjunto de tipos básicos. Tipos mais complexos podem ser derivados dos tipos básicos.

### 3.1 Tipos básicos

Os tipos básicos são:

| nome | tamanho | tipo |
|---|---|---|
| `byte` | 8 bits | byte sem sinal |
| `sint` | 16 bits | inteiro curto com sinal |
| `usint` | 16 bits | inteiro curto sem sinal |
| `int` | 32 bits | inteiro com sinal |
| `uint` | 32 bits | inteiro sem sinal |
| `float` | 64 bits | ponto flutuante |
| `lint` | 64 bits | inteiro longo com sinal |
| `ulint` | 64 bits | inteiro longo sem sinal |
| `chan` | 32 bits | canal |
| poly | 64 bits | tipo polimórfico |

O tamanho dado para os tipos básicos é o número mínimo de bits necessário para representar esse tipo. O formato e a precisão de `float` dependem da implementação. O tipo `float` deve ser o ponto flutuante de maior precisão fornecido pelo hardware. Os tipos `lint` e `ulint` não fazem parte da implementação atual, mas foram definidos. O alinhamento dos tipos básicos depende da implementação. Os canais são implementados pelo sistema de tempo de execução e devem ser alocados antes do uso. Eles têm o tamanho de um ponteiro. Os tipos polimórficos são representados por um ponteiro e uma tag que representa o tipo. Em uma determinada implementação, o tipo polimórfico tem o mesmo tamanho da seguinte definição de agregado:

```
aggr Polytype
{
	void*	ptr;
	int	tag;
};
```

O tipo `void` desempenha a tarefa especial de declarar procedimentos que não retornam valor e, como parte de um tipo derivado, formar ponteiros genéricos. O tipo `void` não pode ser usado como tipo básico.

### 3.2 Tipos derivados

Os tipos são derivados da mesma forma que em C. Os operadores aplicados nas declarações usam um dos tipos básicos para derivar um novo tipo. Os operadores de derivação são:

```
*	cria um ponteiro para
&	produz o endereço de
()	uma função que retorna
[]	um array de
```

Esses operadores se ligam ao nome de cada identificador em uma declaração ou definição. Alguns exemplos:

```
int 	*ptr;	/* Um ponteiro para um inteiro */
byte	c[10];	/* Um vetor de 10 bytes */
float	*pow();	/* Uma função que retorna um ponteiro para float */
```

Os tipos complexos podem ser construídos a partir dos tipos básicos e dos operadores de derivação. Os tipos complexos podem ser agregados (aggr), unions, tuplas ou tipos abstratos de dados (ADT). Esses tipos complexos contêm sequências de tipos básicos e de outros tipos derivados. Um agregado é uma coleção simples de tipos básicos e derivados. Cada elemento do agregado tem armazenamento próprio. Um tipo abstrato de dados tem a mesma alocação de armazenamento de um agregado, mas também tem um conjunto de funções para manipular o tipo e um conjunto de atributos de proteção para cada um de seus membros. Um tipo union contém uma sequência de tipos básicos e derivados que ocupam o mesmo armazenamento. O tamanho de uma union é determinado pelo tamanho do maior membro.

A declaração de tipos complexos introduz *nomes de tipo* (typenames) na linguagem. Depois de declarado, um nome de tipo pode ser usado em qualquer lugar onde um tipo básico seja permitido. Novos *nomes de tipo* podem ser definidos a partir de tipos derivados e básicos com o comando `typedef`.

Os tipos integrais são `int`, `uint`, `sint`, `usint`, `byte`, `lint` e `ulint`. Os tipos aritméticos são os tipos integrais e o tipo `float`. O tipo ponteiro é um tipo derivado do operador `&` (endereço de) ou de uma declaração de ponteiro. Os tipos complexos são `aggr`, `adt` e `union`.

### 3.3 Conversões e Promoções

O Alef realiza as mesmas conversões e promoções implícitas do ANSI C, com o acréscimo da promoção de tipos complexos: na atribuição, na avaliação de parâmetros de função ou no retorno de funções, o Alef promove um membro sem nome de um tipo complexo para o tipo do lado esquerdo, do parâmetro formal ou da função.

## 4 Declarações

Uma declaração associa um tipo a um identificador; ela não precisa reservar armazenamento. Uma declaração que reserva armazenamento é chamada de definição. Um programa consiste em uma lista de declarações:

```
	program:
		declaration-list

	declaration-list:
		declaration
		declaration-list declaration
```

Uma declaração pode definir uma variável simples, uma função, um protótipo de função, uma função de ADT, uma especificação de tipo ou uma definição de tipo:

```
	declaration:
		simple-declarations
		type-declaration
		function-declaration
		type-definition
```

### 4.1 Declarações simples

Uma declaração simples consiste em um especificador de tipo e uma lista de identificadores. Cada identificador pode ser qualificado por operadores de derivação. As declarações simples no escopo de arquivo podem ser inicializadas.

```
	simple-declarations:
		type-specifier simple-decl-list ;

	simple-decl-list:
		simple-declaration
		function-prototype
		simple-decl-list , simple-declaration

	function-prototype:
		pointer_opt identifier array-spec_opt ( arglist ) ;
		( pointer_opt identifier array-spec_opt ) ( arglist ) ;

	simple-declaration:
		pointer_opt identifier array-spec_opt
		pointer_opt identifier array-spec_opt = initializer-list

	pointer:
		*
		pointer *

	array-spec:
		[ constant-expression ]
		[ constant-expression ] array-spec
```

### 4.2 Especificadores de Array

A dimensão de um array deve ser uma constante positiva diferente de zero. Os arrays têm limite inferior 0 e limite superior `n-1`, em que `n` é o valor da expressão constante.

### 4.3 Especificadores de Tipo

```
	type-specifier:
		scope_opt type

	type:
		byte
		int
		uint
		sint
		usint
		lint
		ulint
		void
		float
		typename
		polyname
		tupletype
		channel-specifier
	scope:
		intern
		extern

	channel-specifier:
		chan ( typelist ) buffer-spec_opt

	tupletype:
		tuple_opt  ( typelist )

	buffer-spec:
		[ constant-expression ]

	typelist:
		ptr-type
		ptr-type , typelist

	ptr-type:
		type-specifier
		ptr-type pointer_opt

	polyname:
		identifier
```

As palavras-chave `intern` e `extern` controlam o escopo das declarações. Quando aplicada a uma definição ou declaração no escopo de arquivo, `intern` restringe o escopo ao arquivo atual; `extern` torna o identificador declarado visível para outras unidades de compilação. Por padrão, as declarações no escopo de arquivo são `extern`. O controle de acesso aos membros de tipos abstratos de dados é definido na discussão sobre ADTs, mais adiante.

*Typename* é um identificador definido por uma declaração de tipo complexo ou por um comando `typedef`.

#### 4.3.1 Especificação de Tipo de Canal

O tipo especificado por uma declaração `chan` é, na verdade, um ponteiro para um objeto interno com um especificador de tipo anônimo. Por causa desse anonimato, objetos desse tipo especial não podem ser definidos em declarações; em vez disso, devem ser criados por um comando `alloc` que se refira a um `chan`. Uma declaração de canal sem especificação de buffer produz um canal de comunicação síncrono. Os threads que enviam valores no canal bloqueiam até que algum outro thread receba do canal. Os dois threads fazem um rendezvous (encontro) e um valor é passado entre o emissor e o receptor. Se buffers são especificados, produz-se um canal assíncrono. A *constant-expression* define o número de buffers a alocar. Uma operação de envio termina imediatamente enquanto houver buffers disponíveis e bloqueia se todos os buffers estiverem em uso. Uma operação de recepção bloqueia se nenhum valor estiver no buffer. Se há um valor no buffer, a recepção termina e libera o buffer para uma nova operação de envio. Os emissores que esperavam por buffers poderão então continuar.

Os valores de *chan-type* são passados entre threads usando o canal para comunicação. Se *chan-type* é uma lista de tipos separados por vírgulas, o canal fornece um protocolo *variant* (variante). Um protocolo variante permite que as mensagens sejam demultiplexadas por tipo durante uma operação de recepção. Uma forma do comando `alt` permite modificar o fluxo de controle com base no tipo de um valor recebido de um canal que fornece um protocolo variante.

#### 4.3.2 Tipo Polimórfico

O tipo polimórfico pode ser usado para representar dinamicamente um valor de qualquer tipo. Um tipo polimórfico é identificado por um nome léxico definido em uma definição de tipo polimórfico (veja a seção sobre Definição de Tipo) ou como parâmetro de um tipo abstrato de dados polimórfico (veja a seção sobre Tipos Abstratos de Dados Polimórficos e Parametrizados). Nomes léxicos distintos representam um valor da mesma estrutura, mas são diferentes para fins de verificação de tipos. Um valor polimórfico é representado por um *fat pointer* (ponteiro gordo). O ponteiro consiste em uma tag *inteira* e um *ponteiro* para um valor. Como os canais, o armazenamento dos dados deve ser alocado pelo tempo de execução.

### 4.4 Inicializadores

Somente as declarações simples no escopo de arquivo podem ser inicializadas.

```
	initializer-list:
		constant-expression
		[ constant-expression ] constant-expression
		{ initializer-list }
		initializer-list , initializer-list
```

Uma inicialização consiste em uma *constant-expression* ou em uma lista de expressões constantes separadas por vírgulas e delimitadas por chaves. Um array ou tipo complexo exige um conjunto explícito de chaves para cada nível de aninhamento. As unions não podem ser inicializadas. Nem todos os componentes de uma variável precisam ser inicializados explicitamente; os elementos não inicializados recebem zero. Os tipos ADT são inicializados da mesma forma que os agregados, com a exceção dos membros função do ADT, que são ignorados para fins de inicialização. Os elementos de arrays esparsos podem ser inicializados fornecendo-se um índice entre colchetes para um elemento. Os elementos sucessivos sem a notação de índice continuam a inicializar o array em sequência. Por exemplo:

```
byte a[256] = {
		['a']	'A',	/* Define o elemento 97 como 65 */
		['a'+1]	'B',	/* Define o elemento 98 como 66 */
			'C'	/* Define o elemento 99 como 67 */
};
```

Se as dimensões do array são omitidas da *array-spec*, o compilador define o tamanho de cada dimensão como o necessário para acomodar a inicialização. O tamanho do array em bytes pode ser obtido com `sizeof`.

### 4.5 Declarações de Tipo

Uma declaração de tipo cria um novo tipo e introduz na linguagem um identificador que representa esse tipo.

```
	type-declaration:
		complex { memberlist } ;
		enumeration-type
		tupletype

	complex:
		adt typename poly-spec_opt
		aggr typename
		union typename

	poly-spec:
		[ typelist ]
```

Um tipo complexo é composto por uma lista de membros. Cada membro pode ser um tipo complexo, um tipo derivado ou um tipo básico. Os membros são referenciados por tag ou por tipo. Os membros sem tag são chamados de *sem nome* (unnamed). Tipos aritméticos, tipos de canal, tuplas e tipos complexos podem ser sem nome. Os tipos derivados não podem ficar sem nome. Os membros complexos sem nome são referenciados por tipo ou por promoção implícita durante a atribuição ou quando fornecidos como argumentos de função. Os demais membros sem nome alocam armazenamento, mas não podem ser referenciados. Os tipos complexos são comparados por equivalência estrutural, e não por nome. Uma declaração de tipo deve ter um nome de tipo ou uma tag.

```
	memberlist:
		member
		memberlist member

	member:
		type ;
		tname pointer_opt decl-tag array-spec_opt ;
		tname decl-tag ( arglist ) ;

	decl-tag:
		identifier
```

*tname* é um dos tipos básicos ou um novo tipo introduzido por `aggr`, `adt`, `union` ou `typedef`.

### 4.6 Tuplas

Uma `tuple` (tupla) é uma coleção de tipos que forma um único objeto, que pode ser usado no lugar de um tipo complexo sem nome. Os membros individuais de uma tupla só podem ser acessados por atribuição.

```
	tuple:
		( tlist )

	tlist:
		tlist , expression
```

Quando a declaração de uma tupla seria ambígua por causa dos parênteses (por exemplo, na declaração de uma variável automática), use a palavra-chave `tuple`:

```
void
f()
{
	int a;
	tuple (int, byte, Rectangle) b;
	int c;
}
```

A verificação de tipos das expressões de tupla é feita casando o *formato* (shape) de cada um dos tipos componentes. As tuplas só podem ser endereçadas por atribuição a outros tipos complexos ou a expressões de tupla com l-values. Uma lista de expressões entre parênteses forma um construtor de tupla, enquanto uma lista de expressões com l-values do lado esquerdo forma um destrutor. Por exemplo, para fazer uma função retornar vários valores:

```
(int, byte*, byte)
func()
{
	return (10, "hello", 'c');
}

void
main()
{
	int	a;
	byte*	str;
	byte	c;
	(a, str, c) = func();
}
```

Quando uma tupla aparece como o lado esquerdo de uma atribuição, a verificação de tipos prossegue como se cada membro individual da tupla fosse um comando de atribuição ao membro correspondente do tipo complexo do lado direito. Se uma tupla aparece do lado direito de uma atribuição em que o lado esquerdo produz um tipo complexo, os tipos de cada membro individual da tupla devem corresponder exatamente aos tipos correspondentes do tipo complexo. Se uma tupla sofre um cast para um tipo complexo, cada membro da tupla será convertido para o tipo do membro correspondente do tipo complexo, segundo as regras de atribuição.

```
aggr X
{
	int	a;
	byte	b;
};

void
main()
{
	X x;
	byte c;

	x = (10, c);      /* Os membros correspondem exatamente */
	x = (X)(10, 1.5); /* float é convertido para byte */	
}
```

### 4.7 Tipos Abstratos de Dados

Um tipo abstrato de dados (ADT) define tanto o armazenamento dos membros, como em um agregado, quanto as operações que podem ser executadas sobre esse tipo. O acesso aos membros de um tipo abstrato de dados é restrito para permitir a ocultação de informação. O escopo dos membros de um tipo abstrato de dados depende do tipo deles. Por padrão, o acesso aos membros que definem dados é limitado às funções membro. Os membros podem ser exportados explicitamente do tipo usando a classe de armazenamento `extern` na declaração do membro. As funções membro são visíveis por padrão, o comportamento oposto ao dos membros de dados. O acesso a uma função membro pode ser restrito às demais funções membro qualificando-se a declaração com a classe de armazenamento `intern`. As quatro combinações são:

```
adt Point
{
		int	x; /* Acesso apenas por funções membro */
	extern	int	y; /* por todos */

		Point set(Point*); /* por todos */
	intern	Point tst(Point);  /* apenas por funções membro */
};
```

As funções membro são definidas por tipo e nome. O par forma um nome único para a função, de modo que o mesmo nome de função membro pode ser usado em muitos tipos. Usando o último exemplo, a função membro `set` poderia ser definida como:

```
Point
Point.set(Point *a)
{
	a->x = 0;	/* Define o valor do Point como zero */
	a->y = 0;

	return *a;
}
```

Um argumento implícito, que pode ser um ponteiro para o ADT ou o valor do ADT, pode ser passado a uma função membro. Se o primeiro argumento da declaração da função membro na especificação do ADT é `*` *typename* (com o `*` precedendo o nome), então um *ponteiro* para o ADT é passado automaticamente como primeiro parâmetro, de forma semelhante à construção `self` do Smalltalk. Se a declaração tem a forma `.` *typename*, então o *valor* do ADT será passado à função membro.

```
adt Point
{
		int	x;
	extern	int	y;

 		/* Passa &Point como 1º argumento */
		Point set(*Point);
		/* Passa Point como 1º argumento */
		Point clr(.Point);
	intern	Point tst(Point);
};

void
func()
{
	Point p;

	p.set();	/* set recebe &p como 1º argumento */
}
```

A função receptora é definida como:

```
Point
Point.set(Point *p)
{
	...
}
```

### 4.8 Tipos Abstratos de Dados Polimórficos e Parametrizados

O Alef permite a construção de tipos abstratos de dados parametrizados por tipo, semelhantes aos tipos abstratos de dados *genéricos* do Ada e do Eiffel. Um ADT é parametrizado fornecendo-se nomes de parâmetros de tipo na declaração. Os parâmetros de tipo podem ser usados para especificar os tipos dos membros do ADT. Os nomes dos tipos dos argumentos têm o mesmo efeito de um `typedef` para o tipo polimórfico. O escopo dos tipos fornecidos como argumentos é o mesmo do *typename* do ADT e, portanto, eles podem ser usados como especificador de tipo em declarações simples. Por exemplo, a definição de um tipo pilha com parâmetro de tipo `T` pode ser:

```
adt Stack[T]
{
	int	tos;
	T	data[100];
	void	push(*Stack, T);
	T	pop(*Stack);
};
```

As funções membro de `Stack` são escritas em termos do tipo parâmetro `T`. A implementação de `push` poderia ser:

```
void
Stack.push(Stack *s, T v)
{
	s->data[s->tos++] = v;
}
```

O tipo `Stack` pode ser instanciado de duas formas. Na forma *bound* (ligada), um tipo é especificado para `T`. O programa é verificado quanto a tipos como se o tipo fornecido fosse substituído por `T` na declaração do ADT. Por exemplo:

```
Stack[int] stack;
```

declara uma pilha em que cada elemento é um `int`. Na forma ligada, um tipo deve ser fornecido para cada tipo parâmetro. Na forma *unbound* (não ligada), nenhum tipo de parâmetro é especificado. Isso permite que valores de qualquer tipo sejam armazenados na pilha. Por exemplo:

```
Stack poly;
```

declara uma pilha em que cada elemento tem tipo polimórfico.

### 4.9 Tipos Enumerados

```
	enumeration-type:
		enum typename { enum-list } ;

	enum-list:
		identifier
		identifier = constant-expression
		enum-list , enum-list
```

As enumerações são tipos cujo valor é limitado a um conjunto de constantes inteiras. Essas constantes, os membros da enumeração, são chamadas de enumeradores. As variáveis de enumeração são equivalentes a variáveis inteiras. Os enumeradores podem aparecer em qualquer lugar onde uma constante inteira seja válida. Se os valores dos enumeradores não são definidos explicitamente, o compilador atribui valores crescentes a partir de 0. Se um valor é dado a um enumerador, os valores dos enumeradores seguintes são atribuídos incrementando-se o valor a cada membro sucessivo até que se chegue ao próximo valor atribuído.

### 4.10 Definição de Tipo

A definição de tipo permite dar nome a tipos derivados, renomear tipos básicos, dar nome a tipos polimórficos e fazer referência antecipada (forward reference) entre tipos complexos.

```
	type-definition:
		typedef tname identifier ;
		typedef polyname ;
```

Se *tname* é omitido, então o identificador, *polyname*, torna-se um especificador de tipo polimórfico. Para declarar tipos complexos com ponteiros mutuamente dependentes, é necessário usar um `typedef` para predefinir um dos tipos. O Alef não permite tipos complexos mutuamente dependentes, apenas referências entre eles. Por exemplo:

```
typedef aggr A;

aggr B
{
	A	*aptr;
	B	*bptr;
};

aggr A
{
	A	*aptr;
	B	*bptr;
};
```

### 4.11 Declarações de Função

Há três formas de declaração de função: definição de função, declaração de protótipo e declaração de ponteiro para função.

```
	function-declaration:
		type-specifier identifier ( arglist ) block

	function-id:
		pointer_opt identifier array-spec_opt
		adt-function

	adt-function:
		typename . decl-tag

	arglist:
		arg
		pointer type
		arglist , arg

	arg:
		type
		type pointer
		type ( pointer ) ( arglist )
		type simple-declaration
		...
```

Se um parâmetro formal é declarado sem identificador, não é produzida nenhuma variável correspondente ao parâmetro real.

## 5 Expressões

A ordem de avaliação das expressões não é definida, exceto onde indicado. Ou seja, a menos que a definição do operador garanta a ordem de avaliação, um operador pode avaliar qualquer um de seus operandos primeiro.

O comportamento de condições excepcionais, como divisão por zero, estouro aritmético e exceções de ponto flutuante, não é definido.

### 5.1 Geração de Ponteiros

As referências a expressões do tipo \`function returning T' (função que retorna T) e \`array of T' (array de T) são reescritas para produzir ponteiros para a função ou para o primeiro elemento do array. Ou seja, \`function returning T' torna-se \`pointer to function returning T' e \`array of T' torna-se \`pointer to the first element of array of T'.

### 5.2 Expressões Primárias

As expressões primárias são identificadores, constantes ou expressões entre parênteses:

```
	primary-expression:
		identifier
		constant
		...
		nil
		( expression )
		tuple
```

Os parâmetros recebidos por uma função que aceita argumentos variáveis são referenciados usando a reticência `...`. A expressão primária `...` produz um valor do tipo \`pointer to void'. O valor aponta para a primeira posição depois dos parâmetros formais. A expressão primária `nil` retorna um ponteiro do tipo \`pointer to void' de valor 0, que garantidamente não aponta para nenhum objeto. `nil` também pode ser usado para inicializar canais e tipos polimórficos com um valor conhecido. A única operação válida sobre esses tipos depois de tal atribuição é um teste com um dos operadores de teste de igualdade e o valor `nil`.

### 5.3 Expressões Pós-fixas

```
	postfix-expression:
		primary-expression
		postfix-expression [ expression ]
		postfix-expression ( argument-list )
		. typename . tag ( argument-list )
		postfix-expression . tag
		postfix-expression -> tag 
		postfix-expression ++
		postfix-expression --
		postfix-expression ?

	tag:
		typename
		identifier

	argument-list:
		expression
		argument-list , expression
```

#### 5.3.1 Referência a Array

Uma expressão primária seguida de uma expressão entre colchetes é uma operação de indexação de array. A expressão é reescrita como `*((`*postfix-expression*`)+(`*expression*`))`. Uma das expressões deve ser do tipo ponteiro e a outra de tipo integral.

#### 5.3.2 Chamadas de Função

A *postfix-expression* deve produzir um valor do tipo \`pointer to function' (ponteiro para função). Uma declaração de tipo para a função deve ter sido feita antes de uma chamada de função. A declaração pode ser a definição da função ou um protótipo de função. Os tipos de cada argumento no protótipo devem corresponder ao tipo da expressão correspondente segundo as regras de promoção e conversão da atribuição. Além disso, os membros de tipo complexo sem nome serão promovidos automaticamente. Por exemplo:

```
aggr Test
{
	int	t;
	Lock;		/* Subestrutura sem nome */
};

Test yuk;		/* Definição do objeto complexo yuk */ 
void lock(Lock*);	/* Protótipo da função lock */

void
main()
{
	lock(&yuk);	/* o endereço de yuk.Lock é passado */
}
```

As chamadas a funções membro podem usar o nome do tipo, em vez de uma expressão, para identificar o ADT. Se a função tem um primeiro parâmetro implícito, `nil` é passado. Dada a seguinte definição de `X`, estas duas chamadas são equivalentes:

```
adt X
{
	int	i;
	void	f(*X);
};

X val;

	((X*)nil)->f();
	.X.f();
```

Esta forma é ilegal se o parâmetro implícito é declarado por valor em vez de por referência.

As chamadas a funções membro de ADTs polimórficos têm regras especiais de promoção para os argumentos de função. Se um tipo polimórfico `P` foi ligado a um tipo real `T`, então um parâmetro real `v` do tipo `T` correspondente a um parâmetro formal do tipo `P` será promovido automaticamente ao tipo `P`. A promoção é equivalente a `(alloc P)v`, conforme descrito na seção sobre Casts. Por exemplo:

```
adt X[T]
{
	void	f(*X, T);
};

X[int] bound;

bound.f(3);		/* 3 é promovido como se fosse (alloc T)3 */
bound.f((alloc T)3);	/* ilegal: int não é o mesmo que poly */
```

No caso não ligado, os valores devem ser convertidos explicitamente para o tipo polimórfico usando a sintaxe de cast:

```
X unbound;

unbound.f((alloc T)3);	/* 3 é convertido em poly */
unbound.f(3);		/* ilegal: int não é o mesmo que poly */
```

Em qualquer dos casos, o parâmetro real deve ter o mesmo tipo do parâmetro formal depois de qualquer ligação ter ocorrido.

#### 5.3.3 Referências a Tipos Complexos

O operador `.` referencia um membro de um tipo complexo. A primeira parte da expressão deve produzir `union`, `aggr` ou `adt`. Os membros nomeados devem ser especificados por nome, e os membros sem nome por tipo. Ao referenciar membros por tipo, só é permitido um membro sem nome do tipo *typename* no tipo complexo; caso contrário, a referência seria ambígua. Se a referência é por *typename* e não existem membros de *typename* no tipo complexo, as subestruturas sem nome serão pesquisadas em largura (breadth first). A operação `->` usa um ponteiro para referenciar um membro de tipo complexo. O operador `->` segue as mesmas regras de pesquisa e de tipos que `.` e equivale à expressão *(\*postfix-expression).tag*.

As referências a membros polimórficos de ADTs polimórficos não ligados se comportam como membros normais: produzem um tipo polimórfico não ligado. Os ADTs polimórficos ligados têm regras especiais. Considere um tipo polimórfico `P` ligado a um tipo real `T`. Se uma referência a um membro ou ao valor de retorno de uma função do tipo `P` é atribuída a uma variável `v` do tipo `T` usando o operador de atribuição `=`, então o tipo de `P` será restringido a `T`, atribuído a `v`, e o armazenamento usado pelo valor polimórfico será desalocado. O operador de atribuição de valor `:=` realiza a mesma restrição de tipo, mas não desaloca o armazenamento usado pelo valor polimórfico. Por exemplo:

```
adt Stack[T]
{
	int	tos;
	T	data[100];
};

Stack[int] s;
int i, j, k;

i := s.data[s->tos];
j = s.data[s->tos];
k = s.data[s->tos];	/* ilegal */
```

A primeira atribuição copia para `i` o valor do topo da pilha sem alterar a estrutura de dados. A segunda atribuição move o valor para `j` e desaloca o armazenamento usado na estrutura de dados da pilha. A terceira atribuição é ilegal, pois `data[s->tos]` foi desalocado.

#### 5.3.4 Incremento e Decremento Pós-fixos

Os operadores pós-fixos de incremento ( `++` ) e decremento ( `--` ) retornam o valor de *expression* e depois o incrementam ou decrementam em 1. A expressão deve ser um l-value de tipo integral ou ponteiro.

### 5.4 Operadores Unários

Os operadores unários são:

```
	unary-expression:
		postfix-expression
		<- unary-expression
		++ unary-expression
		-- unary-expression
		unary-operator cast-expression
		sizeof cast-expression
		zerox unary-expression

	unary-operator: one of
		?   *   !
		+   -   ~
```

### 5.5 Incremento e Decremento Prefixos

Os operadores prefixos de incremento ( `++` ) e decremento ( `--` ) somam ou subtraem um de uma *unary-expression* e retornam o novo valor. A *unary-expression* deve ser um l-value de tipo integral ou ponteiro.

### 5.6 Receber e Pode Receber (Can Receive)

O operador prefixo `<-` recebe um valor de um canal. A *unary-expression* deve ser do tipo \`channel of T' (canal de T). O tipo do resultado será T. Um processo ou tarefa bloqueará até que um valor esteja disponível no canal. O operador prefixo `?` retorna 1 se um canal tem um valor disponível para recepção, e 0 caso contrário.

### 5.7 Enviar e Pode Enviar (Can send)

O operador pós-fixo `<-`, no lado esquerdo de uma atribuição (veja a seção chamada Atribuição), envia um valor a um canal, por exemplo:

```
	chan(int) c;

	c <-= 1;	/* envia 1 no canal c */
```

O operador pós-fixo `?` retorna 1 se um thread pode enviar em um canal sem bloquear, e 0 caso contrário.

O operador de teste de bloqueio `?`, prefixo ou pós-fixo, só é confiável quando usado em um canal compartilhado entre tarefas de um único processo. Um processo pode bloquear depois de um `?` bem-sucedido, pois pode haver uma corrida entre processos que competem pelo mesmo canal.

### 5.8 Indireção

O operador unário `*` recupera o valor apontado por seu operando. O operando deve ser do tipo \`pointer to T' (ponteiro para T). O resultado da indireção é um valor do tipo T.

### 5.9 Mais e Menos Unários

O mais unário equivale a `(0+(`*unary-expression*`))`. O menos unário equivale a `(0-(`*unary-expression*`))`. Um operando integral sofre promoção integral. O resultado tem o tipo do operando promovido.

### 5.10 Negação Bit a Bit

O operador `~` realiza a negação bit a bit de seu operando, que deve ser de tipo integral.

### 5.11 Negação Lógica

O operador `!` realiza a negação lógica de seu operando, que deve ser de tipo aritmético ou ponteiro. Se o operando é um ponteiro e seu valor é `nil`, o resultado é o inteiro 1, caso contrário 0. Se o operando é aritmético e o valor é 0, o resultado é 1, caso contrário o resultado é 0.

### 5.12 Zerox

O operador `zerox` só pode ser aplicado a uma expressão de tipo polimórfico. O resultado de `zerox` é um novo fat pointer, que aponta para uma cópia do resultado da avaliação de *unary-expression*. Por exemplo:

```
	typedef Poly;
	Poly a, b, c;

	a = (alloc Poly)10;
	b = a;
	c = zerox a;	
```

faz com que `a` e `b` apontem para o mesmo armazenamento do valor 10 e `c` aponte para um armazenamento distinto contendo outra cópia do valor 10.

### 5.13 Operador Sizeof

O operador `sizeof` produz o tamanho em bytes de seu operando, que pode ser uma expressão ou o nome de um tipo entre parênteses. O tamanho é determinado a partir do tipo do operando, que não é avaliado. O resultado é uma constante inteira com sinal. Se `sizeof` é aplicado a uma constante de string, o resultado é o número de bytes necessário para armazenar a string, incluindo seu byte NUL final ou o rune zero.

### 5.14 Casts

Um cast converte o resultado de uma expressão para um novo tipo:

```
	cast-expression:
		unary-expression
		( type-cast ) cast-expression
		( alloc polyname ) cast-expression

	type-cast:
		type pointer
		function-prototype
		tuple tuple
```

Um valor de qualquer tipo pode ser convertido para um tipo polimórfico acrescentando-se a palavra-chave `alloc` antes do nome do tipo polimórfico. Isso tem o efeito de alocar armazenamento para o valor, atribuir ao armazenamento o valor de *cast-expression* e produzir um fat pointer como resultado. Por exemplo, para criar uma variável polimórfica com valor inteiro 10:

```
	typedef Poly;
	Poly p;

	p = (alloc Poly) 10;
```

O único outro cast válido que envolve um tipo polimórfico converte um *polyname* em outro.

### 5.15 Multiplicação, Divisão e Módulo

Os operadores multiplicativos são:

```
	multiplicative-expression:
		cast-expression
		multiplicative-expression * multiplicative-expression
		multiplicative-expression / multiplicative-expression
		multiplicative-expression % multiplicative-expression
```

Os operandos de `*` e `/` devem ter tipo aritmético. Os operandos de `%` devem ser de tipo integral. O operador `/` produz o quociente, `%` o resto e `*` o produto dos operandos. Se `b` é diferente de zero, então `a == (a/b) + a%b` deve ser sempre verdadeiro.

### 5.16 Adição e Subtração

Os operadores aditivos são:

```
	additive-expression:
		multiplicative-expression
		additive-expression + multiplicative-expression
		additive-expression - multiplicative-expression
```

O operador `+` calcula a soma de seus operandos. Um dos operandos pode ser um ponteiro. Se *P* é uma expressão que produz um ponteiro para o tipo *T*, então `P+n` é o mesmo que `P+(sizeof(T)*n)`. O operador `-` calcula a diferença de seus operandos. O primeiro operando pode ser de tipo ponteiro ou aritmético. O segundo operando deve ser de tipo aritmético. Se *P* é uma expressão que produz um ponteiro do tipo *T*, então `P-n` é o mesmo que `P-(sizeof(T)*n)`. Assim, se *P* é um ponteiro para um elemento de um array, `P+1` apontará para o próximo objeto do array e `P-1` apontará para o objeto anterior do array.

### 5.17 Operadores de Deslocamento

Os operadores de deslocamento realizam deslocamentos de bits:

```
	shift-expression:
		additive-expression
		shift-expression << additive-expression
		shift-expression >> additive-expression
```

Se o primeiro operando é sem sinal, `<<` realiza um deslocamento lógico à esquerda de *additive-expression* bits. Se o primeiro operando tem sinal, `<<` realiza um deslocamento aritmético à esquerda de *additive-expression* bits. A *shift-expression* deve ser de tipo integral. O operador `>>` é um deslocamento à direita e segue as mesmas regras do deslocamento à esquerda.

### 5.18 Operadores Relacionais

Os valores das expressões podem ser comparados da seguinte forma:

```
	relational-expression:
		shift-expression
		relational-expression < shift-expression
		relational-expression > shift-expression
		relational-expression <= shift-expression
		relational-expression >= shift-expression
```

Os operadores são `<` (menor que), `>` (maior que), `<=` (menor ou igual a) e `>=` (maior ou igual a). Os operandos devem ser de tipo aritmético ou ponteiro. O valor da expressão é 1 se a relação é verdadeira, caso contrário 0. Realizam-se as conversões aritméticas usuais. Os ponteiros só podem ser comparados a ponteiros do mesmo tipo ou do tipo `void*`.

### 5.19 Operadores de Igualdade

Os operadores de igualdade são:

```
	equality-expression:
		relational-expression
		relational-expression == equality-expression
		relational-expression != equality-expression
```

Os operadores `==` (igual a) e `!=` (diferente de) seguem as mesmas regras dos operadores relacionais. As operações de igualdade podem ser aplicadas a expressões que produzem canais e tipos polimórficos para comparação com o valor `nil`. Um ponteiro de valor `nil` ou do tipo `void*` pode ser comparado a qualquer ponteiro.

### 5.20 Operadores Lógicos Bit a Bit

```
	AND-expression:
		equality-expression
		AND-expression & equality-expression

	XOR-expression:
		AND-expression
		XOR-expression ^ AND-expression

	OR-expression:
		XOR-expression
		OR-expression | XOR-expression
```

Os operadores realizam operações lógicas bit a bit e se aplicam apenas a tipos integrais. Os operadores são `&` (e bit a bit), `^` (ou exclusivo bit a bit) e `|` (ou inclusivo bit a bit).

### 5.21 Operadores Lógicos

```
	logical-AND-expression:
		OR-expression
		logical-AND-expression && OR-expression

	logical-OR-expression:
		logical-AND-expression
		logical-OR-expression || logical-AND-expression
```

O operador `&&` retorna 1 se ambos os operandos são avaliados como diferentes de zero, caso contrário 0. O operador `||` retorna 1 se qualquer um dos operandos é avaliado como diferente de zero, caso contrário 0. Garante-se que ambos os operadores avaliem estritamente da esquerda para a direita. A avaliação da expressão cessa assim que o valor final é determinado. Os operandos podem ser qualquer combinação de tipos aritméticos e ponteiros.

### 5.22 Expressões Constantes

Uma expressão constante é uma expressão que pode ser totalmente avaliada pelo compilador durante a tradução, e não em tempo de execução.

```
	constant-expression:
		logical-OR-expression
```

*Constant-expression* aparece como parte de inicializações, de especificações de buffer de canal e de dimensões de array. Os seguintes operadores não podem fazer parte de uma expressão constante: chamadas de função, atribuição, envio, recepção, incremento e decremento. São permitidos cálculos de endereço usando o operador `&` (endereço de) sobre declarações estáticas.

### 5.23 Atribuição

Os operadores de atribuição são:

```
	assignment-expression:
		logical-OR-expression
		unary-expression <-= assignment-expression
		unary-expression assignment-operator assignment-expression
		unary-expression = ( type-cast ) tuple

	assignment-operator: one of
		=  :=  +=  *=  /=  -= %=  &=  |=  ^=  >>=  <<=
```

O lado esquerdo da expressão deve ser um l-value. A atribuição composta permite atribuir os membros de um tipo complexo a partir de uma lista de membros em um único comando. Uma atribuição composta é formada aplicando-se um cast de uma tupla ao tipo complexo. Cada elemento da tupla é avaliado em sequência e atribuído ao elemento correspondente no tipo complexo. As conversões usuais são realizadas para cada atribuição.

```
/* Codificação da mensagem de leitura a enviar ao sistema de arquivos */
aggr Readmsg
{
	int	fd;
	void	*data;
	int	len;
};

chan (Readmsg) filesys;

int
read(int fd, void *data, int len)
{
	/* Empacota os parâmetros da mensagem e envia ao sistema de arquivos */
	filesys <-= (Readmsg)(fd, data, len);	
}
```

Se o lado esquerdo de uma atribuição é uma tupla, membros selecionados podem ser descartados colocando-se `nil` na posição correspondente da lista da tupla. No exemplo a seguir, apenas o primeiro e o terceiro inteiros retornados por `func` são atribuídos.

```
(int, int, int)	func();

void
main()
{
	int a, c;

	(a, nil, c) = func();
}
```

O operador `<-=` (atribuição de envio) envia o valor do lado direito em um canal. A *unary-expression* deve ser do tipo \`channel of T'. Se o lado esquerdo da expressão é do tipo \`channel of T', o valor transmitido pelo canal é o mesmo que se a expressão fosse \`object of type T = expression' (objeto do tipo T = expressão).

#### 5.23.1 Promoção

Se os dois lados de uma atribuição produzem tipos complexos diferentes, realiza-se a promoção de atribuição. Procura-se no tipo do lado direito um tipo complexo sem nome, segundo as mesmas regras do operador `.`. Se um tipo correspondente é encontrado, ele é atribuído ao lado esquerdo. Essa promoção também é realizada para os argumentos de função.

#### 5.23.2 Atribuição Polimórfica

Há dois operadores para atribuir valores polimórficos. O operador de atribuição por referência `=` copia o fat pointer. Por exemplo:

```
	typedef Poly;
	Poly a, b;
	int i;

	a = (alloc Poly)i;
	b = a;
```

faz com que `a` receba um fat pointer para uma cópia da variável `i` e `b` tenha um fat pointer distinto que aponta para a mesma cópia de `i`. As variáveis polimórficas atribuídas com o operador `=` devem ter o mesmo nome polimórfico.

O operador de atribuição de valor `:=` copia o valor de uma variável polimórfica para outra. A variável e o valor devem ter o mesmo nome polimórfico e devem representar valores do mesmo tipo; não há promoção implícita de tipo. Em particular, a variável que recebe a atribuição já deve estar definida, pois precisa ter tipo e armazenamento. Por exemplo:

```
	typedef Poly;
	Poly a, b, c;
	int i, j;

	a = (alloc Poly)i;
	b = (alloc Poly)j;
	b := a;
	c := a;			/* ilegal */
```

faz com que `a` receba um fat pointer para uma cópia da variável `i` e `b` receba um fat pointer para uma cópia da variável `j`. A atribuição de valor `b:=a` copia o valor de `i` do armazenamento referenciado pelo fat pointer de `a` para o armazenamento referenciado por `b`, com o resultado de que `a` e `b` apontam para cópias distintas do valor de `i`; a referência ao valor de `j` se perde. A atribuição `c:=a` é ilegal porque `c` não tem armazenamento para guardar o valor; `c` é, na prática, um ponteiro não inicializado.

Uma variável polimórfica pode receber o valor `nil`. Isso atribui o valor 0 ao elemento ponteiro do fat pointer, mas deixa o campo de tipo inalterado.

### 5.24 Iteradores

O operador de iteração faz com que o comando que contém a expressão de iteração seja executado repetidamente, construindo um laço em torno desse comando.

```
	expression:
		assignment-expression
		assignment-expression :: assignment-expression
```

Os operandos do operador de iteração são os limites integrais do laço. O contador de iteração pode ser tornado explícito atribuindo-se o valor da expressão de iteração a uma variável integral; caso contrário, ele é implícito. As duas expressões são avaliadas antes de a iteração começar. A iteração é realizada enquanto o contador de iteração for menor que o valor da segunda expressão (a mesma convenção dos limites de array). Quando o contador é explícito, seu valor fica disponível durante todo o comando. Por exemplo, aqui estão duas implementações de uma função de cópia de string:

```
void
copy(byte *to, byte *from)
{
	to[0::strlen(from)+1] = *from++;
}
```

```
void
copy(byte *to, byte *from)
{
	int i;

	to[i] = from[i=0::strlen(from)+1];
}
```

Se os iteradores são aninhados, a ordem de iteração é indefinida.

### 5.25 Associação e Precedência

A associação e a precedência dos operadores, em ordem decrescente, são:

| associação | operador |
|---|---|
| esq. p/ dir. | `()  []  ->  .` |
| dir. p/ esq. | `!  ~  ++  --  <-  ?  +  -  *  &  (cast)  sizeof  zerox` |
| esq. p/ dir. | `*  /  %` |
| esq. p/ dir. | `+  -` |
| esq. p/ dir. | `<<  >>` |
| dir. p/ esq. | `::` |
| esq. p/ dir. | `<  <=  >  >=` |
| esq. p/ dir. | `==  !=` |
| esq. p/ dir. | `&` |
| esq. p/ dir. | `^` |
| esq. p/ dir. | `\|` |
| esq. p/ dir. | `&&` |
| esq. p/ dir. | `\|\|` |
| dir. p/ esq. | `<-=  =  :=  +=  -=  *=  /=  %=  &=  ^=  \|=  <<=  >>=` |

## 6 Comandos

Os comandos são executados por seu efeito e não produzem valores. Os comandos se dividem em vários grupos:

```
	statement:
		expression ;
		label-statement :
		block-statement
		selection-statement ;
		loop-statement
		jump-statement
		exception-statement
		process-statement ;
		allocation-statement ;
```

### 6.1 Comandos de Rótulo

Um comando pode ser prefixado por um identificador. O identificador rotula o comando e pode ser usado como destino de um `goto`. Os identificadores de rótulo e de exceção têm seu próprio espaço de nomes e não conflitam com outros nomes. Os rótulos têm escopo de função.

### 6.2 Comandos de Expressão

A maioria dos comandos de expressão são chamadas de função ou atribuições. As expressões podem ser nulas. As expressões nulas costumam ser úteis como corpos vazios de rótulos ou de comandos de iteração.

### 6.3 Comandos de Bloco

Vários comandos podem ser agrupados para formar um bloco. O corpo de uma função é um bloco.

```
	block:
		{ autolist slist }
		!{ autolist slist }

	autolist:
		declaration
		autolist declaration

	slist:
		statement
		slist statement
```

Um identificador declarado em *autolist* suspende qualquer declaração anterior do mesmo identificador. Um identificador só pode ser declarado uma vez por bloco. A declaração permanece em vigor até o fim do bloco, após o qual qualquer declaração suspensa volta a valer.

O valor dos identificadores declarados em *autolist* é indefinido na entrada do bloco e deve receber um valor conhecido após a declaração, mas antes do uso.

O símbolo `!{` introduz um bloco protegido (guarded block). Apenas um thread pode estar executando os comandos contidos no bloco protegido em um dado instante.

### 6.4 Comandos de Seleção

Os comandos de seleção alteram o fluxo de controle com base no valor de uma expressão.

```
	selection-statement:
		if ( expression ) statement else statement
		if ( expression ) statement
		switch expression cbody
		typeof expression cbody
		alt cbody

	cbody:
		{ caselist }
		!{ caselist }

	caselist:
		case-item
		alt-item
		type-item
		caselist case-item

	case-item:
		case constant-expression : statement
		default : statement

	alt-item:
		case expression : statement
	
	type-item:
		case ptr-type : statement	
```

Um comando `if` primeiro avalia a *expression*, que deve produzir um valor de tipo aritmético ou ponteiro. O valor de *expression* é comparado com 0. Se for diferente, *statement* é executado. Se uma cláusula `else` é fornecida e o valor é igual, o comando do `else` será executado. A cláusula `else` mostra uma ambiguidade na gramática. A ambiguidade é resolvida associando-se um `else` ao `if` mais próximo que não tenha `else`, no mesmo nível de bloco.

O comando `switch` seleciona um dentre vários comandos com base no valor de *expression*. A *expression* é avaliada e convertida em um inteiro. O inteiro é comparado com o valor especificado em cada `case`. Se os inteiros são iguais, o controle é transferido para o comando após o `case` correspondente. Se nenhum `case` corresponde, a cláusula `default` é executada. Se o `default` é omitido, nenhum dos comandos `case` é executado. A expressão do `case` deve produzir uma constante inteira. Em um único comando `switch`, cada expressão de case deve produzir um valor único.

Dentro de um `switch`, `alt` ou `typeof`, a execução prossegue normalmente, exceto que um comando `break` encerra o comando de seleção.

O comando `typeof` seleciona um dentre vários comandos com base no tipo de *expression*. A *expression* deve ser de tipo polimórfico. A expressão é avaliada e o tipo resultante é comparado com o tipo especificado por cada `case`. Se os tipos correspondem, a parte de comando do `case` correspondente é executada. Todos os cases devem ter um tipo distinto dentro de um único comando `typeof`. Se nenhum `case` corresponde, a cláusula `default` é executada, se existir; caso contrário, nenhum dos comandos `case` é executado. Se a *expression* é uma variável simples, então, dentro do comando fornecido pelo `case`, o valor é restringido ao tipo desse `case`. No caso `default`, em que a *expression* é uma variável simples, o tipo permanece polimórfico.

```
	typeof v {
	case int:
		print("int=%d", v);   /* v passado como int */
		break;
	case float:
		print("float=%f", v); /* v passado como float */
		break;
	default:
		usertype(v);	  /* ainda polimórfico */
		break;
	}
```

O comando `typeof` é a única maneira de restringir o tipo de um valor polimórfico.

O comando `alt` permite que os threads realizem comunicação em vários canais simultaneamente, sem polling. A expressão de cada `case` de um `alt` deve conter uma operação de envio ou de recepção. O comando `alt` fornece uma seleção justa entre canais prontos. Um thread permanecerá bloqueado no `alt` até que uma das expressões `case` possa ser avaliada sem bloquear. A expressão do `case` pode ser avaliada mais de uma vez, portanto deve-se ter cuidado ao usar expressões com efeitos colaterais. Se várias expressões `case` estão prontas para avaliação, uma é escolhida aleatoriamente. Um comando `break` encerra cada case do `alt`. Se o comando `break` é omitido, a execução prosseguirá executando a comunicação do próximo case, independentemente de ele estar pronto para se comunicar. Por exemplo:

```
	chan(Mesg) keyboard, mouse;
	Mesg m;

	alt {
	case m = <-keyboard:
		/* Processa o evento de teclado */
		break;
	case m = <-mouse:
		/* Processa o evento de mouse */
		break;
	}
```

O comando `alt` também é usado para discriminar o tipo dos valores recebidos de canais de protocolos variantes. Nessa forma, cada *case-item* do `alt` deve ser uma atribuição simples. O lado direito deve conter uma operação de comunicação em um canal que fornece um protocolo variante. O tipo do l-value é usado para casar um tipo no protocolo variante. Um `alt` pode ser realizado sobre um conjunto arbitrário de canais de protocolo variante, desde que nenhum tipo seja fornecido por mais de um canal. Deve haver uma cláusula `case` para cada tipo fornecido pela união de todos os tipos de canal; o Alef exige que o casamento com os tipos seja exaustivo. Por exemplo:

```
	Aggr1 a;
	Aggr2 b;
	Aggr3 c;

	chan (Aggr1, Aggr2, Aggr3) ch;

	alt {
	case a = <-ch:
		print("received Aggr1");
		break;
	case b = <-ch:
		print("received Aggr2");
		break;
	case c = <-ch:
		print("received Aggr3");
		break;
	}
```

Se um `alt` está pendente em um canal, o programador deve garantir que outros threads não realizem uma operação do mesmo tipo no canal até que o `alt` termine. Caso contrário, o `alt` nesse canal pode bloquear se os valores forem removidos pelo outro thread.

O símbolo `!{` introduz uma *caselist* protegida. Apenas um thread pode estar executando os comandos contidos na caselist protegida em um dado instante.

### 6.5 Comandos de Laço

Há várias construções de laço:

```
	loop-statement:
		while ( expression ) statement
		do statement while ( expression ) ;
		for ( expression ; expression ; expression ) statement
```

Nos laços `while` e `do`, o comando é repetido até que a expressão seja avaliada como 0. A expressão deve produzir um tipo aritmético ou ponteiro. No laço `while`, a expressão é avaliada e testada antes do comando. No laço `do`, o comando é executado antes de a expressão ser avaliada e testada.

No laço `for`, a primeira expressão é avaliada uma vez antes da entrada no laço. A expressão normalmente é usada para inicializar a variável do laço. A segunda expressão é avaliada no início de cada iteração do laço, inclusive a primeira. A expressão deve produzir um tipo ponteiro ou aritmético. O comando é executado enquanto a avaliação da segunda expressão não for igual a 0. A terceira expressão é avaliada após o comando em cada iteração do laço. A primeira e a terceira expressões não têm restrições de tipo. Todas as expressões são opcionais. Se a segunda expressão é omitida, subentende-se uma expressão que retorna um valor diferente de zero.

### 6.6 Comandos de Salto

Os comandos de salto transferem o controle incondicionalmente.

```
	jump-statement:
		goto identifier ;
		continue count_opt ;
		break count_opt ;
		return expression_opt ;
		become expression ;

	count:
		integer-constant
```

`goto` transfere o controle para o rótulo *identifier*, que deve estar na função atual.

#### 6.6.1 Comandos Continue

O comando `continue` só pode aparecer como parte de um comando de laço. Se *count* é omitido, o comando `continue` transfere o controle para a parte de continuação do laço do menor comando de iteração que o envolve, isto é, o fim desse laço. Se *count* é fornecido, `continue` transfere o controle para a continuação do laço de algum laço aninhado mais externo. *Count* especifica o número de laços a pular. O comando `continue` sem *count* é o mesmo que `continue` `1`. Por exemplo:

```
while(1) {
	while(1) {
		continue 2;	/* Igual a goto contin; */
	}
contin:				/* Continue chega aqui */
}
```

#### 6.6.2 Comandos Break

Defina *composto* como um comando de seleção ou de laço. O comando `break` só pode aparecer como parte de um composto desse tipo. Se *count* é omitido, o break encerra a parte de comando do composto e transfere o controle para o comando após o composto. Se *count* é fornecido, o break provoca o término de algum composto aninhado. *Count* é o número de compostos aninhados a encerrar. Um `break` sem *count* é o mesmo que `break` 1. Em um comando de seleção, `break` encerra a execução do case na seleção e, assim, impede a \`falling through' (queda) para o próximo case.

#### 6.6.3 Comando Return

Uma função retorna a seu chamador usando um comando `return`. Uma expressão é necessária, a menos que a função seja declarada como retornando o tipo `void`. O resultado de *expression* é avaliado usando as regras de atribuição ao tipo de retorno da função.

#### 6.6.4 Comando Become

O comando `become` transforma a execução da função atual no cálculo da *expression* dada como seu argumento. Se *expression* não é ela própria uma chamada de função, então deve ter o mesmo tipo do valor de retorno do chamador e o comportamento é análogo ao de um comando `return`. Se, porém, é uma chamada de função, então só precisa ter o mesmo tipo de retorno; a lista de argumentos pode ser diferente. Quando uma função *P* executa um `become` cuja expressão é uma chamada de *Q*, o efeito é exatamente como se o chamador de *P* tivesse chamado *Q* com os argumentos apropriados de *P*. Em particular, o quadro de pilha de *P* é sobrescrito pelo quadro de *Q*; as funções que se invocam mutuamente com `become` executarão em espaço de pilha constante.

### 6.7 Comandos de Exceção

Os comandos `rescue`, `raise` e `check` são fornecidos para uso na recuperação de erros:

```
	exception-statement:
		raise identifier_opt ;
		rescue identifier_opt block
		check expression ;
		check expression , string-constant ;
```

#### 6.7.1 Comandos Raise e Rescue

Em execução normal, um bloco `rescue` não é executado. Um `raise` após um comando `rescue` transfere o controle para o comando `rescue` definido mais próximo, anteriormente, na mesma função. Por padrão, a execução flui através do fim do bloco `rescue`.

A execução não tem efeito sobre a ligação entre os comandos `raise` e `rescue`. Se um identificador é fornecido em um comando `raise`, o controle é transferido para o comando `rescue` com esse nome. Por exemplo, estes dois fragmentos são equivalentes:

```
alloc p;		alloc p;
rescue {		goto notrescue;
	unalloc p;		dorescue:
	raise;				unalloc p;
}					goto nextrescue;
			notrescue:
if(error)		if(error)
	raise;			goto dorescue;
```

Vários comandos `rescue` podem ser encadeados para realizar ações complexas de recuperação de erros:

```
alloc a, b;
rescue {
	unalloc a, b;
	return 0;
}

alloc c;
rescue {
	unalloc c;
	raise;
}

dostuff();

if(error)
	raise;
```

#### 6.7.2 Comando Check

O comando `check` testa uma asserção. Se a asserção falha, o tempo de execução chama um tratador de erros. Por padrão, o tratador escreve uma mensagem na saída de erro padrão e termina com o status `ALEFcheck`. Um tratador de erros fornecido pelo usuário pode ser instalado definindo-se um vetor de tratador. O protótipo do vetor é:

```
void	(*ALEFcheck)(byte*, byte*);
```

O primeiro argumento string, fornecido pelo compilador, tem a forma `file:line: func()`. O segundo argumento passado ao tratador será a *string-constant* ou a string padrão `check`, se nenhuma string for fornecida pelo comando. A expressão é avaliada e comparada com 0. Se a comparação é bem-sucedida, a asserção falhou. Por exemplo, o tempo de execução verifica o retorno da alocação de memória assim:

```
ptr = malloc(n);
check ptr != nil, "no memory";
```

### 6.8 Comandos de Controle de Processos

Um programa Alef consiste em um ou mais processos escalonados de forma preemptiva, chamados *procs*, cada um dos quais consiste em uma ou mais co-rotinas chamadas *tasks* (tarefas). Um programa Alef está sempre executando dentro de alguma tarefa.

Estes comandos criam procs e tarefas:

```
	process-statement:
		proc function-call ;
		task function-call ;
		par block
```

O comando `proc` cria um novo proc, que começa a executar a função nomeada. Os argumentos de *function-call* são avaliados pelo proc original. Como os procs são escalonados de forma preemptiva, o entrelaçamento de sua execução é indefinido. Os recursos que um proc compartilha com seu pai são definidos pela implementação. Um proc é criado inicialmente com uma única tarefa, que começa a execução na chamada de função.

O comando `task` cria uma co-rotina dentro do mesmo proc, que começa a execução na chamada de função. O proc é mantido até que todas as tarefas tenham terminado. Uma tarefa termina quando retorna de sua função inicial ou chama a função de biblioteca `terminate`. Todas as tarefas de um proc compartilham memória, incluindo o acesso à pilha de cada tarefa. As tarefas não são preemptivas: elas são escalonadas apenas durante as primitivas de troca de mensagens e de sincronização. Tanto no comando `proc` quanto no `task`, os parâmetros da chamada de função são avaliados na tarefa original.

As primitivas de sincronização que podem causar troca de tarefa são definidas por uma biblioteca. São `QLock.lock` e `Rendez.sleep`. As operações de comunicação que podem causar troca de tarefa são `alt`, `<-=` (envio) e `<-` (recepção). Um processo que contém várias tarefas existirá até que todas as tarefas dentro do processo tenham terminado. Por sua vez, um programa existirá até que todos os processos do programa tenham terminado. Um processo ou tarefa pode terminar explicitamente chamando a função `exits` ou retornando da função em que foi invocado.

O comando `par` implementa fork/process/join. Um novo processo é criado para cada comando do bloco. O comando `par` termina quando todos os processos terminaram de executar seus comandos. Um `par` com um único comando é o mesmo que um bloco. Os processos dentro de um `par` têm o mesmo modelo de compartilhamento de memória dos procs e compartilham todos os automáticos e parâmetros da função que executa o `par`. `Locks` ou `QLocks` podem ser usados para sincronizar o acesso de escrita às variáveis compartilhadas. Garante-se que o processo que entrou no `par` é o mesmo processo que sai.

### 6.9 Comandos de Alocação

Os comandos de gerenciamento de memória alocam e liberam memória para objetos:

```
	allocation-statement:
		alloc alloclist ;
		unalloc alloclist ;

	alloclist:
		expression
		alloclist , expression
```

#### 6.9.1 Comando Alloc

O comando `alloc` recebe uma lista de ponteiros, que também devem ser l-values. Em estrita ordem da esquerda para a direita, para cada ponteiro, reserva-se memória para um objeto do tipo apropriado e seu endereço é atribuído ao ponteiro. Garante-se que a memória é preenchida com zeros. Se a alocação falha por falta de memória, uma condição de `check` será gerada com a string de argumento `no memory`.

Se a *expression* tem tipo `chan`, o sistema de tempo de execução também inicializará o novo canal. Buffers serão alocados para canais assíncronos. Por exemplo:

```
chan(int) a;
chan(int)[10] *p;

alloc a, p, *p;
```

Para alocar um valor polimórfico, usa-se uma expressão de cast, conforme definido na seção sobre Casts.

#### 6.9.2 Comando Unalloc

O comando `unalloc` libera memória. O argumento de `unalloc` deve ter sido retornado por um `alloc` bem-sucedido ou ser `nil`. Um unalloc de `nil` não tem efeito. Se um objeto é desalocado duas vezes, ou se um objeto inválido é desalocado, o sistema de tempo de execução gerará uma condição de `check` com a string de mensagem `arena` `corrupted`.

### 6.10 Lock

O ADT `Lock` fornece spin locks. São fornecidas duas operações. `Lock.lock` obtém o lock se estiver livre; caso contrário, fica em laço ocupado (busy loop) até que o lock fique livre. `Lock.unlock` libera um lock depois de ele ter sido obtido.

Os ADTs Lock não têm estado de tempo de execução e podem ser alocados dinamicamente. O thread que obteve o lock não precisa ser o thread que o libera.

### 6.11 QLock

O ADT `QLock` fornece exclusão mútua bloqueante. Se o lock está livre, `QLock.lock` o obtém. Novas tentativas de obter o lock farão o thread ser suspenso até que o lock fique livre. O lock é liberado chamando-se `QLock.unlock`.

O thread que obteve o lock não precisa ser o thread que o libera.

Os ADTs `QLock` têm estado de tempo de execução e podem ser alocados dinamicamente, desde que sejam desalocados apenas quando destravados.

## 7 A Implementação para Plan 9

O tempo de execução, as funções de suporte e a biblioteca básica do Alef estão contidos em uma única biblioteca documentada na seção 2 do Plan 9 Programmer's Manual. O arquivo de inclusão `<alef.h>` contém os protótipos da biblioteca. Uma diretiva `pragma lib` instrui o [*vl*(1)](http://man.cat-v.org/plan_9_2nd_ed/1/vl) a carregar automaticamente os elementos corretos da biblioteca. As diretivas `pragma` suportadas pelo compilador estão documentadas na página de manual do compilador, *alef(1).* O compilador ignora diretivas `pragma` não reconhecidas.

No Plan 9, todos os procs de um programa Alef compartilham o mesmo espaço de endereçamento. Quando uma tarefa realiza uma chamada de sistema, todas as tarefas de seu proc ficam bloqueadas até que a chamada de sistema termine.

Os programas não devem receber notes, a menos que o programador possa garantir que o sistema de tempo de execução não será interrompido.

Um canal pode participar de no máximo um `alt` a qualquer momento.

O compilador não suporta `lint` e `ulint`, embora estejam definidos.

A verificação de limites da pilha não é implementada. A variável externa `ALEFstack` define o número de bytes alocados para a pilha de cada tarefa. A variável `ALEFstack` pode ser alterada a qualquer momento e é global para toda criação de tarefas. O tamanho padrão da pilha é de 16000 bytes. A função de biblioteca `doprint` tem um array automático de 1024 bytes, portanto `ALEFstack` não deve ser menor que 2048 bytes.

O sistema de tempo de execução usa a chamada de sistema [*rendezvous*(2)](http://man.cat-v.org/plan_9_2nd_ed/2/rendezvous) para sincronizar os procs de um programa Alef. O espaço de tags do rendezvous faz parte do grupo do espaço de nomes (name space), portanto é preciso cuidado ao fazer fork do espaço de nomes com RFNAMEG. Por exemplo, depois de um `rfork(RFNAMEG)`, uma tarefa não consegue sincronizar nem trocar mensagens com outro proc. Um bom exemplo do código necessário para realizar essa operação pode ser encontrado no código-fonte do [*acme*(1).](http://man.cat-v.org/plan_9_2nd_ed/1/acme)

Um problema relacionado é que os programas que não fazem fork de seu espaço de nomes podem colidir com outros programas que compartilham o espaço, portanto, a menos que haja um motivo forte em contrário, um programa Alef deve chamar `rfork(RFNAMEG)` logo no início.

O tempo de execução usa a variável `ALEFrfflag` como argumento de [*rfork*(2)](http://man.cat-v.org/plan_9_2nd_ed/2/rfork) ao criar um proc. Por padrão, `ALEFrfflag` é definida como `RFNOWAIT|RFMEM|RFPROC`. Ela pode ser modificada, por exemplo limpando-se `RFNOWAIT` para permitir que um proc use [*wait*(2)](http://man.cat-v.org/plan_9_2nd_ed/2/wait) para esperar o término de um proc filho. O valor de `ALEFrfflag` deve ser restaurado imediatamente após o `rfork`.

Um identificador único para cada tarefa pode ser obtido chamando-se a função `ALEF_tid`, declarada

```
	uint	ALEF_tid();
```

em `<alef.h>`. O identificador é útil para depuração; por exemplo, ele é usado na biblioteca alef do [*acid*(1)](http://man.cat-v.org/plan_9_2nd_ed/1/acid).

Na tabela de símbolos do executável, as funções membro de tipos ADT são nomeadas concatenando-se o nome do ADT, um sublinhado e o nome do membro.

## 8 Gramática no Estilo Yacc

A gramática a seguir é adequada para implementar um analisador sintático yacc. As palavras em maiúsculas e a pontuação entre aspas simples são os símbolos terminais.

```
prog:		decllist

decllist	:
		| decllist decl

decl		: tname vardecllist ';'
		| tname vardecl '(' arglist ')' block
		| tname adtfunc '(' arglist ')' block
		| tname vardecl '(' arglist ')' ';'
		| typespec ';'
		| TYPEDEF ztname vardecl zargs ';'
		| TYPEDEF IDENTIFIER ';'

zargs		:
		| '(' arglist ')'

ztname		: tname
		| AGGR
		| ADT
		| UNION

adtfunc		: TYPENAME '.' name
		| indsp TYPENAME '.' name

typespec	: AGGR ztag '{' memberlist '}' ztag
		| UNION ztag '{' memberlist  '}' ztag
		| ADT ztag zpolytype '{' memberlist '}' ztag
		| ENUM ztag '{' setlist '}'

ztag		:
		| name
		| TYPENAME

zpolytype	:
		| '[' polytype ']'

polytype	: name
		| name ',' polytype

setlist		: sname
		| setlist ',' setlist

sname		:
		| name
		| name '=' expr

name		: IDENTIFIER

memberlist	: decl
		| memberlist decl

vardecllist	:
		| ivardecl
		| vardecllist ',' ivardecl

ivardecl	: vardecl zinit

zinit		:
		| '=' zelist

zelist		: zexpr
		| '[' expr ']' expr
		| '.' stag expr
		| '{' zelist '}'
		| '[' expr ']' '{' zelist '}'
		| zelist ',' zelist

vardecl		: IDENTIFIER arrayspec
		| indsp IDENTIFIER arrayspec
		| '(' indsp IDENTIFIER arrayspec ')'
				'(' arglist ')'
		| indsp '(' indsp IDENTIFIER arrayspec ')'
				'(' arglist ')'

arrayspec	:
		| arrayspec '[' zexpr ']'

indsp		: '*'
		| indsp '*'

arglist		:
		| arg
		| '*' xtname
		| '.' xtname
		| arglist ',' arg

arg		: xtname
		| xtname indsp arrayspec
		| xtname '(' indsp ')' '(' arglist ')'
		| xtname indsp '(' indsp ')' '(' arglist ')'
		| TUPLE tuplearg
		| xtname vardecl
		| '.' '.' '.'

tuplearg	: tname
		| tname '(' indsp ')' '(' arglist ')'
		| tname vardecl

autolist	: 
		| autolist autodecl

autodecl	: xtname vardecllist ';'
		| TUPLE tname vardecllist ';'

block		: '{' autolist slist '}'
		| '!' '{' autolist slist '}'

slist		:
		| slist stmnt

tbody		: '{' ctlist '}'
		| '!' '{' clist '}'

ctlist		:
		| ctlist tcase

tcase		: CASE typecast ':' slist
		| DEFAULT ':' slist

cbody		: '{' clist '}'
		| '!' '{' clist '}'

clist		:
		| clist case

case		: CASE expr ':' slist
		| DEFAULT ':' slist

rbody		: stmnt
		| IDENTIFIER block

zlab		:
		| IDENTIFIER

stmnt		: nlstmnt
		| IDENTIFIER ':' stmnt

info		:
		| ',' STRING_CONST

nlstmnt		: zexpr ';'
		| block
		| CHECK expr info ';'
		| ALLOC elist ';'
		| UNALLOC elist ';'
		| RESCUE rbody
		| RAISE zlab ';'
		| GOTO IDENTIFIER ';'
		| PROC elist ';'
		| TASK elist ';'
		| BECOME expr ';'
		| ALT cbody
		| RETURN zexpr ';'
		| FOR '(' zexpr ';' zexpr ';' zexpr ')' stmnt
		| WHILE '(' expr ')' stmnt
		| DO stmnt WHILE '(' expr ')'
		| IF '(' expr ')' stmnt
		| IF '(' expr ')' stmnt ELSE stmnt
		| PAR block
		| SWITCH expr cbody
		| TYPEOF expr tbody
		| CONTINUE zconst ';'
		| BREAK zconst ';'

zconst		:
		| CONSTANT

zexpr		:
		| expr

expr		: castexpr
		| expr '*' expr
		| expr '/' expr
		| expr '%' expr
		| expr '+' expr
		| expr '-' expr
		| expr '>>' expr
		| expr '<<' expr
		| expr '<' expr
		| expr '>' expr
		| expr '<=' expr
		| expr '>=' expr
		| expr '==' expr
		| expr '!=' expr
		| expr '&' expr
		| expr '^' expr
		| expr '|' expr
		| expr '&&' expr
		| expr '||' expr
		| expr '=' expr
		| expr ':=' expr
		| expr '<-' '=' expr
		| expr '+=' expr
		| expr '-=' expr
		| expr '*=' expr
		| expr '/=' expr
		| expr '%=' expr
		| expr '>>=' expr
		| expr '<<=' expr
		| expr '&=' expr
		| expr '|='  expr
		| expr '^=' expr
		| expr '::' expr

castexpr	: monexpr
		| '(' typecast ')' castexpr
		| '(' ALLOC typecast ')' castexpr

typecast	: xtname
		| xtname indsp
		| xtname '(' indsp ')' '(' arglist ')'
		| TUPLE tname

monexpr		: term
		| '*' castexpr 
		| '&' castexpr
		| '+' castexpr
		| '-' castexpr
		| '--' castexpr
		| ZEROX castexpr
		| '++' castexpr
		| '!' castexpr
		| '~' castexpr
		| SIZEOF monexpr
		| '<-' castexpr
		| '?' castexpr

ztelist		:
		| telist

tcomp		: expr
		| '{' ztelist '}'

telist		: tcomp
		| telist ',' tcomp

term		: '(' telist ')'
		| SIZEOF '(' typecast ')'
		| term '(' zarlist ')'
		| term '[' expr ']'
		| term '.' stag
		| '.' TYPENAME '.' stag
		| term '->' stag
		| term '--'
		| term '++'
		| term '?'
		| name
		| '.' '.' '.'
		| ARITHMETIC_CONST
		| NIL
		| ENUM_MEMBER
		| STRING_CONST
		| '$' STRING_CONST

stag		: IDENTIFIER
		| TYPENAME

zarlist		:
		| elist

elist		: expr
		| elist ',' expr

tlist		: typecast
		| typecast ',' tlist

tname		: sclass xtname
		| sclass TUPLE '(' tlist ')'
		| sclass '(' tlist ')'

variant		: typecast
		| typecast ',' variant

xtname		: INT
		| UINT
		| SINT
		| SUINT
		| BYTE
		| FLOAT
		| VOID
		| TYPENAME
		| TYPENAME '[' variant ']'
		| CHAN '(' variant ')' bufdim

bufdim		:
		| '[' expr ']'

sclass		:
		| EXTERN
		| INTERN
		| PRIVATE
```

---

Copyright © 1995 Lucent Technologies. All rights reserved.
