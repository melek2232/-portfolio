#!/usr/bin/env python3
"""
Robot auto-equilibre a deux roues - modele, gains PID de depart, Kalman, simulation.

Le firmware utilise deux boucles PID dont les tensions s'additionnent (angle +
vitesse) et un PD de lacet. Les gains de
depart sont calcules ici pour reproduire exactement une commande optimale (LQR)
du modele : le robot tient debout des le premier flash. Tu les regles ensuite
dans MATLAB (pidTuner) et tu les envoies par l'USB (dossier matlab/).

Usage :  python3 tools/model.py            (rapport + gains + figures)
         python3 tools/model.py --no-plot  (rapport + gains seulement)

Les parametres du robot sont dans tools/robot_params.py (tes mesures). Ce qui
n'est pas mesure (None) est estime : modele 3D du chassis de reference et fiche
du moteur. Le script reecrit App/Inc/model_gains.h et affiche d'ou vient chaque
valeur. Toutes les grandeurs sont en unites SI.
"""
import json
import math
import os
import re
import sys
import types

import numpy as np
from scipy.linalg import solve_discrete_are, expm

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
FIG = os.path.join(ROOT, "figures")
os.makedirs(FIG, exist_ok=True)

g = 9.81
Ts = 0.005  # periode de la boucle de commande (200 Hz)
GYRO_DELAY_S = 0.003  # retard du gyroscope (filtre interne du LSM6DSL), retire du t63 mesure

# lu a chaque fois depuis le fichier (pas de cache __pycache__ : une modification
# faite dans la meme seconde avec la meme taille serait sinon ignoree)
_pp = os.path.join(HERE, "robot_params.py")
P = types.ModuleType("robot_params")
with open(_pp) as _f:
    exec(compile(_f.read(), _pp, "exec"), P.__dict__)
SOURCE = {}   # parametre -> "mesure" ou "estime"


def pick(name, measured, estimate):
    SOURCE[name] = "mesure" if measured is not None else "estime"
    return float(measured) if measured is not None else float(estimate)


# pont H choisi dans le firmware (App/Inc/app_config.h)
_app = os.path.join(ROOT, "firmware", "App")
if not os.path.isdir(_app):          # projet CubeIDE : App/ a la racine
    _app = os.path.join(ROOT, "App")
_cfg_h = open(os.path.join(_app, "Inc", "app_config.h")).read()
DRIVER = "L298N" if re.search(r"#define\s+MOTOR_DRIVER\s+DRIVER_L298N", _cfg_h) else "TB6612"


def _hdef(name):
    return float(re.search(r"#define\s+" + name + r"\s+\(?([-+0-9.]+)", _cfg_h).group(1))
ENCODERS = False  # moteurs sans encodeurs : vitesse estimee par le modele (comme USE_ENCODERS du firmware)

# --------------------------------------------------------------------------
# 1. Geometrie du chassis (voir cad/chassis_plates.dxf)
# --------------------------------------------------------------------------
t_plate = 0.003          # plaques PMMA 3 mm
L12, L23 = 0.045, 0.060  # entretoises M3 nylon entre P1-P2 et P2-P3
r_motor = 0.0122         # rayon du motoreducteur (diametre 24.4 mm)
z_P1 = r_motor + 0.002 + t_plate / 2      # P1 posee sur les equerres moteur
z_P2 = z_P1 + t_plate / 2 + L12 + t_plate / 2
z_P3 = z_P2 + t_plate / 2 + L23 + t_plate / 2
plate_w, plate_d = 0.150, 0.075           # largeur (axe des roues) x profondeur
rho_pmma = 1190.0
m_plate = plate_w * plate_d * t_plate * rho_pmma * 0.90   # -10 % pour les trous

# (nom, masse kg, hauteur du CdG au-dessus de l'axe m, profondeur dx m, hauteur dz m)
# Inertie propre d'un bloc autour d'un axe parallele a l'essieu : m (dx^2 + dz^2) / 12
components = [
    ("Motoreducteurs (stators) x2", 2 * 0.096, 0.000, None, None),   # cylindres sur l'axe
    ("Equerres moteur x2",          2 * 0.012, 0.008, 0.030, 0.020),
    ("Plaque P1",                   m_plate,   z_P1, plate_d, t_plate),
    ("Pont H TB6612FNG (module)",   0.006,     z_P1 + 0.008, 0.020, 0.010),
    ("Entretoises P1-P2 x4",        4 * 0.0022, z_P1 + L12 / 2, 0.005, L12),
    ("Plaque P2",                   m_plate,   z_P2, plate_d, t_plate),
    ("Carte B-L4S5I-IOT01A",        0.040,     z_P2 + 0.013, 0.061, 0.010),
    ("Cablage, interrupteur",       0.020,     z_P1 + 0.030, 0.050, 0.040),
    ("Entretoises P2-P3 x4",        4 * 0.0030, z_P2 + L23 / 2, 0.005, L23),
    ("Plaque P3",                   m_plate,   z_P3, plate_d, t_plate),
    ("Batterie LiPo 2S 1500 mAh",   0.090,     z_P3 + t_plate / 2 + 0.0085, 0.035, 0.017),
    ("Visserie M3",                 0.012,     z_P2, 0.075, 0.100),
]

