## Menus with the keyboard

- Arrow keys, Enter and Escape keep working in a game's menu once it has the focus. Before, the menu took the whole keyboard and with it the `ui.*` actions that move its focus, so it stopped after the first arrow press. The game's own actions still get no keys while a screen has the focus, and typing in a text field is unchanged.
- Module input 0.3.1: `Actions::update` has a last argument `menuKeys` for this; module game 0.2.98 uses it. A game with its own front end passes it as `Frontend::update` does.
