# components/cia : the two 8520s

From the C128 project, where the timers were compared with VICE. The time of day is a 24 bit counter instead : lines for CIA B, and frames for CIA A.

Timers aren't counted. A running one has the time it will next pass 0, and that is an event. The CPU's accesses wait for the CIAs' own clock, a tenth of a 68000's.

CIA A has the mouse's and joysticks' buttons, the keyboard, the ROM overlay and the filter. CIA B has the drives' signals.
