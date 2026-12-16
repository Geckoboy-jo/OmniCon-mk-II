#pragma once

#include <string>
#include <vector>

inline std::vector<std::string>
ps3LaunchArguments(const std::string &binary, const std::string &path,
                   const std::string &pulseServer) {
  if (binary == "/snap/bin/rpcs3-emulator" &&
      pulseServer == "unix:/mnt/wslg/PulseServer") {
    return {"snap",
            "run",
            "--shell",
            "rpcs3-emulator",
            "-c",
            "export QT_QPA_PLATFORM=xcb; unset WAYLAND_DISPLAY; "
            "export PULSE_SERVER=\"$1\"; shift; "
            "unset LIBGL_ALWAYS_SOFTWARE MESA_GL_VERSION_OVERRIDE "
            "MESA_GLSL_VERSION_OVERRIDE MESA_LOADER_DRIVER_OVERRIDE "
            "GALLIUM_DRIVER; "
            "if [ \"${OMNICON_PS3_WSL_D3D12:-1}\" != 0 ] && "
            "[ -e /dev/dxg ] && [ -f /usr/lib/wsl/lib/libd3d12.so ]; then "
            "export GALLIUM_DRIVER=d3d12; "
            "export "
            "LD_LIBRARY_PATH=\"/usr/lib/wsl/"
            "lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}\"; "
            "fi; "
            "exec \"$SNAP/usr/bin/rpcs3\" \"$@\"",
            "omnicon-rpcs3",
            pulseServer,
            "--no-gui",
            "--fullscreen",
            path};
  }
  return {binary, "--no-gui", "--fullscreen", path};
}
