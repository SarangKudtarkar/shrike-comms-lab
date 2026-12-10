#!/usr/bin/env python3
"""Optional Qt (PySide6) serial monitor: ping / version / temperature, with an
auto-poll checkbox. Shows signals/slots, QSerialPort and QTimer.
   pip install PySide6 ; python3 monitor_qt.py /dev/ttyACM0"""
import sys

from PySide6.QtCore import QTimer
from PySide6.QtSerialPort import QSerialPort
from PySide6.QtWidgets import (QApplication, QCheckBox, QHBoxLayout, QLabel,
                               QPlainTextEdit, QPushButton, QVBoxLayout, QWidget)

import shrike_proto as sp


class Monitor(QWidget):
    def __init__(self, port_name: str):
        super().__init__()
        self.setWindowTitle("shrike-comms-lab monitor")
        self.parser = sp.Parser()
        self.port = QSerialPort(port_name)
        self.port.setBaudRate(115200)
        if not self.port.open(QSerialPort.ReadWrite):
            raise SystemExit(f"cannot open {port_name}: {self.port.errorString()}")
        self.port.readyRead.connect(self.on_ready_read)  # signal -> slot

        self.temp_label = QLabel("temperature: --")
        self.log = QPlainTextEdit(readOnly=True)
        ping, ver, temp = QPushButton("Ping"), QPushButton("Version"), QPushButton("Temp")
        self.auto = QCheckBox("auto-poll temperature (1 s)")
        ping.clicked.connect(lambda: self.send(sp.CMD_PING, b"qt-ping"))
        ver.clicked.connect(lambda: self.send(sp.CMD_VERSION))
        temp.clicked.connect(lambda: self.send(sp.CMD_TEMP))
        self.timer = QTimer(self)
        self.timer.timeout.connect(lambda: self.send(sp.CMD_TEMP))
        self.auto.toggled.connect(lambda on: self.timer.start(1000) if on else self.timer.stop())

        row = QHBoxLayout()
        for w in (ping, ver, temp, self.auto):
            row.addWidget(w)
        col = QVBoxLayout(self)
        col.addLayout(row)
        col.addWidget(self.temp_label)
        col.addWidget(self.log)

    def send(self, cmd, payload=b""):
        self.port.write(sp.encode(cmd, payload))

    def on_ready_read(self):
        for b in bytes(self.port.readAll()):
            msg = self.parser.feed(b)
            if not msg:
                continue
            cmd, data = msg
            if cmd == (sp.CMD_TEMP | sp.RESP_FLAG) and data and data[0] == 0:
                c = int.from_bytes(data[1:3], "big", signed=True)
                self.temp_label.setText(f"temperature: {c / 100:.2f} C")
            self.log.appendPlainText(f"cmd=0x{cmd:02x} status={data[0] if data else '?'} data={data[1:]!r}")


if __name__ == "__main__":
    app = QApplication(sys.argv)
    w = Monitor(sys.argv[1] if len(sys.argv) > 1 else "/dev/ttyACM0")
    w.resize(560, 360)
    w.show()
    sys.exit(app.exec())