# estimation par le modele 3D du chassis de reference
M_cad = sum(c[1] for c in components)                     # masse du corps (tout sauf roues)
l_cad = sum(c[1] * c[2] for c in components) / M_cad      # hauteur du CdG au-dessus de l'axe
I_b_cad = 0.0                                             # inertie du corps autour de son CdG
for name, m, z, dx, dz in components:
    own = 0.5 * m * r_motor ** 2 if dx is None else m * (dx ** 2 + dz ** 2) / 12.0
    I_b_cad += own + m * (z - l_cad) ** 2

# Roues (robot_params.py, section 1)
r = pick("rayon de roue", P.WHEEL_DIAMETER_M / 2 if P.WHEEL_DIAMETER_M else None, 0.0325)
m_w = pick("masse d'une roue", P.MASS_WHEEL_KG, 0.045)
I_w = 0.6 * m_w * r ** 2  # pneu caoutchouc : masse plutot en peripherie
W = pick("voie", P.TRACK_M, 0.180)

# Corps : mesures si disponibles
M = pick("masse du corps", (P.MASS_TOTAL_KG - 2 * m_w) if P.MASS_TOTAL_KG else None, M_cad)
l = pick("hauteur du CdG", P.COG_HEIGHT_M, l_cad)
if P.BODY_HEIGHT_M and P.BODY_DEPTH_M:
    I_b = pick("inertie du corps", M * (P.BODY_HEIGHT_M ** 2 + P.BODY_DEPTH_M ** 2) / 12.0, 0)
else:
    I_b = pick("inertie du corps", None, I_b_cad * M / M_cad)
body_w = P.BODY_WIDTH_M if P.BODY_WIDTH_M else plate_w
body_d = P.BODY_DEPTH_M if P.BODY_DEPTH_M else plate_d
d_imu = pick("hauteur de l'IMU", P.IMU_HEIGHT_M, z_P2 + 0.013)
z_push = P.BODY_HEIGHT_M if P.BODY_HEIGHT_M else z_P3     # hauteur ou l'on pousse le robot (essais)

# --------------------------------------------------------------------------
# 2. Moteur : 6 V, reduction 34:1, encodeur Hall 11 imp/tour moteur
#    Fiche : a vide 210 tr/min @ 0.13 A ; blocage 10 kgf.cm @ 3.2 A (6 V)
# --------------------------------------------------------------------------
DS = P.DATASHEET
V_nom = DS["V_NOM"]
n_gear = pick("rapport de reduction", P.GEAR_RATIO, 48.0)
w0 = DS["NO_LOAD_RPM"] * 2 * math.pi / 60    # vitesse a vide en sortie (rad/s)
I0, I_stall = DS["NO_LOAD_A"], DS["STALL_A"]
tau_stall = DS["STALL_KGFCM"] * 0.0980665    # kgf.cm -> N.m
R_m = pick("resistance moteur", P.MOTOR_R_OHM, V_nom / I_stall)
Ke_ds = (V_nom - I0 * R_m) / w0              # constante de fcem ramenee a la sortie (V.s/rad)
Kt_ds = tau_stall / I_stall                  # constante de couple ramenee a la sortie (N.m/A)
J_rotor_default = 8.0e-8                     # inertie d'un rotor de petit moteur 130 (moteur TT), estimee
tau_c = Kt_ds * I0                           # frottement sec ramene a la sortie (N.m) = couple a vide
ENC_PPR = 11
CPR_wheel = 4 * ENC_PPR * n_gear             # quadrature x4 -> fronts par tour de roue

# Essai de rotation sur place (commande 'y' du robot)
SPIN = None
if P.SPIN_TEST:
    pts = np.array(P.SPIN_TEST, dtype=float)
    x_ = np.abs(pts[:, 0])
    y_ = pts[:, 1] * np.sign(pts[:, 0])
    slope, icpt = np.polyfit(x_, y_, 1)
    t63s = pts[pts[:, 2] > 0, 2]
    SPIN = dict(slope=slope, v0=-icpt / slope if slope > 0 else float("nan"),
                t63=float(np.median(t63s)) if len(t63s) else None,
                resid=float(np.std(y_ - (slope * x_ + icpt))))
    if slope <= 0:
        sys.exit("SPIN_TEST : le robot a tourne a l'envers (moteurs gauche/droite echanges) -> m x puis refais y")
Ke = pick("constante de fcem Ke", 2 * r / (W * SPIN["slope"]) if SPIN else None, Ke_ds)
SOURCE["constante de couple Kt"] = SOURCE["constante de fcem Ke"]
kt_ke = P.KT_OVER_KE if P.KT_OVER_KE else min(Kt_ds / Ke_ds, 1.0)   # rendement du reducteur
Kt = kt_ke * Ke if SPIN else Kt_ds
J_rotor = J_rotor_default
J_ROTOR_NOTE = ""

# Batterie / pont H (le pont est choisi dans app_config.h)
V_batt = P.BATTERY_V
V_drop = _hdef(DRIVER + "_DROP_V")               # chute dans le pont H
V_DEADBAND = _hdef(DRIVER + "_DEADBAND_V")        # compensation de zone morte par defaut du firmware
V_max_motor = min(V_batt - V_drop, 7.0)           # tension max autorisee aux bornes moteur
I_limit = 2.0                                     # limite logicielle de courant par moteur (A)


