"""
动画制作页：视频（含画面框选）或图片序列 -> MJPEG 容器。

生成逻辑跑在后台线程，避免 UI 冻结；signal 回传进度/结果。
"""
import os
import shutil
import sys
import tempfile
import threading

from PySide6.QtCore import QObject, Signal
from PySide6.QtWidgets import (QWidget, QVBoxLayout, QHBoxLayout, QGridLayout,
                               QPushButton, QLabel, QLineEdit, QFileDialog,
                               QSpinBox, QDoubleSpinBox, QComboBox, QProgressBar,
                               QRadioButton, QButtonGroup, QMessageBox, QFrame)

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from core import ffmpeg_tool, mjpeg_packer, mjpeg_inspect
from widgets.crop_selector import CropSelector
from widgets.mjpeg_preview import MjpegPreview

DEFAULT_ANIM_NAME = '动画1'
PATH_LIMIT = 127  # /sd/<名>/loop.mjpeg 全路径字节上限（mjpeg_source_sd.c ctx->path[128]）


class _GenerateWorker(QObject):
    done = Signal(dict)
    failed = Signal(str)
    stage = Signal(str)

    def run(self, params: dict):
        try:
            tmp = tempfile.mkdtemp(prefix='epass_anim_')
            if params['mode'] == 'video':
                self.stage.emit('ffmpeg 抽帧中…')
                ffmpeg_tool.extract_frames(
                    params['video'], tmp,
                    start=params['start'] or None,
                    duration=params['duration'] or None,
                    fps=params['fps'], q=params['q'],
                    crop=params['crop'], fit=not params['crop'],
                    max_frames=None)
                frames_dir = tmp
            else:
                frames_dir = params['frames_dir']

            self.stage.emit('打包 MJPEG 容器…')
            tmp_out = os.path.join(tmp, '_packed.mjpeg')
            stats = mjpeg_packer.pack_frames(frames_dir, tmp_out, strict=True)
            compat = mjpeg_inspect.check_compat(tmp_out)
            if not compat['ok']:
                raise mjpeg_packer.PackError(
                    '板载兼容性校验失败：\n  ' + '\n  '.join(compat['problems']))
            stats['compat'] = compat['info']

            dest_dir = os.path.join(params['output_dir'], params['anim_name'])
            os.makedirs(dest_dir, exist_ok=True)
            dest = os.path.join(dest_dir, params['file_name'])
            shutil.copy(tmp_out, dest)
            stats['dest'] = dest

            if os.path.isdir(tmp):
                shutil.rmtree(tmp, ignore_errors=True)
            self.done.emit(stats)
        except Exception as e:  # noqa: BLE001
            try:
                if os.path.isdir(tmp):
                    shutil.rmtree(tmp, ignore_errors=True)
            except Exception:
                pass
            self.failed.emit(str(e))


