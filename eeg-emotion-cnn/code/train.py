"""
ÉTAPE 2 — Entraînement et évaluation du CNN

Usage :
    python train.py --label valence                        # protocole par essai, 5 graines
    python train.py --label arousal --seeds 3
    python train.py --label valence --protocol loso        # indépendant du sujet (23 plis)

Protocoles (aucune fuite : toutes les images d'un film restent du même côté) :
  trial : dépendant du sujet. Pour CHAQUE participant, --test-trials films en test,
          --val-trials en validation, le reste en entraînement.
  loso  : Leave-One-Subject-Out. Test = 1 participant entier ; validation = 10 % des films
          des 22 autres ; répété pour les 23 participants.

Critères d'apprentissage :
  - ce que le réseau MINIMISE : la cross-entropy pondérée par classe (sur le train)
  - comment : Adam + weight decay ; le pas d'apprentissage est divisé par 2 quand le F1 de
    validation stagne 4 epochs (ReduceLROnPlateau)
  - QUAND on s'arrête et QUEL modèle on garde : le meilleur F1 macro de validation
    (à égalité : la plus petite perte de validation) ; arrêt après --patience epochs sans progrès

Options contre le sur-apprentissage (désactivées par défaut = version d'origine) :
  --drop2d 0.2      éteint des cartes de motifs entières après chaque bloc
  --decoupled-wd    AdamW : weight decay séparé du gradient (à utiliser avec --wd 0.01)
  --augment         modifie au hasard les images du train : bruit, bandes de fréquences,
                    instants ou électrodes masqués
  --norm participant  z-score propre à chaque personne. En LOSO, il utilise les enregistrements
                    de la personne testée, mais JAMAIS ses notes (labels)
  --val persons     (LOSO) validation sur 4 personnes entières au lieu de films isolés
  --select loss     garde l'epoch à la plus petite perte de validation au lieu du meilleur F1

Sorties dans results/<label>_<protocole>/ :
  runs.csv          une ligne par entraînement (scores test, meilleure epoch, ...)
  histories.json    toutes les courbes d'apprentissage, epoch par epoch, pour chaque entraînement
  predictions.csv   probabilité prédite pour chaque essai de test (ROC, analyses)
  summary.json      moyennes ± écarts-types + tous les réglages
  + toutes les figures (produites par visualize_results.py, appelé automatiquement)
"""
import argparse
import json
import os
import time

import numpy as np
import torch
import torch.nn as nn
from torch.utils.data import DataLoader, TensorDataset

from model import SpectroCNN
from metrics import accuracy, f1_macro, confusion, roc_auc

ap = argparse.ArgumentParser()
ap.add_argument("--data", default="dreamer_spectro.npz")
ap.add_argument("--label", default="valence", choices=["valence", "arousal", "dominance"])
ap.add_argument("--protocol", default="trial", choices=["trial", "loso"])
ap.add_argument("--seeds", type=int, default=None, help="défaut : 5 (trial) / 1 (loso)")
ap.add_argument("--test-trials", type=int, default=4)
ap.add_argument("--val-trials", type=int, default=2)
ap.add_argument("--epochs", type=int, default=60)
ap.add_argument("--patience", type=int, default=12)
ap.add_argument("--batch", type=int, default=64)
ap.add_argument("--lr", type=float, default=1e-3)
ap.add_argument("--wd", type=float, default=1e-4)
ap.add_argument("--dropout", type=float, default=0.5)
ap.add_argument("--width", type=int, default=32)
ap.add_argument("--drop2d", type=float, default=0.0)
ap.add_argument("--decoupled-wd", action="store_true")
ap.add_argument("--augment", action="store_true")
ap.add_argument("--norm", default="global", choices=["global", "participant"])
ap.add_argument("--val", default="films", choices=["films", "persons"])
ap.add_argument("--select", default="f1", choices=["f1", "loss"])
ap.add_argument("--threads", type=int, default=0, help="nombre de coeurs CPU (0 = automatique)")
ap.add_argument("--out", default="results")
ap.add_argument("--no-plots", action="store_true")
args = ap.parse_args()
if args.seeds is None:
    args.seeds = 5 if args.protocol == "trial" else 1

if args.val == "persons" and args.protocol != "loso":
    ap.error("--val persons n'a de sens qu'avec --protocol loso")
if args.threads:
    torch.set_num_threads(args.threads)

