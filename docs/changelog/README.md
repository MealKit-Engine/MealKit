# Changelog entries waiting for a release

One file per change, so that open pull requests don't all edit `docs/CHANGELOG.md`: `<date>-<topic>.md`, with the text the entry has there (a `## ` heading with the date and the ROADMAP name, then the details).

`pwsh -NoProfile -File tools/changelog.ps1` puts them on top of `docs/CHANGELOG.md`, newest first, and removes the files. Run it when the engine's `VERSION` goes up for a release, in that pull request. Until then an entry that another document names is found here.
