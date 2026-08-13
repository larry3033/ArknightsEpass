"""
MJPEG 容器解析 / 完整性校验（结构化返回，供预览与打包后校验复用）。

逻辑源自 scripts/inspect_mjpeg.py，扩展为返回 dict 而非打印。
"""
import os
import struct
import sys
from typing import Optional, Iterator, Tuple

from .mjpeg_packer import MAX_FRAME_BYTES, MAX_FRAME_COUNT, MAX_WIDTH, MAX_HEIGHT

try:
    sys.stdout.reconfigure(encoding='utf-8', errors='replace')
except Exception:
    pass


def jpeg_dims(data: bytes):
    """解析 JPEG 实际尺寸 (width, height)；非法 JPEG 返回 None。

    SOF0 段字节序为 height 在前、width 在后，勿与 (w,h) 搞反。
    """
    i = 2
    while i < len(data) - 1:
        if data[i] != 0xFF:
            i += 1
            continue
        marker = data[i + 1]
        if marker == 0xD8 or 0xD0 <= marker <= 0xD7:
            i += 2
            continue
        if 0x01 < marker < 0xD0:
            seg_len = struct.unpack('>H', data[i + 2:i + 4])[0]
            if marker in (0xC0, 0xC1, 0xC2):
                height, width = struct.unpack('>HH', data[i + 5:i + 9])
                return width, height
            i += 2 + seg_len
            continue
        i += 1
    return None


def iter_frames(path: str) -> Iterator[Tuple[int, int, int]]:
    """
    逐帧遍历容器。yield (index, offset, frame_len)，偏移指向帧数据起点。
    容器不完整时抛 ValueError。
    """
    size = os.path.getsize(path)
    if size < 4:
        raise ValueError('文件过小，不是有效 MJPEG 容器')
    with open(path, 'rb') as f:
        fc = struct.unpack('<I', f.read(4))[0]
        if fc == 0 or fc > MAX_FRAME_COUNT:
            raise ValueError(f'帧数异常: {fc}')
        for i in range(fc):
            head = f.read(4)
            if len(head) < 4:
                raise ValueError(f'在第 {i} 帧截断（文件头不足）')
            flen = struct.unpack('<I', head)[0]
            off = f.tell()
            # 跳过帧数据
            chunk = flen
            while chunk > 0:
                skip = min(chunk, 1 << 20)
                if not f.read(skip):
                    raise ValueError(f'帧 {i} (len {flen}) 超出文件末尾')
                chunk -= skip
            yield i, off, flen


def inspect(path: str) -> dict:
    """返回容器完整信息。"""
    result = {'path': path, 'size': os.path.getsize(path),
              'frame_count': 0, 'dims': set(), 'max_frame_len': 0,
              'min_frame_len': 0, 'intact': True, 'errors': []}
    try:
        with open(path, 'rb') as f:
            fc = struct.unpack('<I', f.read(4))[0]
        result['frame_count'] = fc
        frame_lens = []
        for _i, _off, flen in iter_frames(path):
            frame_lens.append(flen)
        result['min_frame_len'] = min(frame_lens) if frame_lens else 0
        result['max_frame_len'] = max(frame_lens) if frame_lens else 0
        with open(path, 'rb') as f:
            f.read(4)
            for i, off, flen in iter_frames(path):
                f.seek(off)
                data = f.read(min(flen, 64 * 1024))
                d = jpeg_dims(data)
                if d:
                    result['dims'].add(d)
                else:
                    result['errors'].append(f'帧 {i}: 无法解析 JPEG 尺寸')
    except (ValueError, OSError) as e:
        result['intact'] = False
        result['errors'].append(str(e))
    result['dims'] = sorted(result['dims'])
    return result


def check_compat(path: str) -> dict:
    """
    按固件要求校验板载兼容性，返回 {ok, problems[], info}。
    - 帧数 1..65535
    - 单帧 <= 64KB
    - 尺寸 <= 640x480 且全帧一致
    """
    r = inspect(path)
    problems = []
    if not r['intact']:
        problems.append('容器不完整: ' + '; '.join(r['errors']))
    if not (1 <= r['frame_count'] <= MAX_FRAME_COUNT):
        problems.append(f'帧数 {r["frame_count"]} 超出 1..{MAX_FRAME_COUNT}')
    if r['max_frame_len'] > MAX_FRAME_BYTES:
        problems.append(f'单帧最大 {r["max_frame_len"]} 字节 > {MAX_FRAME_BYTES}')
    dims = r['dims']
    if len(dims) > 1:
        problems.append(f'帧尺寸不一致: {dims}')
    if len(dims) == 1:
        w, h = dims[0]
        if w > MAX_WIDTH or h > MAX_HEIGHT:
            problems.append(f'尺寸 {dims[0]} 超过解码上限 {MAX_WIDTH}x{MAX_HEIGHT}')
    return {'ok': not problems, 'problems': problems,
            'info': f"{r['frame_count']} 帧, 尺寸 {dims}, "
                    f"单帧最大 {r['max_frame_len']:,} B, {r['size']:,} B 总计"}


if __name__ == '__main__':
    import argparse
    ap = argparse.ArgumentParser(description='检查 MJPEG 容器完整性/板载兼容性')
    ap.add_argument('path', nargs='+')
    args = ap.parse_args()
    for p in args.path:
        if not os.path.isfile(p):
            print(f'{p}: 不存在')
            continue
        r = inspect(p)
        print(f"{p}: {r['size']} B, {r['frame_count']} 帧, "
              f"尺寸 {r['dims']}, max_flen={r['max_frame_len']}, "
              f"intact={r['intact']}")
        c = check_compat(p)
        print(f"  板载兼容: {'OK' if c['ok'] else 'FAIL'}  {c['info']}")
        for pr in c['problems']:
            print(f"    - {pr}")