def j_yaw_of(jr):
    """Inertie de lacet (corps + roues + rotors vus des roues)."""
    return (M * (body_w ** 2 + body_d ** 2) / 12
            + 2 * (m_w * (W / 2) ** 2 + 0.5 * m_w * r ** 2)
            + (W ** 2 / (2 * r ** 2)) * (I_w + jr * n_gear ** 2))


if P.ROTOR_INERTIA is not None:
    J_rotor = pick("inertie d'un rotor", P.ROTOR_INERTIA, J_rotor_default)
elif SPIN and SPIN["t63"]:
    # constante de temps de lacet : tau = 2 r^2 R J_lacet / (W^2 Kt Ke)
    tau_y = max(SPIN["t63"] - GYRO_DELAY_S, 1e-3)
    jy = tau_y * W ** 2 * Kt * Ke / (2 * r ** 2 * R_m)
    k_ = (W ** 2 / (2 * r ** 2)) * n_gear ** 2
    jr = (jy - j_yaw_of(0.0)) / k_
    if 5e-8 <= jr <= 5e-6:
        J_rotor = pick("inertie d'un rotor", jr, J_rotor_default)
    else:
        SOURCE["inertie d'un rotor"] = "estime"
        J_ROTOR_NOTE = (f"t63 = {SPIN['t63'] * 1000:.1f} ms donne {jr:.2e} kg.m2, hors plage plausible : "
                        "valeur par defaut gardee")
else:
    SOURCE["inertie d'un rotor"] = "estime"

# --------------------------------------------------------------------------
# 3. Modele lineaire  (etat x = [x, xdot, theta, thetadot], entree u = V)
# --------------------------------------------------------------------------
Jr = 2 * J_rotor  # deux moteurs
a = M + 2 * m_w + 2 * I_w / r ** 2 + Jr * n_gear ** 2 / r ** 2
b = M * l - Jr * n_gear * (n_gear - 1) / r
c = I_b + M * l ** 2 + Jr * (n_gear - 1) ** 2
alpha = 2 * Kt / R_m            # couple total par volt
beta = 2 * Kt * Ke / R_m        # frottement visqueux electrique (fcem)
Delta = a * c - b * b

# a xdd + b thdd = tau/r ;  b xdd + c thdd = M g l th - tau
# tau = alpha V - beta (xd/r - thd)
Mm = np.array([[a, b], [b, c]])
Minv = np.linalg.inv(Mm)
# vecteur des seconds membres en fonction de [x, xd, th, thd, V]
#   ligne1 = tau / r ; ligne2 = M g l th - tau
tau_row = np.array([0, -beta / r, 0, beta, alpha])          # tau = row . [x xd th thd V]
rhs1 = tau_row / r
rhs2 = np.array([0, 0, M * g * l, 0, 0]) - tau_row
acc = Minv @ np.vstack([rhs1, rhs2])                        # [xdd; thdd]
A = np.array([[0, 1, 0, 0], acc[0, :4], [0, 0, 0, 1], acc[1, :4]], dtype=float)
B = np.array([[0], [acc[0, 4]], [0], [acc[1, 4]]], dtype=float)

eig_ol = np.linalg.eigvals(A)

# Discretisation exacte (bloqueur d'ordre 0)
nx = 4
Maug = np.zeros((nx + 1, nx + 1))
Maug[:nx, :nx] = A
Maug[:nx, nx:] = B
Ed = expm(Maug * Ts)
Ad, Bd = Ed[:nx, :nx], Ed[:nx, nx:]


def dlqr(Ad, Bd, Q, Rr):
    P = solve_discrete_are(Ad, Bd, Q, Rr)
    K = np.linalg.solve(Rr + Bd.T @ P @ Bd, Bd.T @ P @ Ad)
    return K, P


# Regle de Bryson : 1 / (ecart max admissible)^2
x_max, v_max, th_max, thd_max, u_max = (P.LQR_X_MAX_M, P.LQR_V_MAX_MS, math.radians(P.LQR_TH_MAX_DEG),
                                        P.LQR_THD_MAX_RADS, P.LQR_U_MAX_V)
Q = np.diag([1 / x_max ** 2, 1 / v_max ** 2, 1 / th_max ** 2, 1 / thd_max ** 2])
Rr = np.array([[1 / u_max ** 2]])
K, _ = dlqr(Ad, Bd, Q, Rr)
eig_cl = np.linalg.eigvals(Ad - Bd @ K)
# Variante sans encodeurs : LQR sur [xd, theta, thetadot] (la position n'est pas observable)
Ad3, Bd3 = Ad[1:, 1:], Bd[1:, :]
K3, _ = dlqr(Ad3, Bd3, Q[1:, 1:], Rr)
eig_cl_c = np.log(eig_cl.astype(complex)) / Ts

