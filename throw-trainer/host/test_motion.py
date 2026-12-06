import unittest

import numpy as np
from scipy.spatial.transform import Rotation

from motion import FRAME, SCALE, diagnose, navigate


class InertialNavigationTest(unittest.TestCase):
    def setUp(self):
        us = np.arange(-500000, 900001, 5000, dtype=np.int32)
        t = np.maximum(us * 1e-6, 0)
        # 绕 Y 轴匀角加速，同时沿起手坐标系的 X 轴做直线运动。
        rot = Rotation.from_rotvec(np.column_stack((0*t, .5*t*t, 0*t)))
        accel = rot.inv().apply(np.column_stack((6*t / 9.80665, 0*t, np.ones_like(t))))
        gyro = np.column_stack((0*t, np.rad2deg(t), 0*t))
        self.frames = np.empty(len(us), dtype=FRAME)
        self.frames["us"] = us
        self.frames["fresh"] = 3
        self.frames["raw"] = np.rint(np.column_stack((accel, gyro)) / SCALE).astype("<i2")

    def test_press_to_interpolated_release(self):
        release = .7525
        self.frames["raw"][self.frames["us"] == 755000, 4] = 32767
        nav = navigate(self.frames, 752500)
        np.testing.assert_allclose(nav.t[[0, -1]], [0, release], atol=1e-9)
        np.testing.assert_allclose(nav.position[-1], [release**3, 0, 0], atol=.001)
        np.testing.assert_allclose(nav.velocity[-1], [3*release**2, 0, 0], atol=.0015)
        angle = Rotation.from_quat(nav.quaternion[-1]).as_rotvec()
        np.testing.assert_allclose(angle, [0, .5*release**2, 0], atol=.0005)

    def test_first_invalid_interval(self):
        self.frames["raw"][self.frames["us"] == 410000, 0] = -32768
        self.frames["raw"][self.frames["us"] == 415000, 0] = -32768
        nav = navigate(self.frames, 750000)
        self.assertAlmostEqual(nav.t[-1], .405)
        text = diagnose(self.frames, 750000, 410000)
        self.assertIn("加速度 X", text)
        self.assertIn("前 340 ms", text)
        self.assertIn("连续 2", text)

    def test_sampling_gap_and_missing_reference(self):
        keep = (self.frames["us"] < 200000) | (self.frames["us"] > 230000)
        self.assertLess(navigate(self.frames[keep], 750000).t[-1], .20)
        self.frames["raw"][:, 3] = 1024
        self.assertEqual(len(navigate(self.frames, 750000).t), 0)

    def test_brief_gap_and_fifo_discontinuity(self):
        keep = (self.frames["us"] < 200000) | (self.frames["us"] >= 215000)
        nav = navigate(self.frames[keep], 750000)
        self.assertAlmostEqual(nav.t[-1], .75)
        self.assertIn("插值", nav.note)
        self.frames["fresh"][self.frames["us"] == 410000] |= 0x80
        self.assertAlmostEqual(navigate(self.frames, 750000).t[-1], .405)


if __name__ == "__main__":
    unittest.main()
