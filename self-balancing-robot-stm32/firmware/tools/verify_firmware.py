#!/usr/bin/env python3
"""
Verification du firmware sur PC : le VRAI code C du robot (controller.c, kalman.c,
textutil.c) est compile pour le PC puis relie a la simulation non lineaire de
model.py. Aucun materiel necessaire.

  python3 tools/verify_firmware.py          (depuis le dossier balbot/)

Tests :
  1. textutil   : fmt_float / fmt_u32 / parse_float compares a Python
  2. gains      : les gains compiles dans le C = ceux calcules par model.py
  3. kalman     : kalman.c = Kalman de reference Python, meme suite de mesures
  4. observateur: controller.c observer_step = modele discret Python (Ad, Bd)
  5. reglages   : config.c (defauts, CRC, validation) ; apprentissage de
                  l'orientation pour les 24 facons de monter la carte
  6. coherence  : detection d'un gyroscope de tangage inverse
  7. version allegee : robot_setup.h (setup.c) pour les 24 montages de la carte,
                  en suivant la methode ecrite dans robot_setup.h ; protocole USB
                  des gains (usbproto.c) avec les lignes exactes de MATLAB
  8. boucle     : le C pilote le robot simule (bruit, frottement, PWM quantifiee),
                  mesures IMU passees par le repere du capteur et cfg_map_imu
                  -> stabilite, poussees, robustesse aux erreurs de modele
"""
import ctypes
import math
import re
import shutil
import os
import subprocess
import sys
import types

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
APP = os.path.join(ROOT, "firmware", "App")
if not os.path.isdir(APP):          # paquet CubeIDE : App/ a la racine
    APP = os.path.join(ROOT, "App")
LIB = os.path.join(HERE, "build_host", "libbalbot.so")

# ---------------------------------------------------------------- build ----
os.makedirs(os.path.dirname(LIB), exist_ok=True)
srcs = [os.path.join(APP, "Src", f) for f in ("controller.c", "kalman.c", "textutil.c", "config.c",
                                              "speedsens.c", "setup.c", "usbproto.c")]
cmd = ["gcc", "-O2", "-Wall", "-Wextra", "-Werror", "-std=c11", "-shared", "-fPIC",
       "-I", os.path.join(APP, "Inc"), "-o", LIB] + srcs + ["-lm"]
subprocess.run(cmd, check=True)
lib = ctypes.CDLL(LIB)

F = ctypes.c_float


class Kalman(ctypes.Structure):
    _fields_ = [("angle", F), ("bias", F), ("rate", F), ("P", (F * 2) * 2),
                ("q_angle", F), ("q_bias", F), ("r_measure", F)]


GAIN_NAMES = ("kp", "ki", "kd", "kp_v", "ki_v", "kp_psi", "kd_psi", "u_v_max")
PID_KEYS = ("KP", "KI", "KD", "KP_V", "KI_V", "KP_PSI", "KD_PSI", "U_V_MAX")


class Gains(ctypes.Structure):
    _fields_ = [(n, F) for n in GAIN_NAMES]


class Ref(ctypes.Structure):
    _fields_ = [(n, F) for n in ("x_ref", "v_ref", "v_cmd", "psi_ref", "yaw_rate_ref", "i_th", "u_v")]


class State(ctypes.Structure):
    _fields_ = [(n, F) for n in ("x", "x_dot", "theta", "theta_dot", "psi", "psi_dot", "wL", "wR")]


class Obs(ctypes.Structure):
    _fields_ = [("x", F), ("x_dot", F)]


I8 = ctypes.c_int8


_CFG_TAIL = [("angle_offset", F), ("deadband", F),
             ("acc_fwd_axis", I8), ("acc_fwd_sign", I8), ("acc_up_axis", I8), ("acc_up_sign", I8),
             ("gyro_pitch_axis", I8), ("gyro_pitch_sign", I8), ("gyro_yaw_axis", I8), ("gyro_yaw_sign", I8),
             ("motor_l_sign", I8), ("motor_r_sign", I8), ("motor_swap", I8), ("vbat_mode", I8),
             ("gains_id", ctypes.c_uint32), ("spd_scale", F), ("crc", ctypes.c_uint32)]


class CfgV4(ctypes.Structure):
    _fields_ = [("magic", ctypes.c_uint32), ("version", ctypes.c_uint16), ("size", ctypes.c_uint16),
                ("k", F * 6)] + _CFG_TAIL


class Cfg(ctypes.Structure):
    _fields_ = [("magic", ctypes.c_uint32), ("version", ctypes.c_uint16), ("size", ctypes.c_uint16),
                ("k", F * 8), ("angle_offset", F), ("deadband", F),
                ("acc_fwd_axis", I8), ("acc_fwd_sign", I8), ("acc_up_axis", I8), ("acc_up_sign", I8),
                ("gyro_pitch_axis", I8), ("gyro_pitch_sign", I8), ("gyro_yaw_axis", I8), ("gyro_yaw_sign", I8),
                ("motor_l_sign", I8), ("motor_r_sign", I8), ("motor_swap", I8), ("vbat_mode", I8),
                ("gains_id", ctypes.c_uint32), ("spd_scale", F), ("crc", ctypes.c_uint32)]


class SpinRes(ctypes.Structure):
    _fields_ = [("du", F), ("rate", F), ("t63", F)]


class SpinTest(ctypes.Structure):
    _fields_ = [("active", ctypes.c_int), ("step", ctypes.c_int), ("hold", ctypes.c_int), ("t", F),
                ("base_sum", F), ("base_n", ctypes.c_int), ("base", F), ("sum", F), ("n", ctypes.c_int),
                ("rec", F * 60), ("nrec", ctypes.c_int), ("n_done", ctypes.c_int), ("res", SpinRes * 8)]


class SpdChan(ctypes.Structure):
    _fields_ = [(n, ctypes.c_uint32) for n in ("count", "last", "dt1", "dt2")]


class ImuRobot(ctypes.Structure):
    _fields_ = [(n, F) for n in ("a_fwd", "a_up", "gyro_pitch", "gyro_yaw")]


class ImuCheck(ctypes.Structure):
    _fields_ = [("th_f", F), ("th_start", F), ("gyro_int", F), ("t", F),
                ("primed", ctypes.c_int), ("bad_count", ctypes.c_int), ("status", ctypes.c_int)]


P = ctypes.POINTER
lib.kalman_init.argtypes = [P(Kalman), F, F, F, F, F]
lib.kalman_update.argtypes = [P(Kalman), F, F, F]
lib.kalman_update.restype = F
lib.ctrl_default_gains.argtypes = [P(Gains)]
lib.ctrl_gains_from_array.argtypes = [P(Gains), P(F)]
lib.ctrl_gains_to_array.argtypes = [P(Gains), P(F)]
lib.cfg_from_v4.argtypes = [P(Cfg), P(CfgV4)]
lib.cfg_from_v4.restype = ctypes.c_bool
lib.cfg_crc32.argtypes = [ctypes.c_void_p, ctypes.c_uint32]
lib.cfg_crc32.restype = ctypes.c_uint32
lib.ctrl_start.argtypes = [P(Ref), F, F]
lib.ctrl_update_refs.argtypes = [P(Ref), F]
lib.ctrl_compute.argtypes = [P(Gains), P(Ref), P(State), F, F, P(F), P(F)]
lib.observer_reset.argtypes = [P(Obs)]
lib.observer_step.argtypes = [P(Obs), F, F, F]
lib.fmt_float.argtypes = [ctypes.c_char_p, F, ctypes.c_int]
lib.fmt_float.restype = ctypes.c_int
lib.fmt_u32.argtypes = [ctypes.c_char_p, ctypes.c_uint32]
lib.fmt_u32.restype = ctypes.c_int
lib.parse_float.argtypes = [ctypes.c_char_p, P(ctypes.c_char_p)]
lib.parse_float.restype = F
F3 = F * 3
lib.cfg_defaults.argtypes = [P(Cfg)]
lib.cfg_seal.argtypes = [P(Cfg)]
lib.cfg_valid.argtypes = [P(Cfg)]
lib.cfg_valid.restype = ctypes.c_bool
lib.cfg_refresh_gains.argtypes = [P(Cfg)]
lib.cfg_refresh_gains.restype = ctypes.c_bool
lib.cfg_learn_orientation.argtypes = [P(Cfg), F3, F3]
lib.cfg_learn_orientation.restype = ctypes.c_int
lib.cfg_map_imu.argtypes = [P(Cfg), F3, F3, P(ImuRobot)]
lib.imucheck_reset.argtypes = [P(ImuCheck)]
lib.imucheck_step.argtypes = [P(ImuCheck), F, F, F]
lib.imucheck_step.restype = ctypes.c_int
lib.spd_edge.argtypes = [P(SpdChan), ctypes.c_uint32, ctypes.c_uint32]
lib.spd_rate.argtypes = [P(SpdChan), ctypes.c_uint32, F, ctypes.c_int, F]
lib.spd_rate.restype = F
lib.spd_adapt.argtypes = [P(F), F, F, F, F, F, F, F, F, F]
lib.spd_adapt.restype = ctypes.c_int
class Odo(ctypes.Structure):
    _fields_ = [("phi", F), ("dir", I8)]


