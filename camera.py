#!/usr/bin/env python3
"""Просмотр кадров по USB CDC от STM32N6 (IMX335) на Qt.

Протокол кадров: magic(4) | w u16 | h u16 | size u32 | id u32 | данные
    'FRM1' — RGB565 little-endian
    'JPG1' — JPEG

Протокол команд (хост -> плата): ASCII-строка, завершается "\\n":
    "set-exposure-<мкс>"            — экспозиция, например "set-exposure-1500"
    "set-gain-<мдБ>"                — усиление, например "set-gain-3000" (3.0 дБ)
    "set-exposure-gain-<мкс>,<мдБ>" — экспозиция и усиление одним окном
    "set-white-balance-<r>,<g>,<b>" — баланс белого (усиления x1000)
    "set-black-level-<r>,<g>,<b>"   — чёрный уровень ISP, 0..255 на канал
    "calibrate-black-level"         — измерить BLC по сырым данным DCMIPP
    "set-contrast-enable-<0|1>"     — включить/выключить Contrast enhancement
    "set-contrast-lut-<l0>,...,<l8>" — 9 коэффициентов LUT 0..63 (16 = 1x)
    "set-bad-pixel-enable-<0|1>"    — включить/выключить BPR
    "set-bad-pixel-strength-<0..7>" — ручная агрессивность BPR
    "set-bad-pixel-auto-<0|1>"      — авто-петля BPR по BADCNT
    "get-bad-pixel"                 — статус BPR (кадр BPR1)
    "set-output-mode-<0..3>"        — выходное разрешение
    "set-bit-depth-<10|12>"         — битность сенсора
    "set-video-format-<0|1>"        — 0 = RGB565 (VENC делает RGB→YUV),
                                      1 = YUV420 (DCMIPP делает RGB→YUV)

В списке портов показываются только устройства с USB-подписью STM-CAM
(строка продукта в USB-дескрипторе платы).

pip install pyserial numpy pillow PySide6
(также работает с PyQt6/PyQt5, если PySide6 не установлен)
"""
import io
import math
import struct
import threading
import time

import numpy as np
import serial
import serial.tools.list_ports
from PIL import Image, ImageFilter

try:                                    # Qt-биндинги
    from PySide6 import QtCore, QtGui, QtWidgets
    _Signal = QtCore.Signal
except ImportError:
    try:
        from PyQt6 import QtCore, QtGui, QtWidgets
        _Signal = QtCore.pyqtSignal
    except ImportError:
        try:
            from PyQt5 import QtCore, QtGui, QtWidgets
            _Signal = QtCore.pyqtSignal
        except ImportError as e:
            raise SystemExit(
                "Не найден Qt для Python. Установите: pip install PySide6") from e


# Совместимость PyQt5/PyQt6/PySide6: scoped-enum или обычный enum
def _qt_enum(owner, scoped, plain):
    obj = owner
    for part in scoped.split("."):
        obj = getattr(obj, part, None)
        if obj is None:
            break
    return obj if obj is not None else getattr(owner, plain)


ALIGN_CENTER = _qt_enum(QtCore.Qt, "AlignmentFlag.AlignCenter", "AlignCenter")
ALIGN_RIGHT = _qt_enum(QtCore.Qt, "AlignmentFlag.AlignRight", "AlignRight")
WINDOW = _qt_enum(QtCore.Qt, "WindowType.Window", "Window")
HORIZONTAL = _qt_enum(QtCore.Qt, "Orientation.Horizontal", "Horizontal")
KEEP_ASPECT = _qt_enum(QtCore.Qt, "AspectRatioMode.KeepAspectRatio", "KeepAspectRatio")
SMOOTH = _qt_enum(QtCore.Qt, "TransformationMode.SmoothTransformation", "SmoothTransformation")
IGNORED = _qt_enum(QtWidgets.QSizePolicy, "Policy.Ignored", "Ignored")
FIXED = _qt_enum(QtWidgets.QSizePolicy, "Policy.Fixed", "Fixed")
EXPANDING = _qt_enum(QtWidgets.QSizePolicy, "Policy.Expanding", "Expanding")
SCROLLBAR_OFF = _qt_enum(QtCore.Qt, "ScrollBarPolicy.ScrollBarAlwaysOff",
                         "ScrollBarAlwaysOff")
RGB888 = _qt_enum(QtGui.QImage, "Format.Format_RGB888", "Format_RGB888")

MAGICS = (b"FRM1", b"JPG1", b"BLK1", b"BPR1")
HDR = struct.Struct("<4sHHII")

# Экспозиция IMX335, мкс (ограничение сверху — VMAX при 30 fps)
EXP_MIN_US = 10
EXP_MAX_US = 33000
EXP_DEFAULT_US = 30000

# Аналоговое усиление IMX335: код 0..100, шаг 0.3 дБ (0..30 дБ)
AG_MIN_CODE = 0
AG_MAX_CODE = 100
AG_DEFAULT_CODE = 0
AG_STEP_DB = 0.3

# Баланс белого (DCMIPP ISP gain): усиления x1000, зелёный фиксирован на 1.0
WB_MIN_MILLI = 250
WB_MAX_MILLI = 4000 
WB_DEFAULT_R_MILLI = 1500
WB_DEFAULT_G_MILLI = 1000
WB_DEFAULT_B_MILLI = 1800

# Авто-экспозиция (по средней яркости кадра)
AE_TARGET = 108          # целевая средняя яркость Y, 0..255
AE_DEADBAND = 8          # не трогаем, если яркость в пределах ±8
AE_INTERVAL = 0.25       # секунд между шагами
AE_EMA_ALPHA = 0.35      # сглаживание измерений
AE_MAX_STEP = 1.6        # максимальное изменение яркости за шаг (x)
AE_HIGHLIGHT_PCT = 99.9  # перцентиль для контроля пересвета
AE_HIGHLIGHT_MAX = 250   # держим яркие пиксели ниже этого уровня
AE_MIN_MEAN = 90         # не даём защите от пересвета увести кадр темнее
AE_SETTLE_FRAMES = 4     # сколько кадров ждать после изменения (лаг пайплайна)

# Авто-баланс белого (gray-world)
AWB_INTERVAL = 0.4       # секунд между шагами
AWB_ALPHA = 0.4          # доля коррекции за шаг
AWB_MIN_LUMA = 20        # игнорируем слишком тёмные пиксели
AWB_MAX_LUMA = 235       # и пересвеченные
AWB_SETTLE_FRAMES = 3

# Чёрный уровень ISP (DCMIPP BLC): смещения R/G/B, 0..255
BLC_MIN = 0
BLC_MAX = 255
BLC_DEFAULT_R = 0
BLC_DEFAULT_G = 0
BLC_DEFAULT_B = 0

# Контраст (DCMIPP Contrast enhancement): 9 коэффициентов LUT, 0..63.
# Входы: 0, 32, 64, 96, 128, 160, 192, 224, 256.
# 8 = 0.5x, 16 = 1x, 32 = 2x.
CONTRAST_MIN = 0
CONTRAST_MAX = 63
CONTRAST_UNITY = 16
CONTRAST_INPUTS = (0, 32, 64, 96, 128, 160, 192, 224, 256)
CONTRAST_DEFAULT = (CONTRAST_UNITY,) * 9
CONTRAST_EXAMPLE = (32, 32, 32, 27, 23, 20, 18, 17, 16)
CONTRAST_PRESETS = (
    ("1× (нейтральный)", CONTRAST_DEFAULT),
    ("2× (пример из RM)", CONTRAST_EXAMPLE),
    ("Мягкий 1.5×", (24, 24, 24, 21, 19, 18, 17, 16, 16)),
    ("Средний 2.5×", (40, 40, 40, 33, 27, 23, 20, 18, 16)),
    ("Сильный 3×", (48, 48, 48, 38, 31, 26, 22, 19, 16)),
    ("Тени 4×", (63, 58, 45, 34, 27, 22, 19, 17, 16)),
    ("Средние тона 2×", (16, 20, 26, 32, 32, 26, 21, 18, 16)),
)

# Софт-HDR: две экспозиции (длинная/короткая) и объединение в Python
HDR_SETTLE_FRAMES = 4

# Авто-тон: автоматические уровни/гамма/насыщенность по кадру
AUTO_TONE_INTERVAL = 0.5
AUTO_TONE_EMA = 0.2
AUTO_TONE_TARGET_MEDIAN = 0.47
AUTO_TONE_SAT_TARGET = 0.36


# --------------------------------------------------------------------------
# Порты: ищем устройства по USB-подписи (iProduct)
# --------------------------------------------------------------------------
DEVICE_LABEL = "STM-CAM"
_DEVICE_LABEL_LC = DEVICE_LABEL.lower()


def _device_text(info):
    """Собрать USB-метаданные устройства в одну строку для поиска подписи."""
    parts = (
        getattr(info, "product", None),
        getattr(info, "manufacturer", None),
        getattr(info, "description", None),
        getattr(info, "interface", None),
        getattr(info, "name", None),
        info.device,
        info.hwid,
    )
    return " ".join(str(p) for p in parts if p).lower()


def _matches_label(info):
    return _DEVICE_LABEL_LC in _device_text(info)


def _port_priority(info):
    dev = (info.device or "").lower()
    hwid = (info.hwid or "").lower()
    # CDC ACM (STM32) — выше остальных USB-серийников
    return (0 if ("ttyacm" in dev or "acm" in hwid) else 1, info.device)


def list_ports():
    ports = [p for p in serial.tools.list_ports.comports() if _matches_label(p)]
    return sorted(ports, key=_port_priority)


# --------------------------------------------------------------------------
# Фоновое чтение порта
# --------------------------------------------------------------------------
class Reader(QtCore.QThread):
    frame_received = _Signal(object)    # (magic, fid, w, h, data)
    error = _Signal(str)
    opened = _Signal()

    def __init__(self, port, parent=None):
        super().__init__(parent)
        self.port = port
        self._stop = threading.Event()
        self._ser = None
        self._write_lock = threading.Lock()

    def stop(self):
        self._stop.set()

    def send(self, data):
        """Записать байты в порт (потокобезопасно)."""
        with self._write_lock:
            ser = self._ser
            if ser is None or not ser.is_open:
                return False
            try:
                ser.write(data)
                return True
            except Exception:
                return False

    @staticmethod
    def _find(buf):
        idx = [i for i in (buf.find(m) for m in MAGICS) if i >= 0]
        return min(idx) if idx else -1

    def run(self):
        try:
            ser = serial.Serial(self.port, timeout=0.2)
        except Exception as e:
            self.error.emit(f"Не удалось открыть {self.port}: {e}")
            return

        with self._write_lock:
            self._ser = ser
        self.opened.emit()

        buf = bytearray()
        try:
            while not self._stop.is_set():
                chunk = ser.read(max(1, ser.in_waiting))
                if chunk:
                    buf += chunk
                while True:
                    i = self._find(buf)
                    if i < 0:
                        del buf[:-3]                    # хвост на случай разрыва magic
                        break
                    if i > 0:
                        del buf[:i]
                    if len(buf) < HDR.size:
                        break
                    magic, w, h, size, fid = HDR.unpack_from(buf)
                    if magic == b"FRM1":
                        ok = size == w * h * 2
                    elif magic in (b"BLK1", b"BPR1"):
                        ok = size == 4
                    else:
                        ok = 0 < size < 8 * 1024 * 1024
                    if not ok:
                        del buf[:4]                     # ложный magic
                        continue
                    if len(buf) < HDR.size + size:
                        break
                    data = bytes(buf[HDR.size:HDR.size + size])
                    del buf[:HDR.size + size]
                    if magic == b"JPG1" and not data.startswith(b"\xff\xd8"):
                        continue                        # битый JPEG
                    self.frame_received.emit((magic, fid, w, h, data))
        except Exception as e:
            self.error.emit(f"Ошибка порта: {e}")
        finally:
            with self._write_lock:
                self._ser = None
            try:
                ser.close()
            except Exception:
                pass


