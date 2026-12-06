from dataclasses import dataclass

import numpy as np
from scipy.spatial.transform import Rotation


FRAME = np.dtype([("us", "<i4"), ("raw", "<i2", (6,)), ("fresh", "u1")])
SCALE = np.array([16.0] * 3 + [2000.0] * 3) / 32768
LIMIT = np.array([15.9] * 3 + [1985.0] * 3)
AXES = ("加速度 X", "加速度 Y", "加速度 Z", "转速 X", "转速 Y", "转速 Z")
# 两个真实端点之间最多允许 25 ms，较长的短缺口会在结果中注明。
MAX_GAP = 0.025
NOMINAL_STEP = 0.005
MIN_HEADING_SPEED = 0.20


@dataclass
class Navigation:
    t: np.ndarray
    position: np.ndarray
    velocity: np.ndarray
    quaternion: np.ndarray
    acceleration: np.ndarray
    angular_rate: np.ndarray
    horizontal_position: np.ndarray
    horizontal_speed: np.ndarray
    horizontal_acceleration: np.ndarray
    horizontal_angular_rate: np.ndarray
    has_heading: bool
    note: str


def signals(frames):
    values = frames["raw"].astype(float) * SCALE
    for i, bit in ((0, 1), (3, 2)):
        values[(frames["fresh"] & bit) == 0, i:i + 3] = np.nan
    return frames["us"] * 1e-6, values


def first_limit_us(frames, limit_us):
    if limit_us >= 0:
        return limit_us
    _, values = signals(frames)
    hits = np.flatnonzero((frames["us"] >= 0) & np.any(np.abs(values) >= LIMIT, axis=1))
    return int(frames["us"][hits[0]]) if len(hits) else -1


def diagnose(frames, release_us, limit_us):
    stamp = first_limit_us(frames, limit_us)
    if stamp < 0:
        return "这段记录的六轴读数均在判定阈值内。"
    marks = np.flatnonzero(frames["us"] == stamp)
    if not len(marks):
        return "设备记录了超限事件，原始采样已截断。"
    index = int(marks[0])
    _, values = signals(frames)
    touched = np.abs(values) >= LIMIT
    delta = (int(frames["us"][index]) - release_us) / 1000
    phase = f"松键{'前' if delta < 0 else '后'} {abs(delta):.0f} ms" if release_us >= 0 else "按住 A 期间"
    details = []
    for axis in np.flatnonzero(touched[index]):
        tail = values[index:, axis]
        tail = tail[np.isfinite(tail)]
        below = np.flatnonzero(np.abs(tail) < LIMIT[axis])
        run = int(below[0]) if len(below) else len(tail)
        unit = "g" if axis < 3 else "°/s"
        details.append(f"传感器{AXES[axis]} {values[index, axis]:+.2f} {unit}，连续 {run} 个读数触线")
    return f"{phase} · " + "；".join(details)


def reference(t, values, start, end):
    if end - start < .25:
        return None
    left, right = np.searchsorted(t, [start, end], side="left")
    t = t[left:right]
    values = values[left:right]
    means = []
    for offset in (0, 3):
        ok = (t >= start) & (t <= end) & np.isfinite(values[:, offset])
        times = t[ok]
        if len(times) < 2 or np.diff(np.r_[start, times, end]).max() > MAX_GAP:
            return None
        samples = values[ok, offset:offset + 3]
        mean = samples.mean(axis=0)
        if offset == 0:
            if abs(np.linalg.norm(mean) - 1) > .07 or np.linalg.norm(samples - mean, axis=1).max() > .06:
                return None
        elif np.linalg.norm(samples, axis=1).max() > 6:
            return None
        means.append(mean)
    return means


