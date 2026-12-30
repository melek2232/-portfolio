"""
Lance TOUT le projet d'un coup :
  1. préparation des données (si dreamer_spectro.npz n'existe pas)
  2. entraînement pour valence / arousal / dominance, protocoles « trial » et « loso »
  3. visualisation de chaque expérience + figure et tableau de comparaison

Usage :
    python run_all.py DREAMER.mat
    python run_all.py DREAMER.mat --quick        # test rapide : 2 graines, 15 epochs, pas de LOSO
    python run_all.py DREAMER.mat --improved     # version régularisée (moins de sur-apprentissage)
    python run_all.py DREAMER.mat --labels valence --protocols trial
"""
import argparse
import os
import subprocess
import sys

ap = argparse.ArgumentParser()
ap.add_argument("mat", nargs="?", default="DREAMER.mat")
ap.add_argument("--data", default="dreamer_spectro.npz")
ap.add_argument("--labels", nargs="+", default=["valence", "arousal", "dominance"])
ap.add_argument("--protocols", nargs="+", default=["trial", "loso"])
ap.add_argument("--out", default="results")
ap.add_argument("--quick", action="store_true")
ap.add_argument("--improved", action="store_true", help="CNN plus petit et régularisé")
args = ap.parse_args()

py = sys.executable
here = os.path.dirname(os.path.abspath(__file__))


def run(cmd):
    print("\n$ " + " ".join(cmd), flush=True)
    subprocess.run(cmd, check=True, cwd=here)


if not os.path.exists(os.path.join(here, args.data)):
    run([py, "prepare_data.py", args.mat, "--out", args.data])

protocols = ["trial"] if args.quick else args.protocols
for label in args.labels:
    for protocol in protocols:
        cmd = [py, "train.py", "--data", args.data, "--label", label, "--protocol", protocol,
               "--out", args.out]
        if args.improved:
            cmd += ["--width", "16", "--drop2d", "0.2", "--decoupled-wd", "--wd", "0.01",
                    "--select", "loss", "--epochs", "40", "--patience", "10"]
            if protocol == "loso":
                cmd += ["--val", "persons", "--seeds", "3"]
        if args.quick:
            cmd += ["--seeds", "2", "--epochs", "15"]
        run(cmd)

run([py, "visualize_results.py", args.out])
print(f"\nTerminé. Ouvre {args.out}/comparaison.png et {args.out}/tableau_resultats.md")
