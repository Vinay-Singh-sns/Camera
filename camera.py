#!/usr/bin/python3
import gi
gi.require_version("Gtk", "3.0")
gi.require_version("Gst", "1.0")
gi.require_version("GdkPixbuf", "2.0")
from gi.repository import Gtk, Gst, GLib, GdkPixbuf
import datetime
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
import threading
import urllib.request

Gst.init(None)
VERSION = "@VERSION@"
REPO = "Vinay-Singh-sns/Camera"


def modes(device):
    output = subprocess.check_output(
        ["v4l2-ctl", "-d", device, "--list-formats-ext"], text=True,
        env={**os.environ, "LC_ALL": "C"})
    found = set()
    fmt = size = None
    for line in output.splitlines():
        match = re.search(r"\[\d+\]: '(.+?)'", line)
        if match:
            fmt = match[1]
            size = None
        if "Size:" in line:
            size = re.search(r"Discrete (\d+)x(\d+)", line)
        rate = re.search(r"\(([\d.]+) fps", line)
        if size and rate and fmt in ("MJPG", "YUYV"):
            w, h = map(int, size.groups())
            fps = float(rate[1])
            found.add((w, h, fps, fmt))
    return sorted(found, key=lambda m: (m[2] >= 24, m[0]*m[1],
                  min(m[2], 30), m[3] == "YUYV", -m[2]), reverse=True)


def fetch(url, limit):
    with urllib.request.urlopen(url, timeout=25) as response:
        data = response.read(limit + 1)
    if len(data) > limit:
        raise ValueError("Unexpected download size")
    return data


def update():
    api = "https://api.github.com/repos/" + REPO + "/releases/latest"
    release = json.loads(fetch(api, 2000000))
    tag = release["tag_name"]
    if not re.fullmatch(r"v\d+\.\d+\.\d+", tag):
        raise ValueError("Unexpected release tag")
    if subprocess.run(["dpkg", "--compare-versions", tag[1:], "le", VERSION]).returncode == 0:
        return "Already up to date", None
    arch = subprocess.check_output(["dpkg", "--print-architecture"], text=True).strip()
    name = f"sns-camera_{tag[1:]}_{arch}.deb"
    base = f"https://github.com/{REPO}/releases/download/{tag}/"
    checks = fetch(base + "SHA256SUMS", 8192).decode().splitlines()
    data = fetch(base + name, 16000000)
    if hashlib.sha256(data).hexdigest() + "  " + name not in checks:
        raise ValueError("SHA-256 check failed")
    folder = tempfile.TemporaryDirectory()
    path = Path(folder.name) / name
    path.write_bytes(data)
    for field, value in [("Package", "sns-camera"), ("Version", tag[1:]), ("Architecture", arch)]:
        actual = subprocess.check_output(["dpkg-deb", "-f", str(path), field], text=True)
        if actual.strip() != value:
            raise ValueError("Package metadata mismatch")
    return tag, (folder, path)