def navigate(frames, release_us, truncated=False, ready_us=-1):
    t, values = signals(frames)
    def empty(note):
        scalar, vector = np.empty(0), np.empty((0, 3))
        return Navigation(scalar, vector, vector, np.empty((0, 4)), vector, vector,
                          scalar, scalar, scalar, scalar, False, note)

    if not len(t) or release_us <= 0:
        return empty("缺少完整的按键区间")
    release = release_us * 1e-6
    grid = np.unique(np.r_[0., t[(t > 0) & (t < release)], release])
    usable = ~np.isin(grid, t[(frames["fresh"] & 0x80) != 0])
    interpolated = np.empty((len(grid), 6))
    short_gaps = []
    for offset in (0, 3):
        valid = np.isfinite(values[:, offset])
        times = t[valid]
        if len(times) < 2:
            return empty("有效采样不足")
        data = values[valid, offset:offset + 3]
        steps = np.diff(times)
        short_gaps.extend(times[1:][(steps > 2.5 * NOMINAL_STEP) & (steps <= MAX_GAP)])
        right = np.clip(np.searchsorted(times, grid), 1, len(times) - 1)
        left = right - 1
        fresh = (grid >= times[0]) & (grid <= times[-1]) & (times[right] - times[left] <= MAX_GAP)
        # 插值使用的两个端点都必须处于量程内。
        within = np.all(np.abs(data) < LIMIT[offset:offset + 3], axis=1)
        fresh &= (within[left] | (grid == times[right])) & (within[right] | (grid == times[left]))
        for i in range(3):
            interpolated[:, offset + i] = np.interp(grid, times, data[:, i])
        # 松键落在两次采样之间时，只用松键前的短时有效读数补足最后一段。
        last = np.searchsorted(times, release, side="right") - 1
        if last >= 0 and within[last] and release - times[last] <= .015:
            tail = grid > times[last]
            interpolated[tail, offset:offset + 3] = data[last]
            fresh[tail] = True
        usable &= fresh
    bad = np.flatnonzero(~usable)
    note = "已记录至松键"
    if len(bad):
        grid = grid[:bad[0]]
        note = "轨迹止于首个超限或缺失的采样区间"
    if truncated:
        note += " · 设备记录容量已满"
    if not len(grid):
        return empty(note)

    end = grid[-1]
    if any(0 <= stamp <= end for stamp in short_gaps):
        note += " · 短采样缺口已插值"
    base = reference(t, values, -.36, 0)
    anchor = 0
    still = np.zeros(len(grid), dtype=bool)
    calibration_end = min(end, ready_us * 1e-6) if ready_us >= 0 else end
    for start in np.arange(0, max(0., calibration_end - .32) + 1e-9, .04):
        if start + .32 > calibration_end:
            break
        rest = reference(t, values, start, start + .32)
        if rest is None:
            continue
        if base is None:
            base = rest
            anchor = np.searchsorted(grid, start + .16)
        left, right = np.searchsorted(grid, [start, start + .32])
        still[left:right] = True
    if base is None:
        return empty("连续有效区间缺少静止参考，已保留六轴原始读数")
    accel0, bias = base
    up = accel0 / np.linalg.norm(accel0)
    axis = np.array([1., 0., 0.]) if abs(up[0]) < .95 else np.array([0., 1., 0.])
    x = axis - up * np.dot(axis, up)
    x /= np.linalg.norm(x)
    orientation = Rotation.from_matrix(np.stack((x, np.cross(up, x), up)))
    v = np.zeros((len(grid), 3))
    q = np.empty((len(grid), 4))
    q[anchor] = orientation.as_quat()
    gravity = np.array([0., 0., np.linalg.norm(accel0)])
    gyro = np.deg2rad(interpolated[:, 3:] - bias)
    for step, stop in ((-1, -1), (1, len(grid))):
        attitude = orientation
        accel = (attitude.apply(interpolated[anchor, :3]) - gravity) * 9.80665
        for i in range(anchor + step, stop, step):
            prev = i - step
            dt = grid[i] - grid[prev]
            attitude = attitude * Rotation.from_rotvec((gyro[prev] + gyro[i]) * (.5 * dt))
            q[i] = attitude.as_quat()
            new_accel = (attitude.apply(interpolated[i, :3]) - gravity) * 9.80665
            v[i] = v[prev] + (accel + new_accel) * (.5 * dt)
            accel = new_accel
    # 在连续静止段施加零速约束。区间内按时间分配两个端点之间的积分误差。
    still[0] = True
    known = np.flatnonzero(still)
    for axis in range(3):
        v[:, axis] -= np.interp(grid, grid[known], v[known, axis])
    p = np.zeros_like(v)
    p[1:] = np.cumsum((v[:-1] + v[1:]) * (.5 * np.diff(grid)[:, None]), axis=0)
    if grid[anchor] > 2:
        note += f" · 首个静止参考在 {grid[anchor]:.1f} s，起手段可能漂移"
    attitudes = Rotation.from_quat(q)
    linear = (attitudes.apply(interpolated[:len(grid), :3]) - gravity) * 9.80665
    rate = attitudes.apply(interpolated[:len(grid), 3:] - bias)
    vectors = (p, v, linear, rate)
    horizontal = [np.linalg.norm(vec[:, :2], axis=1) for vec in vectors]
    release_valid = grid[-1] == release
    has_heading = release_valid and horizontal[1][-1] >= MIN_HEADING_SPEED
    if has_heading:
        # X 沿松键瞬间的水平速度，Y 指向投掷者左方，Z 始终向上。
        forward_x, forward_y = v[-1, :2] / horizontal[1][-1]
        to_throw = Rotation.from_matrix([[forward_x, forward_y, 0],
                                         [-forward_y, forward_x, 0], [0, 0, 1]])
        p, v, linear, rate = [to_throw.apply(vec) for vec in vectors]
        q = (to_throw * attitudes).as_quat()
    else:
        for vec in vectors:
            vec[:, :2] = np.nan
        q[:] = np.nan
        note += " · 松键前数据不完整，前方未知" if not release_valid else " · 松键水平速度过低，前方未知"
    return Navigation(grid, p, v, q, linear, rate, *horizontal, has_heading, note)
