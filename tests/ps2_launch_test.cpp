#include "../source/PS2Launch.hpp"

#include <cassert>
#include <string>
#include <vector>

int main() {
  const std::string game = "game with spaces and 'quotes'.iso";
  const auto snap = ps2LaunchArguments("/snap/bin/pcsx2-emulator", game,
                                       "unix:/mnt/wslg/PulseServer");
  assert(snap.size() == 9);
  assert(snap[0] == "snap");
  assert(snap[1] == "run" && snap[2] == "--shell");
  assert(snap[3] == "pcsx2-emulator" && snap[4] == "-c");
  assert(snap[5].find("env \"PULSE_SERVER=$1\"") != std::string::npos);
  assert(snap[5].find("-fullscreen \"$2\"") != std::string::npos);
  assert(snap[5].find("\"$2\"") != std::string::npos);
  assert(snap[7] == "unix:/mnt/wslg/PulseServer");
  assert(snap[8] == game);

  const std::vector<std::string> native = {"/usr/bin/pcsx2", "-fullscreen",
                                           game};
  assert(ps2LaunchArguments("/usr/bin/pcsx2", game,
                            "unix:/mnt/wslg/PulseServer") == native);
  const std::vector<std::string> regularSnap = {"/snap/bin/pcsx2-emulator",
                                                "-fullscreen", game};
  assert(ps2LaunchArguments("/snap/bin/pcsx2-emulator", game, "") ==
         regularSnap);
}