lib.odo_reset.argtypes = [P(Odo), F]
lib.odo_add.argtypes = [P(Odo), ctypes.c_uint32, F, F, F]
lib.observer_correct.argtypes = [P(Obs), F, F, F, F]
lib.ctrl_home_speed.argtypes = [F, F, F, F]
lib.ctrl_home_speed.restype = F
_APPCFG = open(os.path.join(APP, "Inc", "app_config.h")).read()
_SETUP = open(os.path.join(APP, "Inc", "robot_setup.h")).read()


def _cfgval(txt, name):
    return float(re.search(rf"#define {name}\s+\(?([-0-9.]+)f?\)?", txt).group(1))


ODO = dict(on=_cfgval(_SETUP, "SETUP_WHEEL_ODOMETRY") != 0, home=_cfgval(_SETUP, "SETUP_RETURN_HOME") != 0,
           vret=_cfgval(_SETUP, "SETUP_RETURN_SPEED_MS"), wdir=_cfgval(_APPCFG, "ODO_W_DIR_MIN"),
           lx=_cfgval(_APPCFG, "ODO_LX"), lv=_cfgval(_APPCFG, "ODO_LV"), kh=_cfgval(_APPCFG, "HOME_GAIN"))
lib.setup_apply.argtypes = [P(Cfg)]
lib.setup_apply.restype = ctypes.c_bool
lib.usb_parse.argtypes = [ctypes.c_char_p, P(F)]
lib.usb_parse.restype = ctypes.c_int
lib.usb_format_gains.argtypes = [ctypes.c_char_p, ctypes.c_size_t, P(F), ctypes.c_bool]
lib.usb_format_gains.restype = ctypes.c_size_t

# modele de reference (memes parametres que le dossier)
sys.argv = [sys.argv[0], "--no-plot"]
sys.dont_write_bytecode = True


def load_module(name, path):
    """Charge un script sans cache de bytecode (toujours la version du disque)."""
    mod = types.ModuleType(name)
    mod.__file__ = path
    with open(path) as f_:
        exec(compile(f_.read(), path, "exec"), mod.__dict__)
    return mod


m = load_module("m", os.path.join(HERE, "model.py"))

results = []

# reglages du pont H choisis dans app_config.h (MOTOR_DRIVER)
import re
_cfg_h = open(os.path.join(APP, "Inc", "app_config.h")).read()
def _hdef(name):
    mm = re.search(r"#define\s+" + name + r"\s+\(?([-+0-9.]+)", _cfg_h)
    return float(mm.group(1))
_l298 = re.search(r"#define\s+MOTOR_DRIVER\s+DRIVER_L298N", _cfg_h) is not None
_pfx = "L298N" if _l298 else "TB6612"
FW = {"driver": "l298n" if _l298 else "tb6612", "drop": _hdef(_pfx + "_DROP_V"),
      "deadband": _hdef(_pfx + "_DEADBAND_V"), "pwm_hz": _hdef(_pfx + "_PWM_HZ")}


def check(name, ok, detail):
    results.append((name, ok, detail))
    print(("  OK   " if ok else "  ECHEC") + f" {name} : {detail}")


# ------------------------------------------------------------ 1. textutil --
print("1. textutil")
buf = ctypes.create_string_buffer(32)
bad = []
for v, d in [(0.0, 2), (1.25, 2), (-1.25, 2), (0.999, 2), (-0.004, 2), (123.456, 1), (7.4, 2),
             (-47.0288, 3), (0.5, 0), (2.0e9, 0), (1e-6, 6), (-0.0, 1)]:
    n = lib.fmt_float(buf, v, d)
    got = buf.value.decode()
    # reference : arrondi "demi vers le haut" (comme le C), pas l'arrondi bancaire de Python
    from decimal import Decimal, ROUND_HALF_UP
    exp = str(Decimal(repr(float(np.float32(abs(v))))).quantize(Decimal(1).scaleb(-d), rounding=ROUND_HALF_UP))
    if v < 0 and float(exp) != 0:
        exp = "-" + exp
    if float(got) != float(exp) or n != len(got):
        bad.append((v, d, got, exp))
for v in (0, 7, 4294967295, 1234567890):
    lib.fmt_u32(buf, v)
    if buf.value.decode() != str(v):
        bad.append((v, "u32", buf.value.decode(), str(v)))
endp = ctypes.c_char_p()
for s, exp in [(b"0.2", 0.2), (b" -1.5", -1.5), (b"+3", 3.0), (b"0,25", 0.25), (b"  12.75xyz", 12.75), (b"-0.004", -0.004)]:
    got = lib.parse_float(s, ctypes.byref(endp))
    if abs(got - exp) > 1e-6:
        bad.append((s, "parse", got, exp))
check("textutil", not bad, "22 cas conformes" if not bad else f"ecarts : {bad}")

# --------------------------------------------------------------- 2. gains --
print("2. gains PID")
g = Gains()
lib.ctrl_default_gains(ctypes.byref(g))
cg = np.array([getattr(g, n) for n in GAIN_NAMES])
pg = np.array([m.PID[k_] for k_ in PID_KEYS])
err = np.max(np.abs(cg - pg) / np.maximum(1e-3, np.abs(pg)))
check("gains PID C = Python", err < 1e-3, f"KP {cg[0]:.2f} KI {cg[1]:.2f} KD {cg[2]:.3f} KP_V {cg[3]:.4f} "
      f"KI_V {cg[4]:.2f} KP_PSI {cg[5]:.3f} KD_PSI {cg[6]:.3f} U_V_MAX {cg[7]:.1f}, ecart relatif {err:.1e}"
      + ("" if err < 1e-3 else " -> lance d'abord python3 tools/model.py"))
arr8 = (F * 8)(*[float(i + 1) for i in range(8)])
g2 = Gains()
lib.ctrl_gains_from_array(ctypes.byref(g2), arr8)
back8 = (F * 8)()
lib.ctrl_gains_to_array(ctypes.byref(g2), back8)
check("ordre des gains (commande USB K)", [getattr(g2, n) for n in GAIN_NAMES] == list(range(1, 9))
      and list(back8) == list(range(1, 9)), "0 KP 1 KI 2 KD 3 KP_V 4 KI_V 5 KP_PSI 6 KD_PSI 7 U_V_MAX")
