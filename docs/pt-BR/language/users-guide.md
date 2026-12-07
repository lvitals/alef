# Guia do Usuário do Alef

*Por Bob Flandrena. Convertido para Markdown a partir do código-fonte
troff original (`sys/doc/alef/ug.ms`) do espelho
[Plan9-Archive/alef](https://github.com/Plan9-Archive/alef), para o
port em C99, agnóstico de sistema operacional, do compilador Alef deste
projeto. Os fontes do Plan 9, incluindo este documento, foram
relicenciados sob a licença MIT pela Plan 9 Foundation em 2021.*

*Tradução para português do Brasil do arquivo `users_guide.md`. Em caso de
dúvida, o original em inglês (`users_guide.md`) prevalece. Código, identificadores
e palavras-chave da linguagem foram mantidos como no original.*

*Leitura complementar: o [Manual de Referência da Linguagem
Alef](http://doc.cat-v.org/plan_9/2nd_edition/papers/alef/ref), de Phil
Winterbottom, traz a definição formal da linguagem e é um complemento
necessário a este guia.*

---
## Introdução

A linguagem de programação Alef oferece um meio conveniente de
implementar programas concorrentes.
Um programa Alef se parece com um programa C:
a estrutura sintática é semelhante
e a sintaxe das expressões é quase idêntica.
Porém, apesar da semelhança entre as construções da linguagem, a maioria
dos programas Alef é estruturalmente diferente e funciona de outra forma.

Este documento descreve algumas das capacidades do Alef, concentrando-se
nos recursos de concorrência e nas facilidades da linguagem que não existem
em C.
O Alef oferece suporte de linguagem a dois modelos de sincronização de
processos: variáveis compartilhadas e troca de mensagens.
Os estilos podem ser combinados livremente
e a escolha muitas vezes depende dos detalhes do projeto do programa.
Programas no estilo de variáveis compartilhadas dependem de
locks para sincronizar o acesso
aos dados compartilhados.
O modelo de troca de mensagens se beneficia das primitivas do Alef que
controlam, enviam, recebem e multiplexam canais de mensagens.  Este
documento se concentra
no segundo modelo de sincronização, enfatizando sua interação com
tipos abstratos de dados e com as primitivas de gerenciamento de processos
fornecidas pela linguagem.

O
*Alef Language Reference Manual*
de Phil Winterbottom contém a definição formal da
linguagem e é um complemento necessário a este documento.
Além disso, supomos um entendimento básico de programação paralela e
familiaridade com o ANSI C.
Existem compiladores Alef para o Plan 9 e
para sistemas Silicon Graphics com IRIX.
As implementações são quase idênticas; este documento
identifica explicitamente os poucos pontos em que aparecem
dependências de sistema.
Embora alguns exemplos sejam expressos em termos do
modelo de sistema do Plan 9,
normalmente é fácil produzir uma implementação equivalente para Unix.
Ao longo deste texto, quando se faz referência à linguagem C,
trata-se do padrão ANSI C, e não do
dialeto do Plan 9, que possui algumas extensões.

## Visão geral

O Alef consiste em quatro partes:
o compilador Alef, as funções de suporte em tempo de execução,
os arquivos de cabeçalho e as bibliotecas.
O compilador Alef usa o pré-processador do ANSI C, portanto a
sintaxe e a semântica das diretivas de pré-processador são
idênticas às do C.
Porém, por causa das diferenças na sintaxe de declaração,
o compilador Alef não aceita cabeçalhos C.
Os cabeçalhos de sistema do Alef ficam no
subdiretório
`alef`
do diretório de cabeçalhos do sistema.
Programas Alef e C implementam modelos de pilha
incompatíveis, de modo que módulos objeto das duas linguagens
não podem ser ligados entre si
e são necessárias bibliotecas de sistema separadas para cada compilador.
As bibliotecas de sistema do Alef ficam no
subdiretório
`alef`
de um diretório de bibliotecas do sistema.
O compilador e o carregador (loader) do Alef procuram automaticamente
nos diretórios corretos os cabeçalhos e as bibliotecas de sistema.

Todos os programas Alef começam incluindo o arquivo de cabeçalho
`alef.h`.
Esse arquivo contém
as declarações dos tipos de dados complexos
usados pelas funções da biblioteca Alef
e os protótipos das próprias funções.
Ao contrário do C, o sistema de tempo de execução do Alef interage
continuamente com o programa durante a execução.
Ele fornece funções que gerenciam
threads de execução e passam mensagens entre eles.
A maioria dessas funções implementa operadores da linguagem e
é chamada implicitamente pelo compilador, mas algumas, como as
que manipulam locks, podem
ser chamadas explicitamente pelo programa de aplicação.

Um programa Alef consiste em um ou mais processos,
cada um contendo uma ou mais tarefas (tasks).
*Processos*
são threads de execução escalonados de forma
preemptiva pelo
sistema e que
podem executar em paralelo
em um multiprocessador.
*Tarefas*
são controladas pelo tempo de execução do Alef e executam de forma
cooperativa.
A primeira tarefa de cada programa é criada implicitamente quando o programa
inicia; ela começa a execução na função chamada
`main`.
Um processo pode criar processos e
tarefas adicionais, cada um começando a execução em uma função especificada.
Os threads de execução frequentemente se comunicam por
*canais*
(channels), como ilustra o diagrama a seguir:

```mermaid
graph LR
    subgraph P1["Processo 1"]
        AA((Main))
        AB((Tarefa 2))
    end
    subgraph P2["Processo 2"]
        BA((Tarefa 1))
    end
    subgraph P3["Processo 3"]
        CA((Tarefa 1))
        CB((Tarefa 2))
        CC((Tarefa 3))
    end
    AB -->|Canal| AA
    AA -->|Canal| CA
    CA -->|Canal| CB
    BA -->|Canal| AB
    BA -->|Canal| CC
    CC -->|Canal| AA
```

Esta seção
apresenta uma visão geral das primitivas de criação de processos e de
comunicação do Alef.  As seções seguintes
aprofundam essa base.

O Alef oferece mecanismos convenientes para iniciar
threads de execução.
A primitiva
`proc`
cria um
*processo*
que começa a execução na função fornecida como operando.
Por exemplo, o comando:
```c
	proc func(1, 2);
```

inicia um processo na função chamada
`func`
e passa a ela dois argumentos.  O processo atual
continua a execução no comando que segue o
comando
`proc`.

Um
*canal*
do Alef
é um mecanismo para passar dados entre
threads de execução.  Um canal é semelhante a
um pipe, mas, ao contrário de um pipe,
que não tem tipo, um canal
só pode transportar o único tipo
especificado em sua declaração.
O comando
`chan`
```c
	chan(int) c;
```

declara um canal chamado
`c`
que transporta valores inteiros.  Diferentemente das
variáveis, os canais não são alocados quando
declarados; em vez disso, a primitiva
`alloc`
deve ser usada para alocar e inicializar um canal:
```c
	alloc c;	/* aloca o canal chamado 'c' */
```

O operador de envio,
`<-=`,
transmite o resultado da expressão fornecida como operando à direita
no canal especificado como operando à esquerda:
```c
	c <-= 1+1;	/* envia um 2 no canal `c' */
```

O operador unário de recepção,
`<-`,
recebe uma mensagem no canal
fornecido como operando.  O valor recebido
pode então ser manipulado por
outros operadores; por exemplo, pode ser atribuído a
uma variável ou usado como operando em uma expressão:
```c
	int i;

	i = <-c;	/* atribui a i o valor recebido em c */
	func(<-c);	/* passa a func o valor recebido em c */

```

Podemos combinar processos e
canais para implementar um programa simples de troca de
mensagens:
```c
#include	<alef.h>

void
receive(chan(byte*) c)
{
	byte *s;

	s = <-c;
	print("%s\n", s);
	terminate(nil);
}

void
main(void)
{
	chan(byte*) c;

	alloc c;
	proc receive(c);

	c <-= "hello world";
	print("done\n");
	terminate(nil);
}
```

O processo principal declara e aloca um canal que transporta
o endereço de uma string.  Em seguida cria um novo processo tendo o canal
como argumento e envia no canal o endereço de uma string
antes de imprimir uma mensagem e terminar.
O novo processo
começa a execução na função
`receive`,
onde bloqueia no canal até chegar uma mensagem e então
imprime a string antes de terminar.
A ordem em que os comandos de impressão
são executados é indeterminada e depende de fatores externos
como a carga do sistema, o número de processadores e a política de
escalonamento do sistema.

Este exemplo ilustra uma estrutura de controle comum nos programas
Alef: um processo executivo inicia outros threads de execução
e se comunica com eles por canais.
Os exemplos seguintes elaboram essa arquitetura básica
para ilustrar as capacidades dos canais e o modelo de controle de
processos do Alef.

## Tipos

Os tipos básicos do Alef se parecem com os do C, mas alguns
se comportam de forma diferente.  O tipo de dados
`byte`
é uma combinação dos tipos
`char`
e
`unsigned`
`char`
do C, com a semântica do segundo.
Os tamanhos de alguns tipos inteiros também diferem;
`ints`
e
`lints`
têm pelo menos 32 e 64 bits, respectivamente.
O único tipo de ponto flutuante,
`float`,
é sempre de precisão dupla.

Um tipo complexo é uma coleção de tipos básicos
ou de tipos complexos.  O Alef oferece quatro
tipos complexos:
`union`,
`aggr`,
`adt`
e
`tuple`.
`Unions`
e
`aggrs`
são semelhantes às
`unions`
e
`structs`
do C.
`Adts`
e
`tuples`
são novos e são descritos
em seções posteriores.

Um comando
`aggr`
é semelhante a uma combinação dos comandos
`struct`
e
`typedef`
do C.
A declaração Alef:
```c
aggr Point {
	int x;
	int y;
};
```

é equivalente ao comando C
```c
typedef	struct {
	int x;
	int y;
} Point;
```

Um tipo complexo do Alef não pode ser declarado e definido no
mesmo comando; ele deve ser declarado primeiro e
associado a uma variável depois.
Ao contrário do C, os membros de um tipo complexo podem ser nomeados ou sem nome.
A declaração de um membro sem nome contém uma especificação de tipo
mas nenhum identificador depois dela.  Um tipo complexo pode conter
vários membros sem nome, mas só pode haver um membro sem nome
de cada tipo.
Por exemplo, podemos declarar um
`Circle`
```c
aggr Circle {
	int radius;
	Point;
};
Circle c;
```

que consiste em um ponto central sem nome e um raio,
mas precisamos dar nome aos pontos extremos de uma
`Line`
```c
aggr Line {
	Point p1;
	Point p2;
};
Line ln;
```

porque não pode haver dois membros
`Point`
sem nome no agregado.

Os membros nomeados de um tipo complexo do Alef são referenciados com a sintaxe do C.
O operador
`.`
seleciona o membro especificado pelo operando à direita
no tipo complexo à esquerda;
o operador
`->`
seleciona o membro a partir de um ponteiro para o tipo.
Quando uma referência a membro não corresponde a nenhum membro
nomeado, os membros sem nome são procurados em largura (breadth-first)
por um membro com o nome desejado.  Na prática, os membros de tipos
complexos internos sem nome,
em qualquer profundidade, podem ser referenciados como se fossem membros do
tipo complexo que os contém, desde que seus nomes sejam únicos dentro
da coleção.
Por exemplo, podemos nos referir diretamente às coordenadas do centro de um
`Circle`
como
`c.x`
e
`c.y`,
mas as referências às coordenadas dos extremos de uma linha devem ser totalmente qualificadas:
`ln.p1.x`,
`ln.p1.y`,
`ln.p2.x`
e
`ln.p2.y`.

Como em C, tipos complexos podem ser atribuídos, mas o
Alef fornece regras especiais de
promoção quando o tipo complexo de origem contém
membros sem nome.
Quando os operandos de uma expressão de atribuição
resultam em tipos complexos diferentes,
o compilador procura
nos membros sem nome do tipo complexo à direita, em largura, um membro
do mesmo tipo do lado esquerdo
e seleciona esse membro para a atribuição.
Por exemplo,
```c
	Point p;
	Circle c;

	p = c;
```

atribui o membro
`Point`
sem nome do
`Circle`
chamado
`c`
ao
`Point`
chamado
`p`.
As regras de promoção
também se aplicam à avaliação de
argumentos de função e de valores de retorno.
No primeiro caso, os argumentos
são comparados aos parâmetros formais no protótipo da função
e promovidos, se necessário.  No segundo caso,
o valor de retorno é avaliado em relação ao tipo da função.
Por exemplo, em
```c
int
eqpt(Point p1, Point p2)
{
	return p1.x == p2.x && p1.y == p2.y;
}

void
main(void)
{
	Point p;
	Circle c;

	if(eqpt(c, p)) ...
}
```

o primeiro argumento de
`eqpt`
é sintetizado promovendo o membro
`Point`
do agregado
`Circle`
ao tipo do parâmetro formal.
De modo semelhante, se
`eqpt`
fosse alterada para aceitar os endereços de dois
`Points`,
```c
	if(eqpt(&c, &p)) ...
```

o Alef promoveria o endereço
do agregado
`Circle`
ao endereço de seu membro
`Point`
sem nome.

A capacidade de referenciar diretamente membros de tipos complexos
internos sem nome nos poupa da exigência do C
de atribuir nomes fictícios a tipos complexos aninhados e depois ter de especificar
qualificadores fictícios em cada referência a membro.
Considere a definição de um novo tipo complexo
que é uma
`Line`
ou um
`Circle`:
```c
aggr Shape {
	int 	type;
	union {
		Circle;
		Line;
	};
};
Shape s;
```

Como os membros
`union`,
`Line`
e
`Circle`
não têm nome, evitamos referências pesadas como
`s.dummy.circ.pt.x`;
`s.x`
só pode se referir à coordenada
*x*
do membro
`Circle`,
e
`s.p1.x`
seleciona sem ambiguidade a coordenada
*x*
do primeiro
`Point`
do membro
`Line`.

Um membro sem nome pode ser referenciado diretamente especificando o
nome do tipo do membro.  Por exemplo,
```c
	Shape s;

	memset(&s.Circle, 0, sizeof(s.Circle));
```

limpa o membro
`Circle`
do agregado
`Shape`.

## Tuplas

Uma
*tupla* (tuple)
é um tipo complexo cujos membros são todos sem nome.
A maioria dos programas processa tuplas
como uma unidade; se os
membros são acessados com frequência, a tupla deve ser um
`aggr`
com membros nomeados.
As tuplas costumam ser usadas
para agrupar vários valores de modo que possam ser
transportados em um canal, passados como argumento ou retornados
de uma função como uma unidade.

Uma declaração de tupla consiste na palavra-chave
`tuple`
seguida de uma lista, entre parênteses, com as especificações de tipo
de cada membro:
```c
	tuple(int, byte*, int) t;
```

define uma tupla chamada
`t`
contendo dois inteiros e um endereço.
A palavra-chave
`tuple`
pode ser omitida quando a sintaxe não é ambígua,
mas é mais fácil fornecê-la em todas as declarações do que
lembrar quando ela não é necessária.
As tuplas podem ser aninhadas em profundidade arbitrária:
```c
	tuple(int, tuple(byte, byte*), int) t;
```

declara uma tupla contendo um inteiro, uma tupla e um inteiro.

As tuplas podem ser usadas em qualquer contexto apropriado a um
tipo complexo: como operandos de atribuição,
como argumentos de função, como valores de retorno de função
ou como mensagens de canal.
O operador
`sizeof`
retorna o tamanho de uma tupla em bytes.
Como acontece com os demais tipos complexos, as tuplas são sempre passadas por valor.

Uma declaração de tupla declara um tipo de dados tupla e o associa a uma
ou mais variáveis desse tipo.  O Alef também oferece um operador de
tupla que constrói uma tupla sem nome contendo
seus operandos.  Sintaticamente, o operador de tupla é especificado
como uma lista, entre parênteses, de duas ou mais expressões:
```c
	(1+2, "abc", var)
```

define uma tupla sem nome contendo um
`int`,
um ponteiro
`byte`
e o valor da variável chamada
`var`.
Embora uma única expressão entre parênteses possa parecer
uma tupla com um membro,
ela é interpretada como um escalar entre parênteses.

Uma tupla pode ser o operando de origem ou de destino de uma expressão de atribuição.
Como nas outras expressões de atribuição, o resultado de uma
atribuição de tupla é o valor do lado direito.
Quando o operando de destino é uma variável tupla, a origem deve ser uma tupla nomeada
do mesmo tipo ou uma tupla sem nome.  No segundo caso,
o tipo de cada membro da tupla sem nome deve corresponder exatamente
ao tipo do membro correspondente da tupla de destino.
A correspondência pode ser forçada com casts nos membros individuais
da tupla sem nome, para os tipos adequados, ou com um cast da tupla sem nome
para o tipo da tupla de destino.  Por exemplo, o trecho de código
```c
	tuple(int, int, byte*) t;
	byte i;

	t = (0, (int) i, "abc");
	t = (tuple (int, int, byte*)) (0, i, "abc");
```

ilustra duas formas equivalentes de atribuir valores à tupla chamada
`t`.
Note que a variável chamada
`i`
precisa ser convertida explicitamente de
`byte`
para
`int`
antes da atribuição.
Qualquer um dos métodos é aceitável; o cast apenas é aplicado em
pontos diferentes durante a avaliação da tupla do lado direito.

Quando uma tupla sem nome aparece do lado esquerdo de um comando de atribuição,
todos os seus membros devem ser variáveis ou a palavra-chave
`nil`.
Nesse caso, cada membro da tupla de origem é atribuído
à variável do membro correspondente da tupla de destino;
na prática, a tupla da direita é decomposta em seus membros.
Quando um membro da tupla de destino é
`nil`,
o membro correspondente da tupla de origem é
descartado.
Se os tipos dos membros correspondentes diferem, o valor de origem
é promovido ao tipo do destino.  Isso difere
das atribuições a tuplas nomeadas, em que nunca ocorre promoção
e são necessários casts explícitos.
Por exemplo,
```c
	float a;
	byte *b;
	tuple(int, int, byte*) t;

	t = (100, 200, "xyz");
	(nil, a, b) = t;
```

atribui 200.0 à variável chamada
`a`
e a string "xyz" a
`b`.

Agregados e tuplas sem nome podem ser atribuídos entre si.
Quando um agregado é atribuído a uma tupla, os membros do agregado,
nomeados e sem nome, são atribuídos, após a promoção, às variáveis
correspondentes da tupla de destino.  Por exemplo,
```c
	Circle c;
	Point p;
	int rad;

	(rad, p) = c;
```

decompõe um
`Circle`
em seu raio e seu ponto central.
Quando uma tupla sem nome é atribuída a um agregado,
os membros do agregado são carregados com os
valores correspondentes da tupla.  Os tipos dos
membros de origem e de destino devem corresponder exatamente,
seja aplicando um cast a cada membro da tupla, seja
aplicando um cast à tupla construída para o tipo do agregado.
Por exemplo,
```c
	Circle c;

	c = (Circle)(3, (1.0,1.0));
	c = (3, (Point)(1.0,1.0));
```

ilustra duas formas equivalentes de carregar um agregado
`Circle`
usando casts para converter as coordenadas
`float`
em inteiros.  Note
que o comando
```c
	c = (3, (1,1));
```

é aceitável apenas porque os tipos dos membros da
tupla de origem correspondem exatamente aos tipos dos membros
do agregado
`Circle`.
Um agregado não pode ser atribuído a uma tupla nomeada, nem o contrário;
somente tuplas sem nome podem ser usadas com agregados em expressões
de atribuição.

Quando o valor atribuído a um membro de uma tupla
pode afetar a avaliação de membros da tupla de origem,
o compilador detecta a dependência
e faz a avaliação com base nos valores originais dos membros do lado
direito.
Assim, o trecho de código
```c
	int a, b;

	(b,a) = (a,b);
```

troca corretamente os valores das variáveis
`a`
e
`b`.

As regras de promoção que governam a atribuição de tuplas
também se aplicam quando uma tupla é passada como argumento de função
ou retornada por uma função.
Os argumentos são avaliados em relação ao parâmetro
formal correspondente no protótipo da função, e os valores de retorno
são comparados com o tipo de retorno da função que os contém.
Os membros de tuplas sem nome são promovidos
quando a tupla é passada para uma função ou retornada por ela.
Porém, quando uma tupla nomeada é fornecida como argumento
ou retornada por uma função, os tipos de seus membros
devem corresponder exatamente aos
tipos dos membros do
parâmetro formal correspondente ou do tipo de retorno da função.

As tuplas sem nome são especialmente úteis para agrupar
vários valores de modo que sejam passados para uma função ou retornados por ela
como uma unidade.
Essa estratégia estreita a interface da função
sem exigir variáveis fictícias para guardar informações constantes.  No trecho de código
```c
Point
midpoint(Point p1, Point p2)
{
	return ((p1.x+p2.x)/2,(p1.y+p2.y)/2);
}

void
main(void)
{
	Point p;

	p = midpoint((1,1), (3,1));
}
```

os argumentos da função
`midpoint`
e seu valor de retorno são sintetizados a partir das coordenadas constituintes.

As tuplas sem nome também são ideais para
retornar de uma função vários valores sem relação entre si.
Considere a função de biblioteca
`strtoui`,
que converte uma string de texto
em um valor binário sem sinal.
Ela aceita um ponteiro para a string, um
ponteiro para um ponteiro e uma base inteira.
Retorna um valor binário e atualiza o segundo
argumento para apontar para o caractere da
string que segue o último dígito do
número extraído.
Uma tupla contendo um código de erro, o valor binário
e o novo ponteiro de string simplifica a interface da função:
```c
tuple(int, uint, byte*)
strtoui(byte* str, int base)
{
	int val;

	while(*str != 0 && whitespace(*str))
		str++;
	if(str == nil || *str == 0)
		return(0, 0, str);
	while(*str && !whitespace(*str)) {
		if(!validdigit(*str, base))
			return (-1, val, str+1);
		/* extrai o dígito para val */
		str++;
	}
	return(1, val, str);
}
```

O código para extrair números de uma string seria:
```c
	int ret;
	uint val;
	byte *p, *newp;

	while(*p) {
		(ret, val, newp) = strtoui(p, 10);
		if(ret == 0)
			break;
		if(ret < 0) {
			*newp = 0;
			print("bad number %s\n", p);
		} else
			print("%d\n", val);
		p = newp;
	}
```

Uma tupla é exibida atribuindo-a a uma tupla sem nome e depois imprimindo
as variáveis dessa tupla.  Por exemplo,
```c
	tuple(int, byte*, byte*) func();
	int a;
	byte *b, *c;

	(a, b, c) = func();
	print("tuple = (%d %s %s)\n", a, b, c);
```

imprime os valores da tupla retornada por
`func`.

## Processos

Um processo Alef é um thread de execução escalonado
de forma preemptiva.  Um programa Alef
pode ter quantos processos quiser, sujeito
às restrições do sistema quanto ao número de
processos ativos por usuário.
A primitiva
`proc`
aceita como operando uma lista de invocações de função.
Ela percorre a lista da esquerda para a direita, iniciando um novo processo
para cada membro.
O novo processo começa a execução na função especificada
com os argumentos dados na invocação.
Os argumentos são avaliados no processo original
antes de o novo processo ser criado.

Em multiprocessadores, os processos Alef podem
executar em paralelo.  Como os processos
são escalonados pelo sistema operacional,
o grau de execução paralela e
o entrelaçamento dos processos estão fora do escopo da linguagem.
Em um sistema com um único processador, os processos
Alef sempre têm a execução entrelaçada.
Os processos que compõem um programa se comunicam trocando mensagens em
canais ou acessando dados compartilhados.
A definição da linguagem Alef não especifica se os processos
compartilham um espaço de endereçamento comum,
mas todas as implementações atuais usam o modelo de memória compartilhada.
Programas que se comunicam por dados compartilhados tendem a ser menores
e mais rápidos, mas podem não ser portáveis
para uma implementação do Alef que não ofereça memória compartilhada.
Programas de troca de mensagens funcionam bem em todos os
modelos de memória e em geral são
mais fáceis de depurar, porque os canais fornecem a maior parte da
sincronização dos processos.  Os exemplos deste
documento supõem uma implementação com memória compartilhada.

Quando a primitiva
`proc`
inicia um novo processo, nenhum dos dois é dominante;
os processos Alef são mais irmãos do que pai e filho.
Um processo pode controlar outro
por meio de um protocolo, mas essa interação
é determinada pela aplicação, não pela linguagem.

Um programa deve terminar explicitamente todos os processos
para parar completamente a execução.
Quando um processo termina, os demais processos do programa
não são notificados e continuam a executar.
Várias funções de biblioteca terminam threads de
execução.
A função
`exits`
chama as funções de término registradas anteriormente
com
`atexit`
antes de terminar o processo e todas as suas tarefas.
A função
`terminate`
termina um thread de execução;
quando o último thread do último processo é terminado,
`terminate`
chama
`exits`.
As funções de biblioteca do Alef supõem que as funções de saída
fornecidas pela aplicação só são invocadas no término do programa, portanto
a aplicação deve garantir que
`exits`
só seja chamada pelo último processo a terminar.
Em geral, apenas um processo
de um programa deve chamar explicitamente
`exits`;
os demais devem usar
`terminate`.
Quando um processo ou tarefa retorna da função
iniciada pelo comando
`proc`
ou
`task`,
ele chama
`terminate`
implicitamente.

Os processos Alef são adequados para separar o processamento crítico em
tempo de eventos assíncronos de um cálculo demorado.
Em vez de fazer polling de eventos durante um cálculo, um
programa Alef usa um processo escravo (slave) para atender os eventos
enquanto o processo mestre (master) continua o cálculo.
O processo escravo bloqueia em uma chamada de sistema até que ocorra um evento,
trata-o e envia uma mensagem em um canal ao processo mestre,
que a atende quando for conveniente.
A interface de eventos no processo mestre é expressa inteiramente em termos
de operações de canal; na prática, a chamada de sistema é
convertida em uma mensagem de canal.

Considere um programa que deve aceitar entrada do teclado
enquanto executa um cálculo demorado.
Poderíamos implementar o tratador de teclado como um processo escravo:
```c
void
kbdproc(chan(int) kbdc)
{
	byte c;
	int n, fd, ctlfd;

	fd = open("/dev/cons", OREAD);
	ctlfd = open("/dev/consctl", OWRITE);
	write(ctlfd, "rawon", 5);	/* modo raw */
	for(;;) {
		n = read(fd, &c, 1);
		if(n <= 0 || c == 0x04) {
			kbdc <-= -1;
			return;
		}
		n = processinput(c);
		if(n)
			kbdc <-= n;
	}
}
```

`Kbdproc`
abre o teclado, coloca-o em modo raw
e então lê bytes continuamente, passando cada um à função
`processinput`
para processamento de baixo nível.  A forma exata
do processamento não interessa;
poderia ser algo como acumular vários
bytes em um único caractere ou reconhecer sequências
de escape.  Os valores de entrada
válidos são enviados ao processo executivo no
canal fornecido como argumento.
Quando se detecta EOF (0x04) ou ocorre um erro,
o processo escravo envia um valor negativo
no canal e sai.
O processo executivo
```c
void
main(void)
{
	int r;
	chan(int) kbd;

	alloc kbd;
	proc kbdproc(kbd);

	for(;;) {
		r = <-kbd;
		if(r < 0)
			terminate(nil);
		/* processa o valor de entrada */
	}
}
```

aloca um canal, inicia o processo
escravo e recebe
inteiros dele.
O processamento
propriamente dito de cada valor de entrada
não é importante: por exemplo, a entrada
poderia ser acumulada em um comando e executada.
O que importa é que o processamento das teclas, crítico em tempo,
fica confinado ao processo escravo, que
executa concorrentemente com o processo executivo.
Embora os processos executem de forma assíncrona,
sua interação é síncrona: o
processo executivo bloqueia até receber dados
e o escravo bloqueia no envio quando o executivo não
está recebendo.

Podemos estender o programa para aceitar entrada do mouse
acrescentando um processo escravo para o mouse.
Ele envia um agregado
`Mevent`
```c
aggr Mevent {
	Point;
	int	buttons;
};
```

contendo as coordenadas do mouse e o estado dos botões
em um canal para o
processo executivo a cada evento de mouse.
O processo executivo precisa receber simultaneamente
nos canais dos processos escravos do mouse e do teclado.
O comando
`alt`
do Alef oferece essa funcionalidade.  Sua sintaxe
é semelhante à do comando
`switch`:
```c
alt {
case <-c0:	/* recebe e descarta a entrada no canal c0 */
	break;
case r = <-c1:	/* recebe a entrada do canal c1 em r */
	break;
case c2 <-= 1:	/* envia 1 em c2 quando houver um receptor */
	break;
}
```

Cada case está associado a uma operação de envio ou recepção em
um canal diferente.
Quando nenhum canal está pronto, o processo
bloqueia até que uma operação de canal possa ter sucesso.
Quando apenas um canal está pronto, o comando
`case`
associado a ele é selecionado e a operação é
executada.
Quando mais de um canal está pronto, um case associado a
um canal pronto é escolhido aleatoriamente.
O comando
`alt`
não tem um caso especial correspondente ao caso
`default`
de um comando
`switch`;
todos os cases devem depender de operações de envio e
recepção em canais.

O processo escravo do mouse é semelhante ao do teclado:
```c
void
mouseproc(chan(Mevent) mc)
{
	int fd, n;
	byte buf[1024];
	Mevent m;

	fd = open("/dev/mouse", OREAD);
	for(;;) {
		n = read(fd, buf, sizeof(buf));
		if(n <= 0)
			continue;
		m = decodemouse(buf, n);
		mc <-= m;
	}
}
```

Depois de abrir o dispositivo do mouse, o processo lê
o dispositivo continuamente, invoca
`decodemouse`
para decodificar o buffer em um agregado
`Mevent`
e o envia ao processo executivo no
canal fornecido como argumento.

O processo executivo
aloca dois canais,
inicia os processos escravos e usa o comando
`alt`
para escolher entre eventos de teclado e
eventos de mouse nos canais:
```c
void
main(void)
{
	int r;
	Mevent m;
	chan(int) kbd;
	chan(Mevent) mouse;

	alloc kbd, mouse;
	proc kbdproc(kbd), mouseproc(mouse);

	for(;;) {
		alt {
		case r = <-kbd:
			if(r < 0)
				terminate(nil);
			/* processa a entrada do teclado */
			break;
		case m = <-mouse:
			/* processa o evento do mouse */
			break;
		}
	}
}
```

A introdução do segundo dispositivo de entrada expõe
uma deficiência na estratégia de término.
No fim de arquivo ou em caso de erro, o processo escravo do teclado
envia um valor negativo ao processo executivo
e termina.  O executivo também termina,
deixando o processo escravo do mouse pendurado.  Remediamos
isso guardando os números de processo dos escravos em variáveis
globais e introduzindo um novo canal usado exclusivamente para comunicar
uma condição de término.  O executivo acrescenta o novo canal
à seleção do comando
`alt`
e mata todos os processos escravos quando
um valor é recebido nele:
```c
int		kbdpid, mousepid;

void
kbdproc(chan(int) kbdc, chan(int) termc)
{
	byte c;
	int n, fd, ctlfd;

	kbdpid = getpid();
	fd = open("/dev/cons", OREAD);
	ctlfd = open("/dev/consctl", OWRITE);
	write(ctlfd, "rawon", 5);	/* modo raw */
```

```c
	for(;;) {
		n = read(fd, &c, 1);
		if(n <= 0 || c == EOF) {
			termc <-= -1;
			return;
		}
		n = processinput(c);
		if(n)
			kbdc <-= n;
	}
}
```

```c
void
mouseproc(chan(Mevent) mc, chan(int) termc)
{
	int fd, n;
	byte buf[1024];
	Mevent m;

	mousepid = getpid();
	fd = open("/dev/mouse", OREAD);
	for(;;) {
		n = read(fd, buf, sizeof(buf));
		if(n < 0) {
			termc <-= 1;
			return;
		}
		m = decodemouse(buf, n);
		mc <-= m;
	}
}
```

```c
void
main(void)
{
	int r;
	Mevent m;
	chan(int) kbd, term;
	chan(Mevent) mouse;

	alloc kbd, mouse, term;
	proc kbdproc(kbd, term), mouseproc(mouse, term);

	for(;;) {
		alt {
		case <-term:	/* mata os processos escravos */
			postnote(PNPROC, mousepid, "kill");
			postnote(PNPROC, kbdpid, "kill");
			exits(nil);
		case r = <-kbd:
			/* processa a entrada do teclado */
			break;
		case m = <-mouse:
			/* processa o evento do mouse */
			break;
		}
	}
}
```

Como no exemplo anterior, o processamento de entrada de baixo nível
fica confinado aos processos escravos e
o executivo apenas seleciona entre as entradas e processa
os dados.  Novas fontes de entrada podem ser acrescentadas
alocando um canal, escrevendo um processo escravo e
adicionando um
`case`
ao comando
`alt`.
Neste exemplo, a maior parte do processamento
ocorre no processo mestre.
Usar mensagens de canal para representar eventos de dispositivo
isola esse processo dos detalhes
da interface do sistema, libera-o de restrições de tempo
e permite que use as operações de canal do Alef
para demultiplexar vários fluxos de eventos.
Essa estrutura é comum a muitos
programas Alef que tratam várias fontes de entrada.

## Canais Assíncronos

Até agora os canais de nossos exemplos
eram síncronos: um emissor bloqueia até que outro thread de
execução tente receber no canal.
Esse modo de operação pode ser inadequado; quando o processamento
no processo mestre é demorado,
o processo escravo do teclado bloqueia depois do
primeiro caractere de type-ahead.

O Alef oferece canais assíncronos para desacoplar
os processos emissor e receptor.
Um canal assíncrono se comporta como uma fila com uma capacidade
especificada na declaração do canal.  As mensagens
são aceitas até que todos os espaços da fila estejam
ocupados; uma tentativa de envio posterior bloqueia
até que um receptor retire uma mensagem.
Se o canal tem capacidade suficiente,
os emissores nunca bloqueiam e os processos emissor e receptor
executam de forma assíncrona.
A operação de recepção é a mesma para canais síncronos
e assíncronos;
se há uma mensagem, ela é recebida; se não, o
receptor bloqueia.
Os canais assíncronos não só facilitam a execução paralela
como também isolam o processamento de muitas condições de corrida.

Um canal assíncrono é declarado acrescentando
uma especificação de capacidade, que se parece com uma
dimensão de array, após o tipo do canal.  Assim,
```c
	chan(int)[100] kbd;
```

define um canal assíncrono com capacidade para
100 mensagens inteiras.
A especificação de capacidade não faz parte da informação de tipo
do canal; ela é um atributo de uma
variável de canal, aplicado quando a variável é alocada.
Se a variável não é alocada, por exemplo, se recebe
por atribuição um canal previamente alocado, ela herda o tipo desse canal
independentemente do tipo de sua própria declaração.
Essa distinção permite que uma variável de canal
referencie instanciações síncronas ou assíncronas
de um canal.
O compilador aceita uma especificação de capacidade em qualquer declaração de canal,
por exemplo, em um parâmetro formal ou no tipo
retornado por uma função, mas a única declaração que
importa é a que governa a última alocação do canal.

Podemos dar suporte a type-ahead em nosso
exemplo usando um canal assíncrono entre
os processos do teclado e o executivo.  Precisamos apenas
alterar a declaração do canal do teclado na função main; as
operações de envio e recepção e a declaração do
parâmetro de canal do teclado no processo escravo do teclado permanecem iguais.
Dar suporte a type-ahead pode se justificar,
mas não é óbvio que mouse-ahead seja igualmente desejável.


## Tarefas (Tasks)

Além dos processos, o Alef oferece um
thread de execução escalonado de forma síncrona, chamado
*tarefa* (task).
Todo processo Alef consiste em uma ou mais tarefas;
no caso trivial, um processo tem uma única
tarefa, que é sempre selecionada para execução.
As tarefas do Alef são co-rotinas:
quando uma tem o controle, as outras tarefas
do processo permanecem bloqueadas até que a
tarefa selecionada abra mão do controle
recebendo ou enviando em um canal,
bloqueando em um QLock (descrito adiante),
terminando a execução
ou iniciando outra tarefa.
Quando nenhuma tarefa de um processo está pronta, o
tempo de execução do Alef bloqueia até que um evento externo
torne uma ou mais tarefas executáveis.
Quando uma tarefa executa uma chamada de sistema que bloqueia ou demora
muito, as outras tarefas do processo
ficam impedidas de executar.
Em geral, quando um thread de
execução pode bloquear indefinidamente em uma chamada de sistema,
provavelmente deve ser implementado como
um processo Alef.

Um algoritmo muitas vezes pode ser implementado
com tarefas ou com processos.
Ambos são ideais para encapsular um cálculo, mas quando
a execução paralela e as considerações de bloqueio
são irrelevantes, em geral as tarefas são preferíveis.
As tarefas são baratas de criar e escalonar;
os processos são mais apropriados
para cálculos longos, nos quais o custo de inicialização
pode ser amortizado.
O mecanismo de escalonamento de tarefas fornece sincronização
implícita entre threads de execução que não pode
ser garantida com escalonamento preemptivo.
Por fim, tarefas do mesmo processo sempre compartilham
um espaço de endereçamento comum; processos podem ou não compartilhar memória.

A sintaxe de criação de tarefas é idêntica à de
criação de processos, exceto que a palavra-chave
`proc`
é substituída pela palavra-chave
`task`.
Quando uma tarefa é iniciada, o controle sempre passa para
a nova tarefa, que executa até
abrir mão do controle.
Uma tarefa termina retornando de sua função de entrada
ou chamando
`terminate`.
Quando uma tarefa termina, outra tarefa executável do processo
é selecionada para execução; se nenhuma está pronta,
o tempo de execução do Alef bloqueia até que uma tarefa se torne executável.
Quando a última tarefa de um processo chama
`terminate`,
o próprio processo termina.
Quando uma tarefa termina, sua pilha é recuperada, mas os demais
recursos mantidos por ela, como memória dinâmica, locks
ou arquivos abertos, não são recuperados.
Se uma tarefa chama
`exits`,
o processo e todas as suas tarefas terminam.  Nesse caso, todos os
recursos mantidos, incluindo o espaço de pilha das tarefas, não são recuperados
e permanecem indisponíveis para outros processos.

Em nosso exemplo, podemos usar tarefas para particionar o
processamento no processo executivo.
Uma tarefa processa as entradas do teclado, outra trata as entradas do mouse
e o thread principal, a tarefa implícita herdada na inicialização do programa,
bloqueia no canal de término.
O processo executivo passa a ser:
```c
void
kbdtask(chan(int) kbdc)
{
	int r;

	for(;;) {
		r = <-kbdc;
		/* processa a entrada do teclado */
	}
}
```

```c
void
mousetask(chan(Mevent) mc)
{
	Mevent m;

	for(;;) {
		m = <-mc;
		/* processa a entrada do mouse */
	}
}
```

```c
void
main(void)
{
	chan(int)[100] kbd;
	chan(int) term;
	chan(Mevent) mouse;
```

```c
	alloc kbd, mouse, term;
	proc kbdproc(kbd, term), mouseproc(mouse, term);
	task kbdtask(kbd), mousetask(mouse);
```

```c
	<-term;		/* o thread principal bloqueia aqui */
	postnote(PNPROC, mousepid, "kill");
	postnote(PNPROC, kbdpid, "kill");
	exits(nil);
}
```

Depois de iniciar os processos escravos do teclado e do mouse,
o executivo passa o controle à tarefa de entrada do teclado.
Essa tarefa recebe no canal do teclado; se
há dados, eles são processados; se não, a tarefa
bloqueia e o controle volta à tarefa principal.  Esta
inicia a tarefa do mouse, que recebe no
canal do processo escravo do mouse.  Quando esse canal está vazio,
o controle passa para a tarefa do teclado,
se houver uma mensagem no canal do teclado, ou volta para
a tarefa principal, que bloqueia imediatamente no canal de
término.  Nesse ponto, as três tarefas do
processo estão suspensas e continuam assim até que
haja dados disponíveis em um ou mais dos canais.
Uma tarefa associada a um canal pronto é selecionada para execução
e executa até abrir mão do controle.
Na prática, usamos o escalonador do tempo de execução do Alef para simular
o funcionamento do comando
`alt`.
As tarefas do teclado e do mouse são terminadas implicitamente quando
a tarefa principal chama
`exits`.
As tarefas não precisam ser terminadas explicitamente.  Elas não mantêm
nenhum recurso além da memória ocupada por suas pilhas
e, como não há outros processos ativos, não há
demanda por essa memória, que será liberada pelo
sistema quando este processo terminar.
Note que os processos escravos do teclado e do mouse
não precisam de nenhuma modificação; os canais os isolam das mudanças
estruturais no processo executivo.

## Servidores de Recursos

A interface de muitos serviços do sistema não
se encaixa bem no modelo de computação multi-thread
do Alef.
Já usamos um processo
para converter uma chamada de sistema bloqueante em uma operação
de canal.  Podemos aplicar essa estratégia a
quase qualquer recurso do sistema implementando um servidor para o recurso
em um processo que se comunica com os clientes por canais.
Assim, além de multiplexar o recurso entre vários
clientes, podemos implementar a interface do cliente com o recurso
inteiramente em termos de operações de canal.

Considere o caso dos alarmes em um processo com várias tarefas.
Como o sistema fornece apenas um alarme por processo,
duas tarefas não podem definir alarmes
simultaneamente.  Além disso, quando um alarme expira,
é difícil garantir que a tarefa correta seja
selecionada para execução, pois isso exige
a cooperação da tarefa em execução.
Por fim, ao contrário das chamadas de sistema, que retornam uma indicação
de erro quando interrompidas, a maioria das funções do tempo de execução do Alef,
incluindo as operações de envio e recepção em canais,
absorve sinais, de modo que é improvável que a aplicação veja o alarme.
Podemos resolver esses
problemas implementando um servidor de alarmes para administrar
os alarmes.

Um servidor de alarmes é um processo que aceita pedidos de alarme em um canal
comum e responde aos clientes em um canal privado
quando o intervalo do alarme expira.
Os canais do Alef transportam qualquer tipo do Alef e, como
um canal é um tipo, podemos
enviar a identidade do canal de retorno em um canal existente.
Um cliente envia ao servidor de alarmes uma mensagem contendo
o número de milissegundos até o alarme
e um canal de retorno alocado.  Como uma mensagem de canal
deve ser singular, usamos uma tupla para agrupar os valores.
O servidor de alarmes envia um valor inteiro no canal de retorno
quando o alarme expira.  Note que o servidor de alarmes
não gera de fato alarmes do sistema operacional que interrompem
seus clientes; em vez disso, usa mensagens de canal para simular a
expiração de um alarme.

O servidor de alarmes deve contar simultaneamente a contagem regressiva dos alarmes pendentes
e atender novos pedidos em seu canal de entrada.
Como não pode contar alarmes enquanto está bloqueado em uma operação de recepção, ele só deve
tentar receber no canal de entrada quando
sabe que a operação não vai bloquear.

O operador unário
`?`
é um predicado que retorna o
estado do canal fornecido como operando.
Quando o operador precede o canal, ele é chamado de operador
*can-receive*
(pode receber) e vale 1
se há uma mensagem disponível no canal.
A forma pós-fixa do operador, chamada
*can-send*
(pode enviar),
vale 1 quando é
possível enviar no canal sem bloquear.
Como a verificação do estado do canal e a operação subsequente de envio ou
recepção no canal não são atômicas, os
operadores can-send e can-receive só são confiáveis
quando não há oportunidade de transferência de
controle entre a execução do predicado e
a operação no canal.
Por exemplo, embora pareça correto, o trecho de código
```c
	if(?ch)
		a = <-ch;
```

só funciona quando há um único receptor no canal
ou quando o canal conecta tarefas do mesmo
processo; é inadequado quando mais de um processo tenta
receber em um canal,
porque a execução pode ser preemptada entre o teste e
a operação de recepção.
No nosso caso isso não é problema, porque o servidor de alarmes é
o único processo que tenta receber em seu canal de entrada.
No entanto, ilustramos a solução com uma técnica geral
que acomoda vários receptores.
Conseguimos isso usando um comando
`alt`
e um canal assíncrono que está
sempre cheio para garantir que uma operação de recepção terá sucesso.
No trecho de código
```c
	chan(int)[1] dummy;

	alloc dummy;
	dummy <-= 1;		/* enche o canal */
	while(?ch)
		alt {
		case a = <-ch:
			/* processa a mensagem */
			break 2;  /* sai do laço while */
		case <-dummy:
			dummy <-= 1;	/* reenche o canal */
			break;
		}
```

o comando
`alt`
nunca bloqueia; se não há nada disponível
no canal de entrada chamado
`ch`,
o case associado ao canal sempre cheio é selecionado,
o canal é reenchido
e o laço se repete.  Eventualmente, ou o predicado can-receive vale
zero ou aparecem dados no canal.  No segundo caso,
a mensagem é recebida no primeiro case do comando
`alt`
e a forma especial do comando
`break`
termina o laço
`while`,
saindo de dois níveis de controle aninhado.
Note que o canal sempre cheio
deve ser assíncrono; caso contrário, o thread
bloqueia no primeiro envio no canal e nunca mais acorda.

Esse truque permite que o servidor de alarmes
consulte seu canal de entrada em busca de novos alarmes enquanto
faz a contagem regressiva dos alarmes existentes.
O servidor de alarmes fica assim:
```c
void
alarmproc(chan(tuple(int, chan(int))) alrmch)
{
	uint t;
	int a, dt;
	chan(int)[1] dummy;
	chan(int) reply;

	alarmpid = getpid();
	alloc dummy;
	dummy <-= 1;
	alist = nil;
	t = msec();
```

```c
	for(;;) {
		if(alist == nil) {
			/* nenhum alarme - obtém o pedido do cliente */
			(a, reply) = <-alrmch;
			addalarm(alist, a, reply);
			t = msec();
		} else while(?alrmch) {
			alt {
			case (a, reply) = <-alrmch:
				addalarm(alist, a, reply);
				break 2;
			case <-dummy:
				dummy <-= 1;
				break;
			}
		}
		sleep(1);		/* dorme 1ms */
		dt = msec()-t;
		t += dt;
```

```c
		for(each alarm in alist) {
			if(alarm.msec <= dt) {
				/* envia o alarme ao cliente */
				alarm.ch <-= 1;
				deletealarm(alarm);
			} else
				alarm.msec -= dt;
		}
	}
}
```

O servidor de alarmes mantém uma lista de alarmes pendentes.
Quando a lista está vazia, o servidor bloqueia no canal de entrada
até chegar um pedido; caso contrário,
testa o canal antes de tentar receber.
Quando há alarmes pendentes, o servidor acorda
aproximadamente a cada milissegundo,
chama a função
`msec`
para obter o tempo atual em milissegundos e
decrementa a contagem de cada
alarme da lista.  Quando uma contagem chega a zero, o servidor envia
um inteiro no canal privado ao cliente
e remove o alarme da lista.
A implementação completa é mais complicada,
envolvendo o retorno do relógio ao zero (clock wrap-around) e outros detalhes
irrelevantes aqui, mas a estrutura do algoritmo é
comum aos servidores que multiplexam um recurso
entre vários clientes.

Com um servidor de alarmes podemos modificar nosso programa
para tratar eventos de "duplo clique"; por exemplo, um duplo
clique em um botão do mouse.  Quando a
tarefa do mouse no processo executivo
recebe uma entrada, ela define um alarme de, digamos, 500
milissegundos e usa um comando
`alt`
para receber uma mensagem no canal do alarme ou
no canal de entrada normal.  Se o alarme
ocorre antes de uma entrada, o evento original é
interpretado como clique simples; se o evento de mouse correto ocorre
antes de o alarme expirar, a entrada é processada
como duplo clique.

O laço de recepção na tarefa do mouse é modificado assim:
```c
void
mousetask(chan(Mevent) mc, chan(tuple(int, chan(int))) alarm)
{
	Mevent m, lastm;
	chan(int) dummy, ch;

	alloc dummy;
	ch = dummy;
	for(;;) {
		alt {
		case m = <-mc:
			if((m.buttons&0x07) == 0)
				break;
			if(ch == dummy) {
				/* nenhum alarme pendente */
				alloc ch;
				alarm <-= (500, ch);
				lastm = m;
			} else {
				task consumealarm(ch);
				ch = dummy;
				if(lastm.buttons == m.buttons
				&& eqpt(lastm.Point, m.Point))
					doubleclick(m);
				else
					singleclick(m);
			}
			break;
		case <-ch:	/* alarme expirou */
			unalloc ch;
			ch = dummy;
			singleclick(lastm);
			break;
		}
	}
}
```

```c
void
consumealarm(chan(int) ch)
{
	<-ch;
	unalloc ch;
}
```


Substituímos a operação de recepção por um comando
`alt`
que recebe no canal do processo escravo do mouse
e em outro canal
referenciado pela variável chamada
`ch`.
Essa variável ou se refere a um canal de retorno do
servidor de alarmes ou a um canal fictício que está sempre vazio.
Quando há um alarme pendente,
`ch`
se refere ao canal de retorno do servidor de alarmes,
os dois cases do
`alt`
estão ativos e se recebe ou uma mensagem de evento de mouse ou um
inteiro indicando o esgotamento do alarme.
Quando não há alarme pendente,
`ch`
se refere ao canal fictício,
o segundo case do
`alt`
nunca é selecionado
e apenas eventos de mouse são recebidos.
Começamos esperando por um evento de mouse.
Quando ocorre um clique de botão, nós o guardamos,
alocamos um novo canal, enviamos ao servidor de alarmes uma tupla contendo
esse canal e o intervalo do alarme
e fazemos
`ch`
se referir ao novo canal.
Quando o
`alt`
se repete, podemos receber ou um evento de mouse
ou a expiração do alarme.
Se um alarme ocorre, desalocamos o canal de retorno,
processamos o último evento de mouse como clique simples
e atribuímos o canal sempre vazio a
`ch`,
desativando assim o segundo case do comando
`alt`.
Quando um clique de botão ocorre antes de o alarme expirar,
verificamos a posição do mouse e o estado dos botões para determinar
se é um duplo clique ou um clique simples e depois
atribuímos o canal fictício a
`ch`
para desativar o segundo case do comando
`alt`.
Nesse ponto precisamos decidir o que fazer
com o alarme pendente no servidor de
alarmes.  Poderíamos enviar uma mensagem ao servidor cancelando o
alarme, mas essa estratégia é delicada e complica
o servidor de alarmes.
Em vez disso, podemos deixar o alarme expirar e
descartar a mensagem de alarme antes de desalocar o canal.  Escolhemos o
segundo modelo e usamos
uma nova tarefa,
`consumealarm`,
para colher o alarme desnecessário.
Note que essa
estratégia só é apropriada quando o intervalo do alarme é
aproximadamente igual à taxa de eventos.  Por exemplo,
se os eventos ocorressem milhares de vezes por segundo
e o intervalo do alarme fosse da ordem de segundos,
esperaríamos gerar continuamente milhares de tarefas consumidoras
durante a operação normal.  Poderíamos adicionar alarmes para eventos
de teclado fazendo modificações semelhantes na tarefa do teclado.

O processo executivo deve alocar o canal de entrada do servidor de alarmes,
iniciar e terminar o processo do servidor de alarmes e passar o canal de alarme
à tarefa do mouse.  Ele fica assim:
```c
void
main(void)
{
	chan(int)[100] kbd;
	chan(int) term;
	chan(Mevent) mouse;
	chan(tuple(int, chan(int))) alarm;
```

```c
	alloc kbd, mouse, term, alarm;
	proc kbdproc(kbd, term), mouseproc(mouse, term),
		alarmproc(alarm);
	task kbdtask(kbd), mousetask(mouse, alarm);
```

```c
	<-term;		/* o thread principal bloqueia aqui */
	postnote(PNPROC, mousepid, "kill");
	postnote(PNPROC, kbdpid, "kill");
	postnote(PNPROC, alarmpid, "kill");
	exits(nil);
}
```

Este exemplo
ilustra vários pontos.  Primeiro, um canal sempre vazio
permite desativar seletivamente
um case de um comando
`alt`.
Segundo, um canal sempre cheio nos permite
garantir que uma operação de canal não vai bloquear.
Terceiro, a capacidade de enviar um canal em outro canal nos permite
implementar um servidor que aceita pedidos
em um canal comum e se comunica
com cada cliente em um canal privado.
Por fim, como as tarefas são baratas,
muitas vezes é melhor usar uma tarefa para consumir uma mensagem
indesejada do que cancelar a mensagem.

## Tópicos Diversos sobre Canais

Os canais não são apenas um mecanismo para transferir
mensagens entre threads de execução, mas também
um tipo de dados fundamental da linguagem e,
como tal, podem ser manipulados como os outros tipos de dados,
sujeitos a certas restrições.  A restrição mais óbvia
é que os canais não podem ser inicializados em tempo de compilação
e devem ser alocados antes do uso.
Embora não possam ser operandos da maioria dos operadores aritméticos e de deslocamento
e só possam ser comparados quanto à igualdade ou desigualdade,
os canais podem ser operandos de muitos outros
operadores.  Alguns, como envio, recepção,
can-send e can-receive, se aplicam apenas a
canais.  Outros, como a atribuição e a comparação
de igualdade, aceitam operandos de canal, desde que
os dois operandos resultem no mesmo tipo.  Operadores
unários, como
`sizeof`,
indireção e endereço-de, também aceitam
um operando de canal.  Por fim, um array pode conter canais,
mas cada membro
deve ser alocado individualmente.
Por exemplo,
```c
	chan(int)[100] ch[2];

	alloc ch[0], ch[1];
```

declara e aloca dois canais assíncronos.

Quase qualquer tipo de dado pode ser enviado ou recebido em um
canal.  As mensagens são enviadas por valor, portanto é
caro enviar uma estrutura de dados grande;
por eficiência, o endereço de uma estrutura de dados pode
ser enviado, mas isso introduz uma
dependência do modelo de memória compartilhada.
Somente arrays e funções não podem ser enviados em
canais.  Naturalmente, o endereço de
um array ou de uma função pode ser enviado
e um array pode ser encapsulado em um agregado
para transporte.

## Tipos Abstratos de Dados

Um tipo abstrato de dados (adt)
é um tipo complexo semelhante a uma classe do C++.
Ele define o armazenamento de seus membros de dados e as operações, chamadas
métodos, que podem ser executadas sobre eles.
Os membros de dados só podem ser acessados
por métodos do próprio tipo, a menos que
sejam exportados explicitamente.  Os métodos são conhecidos globalmente,
a menos que sejam restritos explicitamente à invocação interna.
Note que o escopo padrão dos membros de dados
é o oposto do escopo dos métodos.

Um tipo abstrato de dados é declarado com uma sintaxe estendida
de declaração de tipo complexo.
A palavra-chave
`adt`
substitui a palavra-chave
`aggr`
ou
`union`;
ela é seguida pelo nome do tipo,
por uma lista de seus membros e pelos protótipos
das funções que implementam os métodos do tipo.
Os membros de dados e os protótipos de função podem
ser especificados em qualquer ordem, mas por convenção os
protótipos vêm depois das declarações de todos os membros de dados.
Um tipo abstrato de dados não pode ter um membro de dados e
um método com o mesmo nome.
Os tipos abstratos de
dados compartilham a maior parte da semântica dos tipos complexos.
Por exemplo, você pode declarar um array de tipos abstratos de dados,
tomar o endereço de um, atribuí-lo a uma variável do mesmo tipo, referenciá-lo
indiretamente ou passá-lo a uma função.

Em nossos exemplos, os detalhes da interface dos dispositivos de mouse e teclado
ficam isolados nos processos escravos.   Podemos
implementar os tipos abstratos de dados
`Mouse`
e
`Keyboard`
para formalizar e restringir
a interface.
Normalmente as funções que implementam os métodos
de um tipo abstrato de dados ficam em um único
arquivo-fonte; por brevidade,
reunimos os tipos abstratos
`Mouse`
e
`Keyboard`
com o código chamador.
As declarações dos tipos abstratos de dados
`Mevent`,
`Mouse`
e
`Keyboard`
são:
```c
adt Mevent {
	Point;
	int	buttons;

	int	fill(*Mevent, byte*, int);
};
```

```c
adt Mouse {
		Mevent;
	extern	chan(Mevent) 	ch;
		chan(int)	term;
		int		fd;
		int		pid;

		Mouse*		init(byte*, chan(int));
		void		close(*Mouse);
	intern	void		mproc(*Mouse);
};
```

```c
adt Keyboard {
	extern	chan(int)[100]	ch;
		chan(int)	term;
		int		kbdfd;
		int		ctlfd;
		int		pid;

		Keyboard*	init(byte*, chan(int));
		void		close(*Keyboard);
		int		ctl(*Keyboard, byte*);
	intern	void		kproc(*Keyboard);
};
```


O tipo abstrato de dados
`Mouse`
declara todos os dados e métodos
relativos ao dispositivo de mouse.
Ele fornece métodos para inicializar e fechar um mouse
e para iniciar o processo escravo do mouse, e contém
um tipo abstrato
`Mevent`
sem nome, que fornece um método para decodificar um buffer
de dados brutos do mouse.
O tipo abstrato de dados
`Keyboard`
oferece funcionalidade semelhante, com um
método de controle adicional para definir o modo do teclado.
Os métodos precedidos pela palavra-chave
`intern`
só podem ser invocados por outras funções
do tipo.
A palavra-chave
`extern`
permite o acesso a membros de dados por código externo ao tipo.
Restringimos o acesso às funções que iniciam
os processos escravos do mouse e do teclado
e exportamos os canais para que o
processo executivo possa receber neles.

Um método normalmente espera
o endereço de uma instanciação do tipo abstrato como primeiro parâmetro.
O Alef oferece uma sintaxe de declaração abreviada
que instrui o compilador a fornecer
automaticamente o
endereço da instância do tipo.
Um argumento implícito é indicado precedendo o nome do
tipo abstrato com um asterisco, como primeiro parâmetro formal
no protótipo do método.
Note que essa sintaxe difere da de
um ponteiro para o tipo abstrato, em que o asterisco segue
o nome do tipo.  Em nosso exemplo, todos os métodos, exceto
`init`,
esperam um parâmetro implícito.

As regras de promoção para membros sem nome de um tipo complexo
também se aplicam a membros sem nome de um tipo abstrato de dados.
Quando um tipo abstrato de dados é um membro sem nome de outro
tipo abstrato de dados,
as regras de promoção se aplicam tanto aos métodos quanto aos
membros de dados do membro interno.
Quando um método não é encontrado em um tipo abstrato,
o compilador procura em largura, entre seus membros sem nome de tipo abstrato de
dados, um método correspondente.
Essa estratégia de promoção
implementa uma forma de herança;
se o tipo abstrato externo fornece um método de determinado
nome, este tem precedência; se não, ele herda o método
de um membro.  Neste último
caso, o endereço do membro interno
é passado ao método como parâmetro implícito, mesmo quando o
método é invocado em relação ao tipo abstrato externo.  Por
exemplo, se o método
`fill`
é invocado em uma instanciação de um tipo abstrato
`Mouse`,
o endereço
do membro
`Mevent`
sem nome desse tipo é fornecido como primeiro argumento.

Um método
é uma função Alef com um nome
da forma
*nomedotipo`.`método*,
em que
*nomedotipo*
é o nome do tipo abstrato de dados.
Por exemplo, a definição formal da
função de inicialização do tipo abstrato de dados
`Mouse`
é
`Mouse.init`.
A implementação do tipo abstrato de dados
`Mouse`
fica assim:
```c
int
Mevent.fill(Mevent *m, byte *buf, int n)
{
	if(n < 10)
		return 0;
	/* decodifica 'buf' em 'm' */
	return 1;
}
```

```c
Mouse*
Mouse.init(byte *device, chan(int) term)
{
	Mouse *m;

	alloc m;
	m->fd = open(device, OREAD);
	if(m->fd < 0) {
		unalloc m;
		return nil;
	}
	alloc m->ch;
	m->term = term;
	proc m->mproc();
	return m;
}
```

```c
void
Mouse.close(Mouse *m)
{
	if(m->pid)
		postnote(PNPROC, m->pid, "kill");
}
```

```c
void
Mouse.mproc(Mouse *m)
{
	int n;
	byte buf[1024];

	m->pid = getpid();
	for(;;) {
		n = read(m->fd, buf, sizeof(buf));
		if(n < 0) {
			m->term <-= -1;
			continue;
		}
		if(m->fill(buf, n))
			m->ch <-= m->Mevent;
	}
}
```


Consolidamos a alocação de canais,
a inicialização do processo escravo e as operações de término
em um tipo abstrato de dados, em vez de espalhá-las
pelo processo executivo.
Quando o processo escravo é iniciado com o comando
```c
	proc m->mproc();
```

no método de inicialização, um ponteiro implícito
para o tipo abstrato de dados
`Mouse`
é passado como argumento.
O processo escravo se apoia nas regras de promoção para invocar o
método
`fill`
do tipo abstrato
`Mevent`
e para fornecer o endereço
do membro
`Mevent`
sem nome como primeiro argumento da função de decodificação.

A implementação do tipo abstrato de dados
`Keyboard`
é semelhante:
```c
Keyboard*
Keyboard.init(byte *device, chan(int) term)
{
	Keyboard *k;
	byte buf[128];

	alloc k;
	k->kbdfd = open(device, OREAD);
	if(k->kbdfd < 0) {
		unalloc k;
		return nil;
	}
```

```c
	sprint(buf, "%sctl", device);
	k->ctlfd = open(buf, OWRITE);
	if(k->ctlfd < 0) {
		unalloc k;
		close(k->kbdfd);
		return nil;
	}
```

```c
	alloc k->ch;
	k->term = term;
	k->ctl("rawon");
	proc k->kproc();
	return k;
}
```

```c
void
Keyboard.kproc(Keyboard *k)
{
	byte c;
	int n;

	k->pid = getpid();
	for(;;) {
		n = read(k->kbdfd, &c, 1);
		if(n <= 0 || c == EOF) {
			k->term <-= -1;
			continue;
		}
		n = processinput(c);
		if(n)
			k->ch <-= n;
	}
}
```

```c
void
Keyboard.close(Keyboard *k)
{
	if(k->pid)
		postnote(PNPROC, k->pid, "kill");
}
int
Keyboard.ctl(Keyboard *k, byte *msg)
{
	return write(k->ctlfd, msg, strlen(msg));
}
```

Um membro de um tipo abstrato de dados é referenciado em relação a uma
variável que contém uma instanciação
do tipo.
A variável pode ser o próprio tipo
ou um ponteiro para o tipo, com qualquer número de
níveis de indireção.
O nome da variável é qualificado com o nome de
um membro de dados ou de um método do tipo,
usando a mesma sintaxe empregada para selecionar
membros de outros tipos complexos; os operadores
`.`
e
`->`
funcionam como esperado.
O nome de um método é seguido por uma lista de
argumentos entre parênteses, por exemplo,
```c
	Keyboard k, *kp;

	k.ctl("rawon");
	kp->ctl("rawon");
```

invoca o método
`ctl`
do tipo abstrato de dados
`Keyboard`
de duas maneiras equivalentes.
O protótipo do método
`ctl`
especifica um primeiro parâmetro implícito,
portanto o compilador Alef fornece o
endereço da variável como primeiro argumento;
no primeiro caso,
`&k`;
no segundo,
`kp`.

Às vezes queremos invocar um método
quando não temos uma instância do tipo.
Isso costuma ocorrer quando o tipo abstrato fornece um método
de inicialização que retorna um ponteiro para o tipo inicializado.
O Alef oferece um mecanismo para referenciar um método
sem uma instanciação do tipo, com a sintaxe
*`.`nomedotipo`.`método*.
Por exemplo, a função de inicialização do
tipo de dados
`Mouse`
é invocada por
`.Mouse.init(*args`)`.
Se um método que espera um parâmetro implícito é invocado dessa
maneira,
`nil`
é fornecido como primeiro argumento.
Uma referência a método desse tipo equivale a invocar o método
usando um endereço-base
`nil`,
por exemplo,
`((Mouse*)nil)->`
`init(*args`)`.

Todas as informações de estado relativas a um tipo abstrato de dados
devem ser armazenadas em membros de dados do tipo, e não em
variáveis globais.
Os métodos do tipo podem então ser expressos inteiramente em termos
da instanciação do tipo fornecida como argumento,
o que permite o processamento independente de várias instâncias
do tipo.

Como os tipos abstratos de dados
`Mouse`
e
`Keyboard`
escondem os detalhes da
inicialização, o processo executivo
fica simplificado:
```c
void
main(void)
{
	Mouse *m;
	Keyboard *k;
	chan(tuple(int, chan(int))) alarm;
	chan(int) term;

	alloc term, alarm;
```

```c
	m = .Mouse.init("/dev/mouse", term);
	if(m == nil)
		exits("mouse");
```

```c
	k = .Keyboard.init("/dev/cons", term);
	if(k == nil) {
		m->close();
		exits("keyboard");
	}
```

```c
	proc alarmproc(alarm);
	task kbdtask(k->ch), mousetask(m->ch, alarm);
```

```c
	<-term;			/* o thread principal bloqueia aqui */
	k->close();
	m->close();
	postnote(PNPROC, alarmpid, "kill");
	exits(nil);
}
```

O servidor de alarmes também poderia ser implementado como um tipo
abstrato de dados usando uma abordagem semelhante.  Deixamos isso como
exercício para o leitor.

## Tratamento de Erros

O Alef oferece três mecanismos para detectar e
tratar erros.

O comando
`check`
testa uma asserção e
aborta o processo com uma mensagem de erro quando a asserção falha.
A palavra-chave é seguida por uma expressão lógica e
por uma string opcional, separada da expressão por uma vírgula.
Se a expressão vale zero,
uma mensagem contendo o nome do arquivo-fonte, o número da linha do comando
`check`,
o nome da função atual, a string opcional e
a última mensagem de erro do sistema é impressa na saída de erro padrão e o
processo termina.  Os outros processos não são afetados.
Quando a string opcional não é especificada, a
string "check" é usada no lugar.  Por exemplo,
```c
	n = write(-1, buf, len);
	check n == len, "write error";
```

imprime uma mensagem da forma
```c
"test.l:7:main() write error, errstr(file not open)
```

O tratador de erros é invocado indiretamente pela variável
global
`ALEFcheck`,
declarada da seguinte forma:
```c
	void (*ALEFcheck)(byte*, byte*);
```

Se a estratégia padrão de tratamento de erros for inadequada,
uma aplicação pode atribuir a essa variável o endereço de
seu próprio tratador de erros.  O primeiro parâmetro é a string
contendo o arquivo, o número da linha e o nome da função,
e o segundo é a string opcional fornecida no comando
`check`.
Um tratador de erros nunca deve retornar;
a maior parte do código, incluindo muitas funções de biblioteca,
supõe que a execução sequencial não pode ser retomada depois de uma
asserção falha.
Os comandos
`Check`
podem ser removidos do código de produção
invocando o compilador com a opção de linha de comando
`-c`.

O comando
`rescue`
define um bloco de código a ser executado por um comando
`raise`.  Um bloco rescue
normalmente contém código de recuperação de erros, mas
não há imposição formal desse uso.
Um bloco rescue nunca é acionado pela execução sequencial
a partir do comando que precede o bloco;
somente um comando
`raise`
ou
`goto`
pode causar sua execução.  Quando um bloco rescue
é acionado,
a execução
flui através do fim do bloco
`rescue`
para o comando seguinte.
Os blocos rescue são adequados para especificar
uma ação de recuperação perto do ponto onde um recurso
é obtido, em vez de replicar a recuperação nos pontos de erro
subsequentes.

Um nome opcional pode seguir a palavra-chave
`rescue`
ou
`raise`.
Quando um nome é especificado em um comando
`raise`,
o bloco rescue com esse nome é executado;
caso contrário, executa-se o
bloco rescue que precede imediatamente o comando
`raise`
no
código.
Os blocos rescue podem ser encadeados; um bloco
pode conter um comando
`raise`
que transfere o controle para outro bloco rescue.
Por fim, os nomes dos blocos rescue
são sintaticamente equivalentes a rótulos.
Seu escopo é a função que os contém, eles
compartilham o espaço de nomes com os rótulos
sem conflitar com nomes de variáveis, e
podem ser o destino de um comando
`goto`.
Um bloco rescue
só pode ser invocado dentro da função em que
foi definido.

Ilustramos o uso dos comandos
`rescue`
e
`raise`
com uma função que
procura em um diretório um arquivo que comece com
uma string especificada e retorna o nome do arquivo.
```c
byte*
findfile(byte *dirname, byte *string)
{
	int n, dirfd, fd;
	byte *buf, buf2[512];
	Dir d;

	n = strlen(string);
	buf = malloc(n);
	rescue {
		unalloc buf;
		return nil;
	}
```

```c
	dirfd = open(dirname, OREAD);
	if(dirfd < 0)
		raise;
	rescue closedir{
		close(dirfd);
		raise;
	}
```

```c
	while(dirread(dirfd, &d, sizeof(d)) == DIRLEN) {
		sprint(buf2, "%s/%s", dirname, d.name);
		fd = open(buf2, OREAD);
		if(fd < 0)
			continue;
		rescue {
			close(fd);
			continue;
		}
```

```c
		if(read(fd, buf, n) <= 0)
			raise;
		close(fd);
		if(strncmp(buf, string, n) == 0) {
			close(dirfd);
			unalloc buf;
			buf = malloc(strlen(d.name)+1);
			strcpy(buf, d.name);
			return buf;
		}
	}
	werrstr("no match");
	raise closedir;
	return nil;		/* necessário para enganar o compilador */
}
```

Note que cada comando
`raise`,
exceto o último, encadeia de volta
pelos blocos rescue, cada um dos quais
fecha um descritor de arquivo ou libera memória.  O último
comando
`raise`
invoca pelo nome o bloco
`rescue`
chamado
`closedir`,
porque o bloco rescue intermediário
fecha um descritor de arquivo que já não está aberto.
O comando return no fim da função
nunca é executado, mas é necessário para convencer o compilador
de que a função sempre retorna um valor.

## Execução Paralela

O comando
`par`
executa em paralelo os comandos de seu corpo
e une os threads de
execução no final.  Na prática,
`par`
cria (fork) e executa um processo para cada comando de seu alcance
e depois espera que todos os processos terminem
antes de prosseguir.
O comando
`par`
é útil quando
parte de um cálculo pode ser feita em
paralelo e o restante precisa ser de thread único.
Algoritmos desse tipo poderiam ser implementados com processos
e canais ou locks, mas as modestas necessidades de sincronização
são satisfeitas pela primitiva
`par`.

O comando
`par`:
```c
	par {
		statement 1;
		statement 2;
		   ...
		statement n;
	}
```

é um bloco contendo qualquer número de comandos.
Como chaves podem ser usadas para agrupar
comandos, cada comando pode
ser arbitrariamente complicado.
O fluxo de execução não é sequencial;
cada comando é executado de forma independente
e depois o controle passa para o fim do
bloco
`par`.
Além disso, a ordem de execução é indefinida.
A semântica de
`par`
garante que o código que segue o corpo do bloco
`par`
não seja executado até que todos os comandos do bloco
tenham terminado a execução.

Todos os ramos de um comando
`par`
compartilham as variáveis automáticas
e os parâmetros da função que contém o
comando.
Se um comando
`par`
chama uma função, a expansão da pilha
é exclusiva desse comando e inacessível
aos outros comandos.
Quando o
`par`
termina, qualquer crescimento de pilha por comando é
recuperado e o único thread de execução continua no
contexto da função atual.

A primitiva
`par`
é ideal para implementar um algoritmo de leitura antecipada
(read-ahead).  Considere um programa que exibe o conteúdo
de um arquivo contendo blocos de dados de imagem comprimidos.
Ele executa duas tarefas de uso intensivo de processamento:
descomprimir os dados na entrada e exibir
uma imagem grande e potencialmente complexa.  Supondo que
os blocos sejam acessados sequencialmente, podemos reduzir
o tempo de atualização da tela em um multiprocessador
sobrepondo as duas operações.
O código Alef a seguir esboça o algoritmo:
```c
void
main(int, byte **argv)
{
	byte *active, *passive;
	int fd, n;

	fd = open(argv[1], OREAD);
	check fd >= 0, "open error";
```

```c
	active = malloc(BUFSIZE);
	passive = malloc(BUFSIZE);
```

```c
	n = decode(fd, active, BUFSIZE);   /* primeiro bloco */
	check n > 0, "read error";
	while(active != nil) {
		par {
			display(active, BUFSIZE);

			if(decode(fd, passive, BUFSIZE) <= 0)
				passive = nil;
		}
		(active, passive) = (passive, active);
		waitforinput();
	}
}
```

A função chamada
`decode`
lê, valida e descomprime os dados de entrada no
buffer fornecido como segundo argumento.
A função
`display`
exibe um buffer de dados descomprimidos e
`waitforinput`
solicita entrada do usuário.  Depois de
preencher o primeiro buffer com dados, as chamadas a
`display`
e
`decode`
executam em paralelo.  A troca de buffers que segue o
comando
`par`
só é executada quando as duas operações
terminam.

## Alocadores

A primitiva
`alloc`
e a função de biblioteca
`malloc`
alocam memória dinamicamente.
`Alloc`
aceita como operando uma lista de ponteiros; cada
ponteiro recebe o endereço de uma área com o
tamanho do objeto referenciado pelo ponteiro.
`Malloc`
retorna um ponteiro para uma área de memória de pelo menos o mesmo
tamanho que o número de bytes especificado em seu único argumento.
Ambas zeram a memória alocada e
sempre produzem um endereço válido; se uma
alocação não pode ser satisfeita, o processo
aborta com uma mensagem de
`check`
descrevendo os sintomas.

Os canais só podem ser alocados com o comando
`alloc`;
ele aloca o espaço necessário
e inicializa o canal para uso posterior.
`Alloc`
não aloca apenas canais e tipos de dados complexos,
mas também tipos básicos:
```c
typedef	byte*	Ptrs[5];

	byte **p;
	int *ip;
	Ptrs *c;

	alloc p, ip, c;
	alloc *c[0], *c[1], *c[2], *c[3], *c[4];
```

aloca um byte, um inteiro, cinco ponteiros e cinco campos de um byte
e atribui os endereços alocados às variáveis
`p`,
`ip`,
`c`
e aos cinco elementos de
`c`,
respectivamente.
`Alloc`
não aloca além do primeiro nível quando
os ponteiros têm mais de um nível de indireção;
aqui precisamos alocar explicitamente cada membro de
`c`
depois de alocar o próprio
`c`.
Os operandos de
`alloc`
são avaliados da esquerda para a direita,
portanto o comando:
```c
	alloc c, *c[0], *c[1], *c[2], *c[3], *c[4];
```

é legal porque a variável chamada
`c`
é garantidamente alocada antes de seus membros.

`Unalloc`
libera um bloco de memória alocada dinamicamente; o
bloco pode ter sido alocado com
`alloc`
ou
`malloc`.
Quando seu argumento é um canal,
`unalloc`
espera que as operações de canal pendentes terminem
antes de liberar o canal e seus buffers; todos os outros tipos
de argumento fazem
`unalloc`
operar de forma idêntica a
`free`.

## Iteradores

O operador iterador do Alef,
`::`,
executa repetidamente o comando que o contém
usando um contador incremental implícito.
A cada iteração, a expressão do iterador é substituída pelo
valor do contador.
Os operandos do comando iterador são
expressões que produzem valores que definem o intervalo da iteração.
As expressões são avaliadas uma única vez; o operando à esquerda
especifica o valor inicial e o operando à direita o valor
final.
O comando é executado com o contador
assumindo sucessivamente valores do valor inicial até um a menos que o
valor final.  Quando o contador é igual ao valor final,
a iteração cessa.
Se o valor final é menor que o valor inicial,
o comando não é executado.

Os iteradores fornecem um atalho útil ao processar arrays,
mas é preciso ter cuidado para limitar o intervalo da iteração.
Por exemplo, poderíamos especificar nosso exemplo anterior como
```c
	alloc c, *c[0::5];
```

mas isso produziria resultados inesperados; como a iteração é sobre
o comando inteiro, a variável
`c`
é realocada a cada membro alocado.
Uma implementação correta alocaria
`c`
em um comando separado.
Um iterador é aceito onde quer que se espere uma expressão.
Por exemplo, o programa
```c
	int i, a[10];

	a[i=0::10] = i;
	print("%d ", a[0::10]);
```

imprime a string "`0 1 2 3 4 5 6 7 8 9`".
O
elegantemente obscuro
```c
	typedef float Matrix[4][4];
	void mul(Matrix r, Matrix a, Matrix b){
		int i, j, k;

		r[0::4][0::4] = 0;
		r[i=0::4][j=0::4] += a[i][k=0::4]*b[k][j];
	}
```

multiplica duas matrizes 4x4.
Quando um comando contém mais de
um iterador, a ordem de sua avaliação é indefinida.
No entanto, quando o resultado de um iterador é atribuído a uma
variável, a atribuição é realizada antes de o comando ser
executado e a variável pode ser referenciada sem preocupação
com a ordem de avaliação.
No exemplo da matriz, é garantido que a atribuição do iterador à variável
`k`
ocorra antes de os operandos da multiplicação serem
avaliados.

## QLocks e Locks

O tipo abstrato de dados
`QLock`
implementa exclusão mútua
bloqueante.
`QLock.lock`
obtém um lock livre ou bloqueia
o thread solicitante até que o lock
seja liberado.
`QLock.unlock`
libera um lock.  Quando mais de um thread
está bloqueado em um lock, a ordem de
atendimento quando o lock é liberado é indefinida;
atualmente usa-se um modelo último a entrar, primeiro a sair
(LIFO).
`QLock.canlock`
retorna zero se o lock está ocupado ou o obtém
e retorna um quando ele está disponível.
Os
`QLocks`
podem ser usados para sincronizar tarefas do mesmo processo; quando uma
tarefa bloqueia disputando um
`QLock`,
o controle passa para outra tarefa que esteja
pronta para executar, ou bloqueia no tempo de execução do Alef até que uma esteja pronta.

Quando um
`QLock`
é alocado com
`malloc`
ou
`alloc`,
seja sozinho ou como membro de
um tipo complexo, ele é inicializado corretamente e fica pronto para uso.
Um processo só pode desalocar um
`QLock`
quando sabe que nenhum outro processo
tentará usar o lock.
Um
`QLock`
nunca deve ser desalocado enquanto está ocupado:
a lista de threads bloqueados no
`QLock`
é perdida e eles nunca serão acordados.

Locks e canais dão suporte a dois modelos de computação
complementares e muitas vezes intercambiáveis.
Nenhum dos modelos de sincronização é inerentemente superior;
cada um tem pontos fortes e fracos que afetam sua
adequação a uma implementação específica.  O modelo de canais
é um pouco mais lento e maior, mas isola
o processamento e formaliza o fluxo de controle.
O modelo de locks é rápido e pequeno, mas pode espalhar
os detalhes de sincronização pelo programa.
Os algoritmos de troca de mensagens funcionam bem quando
as mensagens são pequenas e em geral são mais fáceis de depurar,
já que o código de sincronização do tempo de execução foi
exaustivamente exercitado.  No entanto, os locks também podem
oferecer suporte à depuração e semântica restrita,
principalmente se implementados como um tipo abstrato de dados
dentro de um tipo abstrato maior.  Nossos programas de exemplo
usam canais e processos escravos
para multiplexar a entrada de mouse e teclado para um processo
executivo.  Muitos programas desse estilo
também gerenciam uma tela.
Poderíamos projetar a lógica de atualização da tela
de forma semelhante, mas os dados de saída, talvez um bitmap,
podem ser grandes o bastante para tornar a troca de mensagens impraticável.
Em vez disso, poderíamos
implementar o código de atualização da tela como um
tipo abstrato de dados
`Display`
contendo um
`QLock`
para sincronizar os acessos ao dispositivo.
Nesse caso, o conceito de travar a tela durante
a atualização é natural, fácil de restringir e evita a
sobrecarga potencialmente grande da troca de mensagens.

O tipo abstrato
`QLock`
é implementado em termos
do tipo abstrato
`Lock`,
que fornece spin locks.
Os
`Locks`
raramente são necessários para a maioria das aplicações;
os
`QLocks`
bastam em todas as circunstâncias, exceto nas mais
especializadas.
`Lock.lock`
obtém um lock disponível ou fica em laço (spin) sobre um
lock ocupado até que ele seja liberado.
Quando vários processos disputam
um lock, o lock é concedido
a um deles, aleatoriamente, quando é liberado.
Um lock é liberado com
`Lock.unlock`;
o processo que libera um lock
não precisa ser o processo que o obteve.
`Lock.canlock`
retorna zero se o lock está ocupado ou
obtém o lock e retorna um se ele está disponível.
Os locks não podem ser usados para sincronizar
tarefas do mesmo processo; como uma tarefa não bloqueia enquanto
disputa um spin lock, o controle nunca pode
passar para outra tarefa.

## Blocos Protegidos (Guarded Blocks)

O compilador Alef fornece um
mecanismo sintático para travar uma seção crítica
de código.  Um
*bloco protegido* (guarded block)
permite que apenas um thread
execute seus comandos por vez.
Quando um thread entra no bloco, nenhum
outro thread pode entrar até que o primeiro
thread saia.  Nesse momento,
um thread que espera para executar o
bloco é escolhido aleatoriamente para obter o
bloco e começar a executar seus comandos.

Um bloco é protegido quando sua chave de abertura é
precedida por um ponto de exclamação:
```c
	<código sem proteção>
	!{
		<código no bloco protegido>
	}
	<código sem proteção>
```

Quando um ponto de exclamação precede a chave de abertura de uma função,
a função inteira é protegida.

A função de biblioteca do Plan 9 que lê
o relógio do sistema:
```c
intern int fd = -1;

int
time()
{
	int t;
	byte b[20];

	memset(b, 0, sizeof(b));
	if(fd < 0)
		fd = open("/dev/time", OREAD|OCEXEC);
	if(fd >= 0) {
		seek(fd, 0, 0);
		read(fd, b, sizeof(b));
	}
	t = atoi(b);
	return t;
}
```

abre o arquivo do relógio uma vez, lê a string ASCII
que contém o valor atual do relógio e a converte para
binário.  Como o arquivo é mantido aberto, a função deve
posicionar (seek) no início antes de cada leitura; esse acesso em duas etapas
introduz uma condição de corrida.
Se um processo é preemptado entre
o seek e o read, outro processo pode
executar o mesmo código, deixando o arquivo posicionado incorretamente.  Quando
o processo original retoma o controle, a leitura falha.
Podemos
combinar o
`seek`
e o
`read`
em uma operação atômica colocando-os em um bloco protegido:
```c
	if(fd >= 0) !{
		seek(fd, 0, 0);
		read(fd, b, sizeof(b));
	}
```

Quando um processo entra na seção crítica, os outros
processos bloqueiam após o comando
`if`
até que o processo original termine.
Há potencial para outra condição de corrida quando o relógio é aberto, mas é menos crítica;
o arquivo poderia ser aberto duas vezes, desperdiçando um descritor
de arquivo, mas produzindo resultados corretos.
Uma implementação da função sem condições de corrida protege
toda a manipulação de arquivos:
```c
	!{
		if(fd < 0)
			fd = open("/dev/time", OREAD|OCEXEC);
		if(fd >= 0) {
			seek(fd, 0, 0);
			read(fd, b, sizeof(b));
		}
	}
```

Os blocos protegidos e o comando
`par`
sincronizam implicitamente threads de execução.
Nos dois casos é preciso tomar cuidado para garantir que o fluxo de execução chegue
ao ponto de sincronização no fim do bloco.
O compilador limita a transferência de controle
ao escopo de um bloco protegido ou de um comando
`par`,
mas não consegue impor essa
restrição quando uma sub-rotina é chamada de dentro de um bloco.
Por exemplo, não é aconselhável chamar
`terminate`
de dentro de um bloco protegido; quando outro thread
do programa tenta executar o bloco, ele
bloqueia para sempre.

## O Parâmetro Formal `...`

O parâmetro formal
`...`
indica que a função espera um número variável de
argumentos.  A sintaxe aceita
`...`
em qualquer posição da lista de parâmetros, mas
`...`
consome todos os parâmetros seguintes, portanto só faz
sentido como último parâmetro formal.
Dentro da função,
`...`
é o nome de uma variável do tipo "ponteiro para void"
e pode ser usado em qualquer contexto apropriado a
esse tipo.
Normalmente
`...`
é usado como um endereço na pilha a partir do qual os argumentos
seguintes podem ser extraídos.  A arquitetura da pilha é
dependente da implementação; assim, embora o Alef ofereça a sintaxe
`...`
por conveniência, o código que a usa dessa forma
ainda precisa fazer suposições sobre a largura da pilha e as convenções
de passagem de argumentos.

Como
`...`
é um ponteiro, ele pode ser usado em aritmética de ponteiros, incluindo
indexação de arrays.  Por exemplo, uma função que calcula a média
de um número variável de argumentos inteiros
```c
int
avg(int n, ...)
{
	int i, tot;

	tot = 0;
	for(i = 0; i < n; i++)
		tot += ((int*)...)[i];
	return tot/n;
}
```

faz um cast de
`...`
para um ponteiro de inteiro e depois indexa
além dele para pegar cada argumento inteiro.

Mais comumente,
`...`
não é usado diretamente, mas passado como base de uma lista de argumentos de
comprimento variável à função de biblioteca
`doprint`
para formatação.  A função Alef
```c
byte	*argv0;

void
fatal(byte *fmt, ...)
{
	byte buf[1024], *p;

	p = doprint(buf, buf+sizeof(buf), fmt, ...);
	*p = 0;
	fprint(2, "%s: %s\n", argv0, buf);
	exits(buf);
}
```

imprime uma mensagem de erro fatal prefixada pelo nome do programa
e sai com uma condição de erro.

## O Comando Become

O comando
`become`
transfere o controle de uma de duas maneiras.
Se seu operando resulta em algo diferente de
uma função,
`become`
se comporta como um comando
`return`,
produzindo o resultado da avaliação.
Quando o operando é uma função que retorna exatamente
o mesmo tipo da função atual, a função
atual é substituída pela função operando
e o controle é transferido para o início
dessa função.  Há uma diferença crucial entre uma chamada de sub-rotina e
essa forma de invocação de função: a
primeira cria um novo contexto de sub-rotina
na pilha antes de transferir o controle;
a segunda substitui o contexto da função atual
pelo novo contexto e transfere o controle.
Quando uma função invoca a si mesma
ou quando várias funções se invocam por recursão mútua usando
`become`,
a computação executa em espaço constante.
Nessa forma, o comando
`become`
é útil para implementar programas em estilo
funcional.

Podemos usar o comando
`become`
para implementar uma máquina de estados finitos
que executa em espaço constante.  Suponha
que temos uma máquina de estados com quatro estados (A, B, C, D),
três entradas (1, 2, 3) e as seguintes transições:

| estado/entrada | 1 | 2 | 3 |
|---|---|---|---|
| A | A | B | C |
| B | B | A | B |
| C | A | B | D |
| D | D | D | D |

A máquina começa no estado A e continua
até chegar ao estado terminal, D.  À medida que passa
por cada estado, o nome do estado é impresso.  O programa
Alef a seguir implementa essa máquina de estados:
```c
void stateA(chan(int));
void stateB(chan(int));
void stateC(chan(int));

int readcpid;

void
readc(chan(int) c)
{
	int fd, fd2;
	byte ch;

	readcpid = getpid();
	fd = open("/dev/cons", OREAD);
	fd2 = open("/dev/consctl", OWRITE);
	check fd >= 0 && fd2 >= 0, "keyboard open";
	write(fd2, "rawon", 5);
	for(;;) {
		check read(fd, &ch, 1) == 1, "read error";
		c <-= ch;
	}
}
```

```c
void
stateA(chan(int) c)
{
	print("A");
	switch(<-c) {
	default:
	case '1':	become stateA(c);
	case '2':	become stateB(c);
	case '3':	become stateC(c);
	}
}
```

```c
void
stateB(chan(int) c)
{
	print("B");
	switch(<-c) {
	default:
	case '3':
	case '1':	become stateB(c);
	case '2':	become stateA(c);
	}
}
```

```c
void
stateC(chan(int) c)
{
	print("C");
	switch(<-c) {
	default:	become stateC(c);
	case '1':	become stateA(c);
	case '2':	become stateB(c);
	case '3':	print("\n");	/* estado terminal */
			break;
	}
	if(readcpid)
		postnote(PNPROC,readcpid, "kill");
	exits(nil);
}
```

```c
void
main(void)
{
	chan(int) c;

	alloc c;
	proc readc(c);
	stateA(c);
}
```

Naturalmente, poderíamos implementar este exemplo simples
com uma matriz de transições e um comando
`become`
recursivo, mas escolhemos esta
forma para enfatizar o fluxo de controle.

## Bibliotecas do Alef

A biblioteca de sistema do Alef,
`libA.a`,
corresponde à biblioteca C do Plan 9,
`libc.a`.
A maioria das funções Alef em
`libA.a`
é funcionalmente idêntica às suas
equivalentes na linguagem C.  Ocasionalmente,
os nomes de tipos complexos ou de seus membros
variam; o arquivo de cabeçalho Alef
`alef.h`
é o registro definitivo das interfaces e
dos nomes de agregados do sistema.
Bibliotecas Alef auxiliares fornecem correspondência de expressões regulares,
interfaces de rede e operações gráficas
semelhantes às das bibliotecas C correspondentes.
Em geral, as páginas de manual das funções da biblioteca
C descrevem com precisão o funcionamento de
suas equivalentes em Alef.

A biblioteca de E/S com buffer do Alef,
`libbio.a`,
é a única que difere substancialmente
da biblioteca C de mesmo nome.
Na implementação Alef, a
estrutura
`Biobuf`
é implementada como um tipo abstrato
de dados que oferece operações de E/S com buffer.
O arquivo de cabeçalho
`<bio.h>`
declara o tipo abstrato de dados
e seus métodos.
Com exceção da função C
`getd`,
que não tem equivalente em Alef, os métodos
Bio
do Alef são funcionalmente semelhantes às funções da biblioteca C.
Os nomes dos métodos diferem ligeiramente;
o
`B`
inicial da função da linguagem C é eliminado.
A maioria dos métodos
Bio
do Alef espera um parâmetro implícito,
portanto o primeiro argumento de cada função C não é necessário.
Por fim, ao contrário da versão C da biblioteca, o pacote Alef oferece suporte
à execução paralela.
Consulte a página de manual para mais detalhes.

## Recursos Diversos

Não existe pseudo-operação de compilador
`USED`
no Alef como existe nos compiladores C do Plan 9.  Parâmetros formais não referenciados
são indicados descartando-se o nome do parâmetro na definição da função.
Essa ação suprime o aviso "declared but not used"
emitido quando um programa é compilado com a opção
`-w`.
Por exemplo, a definição da função main
```c
void
main(int, byte**)
{
	...
}
```

pode ser usada em um programa que não processa a linha de comando.

Duas variáveis globais controlam a criação
de tarefas e processos Alef.  Elas contêm
valores padrão apropriados para
a maioria dos programas Alef, mas que podem ser substituídos
em aplicações incomuns.
A variável inteira
`ALEF_stack`
contém o número de bytes de espaço de pilha
alocados para cada tarefa ou processo Alef.
O valor padrão é 16.000 bytes.  Se
esse valor for pequeno ou grande demais, atribua a
`ALEF_stack`
o valor desejado antes de executar o comando
`task`
ou
`proc`
que cria o thread.

A variável
`ALEF_rflags`
contém uma máscara de bits que especifica os recursos
herdados por um processo Alef.  Os valores apropriados
para o Plan 9 estão descritos
na página de manual
*fork*(2).
Por padrão,
`ALEF_rflags`
contém o valor
`RFPROC|RFMEM|RFNOWAIT`,
especificando que os processos compartilham segmentos de dados
e que o novo processo não é filho do processo
original.
A versão do Alef para Unix da SGI usa os valores dados na página de manual
*sproc*(3).
Por padrão, as flags
`PR_SFDS|PR_SADDR`
especificam que os processos
compartilham segmentos de dados e descritores de arquivo.
Na implementação para Unix, os processos são sempre dissociados
uns dos outros;
atualmente não há como alterar esse comportamento.

A especificação de recursos padrão funciona bem em
programas Alef que têm interação mínima com o ambiente
externo.  No entanto, o comportamento padrão pode ser inadequado
quando o modelo de processos do Alef não se encaixa no do sistema.
Considere um programa Alef que emula a ação
de um shell: ele lê um comando, o executa em um processo filho
e espera seu término.
Se o comando é iniciado com o comando
`proc`,
a especificação de recursos padrão
é inadequada: os processos não devem compartilhar memória
e precisam manter uma relação de pai e filho.
O programa deve atribuir a
`ALEF_rflags`
o valor desejado, executar o comando
`proc`,
esperar o término do filho e depois restaurar
`ALEF_rflags`
ao estado padrão.
