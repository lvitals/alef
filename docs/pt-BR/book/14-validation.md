# Parte VI — Avaliação

# Capítulo 14. Como testar um compilador

Como saber se um compilador está correto? Não por prova — um compilador de
produção é grande demais — e nem só pelos seus próprios testes unitários.
Este capítulo explica a estratégia de testes da toolchain como uma peça de
engenharia que você pode reutilizar: que pergunta cada tipo de teste
responde, de onde vêm as respostas esperadas (os *oráculos*) e como defeitos
se transformam em conhecimento permanente.

## 14.1 O problema do oráculo

Um teste precisa de um *oráculo*: algo que diga qual é a resposta certa.
Para uma função comum, o oráculo é a especificação. Para um compilador, a
saída é um programa, e dois programas muito diferentes podem estar ambos
corretos. Comparar o assembly gerado com uma cópia guardada é, portanto, um
teste fraco: falha a cada mudança inofensiva e passa num programa errado
cujo texto por acaso parece certo.

Bons testes de compilador usam oráculos que observam **comportamento**:

| Oráculo | Pergunta que responde | Exemplo nesta toolchain |
|---|---|---|
| **Saída esperada** | O programa compilado imprime / retorna o que o fonte significa? | `samples/` (stdout comparado com `samples/expected/`), `tests/native/` (status de saída) |
| **Um compilador de referência** | O mesmo programa se comporta igual quando compilado pelo `gcc`? | fuzzing diferencial, `make test-fuzz` |
| **Valores de referência** | A biblioteca matemática devolve os resultados corretos conhecidos? | `make test-libm` |
| **Outra rota do mesmo compilador** | Duas rotas de geração de código produzem programas equivalentes? | `make test-pipeline-parity` (Seção 14.4) |
| **O próprio compilador** | Um compilador construído por este compilador ainda passa em tudo? | auto-hospedagem, `make test-selfhost` |
| **Deve ser recusado** | Um programa inválido é recusado com diagnóstico? | `tests/c99-diag/`, `tests/native-diag/`, `tests/cback-diag/` |

Comparações de *texto* dourado só são usadas onde o texto é o contrato — por
exemplo, os dumps de IR de `tests/ir/`, cujo propósito é tornar visível ao
revisor uma mudança na redução.

## 14.2 As camadas da suíte de testes

`make test` executa tudo; nenhum teste roda como efeito colateral de `make`
ou de `make install`. As suítes formam camadas, da menor unidade até
programas inteiros:

| Camada | O que verifica | Onde | Alvo do make |
|---|---|---|---|
| **Unidade** | um arquivo-fonte do compilador ou um formato, isolado: lexer, tabela de símbolos, auxiliares da árvore, o codificador amd64, a ida e volta do Obj6, o registro de alvos | `tests/unit/test_*.c` | construídos por `make test` |
| **Regras de arquitetura** | as regras de dependência entre camadas do compilador (Capítulo 4A) | `tools/check_compiler_architecture` | `test-architecture` |
| **IR** | a redução e o verificador, com dumps dourados | `tests/ir/`, `tests/unit/test_ir.c` | `test-ir` |
| **Cobertura da tabela** | todo opcode que o codificador amd64 usa está descrito em `x86_64.tab` | `tools/check_six_coverage` | `check-six-coverage` |
| **Comparação dos codificadores** | toda forma de todo opcode que `asm6.c` escreve, impressa como o `-S` imprime e montada pelo `alef-as`, dá os mesmos bytes | `tests/unit/test_encoders.c` | embutido no programa de teste |
| **Exemplos da linguagem** | um programa Alef por recurso da linguagem, saída comparada | `samples/` | `test-samples`, `test-native-samples` |
| **Sintaxe** | toda produção da gramática | `tests/syntax/` | `test-syntax` |
| **Programas nativos** | programas Alef e C compilados nativamente, executados, status conferido | `tests/native/` | `test-native`, `test-riscv64-native`, `test-z80-native` |
| **C99** | recursos de linguagem de que bibliotecas C precisam (VLAs, `_Complex`, bitfields, classes da ABI, assembly inline, …) | `tests/c99/` | `test-c99` |
| **Assembler, objetos, linker** | codificação, modo objeto, links de vários arquivos, arquivos `.a`, PIC/PIE, entrada ELF | `tests/asm/`, `tests/objmode/`, `tests/link/` | `test-asm`, `test-object`, `test-link`, `test-elf-input` |
| **Bibliotecas** | a biblioteca C, `libm`, `libposix`, o sysroot montado | `libc/`, `tests/libm/`, `tests/posix/` | `test-alef-libc`, `test-libm`, `test-libposix` |
| **Alvos** | imagens freestanding, as seis CPUs da família Z80, modelos de dados, empacotamento por produto | `tests/bare/`, `tests/cpus/`, `tests/data-model/` | `test-bare`, `test-cpus`, `test-data-model`, `test-target-matrix` |
| **Concorrência** | canais, `alt`, `par`, processos e tasks sob carga | `tests/conc/`, `tests/stress/` | `test-stress`, `test-tsan` |
| **Auto-hospedagem** | o compilador compilado por si mesmo | — | `test-selfhost` |

