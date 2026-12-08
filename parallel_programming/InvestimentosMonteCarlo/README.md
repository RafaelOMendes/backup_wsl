# Precificação de opções por Monte Carlo com MPI

Versão sequencial e versão paralela (MPI) de uma simulação de Monte Carlo em C.

**Grupo:** Rafael e Samuel

Primeiro vem como rodar o projeto. Depois, em [Documentação](#documentação), a explicação
completa (problema, estratégia, metodologia, resultados e discussão), que também está no `relatorio.pdf`.

## Requisitos

Linux ou WSL com GCC e uma implementação de MPI:

```bash
sudo apt install build-essential mpich      # ou: openmpi-bin libopenmpi-dev
```

O `analisar.py` usa só a biblioteca padrão do Python 3.

## Compilar

```bash
gcc -O2 -Wall -o mc_sequencial mc_sequencial.c -lm
mpicc -O2 -Wall -o mc_mpi mc_mpi.c -lm
```

## Executar

O argumento é o número de trajetórias (padrão: 1 milhão).

```bash
./mc_sequencial 1000000
mpirun -np 6 ./mc_mpi 1000000
```

Com Open MPI, para usar mais processos que núcleos físicos:
`mpirun --use-hwthread-cpus -np 12 ./mc_mpi 1000000` (ou `--oversubscribe`).

Exemplo de saída:

```
versao=mpi procs=6 trajetorias=1000000 passos=252
  call europeia : 10.439517  +- 0.028827 (IC95%)   Black-Scholes = 10.450584   erro = -0.011066 (-0.75 erros-padrao)
  call asiatica : 5.768711  +- 0.015656 (IC95%)
  tempo         : 1.0009 s
  calculo/proc  : min 0.9546 s  max 1.0008 s  (comunicacao+espera ~ 0.0000 s)
```

## Benchmark e análise

```bash
./benchmark.sh          # 3 tamanhos × p = 1, 2, 4, 6, 8, 12 × 5 repetições (~8 min) → resultados.csv
python3 analisar.py     # gera tabelas.md, graficos/*.svg e web/dados.js
```

Para ir mais rápido: `REPS=3 ./benchmark.sh`. Também dá para mudar os tamanhos e
os processos: `TAMANHOS="250000 1000000" PROCS="1 2 4" ./benchmark.sh`.

## Painel de resultados

Abra `web/index.html` no navegador (no WSL: `explorer.exe web/index.html`).
Depois de rodar o benchmark de novo, rode `python3 analisar.py` e recarregue a página.

---

## Documentação

### O que o trabalho pede e onde está

| Pedido do professor | Onde está |
|---|---|
| Versão sequencial de referência | `mc_sequencial.c` (+ `montecarlo.h`) |
| Versão paralela (MPI) | `mc_mpi.c` (+ `montecarlo.h`) |
| Verificar que o paralelo dá o mesmo resultado | [Verificação](#verificação-dos-resultados): preço idêntico em todas as 90 execuções MPI, e comparado com a fórmula exata |
| Pelo menos 3 tamanhos de entrada | 250 mil, 1 milhão e 4 milhões de trajetórias |
| Tempo sequencial e paralelo (média de várias execuções) | [Tempos](#tempo-de-execução): média ± desvio de 5 execuções |
| Speedup S = Ts / Tp | [Speedup e eficiência](#speedup-e-eficiência) + `graficos/speedup.svg` |
| Eficiência E = S / p variando o número de processos | p = 1, 2, 4, 6, 8, 12 + `graficos/eficiencia.svg` |
| Discussão: onde o ganho foi maior, gargalos, Lei de Amdahl | [Discussão](#discussão) |
| Hardware (CPU, núcleos, GPU, memória) | [Hardware](#hardware-e-metodologia) |
| Instruções de compilação e execução | [Compilar](#compilar) e [Executar](#executar), no início deste arquivo |
| Relatório em PDF | `relatorio.pdf` (fonte: `relatorio.html`) |
| Datasets | Não há: os dados são gerados pelo programa com semente fixa, então tudo é reproduzível |

Os itens sobre CUDA (blocos/threads e cópias CPU↔GPU) não se aplicam, porque o trabalho usa MPI.

### Arquivos

| Arquivo | O que é |
|---|---|
| `montecarlo.h` | código comum: gerador aleatório, simulação de um bloco de trajetórias, Black-Scholes, saída |
| `mc_sequencial.c` | versão sequencial de referência |
| `mc_mpi.c` | versão paralela com MPI |
| `benchmark.sh` | roda tudo (3 tamanhos × p = 1, 2, 4, 6, 8, 12 × 5 repetições) e grava `resultados.csv` |
| `resultados.csv` | tempos e preços de cada uma das 105 execuções |
| `analisar.py` | lê o CSV e gera `tabelas.md`, `graficos/*.svg` e `web/dados.js` (só biblioteca padrão do Python) |
| `tabelas.md` | tabelas de tempo, speedup, eficiência e fração serial |
| `graficos/` | gráficos de speedup, eficiência e tempos (SVG) |
| `web/index.html` | painel interativo com os resultados |
| `relatorio.html` / `relatorio.pdf` | relatório final |

### O problema

Uma **opção de compra** (*call*) dá o direito de comprar uma ação por um preço
fixo K numa data futura. O preço justo da opção é a média do quanto ela paga,
trazida a valor presente. Para calcular essa média, simulamos milhões de
caminhos possíveis do preço da ação ao longo de um ano (252 pregões) com o
**Movimento Browniano Geométrico**:

```
S(t+dt) = S(t) · exp( (r − σ²/2)·dt + σ·√dt·Z ),   Z ~ N(0,1)
```

Para cada trajetória calculamos dois pagamentos:

- **call europeia**: `max(S(T) − K, 0)`, que depende só do preço final. Tem
  fórmula exata (Black-Scholes = 10,4506), que usamos para conferir a simulação;
- **call asiática**: `max(média(S) − K, 0)`, que depende do preço médio do ano.
  Não tem fórmula fechada, então a simulação é o único jeito de obter o preço.

Parâmetros: S₀ = 100, K = 100, r = 5% a.a., σ = 20% a.a., T = 1 ano.

O erro de Monte Carlo cai com `1/√N`: para reduzir o erro pela metade é preciso
4× mais trajetórias. Com 4 milhões de trajetórias são cerca de 10⁹ passos, ou
18,6 s em um núcleo. É carga suficiente para medir o efeito da paralelização.

### Como a paralelização funciona

O problema é **embaraçosamente paralelo**: uma trajetória não depende de
nenhuma outra.

1. As N trajetórias são agrupadas em **blocos de 4096**. Cada bloco tem seu
   próprio gerador aleatório (xoshiro256\*\*), com semente derivada do número
   do bloco.
2. O rank 0 lê N e faz `MPI_Bcast`. Os blocos são divididos em **faixas
   contíguas**, uma por processo; os primeiros `blocos mod p` processos ficam
   com um bloco a mais. A divisão é estática porque todos os blocos custam o mesmo.
3. Cada processo simula sua faixa **sem nenhuma comunicação**, acumulando 4
   números: soma e soma dos quadrados de cada pagamento.
4. Um único **`MPI_Reduce(MPI_SUM)`** de 4 `double` leva as somas ao rank 0,
   que calcula o preço e o intervalo de confiança.

Como a semente depende do bloco e não do processo, **a versão MPI simula
exatamente as mesmas trajetórias que a sequencial**, qualquer que seja o número
de processos. Isso evita dois erros comuns: semear com o rank (o resultado
muda com p) e usar a mesma semente em todos (as trajetórias se repetem e o
erro não diminui).

### Hardware e metodologia

| Item | Valor |
|---|---|
| CPU | AMD Ryzen 5 5600G: 6 núcleos físicos / 12 threads (SMT), L2 3 MB, L3 16 MB |
| GPU | AMD Radeon Graphics integrada (Vega 7). Não utilizada: MPI roda só na CPU |
| Memória | 16 GB |
| Sistema | Ubuntu 22.04 no WSL2, Windows como hospedeiro |
| Compilador / MPI | gcc 11.4 com `-O2`; MPICH 4.0, um único nó |
| Tamanhos | 250 mil, 1 milhão e 4 milhões de trajetórias (× 252 passos) |
| Processos | p = 1, 2, 4, 6, 8, 12 |
| Repetições | 5 por configuração; média e desvio padrão |

- O tempo MPI vai do `MPI_Barrier` inicial ao fim do `MPI_Reduce`: inclui
  broadcast, simulação e redução, e não inclui o lançamento dos processos pelo `mpirun`.
- O speedup usa o tempo da **versão sequencial**, não o do MPI com p = 1.

### Resultados

#### Verificação dos resultados

| Trajetórias | Sequencial (europeia / asiática) | MPI, todos os p | Iguais? |
|---|---|---|---|
| 250 mil | 10,4234124914 / 5,7588503008 | 10,4234124914 / 5,7588503008 | sim |
| 1 milhão | 10,4395172490 / 5,7687110969 | 10,4395172490 / 5,7687110969 | sim |
| 4 milhões | 10,4479716681 / 5,7771948876 | 10,4479716681 / 5,7771948876 | sim |

Nas 90 execuções MPI, o preço saiu igual ao sequencial em todas as 10 casas
impressas. Além disso, com 4 milhões de trajetórias a call europeia sai
10,4480 ± 0,0144 (IC 95%), e o intervalo contém o valor exato de Black-Scholes
(10,4506). O erro diminui com N como esperado: −0,027 → −0,011 → −0,003.

#### Tempo de execução

Média ± desvio padrão de 5 execuções, em segundos.

| p | 250 mil | 1 milhão | 4 milhões |
|---|---|---|---|
| sequencial | 1,153 ± 0,015 | 4,881 ± 0,236 | 18,582 ± 0,190 |
| MPI p=1 | 1,154 ± 0,019 | 4,694 ± 0,132 | 18,661 ± 0,105 |
| MPI p=2 | 0,634 ± 0,025 | 2,677 ± 0,141 | 9,853 ± 0,161 |
| MPI p=4 | 0,333 ± 0,026 | 1,343 ± 0,048 | 5,301 ± 0,099 |
| MPI p=6 | 0,267 ± 0,015 | 1,012 ± 0,023 | 4,093 ± 0,068 |
| MPI p=8 | 0,220 ± 0,003 | 0,989 ± 0,102 | 3,428 ± 0,038 |
| MPI p=12 | 0,203 ± 0,010 | 0,832 ± 0,065 | 3,130 ± 0,036 |

![Tempos](graficos/tempos.svg)

#### Speedup e eficiência

| p | S 250 mil | S 1 milhão | S 4 milhões | E 250 mil | E 1 milhão | E 4 milhões |
|---|---|---|---|---|---|---|
| 1 | 1,00 | 1,04 | 1,00 | 100% | 104% | 100% |
| 2 | 1,82 | 1,82 | 1,89 | 91% | 91% | 94% |
| 4 | 3,46 | 3,64 | 3,51 | 87% | 91% | 88% |
| 6 | 4,32 | 4,82 | 4,54 | 72% | 80% | 76% |
| 8 | 5,25 | 4,94 | 5,42 | 66% | 62% | 68% |
| 12 | **5,68** | **5,87** | **5,94** | 47% | 49% | 50% |

A eficiência de 104% com p = 1 em 1 milhão não é ganho real: uma execução
sequencial lenta (desvio de 0,24 s) puxou a média do tempo sequencial para cima.

![Speedup](graficos/speedup.svg) ![Eficiência](graficos/eficiencia.svg)

### Discussão

#### Onde o ganho foi maior

O maior speedup foi **5,94× com 12 processos e 4 milhões de trajetórias**
(18,6 s → 3,1 s). Até p = 4 a eficiência fica perto de 90%. Com p = 6, um
processo por núcleo físico, fica entre 72% e 80%.

O speedup é parecido nos três tamanhos porque quase 100% do programa é
paralelo em qualquer tamanho: não há leitura de dados, a comunicação é fixa
(4 números) e cada processo usa pouca memória. Mesmo assim, a maior entrada
tem a melhor eficiência com p = 2, 8 e 12, porque o custo fixo de iniciar e
sincronizar pesa menos em execuções longas.

#### Gargalos encontrados

O `mc_mpi` imprime o menor e o maior tempo de cálculo entre os processos e o
tempo de comunicação. Para 1 milhão de trajetórias:

| p | cálculo (mais rápido) | cálculo (mais lento) | comunicação + espera |
|---|---|---|---|
| 2 | 2,519 s | 2,598 s | 0,1 ms |
| 6 | 0,896 s | 0,955 s | 0,1 ms |
| 8 | 0,772 s | 0,816 s | < 0,1 ms |
| 12 | 0,667 s | 0,828 s | 0,1 ms |

**A comunicação não é o gargalo** (≈ 0,1 ms). As perdas vêm do hardware:

- **Clock do processador.** Com um núcleo ativo, o Ryzen sobe para o clock
  máximo de turbo; com vários ativos, o clock cai. Com p = 2, cada processo faz
  metade do trabalho, mas leva 2,60 s em vez de 4,88/2 = 2,44 s, ou seja, cada
  núcleo ficou cerca de 6% mais lento.
- **SMT (núcleos lógicos).** São só 6 núcleos físicos. Com 8 ou 12 processos,
  dois dividem o mesmo núcleo e disputam as unidades de ponto flutuante (o
  código é dominado por `exp`, `log`, `sin`, `cos`). Dobrar de 6 para 12
  processos aumentou o speedup só de 4,54 para 5,94 (+31%).
- **Interferência do sistema.** Com 12 processos nenhuma CPU fica livre para o
  Windows/WSL, e o `MPI_Reduce` espera o processo mais lento: com p = 12 o
  mais lento levou 24% a mais que o mais rápido, contra 6% com p = 6. Numa
  primeira rodada de medições, p = 12 levou 4,27 ± 0,79 s em 4 milhões (pior
  que p = 8). Na rodada final foram 3,13 ± 0,04 s. As outras configurações de
  4 milhões mudaram menos de 3% entre as rodadas. Isso mostra por que é preciso
  repetir as medições e olhar o desvio.
- **Desbalanceamento de carga** não vem do algoritmo: todos os processos
  recebem o mesmo número de blocos (±1), e as diferenças vêm dos itens acima.

#### Lei de Amdahl

Amdahl: com uma fração serial f, `S(p) = 1 / (f + (1 − f)/p)`, limitado a `1/f`.

A parte serial do código (ler N, broadcast, reduzir 4 números, calcular o
preço) leva menos de 0,1 ms, então f ≈ 0,0001 e Amdahl permitiria speedup de
quase 12 com 12 processos. A fração serial **medida** (métrica de Karp-Flatt,
`e = (1/S − 1/p) / (1 − 1/p)`) é outra:

| p | 2 | 4 | 6 | 8 | 12 |
|---|---|---|---|---|---|
| 250 mil | 0,100 | 0,052 | 0,078 | 0,075 | 0,101 |
| 1 milhão | 0,097 | 0,033 | 0,049 | 0,089 | 0,095 |
| 4 milhões | 0,060 | 0,047 | 0,064 | 0,068 | 0,093 |

Para 4 milhões fica entre 5% e 7% até p = 8: o programa **se comporta como se
tivesse uma parte serial de cerca de 6%**, embora o código não tenha essa parte.
Ela representa os gargalos de hardware (queda do clock, SMT). Com f = 6%,
Amdahl prevê 7,2× com 12 processos, mas o medido foi 5,9×. A fração sobe
para 9% com p = 12, sinal de um custo que cresce com p (o SMT) e não de uma
fração fixa. Nos tamanhos menores ela oscila mais porque as execuções são
curtas e o ruído pesa mais.

**Conclusão:** o algoritmo segue Amdahl com f ≈ 0 e deveria escalar quase
linearmente num cluster com mais núcleos físicos, o caso ideal para MPI. Numa
máquina só, o limite é o número de núcleos físicos e o clock com todos ativos.
Pela Lei de Gustafson, aumentar N junto com p mantém a eficiência alta, porque o
trabalho paralelo cresce e a parte serial fica constante.

### O que o painel mostra

O painel (`web/index.html`) mostra:

- o speedup e a eficiência dos três tamanhos, com as curvas ideal e de Amdahl;
- o tempo de cada execução, para ver a variação entre as repetições;
- a verificação dos preços contra Black-Scholes;
- a tabela completa.

Passe o mouse (ou toque) nos gráficos para ver os valores. Clique na legenda
para esconder ou mostrar um tamanho.

O painel lê `web/dados.js`, gerado pelo `analisar.py`: depois de rodar o
benchmark de novo, rode `python3 analisar.py` e recarregue a página. Também
dá para abrir outro `resultados.csv` pelo botão no rodapé ou arrastando o
arquivo para a página.

O intervalo de confiança mostrado no painel é aproximado: o CSV não guarda o
desvio dos pagamentos, então o painel usa o desvio medido com 1 milhão de
trajetórias e ajusta pelo tamanho.
