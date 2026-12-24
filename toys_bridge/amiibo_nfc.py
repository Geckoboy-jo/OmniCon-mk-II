"""NTAG215 tag emulation for amiibo figures.

An amiibo dump is a raw 540-byte NTAG215 image (135 pages x 4 bytes):

  pages 0-1   7-byte UID (bytes 0-2, 4-7) with BCC0 at byte 3, BCC1 at byte 8
  page  2     lock bytes (read-only)
  page  3     capability container (read-only)
  pages 4-129 user data; the 8-byte amiibo id lives at offset 0x54 (page 21)
  pages 130-134 dynamic lock / config / PWD / PACK

Emulators such as Cemu, Citra and Ryujinx consume the raw .bin image; this
class provides validated page-level access so the bridge can serve reads and
writes exactly like the physical tag, and persist game-written data.
"""

from __future__ import annotations

import re

PAGE_SIZE = 4
PAGES = 135
TAG_SIZE = PAGES * PAGE_SIZE
READ_ONLY_PAGES = frozenset((0, 1, 2, 3))
AMIIBO_ID_OFFSET = 0x54
FLIPPER_HEADER = b"Filetype: Flipper NFC device"


def is_flipper_nfc(data: bytes) -> bool:
    return data.startswith(FLIPPER_HEADER)


def amiibo_image(data: bytes) -> bytes:
    """Read raw tag bytes or the pages of a complete Flipper NTAG215 file."""
    if not is_flipper_nfc(data):
        return data
    try:
        text = data.decode("utf-8")
    except UnicodeDecodeError as exc:
        raise ValueError("Flipper NFC file is not valid UTF-8") from exc
    fields = {}
    pages = {}
    for line in text.splitlines():
        if not line or line.startswith("#"):
            continue
        key, separator, value = line.partition(":")
        if not separator:
            raise ValueError("malformed Flipper NFC line")
        value = value.strip()
        if key.startswith("Page "):
            number = key[5:]
            if not number.isdecimal():
                raise ValueError("invalid Flipper page number")
            page = int(number)
            tokens = value.split()
            if (page >= PAGES or page in pages or len(tokens) != PAGE_SIZE or
                    any(re.fullmatch(r"[0-9a-fA-F]{2}", token) is None
                        for token in tokens)):
                raise ValueError("invalid, unreadable, or duplicate Flipper page %d" % page)
            pages[page] = bytes(int(token, 16) for token in tokens)
        else:
            if key in fields:
                raise ValueError("duplicate Flipper field: %s" % key)
            fields[key] = value
    expected = {"Filetype": "Flipper NFC device", "Version": "4",
                "Device type": "NTAG/Ultralight",
                "Data format version": "2",
                "NTAG/Ultralight type": "NTAG215",
                "Pages total": str(PAGES), "Pages read": str(PAGES)}
    for key, value in expected.items():
        if fields.get(key) != value:
            raise ValueError("unsupported or incomplete Flipper NFC field: %s" % key)
    if len(pages) != PAGES:
        raise ValueError("Flipper NFC file does not contain all 135 pages")
    return b"".join(pages[page] for page in range(PAGES))


class NTAG215:
    def __init__(self, data: bytes, path: str = ""):
        if len(data) != TAG_SIZE:
            raise ValueError("NTAG215 image must be %d bytes" % TAG_SIZE)
        self._data = bytearray(data)
        self.path = path
        self.dirty = False
        self._flipper_source = False
        self._source_image = bytes(data)

    @classmethod
    def from_file(cls, path: str) -> NTAG215:
        with open(path, "rb") as handle:
            data = handle.read()
        tag = cls(amiibo_image(data), path)
        tag._flipper_source = is_flipper_nfc(data)
        return tag

    @property
    def uid(self) -> bytes:
        return bytes(self._data[0:3]) + bytes(self._data[4:8])

    @property
    def amiibo_id(self) -> bytes:
        return bytes(self._data[AMIIBO_ID_OFFSET:AMIIBO_ID_OFFSET + 8])

    def read_page(self, page: int) -> bytes:
        if not 0 <= page < PAGES:
            raise ValueError("page out of range")
        start = page * PAGE_SIZE
        return bytes(self._data[start:start + PAGE_SIZE])

    def read_pages(self, first: int, count: int) -> bytes:
        return b"".join(self.read_page(first + i) for i in range(count))

    def write_page(self, page: int, data: bytes) -> bool:
        if not 0 <= page < PAGES or len(data) != PAGE_SIZE:
            raise ValueError("bad page write")
        if page in READ_ONLY_PAGES:
            return False
        start = page * PAGE_SIZE
        self._data[start:start + PAGE_SIZE] = data
        self.dirty = True
        return True

    def save(self, path: str = "") -> str:
        target = path or self.path
        if not target:
            raise ValueError("no path to save to")
        data = bytes(self._data)
        if self._flipper_source and target == self.path:
            with open(target, "rb") as handle:
                original = handle.read()
            if not is_flipper_nfc(original) or amiibo_image(original) != self._source_image:
                raise ValueError("Flipper NFC source changed since it was loaded")
            text = original.decode("utf-8")

            def replace_page(match):
                page = int(match.group(2))
                content = data[page * PAGE_SIZE:(page + 1) * PAGE_SIZE]
                return match.group(1) + " " + " ".join("%02X" % byte for byte in content)

            data = re.sub(r"^(Page ([0-9]+):)[^\r\n]*", replace_page,
                          text, flags=re.MULTILINE).encode("utf-8")
        with open(target, "wb") as handle:
            handle.write(data)
        if target == self.path:
            self._source_image = bytes(self._data)
        self.dirty = False
        return target

    def image(self) -> bytes:
        return bytes(self._data)


def bcc0(uid_first3: bytes) -> int:
    return 0x88 ^ uid_first3[0] ^ uid_first3[1] ^ uid_first3[2]


def bcc1(uid_last4: bytes) -> int:
    return uid_last4[0] ^ uid_last4[1] ^ uid_last4[2] ^ uid_last4[3]
