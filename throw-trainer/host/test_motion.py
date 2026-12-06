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

    def test_throw_axes_with_different_grips(self):
        aligned = navigate(self.frames, 750000)
        # 等价的两种握姿。一种的设备 X 轴竖直，两种的水平指向也不同。
        for mount in (Rotation.from_euler("zyx", [65, 90, 0], degrees=True),
                      Rotation.from_euler("xyz", [-31, 42, 123], degrees=True)):
            tilted = self.frames.copy()
            for offset in (0, 3):
                cols = slice(offset, offset + 3)
                tilted["raw"][:, cols] = np.rint(mount.inv().apply(self.frames["raw"][:, cols])).astype("<i2")
            nav = navigate(tilted, 750000)
            self.assertTrue(nav.has_heading)
            np.testing.assert_allclose(nav.position, aligned.position, atol=.002)
            np.testing.assert_allclose(nav.velocity, aligned.velocity, atol=.005)
            np.testing.assert_allclose(nav.acceleration[-1], [4.5, 0, 0], atol=.02)
            np.testing.assert_allclose(nav.angular_rate[-1], [0, np.rad2deg(.75), 0], atol=.12)
            # 导出的四元数也把设备读数转到同一个投掷坐标系。
            pose = Rotation.from_quat(nav.quaternion[-1])
            projected = pose.apply(tilted["raw"][tilted["us"] == 750000, 3:][0] * SCALE[3:])
            np.testing.assert_allclose(projected, nav.angular_rate[-1], atol=.001)

    def test_heading_unobservable_on_vertical_release_or_clipping(self):
        vertical = self.frames.copy()
        vertical["raw"][:] = 0
        t = np.maximum(vertical["us"] * 1e-6, 0)
        vertical["raw"][:, 2] = np.rint((1 + t) / SCALE[2])
        nav = navigate(vertical, 750000)
        self.assertFalse(nav.has_heading)
        np.testing.assert_allclose(nav.velocity[-1, 2], .5 * 9.80665 * .75**2, atol=.002)
        np.testing.assert_allclose(nav.horizontal_speed, 0, atol=1e-10)
        self.assertTrue(np.isnan(nav.quaternion).all())
        self.frames["raw"][self.frames["us"] == 410000, 0] = -32768
        clipped = navigate(self.frames, 750000)
        self.assertFalse(clipped.has_heading)
        self.assertTrue(np.isnan(clipped.acceleration[:, :2]).all())
        self.assertGreater(clipped.horizontal_speed[-1], .4)


if __name__ == "__main__":
    unittest.main()
