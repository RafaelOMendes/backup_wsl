/*
 * montecarlo.h - código comum às versões sequencial e MPI.
 *
 * Problema: precificação de opções de compra (call) por Monte Carlo.
 * O preço da ação segue um Movimento Browniano Geométrico (GBM):
 *
 *     S(t+dt) = S(t) * exp((r - sigma^2/2) dt + sigma sqrt(dt) Z),  Z ~ N(0,1)
 *
 * Para cada trajetória simulamos `passos` dias úteis e calculamos:
 *   - call europeia: max(S(T) - K, 0)                -> tem fórmula fechada
 *                                                       (Black-Scholes), usada
 *                                                       para validar o resultado
 *   - call asiática: max(média(S(t)) - K, 0)         -> sem fórmula fechada,
 *                                                       só sai por simulação
 *
 * Reprodutibilidade: as trajetórias são agrupadas em blocos de BLOCO
 * trajetórias, e cada bloco tem seu próprio gerador, semeado a partir do
 * índice do bloco. Assim o conjunto de números aleatórios não depende de
 * quantos processos existem: a versão MPI simula exatamente as mesmas
 * trajetórias que a sequencial.
 */
#ifndef MONTECARLO_H
#define MONTECARLO_H

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define BLOCO 4096          /* trajetórias por bloco (unidade de trabalho) */
#define SEMENTE 20261130ULL

/* Parâmetros do mercado / contrato */
typedef struct {
    double S0;      /* preço inicial da ação */
    double K;       /* preço de exercício (strike) */
    double r;       /* taxa livre de risco anual */
    double sigma;   /* volatilidade anual */
    double T;       /* prazo em anos */
    int passos;     /* passos de tempo (252 = dias úteis em um ano) */
} Parametros;

static const Parametros PARAMS_PADRAO = {100.0, 100.0, 0.05, 0.20, 1.0, 252};

/* Somas acumuladas: são o que cada processo envia no MPI_Reduce */
typedef struct {
    double soma_eu, soma2_eu;   /* soma e soma dos quadrados (europeia) */
    double soma_as, soma2_as;   /* soma e soma dos quadrados (asiática) */
} Somas;

/* ---------- Gerador xoshiro256** (rápido, período 2^256 - 1) ---------- */
typedef struct { uint64_t s[4]; } Rng;

static inline uint64_t rotl(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }

