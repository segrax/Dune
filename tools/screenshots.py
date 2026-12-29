"""Retake the README's screenshots from the real game.

    python tools/screenshots.py WORKDIR [SHOT ...]

WORKDIR is a scratch folder holding a COPY of DUNE.DAT and the saves
DUNE37S0..4.SAV from data/ (never data/ itself: loading writes nothing,
but the game owns that folder). The script copies build/Release/dune.exe
there, writes a quiet dune.cfg (volumes 0, balloon captions), starts the
game with --palace, sizes the client area to 960x720 and drives it with
posted mouse messages, as a player would, then saves the client area as
screenshots/SHOT.png. With no SHOT names it takes them all:

    palace   new game, talk to Duke Leto in the throne room
    map      Log 2 (DUNE37S2.SAV), See Dune map
    cockpit  "Last entering new sietch" (DUNE37S4.SAV), Take an ornithopter
    takeoff  the same, then pick a sietch: the ornithopter lifts off
    planet   Log 2 with the enhancements on, the map zoomed out to the
             whole planet (the optional map zoom)

Saved games are loaded the DOS way, from the palace mirror's Load Game.
The timings are real waits, so look at the pictures before committing them.
Windows only; needs Python 3 and nothing else.
"""
import ctypes
import ctypes.wintypes as wt
import os
import shutil
import struct
import subprocess
import sys
import time
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXE = os.path.join(ROOT, "build", "Release", "dune.exe")
OUT = os.path.join(ROOT, "screenshots")
WIDTH, HEIGHT = 960, 720

user32 = ctypes.windll.user32
gdi32 = ctypes.windll.gdi32
user32.SetProcessDPIAware()
user32.FindWindowA.restype = wt.HWND
user32.PostMessageA.argtypes = [wt.HWND, wt.UINT, wt.WPARAM, wt.LPARAM]
user32.GetDC.restype = wt.HDC
user32.GetDC.argtypes = [wt.HWND]
user32.ReleaseDC.argtypes = [wt.HWND, wt.HDC]
user32.PrintWindow.argtypes = [wt.HWND, wt.HDC, wt.UINT]
gdi32.CreateCompatibleDC.restype = wt.HDC
gdi32.CreateCompatibleDC.argtypes = [wt.HDC]
gdi32.CreateCompatibleBitmap.restype = wt.HBITMAP
gdi32.CreateCompatibleBitmap.argtypes = [wt.HDC, ctypes.c_int, ctypes.c_int]
gdi32.SelectObject.argtypes = [wt.HDC, wt.HGDIOBJ]
gdi32.SelectObject.restype = wt.HGDIOBJ
gdi32.DeleteObject.argtypes = [wt.HGDIOBJ]
gdi32.DeleteDC.argtypes = [wt.HDC]
gdi32.GetDIBits.argtypes = [wt.HDC, wt.HBITMAP, wt.UINT, wt.UINT, ctypes.c_void_p,
                            ctypes.c_void_p, wt.UINT]

WM_MOUSEMOVE, WM_LBUTTONDOWN, WM_LBUTTONUP, WM_MOUSEWHEEL = 0x200, 0x201, 0x202, 0x20A
WS_OVERLAPPEDWINDOW = 0x00CF0000
NORTH = (274, 165)  # the room panel's up arrow


def row(n):
    """The lower panel's command row N (0..4), as a game point."""
    return (160, 163 + 8 * n)


