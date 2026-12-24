% Fichier genere par tools/model.py a partir de tools/robot_params.py.
% Ne pas editer a la main : change robot_params.py puis relance model.py.
% Unites SI. Utilise par balbot_plant.m.
p = struct();
p.Ts = 0.005;   % s, periode de la boucle (200 Hz)
p.g = 9.81;   % m/s^2
p.r = 0.0325;   % m, rayon de roue
p.W = 0.18;   % m, voie (distance entre les roues)
p.m_w = 0.045;   % kg, masse d'une roue
p.I_w = 2.851875e-05;   % kg.m^2, inertie d'une roue
p.M = 0.51323875;   % kg, masse du corps (sans les roues)
p.l = 0.05123132679;   % m, hauteur du centre de gravite au-dessus de l'axe
p.I_b = 0.001639190727;   % kg.m^2, inertie du corps autour de son centre de gravite
p.n = 48;   % rapport de reduction
p.J_rotor = 8e-08;   % kg.m^2, inertie d'UN rotor
p.R = 4;   % ohm, resistance du moteur
p.Kt = 0.05230213333;   % N.m/A, constante de couple (ramenee a la roue)
p.Ke = 0.2578310078;   % V.s/rad, constante de fcem (ramenee a la roue)
p.J_yaw = 0.005243801671;   % kg.m^2, inertie de lacet
p.V_max = 5.6;   % V, tension max aux bornes des moteurs
p.V_deadband = 1.1;   % V, zone morte compensee par le firmware
% gains PID de depart (les memes que dans le firmware, model_gains.h)
p.pid = struct( ...
    'KP', 140, ...
    'KI', 10, ...
    'KD', 12, ...
    'KP_V', 65, ...
    'KI_V', 60, ...
    'KP_PSI', 11, ...
    'KD_PSI', 1, ...
    'U_V_MAX', 50);
% modele lineaire continu calcule par model.py (controle de balbot_plant.m)
p.A_check = [0 1 0 0; 0 -7.818051345 -1.251633544 0.2540866687; 0 0 0 1; 0 97.6732135 82.92724072 -3.174379439];
p.B_check = [0; 0.9854775455; 0; -12.31186065];
