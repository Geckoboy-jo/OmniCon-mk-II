import ctypes
import io
import unittest
from types import SimpleNamespace
from unittest import mock

import xinput_server


class NintendoHidTests(unittest.TestCase):
    def test_controller_state_uses_positional_buttons_and_xinput_axes(self):
        names = [
            "A", "B", "X", "Y", "BACK", "START", "LEFTSTICK", "RIGHTSTICK",
            "LEFTSHOULDER", "RIGHTSHOULDER", "DPAD_UP", "DPAD_DOWN",
            "DPAD_LEFT", "DPAD_RIGHT",
        ]
        pygame = SimpleNamespace(**{
            **{"CONTROLLER_BUTTON_" + name: i for i, name in enumerate(names)},
            **{"CONTROLLER_AXIS_" + name: i for i, name in enumerate(
                ["LEFTX", "LEFTY", "RIGHTX", "RIGHTY", "TRIGGERLEFT", "TRIGGERRIGHT"])},
        })
        pad = mock.Mock()
        pad.get_button.side_effect = lambda button: button in (0, 5, 10)
        values = [-32768, -32768, 123, 32767, 0, 32767]
        pad.get_axis.side_effect = lambda axis: values[axis]

        self.assertEqual(xinput_server._nintendo_state(pygame, pad),
                         (0x1011, -32768, 32767, 123, -32767, 0, 255))

    def test_disconnect_sends_neutral_and_allows_slot_reuse(self):
        manager = xinput_server.NintendoHid.__new__(xinput_server.NintendoHid)
        manager.pygame = mock.Mock()
        manager.controller = mock.Mock()
        pad = mock.Mock()
        pad.attached.return_value = False
        manager.devices = {123: {"pad": pad, "idx": 4, "prev": (0x1000,)}}
        output = SimpleNamespace(buffer=io.BytesIO())
        with mock.patch.object(xinput_server.sys, "stdout", output):
            manager.poll()
        self.assertEqual(xinput_server.PACKET_FMT.unpack(output.buffer.getvalue()),
                         (4, 0, 0, 0, 0, 0, 0, 0))
        self.assertEqual(manager.devices, {})
        pad.quit.assert_called_once()

    def test_scan_only_opens_nintendo_hid_not_directinput(self):
        manager = xinput_server.NintendoHid.__new__(xinput_server.NintendoHid)
        manager.pygame = mock.Mock()
        manager.controller = mock.Mock()
        manager.devices = {}
        manager.missing_reported = False
        direct = mock.Mock()
        direct.get_guid.return_value = "0300d71f7e0500000920000000000000"
        direct.get_instance_id.return_value = 10
        hid = mock.Mock()
        hid.get_guid.return_value = "030056fb7e0500000920000000026803"
        hid.get_instance_id.return_value = 11
        manager.pygame.joystick.get_count.return_value = 2
        manager.pygame.joystick.Joystick.side_effect = [direct, hid]
        caps = SimpleNamespace(wMid=0x057E, wPid=0x2009)

        manager.scan([{"idx": 4, "caps": caps}])

        manager.controller.Controller.assert_called_once_with(1)
        self.assertEqual(manager.devices[11]["idx"], 4)

    def test_nintendo_winmm_is_skipped_but_other_controller_is_polled(self):
        winmm = mock.Mock()
        winmm.joyGetNumDevs.return_value = 2

        def caps(jid, ptr, size):
            c = ptr._obj
            c.wMid, c.wPid = [(0x057E, 0x2009), (0x20D6, 0xA716)][jid]
            return 0

        def read(jid, ptr):
            self.assertEqual(jid, 1)
            ptr._obj.dwPOV = xinput_server.POV_CENTERED
            return 0

        winmm.joyGetDevCapsA.side_effect = caps
        winmm.joyGetPosEx.side_effect = read
        hid = mock.Mock()
        output = SimpleNamespace(buffer=io.BytesIO())
        with mock.patch.object(ctypes, "windll", SimpleNamespace(winmm=winmm), create=True), \
             mock.patch.object(xinput_server, "NintendoHid", return_value=hid), \
             mock.patch.object(xinput_server.sys, "stdout", output), \
             mock.patch.object(xinput_server.time, "sleep", side_effect=KeyboardInterrupt):
            with self.assertRaises(KeyboardInterrupt):
                xinput_server.run_bridge(None)
        hid.scan.assert_called_once()
        hid.poll.assert_called_once()
        self.assertEqual(xinput_server.PACKET_FMT.unpack(output.buffer.getvalue())[0], 5)


class TimerResolutionTests(unittest.TestCase):
    def test_timer_is_requested_during_polling_and_released_on_error(self):
        winmm = mock.Mock()
        winmm.timeBeginPeriod.return_value = 0
        winmm.timeEndPeriod.return_value = 0

        def run_bridge(xi):
            winmm.timeBeginPeriod.assert_called_once_with(1)
            winmm.timeEndPeriod.assert_not_called()
            raise RuntimeError("poll failed")

        with mock.patch.object(ctypes, "windll", SimpleNamespace(winmm=winmm), create=True), \
             mock.patch.object(xinput_server, "_load_xinput", return_value=None), \
             mock.patch.object(xinput_server, "run_bridge", side_effect=run_bridge):
            with self.assertRaisesRegex(RuntimeError, "poll failed"):
                xinput_server.main()

        winmm.timeEndPeriod.assert_called_once_with(1)

    def test_failed_timer_request_is_reported_and_not_released(self):
        winmm = mock.Mock()
        winmm.timeBeginPeriod.return_value = 97
        stderr = mock.Mock()

        with mock.patch.object(ctypes, "windll", SimpleNamespace(winmm=winmm), create=True), \
             mock.patch.object(xinput_server, "_load_xinput", return_value=None), \
             mock.patch.object(xinput_server, "run_bridge") as run_bridge, \
             mock.patch.object(xinput_server.sys, "stderr", stderr):
            xinput_server.main()

        run_bridge.assert_called_once_with(None)
        winmm.timeEndPeriod.assert_not_called()
        self.assertIn("Could not request 1 ms timer resolution: 97",
                      "".join(call.args[0] for call in stderr.write.call_args_list))


if __name__ == "__main__":
    unittest.main()