class Game:
    def __init__(self, workdir):
        self.proc = subprocess.Popen([os.path.join(workdir, "dune.exe"), "--palace"], cwd=workdir)
        self.hwnd = None
        for _ in range(200):
            self.hwnd = user32.FindWindowA(b"DuneCD", None)
            if self.hwnd:
                break
            time.sleep(0.1)
        if not self.hwnd:
            raise RuntimeError("no game window")
        r = wt.RECT(0, 0, WIDTH, HEIGHT)
        user32.AdjustWindowRect(ctypes.byref(r), WS_OVERLAPPEDWINDOW, False)
        user32.SetWindowPos(self.hwnd, None, 40, 40, r.right - r.left, r.bottom - r.top, 0x14)
        time.sleep(0.5)
        c = wt.RECT()
        user32.GetClientRect(self.hwnd, ctypes.byref(c))
        if (c.right, c.bottom) != (WIDTH, HEIGHT):
            raise RuntimeError(f"client is {c.right}x{c.bottom}, not {WIDTH}x{HEIGHT}")
        time.sleep(3.5)  # the palace's fade in

    def close(self):
        self.proc.kill()
        self.proc.wait()

    @staticmethod
    def point(x, y):
        """A 320x200 game point in client pixels (the 4:3 picture fills the client)."""
        return ((2 * y + 1) * HEIGHT // 400) << 16 | (2 * x + 1) * WIDTH // 640

    def move(self, at, wait=0.1):
        user32.PostMessageA(self.hwnd, WM_MOUSEMOVE, 0, self.point(*at))
        time.sleep(wait)

    def click(self, at, wait):
        p = self.point(*at)
        for message, buttons in ((WM_MOUSEMOVE, 0), (WM_LBUTTONDOWN, 1), (WM_LBUTTONUP, 0)):
            user32.PostMessageA(self.hwnd, message, buttons, p)
            time.sleep(0.05)
        time.sleep(wait)

    def wheel(self, at, notches, wait):
        """Wheel notches at a game point; negative zooms out."""
        p = self.point(*at)
        c = wt.POINT(p & 0xFFFF, p >> 16)
        user32.ClientToScreen(self.hwnd, ctypes.byref(c))
        delta = (120 if notches > 0 else -120) & 0xFFFF
        for _ in range(abs(notches)):
            user32.PostMessageA(self.hwnd, WM_MOUSEWHEEL, delta << 16,
                                (c.y & 0xFFFF) << 16 | (c.x & 0xFFFF))
            time.sleep(wait)

    def load(self, slot):
        """From the throne room: north to Paul's room, Look at mirror,
        Load game, then slot row SLOT (0 Log 1 .. 3 Last entering new sietch,
        DUNE37S1..S4.SAV)."""
        self.click(NORTH, 4)
        self.click(row(1), 5)   # LOOK AT MIRROR
        self.click(row(1), 4)   # LOAD GAME
        self.click(row(slot), 7)

    def shot(self, name):
        hdc = user32.GetDC(self.hwnd)
        mem = gdi32.CreateCompatibleDC(hdc)
        bmp = gdi32.CreateCompatibleBitmap(hdc, WIDTH, HEIGHT)
        old = gdi32.SelectObject(mem, bmp)
        user32.PrintWindow(self.hwnd, mem, 3)  # PW_CLIENTONLY | PW_RENDERFULLCONTENT
        header = struct.pack("<IiiHHIIiiII", 40, WIDTH, -HEIGHT, 1, 32, 0, 0, 0, 0, 0, 0)
        buf = ctypes.create_string_buffer(WIDTH * HEIGHT * 4)
        gdi32.GetDIBits(mem, bmp, 0, HEIGHT, buf, header, 0)
        gdi32.SelectObject(mem, old)
        gdi32.DeleteObject(bmp)
        gdi32.DeleteDC(mem)
        user32.ReleaseDC(self.hwnd, hdc)
        os.makedirs(OUT, exist_ok=True)
        path = os.path.join(OUT, name + ".png")
        write_png(path, buf.raw)
        print(path)


def write_png(path, bgra):
    rows = bytearray()
    for y in range(HEIGHT):
        line = bgra[y * WIDTH * 4:(y + 1) * WIDTH * 4]
        rgb = bytearray(WIDTH * 3)
        rgb[0::3], rgb[1::3], rgb[2::3] = line[2::4], line[1::4], line[0::4]
        rows += b"\0" + rgb

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", WIDTH, HEIGHT, 8, 2, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(bytes(rows), 9)))
        f.write(chunk(b"IEND", b""))


def start(workdir, enhanced=False):
    with open(os.path.join(workdir, "dune.cfg"), "w", newline="\r\n") as f:
        f.write(f"speech_volume=0\nmusic_volume=0\nlanguage=0\ncaptions=1\n"
                f"enhancements={int(enhanced)}\n")
    return Game(workdir)


def palace(workdir):
    g = start(workdir)
    g.click(row(2), 0.1)    # DUKE LETO ATREIDES
    g.move((60, 120), 3.5)  # off the rows, on the portrait
    g.shot("palace")
    g.close()


def strategy_map(workdir):
    g = start(workdir)
    g.load(1)
    g.click(row(0), 6)      # SEE DUNE MAP
    g.move((160, 40), 1)
    g.shot("map")
    g.close()


def cockpit(workdir):
    g = start(workdir)
    g.load(3)
    g.click(row(1), 3)      # TAKE AN ORNITHOPTER
    g.move((160, 190), 0.3)
    g.shot("cockpit")
    g.close()


def takeoff(workdir):
    g = start(workdir)
    g.load(3)
    g.click(row(1), 4)
    g.click((207, 72), 0.1)  # the sietch at the top right of the destination map
    g.move((160, 190), 3.8)
    g.shot("takeoff")
    g.close()


def planet(workdir):
    g = start(workdir, enhanced=True)
    g.load(1)
    g.click(row(0), 6)
    g.move((160, 40), 1)
    g.wheel((160, 75), -6, 0.6)
    time.sleep(1.5)
    g.shot("planet")
    g.close()


SHOTS = {"palace": palace, "map": strategy_map, "cockpit": cockpit,
         "takeoff": takeoff, "planet": planet}


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    workdir = os.path.abspath(sys.argv[1])
    if os.path.normcase(workdir) == os.path.normcase(os.path.join(ROOT, "data")):
        raise SystemExit("use a copy of data/, not data/ itself")
    if not os.path.exists(os.path.join(workdir, "DUNE.DAT")):
        raise SystemExit("WORKDIR needs a copy of DUNE.DAT and the saves")
    shutil.copy2(EXE, workdir)
    for name in sys.argv[2:] or list(SHOTS):
        SHOTS[name](workdir)


if __name__ == "__main__":
    main()