# Lacet (rotation) : etat [psi, psidot], entree dV (V_R = u + dV, V_L = u - dV)
# (calcul fait plus bas ; les gains PID de depart sont derives a la fin du bloc)
J_yaw = j_yaw_of(J_rotor)
Ay = np.array([[0, 1], [0, -(W / (2 * r)) * (Kt * Ke * W / (R_m * r)) / J_yaw]])
By = np.array([[0], [(W / (2 * r)) * (2 * Kt / R_m) / J_yaw]])
Ey = expm(np.block([[Ay, By], [np.zeros((1, 3))]]) * Ts)
Ayd, Byd = Ey[:2, :2], Ey[:2, 2:]
Ky, _ = dlqr(Ayd, Byd, np.diag([1 / math.radians(P.YAW_PSI_MAX_DEG) ** 2, 1 / P.YAW_PSID_MAX_RADS ** 2]),
             np.array([[1 / P.YAW_U_MAX_V ** 2]]))

# --------------------------------------------------------------------------
# Gains PID de depart (firmware : controller.h)
#   u = KP*theta + KI*int(theta) + KD*thetadot + KP_V*(xd - vref) + KI_V*(x - xref)
# identique a la loi optimale u = -K.[x - xref, xd - vref, theta, thetadot] avec
#   KP = -K_TH, KD = -K_THD, KP_V = -K_XD, KI_V = -K_X (et KI = 0).
# --------------------------------------------------------------------------
PID = dict(
    KP=-K[0, 2], KI=float(getattr(P, "PID_KI_START", 0.0) or 0.0), KD=-K[0, 3],
    KP_V=-K[0, 1], KI_V=-K[0, 0],
    KP_PSI=Ky[0, 0], KD_PSI=Ky[0, 1],
    U_V_MAX=float(getattr(P, "PID_U_V_MAX", 50.0) or 50.0),
)
PID_OPT = dict(PID)                     # gains equivalents a la loi optimale (reference)
if getattr(P, "PID_START", None):       # gains ronds choisis dans robot_params.py
    PID.update({k_: float(v_) for k_, v_ in P.PID_START.items()})

# --------------------------------------------------------------------------
# 4. Dimensionnement (couple, vitesse, adherence, courant)
# --------------------------------------------------------------------------
m_tot = M + 2 * m_w
v_noload = w0 * r
# Couple total pour tenir le corps a theta (thetadd = 0) en accelerant la base :
#   tau = M g l sin(th) / (1 + M l cos(th) / (a r))   (a = masse equivalente)
def tau_hold(th):
    return M * g * l * math.sin(th) / (1 + b * math.cos(th) / (a * r)) if (1 + b * math.cos(th) / (a * r)) > 0 else float('inf')

# Couple disponible par moteur, a l'arret, avec limite de courant
tau_avail_motor = Kt * min(I_limit, V_max_motor / R_m)
th_rec = 0.0
for deg in np.arange(0.0, 60.0, 0.1):
    if tau_hold(math.radians(deg)) <= 2 * tau_avail_motor:
        th_rec = deg
    else:
        break
mu = 0.8
F_slip = mu * m_tot * g
tau_slip_total = F_slip * r
I_hold_5deg = tau_hold(math.radians(5)) / 2 / Kt

# --------------------------------------------------------------------------
# 5. Filtre de Kalman (angle + biais gyro) : reglage
# --------------------------------------------------------------------------
Q_angle = 1e-4   # rad^2/s     (bruit du gyro integre)
Q_bias = 1e-5    # (rad/s)^2/s (derive du biais)
R_acc = 3e-2     # rad^2       (angle accelerometre : bruit + vibrations + mouvements)


def kalman_ss_gain():
    P = np.eye(2) * 0.1
    F = np.array([[1, -Ts], [0, 1]])
    H = np.array([[1, 0]])
    Qk = np.diag([Q_angle, Q_bias]) * Ts
    for _ in range(20000):
        P = F @ P @ F.T + Qk
        S = H @ P @ H.T + R_acc
        Kk = P @ H.T / S
        P = (np.eye(2) - Kk @ H) @ P
    return Kk.flatten()


Kk_ss = kalman_ss_gain()
tau_cf = Ts / Kk_ss[0]   # constante de temps equivalente du filtre complementaire


