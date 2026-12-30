"""
Interface interactive : spectrogramme EEG de DREAMER avec réglages en direct.

Usage :  python interface_spectrogramme.py DREAMER.mat

Curseurs :
  - Participant, Film, Électrode
  - Fenêtre FFT (s)        : longueur de l'intervalle sur lequel on calcule chaque transformée de Fourier
  - Chevauchement (%)      : recouvrement entre deux fenêtres FFT successives
  - Début vue / Largeur vue (s) : la portion du film affichée (zoom temporel)
Boutons :
  - Affichage : puissance brute (dB) ou variation par rapport au repos (dB)

Graphiques :
  1. Signal filtré (4-45 Hz) de l'électrode sur la portion affichée, avec les 3 premières
     fenêtres FFT dessinées -> on VOIT leur longueur et leur chevauchement
  2. Spectrogramme du film (zone des 60 dernières secondes en pointillés)
  3. Spectre moyen : baseline (repos) vs 60 dernières s du film

Dépendances : pip install numpy scipy matplotlib
"""
import sys
import numpy as np
import matplotlib.pyplot as plt
from matplotlib.widgets import Slider, RadioButtons
from matplotlib.patches import Rectangle
from scipy.io import loadmat
from scipy.signal import butter, filtfilt, spectrogram

F_MIN, F_MAX = 4, 45

# ============================================================ données
path = sys.argv[1] if len(sys.argv) > 1 else "DREAMER.mat"
print(f"Chargement de {path} ...")
D = loadmat(path, squeeze_me=True, struct_as_record=False)["DREAMER"]
fs = int(D.EEG_SamplingRate)
ELEC = list(D.EEG_Electrodes)
N_SUBJ, N_VID = int(D.noOfSubjects), int(D.noOfVideoSequences)
b_filt, a_filt = butter(4, [F_MIN / (fs / 2), F_MAX / (fs / 2)], btype="band")

_cache = {}


def get_trial(p, v):
    """Baseline et film du participant p, film v : CAR + filtre 4-45 Hz (mis en cache)."""
    if (p, v) not in _cache:
        sd = D.Data[p - 1]
        out = []
        for x in (sd.EEG.baseline[v - 1], sd.EEG.stimuli[v - 1]):
            x = np.asarray(x, dtype=float)
            x = x - x.mean(axis=1, keepdims=True)          # CAR
            out.append(filtfilt(b_filt, a_filt, x, axis=0))  # passe-bande, phase nulle
        scores = (sd.ScoreValence[v - 1], sd.ScoreArousal[v - 1], sd.ScoreDominance[v - 1])
        _cache[(p, v)] = (out[0], out[1], scores)
    return _cache[(p, v)]


def spectro_db(x, nperseg, noverlap):
    f, t, S = spectrogram(x, fs=fs, nperseg=nperseg, noverlap=noverlap)
    keep = (f >= F_MIN) & (f <= F_MAX)
    return f[keep], t, 10 * np.log10(S[keep] + 1e-12)


# ============================================================ fenêtre et axes
fig = plt.figure(figsize=(14, 10))
fig.canvas.manager.set_window_title("DREAMER – spectrogramme interactif")
ax_sig = fig.add_axes([0.07, 0.74, 0.62, 0.20])
ax_spec = fig.add_axes([0.07, 0.42, 0.62, 0.27])
cax = fig.add_axes([0.70, 0.42, 0.012, 0.27])
ax_psd = fig.add_axes([0.79, 0.42, 0.19, 0.52])
info = fig.text(0.79, 0.31, "", fontsize=10, family="monospace", va="top")

def slider(y, label, vmin, vmax, vinit, step):
    ax = fig.add_axes([0.16, y, 0.45, 0.025])
    return Slider(ax, label, vmin, vmax, valinit=vinit, valstep=step)

s_p     = slider(0.30, "Participant",        1, N_SUBJ, 1, 1)
s_v     = slider(0.26, "Film",               1, N_VID,  1, 1)
s_e     = slider(0.22, "Électrode",          0, len(ELEC) - 1, ELEC.index("O1"), 1)
s_win   = slider(0.16, "Fenêtre FFT (s)",    0.25, 4.0, 1.0, 0.25)
s_ov    = slider(0.12, "Chevauchement (%)",  0, 90, 50, 5)
s_start = slider(0.06, "Début vue (s)",      0, 400, 0, 1)
s_width = slider(0.02, "Largeur vue (s)",    5, 400, 60, 1)

ax_mode = fig.add_axes([0.67, 0.02, 0.10, 0.10])
r_mode = RadioButtons(ax_mode, ["Puissance (dB)", "Variation / repos"])
ax_mode.set_title("Affichage", fontsize=9)