class AnimTab(QWidget):
    firstFrameReady = Signal(object)   # QImage
    firstFrameError = Signal(str)

    def __init__(self, parent=None):
        super().__init__(parent)
        self._first_frame_path = None
        self._video_probe = None
        self._busy = False
        self.firstFrameReady.connect(self.setFirstFrame)
        self.firstFrameError.connect(self.setFirstFrameError)

        root = QHBoxLayout(self)
        root.setSpacing(12)

        # ---------- 左列：输入 + 参数 + 框选 ----------
        left = QVBoxLayout()
        left.setSpacing(8)

        # 输入类型
        type_row = QHBoxLayout()
        self.rb_video = QRadioButton('视频文件')
        self.rb_images = QRadioButton('图片序列目录')
        self.rb_video.setChecked(True)
        group = QButtonGroup(self)
        group.addButton(self.rb_video)
        group.addButton(self.rb_images)
        self.rb_video.toggled.connect(self._on_mode_toggled)
        type_row.addWidget(self.rb_video)
        type_row.addWidget(self.rb_images)
        type_row.addStretch(1)
        left.addLayout(type_row)

        # 视频选择行
        self.video_row = QHBoxLayout()
        self.video_edit = QLineEdit()
        self.video_edit.setPlaceholderText('选择视频文件（.mp4/.avi 等）')
        self.video_btn = QPushButton('浏览…')
        self.video_btn.clicked.connect(self._pick_video)
        self.video_row.addWidget(self.video_edit, 1)
        self.video_row.addWidget(self.video_btn)
        left.addLayout(self.video_row)

        # 图片序列选择行（默认隐藏）
        self.images_row = QHBoxLayout()
        self.images_edit = QLineEdit()
        self.images_edit.setPlaceholderText('选择含 .jpg 帧的目录（需零填充命名）')
        self.images_btn = QPushButton('浏览…')
        self.images_btn.clicked.connect(self._pick_images_dir)
        self.images_row.addWidget(self.images_edit, 1)
        self.images_row.addWidget(self.images_btn)
        self.images_row.itemAt(0).widget().setVisible(False)
        self.images_row.itemAt(1).widget().setVisible(False)
        left.addLayout(self.images_row)

        # 视频信息
        self.src_info = QLabel('')
        self.src_info.setStyleSheet('color:#888;')
        left.addWidget(self.src_info)

        # 画面框选
        self.crop_selector = CropSelector(self)
        self.crop_selector.setMinimumHeight(220)
        left.addWidget(self.crop_selector, 1)

        # 参数网格
        grid = QGridLayout()
        grid.setSpacing(6)
        self.fps_spin = QDoubleSpinBox()
        self.fps_spin.setRange(1, 60)
        self.fps_spin.setValue(24)
        self.fps_spin.setSingleStep(1)
        self.q_spin = QSpinBox()
        self.q_spin.setRange(1, 31)
        self.q_spin.setValue(7)
        self.q_spin.setToolTip('质量（1 最好文件大，31 最差文件小）。若单帧超 64KB 需调大')
        self.start_spin = QDoubleSpinBox()
        self.start_spin.setRange(0, 99999)
        self.start_spin.setValue(0)
        self.start_spin.setSingleStep(0.5)
        self.start_spin.setDecimals(1)
        self.dur_spin = QDoubleSpinBox()
        self.dur_spin.setRange(0, 99999)
        self.dur_spin.setValue(0)
        self.dur_spin.setSingleStep(0.5)
        self.dur_spin.setDecimals(1)
        self.dur_spin.setToolTip('0 = 到视频结尾')
        grid.addWidget(QLabel('帧率 fps'), 0, 0)
        grid.addWidget(self.fps_spin, 0, 1)
        grid.addWidget(QLabel('质量 q:v'), 0, 2)
        grid.addWidget(self.q_spin, 0, 3)
        grid.addWidget(QLabel('开始(秒)'), 1, 0)
        grid.addWidget(self.start_spin, 1, 1)
        grid.addWidget(QLabel('时长(秒)'), 1, 2)
        grid.addWidget(self.dur_spin, 1, 3)
        left.addLayout(grid)

        # 输出设置
        out_frame = QFrame()
        out_frame.setFrameShape(QFrame.Shape.StyledPanel)
        out_lay = QGridLayout(out_frame)
        out_lay.setSpacing(6)

        out_dir_row = QHBoxLayout()
        self.out_dir_edit = QLineEdit()
        self.out_dir_edit.setPlaceholderText('输出目录（可指向 SD 卡盘符，如 E:\\)')
        self.out_dir_btn = QPushButton('浏览…')
        self.out_dir_btn.clicked.connect(self._pick_out_dir)
        out_dir_row.addWidget(self.out_dir_edit, 1)
        out_dir_row.addWidget(self.out_dir_btn)
        out_lay.addWidget(QLabel('输出目录'), 0, 0)
        out_lay.addLayout(out_dir_row, 0, 1)

        self.anim_name_edit = QLineEdit(DEFAULT_ANIM_NAME)
        self.anim_name_edit.setToolTip('目录名 = 菜单显示名；/sd/<名>/loop.mjpeg 全路径需 ≤127 字节')
        self.anim_name_edit.textChanged.connect(self._update_dest_preview)
        out_lay.addWidget(QLabel('动画目录名'), 1, 0)
        out_lay.addWidget(self.anim_name_edit, 1, 1)

        self.file_type = QComboBox()
        self.file_type.addItem('loop.mjpeg（循环动画）', 'loop.mjpeg')
        self.file_type.addItem('intro.mjpeg（入场动画，播 1 次后切 loop）', 'intro.mjpeg')
        self.file_type.currentIndexChanged.connect(self._update_dest_preview)
        out_lay.addWidget(QLabel('文件类型'), 2, 0)
        out_lay.addWidget(self.file_type, 2, 1)
        left.addWidget(out_frame)

        # 目标路径预览
        self.dest_preview = QLabel('')
        self.dest_preview.setStyleSheet('color:#777;')
        self.dest_preview.setWordWrap(True)
        left.addWidget(self.dest_preview)

        # 生成按钮 + 进度
        btn_row = QHBoxLayout()
        self.gen_btn = QPushButton('生成动画')
        self.gen_btn.clicked.connect(self._generate)
        self.gen_btn.setMinimumHeight(34)
        self.progress = QProgressBar()
        self.progress.setRange(0, 100)
        self.progress.setValue(0)
        self.progress.setTextVisible(True)
        btn_row.addWidget(self.gen_btn)
        btn_row.addWidget(self.progress, 1)
        left.addLayout(btn_row)

        self.status_lbl = QLabel('')
        self.status_lbl.setStyleSheet('color:#4c4;')
        self.status_lbl.setWordWrap(True)
        left.addWidget(self.status_lbl)

        root.addLayout(left, 3)

        # ---------- 右列：预览 ----------
        right = QVBoxLayout()
        preview_title = QLabel('生成结果预览')
        preview_title.setStyleSheet('font-weight:bold; color:#ddd;')
        right.addWidget(preview_title)
        self.preview = MjpegPreview(self)
        right.addWidget(self.preview, 1)
        root.addLayout(right, 2)

        # worker
        self._worker = _GenerateWorker()
        self._worker.done.connect(self._on_done)
        self._worker.failed.connect(self._on_failed)
        self._worker.stage.connect(self._on_stage)

    # ---- 模式切换 ----
    def _on_mode_toggled(self):
        video_mode = self.rb_video.isChecked()
        for i in range(self.images_row.count()):
            self.images_row.itemAt(i).widget().setVisible(not video_mode)
        for i in range(self.video_row.count()):
            self.video_row.itemAt(i).widget().setVisible(video_mode)
        self.crop_selector.setVisible(video_mode)
        # 图片序列模式无 crop，但保留界面（忽略 crop）

    # ---- 选择 ----
    def _pick_video(self):
        path, _ = QFileDialog.getOpenFileName(
            self, '选择视频', '', '视频 (*.mp4 *.avi *.mkv *.mov *.wmv);;所有文件 (*)')
        if not path:
            return
        self.video_edit.setText(path)
        self._load_video(path)

    def _load_video(self, path: str):
        self._video_probe = ffmpeg_tool.probe_video(path)
        p = self._video_probe
        if not p['has_video']:
            self.src_info.setText('未探测到视频流')
            return
        info = f"源 {p['width']}×{p['height']}"
        if p['fps']:
            info += f"  {p['fps']:.2f}fps"
        if p['duration']:
            info += f"  {p['duration']:.0f}s"
        self.src_info.setText(info)
        if not ffmpeg_tool.find_ffmpeg():
            self.src_info.setText(info + '  （⚠️ ffmpeg 未找到，无法抽帧）')
            return
        # 后台抽首帧显示到框选区
        self.status_lbl.setText('加载首帧…')
        t = threading.Thread(target=self._load_first_frame, args=(path,), daemon=True)
        t.start()

    def _load_first_frame(self, path: str):
        try:
            tmp = os.path.join(tempfile.gettempdir(), 'epass_firstframe.jpg')
            ffmpeg_tool.extract_first_frame(path, tmp, ts=0.0)
            from core.jpeg import image_path_to_qimage
            qimg = image_path_to_qimage(tmp)
            if qimg is not None:
                self.firstFrameReady.emit(qimg)
            else:
                self.firstFrameError.emit('首帧图片解码失败')
        except Exception as e:
            self.firstFrameError.emit(str(e))

    def setFirstFrame(self, qimg):
        p = self._video_probe
        self.crop_selector.set_frame(qimg, p['width'] or qimg.width(),
                                     p['height'] or qimg.height())
        self.status_lbl.setText('')

    def setFirstFrameError(self, msg):
        self.status_lbl.setText(f'首帧加载失败: {msg}')

    def _pick_images_dir(self):
        d = QFileDialog.getExistingDirectory(self, '选择帧目录')
        if d:
            self.images_edit.setText(d)

    def _pick_out_dir(self):
        d = QFileDialog.getExistingDirectory(self, '选择输出目录')
        if d:
            self.out_dir_edit.setText(d)

    def _update_dest_preview(self, *args):
        out = self.out_dir_edit.text().strip()
        name = self.anim_name_edit.text().strip()
        fname = self.file_type.currentData()
        if not out or not name or not fname:
            self.dest_preview.setText('')
            return
        dest = os.path.join(out, name, fname)
        # 字节长度校验（模拟 /sd/<名>/<fname>）
        on_sd = f'/sd/{name}/{fname}'.encode('utf-8')
        warn = '  ⚠️ 路径超限' if len(on_sd) > PATH_LIMIT else ''
        self.dest_preview.setText(f'将生成: {dest}{warn}')

    # ---- 生成 ----
    def _generate(self):
        if self._busy:
            return
        try:
            params = self._collect_params()
        except ValueError as e:
            QMessageBox.warning(self, '参数错误', str(e))
            return

        self._busy = True
        self.gen_btn.setEnabled(False)
        self.progress.setRange(0, 0)
        self.status_lbl.setText('准备中…')
        t = threading.Thread(target=self._worker.run, args=(params,), daemon=True)
        t.start()

    def _collect_params(self) -> dict:
        mode = 'video' if self.rb_video.isChecked() else 'images'
        q = self.q_spin.value()
        fps = self.fps_spin.value()

        if mode == 'video':
            video = self.video_edit.text().strip()
            if not os.path.isfile(video):
                raise ValueError('请选择有效的视频文件')
            if not ffmpeg_tool.find_ffmpeg():
                raise ValueError('未找到 ffmpeg（需在 PATH 中），无法抽帧。'
                                '可改用图片序列输入。')
            crop = self.crop_selector.get_crop()
            start = self.start_spin.value()
            duration = self.dur_spin.value()
        else:
            frames_dir = self.images_edit.text().strip()
            if not os.path.isdir(frames_dir):
                raise ValueError('请选择有效的图片序列目录')
            jpgs = [f for f in os.listdir(frames_dir) if f.lower().endswith('.jpg')]
            if not jpgs:
                raise ValueError(f'目录中无 .jpg 帧: {frames_dir}')
            video = frames_dir
            crop, start, duration = None, None, None
            # 提示用户图片模式不校验单帧尺寸上限，但打包会校验

        out_dir = self.out_dir_edit.text().strip()
        if not out_dir:
            raise ValueError('请选择输出目录')
        name = self.anim_name_edit.text().strip()
        if not name:
            raise ValueError('请输入动画目录名')
        if name in ('.', '..'):
            raise ValueError('动画目录名非法')
        fname = self.file_type.currentData()
        on_sd = f'/sd/{name}/{fname}'.encode('utf-8')
        if len(on_sd) > PATH_LIMIT:
            raise ValueError(
                f'目录名过长：/sd/{name}/{fname} 共 {len(on_sd)} 字节，'
                f'固件上限 {PATH_LIMIT} 字节。请缩短目录名。')

        return {'mode': mode, 'video': video, 'fps': fps, 'q': q,
                'crop': crop, 'start': start, 'duration': duration,
                'frames_dir': None if mode == 'video' else video,
                'output_dir': out_dir, 'anim_name': name, 'file_name': fname}

    # ---- worker 回调 ----
    def _on_stage(self, msg: str):
        self.status_lbl.setText(msg)

    def _on_done(self, stats: dict):
        self._busy = False
        self.gen_btn.setEnabled(True)
        self.progress.setRange(0, 100)
        self.progress.setValue(100)
        self.status_lbl.setText(
            f"✅ 生成完成：{stats['frames']} 帧, "
            f"{stats['total_bytes']/1024:.0f} KB\n{stats['compat']}\n"
            f"→ {stats['dest']}")
        # 加载预览
        self.preview.load(stats['dest'], fps=self.fps_spin.value())

    def _on_failed(self, msg: str):
        self._busy = False
        self.gen_btn.setEnabled(True)
        self.progress.setRange(0, 100)
        self.progress.setValue(0)
        self.status_lbl.setText('')
        QMessageBox.critical(self, '生成失败', msg)
