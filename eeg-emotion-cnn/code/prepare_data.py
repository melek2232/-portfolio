"""
ÉTAPE 1 — Préparation des données : DREAMER.mat  ->  images spectrogrammes pour le CNN

Usage :
    python prepare_data.py DREAMER.mat
    python prepare_data.py DREAMER.mat --fft 2 --crop 4      # autres réglages

Pipeline appliqué à chaque essai (participant s, film v) :
    1. garder les LAST_S dernières secondes du film (60 s par défaut)
    2. CAR (Common Average Reference) sur film et baseline
    3. filtre passe-bande Butterworth 4-45 Hz, phase nulle (filtfilt)
    4. spectrogramme de chaque électrode (fenêtre FFT de FFT_S s, chevauchement OVERLAP)
    5. passage en dB
    6. normalisation par la baseline : on soustrait le spectre moyen du repos
       (pour chaque électrode et chaque fréquence)
    7. découpage en images de CROP_S secondes, sans recouvrement

Sortie : dreamer_spectro.npz
    X            (N, 14, F, T) float32   images  (électrodes, fréquences, instants)
    y_valence    (N,) 0/1                note > 3 -> 1
    y_arousal    (N,) 0/1
    y_dominance  (N,) 0/1
    subject      (N,) 1..23
    trial        (N,) 1..18
    freqs        (F,)  fréquences (Hz)
    electrodes   (14,) noms
    params       dict  réglages utilisés (pour le rapport)
"""
import argparse
import numpy as np
from scipy.io import loadmat
from scipy.signal import butter, filtfilt, spectrogram

ap = argparse.ArgumentParser()
ap.add_argument("mat", nargs="?", default="DREAMER.mat")
ap.add_argument("--last", type=float, default=60, help="secondes gardées à la fin du film")
ap.add_argument("--fft", type=float, default=1.0, help="fenêtre FFT (s)")
ap.add_argument("--overlap", type=float, default=0.5, help="chevauchement (0 à 0.9)")
ap.add_argument("--crop", type=float, default=4.0, help="durée d'une image (s)")
ap.add_argument("--fmin", type=float, default=4)
ap.add_argument("--fmax", type=float, default=45)
ap.add_argument("--threshold", type=float, default=3, help="note <= seuil -> classe 0")
ap.add_argument("--out", default="dreamer_spectro.npz")
args = ap.parse_args()

print(f"Chargement de {args.mat} ...")
D = loadmat(args.mat, squeeze_me=True, struct_as_record=False)["DREAMER"]
fs = int(D.EEG_SamplingRate)
electrodes = np.array(list(D.EEG_Electrodes))
n_subj, n_vid = int(D.noOfSubjects), int(D.noOfVideoSequences)

nperseg = int(args.fft * fs)
noverlap = int(nperseg * args.overlap)
step_s = (nperseg - noverlap) / fs
cols_per_crop = int(round(args.crop / step_s))
b, a = butter(4, [args.fmin / (fs / 2), args.fmax / (fs / 2)], btype="band")


def clean(x):
    """CAR + passe-bande. x : (temps, 14)"""
    x = np.asarray(x, dtype=float)
    x = x - x.mean(axis=1, keepdims=True)
    return filtfilt(b, a, x, axis=0)


def spectro_db(x):
    """x : (temps, 14) -> f (F,), S (14, F, T) en dB"""
    f, _, S = spectrogram(x.T, fs=fs, window="hann", nperseg=nperseg, noverlap=noverlap)
    keep = (f >= args.fmin) & (f <= args.fmax)
    return f[keep], 10 * np.log10(S[:, keep, :] + 1e-12)


X, yv, ya, yd, subj, trial = [], [], [], [], [], []
freqs = None
for s in range(n_subj):
    sd = D.Data[s]
    for v in range(n_vid):
        stim = clean(sd.EEG.stimuli[v])[-int(args.last * fs):]
        base = clean(sd.EEG.baseline[v])

        freqs, S_stim = spectro_db(stim)               # (14, F, T)
        _, S_base = spectro_db(base)
        ref = S_base.mean(axis=2, keepdims=True)        # profil de repos (14, F, 1)
        var = S_stim - ref                              # variation / repos

        n_crops = var.shape[2] // cols_per_crop
        var = var[:, :, :n_crops * cols_per_crop]
        crops = var.reshape(14, len(freqs), n_crops, cols_per_crop).transpose(2, 0, 1, 3)

        X.append(crops)
        n = len(crops)
        yv += [int(sd.ScoreValence[v] > args.threshold)] * n
        ya += [int(sd.ScoreArousal[v] > args.threshold)] * n
        yd += [int(sd.ScoreDominance[v] > args.threshold)] * n
        subj += [s + 1] * n
        trial += [v + 1] * n
    print(f"  participant {s + 1:2d}/{n_subj} traité")

X = np.concatenate(X).astype(np.float32)
params = dict(last_s=args.last, fft_s=args.fft, overlap=args.overlap, crop_s=args.crop,
              fmin=args.fmin, fmax=args.fmax, threshold=args.threshold, fs=fs,
              delta_f=fs / nperseg, step_s=step_s)
np.savez_compressed(args.out, X=X, y_valence=np.array(yv), y_arousal=np.array(ya),
                    y_dominance=np.array(yd), subject=np.array(subj), trial=np.array(trial),
                    freqs=freqs, electrodes=electrodes, params=params)

assert np.isfinite(X).all(), "valeurs non finies dans X !"
print(f"\nImages : {X.shape}  (N, électrodes, fréquences, instants)")
print(f"Images par essai : {X.shape[0] // (n_subj * n_vid)}   Δf = {fs/nperseg:.2f} Hz   "
      f"pas = {step_s:.2f} s")
for k, y in [("valence", yv), ("arousal", ya), ("dominance", yd)]:
    print(f"  {k:<10} classe haute = {np.mean(y):.0%}")
print(f"Sauvegardé : {args.out}")
