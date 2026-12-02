#!/usr/bin/env python3
"""A gamepad's sticks through the package's default bindings (chimera#720).

  check-pad-sticks.py <waterbox dir>   exit 1 when a stick pushed one way
                                       reaches the core as the other way

This core declares its sticks with up and right positive (waterbox.config),
and every movie made for it holds them so. Chimera hands a core a gamepad's
sticks as SDL reads them, a y axis negative upwards (source/ui/viewmodel/
src/gamepads.cpp), -32768..32767 made -10000..10000; a binding takes off its
dead zone, multiplies by its Mult and scales to the control's range around
its rest value (bindings.cpp, analogValue), and that is what a movie records.
This does the same for each stick of the first pad pushed all the way up,
down, left and right, and checks the value lands on the declared side.
SPDX-License-Identifier: MIT
"""
import json
import os
import sys

PUSH = {"up": ("Y", -32768, +1), "down": ("Y", 32767, -1), "left": ("X", -32768, -1), "right": ("X", 32767, +1)}


def conv(v):
    return int(v / (32768 / 10000.0))


def analog(bind, host, lo, hi, neutral):
    value = host / 10000.0
    dz = bind.get("Deadzone", 0.0)
    if value < -dz:
        value += dz
    elif value < dz:
        value = 0.0
    else:
        value -= dz
    if dz < 1.0:
        value /= 1.0 - dz
    value *= bind.get("Mult", 1.0)
    value *= max(neutral - lo, hi - neutral)
    value += neutral
    return int(max(min(lo, hi), min(max(lo, hi), round(value))))


def main():
    here = sys.argv[1]
    cfg = json.load(open(os.path.join(here, "waterbox.config")))
    binds = json.load(open(os.path.join(here, "default_keybinds.json")))["AllTrollersAnalog"]
    axes = {a["name"]: a for a in cfg["input"]["axes"]}
    checked, bad = [], []
    for controller, controls in binds.items():
        for name, b in controls.items():
            value = b.get("Value", "")
            for stick in ("LeftThumb", "RightThumb"):
                for letter in ("X", "Y"):
                    if value != "X1 %s%s Axis" % (stick, letter) or name not in axes:
                        continue
                    a = axes[name]
                    for direction, (l, sdl, sign) in PUSH.items():
                        if l != letter:
                            continue
                        got = analog(b, conv(sdl), a["min"], a["max"], a["neutral"])
                        checked.append("%s %s %+d" % (name, direction, got))
                        if (got - a["neutral"]) * sign <= 0:
                            bad.append("%s pushed %s records %d, which the core takes as the other way" % (name, direction, got))
    if not checked:
        print("no stick is bound to a gamepad's stick")
        return 1
    print("; ".join(bad) if bad else "every stick pushed up, down, left and right records that way: " + ", ".join(checked))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
