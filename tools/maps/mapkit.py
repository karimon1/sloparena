"""Shared helpers for the SLOPARENA map generators (.dam text output).

Brushes are emitted as non-overlapping boxes and wedges; rooms are described by their interior
extents and get floor, ceiling and walls with door openings. `mirror()` lets a generator describe
one half of a symmetric team map and get the other half for free (x -> -x).
"""
import math

T = 32          # wall / slab thickness
G = 800.0       # gravity (must match MoveParams)


class Map:
    def __init__(self):
        self.out = []
        self.mirror_x = False   # while set, every coordinate is mirrored across x = 0

    # ------------------------------------------------------------------ raw output
    def emit(self, line=""):
        self.out.append(line)

    def _x(self, *xs):
        return [-x for x in xs] if self.mirror_x else list(xs)

    def box(self, x0, y0, z0, x1, y1, z1, mat, *flags):
        x0, x1 = self._x(x0, x1)
        x0, x1 = sorted((x0, x1))
        y0, y1 = sorted((y0, y1))
        z0, z1 = sorted((z0, z1))
        if x1 - x0 < 1 or y1 - y0 < 1 or z1 - z0 < 1:
            return
        self.emit(f"box {x0:g} {y0:g} {z0:g}  {x1:g} {y1:g} {z1:g}  {mat}" + "".join(" " + f for f in flags))

    def wedge(self, x0, y0, z0, x1, y1, z1, rise, mat):
        x0, x1 = self._x(x0, x1)
        if self.mirror_x and rise in ("+x", "-x"):
            rise = "-x" if rise == "+x" else "+x"
        x0, x1 = sorted((x0, x1))
        self.emit(f"wedge {x0:g} {y0:g} {min(z0, z1):g}  {x1:g} {y1:g} {max(z0, z1):g}  {rise} {mat}")

    def light(self, x, y, z, r, g, b, radius, style="steady", ceil=None, panel=60):
        (x,) = self._x(x)
        self.emit(f"light {x:g} {y:g} {z:g}  {r:g} {g:g} {b:g}  {radius:g}  {style}")
        if ceil is not None:
            h = panel / 2
            self.emit(f"box {x - h:g} {ceil - 4:g} {z - h:g}  {x + h:g} {ceil:g} {z + h:g}  lightpanel")

    def spawn(self, x, y, z, yaw, team=""):
        (x,) = self._x(x)
        if self.mirror_x:
            yaw = 180 - yaw
            team = {"red": "blue", "blue": "red"}.get(team, team)
        self.emit(f"spawn {x:g} {y:g} {z:g} {(yaw + 360) % 360:g} {team}".rstrip())

    def item(self, t, x, y, z):
        (x,) = self._x(x)
        self.emit(f"item {t} {x:g} {y:g} {z:g}")

    def prop(self, model, x, y, z, yaw, scale=1):
        (x,) = self._x(x)
        if self.mirror_x:
            yaw = 180 - yaw
        self.emit(f"prop {model} {x:g} {y:g} {z:g} {(yaw + 360) % 360:g} {scale:g}")

    def flag(self, team, x, y, z):
        (x,) = self._x(x)
        if self.mirror_x:
            team = {"red": "blue", "blue": "red"}[team]
        self.emit(f"flag {team} {x:g} {y:g} {z:g}")

    def pad_to(self, px, pz, tx, ty, tz, clearance=64.0, py=0.0):
        """Jump pad at (px, py, pz) aimed at the point (tx, ty, tz); apex `clearance` above target."""
        apex = ty - py + clearance
        vy = math.sqrt(2 * G * apex)
        t = vy / G + math.sqrt(2 * clearance / G)
        vx, vz = (tx - px) / t, (tz - pz) / t
        self.box(px - 32, py, pz - 32, px + 32, py + 4, pz + 32, "padmat")
        (ax0, ax1) = self._x(px - 32, px + 32)
        if self.mirror_x:
            vx = -vx
        self.emit(f"pad {min(ax0, ax1):g} {py:g} {pz - 32:g}  {max(ax0, ax1):g} {py + 24:g} {pz + 32:g}  {vx:.0f} {vy:.0f} {vz:.0f}")

    def both(self, fn):
        """Runs fn() for the west half, then again mirrored for the east half."""
        self.mirror_x = False
        fn()
        self.mirror_x = True
        fn()
        self.mirror_x = False

    # ------------------------------------------------------------------ rooms
    def _split_box(self, x0, y0, z0, x1, y1, z1, mat, split):
        if split and y0 < split[0] < y1:
            self.box(x0, y0, z0, x1, split[0], z1, mat)
            self.box(x0, split[0], z0, x1, y1, z1, split[1])
        elif split and y0 >= split[0]:
            self.box(x0, y0, z0, x1, y1, z1, split[1])
        else:
            self.box(x0, y0, z0, x1, y1, z1, mat)

    def wall(self, axis, c0, c1, a0, a1, y0, y1, openings, mat, door_floor, split=None):
        """Wall along `axis` ('x' or 'z') from a0 to a1, thickness c0..c1; openings (o0, o1, oy0, oy1)."""
        def piece(p0, p1, q0, q1, m, sp):
            if p1 - p0 < 1 or q1 - q0 < 1:
                return
            if axis == 'x':
                self._split_box(p0, q0, c0, p1, q1, c1, m, sp)
            else:
                self._split_box(c0, q0, p0, c1, q1, p1, m, sp)
        cur = a0
        for (o0, o1, oy0, oy1) in sorted(openings):
            piece(cur, o0, y0, y1, mat, split)
            piece(o0, o1, y0, oy0, door_floor, None)
            piece(o0, o1, oy1, y1, mat, split)
            cur = o1
        piece(cur, a1, y0, y1, mat, split)

    def room(self, name, x0, x1, z0, z1, ceil, floor_mat, wall_mat, ceil_mat, sides, floor=True, split=None, fy=0):
        """sides: dict west/east/south/north -> list of openings, or None for no wall. fy: floor height."""
        self.emit()
        self.emit(f"# ------------------------------------------------ {name}")
        if floor:
            self.box(x0, fy - T, z0, x1, fy, z1, floor_mat)
        if ceil_mat:
            self.box(x0, ceil, z0, x1, ceil + T, z1, ceil_mat)
        yb, yt = fy - T, ceil + T
        has = {k: sides.get(k) is not None for k in ("west", "east", "south", "north")}
        zs0 = z0 - T if has["south"] else z0
        zs1 = z1 + T if has["north"] else z1
        if has["west"]:
            self.wall('z', x0 - T, x0, zs0, zs1, yb, yt, sides["west"], wall_mat, floor_mat, split)
        if has["east"]:
            self.wall('z', x1, x1 + T, zs0, zs1, yb, yt, sides["east"], wall_mat, floor_mat, split)
        if has["south"]:
            self.wall('x', z0 - T, z0, x0, x1, yb, yt, sides["south"], wall_mat, floor_mat, split)
        if has["north"]:
            self.wall('x', z1, z1 + T, x0, x1, yb, yt, sides["north"], wall_mat, floor_mat, split)

    # ------------------------------------------------------------------ file
    def write(self, path, items_count):
        assert items_count <= 64, "at most 64 items per map"
        with open(path, "w") as f:
            f.write("\n".join(self.out) + "\n")
        brushes = sum(1 for l in self.out if l.startswith(("box", "wedge")))
        lights = sum(1 for l in self.out if l.startswith("light"))
        print(f"wrote {path}: {brushes} brushes, {lights} lights, {items_count} items")
