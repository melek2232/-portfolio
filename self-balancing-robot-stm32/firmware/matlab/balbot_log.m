function T = balbot_log(port, seconds)
%BALBOT_LOG  Record the robot's 50 Hz telemetry over USB and plot it.
%
%   T = balbot_log("COM5", 10)               record 10 s
%
%   Lite firmware: the robot only sends telemetry after the command p (sent
%   here); to make it drive during a recording, set SETUP_SPEED_MS in
%   robot_setup.h.
%
%   T is a table with the CSV columns of the firmware: t_ms, mode, theta_deg,
%   theta_acc_deg, theta_dot_dps, u_speed_V, x_m, xdot_ms, psi_deg, uL_V, uR_V,
%   vbat_V, bias_dps, wL, wR, exec_us, exec_max_us.
%   Use it to compare the real robot with the simulation of tune_pid.m.

if nargin < 2
    seconds = 10;
end
s = serialport(port, 115200, 'Timeout', 2);
cleanup = onCleanup(@() delete(s));
configureTerminator(s, "LF", "CR");
pause(0.2);
flush(s);

% 'p' toggles the CSV telemetry: make sure it ends up ON (header line seen)
header = '';
for attempt = 1:2
    writeline(s, 'p');
    header = wait_prefix(s, 't_ms,', 1.5);
    if ~isempty(header)
        break;
    end
end
if isempty(header)
    error('balbot:telemetry', 'No telemetry header from the robot on %s.', port);
end
names = strsplit(header, ',');
names = names(~cellfun(@isempty, names));

rows = zeros(0, numel(names));
t0 = tic;
while toc(t0) < seconds
    if s.NumBytesAvailable > 0
        l = strtrim(char(readline(s)));
        if ~isempty(l) && l(1) >= '0' && l(1) <= '9'
            v = str2double(strsplit(l, ','));
            if numel(v) >= numel(names)
                rows(end + 1, :) = v(1:numel(names)); %#ok<AGROW>
            end
        end
    else
        pause(0.005);
    end
end
writeline(s, 'p');                        % telemetry off

T = array2table(rows, 'VariableNames', matlab.lang.makeValidName(names));
fprintf('%d samples recorded (%.1f s)\n', height(T), seconds);
if height(T) < 2
    return;
end
t = (T.t_ms - T.t_ms(1)) / 1000;
figure('Name', 'Robot telemetry');
subplot(3, 1, 1); plot(t, T.theta_deg, t, T.theta_acc_deg, ':'); grid on;
ylabel('angle (deg)'); legend({'Kalman', 'accelerometer'});
subplot(3, 1, 2); plot(t, T.xdot_ms, t, T.x_m); grid on;
ylabel('speed (m/s), x (m)'); legend({'speed', 'position'});
subplot(3, 1, 3); plot(t, T.uL_V, t, T.uR_V, t, T.u_speed_V); grid on;
ylabel('voltage (V)'); legend({'left', 'right', 'speed loop'}); xlabel('time (s)');
end

function line = wait_prefix(s, prefix, timeout)
line = '';
t0 = tic;
while toc(t0) < timeout
    if s.NumBytesAvailable > 0
        l = strtrim(char(readline(s)));
        if startsWith(l, prefix)
            line = l;
            return;
        end
    else
        pause(0.01);
    end
end
end
