## Node graphs for particle effects (2027-01-02; ROADMAP "MkFx features"; MkFx 0.20.0, MkRender 0.71.0, module feedback)

- An emitter can have a node graph in its `.fx` file (`graph`, `node`, `set` and `link` lines): what happens to a particle at birth, every step, and how it looks. What isn't connected stays as the emitter's settings say. 47 kinds of nodes, with formulas, curves, color ramps, noise and parameters the game sets.
- MkFx has a **Graph** window for it: eight examples, search, copy and paste, undo, problems shown on their nodes. Two new templates use graphs (Tornado, Energy charge). The effect panel of the editor shows how many nodes there are and leaves them as they are.
- The mkfx library turns a graph into a small program without a shader compiler, so edits show in a running game at once. The processor runs it for 64 particles at a time. With `gpu yes` a second compute shader of MkRender runs the same program, and a test compares both for every node.
- View side only: no simulation result or replay changes. Effects without a graph give the same particles as before and cost about the same (16,000 particles: step 0.29 ms, 0.36 before; draw 0.37 ms, 0.33 before). The same number with a graph: 0.5 to 2.3 ms a step.
- Limits: no pictures, camera or other particles in a graph; a lifetime can't be longer than the emitter's; Resize or retime leaves a graph's numbers; browsers always use the processor.
- Checked on Linux with a software Vulkan driver. **Unchecked**: DirectX 12, a real graphics card, Windows and macOS.
