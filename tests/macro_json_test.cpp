#include "Macro.hpp"

#include <cassert>

int main() {
  Macro original;
  original.name = "Quoted \"macro\"";
  original.enabled = false;
  original.loop = true;
  original.loopDelayMs = 125;
  MacroAction action;
  action.type = MacroAction::Type::TypeText;
  action.text = "Line 1\nLine 2";
  original.actions.push_back(action);

  Macro parsed;
  assert(macroFromJson(macroToJson(original), parsed));
  assert(parsed.name == original.name && parsed.enabled == original.enabled);
  assert(parsed.loop && parsed.loopDelayMs == 125);
  assert(parsed.actions.size() == 1 && parsed.actions[0].text == action.text);
  assert(macroFromJson(R"({"name":"\ud83c\udfae"})", parsed));
  assert(parsed.name == "\xf0\x9f\x8e\xae");
  assert(!macroFromJson(R"({"name":)", parsed));
}
