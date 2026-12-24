%TUNE_LIVE  One PID tuning trial on the real robot: send gains, record, analyse.
%
%   1. Edit PORT and the gains g below.
%   2. Run this script (F5).
%   3. When asked, put the robot on the floor, start it (blue button, or hold
%      it upright with SETUP_AUTOSTART 1), LET GO as soon as LED2 is on,
%      then press Enter in the command window.
%   4. Read the result and the suggestion, change ONE gain, run again.
%
%   Order: KP and KD first (with KP_V 30, KI_V 0, KI 0), then KP_V, KI_V,
%   KI, and the heading gains last.
%   To keep the gains: stop the robot (blue button, robot held), then
%       balbot_send_gains(PORT, g, true)
%
%   Needs the lite firmware (balbot_lite) on the board and this folder on the
%   MATLAB path.

PORT = "COM15";
SECONDS = 8;                 % recording length
VMAX = 7.0;                  % SETUP_MAX_MOTOR_V of the firmware

%    KP   KI  KD  KP_V KI_V KP_PSI KD_PSI U_V_MAX
g = [140  10  12  65   60   11     1      50];

% ---------------------------------------------------------------- trial ----
balbot_send_gains(PORT, g);
input(sprintf(['\nPut the robot on the floor, start it, LET GO when LED2 is on,\n' ...
               'then press Enter to record %d s... '], SECONDS), 's');
T = balbot_log(PORT, SECONDS);
if height(T) < 20
    error('tune_live:data', 'Too few samples: check the cable and that balbot_lite is flashed.');
end

% -------------------------------------------------------------- analysis ---
bal = T.mode == 2;                                   % 2 = balancing
t = (T.t_ms - T.t_ms(1)) / 1000;
fell = any(T.mode == 3);                             % 3 = fallen
share_bal = mean(bal);
vlim = min(T.vbat_V - 1.8, VMAX);
sat = mean(abs([T.uL_V(bal); T.uR_V(bal)]) >= 0.98 * [vlim(bal); vlim(bal)]);
th = T.theta_deg(bal);
pp = 0;
f_osc = 0;
if numel(th) > 20
    pp = max(th) - min(th);
    dt = mean(diff(t(bal)));
    x0 = th - mean(th);
    n = numel(x0);
    spec = abs(fft(x0));
    freqs = (0:n - 1)' / (n * dt);
    keep = freqs > 0.2 & freqs < 0.5 / dt;
    if any(keep)
        [~, i] = max(spec .* keep);
        f_osc = freqs(i);
    end
end
% heading: does the robot turn the way the correction pushes it?
% du = (uR - uL)/2 > 0 asks for a turn to the left (psi increasing). If the robot
% turns the other way while it turns fast, left and right are swapped.
psi = T.psi_deg(bal);
turn = 0;
yaw_agree = 0;
if numel(psi) > 20
    turn = max(psi) - min(psi);
    du = (T.uR_V(bal) - T.uL_V(bal)) / 2;
    tb = t(bal);
    dpsi = gradient(psi) ./ max(gradient(tb), 1e-3);
    fast = abs(dpsi) > 5 & abs(du) > 0.2;
    if nnz(fast) > 10
        yaw_agree = mean(sign(du(fast)) .* sign(dpsi(fast)));
    end
end
xb = T.x_m(bal);
drift = 0;
if ~isempty(xb)
    drift = xb(end) - xb(1);
end

fprintf('\n===== gains: KP %g  KI %g  KD %g  KP_V %g  KI_V %g  KP_PSI %g  KD_PSI %g\n', g(1:7));
fprintf('balancing        : %.0f %% of the recording%s\n', 100 * share_bal, string(ifelse(fell, ' (it FELL)', '')));
fprintf('angle wobble     : %.1f deg peak to peak, main frequency %.1f Hz\n', pp, f_osc);
fprintf('motors at limit  : %.0f %% of the time\n', 100 * sat);
fprintf('distance moved   : %+.2f m (measured by the wheel sensors)\n', drift);
fprintf('heading change   : %.0f deg\n', turn);
fprintf('score            : %.1f (lower is better)\n', pp + 20 * sat + 50 * fell + 5 * abs(drift));