# --------------------------------------------------------------------------
# 6. Simulation non lineaire  (Euler semi-implicite, pas 0.25 ms)
# --------------------------------------------------------------------------
def simulate(T=8.0, th0_deg=6.0, push_t=3.0, push_N=2.0, push_dt=0.05,
             v_ref_t=5.0, v_ref=0.3, seed=1, Kc=None, kf=None, comp=True, noise=True,
             encoders=True, K3c=None, use_x=True, kv=1.0, sk=1.0, mount_deg=0.0, v_db=V_DEADBAND):
    Kc = K if Kc is None else Kc
    K3c = K3 if K3c is None else K3c
    xh, xdh, u_eff = 0.0, 0.0, 0.0     # observateur sans encodeurs
    qa, qb, ra = (Q_angle, Q_bias, R_acc) if kf is None else kf
    rng = np.random.default_rng(seed)
    h = 0.00025
    sub = int(round(Ts / h))
    gyro_bias = math.radians(0.8)
    gyro_noise = math.radians(0.06) if noise else 0.0
    acc_noise = 0.05 * g if noise else 0.0        # vibrations + bruit
    # etat vrai
    x, xd, th, thd = 0.0, 0.0, math.radians(th0_deg), 0.0
    phi_rel = 0.0               # angle roue / chassis (ce que voit l'encodeur)
    # estimateur : angle initial = accelerometre, biais = calibration au repos (erreur 0.1 deg/s)
    kth, kb = math.radians(th0_deg), gyro_bias - math.radians(0.1)
    P = np.eye(2) * 1e-3
    xdd_f = 0.0
    xd_prev = 0.0
    enc_prev = 0
    vel_hist = [0.0] * 4
    x_ref = 0.0
    vr = 0.0
    u = 0.0
    u_applied = 0.0
    xdd = thdd = 0.0
    log = []
    nsteps = int(T / Ts)
    for k in range(nsteps):
        t = k * Ts
        # ---- mesures (instant t) ----
        a_px = xdd + d_imu * (thdd * math.cos(th) - thd ** 2 * math.sin(th))
        a_pz = -d_imu * (thdd * math.sin(th) + thd ** 2 * math.cos(th))
        fx, fz = a_px, a_pz + g
        a_up = fx * math.sin(th) + fz * math.cos(th) + rng.normal(0, acc_noise)
        a_fwd = fx * math.cos(th) - fz * math.sin(th) + rng.normal(0, acc_noise)
        gyro = thd + gyro_bias + rng.normal(0, gyro_noise)
        if comp:   # compensation de l'acceleration lineaire estimee (encodeurs + gyro)
            a_fwd_c = a_fwd - xdd_f * math.cos(kth)
            a_up_c = a_up - (xdd_f * math.sin(kth) - d_imu * (gyro - kb) ** 2)
            th_acc = math.atan2(-a_fwd_c, a_up_c)
        else:
            th_acc = math.atan2(-a_fwd, a_up)
        th_acc += math.radians(mount_deg)          # erreur de montage de la carte
        enc = int(math.floor(phi_rel / (2 * math.pi) * CPR_wheel))
        # ---- Kalman ----
        rate = gyro - kb
        kth += Ts * rate
        P = np.array([[P[0, 0] + Ts * (Ts * P[1, 1] - P[0, 1] - P[1, 0] + qa),
                       P[0, 1] - Ts * P[1, 1]],
                      [P[1, 0] - Ts * P[1, 1], P[1, 1] + qb * Ts]])
        S = P[0, 0] + ra
        K0, K1 = P[0, 0] / S, P[1, 0] / S
        y = th_acc - kth
        kth += K0 * y
        kb += K1 * y
        P = np.array([[P[0, 0] - K0 * P[0, 0], P[0, 1] - K0 * P[0, 1]],
                      [P[1, 0] - K1 * P[0, 0], P[1, 1] - K1 * P[0, 1]]])
        kthd = gyro - kb
        # ---- vitesse et position roue (encodeur relatif + angle chassis) ----
        dphi = (enc - enc_prev) * 2 * math.pi / CPR_wheel
        enc_prev = enc
        vel_hist = vel_hist[1:] + [dphi / Ts]
        phid_rel = sum(vel_hist) / len(vel_hist)
        if encoders:
            x_est = r * (enc * 2 * math.pi / CPR_wheel + kth)
            xd_est = r * (phid_rel + kthd)
        else:
            # modele moteur discretise, entraine par la tension appliquee et l'angle mesure
            zk = np.array([xh, xdh, kth, kthd])
            xh, xdh = float(Ad[0] @ zk + Bd[0, 0] * u_eff), float(Ad[1] @ zk + Bd[1, 0] * u_eff)
            x_est, xd_est = xh, xdh
        xdd_raw = (xd_est - xd_prev) / Ts
        xd_prev = xd_est
        xdd_f += 0.15 * (xdd_raw - xdd_f)     # filtre passe-bas ~ 5 Hz
        # ---- consigne ----
        target = v_ref if t >= v_ref_t else 0.0
        vr += max(-0.5 * Ts, min(0.5 * Ts, target - vr))   # rampe 0,5 m/s^2 comme le firmware
        x_ref += vr * Ts
        # ---- loi de commande ----
        if abs(kth) > math.radians(45):
            u = 0.0
        else:
            if encoders or use_x:
                e = np.array([x_est - x_ref, xd_est - vr, kth, kthd])
                u = float(-(Kc @ e)[0])
            else:
                e = np.array([xd_est - vr, kth, kthd])
                u = float(-(K3c @ e)[0])
            # limite de courant logicielle
            w_rel = xd_est / r - kthd
            u = max(Ke * w_rel - R_m * I_limit, min(Ke * w_rel + R_m * I_limit, u))
            u = max(-V_max_motor, min(V_max_motor, u))
        u_eff = u
        # ---- integration du modele non lineaire ----
        for s in range(sub):
            if s == 2:          # ~0.5 ms de latence de calcul (+ compensation de zone morte du firmware)
                u_applied = u + (v_db * math.copysign(1.0, u) if abs(u) > 0.01 else 0.0)
            w_rel = xd / r - thd
            tau = 2 * (sk * Kt * (kv * u_applied - sk * Ke * w_rel) / R_m)
            tau -= 2 * tau_c * math.tanh(w_rel / 0.05)
            F_push = push_N if push_t <= t < push_t + push_dt else 0.0
            ct, st = math.cos(th), math.sin(th)
            bb = M * l * ct - Jr * n_gear * (n_gear - 1) / r
            Mn = np.array([[a, bb], [bb, c]])
            rhs = np.array([tau / r + M * l * st * thd ** 2 + F_push,
                            M * g * l * st - tau + F_push * (z_push * ct)])
            xdd, thdd = np.linalg.solve(Mn, rhs)
            xd += h * xdd
            thd += h * thdd
            x += h * xd
            th += h * thd
            phi_rel += h * (xd / r - thd)
        log.append((t, math.degrees(th), math.degrees(kth), math.degrees(th_acc), x, x_est,
                    xd, u, math.degrees(kb)))
    return np.array(log)


