#include "ToysToLifeBridge.hpp"

#include <arpa/inet.h>
#include <cassert>
#include <cstdlib>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

int main() {
  const auto switchProfile =
      detectToysToLifeProfile(SystemType::NintendoSwitch, "game.nsp");
  const auto switch2Profile =
      detectToysToLifeProfile(SystemType::NintendoSwitch2, "game.nsp");

  assert(switchProfile.amiiboCapable);
  assert(switch2Profile.amiiboCapable);
  assert(!switch2Profile.requiresDevice());

  const auto unsupportedProfile =
      detectToysToLifeProfile(SystemType::PSP, "game.iso");
  assert(!unsupportedProfile.amiiboCapable);
  assert(!unsupportedProfile.any());

  const int server = socket(AF_INET, SOCK_STREAM, 0);
  assert(server >= 0);
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  address.sin_port = 0;
  assert(bind(server, reinterpret_cast<sockaddr *>(&address),
              sizeof(address)) == 0);
  assert(listen(server, 3) == 0);
  socklen_t addressLength = sizeof(address);
  assert(getsockname(server, reinterpret_cast<sockaddr *>(&address),
                     &addressLength) == 0);
  const std::string port = std::to_string(ntohs(address.sin_port));
  assert(setenv("OMNICON_TTL_PORT", port.c_str(), 1) == 0);

  std::vector<std::string> requests;
  std::thread bridge([&] {
    for (int i = 0; i < 3; ++i) {
      const int client = accept(server, nullptr, nullptr);
      assert(client >= 0);
      std::string request;
      char ch;
      while (read(client, &ch, 1) == 1 && ch != '\n')
        request += ch;
      requests.push_back(request);
      const std::string response =
          request.find("\"cmd\":\"stage\"") != std::string::npos
              ? "{\"ok\":true,\"dir\":\"/tmp/active/switch2\"}\n"
              : "{\"ok\":true}\n";
      assert(write(client, response.data(), response.size()) ==
             static_cast<ssize_t>(response.size()));
      close(client);
    }
  });

  ToysToLifeBridge::prepareForLaunch(SystemType::NintendoSwitch2, "game.nsp");
  bridge.join();
  close(server);

  assert(requests.size() == 3);
  assert(requests[1].find("\"system\":\"switch2\"") != std::string::npos);
  assert(requests[2].find("\"system\":\"switch2\"") != std::string::npos);
  const char *stagedDir = std::getenv("OMNICON_TTL_FIGURES_DIR");
  assert(stagedDir && std::string(stagedDir) == "/tmp/active/switch2");
}
