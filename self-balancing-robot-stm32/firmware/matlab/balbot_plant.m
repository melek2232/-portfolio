function P = balbot_plant(gains)
%BALBOT_PLANT  Linear model of the robot and the plants to tune in pidTuner.
%
%   P = balbot_plant()        uses the firmware's starting gains (balbot_params.m)
%   P = balbot_plant(gains)   gains = struct with fields
%                             KP KI KD KP_V KI_V KP_PSI KD_PSI U_V_MAX
%
%   The firmware control law (App/Src/controller.c), every 5 ms:
%       u_angle = KP*theta + KI*int(theta) + KD*thetadot          (setpoint 0)
%       u_speed = KP_V*(xd - v_ref) + KI_V*(x - x_ref)            (x - x_ref = int(xd - v_ref))
%       left motor = u_angle + u_speed - dV,  right motor = u_angle + u_speed + dV
%       dV = KP_PSI*(psi_ref - psi) + KD_PSI*(psidot_ref - psidot)
%
%   Both loops act on the same voltage, so each one is tuned on the robot whose
%   other loop is closed. In standard form (u = C(s)*(r - y), negative feedback)
%   with POSITIVE gains:
%
%     P.angle  plant for the angle PID:  input u_angle [V] -> output -theta [rad]
%              (speed loop closed with the current KP_V, KI_V)
%              C = pid(KP, KI, KD)
%     P.speed  plant for the speed PI:   input u_speed [V] -> output -xd [m/s]
%              (angle loop closed with the current KP, KI, KD)
%              C = pid(KP_V, KI_V)
%     P.yaw    plant for the heading PD: input dV [V] -> output psi [rad]
%              C = pid(KP_PSI, 0, KD_PSI)
%
%   These give exactly the closed-loop poles of the firmware (checked in
%   tools/verify_firmware.py and in P.check).
%
%   Other fields:
%     P.A, P.B   continuous model, states [x xd theta thetadot], input V
%     P.sys      the same as an ss object
%     P.p        physical parameters (balbot_params.m)
%     P.gains    gains used to build the plants
%     P.check    balbot_check(P.A, P.B, gains, Ts): stability of the whole loop

balbot_params;                                   % creates the struct p
if nargin < 1 || isempty(gains)
    gains = p.pid;
end
g = gains;

% ---- equations of motion (same as tools/model.py) ----
Jr = 2 * p.J_rotor;                                       % both rotors
a = p.M + 2*p.m_w + 2*p.I_w/p.r^2 + Jr*p.n^2/p.r^2;
b = p.M*p.l - Jr*p.n*(p.n - 1)/p.r;
c = p.I_b + p.M*p.l^2 + Jr*(p.n - 1)^2;
alpha = 2*p.Kt/p.R;                                       % wheel torque per volt
beta  = 2*p.Kt*p.Ke/p.R;                                  % back-EMF damping
tau_row = [0, -beta/p.r, 0, beta, alpha];                 % tau = tau_row * [x xd th thd V]'
rhs = [tau_row/p.r; [0, 0, p.M*p.g*p.l, 0, 0] - tau_row];
acc = [a, b; b, c] \ rhs;                                 % [xdd; thdd] = acc * [x xd th thd V]'
A = [0 1 0 0; acc(1, 1:4); 0 0 0 1; acc(2, 1:4)];
B = [0; acc(1, 5); 0; acc(2, 5)];

err = norm(A - p.A_check)/norm(p.A_check) + norm(B - p.B_check)/norm(p.B_check);
if err > 1e-6
    warning('balbot_plant:check', ...
        'Model differs from tools/model.py (relative error %.2g). Re-run python tools/model.py.', err);
end

P.p = p;
P.A = A;
P.B = B;
P.gains = g;
P.sys = ss(A, B, eye(4), zeros(4, 1));
P.sys.StateName = {'x', 'xd', 'theta', 'thetadot'};
P.sys.InputName = {'V'};
P.sys.OutputName = {'x', 'xd', 'theta', 'thetadot'};

% ---- angle loop plant: speed PI closed ----
A1 = A + B*[g.KI_V, g.KP_V, 0, 0];
P.angle = minreal(tf(ss(A1, B, [0 0 -1 0], 0)), 1e-5);
P.angle.InputName = {'u_angle'};
P.angle.OutputName = {'-theta'};

% ---- speed loop plant: angle PID closed (state 5 = integral of theta) ----
A2 = [A + B*[0, 0, g.KP, g.KD], B*g.KI; 0 0 1 0 0];
B2 = [B; 0];
P.speed = minreal(tf(ss(A2, B2, [0 -1 0 0 0], 0)), 1e-5);
P.speed.InputName = {'u_speed'};
P.speed.OutputName = {'-xd'};

% ---- heading plant ----
ay = -(p.W/(2*p.r)) * (p.Kt*p.Ke*p.W/(p.R*p.r)) / p.J_yaw;
by =  (p.W/(2*p.r)) * (2*p.Kt/p.R) / p.J_yaw;
P.yaw = tf(ss([0 1; 0 ay], [0; by], [1 0], 0));
P.yaw.InputName = {'dV'};
P.yaw.OutputName = {'psi'};

P.check = balbot_check(A, B, g, p.Ts);
end