class Camera(Gtk.Window):
    def __init__(self):
        super().__init__(title="SNS Camera")
        self.set_default_size(1024, 720)
        Gtk.Settings.get_default().set_property("gtk-application-prefer-dark-theme", True)
        self.pipe = None
        self.recording = self.closing = self.stopping = False
        self.folder = Path.home() / "SNS Captures"
        self.folder.mkdir(exist_ok=True)
        self.connect("delete-event", self.close_camera)
        self.connect("destroy", Gtk.main_quit)
        layout = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=10, margin=12)
        self.add(layout)
        top = Gtk.Box(spacing=8)
        layout.pack_start(top, False, False, 0)
        self.devices = Gtk.ComboBoxText()
        self.options = Gtk.ComboBoxText()
        top.add(self.devices)
        top.add(self.options)
        top.add(Gtk.Button.new_with_label("Refresh"))
        top.get_children()[-1].connect("clicked", self.refresh)
        menu = Gtk.Menu()
        item = Gtk.MenuItem(label="Update SNS Camera")
        item.connect("activate", self.check)
        menu.append(item)
        menu.show_all()
        more = Gtk.MenuButton()
        more.set_label("⋯")
        more.set_popup(menu)
        top.pack_end(more, False, False, 0)
        self.preview = Gtk.Box()
        layout.pack_start(self.preview, True, True, 0)
        controls = Gtk.Box(spacing=12)
        controls.set_halign(Gtk.Align.CENTER)
        layout.add(controls)
        self.mic = Gtk.CheckButton(label="Microphone")
        controls.add(self.mic)
        self.photo = Gtk.Button(label="Take photo")
        self.photo.connect("clicked", self.capture)
        controls.add(self.photo)
        self.video = Gtk.Button(label="Record")
        self.video.connect("clicked", self.toggle)
        controls.add(self.video)
        gallery = Gtk.Button(label="Open captures")
        gallery.connect("clicked", lambda *_: subprocess.Popen(["xdg-open", str(self.folder)]))
        controls.add(gallery)
        self.status = Gtk.Label(label="SNS Camera " + VERSION, wrap=True)
        layout.add(self.status)
        self.top = top
        self.devices.connect("changed", self.select)
        self.options.connect("changed", self.start)
        self.refresh()

    def reset(self):
        if self.pipe:
            self.pipe.get_bus().remove_signal_watch()
            self.pipe.set_state(Gst.State.NULL)
            self.pipe = None
        for widget in self.preview.get_children():
            self.preview.remove(widget)
        self.recording = self.stopping = False
        self.video.set_label("Record")
        self.top.set_sensitive(True)
        self.mic.set_sensitive(True)
        self.video.set_sensitive(False)
        self.photo.set_sensitive(False)

    def refresh(self, *_):
        self.reset()
        self.devices.remove_all()
        self.available = {}
        for path in sorted(Path("/dev").glob("video[0-9]*")):
            try:
                choices = modes(str(path))
            except subprocess.CalledProcessError:
                continue
            if choices:
                self.available[str(path)] = choices
                self.devices.append(str(path), str(path))
        if self.available:
            self.devices.set_active(0)
        else:
            self.status.set_text("No accessible MJPG/YUYV webcam. Check permissions and refresh.")

    def select(self, *_):
        self.options.remove_all()
        for w, h, fps, fmt in self.available.get(self.devices.get_active_id(), []):
            self.options.append_text(f"{w} × {h}   {fps:g} fps   {fmt}")
        self.options.set_active(0)

    def filename(self, suffix):
        return self.folder / (datetime.datetime.now().strftime("%Y%m%d-%H%M%S-%f") + suffix)

    def start(self, *_, record=False):
        self.reset()
        index = self.options.get_active()
        if index < 0:
            return
        device = self.devices.get_active_id()
        w, h, fps, fmt = self.available[device][index]
        caps = "image/jpeg" if fmt == "MJPG" else "video/x-raw,format=YUY2"
        # Accept the driver's exact fractional rate around its rounded V4L2 listing.
        rate = round(fps * 1000)
        spec = (f"v4l2src device={device} ! {caps},width={w},height={h},"
                f"framerate=[{rate-1}/1000,{rate+1}/1000] ! ")
        if fmt == "MJPG":
            spec += "jpegdec ! "
        spec += ("tee name=t t. ! queue leaky=downstream max-size-buffers=2 ! "
                 "videoconvert ! gtksink name=view sync=false "
                 "t. ! queue leaky=downstream max-size-buffers=1 ! videoconvert ! "
                 "gdkpixbufsink name=still post-messages=false sync=false ")
        if record:
            self.output = self.filename(".mkv")
            spec += ("t. ! queue ! videoconvert ! video/x-raw,format=I420 ! "
                     "x264enc pass=qual quantizer=17 speed-preset=veryfast tune=zerolatency ! "
                     "h264parse ! matroskamux name=mux ! filesink name=file ")
            if self.mic.get_active():
                spec += "pulsesrc ! queue ! audioconvert ! audioresample ! opusenc ! queue ! mux. "
        try:
            self.pipe = Gst.parse_launch(spec)
            if record:
                self.pipe.get_by_name("file").set_property("location", str(self.output))
            widget = self.pipe.get_by_name("view").get_property("widget")
            self.preview.pack_start(widget, True, True, 0)
            widget.show()
            bus = self.pipe.get_bus()
            bus.add_signal_watch()
            bus.connect("message", self.message)
            self.recording = record
            self.top.set_sensitive(not record)
            self.mic.set_sensitive(not record)
            self.photo.set_sensitive(True)
            self.video.set_sensitive(True)
            self.video.set_label("Stop" if record else "Record")
            self.status.set_text("● Recording" if record else "SNS Camera " + VERSION)
            if self.pipe.set_state(Gst.State.PLAYING) == Gst.StateChangeReturn.FAILURE:
                raise RuntimeError("Cannot open stream. Close other camera apps or try another mode.")
        except Exception as error:
            self.reset()
            self.status.set_text(str(error))

    def message(self, bus, msg):
        if not self.pipe or bus != self.pipe.get_bus():
            return
        if msg.type == Gst.MessageType.ERROR:
            error = msg.parse_error()[0].message
            self.reset()
            self.status.set_text(error + " • Try Refresh or another mode.")
            if self.closing:
                self.destroy()
        elif msg.type == Gst.MessageType.EOS:
            saved = self.recording
            self.reset()
            if self.closing:
                self.destroy()
            elif saved:
                self.start()
                if self.pipe:
                    self.status.set_text("Saved " + self.output.name)

    def capture(self, *_):
        frame = self.pipe.get_by_name("still").get_property("last-pixbuf")
        if frame:
            path = self.filename(".png")
            try:
                frame.savev(str(path), "png", [], [])
                self.status.set_text(f"Saved {path.name} • {frame.get_width()} × {frame.get_height()}")
            except GLib.Error as error:
                self.status.set_text(str(error))

    def toggle(self, *_):
        if not self.recording:
            self.start(record=True)
        elif not self.stopping:
            self.stopping = True
            self.video.set_sensitive(False)
            self.status.set_text("Saving…")
            self.pipe.send_event(Gst.Event.new_eos())

    def close_camera(self, *_):
        if self.recording:
            self.closing = True
            self.toggle()
            return True
        self.reset()
        return False

    def check(self, item):
        item.set_sensitive(False)
        self.status.set_text("Checking GitHub Releases…")
        def worker():
            try:
                result = update()
            except Exception as error:
                result = ("Update unavailable • " + str(error), None)
            GLib.idle_add(self.offer, item, *result)
        threading.Thread(target=worker, daemon=True).start()

    def offer(self, item, message, package):
        item.set_sensitive(True)
        self.status.set_text(message)
        if not package or self.recording:
            return
        folder, path = package
        dialog = Gtk.MessageDialog(transient_for=self, modal=True, text="SNS Camera " + message)
        dialog.format_secondary_text("SHA-256 verified. Ubuntu will ask for authorization.")
        dialog.add_button("Cancel", Gtk.ResponseType.CANCEL)
        dialog.add_button("Install and restart", Gtk.ResponseType.OK)
        answer = dialog.run()
        dialog.destroy()
        if answer == Gtk.ResponseType.OK:
            self.reset()
            result = subprocess.run(["pkexec", "/usr/bin/apt-get", "install", "-y", str(path)])
            folder.cleanup()
            if result.returncode == 0:
                os.execl("/usr/bin/sns-camera", "sns-camera")
            self.start()
            self.status.set_text("Installation cancelled or failed")


if __name__ == "__main__":
    window = Camera()
    window.show_all()
    Gtk.main()
