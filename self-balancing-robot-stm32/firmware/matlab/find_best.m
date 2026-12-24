%FIND_BEST  Compare sets of PID gains on the real robot and rank them.
%
%   Press F5 and follow the messages. For each set the script sends the gains,
%   you start the robot on the floor and let go, it records 8 s and scores it.
%   At the end it prints a table (lowest score = best) and the command to save.
%   Works with the balbot_lite firmware already on the board: nothing to flash.
%   Keep your hands close: a set may fall.

PORT = "COM15";
SECONDS = 8;
VMAX = 7.0;                  % SETUP_MAX_MOTOR_V of the firmware

%        KP   KI  KD   KP_V KI_V KP_PSI KD_PSI U_V_MAX
sets = [140   10  12   65   60   11     1      50     % 1: current gains
         95    6   7   40   25   11     1      50     % 2: softer
         75    5   5   27    5   11     1      50     % 3: softer again
         50    4   3.5 18    3   11     1      50     % 4: soft
         35    4   3.5 18    3   11     1      50];   % 5: soft, low KP

n = size(sets, 1);
upright = nan(n, 1);
shake = nan(n, 1);
sway = nan(n, 1);
limit = nan(n, 1);
centre = nan(n, 1);
score = inf(n, 1);

for i = 1:n
    fprintf('\n===== SET %d of %d: KP %g  KI %g  KD %g  KP_V %g  KI_V %g\n', i, n, sets(i, 1:5));
    ans_txt = input('Hold the robot, press Enter to send this set (s = skip, q = finish): ', 's');
    if strcmpi(ans_txt, 'q')
        break
    elseif strcmpi(ans_txt, 's')
        continue
    end
    balbot_send_gains(PORT, sets(i, :));
    input('Start it on the floor, LET GO, wait 1 s, then press Enter to record: ', 's');
    T = balbot_log(PORT, SECONDS);
    close(gcf);                                      % the plot of balbot_log

    bal = T.mode == 2;                               % 2 = balancing
    if nnz(bal) < 50
        fprintf('  Balanced for less than 1 s: counted as a failure.\n');
        upright(i) = mean(bal);
        score(i) = 1000;
        continue
    end
    th = T.theta_deg(bal);
    gy = T.theta_dot_dps(bal);
    vlim = min(T.vbat_V(bal) - 1.8, VMAX);
    slow = movmean(th, 25);                          % 0.5 s average
    upright(i) = mean(bal);
    shake(i) = 2.83 * std(gy - movmean(gy, 25));     % fast shaking, deg/s peak to peak
    sway(i) = max(slow) - min(slow);                 % slow sway, deg
    limit(i) = mean(abs(T.uL_V(bal)) >= 0.98 * vlim);
    centre(i) = mean(th);
    score(i) = shake(i) / 20 + sway(i) + 10 * limit(i) + 100 * (1 - upright(i));
    fprintf('  upright %.0f %%, shake %.0f deg/s, sway %.1f deg, at limit %.0f %%, centre %+.1f deg, SCORE %.1f\n', ...
            100 * upright(i), shake(i), sway(i), 100 * limit(i), centre(i), score(i));
end

results = table((1:n)', 100 * upright, shake, sway, 100 * limit, centre, score, ...
                'VariableNames', {'set', 'upright_pct', 'shake_dps', 'sway_deg', 'limit_pct', 'centre_deg', 'score'});
results = sortrows(results, 'score');
fprintf('\n===== RESULTS (best first)\n');
disp(results);

if results.score(1) < 1000
    best = results.set(1);
    fprintf('Best: set %d, average angle %+.1f deg.\n', best, results.centre_deg(1));
    fprintf('To save it: stop the robot (blue button, robot held), then type\n');
    fprintf('    balbot_send_gains(PORT, sets(%d, :), true)\n', best);
else
    fprintf('No set balanced long enough to be ranked.\n');
end
