# Capítulo 15. Limitações e fronteiras do projeto

Todo sistema de engenharia tem fronteiras, e conhecê-las faz parte de
entender o sistema. Este capítulo lista o que a toolchain deliberadamente não
faz e o que ela *ainda* não faz, componente por componente. Para cada item,
diz por que a limitação existe e, quando se sabe, o que seria preciso para
removê-la. O plano de trabalhos futuros fica na página de
[estado do projeto](../project-status.md).

Um princípio governa todos eles: **uma construção não suportada é recusada
com um diagnóstico, nunca compilada em código errado.** Uma limitação é,
portanto, algo que você verá como mensagem de erro, não algo que descobrirá
em tempo de execução.

## 15.1 Cobertura da linguagem

* **Concorrência precisa de um runtime.** `proc`, `task`, canais, `alt` e
  `par` de Alef são reduzidos sobre a `libalef`: threads POSIX no amd64
  hospedado, corrotinas no RISC-V e na família Z80. Um alvo sem runtime de
  concorrência (`amd64-bare`) recusa essas construções em tempo de
  compilação (`refuseconc()`), com um erro na linha da construção, porque
  não há onde executá-las.
* **Dialetos de C.** C89, C99 e C11 são aceitos, com as extensões GNU que
  código real usa. C23 (`nullptr`, `constexpr`, `[[atributos]]`) não é.
* **Atomics de C11** são implementados com semântica sequencialmente
  consistente para toda `memory_order`. Isso é sempre *correto* — uma ordem
  mais forte que a pedida —, mas abre mão do desempenho que ordens mais
  fracas permitem.

## 15.2 Front-end

* **Duas linguagens, um lexer.** Alef tem um único espaço de nomes para
  tipos e identificadores; C tem espaços separados. O modo C resolve nomes
  por uma tabela de símbolos com escopos (`symtab.c`); o modo Alef ainda
  depende de algumas heurísticas do lexer que olham os tokens seguintes
  (Seção 3.2). Elas são corretas para a linguagem tal como especificada, mas
  são a parte do front-end mais sensível a sintaxe nova.
* **Um gerador adormecido.** `pack.c` é o gerador original de código de
  serialização de canais. A redução atual de canais não usa o seu protocolo,
  então ele não é alcançado pelos testes; fica até que se decida reintegrar
  ou remover esse protocolo.

## 15.3 Geração de código e otimização

* **Um otimizador modesto.** Os back-ends baseados na IR rematerializam
  constantes, endereçam slots de pilha diretamente, fundem comparações com
  desvios, mantêm locais em registradores preservados no amd64 e reduzem
  `switch` densos a tabelas de saltos (Capítulo 4A). Só o amd64
  também faz *inlining* de funções pequenas, reaproveita subexpressões comuns
  e tem um passo de *peephole*, e sempre um bloco por vez: não há análise
  global de fluxo de dados nem um alocador de registradores de verdade.
  O projeto ordena o trabalho como *primeiro correção, depois otimização onde
  a medição justificar*.
* **A família Z80** usa um modelo de pilha/acumulador (Seção 7.2):
  argumentos na pilha, valores em `HL`. Argumentos em registradores,
  funções-folha sem quadro e aritmética de 8 bits direto em `A` deixariam o
  código mais denso.
* **O seletor RISC-V** recebeu menos otimização que o do amd64.
* **Cantos da ABI amd64.** Mais de oito parâmetros de ponto flutuante junto
  com conversões `uint64` → x87, agregados que contêm um `long double` de no
  máximo 16 bytes e o retorno de `_Complex long double` em `st0:st1` não
  são cobertos.

## 15.4 Assembler, linker e formatos

* **Rota de texto assembly.** O impressor `-S` do amd64 não tem instruções
  x87: uma função que usa `long double` compila pelo codificador direto, mas
  não para texto.
* **Sintaxe Zilog.** Faltam algumas grafias no assembler: `in f,(c)`,
  `out (c),0`, `$` como endereço corrente e `.rept`/`.org` com valor ainda
  desconhecido.
* **Link.** O amd64 produz executáveis estáticos e dinâmicos, PIE e objetos
  compartilhados. O RISC-V tem código independente de posição e PIE
  estático, mas não link dinâmico (ainda não há PLT/GOT para essa
  arquitetura) e, portanto, não há objetos compartilhados RISC-V: o driver
  linka todo programa RISC-V estaticamente e recusa `-shared` e `-pie` com
  essa explicação. O modelo
  TLS *general-dynamic* (`__tls_get_addr`) não é gerado; objetos
  compartilhados usam *initial-exec*. Versionamento de símbolos
  (`.gnu.version`) não é produzido.
* **Tabelas de arquitetura.** Os campos `.REDZONE` e `.WORDSIZE` são lidos,
  mas não consumidos, e não há sintaxe para aliases de registradores
  (sub-registradores). A regra é projetar esses recursos quando um back-end
  de fato precisar deles, não antes.

## 15.5 Bibliotecas, runtime e plataformas

* **Sem loader dinâmico próprio.** Programas hospedados linkam dinamicamente
  contra a glibc ou a musl do sistema; a toolchain não produz uma `libc.so`
  nem um loader próprio.
* **O escalonador hospedado** usa `ucontext`, uma interface POSIX obsoleta
  que continua disponível nos sistemas suportados.
* **Ponto flutuante no 8080.** `printf` e `strtod` não formatam nem leem
  ponto flutuante no 8080.
* **Depuração.** Na família Z80 a saída DWARF tem tabelas de linhas, mas
  ainda não variáveis e tipos, e o `gdb` não tem desenrolador para o Z80.

## 15.6 Não-objetivos permanentes

Algumas coisas estão fora do projeto de propósito: os geradores de código
originais do Plan 9 (guardados só como material de leitura), o depurador
Acid, Windows, as bibliotecas gráfica e de autenticação do Plan 9, o
AddressSanitizer e os outros sanitizers de memória-sombra para programas do
usuário, e sistemas de build como o meson, que só aceitam compiladores que
reconhecem pelo nome. Os motivos estão na página de
[estado do projeto](../project-status.md#5-não-objetivos-permanentes).

## Exercícios

1. Compile um programa Alef que use um canal com `--target=amd64-bare`. Leia
   o diagnóstico e encontre a função que o emite.
2. Explique por que implementar toda `memory_order` como sequencialmente
   consistente é correto. Escreva um pequeno programa cujo desempenho
   melhoraria com `memory_order_relaxed`.
3. Escolha um item da Seção 15.3 e esboce, em termos da IR do Capítulo 4A, o
   que uma implementação teria de mudar.
