"""Film native viewport frames while the player operates the astronaut."""
import subprocess
import threading
import time
from native_play import DESKTOP, USER32


class NativeTake:
    def __init__(self, game, filename="astronaut-boarding.mp4"):
        self.game = game
        self.filename = filename
        self.original = game.key
        self.motion_keys = set()
        self.running = threading.Event()
        self.capturing = threading.Event()
        self.ready = threading.Event()
        self.errors = []

    def __enter__(self):
        self.running.set()
        self.worker = threading.Thread(target=self.encode)
        self.worker.start()
        self.ready.wait(8.)
        if self.errors:
            raise RuntimeError(str(self.errors[0]))
        self.game.key = self.key
        return self

    def key(self, name, down):
        self.original(name, down)
        if name not in {"W","A","S","D","Q","E","F","F1","G","C","X","SPACE","CTRL","SHIFT","LEFT","RIGHT"}:
            return
        if down: self.motion_keys.add(name)
        else: self.motion_keys.discard(name)
        if self.motion_keys: self.capturing.set()
        else: self.capturing.clear()

    def encode(self):
        try:
            if not USER32.SetThreadDesktop(DESKTOP):
                raise RuntimeError("Cannot access the game's recording desktop")
            width, height = self.game.view().size
            fps = 20
            output = self.game.data / self.filename
            args = ["ffmpeg","-v","error","-y","-f","rawvideo","-pixel_format","rgb24","-video_size",
                    f"{width}x{height}","-framerate",str(fps),"-i","pipe:0","-an","-c:v","libx264",
                    "-preset","veryfast","-crf","18","-pix_fmt","yuv420p","-movflags","+faststart",str(output)]
            with subprocess.Popen(args, stdin=subprocess.PIPE) as encoder:
                self.ready.set()
                while self.running.is_set():
                    if not self.capturing.wait(.1):
                        continue
                    start = time.monotonic()
                    encoder.stdin.write(self.game.view().tobytes())
                    time.sleep(max(0., 1/fps - (time.monotonic()-start)))
                encoder.stdin.close()
                if encoder.wait():
                    raise RuntimeError("The viewport capture failed to encode")
        except Exception as err:
            self.errors.append(err)
            self.ready.set()

    def __exit__(self, kind, error, trace):
        self.game.key = self.original
        self.running.clear()
        self.worker.join(12.)
        if kind is None and self.errors:
            raise RuntimeError(str(self.errors[0]))

