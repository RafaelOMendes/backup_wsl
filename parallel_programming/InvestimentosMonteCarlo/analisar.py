#!/usr/bin/env python3
"""
analisar.py - lê resultados.csv e gera:
  - tabelas.md          tabelas de tempo médio, desvio, speedup e eficiência
  - graficos/*.svg      gráficos de tempo, speedup e eficiência
  - web/dados.js        dados para o painel web/index.html

Usa só a biblioteca padrão do Python (não precisa de matplotlib).
Uso: python3 analisar.py [resultados.csv]
"""
import csv
import json
import os
import statistics as st
import sys
from collections import defaultdict

ARQ = sys.argv[1] if len(sys.argv) > 1 else "resultados.csv"
PASTA = "graficos"

# ---------------------------------------------------------------- leitura
tempos = defaultdict(list)       # (versao, procs, n) -> [tempos]
precos = defaultdict(set)        # (versao, n) -> {(europeia, asiatica)}
with open(ARQ) as f:
    for row in csv.DictReader(f):
        v, p, n = row["versao"], int(row["procs"]), int(row["trajetorias"])
        tempos[(v, p, n)].append(float(row["tempo"]))
        precos[(v, n)].add((row["call_europeia"], row["call_asiatica"]))

tamanhos = sorted({n for (_, _, n) in tempos})
procs = sorted({p for (v, p, _) in tempos if v == "mpi"})


def media(v, p, n):
    return st.mean(tempos[(v, p, n)])


def desvio(v, p, n):
    t = tempos[(v, p, n)]
    return st.stdev(t) if len(t) > 1 else 0.0


def fmt_n(n):
    return f"{n/1e6:g}M" if n >= 1e6 else f"{n/1e3:g}k"


# ---------------------------------------------------------------- tabelas
linhas = []
linhas.append("## Verificação dos resultados\n")
linhas.append("| Trajetórias | Sequencial (europeia / asiática) | MPI, todos os p (europeia / asiática) | Iguais? |")
linhas.append("|---|---|---|---|")
for n in tamanhos:
    seq = precos[("sequencial", n)]
    mpi = precos[("mpi", n)]
    s = " / ".join(next(iter(seq)))
    m = "; ".join(" / ".join(x) for x in sorted(mpi))
    linhas.append(f"| {fmt_n(n)} | {s} | {m} | {'sim' if seq == mpi and len(mpi) == 1 else 'NÃO'} |")

linhas.append("\n## Tempos (média ± desvio padrão, em segundos)\n")
cab = "| p | " + " | ".join(fmt_n(n) for n in tamanhos) + " |"
linhas.append(cab)
linhas.append("|---" * (len(tamanhos) + 1) + "|")
linhas.append("| sequencial | " + " | ".join(
    f"{media('sequencial', 1, n):.3f} ± {desvio('sequencial', 1, n):.3f}" for n in tamanhos) + " |")
for p in procs:
    linhas.append(f"| MPI p={p} | " + " | ".join(
        f"{media('mpi', p, n):.3f} ± {desvio('mpi', p, n):.3f}" for n in tamanhos) + " |")

speed = {(p, n): media("sequencial", 1, n) / media("mpi", p, n) for p in procs for n in tamanhos}
efic = {(p, n): speed[(p, n)] / p for p in procs for n in tamanhos}

linhas.append("\n## Speedup S = Ts / Tp\n")
linhas.append(cab)
linhas.append("|---" * (len(tamanhos) + 1) + "|")
for p in procs:
    linhas.append(f"| {p} | " + " | ".join(f"{speed[(p, n)]:.2f}" for n in tamanhos) + " |")

linhas.append("\n## Eficiência E = S / p\n")
linhas.append(cab)
linhas.append("|---" * (len(tamanhos) + 1) + "|")
for p in procs:
    linhas.append(f"| {p} | " + " | ".join(f"{efic[(p, n)]*100:.1f}%" for n in tamanhos) + " |")

