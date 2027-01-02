## Balance testing with bots (2027-01-02)

- **Every match differs**: `<game>_headless --bots N --vary` gives the bots another timing and other choices for each seed (module game 0.2.119). A game can also write bots that look at the match: `Headless::botInput(tick, player, world)`.
- **What happened, without code**: the runs count the game's events by kind, also the kinds that never happen. With `using LoadoutType = Loadout;` in `Headless` they list what each player started with and its win rate; games with teams name the winners in `RoundInfo::winners`.
- **Overnight**: `MkQA --balance 500` (MkQA 0.20) plays the matches, one a core, and writes a report; `--tuning` compares two tunings and `--schedule` runs it every night.
- **Editor**: the Balance page shows choices and events too, and always plays its matches with `--vary`.
