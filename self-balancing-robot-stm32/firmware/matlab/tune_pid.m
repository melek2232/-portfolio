%% TUNE_PID  Choose the robot's PID gains, check them on the model, send them over USB.
%
% Run this script section by section (Ctrl+Enter in each %% section), or all at
% once with F5. Needs MATLAB R2019b or newer with the Control System Toolbox.
% Run it with F5 and answer the questions in the command window.
%
% The firmware has two loops whose voltages add up (see balbot_plant.m):
%   angle loop  (PID) : u_angle = KP*theta + KI*int(theta) + KD*thetadot
%   speed loop  (PI)  : u_speed = KP_V*(xd - v_ref) + KI_V*(x - x_ref)
%   heading     (PD)  : dV      = KP_PSI*(psi_ref - psi) + KD_PSI*(psidot_ref - psidot)
% Units: angle in rad, speed in m/s, position in m, output in volts.
%
% The starting gains (in the firmware and in balbot_params.m) already balance the
% robot in simulation. Section 4 plots your gains against them (dashed), so you
% always compare with a design that is known to work.

clear; clc;
PORT = "COM15";       % ST-LINK serial port (Device Manager > Ports). Mac: "/dev/tty.usbmodemXXXX"

P0 = balbot_plant();                 % model + starting gains
g = P0.gains;                        % struct KP KI KD KP_V KI_V KP_PSI KD_PSI U_V_MAX
fprintf('Starting gains: KP %.2f  KI %.2f  KD %.3f | KP_V %.2f  KI_V %.2f | KP_PSI %.3f  KD_PSI %.3f\n', ...
    g.KP, g.KI, g.KD, g.KP_V, g.KI_V, g.KP_PSI, g.KD_PSI);
fprintf('Robot without control: poles %s 1/s (the positive one is the fall)\n', mat2str(round(eig(P0.A)', 2)));

%% 1-3. Choose the gains
% pidTuner cannot design these loops by itself: with the other loop closed, the
% angle plant has two unstable poles and a double zero at 0, and the speed plant
% an unstable pole (balbot_check.m). Its automatic design then fails ("could not
% find an initial stabilizing controller"). So you type the gains here, and
% section 4 checks them on the model before anything is sent.
% Change one or two gains at a time, by 10-20 %, from gains that work.
fprintf('\nPress Enter to keep a value.\n');
g.KP     = ask_gain('KP     (angle, V/rad)      ', g.KP);
g.KI     = ask_gain('KI     (angle, V/(rad.s))  ', g.KI);
g.KD     = ask_gain('KD     (angle, V/(rad/s))  ', g.KD);
g.KP_V   = ask_gain('KP_V   (speed, V/(m/s))    ', g.KP_V);
g.KI_V   = ask_gain('KI_V   (position, V/m)     ', g.KI_V);
g.KP_PSI = ask_gain('KP_PSI (heading, V/rad)    ', g.KP_PSI);
g.KD_PSI = ask_gain('KD_PSI (heading, V/(rad/s))', g.KD_PSI);
fprintf('Gains to check: KP %g  KI %g  KD %g | KP_V %g  KI_V %g | KP_PSI %g  KD_PSI %g\n', ...
    g.KP, g.KI, g.KD, g.KP_V, g.KI_V, g.KP_PSI, g.KD_PSI);

%% 4. Check the whole loop exactly as the firmware runs it (200 Hz)
P = balbot_plant(g);
chk = P.check;
fprintf('\nWhole loop, continuous poles: %s\n', mat2str(round(chk.poles.', 2)));
fprintf('Whole loop at 200 Hz, max |z| (excluding z = 1): %.4f\n', max(abs(chk.poles_z(abs(chk.poles_z - 1) > 1e-6))));
if chk.stable
    fprintf('STABLE: these gains can be sent to the robot.\n');
else
    error('UNSTABLE: do not send these gains. Re-tune (smaller steps from the baseline).');
end

% Response to a 5 degree start tilt, and to a 0.2 m/s speed command (ramped at
% 0.5 m/s^2 like the firmware). Dashed: the starting gains, for comparison.
t = (0:0.005:6)';
[y1, y2, names] = simulate_robot(P, g, t);
[b1, b2] = simulate_robot(balbot_plant(), P0.gains, t);
figure('Name', 'Robot response: new gains (solid) vs starting gains (dashed)');
for k = 1:3
    subplot(3, 2, 2*k - 1); plot(t, y1(:, k), t, b1(:, k), '--'); grid on; ylabel(names{k});
    if k == 1, title('Start tilted by 5 deg'); end
    subplot(3, 2, 2*k); plot(t, y2(:, k), t, b2(:, k), '--'); grid on;
    if k == 1, title('Speed command 0.2 m/s'); end
end
xlabel('time (s)');
vpk = max(abs([y1(:, 3); y2(:, 3)]));
vpk0 = max(abs([b1(:, 3); b2(:, 3)]));
fprintf('Peak motor voltage asked by the linear model: %.1f V (starting gains: %.1f V, battery gives %.1f V)\n', ...
    vpk, vpk0, P.p.V_max);
fprintf(['  Above the battery voltage the real robot simply saturates for a moment; the\n' ...
         '  starting gains do this too and still recover (checked in verify_firmware.py).\n' ...
         '  Be careful if your gains ask for much MORE than the starting gains.\n']);

%% 5. Send the gains to the robot over USB (robot can be balancing)
% The 8 gains change together on the next 5 ms cycle. To keep them after power-off,
% stop the robot (hold it, press the blue button) and save:
%     balbot_send_gains(PORT, g, true)
gains_line = sprintf('K %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f', ...
    g.KP, g.KI, g.KD, g.KP_V, g.KI_V, g.KP_PSI, g.KD_PSI, g.U_V_MAX);
fprintf('\nSame command as a text line (any serial program, ends with Enter):\n  %s\n', gains_line);
answer = input(sprintf('Send these gains to the robot on %s now? [y/N] ', PORT), 's');
if strcmpi(strtrim(answer), 'y')
    balbot_send_gains(PORT, g, false);
end

% ---------------------------------------------------------------------------
function [y1, y2, names] = simulate_robot(P, g, t)
% Linear closed loop of the firmware. States [x xd theta thetadot ie xref], input v_ref.
chk = balbot_check(P.A, P.B, g, P.p.Ts);
Acl = [chk.Acl, [-P.B*g.KI_V; 0]; zeros(1, 6)];
Bv = [-P.B*g.KP_V; 0; 1];
Ccl = [0 0 180/pi 0 0 0;                 % theta (deg)
       0 1 0 0 0 0;                      % speed (m/s)
       chk.Kfb, -g.KI_V];                % motor voltage (V) before the dead zone
Dcl = [0; 0; -g.KP_V];
sys = ss(Acl, Bv, Ccl, Dcl);
names = {'theta (deg)', 'speed (m/s)', 'voltage (V)'};
y1 = initial(sys, [0 0 deg2rad(5) 0 0 0], t);
y2 = lsim(sys, min(0.5*t, 0.2), t);
end

function v = ask_gain(label, current)
txt = input(sprintf('  %s [%g]: ', label, current), 's');
v = str2double(txt);
if isempty(strtrim(txt)) || ~isfinite(v)
    v = current;
end
end