Repare no formato: muitos testes pequenos, rápidos e precisos na base (um
teste unitário que falha aponta a função culpada) e menos testes, mais lentos
e mais amplos no topo (uma auto-hospedagem que falha diz só que *algo* está
errado, mas exercita combinações em que nenhum teste pequeno pensa). As duas
coisas são necessárias.

A suíte se seleciona a partir dos produtos configurados: as suítes amd64
rodam quando um produto amd64 é construído, as do Z80 quando um produto da
família Z80 é construído, e a do RISC-V só onde o `qemu-riscv64` está
instalado (caso contrário ela é *pulada*, não reprovada).

## 14.3 Testar com programas reais

A evidência mais forte de que um front-end C está correto é ele compilar
programas grandes escritos por outras pessoas, *sem modificá-los*. Código
real usa a linguagem de maneiras que o autor de um teste não imagina:
aninhamentos incomuns de declaradores, macros que se expandem em construções
raras, headers de sistema cheios de extensões. Os fontes da biblioteca C
(`libc/`) e o próprio fonte da toolchain fazem esse papel dentro do
repositório; aplicações maiores são usadas como testes de aceitação fora
dele.

A regra que faz isso funcionar é: **nunca modifique o programa para fazê-lo
compilar.** Uma falha é sempre um defeito, no compilador ou num recurso que
falta, e é investigada como tal (Seção 14.6).

## 14.4 Duas rotas, um significado: testes de paridade

O back-end amd64 pode emitir código de máquina diretamente ou emitir texto
assembly para o `alef-as` (Seção 5.4). Duas rotas até o mesmo resultado são
um presente para os testes: cada uma é oráculo da outra. `make
test-pipeline-parity` constrói os mesmos programas pelos dois caminhos e
compara, *separadamente*, status de saída, saída padrão, saída de erro e um
arquivo que cada programa escreve — porque um programa pode sair com o
status certo imprimindo o texto errado.

No nível do objeto, as duas rotas não são idênticas byte a byte, e as
diferenças são explicadas, não ignoradas: o assembler mantém um símbolo local
para cada rótulo, e a tabela escolhe a forma geral de algumas instruções onde
o codificador direto escolhe uma curta. Uma diferença que não se explica
assim é um defeito.

## 14.5 Robustez: timeouts, estresse, fuzzing e soak

Alguns defeitos nunca aparecem num teste que roda uma vez só.

* **Timeouts.** Todo teste que executa o compilador ou um programa compilado
  está envolvido num timeout. Um compilador em laço infinito não tem status
  de saída com que falhar; sem timeout, a suíte travaria em vez de falhar.
* **Estresse e detecção de corridas.** Defeitos de concorrência dependem de
  entrelaçamentos. `tests/stress/` executa canais, `alt` e processos sob
  carga, e `make test-tsan` executa o runtime sob o ThreadSanitizer, que
  aponta corridas de dados mesmo quando o programa por acaso produz a saída
  certa.
* **Fuzzing diferencial.** `make test-fuzz` gera cem programas aleatórios e
  bem definidos, compila cada um com o `alefc` e com o `gcc` e compara as
  saídas; `make fuzz FUZZ_SEED=… FUZZ_N=…` roda quantos você quiser. O
  gerador precisa evitar comportamento indefinido, senão uma diferença não
  provaria nada.
* **Soak.** `make soak SOAK_SECONDS=…` executa um servidor chave-valor
  escrito em Alef (`tests/stress/kvserver.l`), construído pelos dois
  back-ends, sob carga pelo tempo que você pedir, para expor vazamentos e
  corrupções lentas que nenhum teste curto alcança.

## 14.6 O laço que encontra defeitos

Quase todo defeito é encontrado pelo mesmo laço. Ele é o método real do
projeto, e vale adotá-lo em qualquer trabalho com compiladores:

