## Leaving the app in a match (2027-01-02)

- **A phone player may leave the app in a match.** The others wait `awayPauseSeconds` (`mealkit.project`, 5 unless changed, 0 for not at all) and then play on; if it was the host, the next player takes over. Until now everyone stood still for 10 seconds, and whoever came back later was alone in a match of their own.
- **Whoever comes back is in the match again by themselves**, in their old slot, also under another host. The same goes for a connection that was gone for a while, a program that hung, and a broken line to the relay server (`tools/relay.py`), which the game now opens again.
- For code: `LockstepSession::setAway`, `setAwayPause`, `connectionLost` and `rejoinWith` (module net 0.1.21), `MatchService::setAway` (game 0.2.126), `Window::setSuspendHandler`. On Android the game now stops while it is out of sight, as on iOS; before, it went on without a picture until the system froze it.
- To try it without a phone: `--away-at <tick>[:seconds]` of the headless game.

Not tried: Android (not even compiled), a real iPhone, a phone that changes from Wi-Fi to mobile data.
