# Schematic Notes

Schematic captured and simulated in **Proteus 8** during the internship, exported as
[`schematic.png`](schematic.png) and shown in the top-level README.

## Proteus capture vs. firmware

The capture draws the divider network as one resistor chain, with taps going to the CD4051 inputs:
R2 = 4.7 kΩ, R1 = 0.47 Ω, R3 = 0.47 Ω, R4 = 90 kΩ, R5 = 10 kΩ. These values do not give the 1:10, 1:50 and 1:100
ratios that the firmware uses. The bill of materials below is the divider set the firmware assumes (a direct 1:1 link
and three dividers, each with its own 10 kΩ low-side resistor); the Proteus capture still has to be updated to match it.

## Bill of Materials

| Qty | Part | Notes |
|---|---|---|
| 1 | Arduino UNO | ATmega328P, 5 V, 16 MHz |
| 1 | ADS1115 breakout | 16-bit I²C ADC, PGA ±6.144 V → ±0.256 V |
| 1 | CD4051 breakout | 8-channel analog multiplexer |
| 3 | 10 kΩ resistor | R_bas, one per divider (1:10, 1:50, 1:100) |
| 1 | 90 kΩ (or 91 kΩ E96) resistor | R_haut for 1:10 |
| 1 | 490 kΩ (or 470 kΩ + trim) resistor | R_haut for 1:50 |
| 1 | 990 kΩ (or 1 MΩ) resistor | R_haut for 1:100 |
| — | TVS diodes / series resistors / fuse | Input protection, sized for the maximum input voltage |

## Pin Mapping

| Arduino UNO | Function |
|---|---|
| A4 | I²C SDA → ADS1115 SDA |
| A5 | I²C SCL → ADS1115 SCL |
| D2 | CD4051 select S0 |
| D3 | CD4051 select S1 |
| D4 | CD4051 select S2 (tied low in software — reserved for future channels) |
| 5V / GND | Power for ADS1115 and CD4051 |

CD4051 channel assignment used by the firmware:

| CD4051 channel | Divider ratio |
|---|---|
| X0 | 1:1 |
| X1 | 1:10 |
| X2 | 1:50 |
| X3 | 1:100 |
| X4–X7 | Free — available for additional measurement channels |

## ADS1115 Datasheet Reference (SBAS444A, TI)

Key limits from the TI datasheet, and what they mean for this design:

| Parameter | Absolute maximum | Why it matters here |
|---|---|---|
| Analog input voltage to GND | `GND − 0.3 V` to `VDD + 0.3 V` | No more than ~5.3 V may ever reach AIN0, on any range |
| Analog input current | 100 mA momentary / 10 mA continuous | Sets the minimum size of the series limiting resistor ahead of AIN0 |
| Supply voltage (VDD) | 2.0 V – 5.5 V | Arduino UNO's 5 V rail is within spec |
| Resolution | 16 bits, no missing codes | Matches the `ΔV_LSB = V_fs / 2^15` formula used throughout this project |
| PGA gain settings | 2/3, 1, 2, 4, 8, 16 → FS = ±6.144 V, ±4.096 V, ±2.048 V, ±1.024 V, ±0.512 V, ±0.256 V | Firmware uses `GAIN_TWOTHIRDS` (±6.144 V) so the PGA never clips below the pin limit; readings above ~4.9 V at the pin are treated as saturated |
| Default I²C address | `1001000` (0x48) when `ADDR` is tied to GND | Matches `ads.begin()` with no address argument in the firmware |
| Max sample rate | 860 SPS | Firmware runs well below this (1 reading/second) — no timing margin concerns |

The same limit applies to every CD4051 input, because all divider taps stay connected to the multiplexer whichever
channel is selected. Add a Schottky clamp pair to VDD/GND, behind a series resistor, on each tap and at AIN0.