1. pegue um arquivo-fonte real, não modificado;
2. compile-o e pare no primeiro diagnóstico ou comportamento errado;
3. **encontre a causa raiz**, com uma reprodução mínima quando possível — e
   com um depurador quando a linha informada não é confiável (bisseccione o
   arquivo em fronteiras de função; ponha breakpoint em todo retorno de
   falha do codificador para ver qual causa dispara; execute o compilador
   sob `gdb --args` e interrompa-o para ver onde ele trava);
4. corrija a causa no compilador, nunca contorne no fonte;
5. acrescente um teste permanente que falha sem a correção;
6. rode a suíte inteira de novo.

Seguem três corolários. Um diagnóstico deve dizer o que viu, não só que algo
falhou. Um status de saída não é uma comparação de saída. E uma falha cujo
aparecimento depende do alocador de memória — acontece "na 166ª declaração"
num build e em outro lugar em outro — quase sempre significa um campo não
inicializado, não uma propriedade da entrada.

## 14.7 Classes de defeito e as regras que ensinam

Os defeitos de um compilador caem em poucas classes recorrentes. Cada classe
ensina uma regra de projeto, e a regra vale mais que a correção individual:

| Classe | Exemplo típico | Regra |
|---|---|---|
| **Campo não inicializado** | uma flag deixada como lixo do heap cria um ciclo numa lista ligada só para alguns padrões de alocação | zere todo registro ao criá-lo |
| **Nó estreitado tratado como autoritativo** | o primeiro membro de uma struct fazendo alias do objeto inteiro e lhe dando o tamanho do membro | tire tamanhos do tipo declarado, não de um nó reescrito |
| **Truncamento silencioso** | temporários de 32 bits no *constant folding*; `strtol` saturando em `LONG_MAX` | calcule no tipo mais largo; negue em aritmética sem sinal |
| **Casamento cego a faixas** | uma forma de imediato de 32 bits casando com qualquer constante | confira a união das faixas com e sem sinal |
| **Higiene de registradores** | registradores fixos de divisão e deslocamento; avaliadores aninhados; bits altos sujos após uma promoção estreita | faça spill antes; escreva um teste que suja o registrador de propósito |
| **Despacho por nome** | um driver que perde o `-march`; um número de máquina fixo no linker | passe o alvo por todas as etapas; decida por dados, não por nomes |
| **Interação de lookahead** | duas regras do lexer que compartilham um token-gatilho, a segunda perdendo um token | junte regras que compartilham gatilho |
| **Palpite no parse** | operador vírgula × tupla | desfaça o palpite em todo contexto que o prove errado |
| **Link errado silencioso** | um endereço do mesmo arquivo embutido como imediato num objeto | emita símbolo e relocação sempre que a saída for um objeto |
| **Limite de escala** | tabelas fixas pequenas demais para um arquivo real | dimensione para programas reais; diagnostique em vez de truncar |

## 14.8 Medir o que os testes alcançam

`make coverage` constrói o compilador com instrumentação do `gcov`, executa
as suítes e informa cobertura de linhas e de desvios por arquivo. Cobertura é
uma ferramenta para achar código *não testado*, não uma nota a maximizar: um
arquivo alcançado só pela análise integrada (o parser, por exemplo) é mais
bem testado por programas-fonte positivos e negativos do que por testes
unitários artificiais que montam árvores sintáticas à mão.

## 14.9 Ameaças à validade

Toda estratégia de testes tem pontos cegos, e um relato honesto os nomeia.
Testes em emuladores (RISC-V sob QEMU, a família Z80 sob o emulador de CP/M)
validam o código contra o modelo de CPU do emulador, não contra o silício. O
teste diferencial herda as escolhas do compilador de referência onde a
linguagem deixa o comportamento definido pela implementação. Programas reais
exercitam o que usam, que é sobretudo C, de modo que os recursos de
concorrência próprios de Alef dependem das suítes dedicadas da Seção 14.5.

## Exercícios

1. Escolha um exemplo de `samples/`, estrague uma linha da saída esperada em
   `samples/expected/` e execute `make test-samples`. Qual oráculo pegou o
   erro?
2. Escreva um programa C cuja saída difere entre dois compiladores
   *corretos*. Por que um fuzzer diferencial nunca deve gerar um programa
   assim?
3. Remova o timeout de um executor de testes de `tools/testrun/` (numa cópia
   de rascunho) e explique o que aconteceria com `make test` se o compilador
   entrasse em laço infinito.
4. Escolha uma linha da tabela da Seção 14.7 e encontre, no fonte do
   compilador, o código que aplica a sua regra.
