#pragma once

#include <string>
#include <vector>

inline std::vector<std::string>
ps2LaunchArguments(const std::string &binary, const std::string &path,
                   const std::string &pulseServer) {
  if (binary == "/snap/bin/pcsx2-emulator" &&
      pulseServer == "unix:/mnt/wslg/PulseServer") {
    return {"snap",
            "run",
            "--shell",
            "pcsx2-emulator",
            "-c",
            "exec \"$SNAP/snap/command-chain/gpu-2404-wrapper\" "
            "\"$SNAP/snap/command-chain/desktop-launch\" "
            "\"$SNAP/snap/command-chain/desktop-launch-pcsx2\" "
            "env \"PULSE_SERVER=$1\" \"$SNAP/usr/bin/pcsx2-qt\" "
            "-fullscreen \"$2\"",
            "omnicon-pcsx2",
            pulseServer,
            path};
  }
  return {binary, "-fullscreen", path};
}