def write_gains_header(path):
    lines = [
        "/* Fichier genere par tools/model.py - ne pas editer a la main. */",
        "#ifndef MODEL_GAINS_H",
        "#define MODEL_GAINS_H",
        "/* Gains PID de depart (controller.h), choisis dans tools/robot_params.py (PID_START).",
        " * Les gains regles avec k / K (MATLAB)",
        " * et sauvegardes avec S ne sont jamais remplaces par ceux-ci. */",
        f"#define PID_KP         ({PID['KP']:.4f}f)   /* V/rad        angle */",
        f"#define PID_KI         ({PID['KI']:.4f}f)   /* V/(rad.s)    angle */",
        f"#define PID_KD         ({PID['KD']:.4f}f)   /* V/(rad/s)    angle */",
        f"#define PID_KP_V       ({PID['KP_V']:.4f}f)   /* V/(m/s)      vitesse */",
        f"#define PID_KI_V       ({PID['KI_V']:.4f}f)   /* V/m          vitesse (position) */",
        f"#define PID_KP_PSI     ({PID['KP_PSI']:.4f}f)   /* V/rad        lacet */",
        f"#define PID_KD_PSI     ({PID['KD_PSI']:.4f}f)   /* V/(rad/s)    lacet */",
        f"#define PID_U_V_MAX    ({PID['U_V_MAX']:.4f}f)   /* V            tension max de la boucle de vitesse */",
        "/* Observateur sans encodeurs : modele discret (Ts) de x et xdot,",
        " * entraine par la tension appliquee u et l'angle mesure.",
        " * x(k+1)  = A0 . [x, xd, th, thd] + B0 u ;  xd(k+1) = A1 . [...] + B1 u */",
        f"#define OBS_A0 {{ {Ad[0,0]:.6f}f, {Ad[0,1]:.6f}f, {Ad[0,2]:.6f}f, {Ad[0,3]:.6f}f }}",
        f"#define OBS_B0 ({Bd[0,0]:.6e}f)",
        f"#define OBS_A1 {{ {Ad[1,0]:.6f}f, {Ad[1,1]:.6f}f, {Ad[1,2]:.6f}f, {Ad[1,3]:.6f}f }}",
        f"#define OBS_B1 ({Bd[1,0]:.6e}f)",
        "/* Filtre de Kalman (angle + biais gyro), unites rad et rad/s */",
        f"#define KF_Q_ANGLE   ({Q_angle:.3e}f)",
        f"#define KF_Q_BIAS    ({Q_bias:.3e}f)",
        f"#define KF_R_MEASURE ({R_acc:.3e}f)",
        "/* Geometrie du robot (tools/robot_params.py) */",
        f"#define ROBOT_WHEEL_RADIUS_M ({r:.5f}f)",
        f"#define ROBOT_WHEEL_TRACK_M  ({W:.4f}f)",
        f"#define ROBOT_IMU_HEIGHT_M   ({d_imu:.4f}f)",
        f"#define ROBOT_GEAR_RATIO     ({n_gear:.1f}f)",
        f"#define ROBOT_SPEED_SLOTS    {int(P.SPEED_SENSOR_SLOTS or 0)}      /* fentes du disc des capteurs de vitesse (0 = aucun) */",
        "/* Modele moteur (ramene a la roue) pour la limite de courant */",
        f"#define MOTOR_R_OHM  ({R_m:.4f}f)",
        f"#define MOTOR_KE     ({Ke:.4f}f)   /* V.s/rad */",
        "#endif",
        "",
    ]
    with open(path, "w") as f:
        f.write("\n".join(lines))


