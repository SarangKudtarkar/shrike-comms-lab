"""Same framing as firmware/proto.c, written independently in Python.
Frame: 0xA5 | LEN | CMD | PAYLOAD | CRC16-CCITT-FALSE (hi, lo) over LEN,CMD,PAYLOAD."""

SOF = 0xA5
MAX_PAYLOAD = 64
RESP_FLAG = 0x80
CMD_PING, CMD_VERSION, CMD_TEMP = 0x01, 0x02, 0x03


def crc16(data: bytes, crc: int = 0xFFFF) -> int:
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def encode(cmd: int, payload: bytes = b"") -> bytes:
    if len(payload) > MAX_PAYLOAD:
        raise ValueError("payload too long")
    body = bytes([len(payload), cmd]) + payload
    return bytes([SOF]) + body + crc16(body).to_bytes(2, "big")


class Parser:
    """Byte-at-a-time parser; feed() returns (cmd, payload) when a frame completes."""

    def __init__(self):
        self.reset()

    def reset(self):
        self.buf = bytearray()
        self.need = None

    def feed(self, byte: int):
        if not self.buf:
            if byte == SOF:
                self.buf.append(byte)
            return None
        self.buf.append(byte)
        if len(self.buf) == 2:
            if byte > MAX_PAYLOAD:
                self.reset()
                return None
            self.need = 5 + byte
        if self.need and len(self.buf) == self.need:
            frame = bytes(self.buf)
            self.reset()
            if crc16(frame[1:-2]) == int.from_bytes(frame[-2:], "big"):
                return frame[2], frame[3:-2]
        return None
