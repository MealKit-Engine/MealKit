#include "mealkit/editor/project/FileCheck.h"

#include "mealkit/asset/AnimStates.h"
#include "mealkit/asset/Cutscene.h"
#include "mealkit/core/Composition.h"
#include "mealkit/feedback/Feedback.h"
#include "mealkit/input/Actions.h"
#include "mealkit/rules/Rules.h"

#include <cstdlib>

namespace mealkit::editor {

void checkAssetText(std::string_view text, const std::string& label, std::vector<std::string>& problems) {
    const auto is = [&](std::string_view extension) { return label.ends_with(extension); };
    const size_t slash = label.find_last_of("/\\");
    const std::string name = label.substr(slash == std::string::npos ? 0 : slash + 1);
    const std::string stem = name.substr(0, name.rfind('.'));
    if (is(".bindings")) {
        input::checkBindings(text, label, problems);
    } else if (is(".feedback")) {
        std::vector<std::string> names;
        std::vector<feedback::Reaction> reactions;
        feedback::readFeedback(text, label, names, reactions, problems);
    } else if (is(".anim")) {
        asset::AnimStates states;
        states.parse(text, label, stem, problems);
    } else if (is(".cutscene")) {
        asset::Cutscenes cutscenes;
        cutscenes.parse(text, label, stem, problems);
    } else if (is(".compose")) {
        systems::Composition composition;
        systems::parseComposition(text, label, composition, problems);
    } else if (is(".luau")) {
        rules::checkFile(text, label, problems);
    }
}

std::vector<mkcontract::Finding> assetTextFindings(std::string_view text, const std::string& label) {
    std::vector<std::string> problems;
    checkAssetText(text, label, problems);
    std::vector<mkcontract::Finding> out;
    for (std::string& p : problems) {
        mkcontract::Finding f{true, 0, std::move(p)};
        if (f.text.rfind(label, 0) == 0) {
            f.text.erase(0, label.size());
            if (!f.text.empty() && f.text[0] == '(') {
                f.line = std::atoi(f.text.c_str() + 1);
                f.text.erase(0, std::min(f.text.find(')'), f.text.size() - 1) + 1);
            }
            if (f.text.rfind(": ", 0) == 0) f.text.erase(0, 2);
        }
        out.push_back(std::move(f));
    }
    return out;
}

} // namespace mealkit::editor
