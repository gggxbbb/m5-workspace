import asyncio
import struct
from dataclasses import dataclass

import numpy as np
from bleak import BleakClient, BleakScanner

from motion import FRAME


SERVICE = "193e0001-ed34-476a-b2b8-a6c877df1749"
INFO = "193e0002-ed34-476a-b2b8-a6c877df1749"
PAGE = "193e0003-ed34-476a-b2b8-a6c877df1749"
META = struct.Struct("<4B2I3i2f")
HEADER = struct.Struct("<II")


@dataclass(frozen=True)
class Record:
    version: int
    active: int
    truncated: int
    reserved: int
    id: int
    count: int
    ready_us: int
    release_us: int
    limit_us: int
    distance: float
    best: float


async def discover(timeout=8):
    return await BleakScanner.find_device_by_filter(
        lambda device, adv: SERVICE in adv.service_uuids, timeout=timeout, service_uuids=[SERVICE])


async def records(client):
    data = await client.read_gatt_char(INFO, use_cached=False)
    if not len(data) or len(data) % META.size:
        raise ValueError("设备记录目录长度异常")
    entries = [Record(*fields) for fields in META.iter_unpack(data)]
    if any(r.version != 1 or r.count > 65536 for r in entries):
        raise ValueError("设备记录格式不兼容")
    return entries


async def page(client, record_id, offset):
    request = HEADER.pack(record_id, offset)
    await client.write_gatt_char(PAGE, request, response=True)
    reply = await client.read_gatt_char(PAGE, use_cached=False)
    if reply[:HEADER.size] != request or (len(reply) - HEADER.size) % FRAME.itemsize:
        raise ValueError("设备返回的数据页与请求不符")
    return np.frombuffer(reply, dtype=FRAME, offset=HEADER.size).copy()


async def download(client, record):
    parts, count = [], 0
    while count < record.count:
        part = await page(client, record.id, count)
        if not len(part):
            return None  # 该记录在传输期间已被设备上的新记录替换。
        parts.append(part)
        count += len(part)
    frames = np.concatenate(parts)
    if count != record.count or np.any(np.diff(frames["us"].astype(np.int64)) <= 0):
        raise ValueError("记录的采样数量或时间顺序异常")
    return frames


async def monitor(emit, stopping, saved_ids):
    emit("state", "正在搜索 StickS3")
    device = await discover()
    if device is None:
        raise ConnectionError("未发现 StickS3，请确认设备已开机")
    if stopping.is_set():
        return
    async with BleakClient(device, winrt={"use_cached_services": False}) as client:
        emit("state", f"已连接  ·  {device.name or device.address}")
        while not stopping.is_set():
            entries = await records(client)
            live = await page(client, 0, 0)
            emit("live", (bool(entries[-1].active), live))
            for entry in entries:
                if not entry.id or entry.id in saved_ids:
                    continue
                emit("state", f"正在读取 {entry.count} 个采样")
                frames = await download(client, entry)
                if frames is None:
                    emit("state", "记录已被新动作替换，正在读取设备目录")
                    continue
                emit("capture", (device.address, entry, frames))
                saved_ids.add(entry.id)
                emit("state", f"已连接  ·  {device.name or device.address}")
            await asyncio.sleep(.16)
