# Entrada de objetos ELF no alef-ld

O linker aceita objetos relocáveis ELF64 x86-64 little-endian ao lado dos
objetos Alef Obj6, diretamente ou como membros de um arquivo `ar`. Os membros
de arquivos participam da extração por símbolo que já existe. O linker lê e
reloca esses objetos ele mesmo; não chama um linker do sistema.

Isso permite que um programa linke bibliotecas estáticas pré-construídas
pelo compilador do sistema — por exemplo, a `libtclstub8.6.a` de que uma
extensão Tcl precisa — sem reconstruí-las.

A entrada suportada inclui `SHT_PROGBITS` executável e de dados, `SHT_NOBITS`,
`.init_array`/`.fini_array` comuns, símbolos locais e globais, definições
fracas (*weak*) e visibilidade *hidden*/*protected*. O alinhamento de seção é
preservado até 4096 bytes, inclusive o alinhamento do texto depois dos
cabeçalhos ELF e do BSS depois dos dados inicializados. Seções somente
leitura continuam somente leitura.

As relocações x86-64 suportadas são `64`, `PC32`, `PLT32`, `GOTPCREL`,
`GOTPCRELX` e `REX_GOTPCRELX`. Carregamentos pela GOT e chamadas/saltos
indiretos usam uma entrada da GOT ou são relaxados quando o símbolo pode ser
ligado diretamente. Os *addends* ELF são preservados, inclusive deslocamentos
em instruções com operandos imediatos depois do deslocamento.

Isto não é compatibilidade irrestrita com ELF. Outras máquinas, entrada TLS,
seções COMDAT/de grupo, seções alocadas comprimidas ou *link-ordered*,
prioridades de construtores, exigências de pilha executável, símbolos
absolutos ou COMMON referenciados, referências fracas não resolvidas e
relocações não suportadas são recusados. Seções de depuração não são
importadas, e isto não acrescenta registro de tabelas de *unwind* em tempo de
execução. Os nomes são limitados pelo tamanho máximo de nome de símbolo do
Obj6. O alefc continua emitindo objetos relocáveis Obj6, não ELF `ET_REL`.

`make test-elf-input` compila fixtures com o compilador C do host e as linka
com o alefc. Confere objetos avulsos, arquivos, PIE, executáveis de endereço
fixo, bibliotecas compartilhadas carregadas por um processo compilado pelo
host, chamadas por PLT/GOT, construtores, dados somente leitura, ponteiros
inicializados e alinhamento de 64/4096 bytes. Faz parte da seleção de testes
do host amd64.
