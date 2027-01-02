## Epic Online Services tried on Windows, co-op projects again on Windows PowerShell (2027-01-02; ROADMAP M4; module online 0.6.1)

- **A new co-op or racing project failed on Windows** with "not in samples.lock:": `tools/sample.ps1` counted one selected sample with `.Count`, which a single object doesn't have in Windows PowerShell 5.1. The same line in `tools/module_engine.ps1` is fixed too.
- **Log of a wrong room code**: "no lobby with code ..." without "(EOS_Success)" behind it. A search that fails for another reason says that instead.
- Checked on the user's Windows PC with the released engine 0.9.125 and SDK 1.19.2: a co-op project with the SDK in its own `third_party/eos` exports without a change to `OnlineEOS.cpp`, logs in to Epic's service with a device ID (1.6 to 2.5 s after the start, 13.7 s the first time), opens a room with a code, and a wrong code is refused.

Not checked: a second player over Epic, the button in the menu, and the fixed scripts on Windows PowerShell 5.1 itself (PowerShell 7 on Linux runs them).
