"""
YOUR ROBOT'S PARAMETERS - fill in what you measured, then run:

    python3 tools/model.py          (prints a report, rewrites App/Inc/model_gains.h
                                     and matlab/balbot_params.m)
    python3 tools/verify_firmware.py    (checks the firmware with these gains in simulation)

then rebuild in STM32CubeIDE and flash. Every value left at None keeps the
built-in estimate (3D model of the reference chassis + motor datasheet), and the
report says which values are measured and which are estimated.

Units: SI (metres, kilograms, seconds, volts, ohms). Full procedure: README section 12.
"""

# --------------------------------------------------------------------------
# 1. Ruler and kitchen scale (10 minutes)
# --------------------------------------------------------------------------
WHEEL_DIAMETER_M = None    # outside diameter of a tyre (estimate: 0.065). More precise: mark the tyre, roll
                           # the robot exactly 10 turns in a straight line, then
                           # diameter = distance / (10 * 3.1416)
TRACK_M = None             # distance between the centres of the two tyre contact patches (est. 0.180)
MASS_WHEEL_KG = None       # ONE wheel with its hub, removed from the motor (estimate: 0.045)
MASS_TOTAL_KG = None       # whole robot with battery, ready to run (e.g. 0.62)
COG_HEIGHT_M = None        # centre of gravity height ABOVE THE WHEEL AXLE. Lay the robot on
                           # its side across a round pencil (pencil parallel to the axle) and
                           # slide it until it balances: distance from the pencil to the axle.
                           # Battery and everything mounted, as when it runs.
BODY_HEIGHT_M = None       # body outer size without wheels: height (bottom plate to top),
BODY_DEPTH_M = None        #   depth (front to back),
BODY_WIDTH_M = None        #   width (along the axle). Used for the inertias (box approximation).
IMU_HEIGHT_M = None        # height of the board's LSM6DSL chip above the axle

# --------------------------------------------------------------------------
# 2. Motors
# --------------------------------------------------------------------------
GEAR_RATIO = None          # written on the motor or its listing (yellow TT motor: 1:48, blue: 1:90)
MOTOR_R_OHM = None         # winding resistance: multimeter on the motor wires (disconnected
                           # from the L298N). Turn the wheel a little between readings and keep
                           # the average of the LOWEST values. Typical 2-10 ohm.
ROTOR_INERTIA = None       # kg.m^2 per motor (TT estimate 8e-8). Leave None: the 'y' test measures it.
# Datasheet values of the motor, used for what is not measured.
# Defaults: yellow "TT" gearmotor 1:48 (Adafruit 3777 / Sunfounder listings, measured
# values from exp-tech: 6 V -> 200-250 rpm at 0.16 A no-load, 0.8 kgf.cm and 1.5 A stalled)
DATASHEET = dict(
    V_NOM=6.0,             # rated voltage (V)
    NO_LOAD_RPM=200.0,     # no-load speed at the gearbox output (rpm)
    NO_LOAD_A=0.15,        # no-load current (A)
    STALL_KGFCM=0.8,       # stall torque at the output (kgf.cm)
    STALL_A=1.5,           # stall current (A)
)
KT_OVER_KE = None          # torque constant / back-EMF constant at the output (gearbox
                           # efficiency). None = from the datasheet. Used with the 'y' test.

# --------------------------------------------------------------------------
# 2b. Optical speed sensors (slotted disc + LM393 module, pins VCC GND A0 D0)
# --------------------------------------------------------------------------
SPEED_SENSOR_SLOTS = 20    # slots in the disc (count them); the disc must turn with the WHEEL
                           # (on the TT motor's second output shaft). 0 = no sensors.

# --------------------------------------------------------------------------
# 3. Spin test on the robot: command 'y' while it balances (24 s)
#    Copy-paste the lines the robot prints after the test:
# --------------------------------------------------------------------------
SPIN_TEST = None           # list of (dV in V, yaw rate in rad/s, t63 in s), printed by 'y'
SPIN_TEST_DEADBAND_V = None  # value of 'd' during the test, printed by 'y'

# --------------------------------------------------------------------------
# 4. Battery
# --------------------------------------------------------------------------
BATTERY_V = 7.4            # nominal: 2S LiPo 7.4, 3S LiPo 11.1
# The H-bridge (L298N or TB6612) is chosen in App/Inc/app_config.h (MOTOR_DRIVER).

# --------------------------------------------------------------------------
# 5. Starting PID gains
#    The firmware runs two PID loops (angle PID + speed PI) and a heading PD.
#    You normally tune them in MATLAB (matlab/tune_pid.m) and send them over USB.
#    The STARTING gains compiled into the firmware are computed by model.py so that
#    the PID behaves exactly like an optimal controller of the model: the robot
#    balances on the first flash. The weights below shape those starting gains
#    (Bryson's rule: the largest deviation you accept on each quantity).
# --------------------------------------------------------------------------
LQR_X_MAX_M = 0.20         # position drift   -> KI_V (smaller: holds position harder)
LQR_V_MAX_MS = 0.5         # speed            -> KP_V
LQR_TH_MAX_DEG = 6.0       # tilt angle       -> KP (smaller: stiffer)
LQR_THD_MAX_RADS = 2.0     # tilt rate        -> KD (smaller: more damping)
LQR_U_MAX_V = 15.0         # motor voltage weight (15 found best in simulation with TT motors)
YAW_PSI_MAX_DEG = 10.0     # heading error    -> KP_PSI
YAW_PSID_MAX_RADS = 2.0    # turning rate     -> KD_PSI
YAW_U_MAX_V = 2.0          # differential voltage
PID_KI_START = 0.0         # (used only when PID_START is None)
PID_U_V_MAX = 50.0         # limit of the speed loop's voltage (V); 50 = no limit

# Starting gains compiled into the firmware. Round values chosen near the optimal
# controller of the model and checked in the nonlinear simulation (tools/verify_firmware.py):
# 14 of 16 model errors survived, same as the optimal gains. None = use the optimal
# (LQR-equivalent) gains computed by model.py instead.
PID_START = dict(
    KP=140.0,      # angle, V/rad          (2.44 V per degree)
    KI=10.0,       # angle, V/(rad.s)
    KD=12.0,       # angle, V/(rad/s)
    KP_V=65.0,     # speed, V/(m/s)
    KI_V=60.0,     # speed (position), V/m
    KP_PSI=11.0,   # heading, V/rad
    KD_PSI=1.0,    # heading, V/(rad/s)
    U_V_MAX=50.0,  # speed-loop voltage limit, V (50 = no limit)
)
