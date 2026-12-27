"""Grafik iz lb_log.csv (treba matplotlib: pip install matplotlib).

  python plot.py [lb_log.csv] [izlaz.png] [PV]
"""
import csv
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

PLAVA, SIVA, CRVENA = "#2a6fbb", "#6b6b6b", "#b3412e"


def main():
    ulaz = sys.argv[1] if len(sys.argv) > 1 else "lb_log.csv"
    izlaz = sys.argv[2] if len(sys.argv) > 2 else "veliki_test.png"
    pv = int(sys.argv[3]) if len(sys.argv) > 3 else 20

    with open(ulaz) as f:
        redovi = list(csv.DictReader(f))
    t = [float(r["t_s"]) for r in redovi]
    q = [int(r["q_pct"]) for r in redovi]
    wr = [int(r["wr_aktivni"]) for r in redovi]

    fig, (a, b) = plt.subplots(2, 1, sharex=True, figsize=(9, 6), layout="constrained")
    a.step(t, q, where="post", color=PLAVA, linewidth=2)
    a.set(title="Popunjenost reda Q", ylabel="% od PV", ylim=(0, 108))
    for prag, opis in ((80, "80%: iznad raste broj WR"), (30, "30%: ispod opada broj WR")):
        a.axhline(prag, color=CRVENA, linestyle="--", linewidth=1)
        a.annotate(opis, (t[-1], prag), ha="right", va="bottom", color=CRVENA, fontsize=9)

    b.step(t, wr, where="post", color=PLAVA, linewidth=2)
    b.set(title="Broj aktivnih WR procesa", xlabel="vrijeme od pokretanja LB-a [s]",
          ylabel="broj WR", ylim=(0, max(max(wr), 2 * pv) * 1.12))
    b.axhline(2 * pv, color=CRVENA, linestyle="--", linewidth=1)
    b.annotate(f"2·PV = {2 * pv}", (t[-1], 2 * pv), ha="right", va="bottom",
               color=CRVENA, fontsize=9)

    for osa in (a, b):
        osa.spines[["top", "right"]].set_visible(False)
        osa.grid(axis="y", color="#e5e5e5")
        osa.set_axisbelow(True)
        osa.tick_params(colors=SIVA)
    fig.savefig(izlaz, dpi=150)
    print("snimljeno:", izlaz)


if __name__ == "__main__":
    main()
