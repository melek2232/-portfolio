"""
ÉTAPE 3 — Visualisation des résultats

Usage :
    python visualize_results.py results                 # toutes les expériences + comparaison
    python visualize_results.py results/valence_trial   # une seule expérience

Pour CHAQUE expérience (dossier results/<label>_<protocole>/) :
  courbes_moyennes.png      moyenne ± écart-type de toutes les courbes d'apprentissage
                            (perte, accuracy, F1, pas d'apprentissage) + meilleures epochs
  courbes_toutes.png        les courbes de CHAQUE entraînement superposées (perte et F1)
  courbes_par_run/run_XX.png  un graphique détaillé par entraînement
  confusion.png             matrice de confusion par essai (effectifs et % par vraie classe)
  roc.png                   courbe ROC par essai (tous les entraînements regroupés) + AUC
  scores.png                score de chaque entraînement vs classe majoritaire
  par_participant.png       (LOSO) accuracy et F1 par participant testé
  rapport.md                tableau récapitulatif

Pour le dossier racine (plusieurs expériences) :
  comparaison.png           F1 et AUC par essai de toutes les expériences, avec barres d'erreur
  tableau_resultats.md/.csv tableau comparatif
"""
import csv
import json
import os
import sys

import numpy as np
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import matplotlib.ticker

from metrics import confusion, roc_curve, roc_auc

C_TRAIN, C_VAL, C_TEST, C_REF = "#1f77b4", "#ff7f0e", "#2ca02c", "#9e9e9e"
plt.rcParams.update({"axes.spines.top": False, "axes.spines.right": False, "font.size": 10})


def _read_csv(path):
    with open(path) as fh:
        rows = list(csv.DictReader(fh))
    for r in rows:
        for k, v in r.items():
            try:
                r[k] = float(v)
            except (TypeError, ValueError):
                pass
    return rows


def _pad(curves):
    """Aligne des courbes de longueurs différentes (early stopping) avec des NaN."""
    n = max(len(c) for c in curves)
    return np.array([np.r_[c, [np.nan] * (n - len(c))] for c in curves], dtype=float)


def _band(ax, curves, color, label):
    A = _pad(curves)
    ep = np.arange(1, A.shape[1] + 1)
    m, s = np.nanmean(A, 0), np.nanstd(A, 0)
    ax.plot(ep, m, color=color, lw=2, label=label)
    ax.fill_between(ep, m - s, m + s, color=color, alpha=0.18, lw=0)


