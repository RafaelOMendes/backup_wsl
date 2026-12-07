/*
 * mc_mpi.c - versão paralela com MPI (memória distribuída).
 *
 * Estratégia:
 *   1. o rank 0 lê o número de trajetórias e faz MPI_Bcast para todos;
 *   2. os blocos de trajetórias são divididos em faixas contíguas, uma por
 *      processo (os primeiros `resto` processos ficam com um bloco a mais);
 *   3. cada processo simula sua faixa sem nenhuma comunicação;
 *   4. as 4 somas parciais são combinadas com um único MPI_Reduce no rank 0.
 *
 * Como cada bloco tem sua própria semente (ver montecarlo.h), as trajetórias
 * simuladas são as mesmas da versão sequencial, qualquer que seja o número
 * de processos.
 *
 * Compilar: mpicc -O2 -Wall -o mc_mpi mc_mpi.c -lm
 * Executar: mpirun -np 4 ./mc_mpi [trajetorias]
 */
#include <mpi.h>
#include "montecarlo.h"

int main(int argc, char **argv) {
    MPI_Init(&argc, &argv);
    int rank, procs;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &procs);

    long n = 0;
    if (rank == 0) n = ler_trajetorias(argc, argv);

    MPI_Barrier(MPI_COMM_WORLD);         /* todos começam a medir juntos */
    double t0 = MPI_Wtime();

    MPI_Bcast(&n, 1, MPI_LONG, 0, MPI_COMM_WORLD);

    Parametros p = PARAMS_PADRAO;
    long blocos = (n + BLOCO - 1) / BLOCO;
    long base = blocos / procs, resto = blocos % procs;
    long ini = rank * base + (rank < resto ? rank : resto);
    long fim = ini + base + (rank < resto ? 1 : 0);

    Somas local = {0, 0, 0, 0}, total = {0, 0, 0, 0};
    simular_intervalo(&p, n, ini, fim, &local);
    double t_calc = MPI_Wtime() - t0;    /* tempo de cálculo deste processo */

    MPI_Reduce(&local, &total, 4, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);
    double tempo = MPI_Wtime() - t0;

    /* desbalanceamento: maior e menor tempo de cálculo entre os processos */
    double t_max, t_min;
    MPI_Reduce(&t_calc, &t_max, 1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);
    MPI_Reduce(&t_calc, &t_min, 1, MPI_DOUBLE, MPI_MIN, 0, MPI_COMM_WORLD);

    if (rank == 0) {
        imprimir_resultado("mpi", procs, n, &p, &total, tempo);
        printf("  calculo/proc  : min %.4f s  max %.4f s  (comunicacao+espera ~ %.4f s)\n",
               t_min, t_max, tempo - t_max);
    }

    MPI_Finalize();
    return 0;
}
