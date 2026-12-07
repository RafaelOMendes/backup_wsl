/*
 * mc_sequencial.c - versão sequencial de referência.
 *
 * Compilar: gcc -O2 -Wall -o mc_sequencial mc_sequencial.c -lm
 * Executar: ./mc_sequencial [trajetorias]
 */
#include <time.h>
#include "montecarlo.h"

static double agora(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

int main(int argc, char **argv) {
    long n = ler_trajetorias(argc, argv);
    Parametros p = PARAMS_PADRAO;
    long blocos = (n + BLOCO - 1) / BLOCO;

    Somas s = {0, 0, 0, 0};
    double t0 = agora();
    simular_intervalo(&p, n, 0, blocos, &s);
    double tempo = agora() - t0;

    imprimir_resultado("sequencial", 1, n, &p, &s, tempo);
    return 0;
}
