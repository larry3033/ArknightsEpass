"""
MJPEG 容器打包 / 校验。

容器格式（小端，与固件 main/video/mjpeg_source_sd.c 一致）:
    offset 0 : u32 frame_count        (1..65535)
    每帧     : u32 frame_len + JPEG 数据

固件硬性要求（打包时校验）:
    - 帧数 1..65535
    - 单帧长度 <= 65536 字节
    - 每帧 baseline JPEG，尺寸 <= 640x480

本模块逻辑源自 scripts/mp42mjpeg.py，扩展了板载兼容性校验，
可供 GUI 与命令行两用。
"""
import os
import struct
import sys
from typing import Optional

try:
    sys.stdout.reconfigure(encoding='utf-8', errors='replace')
except Exception:
    pass

# 固件约束（对应 mjpeg_source_sd.c / mjpeg_player.c）
MAX_FRAME_BYTES = 64 * 1024        # 单帧上限 64KB
MAX_FRAME_COUNT = 65535            # 帧数上限
MAX_WIDTH = 640                    # 解码器尺寸上限
MAX_HEIGHT = 480


class PackError(Exception):
    """打包失败（含板载兼容性校验失败）。"""


def jpeg_dims(data: bytes):
    """解析 JPEG 实际尺寸 (width, height)；非法 JPEG 返回 None。

    注意：SOF0 段字节序是 height 在前、width 在后
    (FF C0 len precision height[2] width[2])，勿搞反。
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


def pack_frames(frames_dir: str, output_path: str, strict: bool = True,
                check_dims: bool = True) -> dict:
    """
    把目录内 .jpg 帧打包成 MJPEG 容器。

    strict=True 时执行板载兼容性校验（帧数/单帧大小/JPEG 尺寸），
    任一超限即抛 PackError 并删除已写出的不完整文件。
    返回统计 dict: {frames, data_bytes, total_bytes, dims, errors}
    """
    files = sorted(f for f in os.listdir(frames_dir) if f.lower().endswith('.jpg'))
    if not files:
        raise PackError(f"没有找到 .jpg 帧文件: {frames_dir}")
    if len(files) > MAX_FRAME_COUNT:
        raise PackError(f"帧数 {len(files)} 超过固件上限 {MAX_FRAME_COUNT}")

    stats = {'frames': len(files), 'data_bytes': 0, 'total_bytes': 0,
             'dims': set(), 'errors': []}
    tmp_path = output_path + '.tmp'
    try:
        with open(tmp_path, 'wb') as out:
            out.write(struct.pack('<I', len(files)))
            for fname in files:
                fpath = os.path.join(frames_dir, fname)
                with open(fpath, 'rb') as f:
                    data = f.read()
                flen = len(data)
                if strict and flen > MAX_FRAME_BYTES:
                    stats['errors'].append(
                        f"{fname}: 单帧 {flen} 字节 > {MAX_FRAME_BYTES}（质量过高，请降低 q:v）")
                if strict and check_dims:
                    d = jpeg_dims(data)
                    if d:
                        stats['dims'].add(d)
                        if d[0] > MAX_WIDTH or d[1] > MAX_HEIGHT:
                            stats['errors'].append(
                                f"{fname}: 尺寸 {d} 超过解码上限 {MAX_WIDTH}x{MAX_HEIGHT}")
                    else:
                        stats['errors'].append(f"{fname}: 无法解析 JPEG 尺寸（非 baseline？）")
                out.write(struct.pack('<I', flen))
                out.write(data)
                stats['data_bytes'] += flen
            stats['total_bytes'] = out.tell()

        if strict and stats['errors']:
            os.remove(tmp_path)
            raise PackError("板载兼容性校验失败：\n  " + "\n  ".join(stats['errors']))
        os.replace(tmp_path, output_path)
    except PackError:
        raise
    except OSError as e:
        raise PackError(f"写入失败: {e}") from e
    finally:
        if os.path.exists(tmp_path):
            try:
                os.remove(tmp_path)
            except OSError:
                pass
    return stats


def frames_from_video(video_path: str, output_path: str,
                      start: Optional[float] = None, duration: Optional[float] = None,
                      fps: float = 24.0, q: int = 7,
                      crop: Optional[tuple] = None, fit: bool = True,
                      work_dir: Optional[str] = None) -> dict:
    """
    视频 -> MJPEG 一站式（ffmpeg 抽帧 + 打包）。

    crop=(w,h,x,y) 时按框选区域处理；fit=True 且无 crop 时等比缩放居中裁切到 142x428。
    work_dir 指定临时抽帧目录（不指定则用系统临时目录并自动清理）。
    返回 pack_frames 的统计 dict。
    """
    from . import ffmpeg_tool
    import tempfile
    import shutil

    own_dir = work_dir is None
    tmp = work_dir or tempfile.mkdtemp(prefix='epass_frames_')
    try:
        ffmpeg_tool.extract_frames(
            video_path, tmp, start=start, duration=duration,
            fps=fps, q=q, crop=crop, fit=fit)
        stats = pack_frames(tmp, output_path, strict=True)
        return stats
    finally:
        if own_dir and os.path.isdir(tmp):
            shutil.rmtree(tmp, ignore_errors=True)


if __name__ == '__main__':
    import argparse
    ap = argparse.ArgumentParser(description='打包 JPEG 目录为 MJPEG 容器')
    ap.add_argument('frames_dir')
    ap.add_argument('output')
    ap.add_argument('--no-check', action='store_true', help='跳过板载兼容性校验')
    args = ap.parse_args()
    try:
        s = pack_frames(args.frames_dir, args.output, strict=not args.no_check)
        print(f"OK: {s['frames']} 帧, 数据 {s['data_bytes']:,} B, "
              f"总计 {s['total_bytes']:,} B -> {args.output}")
    except PackError as e:
        print(f"ERROR: {e}")
        sys.exit(1)
