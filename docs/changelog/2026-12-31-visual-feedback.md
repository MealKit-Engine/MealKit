## Event lights view, object glow and Look Dev comparison (2026-12-31; ROADMAP "Visual feedback proposals" and T3; not released)

- **Event lights view** in the editor: the bulb button on the viewport toolbar draws a wire sphere, in the light's color, for the range of each live feedback light and particle light while playing.
- **Object glow pulse** (module feedback 0.9.0): the columns `emissivePulse` and `emissivePulseSeconds` light up the object that `targetFrom` names. View code passes `feedback::Player::objectGlow(id)` to `render::instanceGlow` (MkRender 0.47.0, free instance flag bits, so the instance stays 64 bytes) when it draws the object. The "Flashing lights" setting scales it.
- **Look Dev comparison** (MkRender 0.46.0): a grey ball, a chrome ball and a color chart beside the model, a LUT list, and a split view of two looks, with "Hold picture" for before and after. The preview of `hitFlash` and the glow on a model is the Flash and Glow sliders there.

Untested so far: everything here compiles on Linux (Vulkan); nothing was run, and the DX12 shaders weren't built. Try by eye: the three circles of the lights view, the chart's direction and the divider in Look Dev, how strong the glow is with bloom.
