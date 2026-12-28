#pragma once

#include "mealkit/core/Composition.h"

#include <string>
#include <string_view>
#include <vector>

// What an editor can offer for a mistake in assets/game.compose or the flow table (docs/MODULES.md "In the editor"): every fix is
// the whole change, ready to write, so applying one needs no knowledge of the format.
namespace mealkit::systems {

struct Fix {
    enum class Type : u8 {
        UseName,         // write `name` instead of what is there (a misspelled system, setting, input, output, event, action, `with`)
        RemoveSystem,    // take the system off the kind (or its second line)
        MoveToMatch,     // the system belongs under `kind Match`
        DefaultValue,    // drop the setting, which goes back to its default
        AddToOrder,
        RemoveFromOrder, // also the second line of a name written twice
        MoveInOrder,     // `name` before the system that needs it first
        DeleteRow,       // the flow row can't do anything
        ForEveryone,     // the flow row's target Inside becomes All
        ClearField,      // empty the flow row's field
    };
    Type type = Type::UseName;
    std::string name;    // for the button's text: the name to use, the system, or the row
    std::string compose; // the new text of assets/game.compose ("" = the flow table changes)
    std::string row, field, value; // the flow table change: row id, field and its new text (DeleteRow: only the row)
};

// The fixes for one mistake Runner::check or parseComposition reported, the likeliest first (none: only a person can say).
// source is the text of game.compose the mistake was found in, composition what it says, systems the ones of the game's binary.
std::vector<Fix> fixesFor(const Mistake& mistake, const std::vector<Info>& systems, const Composition& composition, std::string_view source);

} // namespace mealkit::systems
