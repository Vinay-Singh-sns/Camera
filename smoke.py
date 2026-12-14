"""Exercise the installed application without requiring a physical webcam."""
import runpy
import tempfile
import time
from pathlib import Path
from unittest.mock import patch

app = runpy.run_path("/usr/bin/sns-camera", run_name="sns_camera")
Gtk, Gst = app["Gtk"], app["Gst"]
parse = Gst.parse_launch


def synthetic(spec):
    return parse(spec.replace("v4l2src device=/dev/video0", "videotestsrc is-live=true"))


def wait_until(ready):
    deadline = time.monotonic() + 8
    while not ready():
        if time.monotonic() > deadline:
            raise RuntimeError(window.status.get_text())
        Gtk.main_iteration_do(False)
        time.sleep(0.01)


with tempfile.TemporaryDirectory() as folder, patch.object(Gst, "parse_launch", synthetic):
    window = app["Camera"]()
    window.folder = Path(folder)
    window.available = {"/dev/video0": [(640, 480, 30, "YUYV")]}
    window.devices.append("/dev/video0", "Test source")
    window.devices.set_active(0)
    window.show_all()
    wait_until(lambda: window.pipe and window.pipe.get_by_name("still").get_property("last-pixbuf"))
    window.capture()
    assert next(Path(folder).glob("*.png")).stat().st_size > 100
    window.toggle()
    wait_until(lambda: window.pipe and window.pipe.query_position(Gst.Format.TIME)[1] > Gst.SECOND)
    assert window.recording
    window.toggle()
    wait_until(lambda: not window.recording)
    assert window.output.stat().st_size > 100
    window.reset()