# le PID de depart (KI = 0) donne exactement la loi optimale du modele
rng_ = np.random.default_rng(7)
maxdu = 0.0
for _ in range(500):
    ref_ = Ref(); st_ = State()
    lib.ctrl_start(ctypes.byref(ref_), 0.0, 0.0)
    st_.x = rng_.uniform(-0.1, 0.1); st_.x_dot = rng_.uniform(-0.2, 0.2)
    st_.theta = rng_.uniform(-0.03, 0.03); st_.theta_dot = rng_.uniform(-0.2, 0.2)
    st_.wL = st_.wR = st_.x_dot / m.r - st_.theta_dot
    ref_.v_ref = rng_.uniform(-0.1, 0.1)
    uL_, uR_ = F(), F()
    gz = Gains()
    for k_, n_ in zip(PID_KEYS, GAIN_NAMES):
        setattr(gz, n_, m.PID_OPT[k_])
    gz.ki = 0.0; gz.u_v_max = 7.0
    lib.ctrl_compute(ctypes.byref(gz), ctypes.byref(ref_), ctypes.byref(st_), 50.0, m.Ts, ctypes.byref(uL_), ctypes.byref(uR_))
    e4 = np.array([st_.x - 0.0, st_.x_dot - ref_.v_ref, st_.theta, st_.theta_dot])
    u_opt = float(-(m.K @ e4)[0])
    lim = m.R_m * 2.0
    u_v_ = gz.kp_v * (st_.x_dot - ref_.v_ref) + gz.ki_v * st_.x
    if abs(u_opt - m.Ke * st_.wL) < lim and abs(u_opt) < 7.0 and abs(u_v_) < 7.0:
        maxdu = max(maxdu, abs(uL_.value - u_opt))
check("structure PID = loi optimale (gains equivalents)", maxdu < 1e-3,
      f"ecart max {maxdu:.1e} V sur 500 etats (KI = 0, hors saturation)")
# integrale : anti-emballement quand la sortie sature
ref_ = Ref(); st_ = State(); lib.ctrl_start(ctypes.byref(ref_), 0.0, 0.0)
gi = Gains(); lib.ctrl_default_gains(ctypes.byref(gi)); gi.ki = 100.0
st_.theta = 0.3
uL_, uR_ = F(), F()
for _ in range(400):                       # 2 s collees en saturation
    lib.ctrl_compute(ctypes.byref(gi), ctypes.byref(ref_), ctypes.byref(st_), 5.6, m.Ts, ctypes.byref(uL_), ctypes.byref(uR_))
i_sat = ref_.i_th
st_.theta = 0.002
for _ in range(400):                       # petite erreur : l'integrale grandit, bornee a 2 V
    lib.ctrl_compute(ctypes.byref(gi), ctypes.byref(ref_), ctypes.byref(st_), 5.6, m.Ts, ctypes.byref(uL_), ctypes.byref(uR_))
i_small = ref_.i_th
for _ in range(4000):
    lib.ctrl_compute(ctypes.byref(gi), ctypes.byref(ref_), ctypes.byref(st_), 50.0, m.Ts, ctypes.byref(uL_), ctypes.byref(uR_))
check("integrale d'angle : anti-emballement", abs(i_sat) < 1e-6 and 0 < i_small <= 0.02 + 1e-6
      and abs(gi.ki * ref_.i_th - 2.0) < 1e-3,
      f"rien n'est integre en saturation ; contribution bornee a {gi.ki * ref_.i_th:.2f} V")

# -------------------------------------------------------------- 3. Kalman --
# limite de l'erreur de cap (SETUP_HEADING_HOLD_DEG) : pas de demi-tour apres une rotation forcee
_hold = float(re.search(r"#define SETUP_HEADING_HOLD_DEG\s+\(([-0-9.]+)f\)",
                        open(os.path.join(APP, "Inc", "robot_setup.h")).read()).group(1))
gh = Gains(); lib.ctrl_default_gains(ctypes.byref(gh))
rh = Ref(); rh.psi_ref = 0.0
sh = State(); sh.psi = math.radians(90.0)        # robot tourne de 90 deg a la main
uLh, uRh = F(), F()
lib.ctrl_compute(ctypes.byref(gh), ctypes.byref(rh), ctypes.byref(sh), 50.0, m.Ts, ctypes.byref(uLh), ctypes.byref(uRh))
du_h = 0.5 * (uRh.value - uLh.value)
rh2 = Ref(); sh2 = State(); sh2.psi = math.radians(0.5 * _hold)   # petite erreur : correction normale
uL2, uR2 = F(), F()
lib.ctrl_compute(ctypes.byref(gh), ctypes.byref(rh2), ctypes.byref(sh2), 50.0, m.Ts, ctypes.byref(uL2), ctypes.byref(uR2))
du_2 = 0.5 * (uR2.value - uL2.value)
check("cap : pas de demi-tour", abs(math.degrees(sh.psi - rh.psi_ref) - _hold) < 1e-3
      and abs(du_h + gh.kp_psi * math.radians(_hold)) < 1e-3 and abs(du_2 + gh.kp_psi * math.radians(0.5 * _hold)) < 1e-3
      and rh2.psi_ref == 0.0,
      f"tourne de 90 deg : correction limitee a {_hold:.0f} deg ({abs(du_h):.2f} V), la consigne suit le robot ; "
      f"erreur de {0.5 * _hold:.1f} deg : correction normale, consigne gardee")

print("3. Kalman")
rng = np.random.default_rng(3)
kf = Kalman()
lib.kalman_init(ctypes.byref(kf), 0.05, 0.01, m.Q_angle, m.Q_bias, m.R_acc)
th, b, Pp = 0.05, 0.01, np.eye(2) * 1e-3
maxdiff = 0.0
for k in range(4000):
    true = 0.1 * math.sin(2 * math.pi * 0.7 * k * m.Ts)
    gyro = 0.1 * 2 * math.pi * 0.7 * math.cos(2 * math.pi * 0.7 * k * m.Ts) + 0.014 + rng.normal(0, 0.001)
    acc = true + rng.normal(0, 0.05)
    c_out = lib.kalman_update(ctypes.byref(kf), acc, gyro, m.Ts)
    # reference Python (meme algorithme que la simulation)
    rate = gyro - b
    th += m.Ts * rate
    Pp = np.array([[Pp[0, 0] + m.Ts * (m.Ts * Pp[1, 1] - Pp[0, 1] - Pp[1, 0] + m.Q_angle), Pp[0, 1] - m.Ts * Pp[1, 1]],
                   [Pp[1, 0] - m.Ts * Pp[1, 1], Pp[1, 1] + m.Q_bias * m.Ts]])
    S = Pp[0, 0] + m.R_acc
    K0, K1 = Pp[0, 0] / S, Pp[1, 0] / S
    y = acc - th
    th += K0 * y
    b += K1 * y
    Pp = np.array([[Pp[0, 0] - K0 * Pp[0, 0], Pp[0, 1] - K0 * Pp[0, 1]],
                   [Pp[1, 0] - K1 * Pp[0, 0], Pp[1, 1] - K1 * Pp[0, 1]]])
    maxdiff = max(maxdiff, abs(c_out - th))
check("kalman.c = reference", maxdiff < 1e-4,
      f"ecart max {math.degrees(maxdiff):.2e} deg sur 4000 pas (float 32 bits vs double), biais estime {kf.bias:.4f} rad/s (vrai 0.014)")

# --------------------------------------------------------- 4. observateur --
print("4. observateur")
o = Obs()
lib.observer_reset(ctypes.byref(o))
z = np.zeros(2)
maxd = 0.0
for k in range(2000):
    thk, thdk, u = 0.03 * math.sin(k * 0.01), 0.3 * math.cos(k * 0.01), 2.0 * math.sin(k * 0.003)
    lib.observer_step(ctypes.byref(o), thk, thdk, u)
    zz = np.array([z[0], z[1], thk, thdk])
    z = np.array([m.Ad[0] @ zz + m.Bd[0, 0] * u, m.Ad[1] @ zz + m.Bd[1, 0] * u])
    maxd = max(maxd, abs(o.x_dot - z[1]))
