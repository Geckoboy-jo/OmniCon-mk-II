#pragma once

#include <cstdint>

struct gamecube_input_t {
  bool cross;    // JOYPAD_B (0)
  bool circle;   // JOYPAD_A (8)
  bool square;   // JOYPAD_Y (1)
  bool triangle; // JOYPAD_X (9)
  bool start;
  bool select;
  bool up;
  bool down;
  bool left;
  bool right;
  bool l1;
  bool r1;
  bool l2;
  bool r2;
  bool l3;
  bool r3;
  int16_t leftX;
  int16_t leftY;
  int16_t rightX;
  int16_t rightY;
  int16_t leftTrigger;
  int16_t rightTrigger;
};