# ====================================================================== une expérience
def plot_experiment(out_dir):
    hist = json.load(open(os.path.join(out_dir, "histories.json")))
    runs = _read_csv(os.path.join(out_dir, "runs.csv"))
    preds = _read_csv(os.path.join(out_dir, "predictions.csv"))
    summ = json.load(open(os.path.join(out_dir, "summary.json")))
    name = f"{summ['label']} – protocole {summ['protocol']}"
    best_ep = [h["best_epoch"] for h in hist]

    # ---------- 1. courbes moyennes
    fig, ax = plt.subplots(2, 3, figsize=(16, 8))
    _band(ax[0, 0], [h["loss_train"] for h in hist], C_TRAIN, "train")
    _band(ax[0, 0], [h["loss_val"] for h in hist], C_VAL, "validation")
    ax[0, 0].set_title("Perte (cross-entropy pondérée)"); ax[0, 0].set_ylabel("perte")
    _band(ax[0, 1], [h["acc_train"] for h in hist], C_TRAIN, "train")
    _band(ax[0, 1], [h["acc_val"] for h in hist], C_VAL, "validation")
    ax[0, 1].set_title("Accuracy (par image)"); ax[0, 1].set_ylim(0, 1)
    _band(ax[0, 2], [h["f1_train"] for h in hist], C_TRAIN, "train")
    _band(ax[0, 2], [h["f1_val"] for h in hist], C_VAL, "validation (critère d'arrêt)")
    ax[0, 2].set_title("F1 macro (par image)"); ax[0, 2].set_ylim(0, 1)
    for a in (ax[0, 1], ax[0, 2]):
        a.axhline(0.5, color=C_REF, ls=":", lw=1)
    _band(ax[1, 0], [np.array(h["acc_train"]) - np.array(h["acc_val"]) for h in hist], "#c62828",
          "accuracy train − validation")
    ax[1, 0].axhline(0, color=C_REF, ls=":", lw=1)
    ax[1, 0].set_title("Écart de généralisation (> 0,1 : sur-apprentissage)")
    _band(ax[1, 1], [h["lr"] for h in hist], "#7b1fa2", "pas d'apprentissage")
    ax[1, 1].set_yscale("log"); ax[1, 1].set_title("Pas d'apprentissage (ReduceLROnPlateau)")
    ax[1, 2].hist(best_ep, bins=np.arange(0.5, max(best_ep) + 1.5), color=C_TEST, alpha=0.8,
                  label="epoch du modèle gardé")
    ax[1, 2].set_title("Epoch du modèle gardé (early stopping)"); ax[1, 2].set_ylabel("nb d'entraînements")
    ax[1, 2].yaxis.set_major_locator(matplotlib.ticker.MaxNLocator(integer=True))
    for a in ax.ravel():
        a.set_xlabel("epoch")
        a.legend(loc="best", fontsize=8)
    fig.suptitle(f"Courbes d'apprentissage moyennes ± écart-type – {name} ({len(hist)} entraînements)\n"
                 f"meilleure epoch : médiane {int(np.median(best_ep))} (min {min(best_ep)}, max {max(best_ep)})",
                 fontsize=12)
    plt.tight_layout(); plt.savefig(os.path.join(out_dir, "courbes_moyennes.png"), dpi=120); plt.close()

    # ---------- 2. toutes les courbes superposées
    fig, ax = plt.subplots(1, 2, figsize=(12, 4.5))
    for h in hist:
        ep = np.arange(1, len(h["loss_train"]) + 1)
        b = h["best_epoch"]
        ax[0].plot(ep, h["loss_train"], color=C_TRAIN, alpha=0.35, lw=1)
        ax[0].plot(ep, h["loss_val"], color=C_VAL, alpha=0.35, lw=1)
        ax[0].plot(b, h["loss_val"][b - 1], "o", color=C_VAL, ms=4)
        ax[1].plot(ep, h["f1_train"], color=C_TRAIN, alpha=0.35, lw=1)
        ax[1].plot(ep, h["f1_val"], color=C_VAL, alpha=0.35, lw=1)
        ax[1].plot(b, h["f1_val"][b - 1], "o", color=C_VAL, ms=4)
    ax[0].plot([], [], color=C_TRAIN, label="train"); ax[0].plot([], [], color=C_VAL, label="validation")
    ax[0].plot([], [], "o", color=C_VAL, label="modèle gardé")
    ax[0].set_title("Perte – chaque entraînement"); ax[1].set_title("F1 macro – chaque entraînement")
    ax[1].axhline(0.5, color=C_REF, ls=":", lw=1); ax[1].set_ylim(0, 1)
    for a in ax:
        a.set_xlabel("epoch")
    ax[0].legend(fontsize=8)
    fig.suptitle(f"Toutes les courbes – {name}", fontsize=12)
    plt.tight_layout(); plt.savefig(os.path.join(out_dir, "courbes_toutes.png"), dpi=120); plt.close()

    # ---------- 3. un graphique par entraînement
    run_dir = os.path.join(out_dir, "courbes_par_run")
    os.makedirs(run_dir, exist_ok=True)
    for h, r in zip(hist, runs):
        ep = np.arange(1, len(h["loss_train"]) + 1)
        b = h["best_epoch"]
        fig, ax = plt.subplots(1, 3, figsize=(14, 3.6))
        ax[0].plot(ep, h["loss_train"], color=C_TRAIN, label="train")
        ax[0].plot(ep, h["loss_val"], color=C_VAL, label="validation"); ax[0].set_title("Perte")
        ax[1].plot(ep, h["acc_train"], color=C_TRAIN, label="train")
        ax[1].plot(ep, h["acc_val"], color=C_VAL, label="validation"); ax[1].set_title("Accuracy")
        ax[2].plot(ep, h["f1_train"], color=C_TRAIN, label="train")
        ax[2].plot(ep, h["f1_val"], color=C_VAL, label="validation"); ax[2].set_title("F1 macro")
        for a in ax:
            a.axvline(b, color=C_TEST, ls="--", lw=1, label=f"modèle gardé (epoch {b})")
            a.set_xlabel("epoch"); a.legend(fontsize=7)
        who = f"participant test {int(h['test_subject'])}" if h.get("test_subject") is not None else f"graine {h['seed']}"
        fig.suptitle(f"{name} – entraînement {h['run']} ({who}) – test : acc essai "
                     f"{r['acc_trial']:.0%}, F1 essai {r['f1_trial']:.2f}", fontsize=11)
        plt.tight_layout(); plt.savefig(os.path.join(run_dir, f"run_{h['run']:02d}.png"), dpi=100); plt.close()

    # ---------- 4. matrice de confusion (par essai, tous entraînements)
    yt = np.array([int(p["y_true"]) for p in preds])
    pr = np.array([p["proba"] for p in preds])
    cm = confusion(yt, (pr > 0.5).astype(int))
    pct = cm / np.maximum(cm.sum(1, keepdims=True), 1)
    fig, ax = plt.subplots(figsize=(4.8, 4.2))
    ax.imshow(pct, cmap="Blues", vmin=0, vmax=1)
    for i in range(2):
        for j in range(2):
            ax.text(j, i, f"{cm[i, j]}\n({pct[i, j]:.0%})", ha="center", va="center",
                    color="white" if pct[i, j] > 0.6 else "black", fontsize=12)
    ax.set_xticks([0, 1]); ax.set_xticklabels(["prédit bas", "prédit haut"])
    ax.set_yticks([0, 1]); ax.set_yticklabels(["vrai bas", "vrai haut"])
    ax.set_title(f"Confusion par essai\n{name}", fontsize=10)
    plt.tight_layout(); plt.savefig(os.path.join(out_dir, "confusion.png"), dpi=120); plt.close()

    # ---------- 5. courbe ROC
    fpr, tpr = roc_curve(yt, pr)
    auc = roc_auc(yt, pr)
    fig, ax = plt.subplots(figsize=(4.8, 4.5))
    ax.plot(fpr, tpr, color=C_TEST, lw=2, label=f"CNN (AUC = {auc:.3f})")
    ax.plot([0, 1], [0, 1], color=C_REF, ls=":", label="hasard (AUC = 0.5)")
    ax.set_xlabel("taux de faux positifs"); ax.set_ylabel("taux de vrais positifs")
    ax.set_title(f"Courbe ROC par essai\n{name}", fontsize=10); ax.legend(loc="lower right", fontsize=8)
    ax.set_aspect("equal")
    plt.tight_layout(); plt.savefig(os.path.join(out_dir, "roc.png"), dpi=120); plt.close()

    # ---------- 6. score de chaque entraînement
    metrics = [("acc_trial", "acc_major", "Accuracy par essai"), ("f1_trial", "f1_major", "F1 macro par essai"),
               ("auc_trial", None, "AUC par essai")]
    fig, ax = plt.subplots(1, 3, figsize=(12, 3.8))
    rng = np.random.default_rng(0)
    for a, (k, kref, title) in zip(ax, metrics):
        v = np.array([r[k] for r in runs], dtype=float)
        a.boxplot(v[~np.isnan(v)], widths=0.4, showfliers=False)
        a.scatter(1 + rng.uniform(-0.12, 0.12, len(v)), v, color=C_TEST, s=18, zorder=3, label="CNN")
        if kref:
            ref = np.mean([r[kref] for r in runs])
            a.axhline(ref, color=C_REF, ls="--", label=f"classe majoritaire ({ref:.2f})")
        else:
            a.axhline(0.5, color=C_REF, ls="--", label="hasard (0.5)")
        a.set_title(f"{title}\n{np.nanmean(v):.3f} ± {np.nanstd(v):.3f}", fontsize=10)
        a.set_xticks([]); a.set_ylim(0, 1); a.legend(fontsize=7, loc="lower right")
    fig.suptitle(f"Scores de test de chaque entraînement – {name}", fontsize=11)
    plt.tight_layout(); plt.savefig(os.path.join(out_dir, "scores.png"), dpi=120); plt.close()

    # ---------- 7. LOSO : par participant
    if summ["protocol"] == "loso":
        subs = sorted({int(r["test_subject"]) for r in runs})
        acc = [np.mean([r["acc_trial"] for r in runs if int(r["test_subject"]) == s]) for s in subs]
        f1 = [np.mean([r["f1_trial"] for r in runs if int(r["test_subject"]) == s]) for s in subs]
        maj = [np.mean([r["acc_major"] for r in runs if int(r["test_subject"]) == s]) for s in subs]
        x = np.arange(len(subs))
        fig, ax = plt.subplots(figsize=(12, 4))
        ax.bar(x - 0.27, acc, 0.27, label="accuracy CNN", color=C_TEST)
        ax.bar(x, f1, 0.27, label="F1 CNN", color="#81c784")
        ax.bar(x + 0.27, maj, 0.27, label="accuracy classe majoritaire", color="#d0d0d0")
        ax.axhline(0.5, color="k", ls=":", lw=0.8)
        ax.set_xticks(x); ax.set_xticklabels(subs); ax.set_xlabel("participant de test")
        ax.set_ylim(0, 1.05); ax.legend(fontsize=8, ncol=3, loc="upper center", bbox_to_anchor=(0.5, -0.15))
        ax.set_title(f"LOSO – scores par participant – {summ['label']}")
        plt.tight_layout(); plt.savefig(os.path.join(out_dir, "par_participant.png"), dpi=120); plt.close()

    # ---------- 8. rapport
    lines = [f"# {name}", "", f"{summ['n_runs']} entraînements, {summ['duration_min']} min", "",
             "| Métrique | Moyenne | Écart-type |", "| --- | --- | --- |"]
    for k, lab in [("acc_img", "Accuracy par image"), ("f1_img", "F1 macro par image"),
                   ("acc_trial", "Accuracy par essai"), ("f1_trial", "F1 macro par essai"),
                   ("auc_trial", "AUC par essai"), ("acc_major", "Classe majoritaire (acc)"),
                   ("f1_major", "Classe majoritaire (F1)")]:
        lines.append(f"| {lab} | {summ[k]['mean']:.3f} | {summ[k]['std']:.3f} |")
    lines += ["", f"Meilleure epoch : médiane {int(np.median(best_ep))} (min {min(best_ep)}, max {max(best_ep)})"]
    open(os.path.join(out_dir, "rapport.md"), "w").write("\n".join(lines) + "\n")
    print(f"Figures enregistrées dans {out_dir}/")


