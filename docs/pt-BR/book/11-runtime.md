# Parte V — Runtime e bibliotecas

# Capítulo 11. O runtime de concorrência

As operações de concorrência de Alef não são compiladas para instruções; o compilador as traduz em chamadas a uma biblioteca de runtime, a `libalef` (`libalef/rt/posix/alef/`), implementada sobre POSIX. O runtime consiste em cinco arquivos-fonte — `proc.c` (processos), `task.c` (tarefas), `chan.c` (canais), `alt.c` (seleção) e `check.c` (asserções) — e na camada de suporte da Seção 11.6.

## 11.1 Processos

Um comando `proc` cria uma unidade de execução **escalonada de forma preemptiva**. Na `libalef` cada `proc` é uma thread POSIX (`pthread`), iniciada na função nomeada com argumentos já avaliados pelo criador. Os processos de um programa compartilham um só espaço de endereçamento. Um processo é criado com uma única tarefa, que começa na chamada de função. O programa termina quando todos os processos terminaram.

## 11.2 Tarefas: multiplexação cooperativa

Uma `task` é uma corrotina dentro de um processo. Todas as tarefas de um processo compartilham memória (inclusive as pilhas umas das outras) e são escalonadas de forma *não preemptiva*: a troca ocorre apenas em pontos de comunicação (`alt`, envio, recebimento) e de sincronização (`QLock.lock`, `Rendez.sleep`). O escalonamento é um M:N cooperativo real: cada tarefa roda numa pilha privada e é multiplexada na *mesma thread do sistema operacional* que a criou, nunca numa thread própria.

**Troca de contexto.** As tarefas são corrotinas baseadas em `ucontext`. A primitiva no nível de registradores para x86-64 (`libalef/rt/posix/amd64/switch_amd64.S`) salva e restaura os registradores callee-saved `RBX`, `RBP`, `R12–R15` e o ponteiro de pilha; foi verificada por um harness de fibras (mais de cinquenta execuções com GCC e Clang, canários em cada pilha, zero corrupção). Uma tarefa termina quando sua função inicial retorna ou ela chama `terminate`.

**Pilhas.** O tamanho solicitado da pilha de cada tarefa é definido por `ALEFstack` (256 KiB por padrão, mínimo de 16 KiB). O runtime arredonda-o para o limite de página e mapeia uma página inacessível em cada extremidade, portanto overflow falha no limite. O contexto original da pthread permanece disponível para limpeza: se ele terminar primeiro, a última tarefa retorna a esse contexto e sua pilha é desmapeada antes de `pthread_exit`.

`test_task_runtime` estressa 100 raízes de processos que terminam antes da última task, 200 tasks num escalonador e um overflow recursivo intencional num subprocesso. `test-runtime-sanitize` executa os casos de lifetime sob AddressSanitizer/LeakSanitizer; `valgrind-runtime` fornece o ponto de entrada Memcheck equivalente onde os símbolos de debug do loader dinâmico do host permitem executar o Valgrind.

## 11.3 Canais

Um canal é um objeto de runtime criado por `alloc`. Sua implementação é um mutex e uma variável de condição por canal.

* **Síncrono** (sem buffer): um *rendezvous*. Um emissor bloqueia até que um receptor tome o valor e vice-versa.
* **Com buffer** (`chan(T)[n]`): uma fila circular de `n` slots; o envio completa imediatamente enquanto houver slots livres; o recebimento só bloqueia quando a fila está vazia; um recebimento concluído acorda um emissor bloqueado.
* **Protocolos variantes** (`chan(T1,T2,…)`): cada mensagem carrega seu tipo para que um `alt` possa demultiplexar por tipo.
* Os valores são transportados por cópia; agregados são transportados como blobs de bytes cuja assinatura de layout o compilador calcula (`pack.c` faz o name-mangling para transporte em canal, para que as duas pontas concordem).

A API de runtime usada pelo código gerado oferece envio, recebimento (`alef_recv()`), os testes pode-enviar/pode-receber e as rotinas de alocação que criam canais com seus buffers. Defeitos de concorrência, como um despertar perdido de variável de condição, não aparecem em testes funcionais, que executam um único entrelaçamento; as operações de canal são por isso cobertas por testes de estresse (`tests/stress/`, `make test-tsan`), que executam muitos.

## 11.4 `alt`

`alt` implementa uma seleção justa sobre expressões de comunicação:

1. os cases são tentados em **ordem aleatória**;
2. se nenhum pode prosseguir, a thread espera numa *variável de condição global de atividade*, sinalizada sempre que qualquer canal muda de estado, e os cases são retentados;
3. um case que pode prosseguir sem bloquear é executado e o `alt` termina.

Como as expressões de case podem ser avaliadas mais de uma vez (uma por tentativa), os programas devem evitar efeitos colaterais nelas. Para protocolos variantes, o tipo do l-value de cada case seleciona o tipo de mensagem; o conjunto de cases deve ser exaustivo sobre a união dos tipos dos canais. Um canal pode participar de no máximo um `alt` por vez.

## 11.5 Checagens, alocação e a biblioteca da linguagem

* **`check`** compila para uma chamada ao vetor de tratamento `ALEFcheck(local, mensagem)`; o tratador padrão imprime ambos em stderr e sai. A string de local, fornecida pelo compilador, é `arquivo:linha: func()`.
* **`alloc`/`unalloc`** chamam o alocador do runtime, que zera o armazenamento, gera um `check` "no memory" em caso de falha, inicializa canais e seus buffers para operandos `chan` e gera "arena corrupted" em liberação inválida ou dupla.
* **Valores polimórficos** (ponteiros gordos) alocam seu armazenamento do runtime.
* **Locks.** `Lock` (spin lock) e `QLock` (bloqueante, ciente de tarefas) são ADTs da biblioteca de runtime.
* **Funções padrão** de programas Alef (`print`, `fprint`, `sprint`, `exits`, `terminate`, …) são declaradas por `<alef.h>` e implementadas na camada de suporte.
* **A biblioteca própria de Alef** (`libalef/std/`: `abs`, `hypot`, `rand`, …) é escrita em Alef, compilada pela própria toolchain em `libalefstd.a`; é a semente de uma biblioteca padrão.

## 11.6 A camada de suporte

`libalef/rt/` (com headers em `include/compat/`) contém também a superfície de biblioteca C que o fonte do próprio compilador (um port de um programa do Plan 9) espera: um pacote de saída formatada com **verbos instaláveis pelo usuário** (`fmtinstall`; o compilador o usa para imprimir tipos e posições), E/S com buffer (`Biobuf`) e conversão UTF-8/runas. É adaptada de um backport reduzido de `lib9`/`libbio` do plan9port (98 arquivos) e compila nativamente para amd64. Seu papel é permitir que o compilador portado compile sob uma toolchain POSIX padrão com mudanças pequenas e documentadas, em vez de uma reescrita.

## 11.7 Escopo da geração de código nativa

As operações de concorrência são entregues pela `libalef` nas duas rotas. O caminho C99 emite chamadas a ela; o back-end amd64 hospedado alcança o mesmo contrato por um passo de redução compartilhado, `lowerconc()` (`misc.c`), executado sobre cada corpo de função antes da geração de código:

* `<-c` vira `ALEF_rcv<T>(c, 0)`; para um elemento agregado vira `ALEF_rcvmem(c, &tmp, tamanho, 0)` seguido de `tmp`.
* `proc f(a, b)` / `task f(a, b)` viram `ALEF_proc(&thunk, bloco)`: os argumentos são guardados em slots de oito bytes de um bloco alocado por `malloc`, e um thunk por ponto de chamada, `void thunk(void *bloco)` (emitido depois da função corrente), carrega-os nos registradores e slots de pilha do argumento da System V, chama `f` e libera o bloco.
* `alt` vira um `AlefAltCase[]` na pilha, `sel = ALEF_doselect(casos, n)` e um `switch(sel)` sobre os corpos dos casos, cada um terminando em `break`.

`rescue`/`raise` são saltos para rótulos, `break N`/`continue N` indexam a pilha de compostos envolventes (laços, `switch`, `alt`), e `become f(args)` emite `leave; jmp f` depois de carregar os registradores de argumento (espaço de pilha constante, como o manual exige). Os back-ends da família Z80 e do RISC-V reduzem os mesmos comandos sobre o runtime portável de corrotinas (`runtime/alef/`); só um alvo sem nenhum runtime de concorrência (`amd64-bare`) os recusa, com um erro na linha da primeira construção que não consegue executar. Os exemplos `08`–`13` e os programas de `tests/conc/` rodam pela rota nativa e são comparados com a saída esperada, repetidos para pegar falhas dependentes de escalonamento. Os itens em aberto estão enunciados no Capítulo 15.
