## Characters load whole, shared animation files (2027-01-01; ROADMAP "Anime-style multiplayer games" 1 and 3; modules asset 0.28.0, game 0.2.105)

- A model has up to 256 joints (was 64), and every skin in the file is read. All skins become one skeleton. A mesh whose skin binds a joint differently is moved into the common bind pose, or gets its own copy of the joint. Above 256, joints that move no vertex are left out with a warning; if that isn't enough, the model is drawn in its bind pose as before. A vertex stores a joint in 8 bits, so 256 is the format's limit. Shaders didn't change.
- New line in a model's `.import` file: `animations <file>`, up to 64 of them. The model also plays the clips of that file. Joints are matched by name, joints the file doesn't move keep the model's rest pose, and the log warns when the skeletons differ. The poses are in memory once for all characters. MkRender sets it in the inspector (**Animation files**). The cook takes the files along, and a changed file reloads while the game runs.
- **The cooked model format is now version 9: mods with models must be cooked and packed again.** The game refuses older cooked models with a message. `mealkit_modcook` now makes files of an older format again by itself.
- Content that has neither stays the same: 36 sample models import with the same bits as before (meshes, weights, skeleton, clips, hulls).
- Memory: 48 bytes per joint for each character drawn (12 KB at 256), 40 bytes per joint and frame of a clip (about 240 KB for a second at 200 joints).
- The Blender add-on's **Check** counts the bones of all armatures together against 256.
- Checked on Linux: generated characters with three skins and up to 321 joints, replays, 4-peer multiplayer, cook and mod cook, MkRender's golden pictures with a software Vulkan driver.
- **Unchecked**: a real VRoid character, Windows, macOS, browsers, a real graphics card, the add-on inside Blender, the frame time with many such characters.
- Not covered: skeletons with other proportions or joint names (retargeting, item 9), and shape key values in shared files.