static inline uint64_t splitmix64(uint64_t *x) {
    uint64_t z = (*x += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

static inline void rng_semear(Rng *g, uint64_t semente) {
    for (int i = 0; i < 4; i++) g->s[i] = splitmix64(&semente);
}

static inline uint64_t rng_proximo(Rng *g) {
    uint64_t *s = g->s;
    uint64_t res = rotl(s[1] * 5, 7) * 9;
    uint64_t t = s[1] << 17;
    s[2] ^= s[0]; s[3] ^= s[1]; s[1] ^= s[2]; s[0] ^= s[3];
    s[2] ^= t;
    s[3] = rotl(s[3], 45);
    return res;
}

/* uniforme em (0, 1] - nunca zero, para o log do Box-Muller */
static inline double rng_uniforme(Rng *g) {
    return ((rng_proximo(g) >> 11) + 1) * 0x1.0p-53;
}

/* Box-Muller: gera dois normais padrão de uma vez */
static inline void rng_normal2(Rng *g, double *z0, double *z1) {
    double u1 = rng_uniforme(g), u2 = rng_uniforme(g);
    double raio = sqrt(-2.0 * log(u1));
    double ang = 2.0 * M_PI * u2;
    *z0 = raio * cos(ang);
    *z1 = raio * sin(ang);
}

/* ---------- Simulação de um bloco de trajetórias ---------- */

/* Simula as trajetórias [inicio, fim) do bloco `id_bloco`, acumulando em *s. */
static void simular_bloco(const Parametros *p, long id_bloco, long qtd, Somas *s) {
    Rng g;
    rng_semear(&g, SEMENTE ^ ((uint64_t)id_bloco * 0x9e3779b97f4a7c15ULL));

    const double dt = p->T / p->passos;
    const double drift = (p->r - 0.5 * p->sigma * p->sigma) * dt;
    const double vol = p->sigma * sqrt(dt);
    const double desconto = exp(-p->r * p->T);

    for (long i = 0; i < qtd; i++) {
        double S = p->S0, soma_precos = 0.0;
        int t = 0;
        while (t < p->passos) {
            double z0, z1;
            rng_normal2(&g, &z0, &z1);
            S *= exp(drift + vol * z0);
            soma_precos += S;
            if (++t < p->passos) {
                S *= exp(drift + vol * z1);
                soma_precos += S;
                ++t;
            }
        }
        double media = soma_precos / p->passos;
        double pay_eu = desconto * fmax(S - p->K, 0.0);
        double pay_as = desconto * fmax(media - p->K, 0.0);
        s->soma_eu += pay_eu; s->soma2_eu += pay_eu * pay_eu;
        s->soma_as += pay_as; s->soma2_as += pay_as * pay_as;
    }
}

/* Simula todos os blocos de [bloco_ini, bloco_fim) de um total de n trajetórias */
static void simular_intervalo(const Parametros *p, long n, long bloco_ini, long bloco_fim, Somas *s) {
    for (long b = bloco_ini; b < bloco_fim; b++) {
        long ini = b * BLOCO;
        long qtd = (ini + BLOCO <= n) ? BLOCO : n - ini;
        Somas local = {0, 0, 0, 0};          /* soma por bloco: menos erro de */
        simular_bloco(p, b, qtd, &local);    /* arredondamento em n grande    */
        s->soma_eu += local.soma_eu; s->soma2_eu += local.soma2_eu;
        s->soma_as += local.soma_as; s->soma2_as += local.soma2_as;
    }
}

/* ---------- Referência analítica (Black-Scholes) ---------- */
static double normal_acumulada(double x) { return 0.5 * erfc(-x / M_SQRT2); }

static double black_scholes_call(const Parametros *p) {
    double d1 = (log(p->S0 / p->K) + (p->r + 0.5 * p->sigma * p->sigma) * p->T)
                / (p->sigma * sqrt(p->T));
    double d2 = d1 - p->sigma * sqrt(p->T);
    return p->S0 * normal_acumulada(d1) - p->K * exp(-p->r * p->T) * normal_acumulada(d2);
}

/* ---------- Saída ---------- */
static void imprimir_resultado(const char *versao, int procs, long n, const Parametros *p,
                               const Somas *s, double tempo) {
    double m_eu = s->soma_eu / n, m_as = s->soma_as / n;
    double ep_eu = sqrt((s->soma2_eu / n - m_eu * m_eu) / (n - 1));  /* erro padrão */
    double ep_as = sqrt((s->soma2_as / n - m_as * m_as) / (n - 1));
    double bs = black_scholes_call(p);

    printf("versao=%s procs=%d trajetorias=%ld passos=%d\n", versao, procs, n, p->passos);
    printf("  call europeia : %.6f  +- %.6f (IC95%%)   Black-Scholes = %.6f   erro = %.6f (%.2f erros-padrao)\n",
           m_eu, 1.96 * ep_eu, bs, m_eu - bs, (m_eu - bs) / ep_eu);
    printf("  call asiatica : %.6f  +- %.6f (IC95%%)\n", m_as, 1.96 * ep_as);
    printf("  tempo         : %.4f s\n", tempo);
    /* linha fácil de filtrar com grep no script de benchmark */
    printf("CSV,%s,%d,%ld,%.6f,%.10f,%.10f\n", versao, procs, n, tempo, m_eu, m_as);
}

static long ler_trajetorias(int argc, char **argv) {
    long n = (argc > 1) ? atol(argv[1]) : 1000000L;
    if (n < 2) { fprintf(stderr, "uso: %s [trajetorias]\n", argv[0]); exit(1); }
    return n;
}

#endif
