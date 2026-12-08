#define main omnicon_main
#include "../source/main.cpp"
#undef main

#include <cassert>

int main() {
  const auto links = extractPageFileLinks(
      "https://touchhle.org/app-archive/",
      "<a href=\"apps/Example/Game_v1.1.ipa\">Download</a>"
      "<a href=\"apps/Example/icon.png\">Cover</a>"
      "<a href=\"apps/Example/Game_v1.1.ipa\">Duplicate</a>");
  assert(links.size() == 1);
  assert(links[0] ==
         "https://touchhle.org/app-archive/apps/Example/Game_v1.1.ipa");
}
