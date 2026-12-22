"""Exercise the actual C++ configuration generators without a compositor or input device."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent / "shim"))
import hyprland
import tokens
import wayfire


class GestureTest(unittest.TestCase):
    def configs(self, **settings):
        t = tokens.tokens("standard")
        t["input.user"] = settings
        return [render(t)[0] for render in (wayfire.render, hyprland.render, hyprland.render_lua)]

    def test_defaults(self):
        wf, conf, lua = self.configs()
        self.assertIn("toggle = <super> KEY_W | swipe up 3", wf)
        self.assertIn("[scale]\ninclude_minimized = true\ntoggle = <super> KEY_W", wf)      # Super+W shows the minimised windows too
        self.assertIn("pinch in 3", wf)
        self.assertIn("binding_gesture_pinchout = pinch out 3", wf)
        self.assertIn("binding_gesture_down = swipe down 3", wf)
        for text in (conf, lua):
            gestures = [line for line in text.splitlines() if "gesture" in line]
            for direction, action in [("horizontal", "workspace"), ("up", "ui:overview"), ("down", "ui:desktop"),
                                      ("pinchin", "ui:grid"), ("pinchout", "ui:launcher")]:
                self.assertTrue(any(direction in line and action in line for line in gestures))

    def test_remap(self):
        wf, conf, lua = self.configs(gestureFingers=4, gestureUp="grid", gestureDown="off",
                                    gesturePinchIn="control", gesturePinchOut="overview")
        self.assertIn("KEY_G | swipe up 4", wf)
        self.assertIn("KEY_W | pinch out 4", wf)
        self.assertIn("binding_gesture_pinchin = pinch in 4", wf)
        self.assertNotIn("swipe down", wf)
        for text in (conf, lua):
            lines = [line for line in text.splitlines() if "gesture" in line]
            self.assertEqual(len(lines), 4)
            self.assertTrue(all("4" in line and "down" not in line for line in lines))
            self.assertTrue(any("pinchin" in line and "ui:control" in line for line in lines))

    def test_off_and_invalid(self):
        for text in self.configs(gestures="off"):
            self.assertNotRegex(text, r"(?m)^(hl\.gesture|gesture =|binding_gesture)|vswipe|pinch in|swipe up")
        self.assertEqual(self.configs(gestureUp="unknown"), self.configs())


if __name__ == "__main__":
    unittest.main()
