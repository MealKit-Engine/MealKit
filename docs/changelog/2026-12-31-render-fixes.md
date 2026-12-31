## Renderer fixes from the full test round

- In a browser, soft sun shadows are drawn again; they had disappeared completely (MkRender 0.57.2).
- Vulkan: render pass dependencies named stages that Vulkan doesn't allow inside a pass, which the validation layer reported.
- Fresh `API.txt` in module net 0.1.20, physics 0.6.2 and session 0.1.11 (no code changes).