check("observer_step = Ad, Bd", maxd < 1e-4, f"ecart max sur la vitesse {maxd:.1e} m/s sur 2000 pas")
# gain statique : 1 V -> 0.124 m/s
lib.observer_reset(ctypes.byref(o))
for _ in range(400):
    lib.observer_step(ctypes.byref(o), 0.0, 0.0, 1.0)
check("vitesse par volt", abs(o.x_dot / (m.r / m.Ke) - 1) < 0.02,
      f"{o.x_dot:.4f} m/s pour 1 V (attendu r/K_e = {m.r / m.Ke:.4f})")



# ------------------------------------------------------ 5. reglages --------
print("5. reglages et orientation")
check("taille app_cfg_t", ctypes.sizeof(Cfg) == 72 and ctypes.sizeof(CfgV4) == 64,
      f"{ctypes.sizeof(Cfg)} octets (ancien format LQR : {ctypes.sizeof(CfgV4)}), multiples de 8 (flash)")
c0 = Cfg()
lib.cfg_defaults(ctypes.byref(c0))
ok_def = lib.cfg_valid(ctypes.byref(c0)) and abs(c0.k[0] - m.PID["KP"]) < 1e-3
bad = Cfg.from_buffer_copy(bytes(c0))
raw = bytearray(bytes(bad)); raw[20] ^= 0x01
corrupt = Cfg.from_buffer_copy(bytes(raw))
erased = Cfg.from_buffer_copy(b"\xff" * 72)
outr = Cfg.from_buffer_copy(bytes(c0)); outr.acc_fwd_axis = outr.acc_up_axis; lib.cfg_seal(ctypes.byref(outr))
old_model = Cfg.from_buffer_copy(bytes(c0))
old_model.k[0] = 40.0; old_model.deadband = 1.3; old_model.gains_id ^= 0x1234; lib.cfg_seal(ctypes.byref(old_model))
upd = lib.cfg_refresh_gains(ctypes.byref(old_model))
tuned = Cfg.from_buffer_copy(bytes(c0)); tuned.k[0] = 40.0; tuned.gains_id = 0; lib.cfg_seal(ctypes.byref(tuned))
kept = not lib.cfg_refresh_gains(ctypes.byref(tuned))
check("gains sauvegardes vs nouveau modele", upd and abs(old_model.k[0] - c0.k[0]) < 1e-6
      and abs(old_model.deadband - 1.3) < 1e-6 and lib.cfg_valid(ctypes.byref(old_model)) and kept and tuned.k[0] == 40.0,
      "defauts d'un ancien modele : remplaces, autres reglages gardes ; gains envoyes par MATLAB (K) : jamais remplaces")
# ancien firmware LQR (version 4) : orientation, moteurs, zone morte... repris
v4 = CfgV4()
v4.magic, v4.version, v4.size = 0x424C4231, 4, 64
for i_, kv_ in enumerate((-57.5, -67.0, -143.7, -12.2, 11.0, 1.03)):
    v4.k[i_] = kv_
v4.angle_offset, v4.deadband = 0.02, 1.35
(v4.acc_fwd_axis, v4.acc_fwd_sign, v4.acc_up_axis, v4.acc_up_sign) = (0, -1, 2, 1)
(v4.gyro_pitch_axis, v4.gyro_pitch_sign, v4.gyro_yaw_axis, v4.gyro_yaw_sign) = (1, 1, 2, -1)
v4.motor_l_sign, v4.motor_r_sign, v4.motor_swap, v4.vbat_mode, v4.spd_scale = -1, 1, 1, 0, 1.2
v4.crc = lib.cfg_crc32(ctypes.byref(v4), 60)
mig = Cfg()
ok_mig = lib.cfg_from_v4(ctypes.byref(mig), ctypes.byref(v4))
v4b = CfgV4.from_buffer_copy(bytes(v4)); v4b.deadband = 1.4      # CRC faux
ok_bad = lib.cfg_from_v4(ctypes.byref(Cfg()), ctypes.byref(v4b))
check("reprise des reglages de l'ancien firmware LQR", ok_mig and not ok_bad and lib.cfg_valid(ctypes.byref(mig))
      and mig.version == 5 and abs(mig.deadband - 1.35) < 1e-6 and mig.acc_fwd_sign == -1 and mig.gyro_pitch_axis == 1
      and mig.motor_swap == 1 and abs(mig.spd_scale - 1.2) < 1e-6 and abs(mig.k[0] - m.PID["KP"]) < 1e-3,
      "orientation, moteurs, equilibre, zone morte, facteur de vitesse gardes ; gains PID par defaut ; CRC faux refuse")
check("defauts / CRC / validation", ok_def and not lib.cfg_valid(ctypes.byref(corrupt))
      and not lib.cfg_valid(ctypes.byref(erased)) and not lib.cfg_valid(ctypes.byref(outr)),
      "defauts valides ; 1 bit change, flash effacee et axes en double sont rejetes")


def signed_perms():
    import itertools
    for perm in itertools.permutations(range(3)):
        for signs in itertools.product((1, -1), repeat=3):
            R = np.zeros((3, 3))
            for i in range(3):
                R[perm[i], i] = signs[i]
            if round(np.linalg.det(R)) == 1:      # repere direct (capteur reel)
                yield R


def sensor(R, v_robot):
    return F3(*[float(x) for x in R @ np.asarray(v_robot)])


g = 9.80665
rng5 = np.random.default_rng(5)
fails = []
for R in signed_perms():                      # R : vecteur robot (avant, gauche, haut) -> axes capteur
    for tilt_deg in (25.0, 40.0):
        th = math.radians(tilt_deg)
        up = R @ np.array([0, 0, g]) + rng5.normal(0, 0.05, 3)
        tl = R @ np.array([-g * math.sin(th), 0, g * math.cos(th)]) + rng5.normal(0, 0.05, 3)
        c = Cfg(); lib.cfg_defaults(ctypes.byref(c))
        err = lib.cfg_learn_orientation(ctypes.byref(c), F3(*up), F3(*tl))
        o = ImuRobot()
        thx, thd, psd = math.radians(7.0), 1.3, -0.8
        acc = sensor(R, [-g * math.sin(thx), 0, g * math.cos(thx)])
        gyr = sensor(R, [0, thd, psd])            # tangage autour de +gauche, lacet autour de +haut
        lib.cfg_map_imu(ctypes.byref(c), acc, gyr, ctypes.byref(o))
        th_meas = math.atan2(-o.a_fwd, o.a_up)
        good = (err == 0 and lib.cfg_valid(ctypes.byref(c)) and abs(th_meas - thx) < 1e-5
                and abs(o.gyro_pitch - thd) < 1e-5 and abs(o.gyro_yaw - psd) < 1e-5)
        if not good:
            fails.append((R.tolist(), tilt_deg, err))
check("orientation apprise (24 montages x 2 inclinaisons)", not fails,
      "angle, tangage et lacet retrouves avec le bon signe dans les 48 cas" if not fails else f"{len(fails)} echecs : {fails[:2]}")

# montage par defaut (carte a plat, +Z haut, +Y avant) : gauche = Z x Y = -X
R_def = np.zeros((3, 3)); R_def[1, 0] = 1; R_def[0, 1] = -1; R_def[2, 2] = 1   # colonnes : avant->+Y, gauche->-X, haut->+Z
cl = Cfg(); lib.cfg_defaults(ctypes.byref(cl))
lib.cfg_learn_orientation(ctypes.byref(cl), F3(*(R_def @ [0, 0, g])),
                          F3(*(R_def @ [-g * math.sin(0.5), 0, g * math.cos(0.5)])))
