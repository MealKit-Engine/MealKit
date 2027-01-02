## Three faults found by following the co-op tutorial (2027-01-02; not released)

- **Portraits** (`MkEditor --portrait`): a model with an idle clip is drawn in it. An avatar after Character Setup was drawn in the T pose it was modeled in. `--portrait-clip` still picks another clip.
- **Co-op camera** (sample coop): the camera could end up inside the hero's head under a tree. The tree's collision hull covers its crown and can hold the point the camera follows, so the spring arm started inside a solid and shrank to nothing. Such a solid, and all of the hero's own ragdoll, are now left out of the arm's ray (`view/CameraRay.h`).
- **Results after a lost round** (module screens 0.6.1, sample coop): no place and no "Winner". A game says so with `FlowGame::noWinner`.

The camera and results fixes reach new projects once module screens and sample coop have new tags and `samples.lock` names the new sample. The camera's test (`engine/tests/SampleTests.cpp`) is built from then on.
