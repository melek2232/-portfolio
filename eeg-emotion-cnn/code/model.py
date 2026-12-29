"""
MODÈLE — Le CNN

Entrée : (batch, 14, F, T)  — 14 électrodes traitées comme les canaux d'une image
         (F = 42 fréquences, T = 8 instants avec les réglages par défaut)

Choix de structure (voir README) :
  - 3 blocs Conv 3x3 + BatchNorm + ReLU : l'image est petite, inutile d'aller plus profond
  - filtres 32 -> 64 -> 64 : on double quand la résolution diminue
  - MaxPool seulement si la dimension le permet (T = 8 est petit)
  - Global Average Pooling + Dropout : très peu de paramètres -> limite le sur-apprentissage
"""
import torch
import torch.nn as nn


def conv_block(c_in, c_out, pool, drop2d=0.0):
    layers = [nn.Conv2d(c_in, c_out, kernel_size=3, padding=1),
              nn.BatchNorm2d(c_out),
              nn.ReLU(inplace=True)]
    if pool:
        layers.append(nn.MaxPool2d(2))
    if drop2d > 0:
        layers.append(nn.Dropout2d(drop2d))      # éteint des cartes entières, pas des cases isolées
    return nn.Sequential(*layers)


class SpectroCNN(nn.Module):
    def __init__(self, n_electrodes=14, n_classes=2, width=32, dropout=0.5, drop2d=0.0):
        super().__init__()
        self.features = nn.Sequential(
            conv_block(n_electrodes, width, True, drop2d),        # (32, F/2, T/2)
            conv_block(width, 2 * width, True, drop2d),           # (64, F/4, T/4)
            conv_block(2 * width, 2 * width, False, drop2d),      # (64, F/4, T/4)
            nn.AdaptiveAvgPool2d(1),                           # (64, 1, 1)
        )
        self.classifier = nn.Sequential(
            nn.Flatten(),
            nn.Dropout(dropout),
            nn.Linear(2 * width, n_classes),
        )

    def forward(self, x):
        return self.classifier(self.features(x))


if __name__ == "__main__":
    m = SpectroCNN()
    x = torch.randn(8, 14, 42, 8)
    print("sortie :", tuple(m(x).shape))
    print("paramètres :", sum(p.numel() for p in m.parameters()))