# ============================================================ mise à jour
def update(_=None):
    p, v, e = int(s_p.val), int(s_v.val), int(s_e.val)
    s_e.valtext.set_text(ELEC[e])                     # afficher le nom, pas le numéro

    base, stim, (val, aro, dom) = get_trial(p, v)
    xb, xs = base[:, e], stim[:, e]
    dur = len(xs) / fs

    nperseg = int(s_win.val * fs)
    noverlap = min(int(nperseg * s_ov.val / 100), nperseg - 1)
    step = nperseg - noverlap

    # portion affichée (bornée à la durée du film)
    width = min(s_width.val, dur)
    start = min(s_start.val, max(dur - width, 0))
    t0, t1 = start, start + width
    # adapter les curseurs à la durée de ce film et afficher les valeurs réellement utilisées
    s_width.valmax = dur
    s_width.ax.set_xlim(s_width.valmin, dur)
    s_width.valtext.set_text(f"{width:.0f}")
    s_start.valmax = max(dur - width, 1e-6)
    s_start.ax.set_xlim(0, s_start.valmax)
    s_start.valtext.set_text(f"{start:.0f}")

    # ---------- 1. signal + fenêtres FFT
    ax_sig.clear()
    i0, i1 = int(t0 * fs), int(t1 * fs)
    tt = np.arange(i0, i1) / fs
    ax_sig.plot(tt, xs[i0:i1], lw=0.5, color="k")
    amp = np.percentile(np.abs(xs[i0:i1]), 99) if i1 > i0 else 1
    colors = ["tab:red", "tab:blue", "tab:green"]
    for k in range(3):                                # 3 premières fenêtres de la vue
        a = t0 + k * step / fs
        ax_sig.add_patch(Rectangle((a, -amp * (1 - 0.15 * k)), nperseg / fs,
                                   2 * amp * (1 - 0.15 * k), fill=True, alpha=0.15,
                                   color=colors[k], lw=1.5))
    ax_sig.set_xlim(t0, t1)
    ax_sig.set_ylim(-1.2 * amp, 1.2 * amp)
    ax_sig.set_ylabel("µV (filtré)")
    ax_sig.set_title(f"Signal {ELEC[e]} – participant {p}, film {v}   "
                     f"(rectangles = 3 premières fenêtres FFT)", fontsize=10)

    # ---------- 2. spectrogramme
    f, ts, Ss = spectro_db(xs, nperseg, noverlap)
    _, _, Sb = spectro_db(xb, nperseg, noverlap)
    ref = Sb.mean(axis=1, keepdims=True)              # profil de repos

    ax_spec.clear()
    if r_mode.value_selected == "Puissance (dB)":
        Z = Ss
        lo, hi = np.percentile(np.c_[Sb, Ss], [2, 98])
        m = ax_spec.pcolormesh(ts, f, Z, shading="auto", cmap="viridis", vmin=lo, vmax=hi)
        cb_label = "Puissance (dB)"
    else:
        Z = Ss - ref
        lim = np.percentile(np.abs(Z), 98)
        m = ax_spec.pcolormesh(ts, f, Z, shading="auto", cmap="RdBu_r", vmin=-lim, vmax=lim)
        cb_label = "Film − repos (dB)"
    cax.clear()
    fig.colorbar(m, cax=cax, label=cb_label)
    ax_spec.axvspan(max(dur - 60, 0), dur, fill=False, ls="--", ec="orange", lw=2)
    for fb in (8, 13, 30):
        ax_spec.axhline(fb, color="w", lw=0.6, ls=":")
    ax_spec.set_xlim(t0, t1)
    ax_spec.set_ylabel("Fréquence (Hz)")
    ax_spec.set_xlabel("Temps dans le film (s)   [cadre orange = 60 dernières s]")

    # ---------- 3. spectre moyen : repos vs 60 dernières secondes
    last = ts >= dur - 60
    ax_psd.clear()
    ax_psd.plot(ref[:, 0], f, label="Baseline (repos)", color="tab:gray", lw=2)
    ax_psd.plot(Ss[:, last].mean(axis=1), f, label="Film (60 dern. s)", color="tab:orange", lw=2)
    for fb, name in [(6, "θ"), (10.5, "α"), (21, "β"), (37, "γ")]:
        ax_psd.text(ax_psd.get_xlim()[0], fb, f" {name}", va="center", fontsize=11)
    for fb in (8, 13, 30):
        ax_psd.axhline(fb, color="k", lw=0.5, ls=":")
    ax_psd.set_ylim(F_MIN, F_MAX)
    ax_psd.set_xlabel("Puissance moyenne (dB)")
    ax_psd.set_title("Spectre moyen", fontsize=10)
    ax_psd.legend(fontsize=8, loc="upper right")

    # ---------- infos
    info.set_text(
        f"Fenêtre FFT   : {nperseg} éch. = {nperseg/fs:.2f} s\n"
        f"Chevauchement : {noverlap} éch. ({s_ov.val:.0f} %)\n"
        f"Pas           : {step} éch. = {step/fs:.3f} s\n"
        f"Résolution Δf : {fs/nperseg:.2f} Hz\n"
        f"Nb fréquences : {len(f)}  (4-45 Hz)\n"
        f"Nb fenêtres   : {len(ts)}\n"
        f"Durée film    : {dur:.0f} s\n\n"
        f"Valence   : {val}\nArousal   : {aro}\nDominance : {dom}"
    )
    fig.canvas.draw_idle()


for s in (s_p, s_v, s_e, s_win, s_ov, s_start, s_width):
    s.on_changed(update)
r_mode.on_clicked(update)

update()
if __name__ == "__main__":
    plt.show()