def write_matlab_params(path):
    """Parametres du modele pour MATLAB (matlab/balbot_plant.m les utilise)."""
    os.makedirs(os.path.dirname(path), exist_ok=True)
    v = [
        ("Ts", Ts, "s, periode de la boucle (200 Hz)"),
        ("g", g, "m/s^2"),
        ("r", r, "m, rayon de roue"),
        ("W", W, "m, voie (distance entre les roues)"),
        ("m_w", m_w, "kg, masse d'une roue"),
        ("I_w", I_w, "kg.m^2, inertie d'une roue"),
        ("M", M, "kg, masse du corps (sans les roues)"),
        ("l", l, "m, hauteur du centre de gravite au-dessus de l'axe"),
        ("I_b", I_b, "kg.m^2, inertie du corps autour de son centre de gravite"),
        ("n", n_gear, "rapport de reduction"),
        ("J_rotor", J_rotor, "kg.m^2, inertie d'UN rotor"),
        ("R", R_m, "ohm, resistance du moteur"),
        ("Kt", Kt, "N.m/A, constante de couple (ramenee a la roue)"),
        ("Ke", Ke, "V.s/rad, constante de fcem (ramenee a la roue)"),
        ("J_yaw", J_yaw, "kg.m^2, inertie de lacet"),
        ("V_max", V_max_motor, "V, tension max aux bornes des moteurs"),
        ("V_deadband", V_DEADBAND, "V, zone morte compensee par le firmware"),
    ]
    lines = ["% Fichier genere par tools/model.py a partir de tools/robot_params.py.",
             "% Ne pas editer a la main : change robot_params.py puis relance model.py.",
             "% Unites SI. Utilise par balbot_plant.m.", "p = struct();"]
    for name, val, com in v:
        lines.append(f"p.{name} = {float(val):.10g};   % {com}")
    lines.append("% gains PID de depart (les memes que dans le firmware, model_gains.h)")
    lines.append("p.pid = struct( ...")
    items = list(PID.items())
    for i, (k_, v_) in enumerate(items):
        lines.append(f"    '{k_}', {float(v_):.8g}{', ...' if i < len(items) - 1 else ');'}")
    lines.append("% modele lineaire continu calcule par model.py (controle de balbot_plant.m)")
    lines.append("p.A_check = [" + "; ".join(" ".join(f"{x:.10g}" for x in row) for row in A) + "];")
    lines.append("p.B_check = [" + "; ".join(f"{x:.10g}" for x in B[:, 0]) + "];")
    with open(path, "w") as f:
        f.write("\n".join(lines) + "\n")


def report():
    """Rapport lisible : chaque parametre, sa source, et ce qui en decoule."""
    rows = [
        ("rayon de roue", r * 1000, "mm"), ("voie", W * 1000, "mm"), ("masse d'une roue", m_w * 1000, "g"),
        ("masse du corps", M * 1000, "g"), ("hauteur du CdG", l * 1000, "mm"),
        ("inertie du corps", I_b * 1e4, "kg.cm2"), ("hauteur de l'IMU", d_imu * 1000, "mm"),
        ("rapport de reduction", n_gear, ":1"), ("resistance moteur", R_m, "ohm"),
        ("constante de fcem Ke", Ke, "V.s/rad"), ("constante de couple Kt", Kt, "N.m/A"),
        ("inertie d'un rotor", J_rotor * 1e7, "x1e-7 kg.m2"),
    ]
    print("\n=== Parametres du modele (tools/robot_params.py) ===")
    for name, v, unit in rows:
        src = SOURCE.get(name, "estime")
        print(f"  {name:24s} {v:10.4g} {unit:12s} {'MESURE' if src == 'mesure' else 'estime'}")
    print(f"  pont H                   {DRIVER:>10s}              (App/Inc/app_config.h)")
    print(f"  batterie                 {V_batt:10.2f} V            -> {V_max_motor:.2f} V max aux moteurs")
    print("\n=== Ce qui en decoule ===")
    print(f"  vitesse de roue par volt : {r / Ke:.3f} m/s/V (a vide {v_noload:.2f} m/s sous {V_nom:.0f} V)")
    ol = sorted(complex(e).real for e in eig_ol)
    print(f"  poles en boucle ouverte  : {', '.join(f'{p_:+.1f}' for p_ in ol)} /s"
          f"  (le pole positif = vitesse de chute : {1 / max(ol):.2f} s)")
    print(f"  PID angle  KP KI KD      : {PID['KP']:.2f}  {PID['KI']:.2f}  {PID['KD']:.3f}")
    print(f"  PI vitesse KP_V KI_V     : {PID['KP_V']:.2f}  {PID['KI_V']:.2f}   (U_V_MAX {PID['U_V_MAX']:.1f} V)")
    print(f"  PD lacet   KP_PSI KD_PSI : {PID['KP_PSI']:.3f}  {PID['KD_PSI']:.3f}")
    cl = np.log(np.linalg.eigvals(Ad - Bd @ K).astype(complex)) / Ts
    print(f"  poles en boucle fermee   : {', '.join(f'{c_.real:.1f}{c_.imag:+.1f}j' for c_ in cl)} /s")
    print(f"  angle max rattrapable    : {th_rec:.0f} deg (couple moteur a la limite de courant)")
    if SPIN:
        print(f"  essai 'y'                : pente {SPIN['slope']:.3f} (rad/s)/V, ecart type {SPIN['resid']:.3f} rad/s, "
              f"t63 {SPIN['t63'] * 1000 if SPIN['t63'] else float('nan'):.1f} ms")
        if P.SPIN_TEST_DEADBAND_V is not None:
            print(f"  zone morte conseillee    : d {P.SPIN_TEST_DEADBAND_V + SPIN['v0']:.2f}  "
                  f"(pendant l'essai d = {P.SPIN_TEST_DEADBAND_V:.2f}, reste {SPIN['v0']:+.2f} V)")
        if J_ROTOR_NOTE:
            print("  !", J_ROTOR_NOTE)
    # par ordre d'influence sur les gains (README section 12)
    todo = []
    if SOURCE.get("rapport de reduction") != "mesure":
        todo.append("rapport de reduction (GEAR_RATIO)")
    if not SPIN:
        todo.append("essai 'y' sur le robot (inertie rotor + Ke + zone morte)")
    todo += [n for n in ("rayon de roue", "resistance moteur", "masse du corps", "hauteur du CdG",
                         "inertie du corps") if SOURCE.get(n) != "mesure"]
    if todo:
        print("\n  A mesurer, du plus influent au moins influent (README section 12) :")
        for t_ in todo:
            print("    - " + t_)
    if th_rec < 15:
        print(f"  ! le moteur ne peut rattraper que {th_rec:.0f} deg : robot lourd ou haut, ou tension faible")