device = "cuda" if torch.cuda.is_available() else ("mps" if torch.backends.mps.is_available() else "cpu")
out_dir = os.path.join(args.out, f"{args.label}_{args.protocol}")
os.makedirs(out_dir, exist_ok=True)

# ------------------------------------------------------------------ données
d = np.load(args.data, allow_pickle=True)
X = d["X"]
y = d[f"y_{args.label}"].astype(np.int64)
subject, trial = d["subject"], d["trial"]
trial_key = subject * 100 + trial                          # identifiant unique d'un essai
print(f"Données : {X.shape} | label = {args.label} | classe haute = {y.mean():.0%} | device = {device}")


# ------------------------------------------------------------------ découpages sans fuite
def split_trial(rng):
    """Par participant : test_trials films en test, val_trials en validation, le reste en train."""
    tr, va, te = [], [], []
    for s in np.unique(subject):
        films = rng.permutation(np.unique(trial[subject == s]))
        te_f = films[:args.test_trials]
        va_f = films[args.test_trials:args.test_trials + args.val_trials]
        m = subject == s
        te.append(np.where(m & np.isin(trial, te_f))[0])
        va.append(np.where(m & np.isin(trial, va_f))[0])
        tr.append(np.where(m & ~np.isin(trial, np.r_[te_f, va_f]))[0])
    return np.concatenate(tr), np.concatenate(va), np.concatenate(te)


def split_loso(test_subject, rng):
    te = np.where(subject == test_subject)[0]
    if args.val == "persons":                              # 4 personnes entières en validation
        others = np.unique(subject[subject != test_subject])
        va_s = rng.choice(others, size=4, replace=False)
        va = np.where(np.isin(subject, va_s))[0]
        tr = np.where((subject != test_subject) & ~np.isin(subject, va_s))[0]
        return tr, va, te
    rest_keys = np.unique(trial_key[subject != test_subject])
    va_keys = rng.choice(rest_keys, size=max(1, int(0.1 * len(rest_keys))), replace=False)
    va = np.where((subject != test_subject) & np.isin(trial_key, va_keys))[0]
    tr = np.where((subject != test_subject) & ~np.isin(trial_key, va_keys))[0]
    return tr, va, te


def check_no_leak(*idx_sets):
    keys = [set(trial_key[i]) for i in idx_sets]
    for i in range(len(keys)):
        for j in range(i + 1, len(keys)):
            assert not (keys[i] & keys[j]), "FUITE : un essai est dans deux ensembles !"


# ------------------------------------------------------------------ outils
def predict(model, Xn, yn, loss_fn):
    """Probabilités de la classe 1 + perte moyenne, sans mise à jour des poids."""
    model.eval()
    probs, tot = [], 0.0
    with torch.no_grad():
        for i in range(0, len(Xn), 512):
            xb = torch.from_numpy(Xn[i:i + 512]).to(device)
            yb = torch.from_numpy(yn[i:i + 512]).to(device)
            logits = model(xb)
            tot += loss_fn(logits, yb).item() * len(yb)
            probs.append(torch.softmax(logits, dim=1)[:, 1].cpu().numpy())
    return np.concatenate(probs), tot / len(yn)


def per_trial(keys, y_true, proba):
    """Agrège les images d'un même film : moyenne des probabilités."""
    uk = np.unique(keys)
    yt = np.array([y_true[keys == k][0] for k in uk])
    pt = np.array([proba[keys == k].mean() for k in uk])
    return uk, yt, pt


def normalize(tr, va, te):
    """z-score par (électrode, fréquence). Aucun label n'est utilisé."""
    if args.norm == "global":
        mu = X[tr].mean(axis=(0, 3), keepdims=True)
        sd = X[tr].std(axis=(0, 3), keepdims=True) + 1e-6
        return [((X[i] - mu) / sd).astype(np.float32) for i in (tr, va, te)]
    Z = np.empty_like(X, dtype=np.float32)
    in_train = np.zeros(len(X), bool)
    in_train[tr] = True
    for s in np.unique(subject):
        mine = subject == s
        # trial : statistiques des films de train de la personne ; loso : tous ses enregistrements
        ref = mine & in_train if args.protocol == "trial" else mine
        mu = X[ref].mean(axis=(0, 3), keepdims=True)
        sd = X[ref].std(axis=(0, 3), keepdims=True) + 1e-6
        Z[mine] = (X[mine] - mu) / sd
    return [Z[i] for i in (tr, va, te)]


