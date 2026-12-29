"""
Exploration de la base DREAMER (fichier DREAMER.mat)
Usage :  python explore_dreamer.py chemin/vers/DREAMER.mat

Ce que fait le script :
  1. charge le fichier et affiche les infos générales (fréquences, électrodes...)
  2. affiche la forme des signaux EEG / ECG d'un essai
  3. construit un tableau des labels (23 participants x 18 films) -> labels_dreamer.csv
  4. binarise les scores (<=3 = bas, >3 = haut, comme dans l'article) et affiche l'équilibre des classes
  5. trace l'EEG (14 électrodes) d'un essai -> eeg_exemple.png

Dépendances : pip install scipy numpy pandas matplotlib
"""
import sys
import numpy as np
import pandas as pd
import matplotlib.pyplot as plt
from scipy.io import loadmat

path = sys.argv[1] if len(sys.argv) > 1 else "DREAMER.mat"
print(f"Chargement de {path} ... (peut prendre un peu de temps)")
mat = loadmat(path, squeeze_me=True, struct_as_record=False)
D = mat["DREAMER"]

# ---------- 1. Infos générales ----------
fs_eeg = int(D.EEG_SamplingRate)
fs_ecg = int(D.ECG_SamplingRate)
electrodes = list(D.EEG_Electrodes)
n_subj = int(D.noOfSubjects)
n_vid = int(D.noOfVideoSequences)
print("\n=== Infos générales ===")
print(f"Participants : {n_subj} | Films : {n_vid}")
print(f"EEG : {fs_eeg} Hz, {len(electrodes)} électrodes -> {electrodes}")
print(f"ECG : {fs_ecg} Hz")

# ---------- 2. Forme des signaux ----------
s0 = D.Data[0]
eeg_trial = s0.EEG.stimuli[0]      # (échantillons, 14)
eeg_base = s0.EEG.baseline[0]      # (échantillons, 14)
ecg_trial = s0.ECG.stimuli[0]      # (échantillons, 2)
print("\n=== Participant 1, film 1 ===")
print(f"EEG stimuli  : {eeg_trial.shape}  (~{eeg_trial.shape[0]/fs_eeg:.0f} s)")
print(f"EEG baseline : {eeg_base.shape}  (~{eeg_base.shape[0]/fs_eeg:.0f} s)")
print(f"ECG stimuli  : {ecg_trial.shape}  (~{ecg_trial.shape[0]/fs_ecg:.0f} s)")

durees = [D.Data[0].EEG.stimuli[v].shape[0] / fs_eeg for v in range(n_vid)]
print("Durée de chaque film (s) :", [round(d) for d in durees])

# ---------- 3. Tableau des labels ----------
rows = []
for s in range(n_subj):
    sd = D.Data[s]
    for v in range(n_vid):
        rows.append({
            "participant": s + 1,
            "film": v + 1,
            "age": sd.Age,
            "genre": sd.Gender,
            "valence": int(sd.ScoreValence[v]),
            "arousal": int(sd.ScoreArousal[v]),
            "dominance": int(sd.ScoreDominance[v]),
            "duree_s": sd.EEG.stimuli[v].shape[0] / fs_eeg,
        })
labels = pd.DataFrame(rows)
labels.to_csv("labels_dreamer.csv", index=False)
print(f"\n=== Labels : {len(labels)} essais -> labels_dreamer.csv ===")

# ---------- 4. Équilibre des classes ----------
print("\nRépartition des notes (1 à 5) :")
for dim in ["valence", "arousal", "dominance"]:
    print(f"  {dim:<9}", labels[dim].value_counts().sort_index().to_dict())

print("\nBinarisation (<=3 bas, >3 haut) :")
for dim in ["valence", "arousal", "dominance"]:
    haut = (labels[dim] > 3).mean()
    print(f"  {dim:<9} bas = {1-haut:.0%} | haut = {haut:.0%}")

# ---------- 5. Tracé d'un essai EEG (60 dernières secondes) ----------
seg = eeg_trial[-60 * fs_eeg:]
t = np.arange(seg.shape[0]) / fs_eeg
fig, ax = plt.subplots(figsize=(12, 8))
offset = 0
for i, name in enumerate(electrodes):
    x = seg[:, i] - seg[:, i].mean()
    ax.plot(t, x + offset, lw=0.5)
    ax.text(-1, offset, name, ha="right", va="center", fontsize=8)
    offset += 4 * x.std() if x.std() > 0 else 50
ax.set_xlabel("Temps (s)")
ax.set_yticks([])
ax.set_title("EEG brut – participant 1, film 1 (60 dernières secondes)")
plt.tight_layout()
plt.savefig("eeg_exemple.png", dpi=120)
print("\nFigure enregistrée : eeg_exemple.png")