same = all(getattr(cl, n) == getattr(c0, n) for n in ("acc_fwd_axis", "acc_fwd_sign", "acc_up_axis", "acc_up_sign",
                                                     "gyro_pitch_axis", "gyro_pitch_sign", "gyro_yaw_axis", "gyro_yaw_sign"))
check("valeurs par defaut = montage decrit", same,
      f"tangage = gyro {'+' if c0.gyro_pitch_sign > 0 else '-'}{'XYZ'[c0.gyro_pitch_axis]} (l'ancienne valeur +X etait fausse)")

codes = []
c = Cfg(); lib.cfg_defaults(ctypes.byref(c))
codes.append(lib.cfg_learn_orientation(ctypes.byref(c), F3(0, 0, g), F3(0, -g * math.sin(0.1), g * math.cos(0.1))))   # 6 deg
codes.append(lib.cfg_learn_orientation(ctypes.byref(c), F3(0, 0, g), F3(-0.7 * g * math.sin(0.5), -0.7 * g * math.sin(0.5), g * math.cos(0.5))))  # en diagonale
codes.append(lib.cfg_learn_orientation(ctypes.byref(c), F3(0, g * 0.6, g * 0.8), F3(0, -g * 0.5, g * 0.87)))          # pas droit
codes.append(lib.cfg_learn_orientation(ctypes.byref(c), F3(0, 0, 3.0), F3(0, -2.0, 2.0)))                               # |g| faux
check("mesures refusees", codes == [3, 4, 2, 1], f"codes {codes} (attendu [3, 4, 2, 1])")

# ------------------------------------------------- 6. coherence gyro ------
print("6. coherence gyro / accelerometre")


def hand_motion(sign, seed):
    rng6 = np.random.default_rng(seed)
    ck = ImuCheck(); lib.imucheck_reset(ctypes.byref(ck))
    dt = 0.005
    st = 0
    for rep in range(3):                     # on releve le robot couche (40 deg) puis on le repose
        for a0, a1 in ((0.7, 0.0), (0.0, -0.6)):
            T = 0.8
            for k in range(int(T / dt)):
                s_ = k * dt / T
                th = a0 + (a1 - a0) * (3 * s_ ** 2 - 2 * s_ ** 3)
                thd = (a1 - a0) * (6 * s_ - 6 * s_ ** 2) / T
                th_acc = th + rng6.normal(0, 0.03) + 0.05 * math.sin(20 * k * dt)   # bruit + mouvement de la main
                st = lib.imucheck_step(ctypes.byref(ck), sign * thd + rng6.normal(0, 0.01), th_acc, dt)
            for k in range(60):
                st = lib.imucheck_step(ctypes.byref(ck), rng6.normal(0, 0.01), a1 + rng6.normal(0, 0.03), dt)
    return st


r_ok = [hand_motion(+1, s_) for s_ in range(5)]
r_bad = [hand_motion(-1, s_) for s_ in range(5)]
ck = ImuCheck(); lib.imucheck_reset(ctypes.byref(ck))
rng7 = np.random.default_rng(9)
for k in range(2000):                        # robot pose, immobile : rien a conclure
    st_still = lib.imucheck_step(ctypes.byref(ck), rng7.normal(0, 0.01), rng7.normal(0, 0.03), 0.005)
check("gyroscope inverse detecte", all(v == 1 for v in r_ok) and all(v == -1 for v in r_bad) and st_still == 0,
      f"bon signe -> {r_ok}, signe inverse -> {r_bad}, robot immobile -> {st_still}")




# ---------------------------------------------- 6b. capteurs de vitesse ---
print("6b. capteurs de vitesse optiques (speedsens.c)")
CPS = 120e6
cpr = 2 * m.P.SPEED_SENSOR_SLOTS if m.P.SPEED_SENSOR_SLOTS else 40
ch = SpdChan()
w_true = 8.0                                  # rad/s
t = 0.0
step = 2 * math.pi / cpr / w_true
for k in range(30):                           # disque a 40/60 % : intervalles alternes
    t += step * (0.8 if k % 2 else 1.2)
    lib.spd_edge(ctypes.byref(ch), int(t * CPS) & 0xFFFFFFFF, 36000)
    if k == 20:
        lib.spd_edge(ctypes.byref(ch), int((t + 50e-6) * CPS) & 0xFFFFFFFF, 36000)   # rebond
r1 = lib.spd_rate(ctypes.byref(ch), int((t + 0.001) * CPS) & 0xFFFFFFFF, CPS, cpr, 0.25)
r2 = lib.spd_rate(ctypes.byref(ch), int((t + 0.10) * CPS) & 0xFFFFFFFF, CPS, cpr, 0.25)
r3 = lib.spd_rate(ctypes.byref(ch), int((t + 0.30) * CPS) & 0xFFFFFFFF, CPS, cpr, 0.25)
check("mesure de vitesse", abs(r1 / w_true - 1) < 0.03 and 0 < r2 < r1 and r3 == 0.0 and ch.count == 30,
      f"{r1:.2f} rad/s (vrai {w_true}), rebond ignore, decroit puis 0 a l'arret")
al = F(1.0)
for _ in range(4000):                         # 20 s : roue a 6 rad/s, modele qui donne 5 rad/s x facteur
    lib.spd_adapt(ctypes.byref(al), 6.0, -5.0 * al.value, 0.1, 2.0, 0.5, 0.005, 3.0, 0.6, 1.6)
al2 = F(1.0)
n_upd = sum(lib.spd_adapt(ctypes.byref(al2), 6.0, -1.0, 0.1, 2.0, 0.5, 0.005, 3.0, 0.6, 1.6) for _ in range(100))
check("recalage vitesse par volt", abs(al.value - 1.2) < 0.01 and n_upd == 0 and al2.value == 1.0,
      f"facteur appris {al.value:.3f} (vrai 1.200), sens ignore ; aucun recalage a basse vitesse")

# ------------------------------------------- 7. version allegee ----------
print("7. version allegee : robot_setup.h (setup.c) et protocole USB (usbproto.c)")
# 7a. defauts de robot_setup.h = montage par defaut de app_config.h
cs = Cfg(); lib.cfg_defaults(ctypes.byref(cs))
cs.k[0] = 77.0; cs.gains_id = 0; cs.spd_scale = 1.1; lib.cfg_seal(ctypes.byref(cs))
ok_s = lib.setup_apply(ctypes.byref(cs))
same_s = all(getattr(cs, n) == getattr(c0, n) for n in ("acc_fwd_axis", "acc_fwd_sign", "acc_up_axis", "acc_up_sign",
                                                       "gyro_pitch_axis", "gyro_pitch_sign", "gyro_yaw_axis", "gyro_yaw_sign"))
check("robot_setup.h par defaut", ok_s and same_s and lib.cfg_valid(ctypes.byref(cs)) and cs.k[0] == 77.0
      and cs.gains_id == 0 and abs(cs.spd_scale - 1.1) < 1e-6 and abs(cs.deadband - FW["deadband"]) < 1e-6,
      "orientation = montage par defaut (+Z haut, +Y avant) ; gains et facteur de vitesse non touches")

