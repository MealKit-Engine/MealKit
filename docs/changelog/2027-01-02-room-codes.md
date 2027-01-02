## Room codes in the menus, a test behind two routers (2027-01-02; ROADMAP M4; modules game 0.2.117, online, online-eos and online-steam 0.5.0; source module `screens` 0.6.0)

- **One code for every kind of room**: `MatchService::roomCode()` is the relay room's or the Epic lobby's code, and `join` takes it from either ("123456", "123 456"). `joinsByCode()` says whether codes work in this build. A configured relay comes before Epic.
- **Failures**: an online lobby that can't be opened or entered now ends in phase `Ended` like a relay room (before, the player was back in the menu without a word). `openFailure()` tells hosting from joining, so the game can say it in the player's language.
- **Screens** (`screens` 0.6.0): the lobby shows the code with a Copy button, the join screen says that it takes codes, "Play online" instead of "Play with Steam friends", and the invite button only where the platform has an invite window (`hasInviteWindow()`).
- **Epic on Linux**: CMake finds the SDK's Linux library (x64).
- **`tools/nat_test.sh`**: two homes with the same private addresses behind routers that translate addresses and let nothing in, and a relay outside. A direct join fails; by room code 900 ticks give the same hash on both sides.
- Checked on Linux: the test with 0%, 2% and 5% loss and 60 ms; two game windows through a relay (code shown, copied, a wrong code); the Epic path of `MatchService` with a stand-in for Epic's service.

Not checked: anything against Epic or Steam, the Linux build with Epic's SDK, Windows, a real internet line. Packets through the relay are not encrypted (`netEncrypt` covers direct connections), and the samples' window titles still say "Steam lobby" for an Epic one.