# ====================================================================== comparaison
def compare_all(root):
    exps = sorted(e for e in os.listdir(root) if os.path.exists(os.path.join(root, e, "summary.json")))
    if not exps:
        return
    S = [json.load(open(os.path.join(root, e, "summary.json"))) for e in exps]
    rows = [["expérience", "entraînements", "acc essai", "F1 essai", "AUC essai",
             "acc majoritaire", "F1 majoritaire"]]
    for e, s in zip(exps, S):
        rows.append([e, s["n_runs"]] + [f"{s[k]['mean']:.3f} ± {s[k]['std']:.3f}"
                                        for k in ["acc_trial", "f1_trial", "auc_trial", "acc_major", "f1_major"]])
    with open(os.path.join(root, "tableau_resultats.csv"), "w") as fh:
        for r in rows:
            fh.write(",".join(str(c) for c in r) + "\n")
    md = ["| " + " | ".join(rows[0]) + " |", "|" + " --- |" * len(rows[0])]
    md += ["| " + " | ".join(str(c) for c in r) + " |" for r in rows[1:]]
    open(os.path.join(root, "tableau_resultats.md"), "w").write("\n".join(md) + "\n")

    fig, ax = plt.subplots(1, 2, figsize=(max(8, 2.2 * len(exps)), 4.2))
    x = np.arange(len(exps))
    for a, k, kref, title in [(ax[0], "f1_trial", "f1_major", "F1 macro par essai"),
                              (ax[1], "auc_trial", None, "AUC par essai")]:
        a.bar(x, [s[k]["mean"] for s in S], yerr=[s[k]["std"] for s in S], capsize=4, color=C_TEST,
              label="CNN")
        if kref:
            a.scatter(x, [s[kref]["mean"] for s in S], marker="_", s=600, color="k", zorder=3,
                      label="classe majoritaire")
        a.axhline(0.5, color=C_REF, ls=":", lw=1)
        a.set_xticks(x); a.set_xticklabels([e.replace("_", "\n") for e in exps])
        a.set_ylim(0, 1.15); a.set_yticks(np.arange(0, 1.01, 0.2)); a.set_title(title)
        a.legend(fontsize=8, loc="upper right", ncol=2)
    fig.suptitle("Comparaison des expériences (moyenne ± écart-type)", fontsize=12)
    plt.tight_layout(); plt.savefig(os.path.join(root, "comparaison.png"), dpi=120); plt.close()
    print(f"Comparaison de {len(exps)} expériences : {root}/comparaison.png, tableau_resultats.md")


if __name__ == "__main__":
    path = sys.argv[1] if len(sys.argv) > 1 else "results"
    if os.path.exists(os.path.join(path, "summary.json")):
        plot_experiment(path)
    else:
        for e in sorted(os.listdir(path)):
            if os.path.exists(os.path.join(path, e, "summary.json")):
                plot_experiment(os.path.join(path, e))
        compare_all(path)
