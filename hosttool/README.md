# epass 内容编辑工具（上位机）

把视频 / 图片制作成 epass 设备（ESP32-S3 + 142×428 NV3007 屏）SD 卡所需的
**MJPEG 动画** 与 **扩列图 friend.raw**，生成后即时预览。

## 安装依赖（一次性）

```bat
pip install -r requirements.txt
```

需要 Python 3.10+（本机 3.14.5 + PySide6 ≥6.10.1 已验证）。ffmpeg 需在 PATH 中
（用于视频抽帧；仅用图片序列输入时不需要）。

## 启动

- 双击 `launch.bat`，或 `python main.py`

## 功能

### 🎬 动画制作
- **输入**：视频文件（mp4/avi/mkv…，经 ffmpeg 抽帧）或图片序列目录（.jpg，零填充命名）
- **画面框选**：选择视频后自动加载首帧，鼠标拖拽框选保留区域；点"重置"回到自动裁切
- **参数**：帧率（默认 24，匹配设备播放器）、质量 q:v、起止时间、缩放策略
- **输出**：`<输出目录>/<动画目录名>/loop.mjpeg` 或 `intro.mjpeg`
  - 目录名 = 设备菜单显示名；固件要求 `/sd/<目录名>/loop.mjpeg` 全路径 ≤127 字节（超限会提示）
  - `intro.mjpeg` 播 1 次后切 `loop.mjpeg` 循环；只有 `loop.mjpeg` 则直接循环
- **校验**：打包后自动校验帧数(1~65535)、单帧 ≤64KB、尺寸 ≤640×480、容器完整性；
  超限会报错并建议调低质量

### 🖼 扩列图
- 任意图片 → `friend.raw`（142×428 RGB565 小端，121,552 字节）
- crop（等比裁切）/ stretch（拉伸）两种模式预览对比后生成

### 🔁 raw 还原
- 把 `friend.raw`（或任意 RGB565 小端裸数据）解码还原为图片预览，导出 PNG/JPG/BMP
- 可手动改宽高（默认 142×428）；数据长度与宽高×2 不符时会提示

## SD 卡放置方式

```
SD 卡根目录/
├── 动画1/            ← 目录名 = 菜单显示名
│   ├── loop.mjpeg    （或 test_anim.mjpeg，旧格式回退）
│   └── intro.mjpeg   （可选，入场段）
├── 动画2/
│   └── loop.mjpeg
├── friend.raw        扩列图（可选）
└── fonts/
    └── simhei.ttf    中文字体回退（可选）
```

## 文件格式（与固件一致）

| 项 | 要求 |
|---|---|
| MJPEG 容器 | `u32 帧数(LE)` + 每帧 `u32 长度(LE)` + baseline JPEG |
| 单帧 | ≤ 64KB，尺寸固定，≤ 640×480 |
| friend.raw | 142×428 RGB565 小端，恰 121,552 字节 |

## 代码结构

```
hosttool/
├── main.py              # 入口
├── core/                # 纯逻辑（无 GUI，可命令行自测）
│   ├── mjpeg_packer.py  # 容器打包 + 校验
│   ├── mjpeg_inspect.py # 容器解析/兼容性检查
│   ├── raw565.py        # friend.raw 转换
│   ├── ffmpeg_tool.py   # ffmpeg 封装
│   └── jpeg.py          # 图片→QImage
└── widgets/             # PySide6 GUI
    ├── anim_tab.py      # 动画制作页
    ├── friend_tab.py    # 扩列图页
    ├── raw_tab.py       # raw 还原页
    ├── crop_selector.py # 画面框选
    ├── preview_canvas.py# 共享预览画布
    └── mjpeg_preview.py # MJPEG 预览
```

## 命令行自测（无 GUI）

```bat
python -m core.mjpeg_packer <帧目录> <out.mjpeg>
python -m core.mjpeg_inspect <out.mjpeg>
python -m core.raw565 <in.png> <out.raw>
```

## 后续开发（不在当前版本）
- 视频编辑器：多段剪辑、拼接、转场、时间线
- SD 卡一键烧卡 / 目录管理
- 扩列图多图布局
