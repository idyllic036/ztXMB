"""Which external drive a path is on, for zrn-games and zrn-proton.

A game is remembered as MEDIA/FOLDER/..., FOLDER being the name its drive was mounted
under at first. That path never changes: the id, the prefix and the key profile hang on it.
drives.json says which drive (partition UUID) FOLDER stands for, so the drive may be
renamed, or another one may have its name."""
import fcntl, json, os, subprocess, tempfile
from pathlib import Path


class Media:
    def __init__(self, root, data):
        self.root, self.file, self._mounts = Path(root), Path(data) / "drives.json", None
        try:
            self.known = self.valid(json.loads(self.file.read_text()))
        except (OSError, ValueError):
            self.known = {}

    @staticmethod
    def valid(d):
        return {k: v for k, v in d.items() if isinstance(v, dict) and isinstance(v.get("id"), str)
                and isinstance(v.get("name"), str)} if isinstance(d, dict) else {}

    def mounts(self):
        """{name of the folder: (id, name to show)} of what is mounted now"""
        if self._mounts is None:
            self._mounts = {}
            try:
                r = subprocess.run(["lsblk", "--json", "--output", "MOUNTPOINTS,PARTUUID,UUID,LABEL,VENDOR,MODEL"],
                                   capture_output=True, timeout=10)
                self.collect(json.loads(r.stdout).get("blockdevices") or [], "")
            except (OSError, ValueError, AttributeError, TypeError, subprocess.TimeoutExpired):
                pass  # then the names of the folders have to do
        return self._mounts

    def collect(self, devices, maker):
        for d in devices:
            own = " ".join(f"{d.get('vendor') or ''} {d.get('model') or ''}".split()) or maker
            for m in d.get("mountpoints") or []:
                if m and Path(m).parent == self.root:
                    label = "".join(c if c.isprintable() else "?" for c in d.get("label") or "")
                    self._mounts[Path(m).name] = (d.get("partuuid") or d.get("uuid"), label or own or "USB")
            self.collect(d.get("children") or [], own)

    def split(self, path):
        """(folder of the drive, rest), or None when it is on no external drive"""
        path = Path(path)
        if path == self.root or not path.is_relative_to(self.root):
            return None
        first, *rest = path.relative_to(self.root).parts
        return first, Path(*rest)

    def is_mounted(self, folder):
        return folder in self.mounts() or os.path.ismount(self.root / folder)

    def real(self, path):
        """Where a remembered path is now; None: its drive is not connected"""
        at = self.split(path)
        if not at:
            return Path(path)
        folder, rest = at
        drive = self.known.get(folder)
        if not drive:
            return Path(path) if self.is_mounted(folder) or os.path.exists(path) else None
        for name, (uuid, _) in self.mounts().items():
            if uuid == drive["id"]:
                return self.root / name / rest
        # Only when nothing is known about what is mounted there
        same = self.is_mounted(folder) and not self.mounts().get(folder, (None,))[0]
        return Path(path) if same else None

    def stored(self, path, remember=False):
        """The path to remember for one that is there now"""
        at = self.split(path)
        uuid, label = self.mounts().get(at[0], (None, None)) if at else (None, None)
        if not uuid:
            return Path(path)
        folder = next((f for f, d in self.known.items() if d["id"] == uuid), None)
        if not folder:
            folder, n = at[0], 1
            while folder in self.known:  # another drive of the same name
                n += 1
                folder = f"{at[0]} ({n})"
        if remember:
            self.save(folder, uuid, label)
        return self.root / folder / at[1]

    def save(self, folder, uuid, label):
        entry = {"id": uuid, "name": label}
        if self.known.get(folder) == entry:
            return
        self.known[folder] = entry
        try:
            self.file.parent.mkdir(parents=True, exist_ok=True)
            with open(self.file.with_suffix(".lock"), "w") as lock:
                fcntl.flock(lock, fcntl.LOCK_EX)
                try:
                    now = self.valid(json.loads(self.file.read_text()))
                except (OSError, ValueError):
                    now = {}
                now[folder] = entry
                fd, tmp = tempfile.mkstemp(dir=self.file.parent)
                with os.fdopen(fd, "w") as f:
                    json.dump(now, f, indent=1)
                os.replace(tmp, self.file)
        except OSError:
            pass  # it works as before, by the name

    def seen(self, path):
        """A game is there: note its drive, and a new name of it"""
        real, at = self.real(path), self.split(path)
        if not at or not real:
            return
        uuid, label = self.mounts().get(self.split(real)[0], (None, None))
        if uuid and all(d["id"] != uuid or f == at[0] for f, d in self.known.items()):
            self.save(at[0], uuid, label)

    def drive(self, path):
        """(id or None, name to show) of the drive, or None"""
        at = self.split(path)
        if not at:
            return None
        d = self.known.get(at[0])
        return (d["id"], d["name"]) if d else self.mounts().get(at[0], (None, at[0]))
