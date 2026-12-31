## Enter in a dialogue line doesn't open the chat

- While a screen would use Enter (whatever `ui.confirm` is bound to), the game's other actions on that key wait until it is let go, also when the press closed the screen. Before, advancing a dialogue line in a match opened the chat box. The game's other keys play on.
- MkUI 0.44.0 and module ui 0.10.1: `takesConfirm(player)`. Module input 0.3.2: `Actions::update` has a last argument `confirmTaken`. Module game 0.2.103 connects them; a game with its own front end does it as `Frontend::update` does.