# --------------------------------------------------------------------------
# Декодирование кадра
# --------------------------------------------------------------------------
def rgb565_to_rgb(data, w, h):
    v = np.frombuffer(data, dtype="<u2").reshape(h, w)
    r = ((v >> 11) & 0x1F).astype(np.uint16)
    g = ((v >> 5) & 0x3F).astype(np.uint16)
    b = (v & 0x1F).astype(np.uint16)
    r = (r << 3) | (r >> 2)
    g = (g << 2) | (g >> 4)
    b = (b << 3) | (b >> 2)
    rgb = np.dstack([r, g, b])
    return np.clip(rgb, 0, 255).astype(np.uint8), int(v.min()), int(v.max())


def pil_to_qimage(img):
    img = img.convert("RGB")
    w, h = img.size
    return QtGui.QImage(img.tobytes(), w, h, 3 * w, RGB888).copy()


# --------------------------------------------------------------------------
# Виджеты
# --------------------------------------------------------------------------
class ImageView(QtWidgets.QLabel):
    """QLabel, который масштабирует картинку под размер окна."""

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setAlignment(ALIGN_CENTER)
        self.setMinimumSize(320, 240)
        self.setStyleSheet("background:#202020;")
        self.setSizePolicy(IGNORED, IGNORED)
        self._image = None

    def set_image(self, image):
        self._image = image
        self._update_pixmap()

    def _update_pixmap(self):
        if self._image is None or self._image.isNull():
            return
        pm = QtGui.QPixmap.fromImage(self._image)
        pm = pm.scaled(self.size(), KEEP_ASPECT, SMOOTH)
        self.setPixmap(pm)

    def resizeEvent(self, event):
        super().resizeEvent(event)
        self._update_pixmap()


class PortCombo(QtWidgets.QComboBox):
    """QComboBox, который обновляет список портов при открытии."""

    popup_about_to_show = _Signal()

    def showPopup(self):
        self.popup_about_to_show.emit()
        super().showPopup()


class HistogramWorker(QtCore.QThread):
    """Считает гистограмму яркости в отдельном потоке."""

    ready = _Signal(object)

    def __init__(self, parent=None):
        super().__init__(parent)
        self._cond = threading.Condition()
        self._pending = None
        self._stop = False

    def submit(self, rgb):
        if rgb is None or self._stop:
            return
        try:
            # Для больших кадров уменьшаем выборку сильнее — на гистограмму
            # это почти не влияет, а поток меньше грузит память.
            step = 4 if rgb.shape[0] * rgb.shape[1] <= 1280 * 720 else 8
            small = np.array(rgb[::step, ::step], dtype=np.uint8, copy=True)
        except Exception:
            return

        with self._cond:
            self._pending = small
            self._cond.notify()

    def stop(self):
        with self._cond:
            self._stop = True
            self._cond.notify()

    def run(self):
        while True:
            with self._cond:
                while self._pending is None and not self._stop:
                    self._cond.wait()
                if self._stop:
                    return
                small = self._pending
                self._pending = None

            try:
                a = small.astype(np.float32)
                y = 0.299 * a[..., 0] + 0.587 * a[..., 1] + 0.114 * a[..., 2]
                y8 = np.clip(y, 0.0, 255.0).astype(np.uint8)
                hist = np.bincount(y8.ravel(), minlength=256).astype(np.float32)
                mean = float(y.mean())
                p50 = float(np.percentile(y, 50.0))
                p1 = float(np.percentile(y, 1.0))
                p99 = float(np.percentile(y, 99.0))
                clip = 100.0 * float(np.count_nonzero(y >= 250.0)) / max(int(y.size), 1)
                self.ready.emit((hist, mean, p50, p1, p99, clip))
            except Exception:
                pass


class HistogramWidget(QtWidgets.QWidget):
    """Панель с гистограммой яркости."""

    def __init__(self, parent=None, large=False):
        super().__init__(parent)
        self.large = large
        if large:
            self.setMinimumSize(900, 520)
            self.setSizePolicy(EXPANDING, EXPANDING)
        else:
            self.setFixedHeight(230)
            self.setSizePolicy(EXPANDING, FIXED)
        self.setToolTip("Гистограмма яркости Y по текущему кадру (до UI-тона/гаммы)")
        self._data = None

    def set_data(self, data):
        self._data = data
        self.update()

    @staticmethod
    def _fmt_count(value):
        if value >= 1_000_000:
            return f"{value / 1e6:.1f}M"
        if value >= 10_000:
            return f"{value / 1e3:.0f}k"
        if value >= 1_000:
            return f"{value / 1e3:.1f}k"
        return str(value)

    def paintEvent(self, _event):
        painter = QtGui.QPainter(self)
        painter.fillRect(self.rect(), QtGui.QColor("#202020"))
        painter.setPen(QtGui.QColor("#3a3a3a"))
        painter.drawRect(self.rect().adjusted(0, 0, -1, -1))

        if self._data is None:
            painter.setPen(QtGui.QColor("#888888"))
            painter.drawText(self.rect(), ALIGN_CENTER, "Гистограмма яркости")
            return

        hist, mean, p50, p1, p99, clip = self._data
        large = self.large
        if large:
            x0, y0 = 60, 52
            w = max(1, self.width() - 84)
            h = max(1, self.height() - 170)
            title_font, tick_font, stats_font = 11, 9, 10
            xticks = list(range(0, 256, 32)) + [255]
            yfracs = (0.2, 0.4, 0.6, 0.8, 1.0)
            title = "Гистограмма яркости Y (sqrt scale)"
            x_title = "яркость Y (0..255)"
        else:
            x0, y0 = 38, 24
            w = max(1, self.width() - 54)
            h = max(1, self.height() - 116)
            title_font, tick_font, stats_font = 8, 7, 8
            xticks = (0, 64, 128, 192, 255)
            yfracs = (0.25, 0.5, 0.75, 1.0)
            title = "Y histogram (sqrt scale)"
            x_title = "яркость (0..255)"

        peak = int(hist.max())
        total = int(hist.sum())
        peak_pct = 100.0 * peak / max(total, 1)

        font = painter.font()
        font.setPointSize(title_font)
        painter.setFont(font)
        painter.setPen(QtGui.QColor("#e0e0e0"))
        painter.drawText(x0, 22 if large else 16, title)

        # Столбцы
        hmax = max(float(hist.max()), 1.0)
        bar_w = max(1.0, w / 256.0)
        grad = QtGui.QLinearGradient(x0, 0, x0 + w, 0)
        grad.setColorAt(0.0, QtGui.QColor("#3a7bd5"))
        grad.setColorAt(0.5, QtGui.QColor("#9ad0ff"))
        grad.setColorAt(1.0, QtGui.QColor("#ffd166"))
        brush = QtGui.QBrush(grad)
        painter.setPen(QtGui.QColor(0, 0, 0, 0))

        for i, v in enumerate(hist):
            hh = int(round(h * math.sqrt(float(v) / hmax)))
            if v > 0 and hh == 0:
                hh = 1
            if hh <= 0:
                continue
            x = x0 + i * bar_w
            painter.fillRect(QtCore.QRectF(x, y0 + h - hh, bar_w + 0.6, hh), brush)

        # Сетка поверх столбцов
        painter.setPen(QtGui.QColor(255, 255, 255, 110))
        for value in xticks:
            if value in (0, 255):
                continue
            x = x0 + int(round(value / 255.0 * w))
            painter.drawLine(x, y0, x, y0 + h)

        painter.setPen(QtGui.QColor(255, 255, 255, 70))
        for frac in yfracs[:-1]:
            y = y0 + int(round(h * (1.0 - frac)))
            painter.drawLine(x0, y, x0 + w, y)

        painter.setPen(QtGui.QColor("#666666"))
        painter.drawRect(x0, y0, w, h)

        # Подписи амплитуды (пиксели выборки) для sqrt-шкалы
        font.setPointSize(tick_font)
        painter.setFont(font)
        painter.setPen(QtGui.QColor("#c8c8c8"))
        for frac in yfracs:
            y = y0 + int(round(h * (1.0 - frac)))
            count = int(round(peak * frac * frac))
            painter.drawText(QtCore.QRect(0, y - 7, x0 - 10, 14), ALIGN_RIGHT,
                             self._fmt_count(count))

        # Подписи оси яркости
        for value in xticks:
            x = x0 + int(round(value / 255.0 * w))
            painter.drawText(QtCore.QRect(x - 16, y0 + h + 2, 32, 14),
                             ALIGN_CENTER, str(value))
        painter.drawText(QtCore.QRect(x0, y0 + h + (20 if large else 18), w, 16),
                         ALIGN_CENTER, x_title)

        # Вертикальные маркеры статистик
        if large:
            font.setPointSize(8)
            painter.setFont(font)
            for value, label, color in ((p1, "p1", "#4aa3ff"),
                                         (p50, "p50", "#9ad0ff"),
                                         (mean, "mean", "#ffffff"),
                                         (p99, "p99", "#ffd166")):
                x = x0 + int(round(max(0.0, min(255.0, value)) / 255.0 * w))
                painter.setPen(QtGui.QColor(color))
                painter.drawLine(x, y0, x, y0 + h)
                painter.drawText(QtCore.QRect(x - 24, y0 - 20, 48, 14),
                                 ALIGN_CENTER, label)

        # Амплитуда и статистика
        font.setPointSize(stats_font)
        painter.setFont(font)
        painter.setPen(QtGui.QColor("#d8d8d8"))
        if large:
            painter.drawText(x0, y0 + h + 52,
                             f"mean {mean:.1f}   p50 {p50:.1f}   "
                             f"p1 {p1:.1f}   p99 {p99:.1f}")
            painter.drawText(x0, y0 + h + 74,
                             f"clip {clip:.2f}%   peak {peak} px ({peak_pct:.2f}%)   "
                             f"sample {total} px")
            painter.drawText(x0, y0 + h + 96,
                             "сетка по X: яркость 0..255, по Y: пиксели (sqrt scale)")
        else:
            painter.drawText(x0, y0 + h + 52,
                             f"Y mean {mean:.0f}   p50 {p50:.0f}")
            painter.drawText(x0, y0 + h + 66,
                             f"p1 {p1:.0f}   p99 {p99:.0f}   clip {clip:.2f}%")
            painter.drawText(x0, y0 + h + 80,
                             f"peak {peak} px ({peak_pct:.2f}%)   sample {total} px")