def main():
    res = {
        "M_body": M, "l": l, "I_b": I_b, "m_wheel": m_w, "I_w": I_w, "r": r,
        "m_tot": m_tot, "z_P1": z_P1, "z_P2": z_P2, "z_P3": z_P3,
        "R": R_m, "Ke": Ke, "Kt": Kt, "J_rotor_reflected_each": J_rotor * n_gear ** 2,
        "a": a, "b": b, "c": c, "alpha": alpha, "beta": beta,
        "A": A.tolist(), "B": B.flatten().tolist(),
        "eig_ol": [complex(e).real for e in eig_ol],
        "K": K.flatten().tolist(), "Ky": Ky.flatten().tolist(),
        "eig_cl_cont": [[complex(e).real, complex(e).imag] for e in eig_cl_c],
        "v_noload": v_noload, "tau_avail_motor": tau_avail_motor, "theta_recover_deg": th_rec,
        "tau_hold_5deg_total": tau_hold(math.radians(5)), "tau_hold_10deg_total": tau_hold(math.radians(10)),
        "I_hold_5deg_each": I_hold_5deg, "F_slip": F_slip, "tau_slip_total": tau_slip_total,
        "CPR_wheel": CPR_wheel, "Kalman_K_ss": Kk_ss.tolist(), "tau_cf": tau_cf,
        "J_yaw": J_yaw, "V_max_motor": V_max_motor,
        "components": [(n, m, z) for n, m, z, _, _ in components],
    }
    with open(os.path.join(HERE, "model_results.json"), "w") as f:
        json.dump(res, f, indent=1)
    app = os.path.join(ROOT, "firmware", "App")
    if not os.path.isdir(app):          # paquet CubeIDE : App/ a la racine
        app = os.path.join(ROOT, "App")
    hdr = os.path.join(app, "Inc", "model_gains.h")
    os.makedirs(os.path.dirname(hdr), exist_ok=True)
    write_gains_header(hdr)
    mfile = os.path.join(ROOT, "matlab", "balbot_params.m")
    write_matlab_params(mfile)
    report()
    print("\ngains ecrits dans", os.path.relpath(hdr, ROOT), "-> recompile et flashe le firmware")
    print("parametres MATLAB ecrits dans", os.path.relpath(mfile, ROOT), "-> matlab/tune_pid.m")

    if "--no-plot" in sys.argv:
        return
    log = simulate(encoders=ENCODERS)
    np.savetxt(os.path.join(FIG, "sim_log.csv"), log, delimiter=",",
               header="t,theta_deg,theta_kf_deg,theta_acc_deg,x,x_est,xd,u,bias_deg", comments="")
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    fig, ax = plt.subplots(3, 1, figsize=(8, 7), sharex=True)
    ax[0].plot(log[:, 0], log[:, 3], color="0.8", lw=0.6, label="angle accelerometre seul")
    ax[0].plot(log[:, 0], log[:, 1], "k", lw=1.2, label="angle reel")
    ax[0].plot(log[:, 0], log[:, 2], "C0--", lw=1.0, label="estimation Kalman")
    ax[0].set_ylabel("theta (deg)"); ax[0].legend(fontsize=8); ax[0].set_ylim(-15, 15)
    ax[1].plot(log[:, 0], log[:, 4], "k", label="x reel"); ax[1].plot(log[:, 0], log[:, 5], "C0--", label="x estime")
    ax[1].set_ylabel("x (m)"); ax[1].legend(fontsize=8)
    ax[2].plot(log[:, 0], log[:, 7], "C3"); ax[2].set_ylabel("u (V)"); ax[2].set_xlabel("t (s)")
    for a_ in ax:
        a_.grid(alpha=0.3)
        a_.axvline(3.0, color="0.5", ls=":"); a_.axvline(5.0, color="0.5", ls=":")
    fig.suptitle("Depart a 6 deg, poussee 2 N x 50 ms a t=3 s, consigne 0,3 m/s a t=5 s")
    fig.tight_layout()
    fig.savefig(os.path.join(FIG, "simulation.png"), dpi=130)
    print("max |theta| apres 1 s :", np.max(np.abs(log[log[:, 0] > 1.0, 1])))
    print("max |u| :", np.max(np.abs(log[:, 7])))
    print("err Kalman rms (deg):", np.sqrt(np.mean((log[:, 1] - log[:, 2]) ** 2)))
    print("err accel rms (deg):", np.sqrt(np.mean((log[:, 1] - log[:, 3]) ** 2)))


if __name__ == "__main__":
    main()