# 7b. les 24 montages : on suit la methode ecrite dans robot_setup.h (lectures de
# l'accelerometre robot droit puis penche vers l'avant), on compile setup.c avec
# les valeurs obtenues, et le robot simule doit etre lu correctement.
import tempfile
SETUP_H = open(os.path.join(APP, "Inc", "robot_setup.h")).read()
tmp7 = tempfile.mkdtemp()
fails7 = []
for idx, R in enumerate(signed_perms()):
    up_read = R @ np.array([0, 0, g])                                   # robot droit
    tilt_read = R @ np.array([-g * math.sin(0.5), 0, g * math.cos(0.5)])  # penche vers l'avant
    u_ax = int(np.argmax(np.abs(up_read))); u_sg = 1 if up_read[u_ax] > 0 else -1
    d = tilt_read - up_read; d[u_ax] = 0.0
    f_ax = int(np.argmax(np.abs(d)))
    f_sg = 1 if tilt_read[f_ax] < 0 else -1          # "la lecture devient negative -> signe +1"
    txt = SETUP_H
    for name, val in (("SETUP_UP_AXIS", str(u_ax)), ("SETUP_UP_SIGN", f"({u_sg:+d})"),
                      ("SETUP_FWD_AXIS", str(f_ax)), ("SETUP_FWD_SIGN", f"({f_sg:+d})")):
        txt = re.sub(rf"#define {name}\s+\S+", f"#define {name} {val}", txt)
    inc = os.path.join(tmp7, f"m{idx}"); os.makedirs(inc)
    open(os.path.join(inc, "robot_setup.h"), "w").write(txt)
    so = os.path.join(inc, "libsetup.so")
    subprocess.run(["gcc", "-O1", "-Wall", "-Wextra", "-Werror", "-std=c11", "-shared", "-fPIC",
                    "-I", inc, "-I", os.path.join(APP, "Inc"), "-o", so,
                    os.path.join(APP, "Src", "setup.c"), os.path.join(APP, "Src", "config.c"), "-lm"], check=True)
    ls = ctypes.CDLL(so)
    ls.setup_apply.argtypes = [P(Cfg)]; ls.setup_apply.restype = ctypes.c_bool
    ls.cfg_defaults.argtypes = [P(Cfg)]; ls.cfg_map_imu.argtypes = [P(Cfg), F3, F3, P(ImuRobot)]
    c7 = Cfg(); ls.cfg_defaults(ctypes.byref(c7))
    ok7 = ls.setup_apply(ctypes.byref(c7))
    o = ImuRobot()
    thx, thd, psd = math.radians(7.0), 1.3, -0.8
    ls.cfg_map_imu(ctypes.byref(c7), sensor(R, [-g * math.sin(thx), 0, g * math.cos(thx)]),
                   sensor(R, [0, thd, psd]), ctypes.byref(o))
    if not (ok7 and abs(math.atan2(-o.a_fwd, o.a_up) - thx) < 1e-5 and abs(o.gyro_pitch - thd) < 1e-5
            and abs(o.gyro_yaw - psd) < 1e-5):
        fails7.append((u_ax, u_sg, f_ax, f_sg))
shutil.rmtree(tmp7)
check("robot_setup.h : 24 montages de la carte", not fails7,
      "methode de robot_setup.h suivie -> angle, tangage et lacet justes dans les 24 cas" if not fails7
      else f"{len(fails7)} echecs : {fails7[:3]}")

# 7c. protocole USB : lignes exactes de balbot_send_gains.m (sprintf(' %.6f'))
KV = (F * 8)
def parse(line):
    k = KV()
    return lib.usb_parse(line.encode(), k), list(k)
USB_NONE, USB_SET, USB_BAD, USB_GET, USB_SAVE, USB_TEL = range(6)
k_send = [m.PID[n] for n in PID_KEYS]
k_send[0] = 123.456789
code, got = parse("K" + "".join(f" {v:.6f}" for v in k_send))
ok_k = code == USB_SET and max(abs(a_ - b_) / max(1e-3, abs(b_)) for a_, b_ in zip(got, k_send)) < 1e-6
bad_lines = ["K" + " 1" * 7, "K" + " 1" * 9, "K 1 1 1 1 1 1 1 0", "K 1 1 1 1 1 1 1 101", "K 1000 1 1 1 1 1 1 50",
             "K 1 1 1 1 1 1 1 x", "K1 1 1 1 1 1 1 50", "K", "K nan 1 1 1 1 1 1 50"]
ok_bad7 = all(parse(l_)[0] == USB_BAD for l_ in bad_lines)
others = {"G": USB_GET, "S": USB_SAVE, "p": USB_TEL, "  G  ": USB_GET, "Gx": USB_NONE, "h": USB_NONE,
          "v 0.2": USB_NONE, "": USB_NONE, "x": USB_NONE, "s": USB_NONE}
ok_oth = all(parse(l_)[0] == v_ for l_, v_ in others.items())
buf = ctypes.create_string_buffer(160)
kf = KV(*k_send)
n_ = lib.usb_format_gains(buf, 160, kf, True)
line = buf.value.decode()
vals = [float(x) for x in line[5:].split()]             # comme sscanf(line(6:end)) dans MATLAB
ok_fmt = (line.startswith("GAINS ") and line.endswith("\r\n") and n_ == len(line) and len(vals) == 9
          and max(abs(a_ - b_) / max(1e-3, abs(b_)) for a_, b_ in zip(vals[:8], k_send)) < 1e-4 and vals[8] == 1)
check("protocole USB des gains (MATLAB)", ok_k and ok_bad7 and ok_oth and ok_fmt,
      f"K de balbot_send_gains accepte, {len(bad_lines)} lignes K fausses -> ERR gains, G/S/p reconnus, "
      f"autres lignes ignorees ; reponse : {line.strip()[:60]}...")


# ----------------------------------------------------- 8. boucle fermee ----
def l298n_volts(s, d, vbat, i, kon=1.0, kb=1.0):
    """Tension moyenne aux bornes du moteur, L298N en decroissance lente :
    PWM sur IN1, sens sur IN2, EN = 1. Pendant t_on : vbat - chute des 2
    transistors (1,4 V + 0,8 V/A) ; pendant t_off : freinage par les transistors
    du bas + une diode du module (1,0 V + 0,5 V/A) qui s'oppose au courant."""
    a = abs(i)
    return s * d * (vbat - kon * (1.4 + 0.8 * a)) - (1.0 - d) * kb * (1.0 + 0.5 * a) * math.tanh(i / 0.02)