class HistogramWindow(QtWidgets.QWidget):
    """Большое окно с гистограммой."""

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setWindowFlags(WINDOW)
        self.setWindowTitle("Гистограмма яркости")
        self.resize(1000, 650)
        layout = QtWidgets.QVBoxLayout(self)
        layout.setContentsMargins(8, 8, 8, 8)
        self.plot = HistogramWidget(self, large=True)
        layout.addWidget(self.plot)

    def set_data(self, data):
        self.plot.set_data(data)


class App(QtWidgets.QMainWindow):
    def __init__(self):
        super().__init__()
        self.setWindowTitle("IMX335 viewer (JPEG / RGB565)")
        self.resize(1440, 900)

        self.reader = None
        self.frame = None           # последний сырой кадр
        self.qimage = None          # текущая картинка (для сохранения)
        self.fps = 0.0
        self._fps_t = time.time()
        self._fps_n = 0
        self._ae_last = 0.0
        self._ae_luma = None
        self._ae_hi = None
        self._ae_hold = 0
        self._awb_last = 0.0
        self._awb_hold = 0
        self._last_fid = None
        self._bpr_last = 0.0
        self._hdr_phase = "long"
        self._hdr_count = 0
        self._hdr_long_img = None
        self._hdr_last_qimage = None
        self._hdr_long_us = 20000
        self._hdr_short_us = 10000
        self._at_lo = 0.0
        self._at_hi = 1.0
        self._at_gamma = 1.0
        self._at_sat = 1.0
        self._at_last = 0.0
        self._at_ready = False
        self.hist_window = None
        self._last_hist_data = None

        self._build_ui()
        self._hist_last = 0.0
        self.hist_worker = HistogramWorker(self)
        self.hist_worker.ready.connect(self._on_histogram)
        self.hist_worker.start()
        self._update_exposure_step()
        self._refresh_ports()

    # ---------------- UI ----------------
    def _build_ui(self):
        central = QtWidgets.QWidget()
        self.setCentralWidget(central)
        root = QtWidgets.QVBoxLayout(central)
        root.setContentsMargins(6, 6, 6, 6)
        root.setSpacing(6)

        # Верхняя строка — только подключение к плате
        top = QtWidgets.QHBoxLayout()

        top.addWidget(QtWidgets.QLabel("Порт (STM-CAM):"))
        self.port_cb = PortCombo()
        self.port_cb.setMinimumWidth(220)
        self.port_cb.popup_about_to_show.connect(self._refresh_ports)
        top.addWidget(self.port_cb)

        self.btn_refresh = QtWidgets.QPushButton("Обновить")
        self.btn_refresh.clicked.connect(self._refresh_ports)
        top.addWidget(self.btn_refresh)

        self.btn_conn = QtWidgets.QPushButton("Подключиться")
        self.btn_conn.setCheckable(True)
        self.btn_conn.clicked.connect(self._toggle)
        top.addWidget(self.btn_conn)

        top.addStretch(1)
        root.addLayout(top)

        # Основная область: слева все настройки, справа изображение
        main_row = QtWidgets.QHBoxLayout()
        main_row.setSpacing(8)
        root.addLayout(main_row, 1)

        side = QtWidgets.QWidget()
        side_lay = QtWidgets.QVBoxLayout(side)
        side_lay.setContentsMargins(0, 0, 0, 0)
        side_lay.setSpacing(8)

        def group(title):
            box = QtWidgets.QGroupBox(title)
            lay = QtWidgets.QVBoxLayout(box)
            lay.setContentsMargins(8, 6, 8, 8)
            lay.setSpacing(5)
            side_lay.addWidget(box)
            return lay

        lay = group("Видео")

        lay.addWidget(QtWidgets.QLabel("Выход:"))
        self.out_res_cb = QtWidgets.QComboBox()
        self.out_res_cb.addItem("640×480", 0)
        self.out_res_cb.addItem("HD 1280×720", 1)
        self.out_res_cb.addItem("FullHD 1920×1080", 2)
        self.out_res_cb.addItem("2K 2560×1440", 3)
        self.out_res_cb.setToolTip(
            "Разрешение выхода pipe1. FullHD/2K используют PSRAM")
        self.out_res_cb.currentIndexChanged.connect(self._output_res_changed)
        lay.addWidget(self.out_res_cb)

        lay.addWidget(QtWidgets.QLabel("Битность:"))
        self.bit_depth_cb = QtWidgets.QComboBox()
        self.bit_depth_cb.addItem("10 бит", 10)
        self.bit_depth_cb.addItem("12 бит", 12)
        self.bit_depth_cb.setToolTip("Битность сенсора (наружу всё равно JPEG 8 бит)")
        self.bit_depth_cb.currentIndexChanged.connect(self._bit_depth_changed)
        lay.addWidget(self.bit_depth_cb)

        lay.addWidget(QtWidgets.QLabel("Формат:"))
        self.video_format_cb = QtWidgets.QComboBox()
        self.video_format_cb.addItem("RGB565 → VENC", 0)
        self.video_format_cb.addItem("YUV420 → DCMIPP", 1)
        self.video_format_cb.setToolTip(
            "RGB565: DCMIPP отдаёт RGB, VENC сам делает RGB→YUV (полный диапазон). "
            "YUV420: DCMIPP делает RGB→YUV, VENC кодирует готовые плоскости "
            "(ограниченный диапазон 16…235).")
        self.video_format_cb.currentIndexChanged.connect(self._video_format_changed)
        lay.addWidget(self.video_format_cb)

        lay = group("Экспозиция и усиление")
        self.ae_auto = QtWidgets.QCheckBox("Авто (экспозиция и усиление)")
        self.ae_auto.setToolTip("Авто-экспозиция и усиление по средней яркости кадра")
        self.ae_auto.toggled.connect(self._toggle_ae)
        lay.addWidget(self.ae_auto)

        lay.addWidget(QtWidgets.QLabel("Экспозиция, мкс:"))
        row = QtWidgets.QHBoxLayout()
        self.exp_slider = QtWidgets.QSlider(HORIZONTAL)
        self.exp_slider.setRange(EXP_MIN_US, EXP_MAX_US)
        self.exp_slider.setSingleStep(1)
        self.exp_slider.setPageStep(100)
        self.exp_slider.setValue(EXP_DEFAULT_US)
        self.exp_slider.setToolTip(
            "Экспозиция, мкс. Точное значение удобнее задавать в поле справа")
        self.exp_slider.valueChanged.connect(self._exp_slider_changed)
        row.addWidget(self.exp_slider, 1)

        self.exp_spin = QtWidgets.QSpinBox()
        self.exp_spin.setRange(EXP_MIN_US, EXP_MAX_US)
        self.exp_spin.setSingleStep(1)
        self.exp_spin.setValue(EXP_DEFAULT_US)
        self.exp_spin.setSuffix(" мкс")
        self.exp_spin.setFixedWidth(100)
        self.exp_spin.setToolTip("Экспозиция IMX335, микросекунды")
        self.exp_spin.valueChanged.connect(self._exp_spin_changed)
        row.addWidget(self.exp_spin)
        lay.addLayout(row)

        lay.addWidget(QtWidgets.QLabel("Усиление, дБ:"))
        row = QtWidgets.QHBoxLayout()
        self.ag_slider = QtWidgets.QSlider(HORIZONTAL)
        self.ag_slider.setRange(AG_MIN_CODE, AG_MAX_CODE)
        self.ag_slider.setSingleStep(1)
        self.ag_slider.setPageStep(5)
        self.ag_slider.setValue(AG_DEFAULT_CODE)
        self.ag_slider.setToolTip(
            "Аналоговое усиление, шаг 0.3 дБ — аппаратный минимум IMX335")
        self.ag_slider.valueChanged.connect(self._ag_slider_changed)
        row.addWidget(self.ag_slider, 1)

        self.ag_spin = QtWidgets.QDoubleSpinBox()
        self.ag_spin.setRange(AG_MIN_CODE * AG_STEP_DB, AG_MAX_CODE * AG_STEP_DB)
        self.ag_spin.setDecimals(1)
        self.ag_spin.setSingleStep(AG_STEP_DB)
        self.ag_spin.setValue(AG_DEFAULT_CODE * AG_STEP_DB)
        self.ag_spin.setSuffix(" дБ")
        self.ag_spin.setFixedWidth(90)
        self.ag_spin.setToolTip("Аналоговое усиление IMX335, 0…30 дБ")
        self.ag_spin.valueChanged.connect(self._ag_spin_changed)
        row.addWidget(self.ag_spin)
        lay.addLayout(row)

        lay = group("Баланс белого")
        self.awb_auto = QtWidgets.QCheckBox("Авто (gray-world)")
        self.awb_auto.setToolTip("Авто-баланс белого (gray-world)")
        self.awb_auto.toggled.connect(self._toggle_awb)
        lay.addWidget(self.awb_auto)

        row = QtWidgets.QHBoxLayout()
        row.addWidget(QtWidgets.QLabel("R"))
        self.wb_r_slider = QtWidgets.QSlider(HORIZONTAL)
        self.wb_r_slider.setRange(WB_MIN_MILLI, WB_MAX_MILLI)
        self.wb_r_slider.setValue(WB_DEFAULT_R_MILLI)
        self.wb_r_slider.setToolTip("Усиление красного канала")
        self.wb_r_slider.valueChanged.connect(self._wb_r_slider_changed)
        row.addWidget(self.wb_r_slider, 1)

        self.wb_r_spin = QtWidgets.QDoubleSpinBox()
        self.wb_r_spin.setRange(WB_MIN_MILLI / 1000.0, WB_MAX_MILLI / 1000.0)
        self.wb_r_spin.setDecimals(2)
        self.wb_r_spin.setSingleStep(0.05)
        self.wb_r_spin.setValue(WB_DEFAULT_R_MILLI / 1000.0)
        self.wb_r_spin.setSuffix(" ×")
        self.wb_r_spin.setFixedWidth(80)
        self.wb_r_spin.setToolTip("Усиление красного канала")
        self.wb_r_spin.valueChanged.connect(self._wb_r_spin_changed)
        row.addWidget(self.wb_r_spin)
        lay.addLayout(row)

        row = QtWidgets.QHBoxLayout()
        row.addWidget(QtWidgets.QLabel("B"))
        self.wb_b_slider = QtWidgets.QSlider(HORIZONTAL)
        self.wb_b_slider.setRange(WB_MIN_MILLI, WB_MAX_MILLI)
        self.wb_b_slider.setValue(WB_DEFAULT_B_MILLI)
        self.wb_b_slider.setToolTip("Усиление синего канала")
        self.wb_b_slider.valueChanged.connect(self._wb_b_slider_changed)
        row.addWidget(self.wb_b_slider, 1)

        self.wb_b_spin = QtWidgets.QDoubleSpinBox()
        self.wb_b_spin.setRange(WB_MIN_MILLI / 1000.0, WB_MAX_MILLI / 1000.0)
        self.wb_b_spin.setDecimals(2)
        self.wb_b_spin.setSingleStep(0.05)
        self.wb_b_spin.setValue(WB_DEFAULT_B_MILLI / 1000.0)
        self.wb_b_spin.setSuffix(" ×")
        self.wb_b_spin.setFixedWidth(80)
        self.wb_b_spin.setToolTip("Усиление синего канала")
        self.wb_b_spin.valueChanged.connect(self._wb_b_spin_changed)
        row.addWidget(self.wb_b_spin)
        lay.addLayout(row)

        self.btn_wb_reset = QtWidgets.QPushButton("Сбросить баланс белого")
        self.btn_wb_reset.setToolTip("Сбросить баланс белого: R=1.0, B=1.0")
        self.btn_wb_reset.clicked.connect(self._wb_reset)
        lay.addWidget(self.btn_wb_reset)

        lay = group("Чёрный уровень (BLC)")
        self.btn_blc_cal = QtWidgets.QPushButton("Калибровать BLC")
        self.btn_blc_cal.setToolTip(
            "Один раз измерить чёрный уровень по сырым данным DCMIPP "
            "(до BLC/экспозиции/WB). Лучше накрыть объектив или навести "
            "на тёмную сцену. Результат приходит с платы в ответе BLK1")
        self.btn_blc_cal.clicked.connect(self._blc_calibrate)
        lay.addWidget(self.btn_blc_cal)

        row = QtWidgets.QHBoxLayout()
        self.blc_r_spin = QtWidgets.QSpinBox()
        self.blc_r_spin.setRange(BLC_MIN, BLC_MAX)
        self.blc_r_spin.setValue(BLC_DEFAULT_R)
        self.blc_r_spin.setFixedWidth(60)
        self.blc_r_spin.setToolTip("Смещение красного канала, 0..255")
        self.blc_r_spin.valueChanged.connect(self._blc_changed)
        row.addWidget(QtWidgets.QLabel("R"))
        row.addWidget(self.blc_r_spin)

        self.blc_g_spin = QtWidgets.QSpinBox()
        self.blc_g_spin.setRange(BLC_MIN, BLC_MAX)
        self.blc_g_spin.setValue(BLC_DEFAULT_G)
        self.blc_g_spin.setFixedWidth(60)
        self.blc_g_spin.setToolTip("Смещение зелёного канала, 0..255")
        self.blc_g_spin.valueChanged.connect(self._blc_changed)
        row.addWidget(QtWidgets.QLabel("G"))
        row.addWidget(self.blc_g_spin)

        self.blc_b_spin = QtWidgets.QSpinBox()
        self.blc_b_spin.setRange(BLC_MIN, BLC_MAX)
        self.blc_b_spin.setValue(BLC_DEFAULT_B)
        self.blc_b_spin.setFixedWidth(60)
        self.blc_b_spin.setToolTip("Смещение синего канала, 0..255")
        self.blc_b_spin.valueChanged.connect(self._blc_changed)
        row.addWidget(QtWidgets.QLabel("B"))
        row.addWidget(self.blc_b_spin)
        row.addStretch(1)
        lay.addLayout(row)

        self.btn_blc_reset = QtWidgets.QPushButton("Сбросить чёрный уровень")
        self.btn_blc_reset.setToolTip("Сбросить чёрный уровень в 0/0/0")
        self.btn_blc_reset.clicked.connect(self._blc_reset)
        lay.addWidget(self.btn_blc_reset)

        lay = group("Контраст (DCMIPP)")
        self.contrast_enable = QtWidgets.QCheckBox("Контраст включён")
        self.contrast_enable.setToolTip(
            "Contrast enhancement DCMIPP pipe1: нелинейное усиление яркости по LUT")
        self.contrast_enable.toggled.connect(self._contrast_enable_changed)
        lay.addWidget(self.contrast_enable)

        lay.addWidget(QtWidgets.QLabel(
            "LUT: вход 0…256 → усиление (8=0.5×, 16=1×, 32=2×)"))
        grid = QtWidgets.QGridLayout()
        grid.setHorizontalSpacing(4)
        grid.setVerticalSpacing(4)
        self.contrast_spins = []
        for i in range(9):
            spin = QtWidgets.QSpinBox()
            spin.setRange(CONTRAST_MIN, CONTRAST_MAX)
            spin.setValue(CONTRAST_UNITY)
            spin.setFixedWidth(52)
            spin.setToolTip(
                f"LUM{i} для входа {CONTRAST_INPUTS[i]}: "
                "8 = 0.5×, 16 = 1×, 32 = 2×")
            spin.valueChanged.connect(self._contrast_changed)
            self.contrast_spins.append(spin)
            r = i // 3
            c = (i % 3) * 2
            grid.addWidget(QtWidgets.QLabel(str(CONTRAST_INPUTS[i])), r, c)
            grid.addWidget(spin, r, c + 1)
        lay.addLayout(grid)

        row = QtWidgets.QHBoxLayout()
        row.addWidget(QtWidgets.QLabel("Шаблон:"))
        self.contrast_preset_cb = QtWidgets.QComboBox()
        self.contrast_preset_cb.addItem("Пользовательский", -1)
        for idx, (name, _lut) in enumerate(CONTRAST_PRESETS):
            self.contrast_preset_cb.addItem(name, idx)
        self.contrast_preset_cb.setCurrentIndex(1)   # 1× (нейтральный)
        self.contrast_preset_cb.setToolTip(
            "Готовые кривые LUT; ручная правка любого поля переводит в «Пользовательский»")
        self.contrast_preset_cb.currentIndexChanged.connect(
            self._contrast_preset_changed)
        row.addWidget(self.contrast_preset_cb, 1)
        self.btn_contrast_reset = QtWidgets.QPushButton("1×")
        self.btn_contrast_reset.setToolTip("Все LUM = 16 (без усиления)")
        self.btn_contrast_reset.setFixedWidth(44)
        self.btn_contrast_reset.clicked.connect(self._contrast_reset)
        row.addWidget(self.btn_contrast_reset)
        lay.addLayout(row)

        lay = group("Bad pixel removal (BPR)")
        self.bpr_enable = QtWidgets.QCheckBox("BPR включён")
        self.bpr_enable.setChecked(True)
        self.bpr_enable.setToolTip(
            "Bad pixel removal. Включать только для raw Bayer-потока")
        self.bpr_enable.toggled.connect(self._bpr_enable_changed)
        lay.addWidget(self.bpr_enable)

        self.bpr_auto = QtWidgets.QCheckBox("Авто BPR")
        self.bpr_auto.setChecked(False)
        self.bpr_auto.setToolTip(
            "Программная петля по BADCNT. По умолчанию выключена, чтобы "
            "агрессивный BPR не «исправлял» тонкие светлые линии и края. "
            "STRENGTH растёт только если BADCNT действительно больше нуля")
        self.bpr_auto.toggled.connect(self._bpr_auto_changed)
        lay.addWidget(self.bpr_auto)

        row = QtWidgets.QHBoxLayout()
        row.addWidget(QtWidgets.QLabel("Сила BPR:"))
        self.bpr_strength = QtWidgets.QSpinBox()
        self.bpr_strength.setRange(0, 7)
        self.bpr_strength.setValue(0)
        self.bpr_strength.setFixedWidth(60)
        self.bpr_strength.setToolTip("0 = высокая терпимость, 7 = агрессивно")
        self.bpr_strength.setEnabled(True)
        self.bpr_strength.valueChanged.connect(self._bpr_strength_changed)
        row.addWidget(self.bpr_strength)

        self.bpr_bad_lbl = QtWidgets.QLabel("BADCNT: -")
        self.bpr_bad_lbl.setMinimumWidth(100)
        row.addWidget(self.bpr_bad_lbl)
        row.addStretch(1)
        lay.addLayout(row)

        lay = group("Диагностика")
        self.clip_warn = QtWidgets.QCheckBox("Показывать пересвет")
        self.clip_warn.setToolTip(
            "Красит пиксели с яркостью ≥ 250 в малиновый — видно, что реально пересвечено")
        lay.addWidget(self.clip_warn)

        row = QtWidgets.QHBoxLayout()
        row.addWidget(QtWidgets.QLabel("EV (авто):"))
        self.ae_ev = QtWidgets.QDoubleSpinBox()
        self.ae_ev.setRange(-3.0, 3.0)
        self.ae_ev.setDecimals(1)
        self.ae_ev.setSingleStep(0.5)
        self.ae_ev.setValue(0.0)
        self.ae_ev.setSuffix(" EV")
        self.ae_ev.setFixedWidth(90)
        self.ae_ev.setToolTip("Смещение целевой яркости авто-экспозиции")
        row.addWidget(self.ae_ev)
        row.addStretch(1)
        lay.addLayout(row)

        row = QtWidgets.QHBoxLayout()
        row.addWidget(QtWidgets.QLabel("Антифликер:"))
        self.flicker_cb = QtWidgets.QComboBox()
        self.flicker_cb.addItem("Выкл", 0)
        self.flicker_cb.addItem("50 Гц", 10000)
        self.flicker_cb.addItem("60 Гц", 8333)
        self.flicker_cb.setCurrentIndex(1)   # 50 Гц
        self.flicker_cb.setToolTip(
            "Антифликер для авто-экспозиции; ручная экспозиция не округляется")
        self.flicker_cb.currentIndexChanged.connect(self._flicker_changed)
        row.addWidget(self.flicker_cb, 1)
        lay.addLayout(row)

        self.hdr_cb = QtWidgets.QCheckBox("HDR (2 кадра)")
        self.hdr_cb.setToolTip(
            "Две экспозиции (длинная/короткая) и объединение в Python; fps ниже примерно вдвое")
        self.hdr_cb.toggled.connect(self._toggle_hdr)
        lay.addWidget(self.hdr_cb)

        lay = group("Тон изображения")
        self.auto_tone_cb = QtWidgets.QCheckBox("Авто-тон")
        self.auto_tone_cb.setToolTip(
            "Автоматически подбирает уровни, гамму и насыщенность по кадру")
        self.auto_tone_cb.toggled.connect(self._toggle_auto_tone)
        lay.addWidget(self.auto_tone_cb)

        row = QtWidgets.QHBoxLayout()
        row.addWidget(QtWidgets.QLabel("Тени:"))
        self.shadows = QtWidgets.QSlider(HORIZONTAL)
        self.shadows.setRange(0, 100)
        self.shadows.setValue(0)
        self.shadows.setToolTip("Подъём теней/средних тонов, света не трогаем")
        self.shadows.valueChanged.connect(self._tone_changed)
        row.addWidget(self.shadows, 1)
        self.shadows_lbl = QtWidgets.QLabel("0")
        self.shadows_lbl.setFixedWidth(28)
        row.addWidget(self.shadows_lbl)
        lay.addLayout(row)

        row = QtWidgets.QHBoxLayout()
        row.addWidget(QtWidgets.QLabel("Яркость:"))
        self.brightness = QtWidgets.QSlider(HORIZONTAL)
        self.brightness.setRange(50, 200)      # 0.5 .. 2.0
        self.brightness.setValue(100)
        self.brightness.setToolTip("Общая яркость изображения")
        self.brightness.valueChanged.connect(self._tone_changed)
        row.addWidget(self.brightness, 1)
        self.brightness_lbl = QtWidgets.QLabel("1.00")
        self.brightness_lbl.setFixedWidth(36)
        row.addWidget(self.brightness_lbl)
        lay.addLayout(row)

        row = QtWidgets.QHBoxLayout()
        row.addWidget(QtWidgets.QLabel("Цвет:"))
        self.saturation = QtWidgets.QSlider(HORIZONTAL)
        self.saturation.setRange(0, 200)       # 0.0 .. 2.0
        self.saturation.setValue(100)
        self.saturation.setToolTip("Насыщенность цвета (1.0 = без изменений)")
        self.saturation.valueChanged.connect(self._tone_changed)
        row.addWidget(self.saturation, 1)
        self.saturation_lbl = QtWidgets.QLabel("1.00")
        self.saturation_lbl.setFixedWidth(36)
        row.addWidget(self.saturation_lbl)
        lay.addLayout(row)

        self.btn_tone_reset = QtWidgets.QPushButton("Сбросить тон")
        self.btn_tone_reset.setToolTip("Вернуть нейтральные тени/яркость/цвет")
        self.btn_tone_reset.clicked.connect(self._tone_reset)
        lay.addWidget(self.btn_tone_reset)

        side_lay.addStretch(1)

        scroll = QtWidgets.QScrollArea()
        scroll.setWidgetResizable(True)
        scroll.setHorizontalScrollBarPolicy(SCROLLBAR_OFF)
        scroll.setWidget(side)
        scroll.setFixedWidth(380)
        main_row.addWidget(scroll)

        right = QtWidgets.QWidget()
        right_lay = QtWidgets.QVBoxLayout(right)
        right_lay.setContentsMargins(0, 0, 0, 0)
        right_lay.setSpacing(6)

        self.view = ImageView()
        right_lay.addWidget(self.view, 1)

        hist_controls = QtWidgets.QHBoxLayout()
        self.btn_hist = QtWidgets.QPushButton("Открыть график")
        self.btn_hist.setToolTip("Открыть большую гистограмму в отдельном окне")
        self.btn_hist.clicked.connect(self._open_histogram_window)
        hist_controls.addWidget(self.btn_hist)

        self.btn_hist_toggle = QtWidgets.QPushButton("Скрыть гистограмму")
        self.btn_hist_toggle.setCheckable(True)
        self.btn_hist_toggle.setChecked(True)
        self.btn_hist_toggle.toggled.connect(self._toggle_histogram)
        hist_controls.addWidget(self.btn_hist_toggle)
        hist_controls.addStretch(1)
        right_lay.addLayout(hist_controls)

        self.hist = HistogramWidget()
        right_lay.addWidget(self.hist)
        main_row.addWidget(right, 1)

        self.status = QtWidgets.QLabel("Не подключено")
        self.status.setContentsMargins(4, 0, 4, 0)
        bottom = QtWidgets.QHBoxLayout()
        bottom.addWidget(self.status, 1)
        self.btn_save = QtWidgets.QPushButton("Сохранить кадр")
        self.btn_save.clicked.connect(self._save)
        bottom.addWidget(self.btn_save)
        root.addLayout(bottom)

    def _on_histogram(self, data):
        self._last_hist_data = data
        self.hist.set_data(data)
        if self.hist_window is not None:
            self.hist_window.set_data(data)

    def _toggle_histogram(self, visible):
        self.hist.setVisible(visible)
        self.btn_hist_toggle.setText(
            "Скрыть гистограмму" if visible else "Показать гистограмму")

    def _open_histogram_window(self):
        if self.hist_window is None:
            self.hist_window = HistogramWindow(self)
            if self._last_hist_data is not None:
                self.hist_window.set_data(self._last_hist_data)
        self.hist_window.show()
        self.hist_window.raise_()
        self.hist_window.activateWindow()

    def _publish_histogram(self, rgb):
        if rgb is None:
            return
        now = time.time()
        if now - self._hist_last < 0.1:
            return
        self._hist_last = now
        self.hist_worker.submit(rgb)

    # ---------------- Тон (тени / яркость) ----------------
    def _tone_active(self):
        return (self.auto_tone_cb.isChecked() or
                self.shadows.value() > 0 or
                self.brightness.value() != 100 or
                self.saturation.value() != 100)

    def _apply_tone(self, rgb):
        if not self._tone_active():
            return rgb
        if self.auto_tone_cb.isChecked():
            return self._apply_auto_tone(rgb)
        a = rgb.astype(np.float32) / 255.0
        s = self.shadows.value() / 100.0
        if s > 0.0:
            y = 0.299 * a[..., 0] + 0.587 * a[..., 1] + 0.114 * a[..., 2]
            gamma = 1.0 - 0.55 * s          # 1.0 .. 0.45
            y2 = np.power(np.maximum(y, 1e-4), gamma)
            # Света оставляем как есть, плавно уходим от гаммы выше 0.55
            t = np.clip((y - 0.55) / 0.35, 0.0, 1.0)
            y2 = y2 * (1.0 - t) + y * t
            a = a * (y2 / np.maximum(y, 1e-4))[..., None]

        sat = self.saturation.value() / 100.0
        if sat != 1.0:
            y = 0.299 * a[..., 0] + 0.587 * a[..., 1] + 0.114 * a[..., 2]
            a = y[..., None] + (a - y[..., None]) * sat

        a = a * (self.brightness.value() / 100.0)
        return np.clip(a * 255.0, 0.0, 255.0).astype(np.uint8)

    def _display_rgb(self, rgb):
        return self._apply_tone(rgb)

    def _update_auto_tone(self, a):
        now = time.time()
        if self._at_ready and now - self._at_last < AUTO_TONE_INTERVAL:
            return
        self._at_last = now

        small = a[::4, ::4]
        y = 0.299 * small[..., 0] + 0.587 * small[..., 1] + 0.114 * small[..., 2]
        lo = float(np.percentile(y, 1.0))
        hi = float(np.percentile(y, 99.0))
        hi = max(hi, lo + 0.08)

        ys = np.clip((y - lo) / max(hi - lo, 1e-3), 0.0, 1.0)
        med = max(float(np.median(ys)), 0.05)
        gamma = math.log(AUTO_TONE_TARGET_MEDIAN) / math.log(med)
        gamma = max(0.6, min(1.8, gamma))

        mx = small.max(axis=2)
        mn = small.min(axis=2)
        chroma = float(np.mean((mx - mn) / np.maximum(mx, 1e-3)))
        sat = max(1.0, min(1.7, AUTO_TONE_SAT_TARGET / max(chroma, 0.05)))

        if not self._at_ready:
            self._at_lo, self._at_hi = lo, hi
            self._at_gamma, self._at_sat = gamma, sat
            self._at_ready = True
        else:
            k = AUTO_TONE_EMA
            self._at_lo = (1.0 - k) * self._at_lo + k * lo
            self._at_hi = (1.0 - k) * self._at_hi + k * hi
            self._at_gamma = (1.0 - k) * self._at_gamma + k * gamma
            self._at_sat = (1.0 - k) * self._at_sat + k * sat

    def _apply_auto_tone(self, rgb):
        a = rgb.astype(np.float32) / 255.0
        self._update_auto_tone(a)

        y = 0.299 * a[..., 0] + 0.587 * a[..., 1] + 0.114 * a[..., 2]
        span = max(self._at_hi - self._at_lo, 1e-3)
        ys = np.clip((y - self._at_lo) / span, 0.0, 1.0)
        ys = np.power(np.maximum(ys, 1e-4), self._at_gamma)

        # Мягкое сжатие светов: не даём новым участкам уйти в клиппинг
        over = ys > 0.8
        ys = np.where(over, 0.8 + 0.2 * np.tanh((ys - 0.8) / 0.2), ys)

        a = a * (ys / np.maximum(y, 1e-4))[..., None]

        y2 = 0.299 * a[..., 0] + 0.587 * a[..., 1] + 0.114 * a[..., 2]
        a = y2[..., None] + (a - y2[..., None]) * self._at_sat
        return np.clip(a * 255.0, 0.0, 255.0).astype(np.uint8)

    def _toggle_auto_tone(self, enabled):
        for w in (self.shadows, self.brightness, self.saturation):
            w.setEnabled(not enabled)
        self._at_ready = False
        self._at_last = 0.0
        if not self.hdr_cb.isChecked() and self.frame is not None:
            self._render()

    def _tone_reset(self):
        self.auto_tone_cb.setChecked(False)
        self.shadows.setValue(0)
        self.brightness.setValue(100)
        self.saturation.setValue(100)
        self._tone_changed()

    def _tone_changed(self, _value=None):
        self.shadows_lbl.setText(str(self.shadows.value()))
        self.brightness_lbl.setText(f"{self.brightness.value() / 100.0:.2f}")
        self.saturation_lbl.setText(f"{self.saturation.value() / 100.0:.2f}")
        if self.hdr_cb.isChecked():
            return  # HDR обновится на следующем объединённом кадре
        if self.frame is not None:
            self._render()

    # ---------------- Экспозиция ----------------
    def _flicker_step(self):
        return int(self.flicker_cb.currentData() or 0)

    def _clamp_exposure(self, us):
        return max(EXP_MIN_US, min(EXP_MAX_US, int(us)))

    def _update_exposure_step(self):
        # 1 строка сенсора в полном режиме ~7 мкс
        step = 7
        self.exp_spin.setSingleStep(step)
        self.exp_slider.setSingleStep(step)

    def _snap_exposure(self, us):
        us = int(us)
        step = self._flicker_step()
        if step <= 0:
            return self._clamp_exposure(us)
        k = max(0, int(round(us / step)))
        while k * step > EXP_MAX_US:
            k -= 1
        if k <= 0:
            return step
        return k * step

    def _set_exposure_value(self, value):
        self.exp_slider.blockSignals(True)
        self.exp_spin.blockSignals(True)
        self.exp_slider.setValue(value)
        self.exp_spin.setValue(value)
        self.exp_slider.blockSignals(False)
        self.exp_spin.blockSignals(False)

    def _exp_slider_changed(self, value):
        value = self._clamp_exposure(value)
        if value != self.exp_slider.value():
            self._set_exposure_value(value)
        self._send_exposure(value)

    def _exp_spin_changed(self, value):
        value = self._clamp_exposure(value)
        if value != self.exp_spin.value():
            self._set_exposure_value(value)
        self._send_exposure(value)

    def _send_exposure(self, us):
        us = self._clamp_exposure(us)
        if self.reader is not None:
            self.reader.send(f"set-exposure-{us}\n".encode("ascii"))

    def _send_exposure_gain(self, us, mdb):
        us = self._clamp_exposure(us)
        if self.reader is not None:
            self.reader.send(f"set-exposure-gain-{us},{mdb}\n".encode("ascii"))

    def _flicker_changed(self, _index):
        # Антифликер влияет на авто-экспозицию; ручную экспозицию не округляем
        self._ae_luma = None
        self._ae_hi = None
        self._ae_last = 0.0
        self._ae_hold = AE_SETTLE_FRAMES
        self._awb_hold = AWB_SETTLE_FRAMES
        self._at_ready = False
        if self.hdr_cb.isChecked():
            self._hdr_compute_exposures()
            self._hdr_restart()

    # ---------------- Софт-HDR ----------------
    def _hdr_compute_exposures(self):
        cur = self._clamp_exposure(self.exp_spin.value())
        # Длинная — для фона; при антифликере кратна полупериоду сети
        if self._flicker_step() > 0:
            long_us = self._snap_exposure(cur)
        else:
            long_us = cur
        long_us = max(EXP_MIN_US + 1, min(EXP_MAX_US, long_us))

        # Короткая — для светов; здесь антифликер не нужен
        short_us = max(EXP_MIN_US, min(long_us - 1, int(long_us / 8)))
        if short_us >= long_us:
            short_us = max(EXP_MIN_US, long_us // 2)

        self._hdr_long_us = long_us
        self._hdr_short_us = short_us

    def _hdr_restart(self):
        self._hdr_phase = "long"
        self._hdr_count = HDR_SETTLE_FRAMES
        self._hdr_long_img = None
        self._hdr_last_qimage = None
        if self.hdr_cb.isChecked():
            self._set_exposure_value(self._hdr_long_us)
            self._send_exposure(self._hdr_long_us)

    def _toggle_hdr(self, enabled):
        if enabled:
            self.ae_auto.setChecked(False)
            self.awb_auto.setChecked(False)
            self.ae_auto.setEnabled(False)
            self.awb_auto.setEnabled(False)
            for w in (self.exp_slider, self.exp_spin,
                      self.ag_slider, self.ag_spin):
                w.setEnabled(False)
            self._hdr_compute_exposures()
            self._hdr_restart()
            self._send_gain(self._ag_code() * 300)
        else:
            self.ae_auto.setEnabled(True)
            self.awb_auto.setEnabled(True)
            for w in (self.exp_slider, self.exp_spin,
                      self.ag_slider, self.ag_spin):
                w.setEnabled(True)
            self._hdr_long_img = None
            self._hdr_last_qimage = None
            self._hdr_phase = "long"
            self._hdr_count = 0
            if self._hdr_long_us:
                self._set_exposure_value(self._hdr_long_us)
                self._send_exposure(self._hdr_long_us)

    @staticmethod
    def _np_to_qimage(rgb, w, h):
        return QtGui.QImage(rgb.tobytes(), w, h, 3 * w, RGB888).copy()

    def _hdr_combine(self, long_rgb, short_rgb):
        a = long_rgb.astype(np.float32) / 255.0
        b = short_rgb.astype(np.float32) / 255.0
        la = 0.299 * a[..., 0] + 0.587 * a[..., 1] + 0.114 * a[..., 2]
        lb = 0.299 * b[..., 0] + 0.587 * b[..., 1] + 0.114 * b[..., 2]

        # Подгоняем яркость короткой экспозиции под длинную по непустым областям
        overlap = (la > 0.08) & (la < 0.70) & (lb > 0.05)
        if int(overlap.sum()) > 100:
            scale = float(np.median(la[overlap]) /
                          max(float(np.median(lb[overlap])), 1e-3))
        else:
            scale = (self._hdr_long_us / max(self._hdr_short_us, 1)) ** 0.7
        scale = max(1.0, min(10.0, scale))

        b = np.clip(b * scale, 0.0, 1.0)
        # В светах берём короткую экспозицию, в тенях — длинную.
        # Маску размываем, иначе по контуру лампы получается резкий ореол.
        wmask = np.clip((la - 0.65) / 0.30, 0.0, 1.0)
        h, w = la.shape
        try:
            radius = max(1, min(6, int(min(w, h) / 200)))
            mi = Image.fromarray((wmask * 255.0).astype(np.uint8))
            mi = mi.filter(ImageFilter.GaussianBlur(radius))
            wmask = np.asarray(mi).astype(np.float32) / 255.0
        except Exception:
            pass
        out = a * (1.0 - wmask[..., None]) + b * wmask[..., None]
        return np.clip(out * 255.0, 0.0, 255.0).astype(np.uint8)

    def _hdr_on_frame(self, rgb, w, h):
        if rgb is None:
            return
        if self._hdr_last_qimage is not None:
            self.qimage = self._hdr_last_qimage
        else:
            self.qimage = self._np_to_qimage(self._display_rgb(rgb), w, h)

        if self._hdr_phase == "long":
            if self._hdr_count > 0:
                self._hdr_count -= 1
            else:
                self._hdr_long_img = rgb.copy()
                self._hdr_phase = "short"
                self._hdr_count = HDR_SETTLE_FRAMES
                self._set_exposure_value(self._hdr_short_us)
                self._send_exposure(self._hdr_short_us)
        else:
            if self._hdr_count > 0:
                self._hdr_count -= 1
            else:
                if (self._hdr_long_img is not None and
                        rgb.shape == self._hdr_long_img.shape):
                    combined = self._hdr_combine(self._hdr_long_img, rgb)
                    self._hdr_last_qimage = self._np_to_qimage(
                        self._display_rgb(combined), w, h)
                    self.qimage = self._hdr_last_qimage
                self._hdr_long_img = None
                self._hdr_phase = "long"
                self._hdr_count = HDR_SETTLE_FRAMES
                self._set_exposure_value(self._hdr_long_us)
                self._send_exposure(self._hdr_long_us)

    # ---------------- Выходное разрешение / битность ----------------
    def _send_output_res(self):
        if self.reader is not None:
            mode = int(self.out_res_cb.currentData() or 0)
            self.reader.send(f"set-output-mode-{mode}\n".encode("ascii"))

    def _output_res_changed(self, _index):
        self._ae_luma = None
        self._ae_hi = None
        self._ae_last = 0.0
        self._ae_hold = AE_SETTLE_FRAMES
        self._awb_last = 0.0
        self._awb_hold = AWB_SETTLE_FRAMES
        self._at_ready = False
        self._send_output_res()
        if self.hdr_cb.isChecked():
            self._hdr_restart()

    def _send_bit_depth(self):
        if self.reader is not None:
            bits = int(self.bit_depth_cb.currentData() or 10)
            self.reader.send(f"set-bit-depth-{bits}\n".encode("ascii"))

    def _bit_depth_changed(self, _index):
        self._ae_luma = None
        self._ae_hi = None
        self._ae_last = 0.0
        self._ae_hold = AE_SETTLE_FRAMES
        self._at_ready = False
        self._send_bit_depth()
        if self.hdr_cb.isChecked():
            self._hdr_restart()

    # ---------------- Формат кадра (RGB565 / YUV420) ----------------
    def _send_video_format(self):
        if self.reader is not None:
            fmt = int(self.video_format_cb.currentData() or 0)
            self.reader.send(f"set-video-format-{fmt}\n".encode("ascii"))

    def _video_format_changed(self, _index):
        self._ae_luma = None
        self._ae_hi = None
        self._ae_last = 0.0
        self._ae_hold = AE_SETTLE_FRAMES
        self._awb_last = 0.0
        self._awb_hold = AWB_SETTLE_FRAMES
        self._at_ready = False
        self._send_video_format()
        if self.hdr_cb.isChecked():
            self._hdr_restart()

    # ---------------- Усиление ----------------
    def _ag_code(self):
        return max(AG_MIN_CODE,
                   min(AG_MAX_CODE, int(round(self.ag_spin.value() / AG_STEP_DB))))

    def _ag_slider_changed(self, code):
        self.ag_spin.blockSignals(True)
        self.ag_spin.setValue(code * AG_STEP_DB)
        self.ag_spin.blockSignals(False)
        self._send_gain(code * 300)

    def _ag_spin_changed(self, db):
        code = max(AG_MIN_CODE,
                   min(AG_MAX_CODE, int(round(db / AG_STEP_DB))))
        self.ag_slider.blockSignals(True)
        self.ag_slider.setValue(code)
        self.ag_slider.blockSignals(False)
        self._send_gain(code * 300)

    def _send_gain(self, mdb):
        if self.reader is not None:
            self.reader.send(f"set-gain-{mdb}\n".encode("ascii"))

    # ---------------- Баланс белого ----------------
    @staticmethod
    def _wb_milli(value):
        return max(WB_MIN_MILLI,
                   min(WB_MAX_MILLI, int(round(value * 1000))))

    def _wb_r_slider_changed(self, milli):
        self.wb_r_spin.blockSignals(True)
        self.wb_r_spin.setValue(milli / 1000.0)
        self.wb_r_spin.blockSignals(False)
        self._send_wb()

    def _wb_r_spin_changed(self, value):
        milli = self._wb_milli(value)
        self.wb_r_slider.blockSignals(True)
        self.wb_r_slider.setValue(milli)
        self.wb_r_slider.blockSignals(False)
        self._send_wb()

    def _wb_b_slider_changed(self, milli):
        self.wb_b_spin.blockSignals(True)
        self.wb_b_spin.setValue(milli / 1000.0)
        self.wb_b_spin.blockSignals(False)
        self._send_wb()

    def _wb_b_spin_changed(self, value):
        milli = self._wb_milli(value)
        self.wb_b_slider.blockSignals(True)
        self.wb_b_slider.setValue(milli)
        self.wb_b_slider.blockSignals(False)
        self._send_wb()

    def _send_wb(self):
        if self.reader is not None:
            r = self.wb_r_slider.value()
            b = self.wb_b_slider.value()
            self.reader.send(f"set-white-balance-{r},{WB_DEFAULT_G_MILLI},{b}\n".encode("ascii"))

    def _wb_reset(self):
        self._set_wb_ui(1000, 1000)
        self._send_wb()

    # ---------------- Чёрный уровень (BLC) ----------------
    def _send_blc(self):
        if self.reader is not None:
            r = self.blc_r_spin.value()
            g = self.blc_g_spin.value()
            b = self.blc_b_spin.value()
            self.reader.send(f"set-black-level-{r},{g},{b}\n".encode("ascii"))

    def _blc_changed(self, _value=None):
        self._send_blc()

    def _set_blc_ui(self, r, g, b):
        widgets = (self.blc_r_spin, self.blc_g_spin, self.blc_b_spin)
        for w in widgets:
            w.blockSignals(True)
        self.blc_r_spin.setValue(max(BLC_MIN, min(BLC_MAX, int(r))))
        self.blc_g_spin.setValue(max(BLC_MIN, min(BLC_MAX, int(g))))
        self.blc_b_spin.setValue(max(BLC_MIN, min(BLC_MAX, int(b))))
        for w in widgets:
            w.blockSignals(False)

    def _blc_calibrate(self):
        if self.reader is None:
            return
        self.btn_blc_cal.setEnabled(False)
        for w in (self.blc_r_spin, self.blc_g_spin, self.blc_b_spin):
            w.setEnabled(False)
        self.status.setText("BLC: калибровка по сырым данным... (лучше накрыть объектив)")
        self.reader.send(b"calibrate-black-level\n")

    def _blc_reset(self):
        self._set_blc_ui(BLC_DEFAULT_R, BLC_DEFAULT_G, BLC_DEFAULT_B)
        self._send_blc()

    # ---------------- Контраст (DCMIPP) ----------------
    def _contrast_lut(self):
        return [spin.value() for spin in self.contrast_spins]

    def _send_contrast_enable(self):
        if self.reader is not None:
            value = 1 if self.contrast_enable.isChecked() else 0
            self.reader.send(f"set-contrast-enable-{value}\n".encode("ascii"))

    def _send_contrast_lut(self):
        if self.reader is not None:
            lut = ",".join(str(v) for v in self._contrast_lut())
            self.reader.send(f"set-contrast-lut-{lut}\n".encode("ascii"))

    def _contrast_enable_changed(self, _checked):
        self._send_contrast_enable()

    def _contrast_changed(self, _value=None):
        # Ручная правка LUT — это уже пользовательский шаблон.
        self._set_contrast_preset_index(0)
        self._send_contrast_lut()

    def _set_contrast_ui(self, values):
        if len(values) != len(self.contrast_spins):
            return
        for spin, value in zip(self.contrast_spins, values):
            spin.blockSignals(True)
            spin.setValue(max(CONTRAST_MIN, min(CONTRAST_MAX, int(value))))
            spin.blockSignals(False)

    def _set_contrast_preset_index(self, index):
        self.contrast_preset_cb.blockSignals(True)
        self.contrast_preset_cb.setCurrentIndex(index)
        self.contrast_preset_cb.blockSignals(False)

    def _contrast_preset_changed(self, index):
        preset = self.contrast_preset_cb.itemData(index)
        if preset is None or int(preset) < 0:
            return
        values = CONTRAST_PRESETS[int(preset)][1]
        self._set_contrast_ui(values)
        self._send_contrast_lut()

    def _contrast_reset(self):
        self._set_contrast_ui(CONTRAST_DEFAULT)
        self._set_contrast_preset_index(self.contrast_preset_cb.findData(0))
        self._send_contrast_lut()

    # ---------------- Bad pixel removal (BPR) ----------------
    def _send_bpr_enable(self):
        if self.reader is not None:
            value = 1 if self.bpr_enable.isChecked() else 0
            self.reader.send(f"set-bad-pixel-enable-{value}\n".encode("ascii"))

    def _send_bpr_auto(self):
        if self.reader is not None:
            value = 1 if self.bpr_auto.isChecked() else 0
            self.reader.send(f"set-bad-pixel-auto-{value}\n".encode("ascii"))

    def _send_bpr_strength(self, value=None):
        if self.reader is not None:
            if value is None:
                value = self.bpr_strength.value()
            self.reader.send(f"set-bad-pixel-strength-{int(value)}\n".encode("ascii"))

    def _request_bpr_status(self):
        if self.reader is not None:
            self.reader.send(b"get-bad-pixel\n")

    def _bpr_enable_changed(self, _checked=None):
        self._send_bpr_enable()
        self._request_bpr_status()

    def _bpr_auto_changed(self, enabled):
        self.bpr_strength.setEnabled(not enabled)
        self._send_bpr_auto()
        self._request_bpr_status()

    def _bpr_strength_changed(self, value):
        if self.bpr_auto.isChecked():
            self.bpr_auto.setChecked(False)   # автоматически уходим в ручной режим
        self._send_bpr_strength(value)
        self._request_bpr_status()

    def _set_bpr_ui(self, flags, strength, badcnt):
        enabled = bool(flags & 0x1)
        auto = bool(flags & 0x2)

        for w in (self.bpr_enable, self.bpr_auto):
            w.blockSignals(True)
        self.bpr_enable.setChecked(enabled)
        self.bpr_auto.setChecked(auto)
        for w in (self.bpr_enable, self.bpr_auto):
            w.blockSignals(False)

        self.bpr_strength.blockSignals(True)
        self.bpr_strength.setValue(max(0, min(7, int(strength))))
        self.bpr_strength.blockSignals(False)
        self.bpr_strength.setEnabled(not auto)

        self.bpr_bad_lbl.setText(f"BADCNT: {int(badcnt)}")

    # ---------------- Авто-экспозиция / авто-WB ----------------
    def _auto_active(self):
        return self.ae_auto.isChecked() or self.awb_auto.isChecked()

    def _set_exposure_ui(self, us):
        us = max(EXP_MIN_US, min(EXP_MAX_US, int(us)))
        self.exp_slider.blockSignals(True)
        self.exp_spin.blockSignals(True)
        self.exp_slider.setValue(us)
        self.exp_spin.setValue(us)
        self.exp_slider.blockSignals(False)
        self.exp_spin.blockSignals(False)

    def _set_gain_ui(self, code):
        code = max(AG_MIN_CODE, min(AG_MAX_CODE, int(code)))
        self.ag_slider.blockSignals(True)
        self.ag_spin.blockSignals(True)
        self.ag_slider.setValue(code)
        self.ag_spin.setValue(code * AG_STEP_DB)
        self.ag_slider.blockSignals(False)
        self.ag_spin.blockSignals(False)

    def _set_wb_ui(self, r_milli, b_milli):
        r_milli = max(WB_MIN_MILLI, min(WB_MAX_MILLI, int(r_milli)))
        b_milli = max(WB_MIN_MILLI, min(WB_MAX_MILLI, int(b_milli)))
        widgets = (self.wb_r_slider, self.wb_r_spin, self.wb_b_slider, self.wb_b_spin)
        for w in widgets:
            w.blockSignals(True)
        self.wb_r_slider.setValue(r_milli)
        self.wb_r_spin.setValue(r_milli / 1000.0)
        self.wb_b_slider.setValue(b_milli)
        self.wb_b_spin.setValue(b_milli / 1000.0)
        for w in widgets:
            w.blockSignals(False)

    def _toggle_ae(self, enabled):
        for w in (self.exp_slider, self.exp_spin, self.ag_slider, self.ag_spin):
            w.setEnabled(not enabled)
        self._ae_luma = None
        self._ae_hi = None
        self._ae_last = 0.0
        self._ae_hold = AE_SETTLE_FRAMES

    def _toggle_awb(self, enabled):
        for w in (self.wb_r_slider, self.wb_r_spin,
                  self.wb_b_slider, self.wb_b_spin):
            w.setEnabled(not enabled)
        self._awb_last = 0.0
        self._awb_hold = AWB_SETTLE_FRAMES

    def _process_auto(self, rgb):
        if not self._auto_active():
            return

        now = time.time()
        ae = self.ae_auto.isChecked()
        awb = self.awb_auto.isChecked()

        if self._ae_hold > 0:
            self._ae_hold -= 1
        if self._awb_hold > 0:
            self._awb_hold -= 1

        # Уменьшаем выборку в 4 раза — для статистики этого достаточно
        small = rgb[::2, ::2].astype(np.float32)
        r = small[..., 0]
        g = small[..., 1]
        b = small[..., 2]
        lum = 0.299 * r + 0.587 * g + 0.114 * b

        if ae and self._ae_hold == 0 and now - self._ae_last >= AE_INTERVAL:
            mean = float(lum.mean())
            p_hi = float(np.percentile(lum, AE_HIGHLIGHT_PCT))
            self._ae_luma = (mean if self._ae_luma is None else
                             (1.0 - AE_EMA_ALPHA) * self._ae_luma +
                             AE_EMA_ALPHA * mean)
            self._ae_hi = (p_hi if self._ae_hi is None else
                           (1.0 - AE_EMA_ALPHA) * self._ae_hi +
                           AE_EMA_ALPHA * p_hi)
            self._ae_last = now
            self._auto_exposure_step(self._ae_luma, self._ae_hi)

        if awb and self._awb_hold == 0 and now - self._awb_last >= AWB_INTERVAL:
            mask = (lum > AWB_MIN_LUMA) & (lum < AWB_MAX_LUMA)
            if int(mask.sum()) >= 50:
                mr = float(r[mask].mean())
                mg = float(g[mask].mean())
                mb = float(b[mask].mean())
                self._awb_last = now
                self._auto_wb_step(mr, mg, mb)

    def _auto_exposure_step(self, mean, p_hi):
        ev = float(self.ae_ev.value())
        target = max(20.0, min(230.0, AE_TARGET * (2.0 ** ev)))
        min_mean = max(30.0, min(200.0, AE_MIN_MEAN * (2.0 ** ev)))

        ratio = 1.0
        if abs(mean - target) > AE_DEADBAND:
            ratio = target / max(mean, 1.0)

        # Защита от пересвета: прижимаем яркие пиксели, но не в ущерб всей сцене
        if p_hi > AE_HIGHLIGHT_MAX:
            hi_ratio = AE_HIGHLIGHT_MAX / p_hi
            floor_ratio = min_mean / max(mean, 1.0)
            hi_ratio = max(hi_ratio, floor_ratio)
            ratio = min(ratio, hi_ratio)

        ratio = max(1.0 / AE_MAX_STEP, min(AE_MAX_STEP, ratio))
        if abs(ratio - 1.0) < 0.01:
            return

        exp = int(self.exp_spin.value())
        code = self._ag_code()

        # Сначала двигаем экспозицию, остаток добираем усилением.
        # Экспозиция при антифликере кратна полупериоду сети.
        new_exp = self._snap_exposure(int(round(exp * ratio)))
        achieved = new_exp / max(exp, 1)
        rest = ratio / achieved

        new_code = code
        if abs(rest - 1.0) > 0.02:
            delta = int(round(20.0 * math.log10(rest) / AG_STEP_DB))
            delta = max(-8, min(8, delta))
            new_code = max(AG_MIN_CODE, min(AG_MAX_CODE, code + delta))

        if new_exp != exp or new_code != code:
            self._set_exposure_ui(new_exp)
            self._set_gain_ui(new_code)
            # E/G, а не X: работает и со старой прошивкой, где X ещё нет.
            self._send_exposure(new_exp)
            self._send_gain(new_code * 300)
            # Даём пайплайну (сенсор -> DCMIPP -> JPEG -> USB) устояться
            self._ae_hold = AE_SETTLE_FRAMES
            self._ae_luma = None
            self._ae_hi = None

    def _auto_wb_step(self, mr, mg, mb):
        if mr < 1.0 or mg < 1.0 or mb < 1.0:
            return

        r = self.wb_r_slider.value()
        b = self.wb_b_slider.value()

        # Тянем средние R и B к среднему G (gray-world), с ограничением шага
        ratio_r = max(0.5, min(2.0, mg / mr))
        ratio_b = max(0.5, min(2.0, mg / mb))
        new_r = int(round(r * ratio_r ** AWB_ALPHA))
        new_b = int(round(b * ratio_b ** AWB_ALPHA))
        new_r = max(WB_MIN_MILLI, min(WB_MAX_MILLI, new_r))
        new_b = max(WB_MIN_MILLI, min(WB_MAX_MILLI, new_b))

        if new_r != r or new_b != b:
            self._set_wb_ui(new_r, new_b)
            self._send_wb()
            self._awb_hold = AWB_SETTLE_FRAMES

    # ---------------- Порты ----------------
    def _refresh_ports(self):
        ports = list_ports()
        current = self.port_cb.currentData()

        self.port_cb.blockSignals(True)
        self.port_cb.clear()
        for p in ports:
            label = f"{p.device} — {p.description}" if p.description else p.device
            self.port_cb.addItem(label, p.device)
        if current:
            idx = self.port_cb.findData(current)
            if idx >= 0:
                self.port_cb.setCurrentIndex(idx)
        self.port_cb.blockSignals(False)

        if self.reader is None:
            self.btn_conn.setEnabled(bool(ports))
            if not ports:
                self.status.setText(
                    "Не найдено устройств STM-CAM (проверьте USB и прошивку)")

    # ---------------- Подключение ----------------
    def _toggle(self):
        if self.reader is not None:
            self._disconnect()
            return
        port = self.port_cb.currentData()
        if not port:
            self.btn_conn.setChecked(False)
            QtWidgets.QMessageBox.warning(self, "Порт", "Выберите порт STM-CAM")
            return
        self._connect(port)

    def _connect(self, port):
        self.reader = Reader(port)
        self.reader.frame_received.connect(self._on_frame)
        self.reader.error.connect(self._on_error)
        self.reader.opened.connect(self._on_reader_opened)
        self.reader.start()

        self.btn_conn.setChecked(True)
        self.btn_conn.setText("Отключиться")
        self.port_cb.setEnabled(False)
        self.btn_refresh.setEnabled(False)
        self.status.setText(f"Подключено к {port}, жду кадр...")

    def _on_reader_opened(self):
        # Порт открыт — применяем текущие значения из UI
        value = self._clamp_exposure(self.exp_spin.value())
        self._set_exposure_value(value)
        self._send_exposure(value)
        self._send_gain(self._ag_code() * 300)
        self._send_wb()
        self._send_blc()
        self._send_contrast_lut()
        self._send_contrast_enable()
        self._send_bpr_enable()
        if self.bpr_auto.isChecked():
            self._send_bpr_auto()
        else:
            self._send_bpr_strength()
        self._bpr_last = 0.0
        self._request_bpr_status()
        self._send_output_res()
        self._send_bit_depth()
        self._send_video_format()
        self._last_fid = None
        self._ae_luma = None
        self._ae_hi = None
        self._ae_hold = AE_SETTLE_FRAMES
        self._awb_hold = AWB_SETTLE_FRAMES

    def _disconnect(self):
        if self.reader is not None:
            self.reader.stop()
            self.reader.wait()          # read() имеет timeout 0.2 c
            self.reader = None
        self.btn_conn.setChecked(False)
        self.btn_conn.setText("Подключиться")
        self.port_cb.setEnabled(True)
        self.btn_refresh.setEnabled(True)
        self.btn_conn.setEnabled(self.port_cb.count() > 0)
        self.status.setText("Не подключено")
        self._last_fid = None
        self._ae_hold = 0
        self._awb_hold = 0
        self.btn_blc_cal.setEnabled(True)

    def _on_error(self, message):
        if self.reader is not None:
            self._disconnect()
        QtWidgets.QMessageBox.critical(self, "Ошибка", message)

    # ---------------- Кадры ----------------
    def _on_frame(self, frame):
        magic, fid, _w, _h, data = frame
        if magic == b"BLK1":
            self._last_fid = fid
            self.btn_blc_cal.setEnabled(True)
            for widget in (self.blc_r_spin, self.blc_g_spin, self.blc_b_spin):
                widget.setEnabled(True)
            if len(data) >= 4:
                ok, r, g, b = data[0], data[1], data[2], data[3]
                if ok:
                    self._set_blc_ui(r, g, b)
                    self.status.setText(f"BLC откалиброван: {r}/{g}/{b}")
                else:
                    self.status.setText(
                        "BLC: сцена светлая — накройте объектив и повторите")
            return

        if magic == b"BPR1":
            self._last_fid = fid
            if len(data) >= 4:
                flags = data[0]
                strength = data[1]
                badcnt = data[2] | (data[3] << 8)
                self._set_bpr_ui(flags, strength, badcnt)
            return

        self.frame = frame
        fid = frame[1]
        if self._last_fid is not None and fid != self._last_fid + 1:
            # Кадры потерялись — старые измерения больше не актуальны
            self._ae_luma = None
            self._ae_hi = None
            self._ae_last = 0.0
            self._ae_hold = AE_SETTLE_FRAMES
            self._awb_last = 0.0
            self._awb_hold = AWB_SETTLE_FRAMES
        self._last_fid = fid
        self._fps_n += 1
        now = time.time()
        if now - self._bpr_last >= 1.0:
            self._bpr_last = now
            self._request_bpr_status()
        if now - self._fps_t >= 1.0:
            self.fps = self._fps_n / (now - self._fps_t)
            self._fps_n = 0
            self._fps_t = now
        self._render()

    def _render(self):
        if self.frame is None:
            return
        magic, fid, w, h, data = self.frame
        stats_rgb = None
        hist_rgb = None
        clip = self.clip_warn.isChecked()
        clip_pct = 0.0
        hdr = self.hdr_cb.isChecked()
        try:
            if magic == b"JPG1":
                img = Image.open(io.BytesIO(data)).convert("RGB")
                arr = np.asarray(img)
                hist_rgb = arr
                if hdr:
                    self._publish_histogram(hist_rgb)
                    self._hdr_on_frame(arr, w, h)
                    self.view.set_image(self.qimage)
                    self.status.setText(
                        f"кадр {fid}   {w}x{h}   {self.fps:.1f} fps   "
                        f"HDR {self._hdr_long_us // 1000}/"
                        f"{self._hdr_short_us // 1000} мс")
                    return
                tone = self._tone_active()
                if clip or tone:
                    raw = np.array(arr, copy=True)
                    disp = self._display_rgb(raw)
                    if clip:
                        lum = (0.299 * raw[..., 0] + 0.587 * raw[..., 1] +
                               0.114 * raw[..., 2])
                        mask = lum >= 250.0
                        clip_pct = 100.0 * float(mask.mean())
                        disp[mask] = (255, 0, 255)
                    hh, ww, _ = disp.shape
                    self.qimage = QtGui.QImage(disp.data, ww, hh, 3 * ww, RGB888).copy()
                else:
                    self.qimage = pil_to_qimage(img)
                if self._auto_active():
                    stats_rgb = arr
                extra = f"JPEG {len(data) // 1024} KB"
            else:
                rgb, mn, mx = rgb565_to_rgb(data, w, h)
                hist_rgb = rgb
                if hdr:
                    self._publish_histogram(hist_rgb)
                    self._hdr_on_frame(rgb, w, h)
                    self.view.set_image(self.qimage)
                    self.status.setText(
                        f"кадр {fid}   {w}x{h}   {self.fps:.1f} fps   "
                        f"HDR {self._hdr_long_us // 1000}/"
                        f"{self._hdr_short_us // 1000} мс")
                    return
                tone = self._tone_active()
                if clip or tone:
                    disp = self._display_rgb(rgb)
                    if clip:
                        lum = (0.299 * rgb[..., 0] + 0.587 * rgb[..., 1] +
                               0.114 * rgb[..., 2])
                        mask = lum >= 250.0
                        clip_pct = 100.0 * float(mask.mean())
                        disp[mask] = (255, 0, 255)
                    hh, ww, _ = disp.shape
                    self.qimage = QtGui.QImage(disp.data, ww, hh, 3 * ww, RGB888).copy()
                else:
                    hh, ww, _ = rgb.shape
                    self.qimage = QtGui.QImage(rgb.tobytes(), ww, hh, 3 * ww, RGB888).copy()
                if self._auto_active():
                    stats_rgb = rgb
                extra = f"RGB565 min {mn} max {mx}"
        except Exception as e:
            self.status.setText(f"Ошибка декодирования кадра {fid}: {e}")
            return

        self._publish_histogram(hist_rgb)

        if stats_rgb is not None:
            self._process_auto(stats_rgb)

        if clip:
            extra += f"   пересвет {clip_pct:.1f}%"
        extra += (f"   BLC {self.blc_r_spin.value()}/"
                  f"{self.blc_g_spin.value()}/"
                  f"{self.blc_b_spin.value()}")
        self.view.set_image(self.qimage)
        self.status.setText(f"кадр {fid}   {w}x{h}   {self.fps:.1f} fps   {extra}")

    # ---------------- Сохранение ----------------
    def _save(self):
        if self.qimage is None:
            return
        path, _ = QtWidgets.QFileDialog.getSaveFileName(
            self, "Сохранить кадр", "",
            "PNG (*.png);;JPEG (*.jpg *.jpeg)")
        if not path:
            return
        fmt = "JPEG" if path.lower().endswith((".jpg", ".jpeg")) else "PNG"
        if not self.qimage.save(path, fmt, 95):
            QtWidgets.QMessageBox.warning(self, "Сохранение",
                                          f"Не удалось сохранить {path}")

    # ---------------- Закрытие ----------------
    def closeEvent(self, event):
        self._disconnect()
        if self.hist_window is not None:
            self.hist_window.close()
        if getattr(self, "hist_worker", None) is not None:
            self.hist_worker.stop()
            self.hist_worker.wait(1000)
        super().closeEvent(event)


def main():
    app = QtWidgets.QApplication([])
    win = App()
    win.show()
    raise SystemExit(app.exec())


if __name__ == "__main__":
    main()