def augment(xb):
    """Augmentation d'un batch (n, électrodes, fréquences, instants). 0 = valeur moyenne."""
    n, E, F, T = xb.shape
    dev = xb.device
    xb = xb + 0.2 * torch.randn_like(xb)                                   # bruit
    w = torch.randint(0, 9, (n, 1), device=dev)                            # bande de 0 à 8 fréquences
    f0 = (torch.rand(n, 1, device=dev) * (F - w + 1)).long()
    f = torch.arange(F, device=dev)[None]
    keep_f = ~((f >= f0) & (f < f0 + w))
    keep_t = torch.arange(T, device=dev)[None] != torch.randint(0, T, (n, 1), device=dev)  # 1 instant
    keep_e = torch.rand(n, E, device=dev) > 0.15                           # 15 % des électrodes
    return xb * keep_f[:, None, :, None] * keep_t[:, None, None, :] * keep_e[:, :, None, None]


# ------------------------------------------------------------------ un entraînement
def run_once(tr, va, te, seed):
    check_no_leak(tr, va, te)
    torch.manual_seed(seed)
    np.random.seed(seed)

    Xtr, Xva, Xte = normalize(tr, va, te)
    ytr, yva, yte = y[tr], y[va], y[te]

    # poids de classe : n / (2 * n_c)  -> chaque classe pèse autant dans la perte
    counts = np.bincount(ytr, minlength=2)
    weights = torch.tensor(len(ytr) / (2 * np.maximum(counts, 1)), dtype=torch.float32, device=device)
    loss_fn = nn.CrossEntropyLoss(weight=weights)

    model = SpectroCNN(n_electrodes=X.shape[1], width=args.width, dropout=args.dropout,
                       drop2d=args.drop2d).to(device)
    Optim = torch.optim.AdamW if args.decoupled_wd else torch.optim.Adam
    opt = Optim(model.parameters(), lr=args.lr, weight_decay=args.wd)
    sched = torch.optim.lr_scheduler.ReduceLROnPlateau(opt, mode="max", factor=0.5, patience=4)
    g = torch.Generator().manual_seed(seed)
    loader = DataLoader(TensorDataset(torch.from_numpy(Xtr), torch.from_numpy(ytr)),
                        batch_size=args.batch, shuffle=True, generator=g)

    hist = {k: [] for k in ["loss_train", "loss_val", "acc_train", "acc_val",
                            "f1_train", "f1_val", "lr"]}
    best = (-np.inf, np.inf)            # (score de sélection, perte val)
    best_state, best_epoch, wait = None, 0, 0
    for epoch in range(args.epochs):
        model.train()
        for xb, yb in loader:
            xb, yb = xb.to(device), yb.to(device)
            if args.augment:
                xb = augment(xb)
            opt.zero_grad()
            loss_fn(model(xb), yb).backward()       # rétropropagation du gradient
            opt.step()                              # mise à jour des poids (Adam)

        p_tr, l_tr = predict(model, Xtr, ytr, loss_fn)
        p_va, l_va = predict(model, Xva, yva, loss_fn)
        f1v = f1_macro(yva, (p_va > 0.5).astype(int))
        hist["loss_train"].append(l_tr)
        hist["loss_val"].append(l_va)
        hist["acc_train"].append(accuracy(ytr, (p_tr > 0.5).astype(int)))
        hist["acc_val"].append(accuracy(yva, (p_va > 0.5).astype(int)))
        hist["f1_train"].append(f1_macro(ytr, (p_tr > 0.5).astype(int)))
        hist["f1_val"].append(f1v)
        hist["lr"].append(opt.param_groups[0]["lr"])
        score = f1v if args.select == "f1" else -l_va
        sched.step(score)

        # critère de sélection (--select), puis perte val la plus basse à égalité
        if score > best[0] or (score == best[0] and l_va < best[1]):
            best, best_epoch, wait = (score, l_va), epoch, 0
            best_state = {k: v.detach().clone() for k, v in model.state_dict().items()}
        else:
            wait += 1
            if wait >= args.patience:                # early stopping
                break
    model.load_state_dict(best_state)

    # ---- validation par essai : sert à comparer des réglages sans regarder le test
    pv, _ = predict(model, Xva, yva, loss_fn)
    _, yv_t, pv_t = per_trial(trial_key[va], yva, pv)

    # ---- test
    proba, _ = predict(model, Xte, yte, loss_fn)
    pred = (proba > 0.5).astype(int)
    uk, y_tr_, p_tr_ = per_trial(trial_key[te], yte, proba)
    pred_trial = (p_tr_ > 0.5).astype(int)
    maj = int(np.bincount(ytr).argmax())                 # référence : classe majoritaire du train

    res = dict(
        acc_img=accuracy(yte, pred), f1_img=f1_macro(yte, pred),
        acc_trial=accuracy(y_tr_, pred_trial), f1_trial=f1_macro(y_tr_, pred_trial),
        auc_trial=roc_auc(y_tr_, p_tr_),
        acc_major=accuracy(y_tr_, np.full_like(y_tr_, maj)),
        f1_major=f1_macro(y_tr_, np.full_like(y_tr_, maj)),
        best_epoch=best_epoch + 1, epochs_run=len(hist["loss_train"]), best_f1_val=hist["f1_val"][best_epoch],
        auc_val=roc_auc(yv_t, pv_t),
        n_train_img=len(tr), n_val_img=len(va), n_test_img=len(te), n_test_trials=len(uk),
    )
    preds = [dict(subject=int(k // 100), trial=int(k % 100), y_true=int(t), proba=float(p))
             for k, t, p in zip(uk, y_tr_, p_tr_)]
    hist["best_epoch"] = best_epoch + 1
    return res, hist, preds, confusion(y_tr_, pred_trial)


# ------------------------------------------------------------------ boucle principale
runs, histories, predictions = [], [], []
t0 = time.time()
plan = []
if args.protocol == "trial":
    plan = [(seed, None) for seed in range(args.seeds)]
else:
    plan = [(seed, int(s)) for seed in range(args.seeds) for s in np.unique(subject)]

for run_id, (seed, s) in enumerate(plan):
    rng = np.random.default_rng(seed if s is None else seed * 100 + s)
    tr, va, te = split_trial(rng) if s is None else split_loso(s, rng)
    res, hist, preds, cm = run_once(tr, va, te, seed)
    res.update(run=run_id, seed=seed, test_subject=s if s is not None else "")
    hist.update(run=run_id, seed=seed, test_subject=s)
    for p in preds:
        p.update(run=run_id, seed=seed)
    runs.append(res); histories.append(hist); predictions += preds
    tag = f"graine {seed}" if s is None else f"graine {seed} | participant {s:2d}"
    print(f"[{run_id + 1:2d}/{len(plan)}] {tag} : acc essai {res['acc_trial']:.1%} | "
          f"F1 essai {res['f1_trial']:.3f} | AUC {res['auc_trial']:.3f} | "
          f"majoritaire {res['acc_major']:.1%} | meilleure epoch {res['best_epoch']}/{res['epochs_run']}")

# ------------------------------------------------------------------ sauvegardes
keys = ["acc_img", "f1_img", "acc_trial", "f1_trial", "auc_trial", "acc_major", "f1_major"]
summary = {k: {"mean": float(np.nanmean([r[k] for r in runs])),
               "std": float(np.nanstd([r[k] for r in runs]))} for k in keys}
summary.update(label=args.label, protocol=args.protocol, n_runs=len(runs),
               params=vars(args), data_params=d["params"].item(),
               duration_min=round((time.time() - t0) / 60, 1))
with open(os.path.join(out_dir, "summary.json"), "w") as fh:
    json.dump(summary, fh, indent=2, default=str)
with open(os.path.join(out_dir, "histories.json"), "w") as fh:
    json.dump(histories, fh)
for name, rows in [("runs.csv", runs), ("predictions.csv", predictions)]:
    with open(os.path.join(out_dir, name), "w") as fh:
        cols = list(rows[0].keys())
        fh.write(",".join(cols) + "\n")
        for r in rows:
            fh.write(",".join(str(r[c]) for c in cols) + "\n")

print("\n================ RÉSUMÉ ================")
print(f"{args.label} – protocole {args.protocol} – {len(runs)} entraînements – "
      f"{summary['duration_min']} min")
names = {"acc_img": "Accuracy par image", "f1_img": "F1 macro par image",
         "acc_trial": "Accuracy par essai", "f1_trial": "F1 macro par essai",
         "auc_trial": "AUC par essai", "acc_major": "Classe majoritaire (acc)",
         "f1_major": "Classe majoritaire (F1)"}
for k in keys:
    print(f"  {names[k]:<26} {summary[k]['mean']:.3f} ± {summary[k]['std']:.3f}")
print("  Article DREAMER (SVM, par essai) : acc ≈ 0.62")

if not args.no_plots:
    from visualize_results import plot_experiment
    plot_experiment(out_dir)
print(f"\nRésultats et figures dans : {out_dir}/")