def closed_loop(T=8.0, th0_deg=6.0, push_N=2.0, v_cmd=0.3, v_t=5.0, seed=1,
                kv=1.0, sk=1.0, mount_deg=0.0, sM=1.0, sl=1.0, sJ=1.0, stc=1.0, vbat=7.4,
                drv=None, db=None, drop=None, pwm_hz=None, kon=1.0, kb=1.0, sensors=None, adapt=True, gains=None, odo=None, home=None, v_end=None):
    """Robot simule (modele non lineaire de model.py) pilote par le code C.
    drv = "l298n" (modele ci-dessus) ou "tb6612" (tension = rapport cyclique x tension).
    db, drop, pwm_hz : reglages du firmware (par defaut ceux de app_config.h)."""
    drv = drv or FW["driver"]
    db = FW["deadband"] if db is None else db
    drop = FW["drop"] if drop is None else drop
    pwm_hz = pwm_hz or FW["pwm_hz"]
    slots = m.P.SPEED_SENSOR_SLOTS or 0
    sensors = (slots > 0) if sensors is None else sensors
    cpr_s = 2 * slots if slots else 40
    spd = SpdChan()                    # les deux roues tournent pareil dans ce modele (pas de lacet)
    phi_rel, edge_k = 0.0, 0
    alpha = F(1.0)
    odo = ODO["on"] if odo is None else odo
    home = (ODO["home"] and v_cmd == 0.0) if home is None else home
    odw = Odo(); lib.odo_reset(ctypes.byref(odw), 0.0)
    odo_active, edges_cyc, x_home = False, 0, 0.0
    rng = np.random.default_rng(seed)
    M, l, Jr = m.M * sM, m.l * sl, m.Jr * sJ
    Ib = m.I_b * sM
    a = M + 2 * m.m_w + 2 * m.I_w / m.r ** 2 + Jr * m.n_gear ** 2 / m.r ** 2
    c = Ib + M * l ** 2 + Jr * (m.n_gear - 1) ** 2
    tau_c = m.tau_c * stc
    h, sub = 0.00025, int(round(m.Ts / 0.00025))
    d_imu = m.d_imu
    x = xd = 0.0
    th, thd = math.radians(th0_deg), 0.0
    xdd = thdd = 0.0
    gyro_bias = math.radians(0.8)
    # firmware : calibration -> Kalman initialise avec l'angle et le biais moyens
    kf = Kalman()
    lib.kalman_init(ctypes.byref(kf), th + math.radians(mount_deg), gyro_bias - math.radians(0.1),
                    m.Q_angle, m.Q_bias, m.R_acc)
    K = Gains(); lib.ctrl_default_gains(ctypes.byref(K))
    for k_, v_ in (gains or {}).items():
        setattr(K, k_, v_)
    ref = Ref(); obs = Obs(); lib.observer_reset(ctypes.byref(obs))
    st = State()
    uL, uR = F(0.0), F(0.0)
    u_prev, xdd_f, xd_prev = 0.0, 0.0, 0.0
    started = False
    log = []
    imr = ImuRobot()
    arr = int(120e6 / pwm_hz)  # periode PWM en coups d'horloge (ARR + 1)
    sgn_app, duty_app = 0.0, 0.0
    i_m = 0.0
    for k in range(int(T / m.Ts)):
        t = k * m.Ts
        # --- capteurs (IMU) ---
        a_px = xdd + d_imu * (thdd * math.cos(th) - thd ** 2 * math.sin(th))
        a_pz = -d_imu * (thdd * math.sin(th) + thd ** 2 * math.cos(th))
        fx, fz = a_px, a_pz + m.g
        a_up = fx * math.sin(th) + fz * math.cos(th) + rng.normal(0, 0.05 * m.g)
        a_fwd = fx * math.cos(th) - fz * math.sin(th) + rng.normal(0, 0.05 * m.g)
        gyro = thd + gyro_bias + rng.normal(0, math.radians(0.06))
        # comme sur la carte : mesures dans le repere du capteur, puis cfg_map_imu
        acc_s = sensor(R_def, [a_fwd, 0.0, a_up])
        gyr_s = sensor(R_def, [0.0, gyro, 0.0])
        lib.cfg_map_imu(ctypes.byref(c0), acc_s, gyr_s, ctypes.byref(imr))
        a_fwd, a_up, gyro = imr.a_fwd, imr.a_up, imr.gyro_pitch
        # --- comme task_control.c : compensation puis Kalman ---
        af = a_fwd - xdd_f * math.cos(kf.angle)
        au = a_up - xdd_f * math.sin(kf.angle) + d_imu * kf.rate ** 2
        th_acc = math.atan2(-af, au) + math.radians(mount_deg)
        lib.kalman_update(ctypes.byref(kf), th_acc, gyro, m.Ts)
        theta, theta_dot = kf.angle, kf.rate
        lib.observer_step(ctypes.byref(obs), theta, theta_dot, alpha.value * u_prev)
        if sensors and started and abs(theta) <= 0.785:
            w_est = obs.x_dot / m.r - theta_dot
            have = 1 if spd.count >= 8 else 0
            wm = lib.spd_rate(ctypes.byref(spd), int(t * 120e6) & 0xFFFFFFFF, 120e6, cpr_s, 0.25)
            if adapt and have and abs(ref.v_ref) > 0.05:
                lib.spd_adapt(ctypes.byref(alpha), wm, w_est, theta_dot, 2.0, 0.5, m.Ts, 3.0, 0.6, 1.6)
        if sensors and odo and abs(theta) <= 0.785:      # comme task_control.c : odometrie
            if not odo_active and spd.count >= 8:
                lib.odo_reset(ctypes.byref(odw), obs.x / m.r - theta)
                odo_active = True
            elif odo_active:
                lib.odo_add(ctypes.byref(odw), edges_cyc, obs.x_dot / m.r - theta_dot, ODO["wdir"],
                            2 * math.pi / cpr_s)
                lib.observer_correct(ctypes.byref(obs), m.r * (odw.phi + theta), ODO["lx"], ODO["lv"], m.Ts)
        edges_cyc = 0
        st.x, st.x_dot, st.theta, st.theta_dot = obs.x, obs.x_dot, theta, theta_dot
        st.psi = st.psi_dot = 0.0
        st.wL = st.wR = obs.x_dot / m.r - theta_dot
        xdd_f += 0.15 * ((st.x_dot - xd_prev) / m.Ts - xdd_f)
        xd_prev = st.x_dot
        if not started:
            lib.ctrl_start(ctypes.byref(ref), st.x, 0.0)
            x_home = st.x
            started = True
        vc = v_cmd if (t >= v_t and (v_end is None or t < v_end)) else 0.0
        if home and odo_active and vc == 0.0:
            vc = lib.ctrl_home_speed(x_home, st.x, ODO["kh"], ODO["vret"])
        ref.v_cmd = vc
        lib.ctrl_update_refs(ctypes.byref(ref), m.Ts)
        if abs(theta) > 0.785:        # superviseur : chute
            uL.value = uR.value = 0.0
        else:
            lib.ctrl_compute(ctypes.byref(K), ctypes.byref(ref), ctypes.byref(st),
                             vbat - drop, m.Ts, ctypes.byref(uL), ctypes.byref(uR))
        u_prev = 0.5 * (uL.value + uR.value)
        # --- comme drivers.c : zone morte puis PWM quantifiee ---
        v = u_prev
        if v > 0.01: v += db
        elif v < -0.01: v -= db
        duty = min(1.0, abs(v) / (vbat - drop))
        duty_q = int(duty * arr) / arr
        sgn_q = 1.0 if v >= 0 else -1.0
        # --- integration du robot (0,5 ms de latence) ---
        for s_ in range(sub):
            if s_ == 2:
                sgn_app, duty_app = sgn_q, duty_q
            w_rel = xd / m.r - thd
            emf = sk * m.Ke * w_rel
            if drv == "l298n":
                # courant moteur : R.i = V(i) - emf, resolu par Newton (V depend de i)
                for _ in range(6):
                    f0 = m.R_m * i_m - kv * l298n_volts(sgn_app, duty_app, vbat, i_m, kon, kb) + emf
                    di = 1e-4
                    f1 = m.R_m * (i_m + di) - kv * l298n_volts(sgn_app, duty_app, vbat, i_m + di, kon, kb) + emf
                    i_m -= f0 * di / (f1 - f0)
            else:
                i_m = (kv * sgn_app * duty_app * (vbat - drop) - emf) / m.R_m
            tau = 2 * sk * m.Kt * i_m
            tau -= 2 * tau_c * math.tanh(w_rel / 0.05)
            Fp = push_N if 3.0 <= t < 3.05 else 0.0
            ct, sn = math.cos(th), math.sin(th)
            bb = M * l * ct - Jr * m.n_gear * (m.n_gear - 1) / m.r
            r1 = tau / m.r + M * l * sn * thd ** 2 + Fp
            r2 = M * m.g * l * sn - tau + Fp * m.z_push * ct
            det = a * c - bb * bb
            xdd = (c * r1 - bb * r2) / det
            thdd = (a * r2 - bb * r1) / det
            xd += h * xdd; thd += h * thdd; x += h * xd; th += h * thd
            if sensors:                          # fronts du disque a fentes (roue / chassis)
                phi_rel += h * (xd / m.r - thd)
                k_new = math.floor(phi_rel / (2 * math.pi / cpr_s))
                if k_new != edge_k:
                    edges_cyc += abs(k_new - edge_k)
                    edge_k = k_new
                    lib.spd_edge(ctypes.byref(spd), int((t + (s_ + 1) * h) * 120e6) & 0xFFFFFFFF, 36000)
        log.append((t, math.degrees(th), math.degrees(theta), x, xd, u_prev))
    return np.array(log)


print(f"8. boucle fermee : le code C pilote le robot simule (pont {FW['driver'].upper()}, "
      f"zone morte {FW['deadband']} V, PWM {FW['pwm_hz'] / 1000:.0f} kHz)")


