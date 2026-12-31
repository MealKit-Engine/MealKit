## 2026-12-31 The Mac check draws again

- The Vulkan SDK stopped putting MoltenVK in its driver folder, so on GitHub's Mac the sample game stopped at "Vulkan instance creation failed" (allowed to fail, so nobody saw it) and MkRender skipped its golden images. Both workflows now take MoltenVK from where the SDK has it. MkRender's 85 pictures match on the Mac. Both jobs fail from now on when nothing can be drawn.
