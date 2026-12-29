"""
Métriques de classification binaire, écrites en NumPy pour être lues et comprises
(résultats identiques à scikit-learn).
"""
import numpy as np


def confusion(y_true, y_pred):
    """cm[i, j] = nombre d'exemples de vraie classe i prédits j."""
    cm = np.zeros((2, 2), dtype=int)
    for t, p in zip(y_true, y_pred):
        cm[int(t), int(p)] += 1
    return cm


def accuracy(y_true, y_pred):
    return float(np.mean(np.asarray(y_true) == np.asarray(y_pred)))


def f1_macro(y_true, y_pred):
    """Moyenne des F1 des deux classes. F1 = 2·précision·rappel / (précision + rappel)."""
    cm = confusion(y_true, y_pred)
    f1s = []
    for c in (0, 1):
        tp = cm[c, c]
        precision = tp / cm[:, c].sum() if cm[:, c].sum() else 0.0
        recall = tp / cm[c, :].sum() if cm[c, :].sum() else 0.0
        f1s.append(2 * precision * recall / (precision + recall) if precision + recall else 0.0)
    return float(np.mean(f1s))


def roc_auc(y_true, score):
    """Aire sous la courbe ROC = probabilité qu'un exemple positif tiré au hasard ait un score
    plus élevé qu'un exemple négatif tiré au hasard (statistique de Mann-Whitney)."""
    y_true, score = np.asarray(y_true), np.asarray(score)
    pos, neg = score[y_true == 1], score[y_true == 0]
    if len(pos) == 0 or len(neg) == 0:
        return float("nan")                       # une seule classe : AUC non définie
    greater = (pos[:, None] > neg[None, :]).sum()
    ties = (pos[:, None] == neg[None, :]).sum()
    return float((greater + 0.5 * ties) / (len(pos) * len(neg)))


def roc_curve(y_true, score):
    """Points (taux de faux positifs, taux de vrais positifs) pour tous les seuils."""
    y_true, score = np.asarray(y_true), np.asarray(score)
    order = np.argsort(-score)
    y_sorted = y_true[order]
    tp = np.r_[0, np.cumsum(y_sorted == 1)]
    fp = np.r_[0, np.cumsum(y_sorted == 0)]
    return fp / max(fp[-1], 1), tp / max(tp[-1], 1)
