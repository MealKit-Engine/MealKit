## Modules no longer look edited after a Windows download (2027-01-02; not released)

- **`tools/module.ps1`**: when Git turns line endings into Windows ones, a source module's `LICENSE` and its `.dialogue`, `.anim`, `.cutscene` and other text files counted as "changed here", and `update` kept the old ones beside a `.new` file. They are now compared without regard to line endings, like the code. Records written before stay valid. Found by opening the co-op sample on a Windows PC.
