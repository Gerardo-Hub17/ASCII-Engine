#include "Tutorial.hpp"

#include "Text.hpp"

namespace ASCIIEngine {

namespace {

std::string rest(const std::vector<std::string>& w, size_t from) {
    std::string out;

    for (size_t i = from; i < w.size(); ++i) {
        if (i > from)
            out += ' ';

        out += w[i];
    }

    return out;
}

bool actionByName(const std::string& n, ActionId& out) {
    static const struct { const char* name; ActionId id; } table[] = {
        {"move", ActionId::Move}, {"look", ActionId::Look}, {"fire", ActionId::Fire},
        {"jump", ActionId::Jump}, {"dash", ActionId::Dash}, {"slide", ActionId::Slide},
        {"swap", ActionId::Swap}, {"reload", ActionId::Reload}, {"none", ActionId::None},
    };

    for (const auto& t : table)
        if (n == t.name) {
            out = t.id;
            return true;
        }

    return false;
}

bool goalByName(const std::string& n, GoalKind& out) {
    static const struct { const char* name; GoalKind kind; } table[] = {
        {"wait", GoalKind::Wait}, {"move", GoalKind::Move}, {"look", GoalKind::Look},
        {"jump", GoalKind::Jump}, {"dash", GoalKind::Dash}, {"slide", GoalKind::Slide},
        {"slam", GoalKind::Slam}, {"walljump", GoalKind::WallJump}, {"pad", GoalKind::Pad},
        {"fire", GoalKind::Fire}, {"reload", GoalKind::Reload}, {"swap", GoalKind::Swap},
        {"kill", GoalKind::Kill}, {"punch", GoalKind::Punch}, {"grab", GoalKind::Grab},
        {"throw", GoalKind::Throw}, {"pickup", GoalKind::Pickup},
    };

    for (const auto& t : table)
        if (n == t.name) {
            out = t.kind;
            return true;
        }

    return false;
}

}

bool TutorialScript::parse(const std::string& text, const std::string& name, std::string& error) {
    LineReader reader(text);
    std::vector<std::string> w;
    path = name;
    steps.clear();

    auto fail = [&](const std::string& why) {
        error = name + ":" + std::to_string(reader.line()) + ": " + why;
        return false;
    };

    if (!reader.next(w) || w[0] != "AETUT" || w.size() < 2 || w[1] != "1")
        return fail("cabecera invalida (se espera 'AETUT 1')");

    while (reader.next(w)) {
        const std::string& cmd = w[0];

        if (cmd == "step") {
            TutorialStep s;
            s.id = w.size() > 1 ? w[1] : "paso" + std::to_string(steps.size() + 1);
            steps.push_back(s);
            continue;
        }

        if (steps.empty())
            return fail("'" + cmd + "' antes del primer 'step'");

        TutorialStep& s = steps.back();

        if (cmd == "title") {
            s.title = rest(w, 1);
        } else if (cmd == "text") {
            s.lines.push_back(rest(w, 1));
        } else if (cmd == "highlight") {
            if (w.size() < 2 || !actionByName(w[1], s.highlight))
                return fail("highlight move|look|fire|jump|dash|slide|swap|reload");
        } else if (cmd == "goal") {
            if (w.size() < 2 || !goalByName(w[1], s.goal))
                return fail("goal desconocida");

            s.amount = toFloat(w, 2, 1.0f);

            if (w.size() > 2 && w[2] == "all")
                s.killAll = true;
        } else if (cmd == "spawn") {
            if (w.size() < 5)
                return fail("spawn tipo x y z");

            s.spawns.push_back({w[1], {toFloat(w, 2), toFloat(w, 3), toFloat(w, 4)}});
        } else if (cmd == "enemy") {
            s.enemy = w.size() > 1 ? w[1] : "";
        } else if (cmd == "weapon") {
            s.weapon = w.size() > 1 ? w[1] : "";
        } else if (cmd == "heal") {
            s.heal = true;
        } else if (cmd == "refill") {
            s.refill = true;
        } else if (cmd == "ammo") {
            if (w.size() < 2 || w[1] != "empty")
                return fail("ammo empty");

            s.ammoEmpty = true;
        } else if (cmd == "keep") {
            s.keep = true;
        } else if (cmd == "banner") {
            s.banner = rest(w, 1);
        } else {
            return fail("orden desconocida: " + cmd);
        }
    }

    if (steps.empty())
        return fail("el tutorial no tiene pasos");

    for (TutorialStep& s : steps)
        if (s.goal == GoalKind::Kill && s.killAll)
            s.amount = static_cast<float>(s.spawns.size());

    return true;
}

}