% score: lower is better (wobble, saturation, fall, drift)
score = pp + 20 * sat + 50 * fell + 5 * abs(drift);
GN = {'KP', 'KI', 'KD', 'KP_V', 'KI_V', 'KP_PSI', 'KD_PSI', 'U_V_MAX'};

fprintf('\nSuggestion:\n');
if fell
    fprintf('  It fell. Slow fall without shaking: KP 20 higher.\n');
    fprintf('  Shaking harder and harder before the fall: KD 2 higher, or undo your last change.\n');
elseif share_bal < 0.5
    fprintf('  The robot was not balancing for most of the recording. Start it\n');
    fprintf('  (LED2 on) and let go before pressing Enter.\n');
elseif turn > 45 && yaw_agree < -0.3
    fprintf('  It turns on itself, the opposite way to the heading correction: left and\n');
    fprintf('  right are swapped. Change SETUP_MOTOR_SWAP in robot_setup.h, then redo the\n');
    fprintf('  motor test at boot (SETUP_MOTOR_TEST_AT_BOOT 1) to fix the wheel directions.\n');
elseif sat > 0.15 && pp < 4
    fprintf('  Motors at their limit while the angle stays small: the robot was held or\n');
    fprintf('  blocked (let go), or a wheel turns the wrong way (SETUP_MOTOR_TEST_AT_BOOT).\n');
elseif pp > 4 && f_osc >= 3
    fprintf('  Fast shaking (%.1f Hz): KD 2 higher (or KP 20 lower).\n', f_osc);
elseif pp > 4
    fprintf('  Strong oscillation (%.1f Hz): KP_V 20 lower; if KP_V is already low, KD 2 higher.\n', f_osc);
elseif turn > 45
    fprintf('  It turns on itself but the correction is the right way: KD_PSI 0.5 higher\n');
    fprintf('  (7th number); if it twitches, KP_PSI 2 lower (6th number).\n');
elseif abs(drift) > 0.3
    fprintf('  It stands but rolls away: KP_V 10 higher, then KI_V 10 higher.\n');
else
    fprintf('  Good: small wobble, motors not saturated. Next gain in the order, or\n');
    fprintf('  stop the robot and save: balbot_send_gains(PORT, g, true)\n');
end

% comparison with the previous trial (one gain changed at a time)
last_file = fullfile(fileparts(mfilename('fullpath')), 'tune_live_last.mat');
if isfile(last_file)
    prev = load(last_file);
    changed = find(abs(prev.g - g) > 1e-9);
    if numel(changed) == 1
        c = changed(1);
        if score < 0.9 * prev.score
            fprintf('  Better than the last trial (score %.1f -> %.1f): %s %g -> %g helped,\n', ...
                    prev.score, score, GN{c}, prev.g(c), g(c));
            fprintf('  try one more step in the same direction.\n');
        elseif score > 1.1 * prev.score
            fprintf('  Worse than the last trial (score %.1f -> %.1f): %s %g -> %g made it worse,\n', ...
                    prev.score, score, GN{c}, prev.g(c), g(c));
            fprintf('  go back to %g, or try the other direction.\n', prev.g(c));
        else
            fprintf('  About the same as the last trial (score %.1f -> %.1f).\n', prev.score, score);
        end
    elseif numel(changed) > 1
        fprintf('  %d gains changed since the last trial: change one at a time to compare.\n', numel(changed));
    end
end
save(last_file, 'g', 'score');

figure('Name', 'tune_live');
subplot(2, 1, 1);
plot(t, T.theta_deg);
grid on;
ylabel('angle (deg)');
title(sprintf('KP %g  KI %g  KD %g  KP\\_V %g  KI\\_V %g', g(1:5)));
subplot(2, 1, 2);
plot(t, T.uL_V, t, T.uR_V, t, vlim, 'k--', t, -vlim, 'k--');
grid on;
ylabel('motor voltage (V)');
xlabel('time (s)');
legend({'left', 'right', 'limit'});

function out = ifelse(cond, a, b)
if cond
    out = a;
else
    out = b;
end
end
