# EEG emotion recognition: a CNN on spectrograms

A small neural network reads brain signals recorded while people watch film clips, and predicts whether the emotion they reported was low or high. It is built and tested on **DREAMER**, a public research database by Katsigiannis and Ramzan (2018).

<p align="center"><img src="images/pipeline.png" width="900" alt="Pipeline: rest and film recordings are cleaned, turned into spectrograms, subtracted, cut into images, split by film, classified by a CNN and averaged per film"></p>

## Project at a glance

| | |
|---|---|
| **Problem** | Emotion leaves only a faint trace in EEG, hidden by noise and by large differences between people |
| **Solution** | Turn each recording into images of how the brain rhythms change from rest, then classify them with a CNN |
| **Key idea** | The network only sees *film minus rest*, and it is tested on people it has never seen |
| **Technologies** | Python, PyTorch, SciPy, NumPy, Matplotlib |
| **Works today** | Full pipeline trained on the real database: 3 emotion scales, 2 test protocols, tested on every one of the 23 people |
| **Main result** | Better than chance on unseen people for the three scales: AUC 0.66 (valence), 0.62 (arousal), 0.64 (dominance) |
| **Author** | Melek Chourabi, ENIT, 2026/2027 |

---

## Contents

1. [The data and the reference paper](#the-data-and-the-reference-paper)
2. [From signals to images](#from-signals-to-images)
3. [The network](#the-network)
4. [Testing without cheating](#testing-without-cheating)
5. [Results](#results)
6. [How overfitting was reduced](#how-overfitting-was-reduced)
7. [Run it](#run-it)
8. [Files](#files)
9. [Next steps](#next-steps)

## The data and the reference paper

This project relies on the paper that introduced the database:

> S. Katsigiannis and N. Ramzan, "DREAMER: A Database for Emotion Recognition Through EEG and ECG Signals From Wireless Low-cost Off-the-Shelf Devices", *IEEE Journal of Biomedical and Health Informatics*, vol. 22, no. 1, pp. 98-107, 2018. [doi:10.1109/JBHI.2017.2688239](https://doi.org/10.1109/JBHI.2017.2688239)

In the experiment, 23 people each watched 18 film clips. A neutral clip came before every film, to bring them back to a calm state. After each film they rated three scales from 1 to 5:

- **Valence**: from unpleasant to pleasant
- **Arousal**: from calm to excited
- **Dominance**: from feeling controlled to feeling in control

That gives 414 recordings of 14 electrodes at 128 Hz.

| | In the paper | In this project |
|---|---|---|
| Part of the film used | Last 60 s | Same |
| Labels | Ratings split into low and high at the middle of the scale | Same: 3 or less is low, more than 3 is high |
| Use of the rest recording | Each feature divided by its rest value | Same idea: subtraction in decibels, which is a ratio |
| Common average reference | Yes | Yes |
| Frequencies | 4-30 Hz | 4-45 Hz |
| Artefact removal | Artifact Subspace Reconstruction | Filtering only |
| Input of the classifier | Features computed per frequency band | Spectrogram images |
| Classifier | SVM, one per person | One CNN for everyone |
| Signals | EEG, ECG and both together | EEG only |

## From signals to images

| Step | What happens | Why |
|---|---|---|
| 1. Select | Keep the last 60 s of the film | The emotion has had time to settle, and every recording has the same length |
| 2. Re-reference | Subtract the mean of the 14 electrodes at each instant | Removes noise shared by all electrodes, like common-mode rejection in an amplifier |
| 3. Filter | 4-45 Hz Butterworth, applied forwards and backwards | Reduces slow drifts, blinks and part of the muscle noise, without shifting the signal in time |
| 4. Spectrogram | One Fourier transform per 1 s window, 50% overlap | Shows which rhythm is present, and when |
| 5. Decibels | 10 log10 of the power | Makes weak and strong frequencies comparable |
| 6. Subtract rest | Remove the mean spectrum of the neutral clip | Keeps what the film changed, not the person's usual brain activity |
| 7. Cut | 14 images of 4 s per film | A CNN needs inputs of a fixed size |

The result is **5,796 images** of 14 electrodes × 42 frequencies × 8 time steps. The electrodes play the role that red, green and blue play in a photo.

## The network

| Layer | Output | Parameters |
|---|---|---|
| Input | 14 × 42 × 8 | |
| Convolution 3×3, batch norm, ReLU, max pooling, spatial dropout 0.2 | 16 × 21 × 4 | 2,064 |
| Convolution 3×3, batch norm, ReLU, max pooling, spatial dropout 0.2 | 32 × 10 × 2 | 4,704 |
| Convolution 3×3, batch norm, ReLU, spatial dropout 0.2 | 32 × 10 × 2 | 9,312 |
| Global average pooling | 32 | |
| Dropout 0.5, linear | 2 (low, high) | 66 |
| **Total** | | **16,146** |

It is small on purpose: 414 recordings are very few for a neural network.

Training minimises a cross-entropy weighted by class, with AdamW. The model kept is the one with the lowest validation loss, and training stops after 10 epochs without progress.

## Testing without cheating

The 14 images of one film look alike. If some were used for training and others for testing, the network could recognise the film instead of the emotion, and the score would be meaningless. So **all the images of a film stay on the same side**, and the code stops if this rule is broken.

| Protocol | Tested on | Question |
|---|---|---|
| By film | 4 films per person, repeated with 5 random draws | Does it work for people it already knows? |
| Leave one person out | 1 person never seen in training, repeated for all 23, with 3 random starts | Does it work for a new person? |

The pipeline was first checked on synthetic recordings: it stays at chance level on pure noise, and finds a pattern planted on purpose.

## Results

![Left: AUC of each of the 23 unseen people for the three scales. Right: accuracy of the CNN against always answering the majority class](images/results.png)

Scores per film, mean ± standard deviation. An AUC of 0.5 is chance.

| Scale | Protocol | AUC | Macro F1 | Accuracy | Accuracy of the majority class |
|---|---|---|---|---|---|
| Valence | By film | 0.66 ± 0.04 | 0.60 ± 0.01 | 61.7% | 63.7% |
| Valence | Leave one person out | **0.66 ± 0.14** | 0.57 ± 0.10 | 60.4% | 60.6% |
| Arousal | By film | 0.63 ± 0.03 | 0.61 ± 0.01 | 61.5% | 58.7% |
| Arousal | Leave one person out | **0.62 ± 0.16** | 0.57 ± 0.13 | 60.5% | 56.3% |
| Dominance | By film | 0.65 ± 0.03 | 0.62 ± 0.01 | 62.8% | 52.0% |
| Dominance | Leave one person out | **0.64 ± 0.16** | 0.58 ± 0.13 | 61.1% | 49.7% |

What these numbers say:

- **There is a real but weak signal.** On unseen people, the AUC is above chance for the three scales (p < 0.002, one-sided Wilcoxon tests over the 23 people).
- **Accuracy alone would mislead.** On unseen people, only dominance is clearly more accurate than always giving the most common answer (p = 0.001). For valence there is no gain.
- **People differ a lot.** For some the AUC is above 0.8, for others it is below 0.5.
- **The paper's scores are of the same order.** Its SVM on EEG reaches 62.5% (valence), 62.2% (arousal) and 61.8% (dominance). The comparison is only indicative, because it trains one model per person with 10-fold cross-validation.

## How overfitting was reduced

The first version of the network had 59,938 parameters. It learned the training films by heart: about 98% accuracy on them, and less than 60% on the validation films.

![Accuracy during training, first version and improved version: the gap between training and validation nearly closes](images/learning-curves.png)

*Valence, leave one person out, mean ± standard deviation over the training runs. Fewer runs remain as training goes on, because of early stopping.*

| Change | Effect |
|---|---|
| Half as many filters: 59,938 to 16,146 parameters | Less capacity to memorise |
| Spatial dropout after each block | Switches off whole feature maps, so the network cannot rely on one pattern |
| Stronger weight decay (AdamW, 0.01 instead of 0.0001) | Keeps the weights small |
| Validation on 4 whole people, model chosen on the loss | The best epoch is chosen for new people, not for known ones |

| On 23 unseen people, 3 random starts | First version | Improved version |
|---|---|---|
| Accuracy gap between training and validation, end of training | 0.42 to 0.45 | 0.08 to 0.09 |
| AUC, valence | 0.64 | **0.66** |
| AUC, arousal | 0.56 | **0.62** |
| AUC, dominance | 0.61 | **0.64** |
| AUC, mean of the three scales | 0.60 | **0.64** |

The mean AUC rises for 21 of the 23 people (p < 0.001, two-sided Wilcoxon test). Scale by scale, the gain is only significant for arousal (p = 0.001; valence 0.06, dominance 0.19).

**What did not help more.** Four settings were compared on validation scores. Adding data augmentation (noise and masking), then a separate normalisation for each person, gave no further gain, so the simplest setting was kept.

## Run it

DREAMER is not included here, because access is restricted. Request it on [Zenodo](https://zenodo.org/records/546113), then put `DREAMER.mat` in the `code` folder.

```bash
cd code
pip install -r requirements.txt
python run_all.py DREAMER.mat --improved # everything: data, training, figures
python run_all.py DREAMER.mat --quick    # short check of the whole chain
python run_all.py DREAMER.mat            # first version, for comparison (use another --out)
```

To explore one recording with sliders (window length, overlap, zoom):

```bash
python outils/interface_spectrogramme.py DREAMER.mat
```

## Files

Comments and program messages are in French.

| Path | Content |
|---|---|
| [`code/prepare_data.py`](code/prepare_data.py) | Signals to images |
| [`code/model.py`](code/model.py) | The CNN |
| [`code/train.py`](code/train.py) | Splits, training, early stopping, evaluation |
| [`code/metrics.py`](code/metrics.py) | Accuracy, macro F1, AUC and ROC curve, written in NumPy |
| [`code/visualize_results.py`](code/visualize_results.py) | Learning curves, confusion matrices, ROC curves, comparison |
| [`code/run_all.py`](code/run_all.py) | Runs the whole project |
| [`code/outils`](code/outils) | Data exploration and interactive spectrogram viewer |

## Next steps

- [ ] Remove eye blinks with ICA before computing the spectrograms
- [ ] Compare with a simple classifier and with EEGNet under the same protocol
- [ ] Add the ECG signals

This is a study project, not a medical or psychological tool.

---

**Melek Chourabi** · Electrical Engineering, ENIT · [More projects in the portfolio](../README.md)
