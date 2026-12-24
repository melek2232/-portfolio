/**
 * @file    robot_setup.h
 * @brief   ALL the settings of your robot, in one place. Edit, rebuild, flash.
 *
 * This firmware has no terminal dialogue: nothing is set with PuTTY. The only
 * USB traffic is the PID gain protocol used by MATLAB (K, G, S, p; see
 * task_usb.c). Everything else is decided here, at compile time.
 *
 * Start / stop: the blue button B2.
 *   LED2 fast blink  : calibrating, keep the robot still (2 s after power-on)
 *   LED2 slow blink  : waiting to be held upright (within 3 deg for 0.5 s)
 *   LED2 on          : balancing
 *   LED2 off         : stopped (press the blue button to start)
 *   LED1 on          : fallen (> 45 deg) or fault (IMU silent, battery low)
 *   LED1 fast blink  : orientation below is wrong (gyro disagrees with accelerometer)
 */
#ifndef ROBOT_SETUP_H
#define ROBOT_SETUP_H

/* ------------------------------------------------------------------------- */
/* 1. Board orientation                                                       */
/* ------------------------------------------------------------------------- */
/* Axes of the LSM6DSL on the board: 0 = X, 1 = Y, 2 = Z. Sign +1 or -1.
 *
 * How to find them with the hardware test program (balbot_test):
 *   - Robot upright and still: the accelerometer axis that reads about
 *     +9.8 (or -9.8) is "up". +9.8 -> sign +1, -9.8 -> sign -1.
 *   - Tilt the robot towards its FRONT: the axis whose reading goes
 *     NEGATIVE is "forward" with sign +1; if it goes POSITIVE, sign -1.
 * The gyroscope axes and signs are worked out from these two (right-hand
 * rule), exactly as the old 'a' / 'f' commands did.
 * Default: board lying flat on top of the robot, Z up, Y towards the front. */
#define SETUP_UP_AXIS            2
#define SETUP_UP_SIGN            (+1)
#define SETUP_FWD_AXIS           1
#define SETUP_FWD_SIGN           (+1)

/* ------------------------------------------------------------------------- */
/* 2. Motors                                                                  */
/* ------------------------------------------------------------------------- */
/* Left / right are seen from BEHIND the robot, looking towards its front.
 *   SETUP_MOTOR_SWAP   0: left motor on OUT1/OUT2 (channel A), right on OUT3/OUT4
 *                      1: the other way round
 *   SETUP_MOTOR_x_SIGN +1 / -1: flip one wheel's direction without rewiring
 * Use SETUP_MOTOR_TEST_AT_BOOT below to check them. */
#define SETUP_MOTOR_SWAP         0
#define SETUP_MOTOR_L_SIGN       (+1)
#define SETUP_MOTOR_R_SIGN       (+1)

/* 1: after the calibration, robot LIFTED, the LEFT wheel turns forward for
 * 1 s, then (after 1 s) the RIGHT wheel turns forward for 1 s. Then the robot
 * stays stopped (blue button to start). Watch the wheels:
 *   the right wheel turns first        -> change SETUP_MOTOR_SWAP
 *   a wheel turns backward             -> change its SETUP_MOTOR_x_SIGN
 * Set back to 0 once both are right. */
#define SETUP_MOTOR_TEST_AT_BOOT 0

/* Dead-zone compensation (V) added in the direction of motion. L298N: 0.8..1.6.
 * Slow wobble of a few degrees -> raise it; motors buzz -> lower it. */
#define SETUP_DEADBAND_V         (1.1f)

/* ------------------------------------------------------------------------- */
/* 3. Balance                                                                 */
/* ------------------------------------------------------------------------- */
/* Angle measured when the robot is truly at its balance point (deg, + = forward).
 * The robot slowly drifts forward -> make it more positive; backward -> more
 * negative. Typical: -3 .. +3. */
#define SETUP_BALANCE_ANGLE_DEG  (0.0f)

/* Start angle: balancing starts once the robot is within this angle of its
 * balance point for 0.5 s. Smaller = gentler start: the first correction is
 * proportional to the angle. Simulation: 3 deg -> first kick 5.6 V, 0.08 m/s;
 * 1.5 deg -> 3.5 V, 0.04 m/s, same robustness. Hold it straighter to start. 1..10. */
#define SETUP_START_ANGLE_DEG    (3.0f)

/* Maximum motor voltage (V). It caps the wheel speed AND the force available to
 * catch a fall. With a 2S battery the L298N gives at most about 5.6 V, so 7.0
 * means no cap. SETUP_DEADBAND_V is added on top (it only cancels the motor
 * dead zone), so the terminals can see cap + dead zone. Wheels in the air,
 * unloaded, still spin fast. Simulation: 4.5 V still stands (13/16 robustness cases instead
 * of 14, push 2 N caught); 4.0 V falls after a 2 N push. Do not go under 4.5. 3..12. */
#define SETUP_MAX_MOTOR_V        (7.0f)

/* 1: after power-on and calibration the robot balances as soon as it is held
 *    upright. 0: it waits for the blue button. */
#define SETUP_AUTOSTART          1

/* Return to the start point (needs the two speed sensors).
 * SETUP_WHEEL_ODOMETRY 1: the sensor edges measure the distance travelled and
 *   correct the position/speed estimate (otherwise it comes only from the
 *   motor model and drifts). Turns itself on after the first edges are seen.
 * SETUP_RETURN_HOME 1: if the robot is moved away (push, carried), it drives
 *   back, at most at SETUP_RETURN_SPEED_MS, to where it started balancing.
 *   Only when SETUP_SPEED_MS is 0. */
#define SETUP_WHEEL_ODOMETRY     1
#define SETUP_RETURN_HOME        1
#define SETUP_RETURN_SPEED_MS    (0.10f)

/* Heading hold: the robot resists being turned, but if its heading is pushed
 * more than this angle away (push, wheel slip, motors at their limit), it
 * accepts the new heading instead of spinning back. Smaller = it never makes
 * big turns on its own; larger = it holds its heading harder. 5 .. 90. */
#define SETUP_HEADING_HOLD_DEG   (15.0f)

/* Constant motion while balancing (0 = stand still). Speed in m/s (max 0.4),
 * turn rate in rad/s (+ = to the left, max 3). */
#define SETUP_SPEED_MS           (0.0f)
#define SETUP_TURN_RADS          (0.0f)

/* ------------------------------------------------------------------------- */
/* 4. PID gains                                                               */
/* ------------------------------------------------------------------------- */
/* The starting gains are in model_gains.h (KP 140, KI 10, KD 12, KP_V 65,
 * KI_V 60, KP_PSI 11, KD_PSI 1, U_V_MAX 50), generated by tools/model.py.
 * MATLAB changes them over USB (balbot_send_gains) and can save them in flash.
 * 0: gains saved from MATLAB are used at power-on (if any).
 * 1: always start from model_gains.h (ignore saved gains). */
#define SETUP_IGNORE_SAVED_GAINS 0

/* ------------------------------------------------------------------------- */
/* 5. Battery                                                                 */
/* ------------------------------------------------------------------------- */
/* 1: measure the battery on A0 (20k/10k divider for 2S, see app_config.h
 *    VBAT_DIVIDER); motors cut under 7.0 V for 2 s. 0: not measured (7.4 V assumed). */
#define SETUP_VBAT_MEASURE       1

#endif /* ROBOT_SETUP_H */
