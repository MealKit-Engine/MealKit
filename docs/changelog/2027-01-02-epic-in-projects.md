## Epic Online Services for a game project, and a login that lasts (2027-01-02; ROADMAP M4; modules game 0.2.118, online, online-eos and online-steam 0.6.0)

The user chose Epic Online Services to connect players in different homes.

- **Set up in the project**: the SDK and `credentials.txt` are looked up in the project's `third_party/eos`, then in the engine's (the same for `third_party/steamworks`). Before, they had to be in the engine folder, where an engine update loses them and every game shares one product. With its own `credentials.txt` a project uses Epic in every build, also in `Export`, even when a Steamworks SDK is there. A half done setup gives a warning that names the missing file. New projects ignore both folders in git, and the layout check accepts them.
- **The login is renewed**: an Epic login ends after about an hour and nothing renewed it, so a longer session would have lost its connection.
- **Starting without internet**: the game waited for the login for up to 15 seconds before it showed anything. Now it starts at once and logs in meanwhile, trying again until it works. `Service::init` takes the longest wait.
- **Giving up while a room opens**: the answer that came later still made or entered the lobby, so a ghost stayed in it and the next room could be mixed up. Late answers are thrown away and the lobby is left.
- **Achievements, stats and leaderboards work in games**: `services::find<online::Service>()` found nothing, because `GameMain.cpp` never provided the service or set the progress file, although the entry of 2026-12-07 and the manual say so. Both are done now, and unlocks made offline are sent after the login.
- The window title of an Epic room no longer says "Steam lobby".
- Checked on Linux with a stand-in for Epic's SDK, written for this test and not in the repository: a new co-op project with the SDK in its own folder builds; two games play 600 and 900 ticks by room code with the same hash, the second with logins that last 6 and 8 seconds; no internet at the start; cancelling at every step. The backend before this change fails seven of the eleven checks.

Not checked: Epic's real service and SDK headers with the new calls (`EOS_Connect_AddNotifyAuthExpiration`, `EOS_Connect_AddNotifyLoginStatusChanged`), Windows, the login with a Steam account, a second PC.
