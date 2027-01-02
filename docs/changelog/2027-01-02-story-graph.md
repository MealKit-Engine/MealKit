## Conversations and quests as one graph (2027-01-02; source module `dialogue` 0.8.0, MkKit 0.23.1)

- **Window > Module Windows > dialogue: Story**: conversations, what is said after each choice, quests, story flags and the flow rows between them as connected boxes. Lines, choices, quests and connections are changed beside the graph or by pulling lines; undo, search, a list of names that lead nowhere, and playing a conversation from any line.
- **The text files stay the source**: an edit changes only the lines it is about (comments, order and line ends stay) and is written at once; a file changed by hand shows up in the graph. Texts that are keys of `assets/strings` show their words in any language of the game and can be changed there.
- **During play** the line on screen, active quests with their counts, and flow rows that just ran light up.
- **MkKit 0.23.1**: `mkkit::GraphView`, a zoomable graph of boxes with rows, and an automatic layout, shared with the editor's Event Graph.
- Jumping both ways: an event or action box opens its row in the Event Graph, and a conversation or quest there opens here.
- Checked on Linux: random edits of all kinds in 300 runs leave files that read without mistakes and keep comments; the window by hand in the arena sample, also in a running match.

Not checked: Windows and macOS, a story of hundreds of conversations by hand.
