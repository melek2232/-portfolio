function C = balbot_check(A, B, g, Ts)
%BALBOT_CHECK  Stability of the whole firmware loop (angle PID + speed PI).
%
%   C = balbot_check(A, B, gains, Ts)
%
%   Builds the loop exactly as App/Src/controller.c runs it:
%     u = KP*theta + KI*ie + KD*thetadot + KP_V*xd + KI_V*x,   ie' = theta
%   states z = [x xd theta thetadot ie], both continuous and sampled at Ts
%   (zero-order hold, integral by forward Euler as in the firmware).
%
%   C.stable       true if both the continuous and the 200 Hz loops are stable
%   C.poles        continuous closed-loop poles (1/s)
%   C.poles_z      discrete closed-loop poles
%   C.Acl, C.Kfb   closed-loop matrix and feedback row (for simulations)
%
%   One pole exactly at 0 (|z| = 1) is expected and harmless: with KI = 0 the
%   integral state is unused; with KI ~= 0 the robot can rest at any position
%   where KI_V*x + KI*ie = 0.

Kfb = [g.KI_V, g.KP_V, g.KP, g.KD];
Acl = [A + B*Kfb, B*g.KI; 0 0 1 0 0];
pc = eig(Acl);

sysd = c2d(ss(A, B, eye(4), zeros(4, 1)), Ts, 'zoh');
Ad = sysd.A;
Bd = sysd.B;
Z = [Ad + Bd*Kfb, Bd*g.KI; 0 0 Ts 0 1];
pz = eig(Z);

tol = 1e-6;
pc_live = pc(abs(pc) > tol);              % ignore the harmless pole at 0
pz_live = pz(abs(pz - 1) > tol);          % and its image z = 1
C.stable = all(real(pc_live) < 0) && all(abs(pz_live) < 1);
C.poles = pc;
C.poles_z = pz;
C.Acl = Acl;
C.Kfb = [Kfb, g.KI];
end