# Karp-Flatt: fração serial experimental e = (1/S - 1/p) / (1 - 1/p)
linhas.append("\n## Fração serial experimental (métrica de Karp-Flatt)\n")
linhas.append("e = (1/S − 1/p) / (1 − 1/p). Pela Lei de Amdahl, se só a parte serial "
              "limitasse o ganho, e seria constante quando p cresce.\n")
linhas.append(cab)
linhas.append("|---" * (len(tamanhos) + 1) + "|")
for p in procs:
    if p == 1:
        continue
    linhas.append(f"| {p} | " + " | ".join(
        f"{(1/speed[(p, n)] - 1/p) / (1 - 1/p):.3f}" for n in tamanhos) + " |")

with open("tabelas.md", "w") as f:
    f.write("\n".join(linhas) + "\n")
print("\n".join(linhas))

# ---------------------------------------------------------------- gráficos SVG
CORES = ["#2a6fdb", "#e8743b", "#19a979", "#945ecf"]
W, H = 560, 380
ML, MR, MT, MB = 64, 130, 40, 52


def svg_linhas(nome, titulo, rot_y, series, xs, y_max, ideal=None, fmt_y="{:g}", passos=5):
    """series: lista de (rótulo, [y por x]). ideal: lista de (x, y) tracejada."""
    pw, ph = W - ML - MR, H - MT - MB
    x_max = max(xs)

    def X(x):
        return ML + pw * x / x_max

    def Y(y):
        return MT + ph * (1 - y / y_max)

    o = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" '
         f'viewBox="0 0 {W} {H}" font-family="Helvetica, Arial, sans-serif" font-size="12">',
         f'<rect width="{W}" height="{H}" fill="white"/>',
         f'<text x="{W/2}" y="22" text-anchor="middle" font-size="15" font-weight="bold">{titulo}</text>']
    # grade e eixo y
    for i in range(passos + 1):
        y = y_max * i / passos
        o.append(f'<line x1="{ML}" x2="{ML+pw}" y1="{Y(y):.1f}" y2="{Y(y):.1f}" stroke="#e3e3e3"/>')
        o.append(f'<text x="{ML-8}" y="{Y(y)+4:.1f}" text-anchor="end">{fmt_y.format(y)}</text>')
    for x in xs:
        o.append(f'<line x1="{X(x):.1f}" x2="{X(x):.1f}" y1="{MT+ph}" y2="{MT+ph+5}" stroke="#333"/>')
        o.append(f'<text x="{X(x):.1f}" y="{MT+ph+19}" text-anchor="middle">{x}</text>')
    o.append(f'<line x1="{ML}" x2="{ML+pw}" y1="{MT+ph}" y2="{MT+ph}" stroke="#333"/>')
    o.append(f'<line x1="{ML}" x2="{ML}" y1="{MT}" y2="{MT+ph}" stroke="#333"/>')
    o.append(f'<text x="{ML+pw/2}" y="{H-12}" text-anchor="middle">número de processos (p)</text>')
    o.append(f'<text transform="translate(16 {MT+ph/2}) rotate(-90)" text-anchor="middle">{rot_y}</text>')
    leg_y = MT + 10
    if ideal:
        pts = " ".join(f"{X(x):.1f},{Y(y):.1f}" for x, y in ideal)
        o.append(f'<polyline points="{pts}" fill="none" stroke="#888" stroke-dasharray="5 4" stroke-width="1.5"/>')
        o.append(f'<line x1="{ML+pw+12}" x2="{ML+pw+34}" y1="{leg_y}" y2="{leg_y}" stroke="#888" stroke-dasharray="5 4" stroke-width="1.5"/>')
        o.append(f'<text x="{ML+pw+40}" y="{leg_y+4}">ideal</text>')
        leg_y += 22
    for i, (rot, ys) in enumerate(series):
        c = CORES[i % len(CORES)]
        pts = " ".join(f"{X(x):.1f},{Y(y):.1f}" for x, y in zip(xs, ys))
        o.append(f'<polyline points="{pts}" fill="none" stroke="{c}" stroke-width="2.2"/>')
        for x, y in zip(xs, ys):
            o.append(f'<circle cx="{X(x):.1f}" cy="{Y(y):.1f}" r="3.5" fill="{c}"/>')
        o.append(f'<line x1="{ML+pw+12}" x2="{ML+pw+34}" y1="{leg_y}" y2="{leg_y}" stroke="{c}" stroke-width="2.2"/>')
        o.append(f'<text x="{ML+pw+40}" y="{leg_y+4}">{rot}</text>')
        leg_y += 22
    o.append("</svg>")
    with open(os.path.join(PASTA, nome), "w") as f:
        f.write("\n".join(o))


