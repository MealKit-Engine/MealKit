## Lag, jitter and loss in editor Play (2027-01-01; ROADMAP "Anime-style multiplayer games" 12; not released)

- **Simulated network** in the play options (2 to 4 players): presets (home line, mobile, far abroad, bad) and sliders for added round-trip time, jitter and packet loss. Kept in the editor preferences (`playLagMs`, `playJitterMs`, `playLossPercent`); the play options then say "(slow net)". `--net-lag`, `--net-jitter` and `--net-loss` set them for one run of the editor.
- The player windows apply the conditions, to what they send and receive, so the values are those between each of them and the editor (the host). Two player windows are twice as far from each other, as through a real host.
- With conditions on, the input delay is chosen from the ping as in the released game (`inputDelayMinMs` to `inputDelayMaxMs`) instead of the fixed 100 ms of editor play, and the status line shows the ping and the delay.

Only the delivery of packets changes; the simulation doesn't. The measured ping includes the frame times of the windows, so it reads higher than the setting on a slow PC.
