import 'dart:typed_data';

import 'package:image/image.dart' as img;

/// 屏幕尺寸（NV3007 142x428 竖条屏）。
const int kScreenW = 142;
const int kScreenH = 428;

/// friend.raw 固定字节数 = 142*428*2。
const int kRawSize = 121552;

/// 从文件字节解码图像（解码失败返回 null）。
img.Image? decodeImage(Uint8List bytes) => img.decodeImage(bytes);

/// 居中裁剪（cover）+ 缩放到 142x428。屏幕是竖条，会裁掉大量左右内容。
/// [mode] == true 时用 cover（保持比例居中裁剪），false 时直接拉伸。
img.Image fitScreen(img.Image src, {bool cover = true}) {
  if (cover) {
    final sAspect = src.width / src.height;
    final tAspect = kScreenW / kScreenH;
    int cropW = src.width;
    int cropH = src.height;
    if (sAspect > tAspect) {
      cropW = (src.height * tAspect).round();
      if (cropW > src.width) cropW = src.width;
    } else {
      cropH = (src.width / tAspect).round();
      if (cropH > src.height) cropH = src.height;
    }
    final x = ((src.width - cropW) / 2).round();
    final y = ((src.height - cropH) / 2).round();
    final cropped = img.copyCrop(src, x: x, y: y, width: cropW, height: cropH);
    return img.copyResize(cropped,
        width: kScreenW, height: kScreenH, interpolation: img.Interpolation.cubic);
  }
  return img.copyResize(src,
      width: kScreenW, height: kScreenH, interpolation: img.Interpolation.cubic);
}

/// 编码为 baseline JPEG（esp_new_jpeg 不支持 progressive）。
Uint8List encodeJpeg(img.Image image, {int quality = 80}) =>
    img.encodeJpg(image, quality: quality);

/// 打包 MJPEG 容器：u32 帧数 + 每帧 (u32 长度 + JPEG 数据)，全部小端。
Uint8List buildMjpegContainer(List<Uint8List> jpegFrames) {
  final b = BytesBuilder(copy: false);
  _pushU32(b, jpegFrames.length);
  for (final f in jpegFrames) {
    _pushU32(b, f.length);
    b.add(f);
  }
  return b.takeBytes();
}

/// 单帧动画 = 1 帧的 MJPEG 容器。
Uint8List singleFrameMjpeg(Uint8List jpeg) => buildMjpegContainer([jpeg]);

/// 142x428 图像 → RGB565 小端原始字节（低字节在前），固定 121552 字节。
/// 与 scripts/img2raw565.py 字节序一致。
Uint8List encodeRgb565Le(img.Image image) {
  final data = ByteData(kRawSize);
  int off = 0;
  for (int y = 0; y < kScreenH; y++) {
    for (int x = 0; x < kScreenW; x++) {
      final p = image.getPixel(x, y);
      final r5 = (p.r.toInt() >> 3) & 0x1F;
      final g6 = (p.g.toInt() >> 2) & 0x3F;
      final b5 = (p.b.toInt() >> 3) & 0x1F;
      final val = (r5 << 11) | (g6 << 5) | b5;
      data.setUint8(off++, val & 0xFF);
      data.setUint8(off++, (val >> 8) & 0xFF);
    }
  }
  return data.buffer.asUint8List();
}

/// 校验动画目录名（与设备端 valid_anim_name 一致）：非空、≤32 字符、
/// 无 `/` `\` 控制字符、不含 `..`。
bool isValidAnimName(String name) {
  if (name.isEmpty || name.length > 32) return false;
  if (name.contains('..')) return false;
  for (final c in name.runes) {
    if (c == 0x2F || c == 0x5C || c < 0x20) return false;
  }
  return true;
}

void _pushU32(BytesBuilder b, int v) {
  final d = ByteData(4)..setUint32(0, v, Endian.little);
  b.add(d.buffer.asUint8List());
}