def svg_barras(nome, titulo):
    """Tempo médio por número de processos, um grupo por tamanho (escala por grupo)."""
    grupos = len(tamanhos)
    gw = (W - 40) / grupos
    ph = H - MT - MB - 20
    rotulos = ["seq"] + [str(p) for p in procs]
    o = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" '
         f'viewBox="0 0 {W} {H}" font-family="Helvetica, Arial, sans-serif" font-size="11">',
         f'<rect width="{W}" height="{H}" fill="white"/>',
         f'<text x="{W/2}" y="22" text-anchor="middle" font-size="15" font-weight="bold">{titulo}</text>']
    for g, n in enumerate(tamanhos):
        vals = [media("sequencial", 1, n)] + [media("mpi", p, n) for p in procs]
        vmax = max(vals)
        x0 = 20 + g * gw
        bw = (gw - 24) / len(vals)
        base = MT + 20 + ph
        for i, v in enumerate(vals):
            h = ph * v / vmax
            x = x0 + 12 + i * bw
            c = "#555" if i == 0 else CORES[0]
            o.append(f'<rect x="{x+1:.1f}" y="{base-h:.1f}" width="{bw-2:.1f}" height="{h:.1f}" fill="{c}"/>')
            o.append(f'<text x="{x+bw/2:.1f}" y="{base-h-4:.1f}" text-anchor="middle" font-size="9">{v:.2f}</text>')
            o.append(f'<text x="{x+bw/2:.1f}" y="{base+13:.1f}" text-anchor="middle" font-size="10">{rotulos[i]}</text>')
        o.append(f'<text x="{x0+gw/2:.1f}" y="{base+32:.1f}" text-anchor="middle" font-weight="bold">'
                 f'{fmt_n(n)} trajetórias (s)</text>')
    o.append("</svg>")
    with open(os.path.join(PASTA, nome), "w") as f:
        f.write("\n".join(o))


os.makedirs(PASTA, exist_ok=True)
rot = [f"{fmt_n(n)} trajetórias" for n in tamanhos]
smax = max(max(procs), max(speed.values()))
svg_linhas("speedup.svg", "Speedup (S = Ts / Tp)", "speedup",
           [(r, [speed[(p, n)] for p in procs]) for r, n in zip(rot, tamanhos)],
           procs, y_max=2 * -(-smax // 2), ideal=[(p, p) for p in procs], fmt_y="{:g}",
           passos=int(-(-smax // 2)))
svg_linhas("eficiencia.svg", "Eficiência (E = S / p)", "eficiência",
           [(r, [efic[(p, n)] for p in procs]) for r, n in zip(rot, tamanhos)],
           procs, y_max=1.2, ideal=[(p, 1.0) for p in procs], fmt_y="{:.0%}", passos=6)
svg_barras("tempos.svg", "Tempo médio de execução por número de processos")
# dados para o front (web/index.html), que não consegue ler arquivos locais via fetch
os.makedirs("web", exist_ok=True)
with open(ARQ) as f, open(os.path.join("web", "dados.js"), "w") as out:
    out.write("window.RESULTADOS_CSV = " + json.dumps(f.read()) + ";\n")
print(f"\nGráficos em {PASTA}/, tabelas em tabelas.md, dados do front em web/dados.js")
