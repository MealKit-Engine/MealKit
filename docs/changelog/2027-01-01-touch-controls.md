## On-screen controls for phones and tablets (2027-01-01)

A game gets controls for thumbs with one screen, `assets/ui/touch.ui`, edited in MkUI like any other. A box named like a part of a gamepad is that part (`LeftStick`, `A`, `RightTrigger`, `Start` and the other names of `pad` in `input.bindings`), so what it does is in the bindings already. Dragging beside the controls turns the camera.

- The engine shows the screen during a match, on iOS and Android. Using a gamepad hides it, and the next touch brings it back (`mealkit/game/TouchControls.h`). A menu in front takes the finger. A game without the file plays as before, with the first finger as the mouse.
- `TouchControlsVm` has where a stick's knob is and which buttons are held, for the look.
- `--touch` tries it on a PC: the mouse is the finger.
- New: `input::Actions::addLook`, `mkui::System::coveredAt`.
- iOS and Android: a second finger no longer moves the mouse position, which stays at the first finger, and a finger that lands in the frame another was lifted counts as a new touch. A quick swipe starts where the finger landed, not where it was a frame later.
- The sandbox, co-op and racing samples have their controls, in English and Korean.
- iOS shows the game's icon and a turning wheel until the first picture: at the first start the system compiles the shaders for many seconds.
- **Unchecked**: Android (the changed part of its window only passed a syntax check on its own), Windows, a real iPhone.