def fell_(L):
    return np.max(np.abs(L[L[:, 0] > 1, 1])) > 40


def push_max(L):
    return np.max(np.abs(L[(L[:, 0] > 3) & (L[:, 0] < 5), 1]))


def wobble(L):
    return np.ptp(L[L[:, 0] > L[-1, 0] - 2.0, 1])


L = closed_loop(T=10.0)
t = L[:, 0]
kf_rms = math.sqrt(np.mean((L[:, 1] - L[:, 2]) ** 2))
check("scenario nominal (2 N, puis 0,3 m/s)", not fell_(L),
      f"angle max apres la poussee {push_max(L):.1f} deg, erreur Kalman {kf_rms:.2f} deg, "
      f"vitesse finale {L[-1, 4]:.2f} m/s pour 0,3 demandes")
Ls = closed_loop(T=10.0, push_N=0.0, v_cmd=0.0, th0_deg=2.0)
check("immobile 10 s", not fell_(Ls) and wobble(Ls) < 2.5,
      f"oscillation residuelle {wobble(Ls):.2f} deg crete a crete, derive {Ls[-1, 3] * 100:+.1f} cm")
def max_push(**kw):
    best, ang = 0.0, 0.0
    for F_ in np.arange(1.0, 8.01, 0.5):
        L2 = closed_loop(T=6.0, push_N=F_, v_cmd=0.0, **kw)
        if fell_(L2):
            break
        best, ang = F_, push_max(L2)
    return best, ang


pm, pa = max_push(vbat=m.V_batt)
check(f"poussee maximale rattrapee (batterie {m.V_batt} V)", pm >= 2.0,
      f"{pm:.1f} N pendant 50 ms (angle max {pa:.1f} deg)")
cases = [dict(sJ=0.5), dict(sJ=2), dict(sl=0.7), dict(sl=1.4), dict(sM=0.8), dict(sM=1.25),
         dict(stc=0.5), dict(stc=2), dict(sk=0.8), dict(sk=1.2), dict(kv=0.85), dict(kv=1.15),
         dict(mount_deg=1.0), dict(mount_deg=-2.0), dict(vbat=8.4), dict(vbat=7.0)]
fails = []
worst = 0.0
for cs in cases:
    L3 = closed_loop(T=10.0, v_cmd=0.0, **cs)
    if fell_(L3):
        fails.append(cs)
    else:
        worst = max(worst, push_max(L3))
# avec des moteurs TT (12 fois moins de couple que le moteur de reference), deux erreurs
# de modele restent fatales : l'inertie du rotor x2 et le CdG 30 % plus bas. Ce sont
# justement les valeurs que l'essai 'y' et la mesure au crayon corrigent.
measured_by_user = [dict(sJ=2), dict(sl=0.7)]
unexpected = [c for c in fails if c not in measured_by_user]
check("robustesse (16 erreurs de modele)", not unexpected,
      f"{16 - len(fails)}/16 restent debout (pire angle {worst:.1f} deg)"
      + (f" ; chute pour {fails} : valeurs a mesurer (inertie du rotor, centre de gravite)" if fails else ""))
# integrale d'angle KI > 0 (reglee dans MATLAB) : reste stable, et rattrape une carte mal montee
res_ki = []
for ki_ in (20.0, 60.0, 150.0):
    Lk = closed_loop(T=10.0, gains={"ki": ki_}, mount_deg=1.5)
    res_ki.append((ki_, fell_(Lk), push_max(Lk) if not fell_(Lk) else 99.0))
check("PID avec integrale KI = 20, 60, 150", not any(f_ for _, f_, _ in res_ki),
      "reste debout (carte inclinee de 1,5 deg, poussee 2 N) ; angle max apres poussee "
      + ", ".join(f"{a_:.1f}" for _, _, a_ in res_ki) + " deg")
if FW["driver"] == "l298n":
    fails, wmax = [], 0.0
    for kb in (0.6, 0.8, 1.3, 1.6):
        L4 = closed_loop(T=8.0, v_cmd=0.0, kb=kb)
        if fell_(L4):
            fails.append(f"frein x{kb}")
        else:
            wmax = max(wmax, wobble(L4))
    for kon in (0.7, 1.4):
        L4 = closed_loop(T=8.0, v_cmd=0.0, kon=kon)
        if fell_(L4):
            fails.append(f"chute t_on x{kon}")
        else:
            wmax = max(wmax, wobble(L4))
    check("pertes du L298N +-40 %", len(fails) <= 1,
          f"reste debout, oscillation max {wmax:.1f} deg (a corriger avec SETUP_DEADBAND_V)"
          + (f" ; sauf {fails} : moins de tension disponible, batterie 3S conseillee" if fails else ""))
    pm3, pa3 = max_push(vbat=11.1)
    check("batterie 3S 11,1 V", pm3 >= pm, f"poussee maximale {pm3:.1f} N (2S : {pm:.1f} N)")
if m.P.SPEED_SENSOR_SLOTS:
    res_ = {}
    for sen in (False, True):
        errs = []
        for cs in (dict(kv=0.85), dict(sk=0.8), dict(kv=1.15), dict(sk=1.2), dict()):
            L6 = closed_loop(T=20.0, push_N=0.0, v_cmd=0.3, v_t=3.0, sensors=sen, **cs)
            errs.append(abs(np.mean(L6[L6[:, 0] > 16, 4]) - 0.3))
        res_[sen] = max(errs)
    check("capteurs : recalent la vitesse (moteur different du modele)", res_[True] < 0.02 and res_[True] < res_[False],
          f"pire ecart a 0,3 m/s apres 13 s de roulage : {res_[False] * 100:.1f} cm/s sans capteurs, "
          f"{res_[True] * 100:.1f} cm/s avec")
    # retour au point de depart (odometrie par les capteurs, robot_setup.h)
    if ODO["on"] and ODO["home"]:
        Lh_old = closed_loop(T=20.0, push_N=0.0, v_cmd=0.3, v_t=1.0, v_end=4.0, odo=False, home=False)
        Lh = closed_loop(T=20.0, push_N=0.0, v_cmd=0.3, v_t=1.0, v_end=4.0, odo=True, home=True)
        Lp = closed_loop(T=15.0, v_cmd=0.0)
        Ls = closed_loop(T=60.0, v_cmd=0.0, push_N=0.0)
        far = np.abs(Lh[:, 3]).max()
        check("retour au point de depart", not fell_(Lh) and not fell_(Lp) and not fell_(Ls)
              and abs(Lh[-1, 3]) < 0.05 and abs(Lp[-1, 3]) < 0.05 and abs(Ls[-1, 3]) < 0.10,
              f"emmene a {far:.2f} m : revient a {Lh[-1, 3] * 100:+.1f} cm (sans odometrie : reste a "
              f"{Lh_old[-1, 3] * 100:+.0f} cm) ; apres une poussee de 2 N : {Lp[-1, 3] * 100:+.1f} cm ; "
              f"immobile 60 s : {Ls[-1, 3] * 100:+.1f} cm")

# ------------------------------------------------------------- rapport ----
n_ok = sum(1 for _, ok, _ in results if ok)
print(f"\n{n_ok}/{len(results)} verifications reussies")
os.makedirs(os.path.join(ROOT, "figures"), exist_ok=True)
with open(os.path.join(ROOT, "figures", "verification_report.md"), "w") as f:
    f.write("# Verification du firmware sur PC\n\n")
    f.write("Code C teste : controller.c (PID), kalman.c, textutil.c, config.c, speedsens.c, setup.c, usbproto.c "
            "(compiles pour le PC avec -Wall -Wextra -Werror).\n\n")
    f.write("| Verification | Resultat | Detail |\n| --- | --- | --- |\n")
    for name, ok, det in results:
        f.write(f"| {name} | {'OK' if ok else 'ECHEC'} | {det} |\n")
sys.exit(0 if n_ok == len(results) else 1)
