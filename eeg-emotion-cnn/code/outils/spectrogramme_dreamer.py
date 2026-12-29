"""
Spectrogramme EEG d'un essai DREAMER : baseline (repos) vs film, et la variation entre les deux.

Usage :
    python spectrogramme_dreamer.py DREAMER.mat                 # participant 1, film 1, électrode O1
    python spectrogramme_dreamer.py DREAMER.mat 3 7 F4          # participant 3, film 7, électrode F4

Sortie : spectrogramme_P{p}_F{f}_{electrode}.png avec 3 graphiques :
    1. spectrogramme de la baseline
    2. spectrogramme du film entier (zone des 60 dernières secondes marquée)
    3. variation = film - spectre moyen de la baseline (en dB)
"""
import sys
import numpy as np
import matplotlib.pyplot as plt
from scipy.io import loadmat
from scipy.signal import butter, filtfilt, spectrogram

# ---------------------------------------------------------------- paramètres
path = sys.argv[1] if len(sys.argv) > 1 else "DREAMER.mat"
p = int(sys.argv[2]) if len(sys.argv) > 2 else 1          # participant (1 à 23)
v = int(sys.argv[3]) if len(sys.argv) > 3 else 1          # film (1 à 18)
elec = sys.argv[4] if len(sys.argv) > 4 else "O1"         # électrode
F_MIN, F_MAX = 4, 45                                       # bande de fréquences affichée (Hz)

# ---------------------------------------------------------------- 1. chargement
D = loadmat(path, squeeze_me=True, struct_as_record=False)["DREAMER"]
fs = int(D.EEG_SamplingRate)                               # 128 Hz
electrodes = list(D.EEG_Electrodes)
i = electrodes.index(elec)                                 # numéro de colonne de l'électrode

sd = D.Data[p - 1]                                         # en Python on compte à partir de 0
base = np.asarray(sd.EEG.baseline[v - 1], dtype=float)     # (≈7808, 14)  repos
stim = np.asarray(sd.EEG.stimuli[v - 1], dtype=float)      # (N, 14)      film

# ---------------------------------------------------------------- 2. prétraitement
def car(x):
    """Common Average Reference : à chaque instant, on retire la moyenne des 14 électrodes."""
    return x - x.mean(axis=1, keepdims=True)

def bandpass(x, low=4, high=45, order=4):
    """Filtre passe-bande Butterworth ; filtfilt = sans décalage temporel."""
    b, a = butter(order, [low / (fs / 2), high / (fs / 2)], btype="band")
    return filtfilt(b, a, x, axis=0)

# même traitement pour la baseline et le film (sinon la comparaison n'a pas de sens)
base_f = bandpass(car(base))[:, i]                         # 1 électrode → vecteur
stim_f = bandpass(car(stim))[:, i]

# ---------------------------------------------------------------- 3. spectrogrammes
# Une transformée de Fourier par intervalle de 1 s (nperseg=128),
# les intervalles se chevauchent de 0,5 s (noverlap=64).
def spectro(x):
    f, t, Sxx = spectrogram(x, fs=fs, nperseg=fs, noverlap=fs // 2)
    keep = (f >= F_MIN) & (f <= F_MAX)                     # on garde 4-45 Hz
    return f[keep], t, Sxx[keep, :]                        # Sxx : (fréquences, intervalles)

f, t_b, S_b = spectro(base_f)
_, t_s, S_s = spectro(stim_f)

S_b_db = 10 * np.log10(S_b + 1e-12)                        # en décibels (log), +1e-12 évite log(0)
S_s_db = 10 * np.log10(S_s + 1e-12)

# spectre moyen de la baseline : la "référence de repos", une valeur par fréquence
ref_db = S_b_db.mean(axis=1, keepdims=True)                # (fréquences, 1)
variation_db = S_s_db - ref_db                             # > 0 : plus de puissance que au repos

print(f"Participant {p}, film {v}, électrode {elec}")
print(f"  baseline : {len(base_f)/fs:.0f} s  -> spectrogramme {S_b.shape} (fréquences, intervalles)")
print(f"  film     : {len(stim_f)/fs:.0f} s  -> spectrogramme {S_s.shape}")
print(f"  notes : valence={sd.ScoreValence[v-1]}, arousal={sd.ScoreArousal[v-1]}, "
      f"dominance={sd.ScoreDominance[v-1]}")

# ---------------------------------------------------------------- 4. affichage
fig, ax = plt.subplots(3, 1, figsize=(13, 11),
                       gridspec_kw={"height_ratios": [1, 1.6, 1.6]})
vmin, vmax = np.percentile(np.c_[S_b_db, S_s_db], [2, 98])  # même échelle de couleur pour 1 et 2

m = ax[0].pcolormesh(t_b, f, S_b_db, shading="auto", cmap="viridis", vmin=vmin, vmax=vmax)
ax[0].set_title(f"1. Baseline (repos) – électrode {elec}")
fig.colorbar(m, ax=ax[0], label="Puissance (dB)")

m = ax[1].pcolormesh(t_s, f, S_s_db, shading="auto", cmap="viridis", vmin=vmin, vmax=vmax)
ax[1].axvline(t_s[-1] - 60, color="red", lw=2, label="début des 60 dernières s")
ax[1].set_title("2. Film complet")
ax[1].legend(loc="upper right")
fig.colorbar(m, ax=ax[1], label="Puissance (dB)")

lim = np.percentile(np.abs(variation_db), 98)
m = ax[2].pcolormesh(t_s, f, variation_db, shading="auto", cmap="RdBu_r", vmin=-lim, vmax=lim)
ax[2].axvline(t_s[-1] - 60, color="black", lw=2)
ax[2].set_title("3. Variation : film − spectre moyen de la baseline  (rouge = plus qu'au repos, bleu = moins)")
fig.colorbar(m, ax=ax[2], label="Variation (dB)")

for a in ax:
    for fb in (8, 13, 30):                                 # limites des bandes thêta|alpha|bêta|gamma
        a.axhline(fb, color="white" if a is not ax[2] else "gray", lw=0.6, ls="--")
    a.set_ylabel("Fréquence (Hz)")
ax[2].set_xlabel("Temps (s)")

fig.suptitle(f"Participant {p} – film {v} – {elec}   "
             f"(valence {sd.ScoreValence[v-1]}, arousal {sd.ScoreArousal[v-1]})", fontsize=13)
plt.tight_layout()
out = f"spectrogramme_P{p}_F{v}_{elec}.png"
plt.savefig(out, dpi=120)
print(f"Image enregistrée : {out}")
plt.show()
