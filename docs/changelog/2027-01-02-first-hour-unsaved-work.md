## The first hour again: unsaved work and a fresh account (2027-01-02; MkUI 0.45.6; not released)

Found by playing a new user on main (engine 0.9.123) on Linux with a software graphics driver: every New Project template, the editor, MkRender, MkUI, MkFx and MkManager.

- **The editor asks before it quits with unsaved work**: the window's close button and Project > Exit quit at once, and edits in tuning, tables, project settings and the text editor were gone. `platform::Window::keepOpen()` takes a close back.
- **MkUI 0.45.6**: [Save] in the "Save the changes?" question and Save all read the open screen from disk over its edits, then wrote that: the window closed and the edits were gone. A screen another program deleted while it had edits is written again.
- **New Project works when the user data folder doesn't exist yet** (`XDG_DATA_HOME` naming a new folder): it failed with "could not add the engine modules". A failure of that step now says why and leaves no half-made project.
