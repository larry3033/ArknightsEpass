"""
画面框选 widget：显示视频首帧，鼠标拖拽矩形框选保留区域。

坐标换算：图像按宽高比缩放适配显示区，拖拽矩形归一化后
映射回源视频像素 (w, h, x, y)。无框选（None）= 自动 fit。
"""
from PySide6.QtCore import Qt, Signal, QRect, QPoint
from PySide6.QtGui import QImage, QPainter, QPen, QColor
from PySide6.QtWidgets import QWidget, QVBoxLayout, QPushButton, QHBoxLayout, QLabel

MIN_BOX_PX = 16  # 源像素最小框选尺寸（避免误触小框）
PAD = 4          # 显示区边距


class CropSelector(QWidget):
    cropChanged = Signal(object)  # None 或 (w, h, x, y) 源像素

    def __init__(self, parent=None):
        super().__init__(parent)
        self._image: QImage | None = None
        self._src_w = 0
        self._src_h = 0
        self._box = None       # 相对图像原点坐标的 QRect
        self._drag_start = None

        lay = QVBoxLayout(self)
        lay.setContentsMargins(0, 0, 0, 0)
        lay.setSpacing(4)
        self.info_lbl = QLabel('选择视频后加载首帧，拖拽框选保留区域')
        self.info_lbl.setStyleSheet('color:#888;')
        lay.addWidget(self.info_lbl)

        self.canvas = _Canvas(self)
        self.canvas.setMinimumSize(160, 260)
        self.canvas.setStyleSheet('background:#202020; border:1px solid #444;')
        lay.addWidget(self.canvas, 1)

        row = QHBoxLayout()
        self.reset_btn = QPushButton('重置（自动裁切）')
        self.reset_btn.setEnabled(False)
        self.reset_btn.clicked.connect(self.clear_crop)
        row.addWidget(self.reset_btn)
        row.addStretch(1)
        lay.addLayout(row)

        self.canvas.cropChanged.connect(self._on_canvas_crop)

    # ---- 数据 ----
    def set_frame(self, qimage: QImage, src_w: int, src_h: int):
        """设置首帧图与源视频像素尺寸。"""
        self._image = qimage
        self._src_w = src_w or qimage.width()
        self._src_h = src_h or qimage.height()
        self._box = None
        self.reset_btn.setEnabled(True)
        self._set_info(f'源 {self._src_w}×{self._src_h}，拖拽框选或保留自动裁切')
        self.canvas.set_image(self._image)
        self.canvas.set_box(None)
        self.cropChanged.emit(None)

    def clear_crop(self):
        self._box = None
        self._set_info(f'源 {self._src_w}×{self._src_h}，自动裁切居中')
        self.canvas.set_box(None)
        self.cropChanged.emit(None)

    def _set_info(self, text: str):
        self.info_lbl.setText(text)

    def get_crop(self):
        """返回源像素 (w, h, x, y)；自动裁切时返回 None。"""
        if self._image is None or self._box is None:
            return None
        rect = self._img_rect()
        nx, ny = self._box.x() / rect.width(), self._box.y() / rect.height()
        nw, nh = self._box.width() / rect.width(), self._box.height() / rect.height()
        x = round(nx * self._src_w)
        y = round(ny * self._src_h)
        w = max(1, round(nw * self._src_w))
        h = max(1, round(nh * self._src_h))
        x = max(0, min(x, self._src_w - 1))
        y = max(0, min(y, self._src_h - 1))
        w = min(w, self._src_w - x)
        h = min(h, self._src_h - y)
        if w < 1 or h < 1:
            return None
        return (w, h, x, y)

    def _img_rect(self) -> QRect:
        """画布内图像显示区域（与 _Canvas 计算一致，供 get_crop 归一化用）。"""
        return self.canvas._image_rect()

    def _on_canvas_crop(self, box, done: bool):
        """_Canvas 把框选矩形（图像坐标）传回。"""
        self._box = box
        if done:
            c = self.get_crop()
            if c is None or c[0] < MIN_BOX_PX or c[1] < MIN_BOX_PX:
                self._box = None
                self._set_info('框选过小，已重置为自动裁切')
                self.cropChanged.emit(None)
            else:
                self._set_info(f'框选 {c[0]}×{c[1]} @({c[2]},{c[3]})')
                self.cropChanged.emit(c)


class _Canvas(QWidget):
    """自绘画布：图像 + 拖拽矩形框。"""

    cropChanged = Signal(object, bool)  # (box QRect|None, is_final)

    def __init__(self, parent=None):
        super().__init__(parent)
        self._image: QImage | None = None
        self._box: QRect | None = None
        self._drag_start: QPoint | None = None
        self.setMouseTracking(True)

    def set_image(self, qimage: QImage):
        self._image = qimage
        self._box = None
        self.update()

    def set_box(self, box):
        self._box = box
        self.update()

    def paintEvent(self, event):
        painter = QPainter(self)
        painter.fillRect(self.rect(), QColor('#202020'))
        if self._image is None:
            painter.setPen(QColor('#666'))
            painter.drawText(self.rect(), Qt.AlignmentFlag.AlignCenter,
                             '选择视频后\n加载首帧预览')
            painter.end()
            return
        rect = self._image_rect()
        painter.setRenderHint(QPainter.RenderHint.SmoothPixmapTransform)
        painter.drawImage(rect, self._image)
        if self._box is not None:
            painter.setPen(QPen(QColor(0, 255, 0), 2,
                                Qt.PenStyle.DashLine))
            painter.drawRect(self._box.translated(rect.topLeft()))
        painter.end()

    def _image_rect(self):
        if self._image is None:
            return QRect()
        avail = self.rect().adjusted(PAD, PAD, -PAD, -PAD)
        if avail.width() <= 0 or avail.height() <= 0:
            return QRect()
        scale = min(avail.width() / self._image.width(),
                    avail.height() / self._image.height())
        w = round(self._image.width() * scale)
        h = round(self._image.height() * scale)
        return QRect(avail.x() + (avail.width() - w) // 2,
                     avail.y() + (avail.height() - h) // 2, w, h)

    def mousePressEvent(self, event):
        if self._image is None or event.button() != Qt.MouseButton.LeftButton:
            return
        rect = self._image_rect()
        pos = event.position().toPoint()
        if not rect.contains(pos):
            return
        p = pos - rect.topLeft()
        self._drag_start = p
        self._box = QRect(p, QPoint(p.x() + 1, p.y() + 1))
        self.cropChanged.emit(self._box, False)
        self.update()

    def mouseMoveEvent(self, event):
        if self._drag_start is None or self._image is None:
            return
        rect = self._image_rect()
        p = event.position().toPoint() - rect.topLeft()
        x1 = min(self._drag_start.x(), p.x())
        y1 = min(self._drag_start.y(), p.y())
        x2 = max(self._drag_start.x(), p.x())
        y2 = max(self._drag_start.y(), p.y())
        self._box = QRect(x1, y1, x2 - x1 + 1, y2 - y1 + 1)
        self.cropChanged.emit(self._box, False)
        self.update()

    def mouseReleaseEvent(self, event):
        if self._drag_start is None:
            return
        self._drag_start = None
        if self._box is not None:
            self.cropChanged.emit(self._box, True)
        self.update()
