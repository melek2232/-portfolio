function got = balbot_send_gains(port, gains, save)
%BALBOT_SEND_GAINS  Send the 8 PID gains to the robot over the ST-LINK USB cable.
%
%   got = balbot_send_gains(port, gains)          apply now (lost at power-off)
%   got = balbot_send_gains(port, gains, true)    apply, then save in flash
%
%   port   serial port of the ST-LINK, e.g. "COM5" (Windows Device Manager >
%          Ports) or "/dev/tty.usbmodem1103" (Mac)
%   gains  struct with fields KP KI KD KP_V KI_V KP_PSI KD_PSI U_V_MAX,
%          or a 1x8 vector in that order
%   got    the 8 gains read back from the robot
%
%   The robot can be balancing: the 8 gains change together on the next 5 ms
%   cycle (command K). Saving (command S) is refused while the motors run: hold
%   the robot, stop it (blue button), then save.
%   Close any other program using the port (PuTTY, CubeIDE console) first.

if nargin < 3
    save = false;
end
k = gain_vector(gains);
if any(~isfinite(k)) || any(abs(k) >= 1000) || k(8) <= 0 || k(8) > 100
    error('balbot:gains', 'Gains must be finite, |value| < 1000, U_V_MAX between 0 and 100 V.');
end

s = serialport(port, 115200, 'Timeout', 2);
cleanup = onCleanup(@() delete(s));        % closes the port at the end, even on error
configureTerminator(s, "LF", "CR");        % robot ends lines with CR LF, accepts CR
pause(0.2);
flush(s);

writeline(s, ['K' sprintf(' %.6f', k)]);
line = wait_line(s, {'GAINS', 'ERR'}, 3);
if isempty(line)
    error('balbot:timeout', 'No answer from the robot on %s (right port? robot firmware flashed?).', port);
end
if startsWith(line, 'ERR')
    error('balbot:refused', 'The robot refused the gains: %s', line);
end
got = parse_gains(line);
rel = max(abs(got - k) ./ max(1e-3, abs(k)));
if rel > 1e-3
    error('balbot:mismatch', 'Gains read back differ from the gains sent (%.2g).', rel);
end
fprintf('Gains applied on the robot:\n');
print_gains(got);

if save
    writeline(s, 'S');
    reply = wait_line(s, {'# reglages sauvegardes', '# sauvegarde refusee', '# ERREUR'}, 3);
    if startsWith(reply, '# reglages sauvegardes')
        fprintf('Saved in flash: the robot keeps these gains after power-off.\n');
    elseif startsWith(reply, '# sauvegarde refusee')
        warning('balbot:save', ['Not saved: the motors are running. Hold the robot, stop it ' ...
                 '(blue button), then run balbot_send_gains(port, gains, true) again.']);
    else
        warning('balbot:save', 'Not saved (answer: "%s").', reply);
    end
end
end

% ---------------------------------------------------------------------------
function k = gain_vector(gains)
if isstruct(gains)
    k = [gains.KP, gains.KI, gains.KD, gains.KP_V, gains.KI_V, ...
         gains.KP_PSI, gains.KD_PSI, gains.U_V_MAX];
else
    k = double(gains(:)');
    if numel(k) ~= 8
        error('balbot:gains', 'Give 8 gains: KP KI KD KP_V KI_V KP_PSI KD_PSI U_V_MAX.');
    end
end
end

function line = wait_line(s, prefixes, timeout)
% Reads lines until one starts with one of the prefixes (status lines are skipped).
line = '';
t0 = tic;
while toc(t0) < timeout
    if s.NumBytesAvailable > 0
        l = strtrim(char(readline(s)));
        if any(startsWith(l, prefixes))
            line = l;
            return;
        end
    else
        pause(0.01);
    end
end
end

function k = parse_gains(line)
v = sscanf(line(6:end), '%f')';
if numel(v) < 8
    error('balbot:parse', 'Unexpected answer: %s', line);
end
k = v(1:8);
end

function print_gains(k)
fprintf('  angle   KP %.4f  KI %.4f  KD %.4f\n', k(1), k(2), k(3));
fprintf('  speed   KP_V %.4f  KI_V %.4f  (U_V_MAX %.1f V)\n', k(4), k(5), k(8));
fprintf('  heading KP_PSI %.4f  KD_PSI %.4f\n', k(6), k(7));
end
