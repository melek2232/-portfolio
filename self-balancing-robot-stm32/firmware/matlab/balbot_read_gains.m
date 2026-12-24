function g = balbot_read_gains(port)
%BALBOT_READ_GAINS  Read the robot's current PID gains over the ST-LINK USB cable.
%
%   g = balbot_read_gains("COM5")
%
%   g is a struct KP KI KD KP_V KI_V KP_PSI KD_PSI U_V_MAX (+ field custom:
%   true if the gains were set with K/k, false if they are the model's
%   starting gains). Use it as the starting point of balbot_plant(g).

s = serialport(port, 115200, 'Timeout', 2);
cleanup = onCleanup(@() delete(s));
configureTerminator(s, "LF", "CR");
pause(0.2);
flush(s);
writeline(s, 'G');

line = '';
t0 = tic;
while toc(t0) < 3
    if s.NumBytesAvailable > 0
        l = strtrim(char(readline(s)));
        if startsWith(l, 'GAINS')
            line = l;
            break;
        end
    else
        pause(0.01);
    end
end
if isempty(line)
    error('balbot:timeout', 'No answer from the robot on %s.', port);
end
v = sscanf(line(6:end), '%f')';
if numel(v) < 9
    error('balbot:parse', 'Unexpected answer: %s', line);
end
g = struct('KP', v(1), 'KI', v(2), 'KD', v(3), 'KP_V', v(4), 'KI_V', v(5), ...
           'KP_PSI', v(6), 'KD_PSI', v(7), 'U_V_MAX', v(8), 'custom', v(9) ~= 0);
fprintf('Robot gains: KP %.4f KI %.4f KD %.4f | KP_V %.4f KI_V %.4f | KP_PSI %.4f KD_PSI %.4f | U_V_MAX %.1f\n', ...
    v(1:8));
end
