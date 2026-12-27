"""Authors Nightveil's original animations as AnimSequence assets.

Run inside the editor (see build_content.ps1). Each first-person clip is a short list of hand
keyframes in camera space; two-bone IK turns them into bone tracks on the stock UE5 mannequin skeleton.
Edit a clip below and re-run to iterate, or open the generated assets in the editor and refine by hand.

Camera space: (forward, right, up) in cm from the eye.
A hand key is (grip position, thumb direction, finger direction, curl). For the right hand the thumb
direction is also the blade direction; for the left hand the finger direction is the crossbow barrel.
"""
import math
import unreal

ARMS_PATH = "/Game/Nightveil/Animations/Arms"
GUARD_PATH = "/Game/Nightveil/Animations/Guard"
SKELETON = "/Game/Characters/Mannequins/Meshes/SK_Mannequin"
IDLE = "/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle"
EYE = (0.0, 8.0, 165.0)  # Must match MeshEye in NightveilCharacter.cpp.
FPS = 30

# --- Maths (vectors are 3-tuples, quaternions are x, y, z, w) --------------------------------------


def add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def mul(a, s): return (a[0] * s, a[1] * s, a[2] * s)
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def length(a): return math.sqrt(dot(a, a))
def norm(a): return mul(a, 1.0 / max(length(a), 1e-6))
def lerp(a, b, t): return add(a, mul(sub(b, a), t))


def qmul(a, b):
    """Rotation b followed by rotation a."""
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by,
            aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw,
            aw * bw - ax * bx - ay * by - az * bz)


def qinv(q): return (-q[0], -q[1], -q[2], q[3])


def qrot(q, v):
    u = q[:3]
    t = mul(cross(u, v), 2.0)
    return add(add(v, mul(t, q[3])), cross(u, t))


def qaxis(axis, degrees):
    half = math.radians(degrees) * 0.5
    a = mul(norm(axis), math.sin(half))
    return (a[0], a[1], a[2], math.cos(half))


def qbasis(x, y, z):
    """Quaternion whose rotated axes are x, y, z (orthonormal, z = x cross y)."""
    m00, m10, m20 = x
    m01, m11, m21 = y
    m02, m12, m22 = z
    trace = m00 + m11 + m22
    if trace > 0:
        s = math.sqrt(trace + 1.0) * 2
        q = ((m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, 0.25 * s)
    elif m00 > m11 and m00 > m22:
        s = math.sqrt(1.0 + m00 - m11 - m22) * 2
        q = (0.25 * s, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s)
    elif m11 > m22:
        s = math.sqrt(1.0 + m11 - m00 - m22) * 2
        q = ((m01 + m10) / s, 0.25 * s, (m12 + m21) / s, (m02 - m20) / s)
    else:
        s = math.sqrt(1.0 + m22 - m00 - m11) * 2
        q = ((m02 + m20) / s, (m12 + m21) / s, 0.25 * s, (m10 - m01) / s)
    n = math.sqrt(sum(c * c for c in q))
    return tuple(c / n for c in q)


def frame(primary, secondary):
    """Rotation with X along primary and Y as close to secondary as possible."""
    x = norm(primary)
    y = norm(sub(secondary, mul(x, dot(secondary, x))))
    return qbasis(x, y, cross(x, y))


# --- Skeleton --------------------------------------------------------------------------------------

Pose = unreal.AnimPoseExtensions
SPACES = unreal.AnimPoseSpaces


class Skeleton:
    def __init__(self):
        self.asset = unreal.load_asset(SKELETON)
        pose = Pose.get_reference_pose(self.asset)
        self.names = [str(n) for n in Pose.get_bone_names(pose)]
        self.local, self.world = {}, {}
        for name in self.names:
            self.local[name] = self.read(pose, name, SPACES.LOCAL)
            self.world[name] = self.read(pose, name, SPACES.WORLD)
        self.arms = {side: Arm(self, side) for side in "rl"}

    @staticmethod
    def read(pose, name, space):
        t = Pose.get_bone_pose(pose, name, space)
        p, q = t.translation, t.rotation
        return (p.x, p.y, p.z), (q.x, q.y, q.z, q.w)


class Arm:
    FINGERS = ("index", "middle", "ring", "pinky")

    def __init__(self, skeleton, side):
        self.sk, self.side = skeleton, side
        pos = lambda b: skeleton.world[f"{b}_{side}"][0]
        self.upper_len = length(sub(pos("lowerarm"), pos("upperarm")))
        self.lower_len = length(sub(pos("hand"), pos("lowerarm")))
        upper = norm(sub(pos("lowerarm"), pos("upperarm")))
        lower = norm(sub(pos("hand"), pos("lowerarm")))
        bend = cross(upper, lower)
        self.ref_upper, self.ref_lower = frame(upper, bend), frame(lower, bend)

        # Grip frame: identical to NightveilGrip::Get in C++.
        fingers = norm(sub(pos("middle_01"), pos("hand")))
        across = sub(pos("index_01"), pos("pinky_01"))
        thumb = norm(sub(across, mul(fingers, dot(across, fingers))))
        palm = cross(fingers, thumb) if side == "r" else cross(thumb, fingers)
        self.ref_hand = frame(thumb, fingers)
        grip = add(add(pos("middle_01"), mul(fingers, -1.0)), mul(palm, 3.5))
        self.grip_offset = qrot(qinv(self.ref_hand), sub(grip, pos("hand")))
        self.curl_axis = cross(fingers, palm)
        self.thumb_axis = cross(norm(sub(pos("thumb_03"), pos("thumb_01"))), palm)

    def solve(self, key, elbow_hint, tracks):
        sk, s = self.sk, self.side
        grip, thumb, fingers, curl = key
        to_comp = lambda v: (-v[1], v[0], v[2])
        hand_frame = frame(to_comp(thumb), to_comp(fingers))
        hand = sub(add(to_comp(grip), EYE), qrot(hand_frame, self.grip_offset))

        # Two-bone IK from the shoulder.
        shoulder = sk.world[f"upperarm_{s}"][0]
        reach = sub(hand, shoulder)
        distance = min(max(length(reach), 8.0), (self.upper_len + self.lower_len) * 0.995)
        direction = norm(reach)
        hand = add(shoulder, mul(direction, distance))
        cos_a = (self.upper_len ** 2 + distance ** 2 - self.lower_len ** 2) / (2 * self.upper_len * distance)
        cos_a = max(-1.0, min(1.0, cos_a))
        pole = to_comp(elbow_hint)
        pole = norm(sub(pole, mul(direction, dot(pole, direction))))
        elbow = add(shoulder, add(mul(direction, self.upper_len * cos_a), mul(pole, self.upper_len * math.sqrt(1 - cos_a ** 2))))
        upper, lower = norm(sub(elbow, shoulder)), norm(sub(hand, elbow))
        bend = cross(upper, lower)
        if length(bend) < 1e-3:
            bend = cross(upper, mul(pole, -1.0))

        world = lambda target, ref, bone: qmul(qmul(target, qinv(ref)), sk.world[f"{bone}_{s}"][1])
        q_upper = world(frame(upper, bend), self.ref_upper, "upperarm")
        q_lower = world(frame(lower, bend), self.ref_lower, "lowerarm")
        q_hand = world(hand_frame, self.ref_hand, "hand")
        q_clav = sk.world[f"clavicle_{s}"][1]
        self.put(tracks, "upperarm", qmul(qinv(q_clav), q_upper))
        self.put(tracks, "lowerarm", qmul(qinv(q_upper), q_lower))
        local_hand = qmul(qinv(q_lower), q_hand)
        self.put(tracks, "hand", local_hand)

        # Spread the wrist's roll along the forearm so the mesh does not pinch.
        delta = qmul(local_hand, qinv(sk.local[f"hand_{s}"][1]))
        axis = norm(sk.local[f"hand_{s}"][0])
        twist = math.degrees(2 * math.atan2(dot(delta[:3], axis), delta[3]))
        twist = (twist + 180) % 360 - 180
        for bone in ("lowerarm_twist_01", "lowerarm_twist_02"):
            name = f"{bone}_{s}"
            if name in sk.local:
                share = min(length(sk.local[name][0]) / self.lower_len, 1.0)
                self.put(tracks, bone, qmul(qaxis(axis, twist * share), sk.local[name][1]))

        for finger in self.FINGERS:
            for joint, degrees in (("01", 62), ("02", 82), ("03", 48)):
                self.bend(tracks, f"{finger}_{joint}", self.curl_axis, degrees * curl)
        for joint, degrees in (("01", 18), ("02", 28), ("03", 38)):
            self.bend(tracks, f"thumb_{joint}", self.thumb_axis, degrees * curl)

    def bend(self, tracks, bone, axis, degrees):
        local = self.sk.local[f"{bone}_{self.side}"][1]
        own_axis = qrot(qinv(self.sk.world[f"{bone}_{self.side}"][1]), axis)
        self.put(tracks, bone, qmul(local, qaxis(own_axis, degrees)))

    def put(self, tracks, bone, q):
        keys = tracks.setdefault(f"{bone}_{self.side}", [])
        if keys and sum(a * b for a, b in zip(keys[-1], q)) < 0:
            q = tuple(-c for c in q)
        keys.append(q)


# --- Keyframe language ----------------------------------------------------------------------------

R_IDLE = ((44, 19, -20), (0.50, -0.28, 0.82), (0.80, -0.50, -0.30), 1.0)
L_IDLE = ((38, -21, -31), (0.15, 0.45, 0.88), (0.90, 0.30, -0.10), 0.45)
R_ELBOW, L_ELBOW = (-0.35, 0.55, -0.85), (-0.35, -0.55, -0.85)


def shift(key, f=0.0, r=0.0, u=0.0):
    return (add(key[0], (f, r, u)),) + tuple(key[1:])


def blend(a, b, t):
    return (lerp(a[0], b[0], t), norm(lerp(norm(a[1]), norm(b[1]), t)), norm(lerp(norm(a[2]), norm(b[2]), t)), a[3] + (b[3] - a[3]) * t)


def keyed(keys):
    """[(seconds, key), ...] -> smooth function of time. Ease "cut" keys pass through at speed."""
    def sample(t):
        if t <= keys[0][0]:
            return keys[0][1]
        for (t0, a, *_), (t1, b, *ease) in zip(keys, keys[1:]):
            if t <= t1:
                x = (t - t0) / (t1 - t0)
                kind = ease[0] if ease else "smooth"
                x = x * x * (3 - 2 * x) if kind == "smooth" else x * x if kind == "in" else 1 - (1 - x) ** 2 if kind == "out" else x
                return blend(a, b, x)
        return keys[-1][1]
    return sample


def hold(key):
    return lambda t: key


def wave(key, period, f=(0, 0), r=(0, 0), u=(0, 0)):
    """Loops key with (amplitude, cycles-per-period) or (amplitude, cycles, phase) on each axis."""
    def axis(spec, t):
        phase = spec[2] if len(spec) > 2 else 0.0
        return spec[0] * math.sin(2 * math.pi * (t / period * spec[1] + phase))
    return lambda t: shift(key, axis(f, t), axis(r, t), axis(u, t))


def clips():
    c = {}

    # Loops ---------------------------------------------------------------------------------------
    c["Idle"] = (3.0, wave(R_IDLE, 3.0, u=(0.7, 1), r=(0.3, 1, 0.2)), wave(L_IDLE, 3.0, u=(0.6, 1, 0.1)))
    c["Walk"] = (0.9, wave(R_IDLE, 0.9, r=(1.8, 1), u=(1.3, 2), f=(1.4, 1, 0.25)),
                 wave(L_IDLE, 0.9, r=(1.8, 1), u=(1.3, 2), f=(1.8, 1, 0.75)))
    r_run = ((36, 25, -23), (0.55, 0.15, 0.80), (0.80, -0.30, -0.45), 1.0)
    l_run = ((38, -23, -25), (0.35, 0.25, 0.90), (0.90, 0.35, -0.30), 0.9)
    c["Sprint"] = (0.6, wave(r_run, 0.6, f=(9, 1), u=(5, 1, 0.05), r=(3, 1, 0.5)),
                   wave(l_run, 0.6, f=(9, 1, 0.5), u=(5, 1, 0.55), r=(3, 1, 0.5)))
    c["Slide"] = (1.0, wave(((40, 24, -14), (0.65, -0.45, 0.60), (0.65, -0.60, -0.45), 1.0), 1.0, u=(0.6, 2)),
                  wave(((36, -32, -24), (0.60, 0.70, 0.10), (0.30, -0.50, -0.60), 0.15), 1.0, u=(0.8, 2, 0.3)))
    block_r = ((46, 17, -13), (0.15, -0.93, 0.33), (0.62, 0.20, 0.75), 1.0)
    block_l = ((47, -20, -12), (0.05, 0.75, 0.25), (0.25, -0.25, 0.95), 0.25)
    c["Block"] = (2.0, wave(block_r, 2.0, u=(0.4, 1)), wave(block_l, 2.0, u=(0.4, 1)))
    aim_l = ((54, -15, -9), (0.0, 0.95, 0.15), (0.40, 0.0, 0.92), 0.18)
    c["BlinkAim"] = (1.2, hold(R_IDLE), wave(aim_l, 1.2, u=(0.5, 1), r=(0.3, 2)))
    bow_l = ((46, -15, -19), (0.0, 0.12, 1.0), (1.0, 0.12, 0.02), 0.95)
    c["CrossbowHold"] = (3.0, hold(R_IDLE), wave(bow_l, 3.0, u=(0.5, 1), r=(0.3, 1, 0.25)))
    c["Choke"] = (0.5, wave(((44, -8, -17), (-0.25, 0.0, 0.95), (0.25, -0.95, 0.05), 0.8), 0.5, f=(0.5, 1), r=(0.4, 2)),
                  wave(((40, 6, -8), (-0.30, 0.10, 0.95), (0.20, 0.95, 0.10), 0.7), 0.5, f=(0.5, 1, 0.1), r=(0.4, 2, 0.3)))

    # One arm steadies the body over the shoulder, the other swings low for balance.
    c["Carry"] = (1.0, wave(((36, 22, -30), (0.45, -0.30, 0.80), (0.85, -0.35, -0.30), 0.5), 1.0, u=(1.2, 2), r=(1.0, 1)),
                  wave(((33, -23, -22), (-0.05, 0.45, 0.88), (0.75, 0.30, 0.35), 0.85), 1.0, u=(0.8, 2, 0.1)))

    # Sword ---------------------------------------------------------------------------------------
    # Every slash connects at 0.16 s (SlashHitDelay in NightveilCharacterCombat.cpp).
    c["Equip"] = (0.7, keyed([(0.0, ((34, 24, -52), (0.9, -0.2, -0.4), (0.3, -0.3, -0.9), 1.0)),
                              (0.35, ((46, 14, -14), (0.15, -0.55, 0.85), (0.85, -0.40, -0.10), 1.0), "out"),
                              (0.7, R_IDLE)]), hold(L_IDLE))
    c["Slash1"] = (0.55, keyed([(0.0, R_IDLE),
                                (0.09, ((36, 35, -5), (-0.10, 0.70, 0.70), (0.75, -0.30, 0.45), 1.0)),
                                (0.16, ((57, 6, -9), (0.95, 0.15, 0.25), (0.10, -0.97, -0.10), 1.0), "in"),
                                (0.24, ((42, -22, -20), (0.30, -0.92, -0.05), (-0.75, -0.50, -0.30), 1.0), "out"),
                                (0.33, ((41, -20, -22), (0.25, -0.90, 0.10), (-0.60, -0.40, -0.30), 1.0)),
                                (0.55, R_IDLE)]), hold(L_IDLE))
    c["Slash2"] = (0.55, keyed([(0.0, ((41, -16, -18), (0.25, -0.85, 0.40), (0.40, -0.20, 0.30), 1.0)),
                                (0.09, ((36, -20, -8), (-0.10, -0.80, 0.55), (0.80, 0.25, 0.30), 1.0)),
                                (0.16, ((57, 6, -10), (0.96, -0.05, 0.15), (0.05, 0.97, 0.10), 1.0), "in"),
                                (0.24, ((40, 35, -16), (0.25, 0.94, -0.10), (-0.80, 0.40, 0.00), 1.0), "out"),
                                (0.33, ((40, 34, -18), (0.30, 0.90, 0.10), (-0.50, 0.30, -0.10), 1.0)),
                                (0.55, R_IDLE)]), hold(L_IDLE))
    c["Slash3"] = (0.6, keyed([(0.0, R_IDLE),
                               (0.10, ((32, 15, 8), (-0.55, 0.10, 0.80), (0.80, 0.00, 0.50), 1.0)),
                               (0.16, ((55, 8, -5), (0.85, -0.10, 0.50), (0.45, -0.10, -0.88), 1.0), "in"),
                               (0.25, ((46, 1, -32), (0.80, -0.25, -0.50), (-0.50, -0.10, -0.85), 1.0), "out"),
                               (0.36, ((45, 2, -32), (0.80, -0.22, -0.45), (-0.40, -0.10, -0.85), 1.0)),
                               (0.6, R_IDLE)]), hold(L_IDLE))
    c["Parry"] = (0.4, keyed([(0.0, block_r), (0.06, shift(block_r, -7, 2, 3), "out"), (0.16, shift(block_r, 9, 0, 1)), (0.4, block_r)]),
                  keyed([(0.0, block_l), (0.06, shift(block_l, -7, 0, 2), "out"), (0.16, shift(block_l, 8, 0, 1)), (0.4, block_l)]))
    stab = ((61, 5, -11), (0.98, -0.08, 0.10), (0.10, -0.60, -0.78), 1.0)
    grab = ((50, -8, -5), (-0.10, 0.45, 0.88), (0.72, 0.65, 0.10), 0.7)
    # The blade lands at 0.30 s, matching the takedown timer.
    c["Assassinate"] = (0.85, keyed([(0.0, R_IDLE),
                                     (0.20, ((26, 24, -13), (0.97, -0.10, 0.12), (0.10, -0.55, -0.82), 1.0)),
                                     (0.30, stab, "in"),
                                     (0.46, ((60, 4, -9), (0.95, -0.12, 0.25), (0.15, -0.85, -0.50), 1.0)),
                                     (0.62, ((34, 20, -18), (0.85, -0.20, 0.45), (0.45, -0.50, -0.70), 1.0)),
                                     (0.85, R_IDLE)]),
                        keyed([(0.0, L_IDLE), (0.16, grab, "out"), (0.46, shift(grab, -2, 0, -1)), (0.85, L_IDLE)]))

    # Left hand -----------------------------------------------------------------------------------
    fist = ((44, -13, -12), (0.15, 0.60, 0.75), (0.80, 0.45, 0.35), 1.0)
    c["BlinkCast"] = (0.4, hold(R_IDLE), keyed([(0.0, aim_l), (0.07, fist, "out"), (0.16, shift(fist, -6, -2, -6)), (0.4, L_IDLE)]))
    c["CrossbowFire"] = (1.1, hold(R_IDLE), keyed([
        (0.0, bow_l),
        (0.05, ((39, -15, -15), (-0.28, 0.12, 0.95), (0.95, 0.10, 0.28), 1.0), "out"),
        (0.22, bow_l),
        (0.48, ((34, -12, -42), (0.45, 0.25, 0.85), (0.80, 0.30, -0.50), 1.0)),
        (0.80, ((35, -12, -41), (0.48, 0.22, 0.85), (0.80, 0.30, -0.50), 1.0)),
        (1.1, bow_l)]))
    c["DarkVision"] = (0.75, hold(R_IDLE), keyed([
        (0.0, L_IDLE),
        (0.20, ((26, -9, -3), (0.20, -0.10, 0.95), (0.20, 0.95, 0.15), 0.25), "out"),
        (0.34, ((27, -7, -2), (0.20, -0.10, 0.95), (0.20, 0.95, 0.15), 0.15)),
        (0.50, ((40, -28, -8), (0.30, 0.30, 0.90), (0.70, -0.60, 0.20), 0.1), "out"),
        (0.75, L_IDLE)]))

    c["PistolFire"] = (0.95, hold(R_IDLE), keyed([
        (0.0, bow_l),
        (0.05, ((36, -14, -9), (-0.55, 0.12, 0.83), (0.83, 0.10, 0.55), 1.0), "out"),
        (0.24, shift(bow_l, 0, 0, 1)),
        (0.45, ((33, -13, -36), (0.30, 0.45, 0.80), (0.75, 0.40, -0.35), 1.0)),
        (0.68, ((34, -12, -35), (0.34, 0.42, 0.80), (0.75, 0.40, -0.35), 1.0)),
        (0.95, bow_l)]))
    push = ((62, -10, -8), (0.0, 0.92, 0.25), (0.18, -0.05, 0.98), 0.05)
    c["WindCast"] = (0.55, hold(R_IDLE), keyed([
        (0.0, L_IDLE),
        (0.09, ((26, -16, -14), (0.0, 0.92, 0.25), (0.35, 0.0, 0.92), 0.55), "out"),
        (0.18, push, "in"),
        (0.32, shift(push, -2, 0, 1)),
        (0.55, L_IDLE)]))
    c["Reach"] = (0.5, hold(R_IDLE), keyed([
        (0.0, L_IDLE),
        (0.18, ((60, -6, -18), (0.05, 0.55, 0.80), (0.97, 0.15, -0.05), 0.25), "out"),
        (0.28, ((56, -7, -18), (0.05, 0.55, 0.80), (0.95, 0.20, -0.05), 0.85)),
        (0.5, L_IDLE)]))
    c["Drink"] = (1.1, hold(R_IDLE), keyed([
        (0.0, L_IDLE),
        (0.30, ((27, -6, -13), (-0.25, 0.10, 0.95), (0.35, 0.90, 0.05), 0.9), "out"),
        (0.48, ((21, -3, -8), (-0.75, 0.05, 0.62), (0.35, 0.90, 0.25), 0.9)),
        (0.72, ((20, -3, -7), (-0.85, 0.05, 0.50), (0.35, 0.90, 0.30), 0.9)),
        (1.1, L_IDLE)]))

    # Both hands ----------------------------------------------------------------------------------
    c["Jump"] = (0.45, keyed([(0.0, R_IDLE), (0.12, shift(R_IDLE, -2, 2, -6), "out"), (0.28, shift(R_IDLE, 0, 3, 4)), (0.45, R_IDLE)]),
                 keyed([(0.0, L_IDLE), (0.12, shift(L_IDLE, -2, -2, -5), "out"), (0.28, shift(L_IDLE, 2, -4, 8)), (0.45, L_IDLE)]))
    c["Land"] = (0.4, keyed([(0.0, R_IDLE), (0.08, shift(R_IDLE, 2, 1, -8), "out"), (0.4, R_IDLE)]),
                 keyed([(0.0, L_IDLE), (0.08, shift(L_IDLE, 4, -2, -4), "out"), (0.4, L_IDLE)]))
    reach_r = ((46, 18, -1), (0.20, -0.95, 0.10), (0.75, 0.15, 0.60), 0.2)
    plant_r = ((47, 18, -13), (0.10, -0.98, 0.00), (0.98, 0.10, -0.10), 0.12)
    push_r = ((30, 22, -46), (0.15, -0.95, 0.00), (0.95, 0.15, -0.20), 0.12)
    mirror = lambda k: ((k[0][0], -k[0][1], k[0][2]), (k[1][0], -k[1][1], k[1][2]), (k[2][0], -k[2][1], k[2][2]), k[3])
    c["Mantle"] = (0.6, keyed([(0.0, reach_r), (0.10, plant_r, "out"), (0.38, push_r, "in"), (0.6, R_IDLE)]),
                   keyed([(0.0, mirror(reach_r)), (0.12, mirror(plant_r), "out"), (0.38, mirror(push_r), "in"), (0.6, L_IDLE)]))
    c["HitReact"] = (0.4, keyed([(0.0, R_IDLE), (0.06, shift(R_IDLE, -8, 5, -5), "out"), (0.4, R_IDLE)]),
                     keyed([(0.0, L_IDLE), (0.06, ((36, -18, -10), (0.0, 0.50, 0.85), (0.50, 0.50, 0.50), 0.4), "out"), (0.4, L_IDLE)]))
    return c


# --- Asset writing ----------------------------------------------------------------------------------


def write_sequence(skeleton, path, name, seconds, rotations, translations=None):
    """rotations: {bone: [quat per frame]}. Bones without a track stay in the reference pose."""
    full = f"{path}/{name}"
    sequence = unreal.load_asset(full) if unreal.EditorAssetLibrary.does_asset_exist(full) else None
    if not sequence:
        factory = unreal.AnimSequenceFactory()
        factory.set_editor_property("target_skeleton", skeleton.asset)
        sequence = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, path, unreal.AnimSequence, factory)
    frames = len(next(iter(rotations.values()))) - 1
    control = sequence.controller
    control.open_bracket("Nightveil animation", False)
    control.remove_all_bone_tracks(False)
    control.set_frame_rate(unreal.FrameRate(FPS, 1), False)
    control.set_number_of_frames(unreal.FrameNumber(frames), False)
    for bone, quats in rotations.items():
        rest = skeleton.local[bone][0]
        moves = (translations or {}).get(bone) or [rest] * len(quats)
        control.add_bone_curve(bone, False)
        if not control.set_bone_track_keys(bone, [unreal.Vector(*p) for p in moves], [unreal.Quat(*q) for q in quats],
                                           [unreal.Vector(1, 1, 1)] * len(quats), False):
            raise RuntimeError(f"{name}: could not write track {bone}")
    control.close_bracket(False)
    unreal.EditorAssetLibrary.save_loaded_asset(sequence, False)
    unreal.log(f"NIGHTVEIL anim {name}: {frames + 1} frames, {len(rotations)} tracks, {sequence.get_play_length():.2f}s")


def make_arms(skeleton):
    for name, (seconds, right, left) in clips().items():
        frames = max(int(round(seconds * FPS)), 1)
        tracks = {}
        for i in range(frames + 1):
            t = seconds * i / frames
            skeleton.arms["r"].solve(right(t), R_ELBOW, tracks)
            skeleton.arms["l"].solve(left(t), L_ELBOW, tracks)
        write_sequence(skeleton, ARMS_PATH, f"A_Arms_{name}", seconds, tracks)


def make_body_clip(skeleton, name, seconds, bends):
    """Whole-body clip layered on the idle stance. bends: {bone: [(axis, degrees as a function of 0..1), ...]}.

    Component-space axes: X = the person's left, Y = forward, Z = up. +X swings a hanging arm forward and a spine back.
    """
    pose = Pose.get_anim_pose_at_time(unreal.load_asset(IDLE), 0.0, unreal.AnimPoseEvaluationOptions())
    frames = int(seconds * FPS)
    rotations, translations = {}, {}
    for bone in skeleton.names:
        rest_p, rest_q = Skeleton.read(pose, bone, SPACES.LOCAL)
        world_q = Skeleton.read(pose, bone, SPACES.WORLD)[1]
        keys = []
        for i in range(frames + 1):
            q = rest_q
            for axis, degrees in bends.get(bone, ()):
                q = qmul(q, qaxis(qrot(qinv(world_q), axis), degrees(i / frames)))
            keys.append(q)
        rotations[bone] = keys
        translations[bone] = [rest_p] * (frames + 1)
    write_sequence(skeleton, GUARD_PATH, "A_Guard_" + name, seconds, rotations, translations)


def make_body_clips(skeleton):
    X, Y, Z = (1, 0, 0), (0, 1, 0), (0, 0, 1)

    def through(*points):
        """Smooth curve through (time, degrees) points."""
        def at(t):
            for (t0, a), (t1, b) in zip(points, points[1:]):
                if t <= t1:
                    x = (t - t0) / (t1 - t0)
                    return a + (b - a) * x * x * (3 - 2 * x)
            return points[-1][1]
        return at
    sway = lambda base, size, cycles, phase=0.0: lambda t: base + size * math.sin(2 * math.pi * (t * cycles + phase))
    still = lambda degrees: lambda t: degrees

    # Parry landed: reels back with arms flung open. This is the player's cue to counter.
    hit = lambda d: lambda t: d * through((0, 0), (0.15, 1), (0.65, 0.8), (1, 0))(t) * (1 + 0.12 * math.sin(t * 20))
    make_body_clip(skeleton, "Stagger", 1.0, {
        "spine_01": [(X, hit(9))], "spine_02": [(X, hit(8))], "spine_03": [(X, hit(9))], "neck_01": [(X, hit(-10))], "head": [(X, hit(14))],
        "upperarm_r": [(Y, hit(48))], "upperarm_l": [(Y, hit(-42))], "lowerarm_r": [(X, hit(25))], "lowerarm_l": [(X, hit(25))]})
    make_body_clip(skeleton, "Talk", 3.0, {
        "upperarm_r": [(X, sway(24, 9, 2))], "lowerarm_r": [(X, sway(58, 16, 2, 0.15)), (Z, sway(0, 12, 1))],
        "upperarm_l": [(X, sway(10, 6, 1, 0.3))], "lowerarm_l": [(X, sway(38, 12, 1, 0.45))],
        "spine_03": [(Z, sway(0, 4, 1))], "head": [(X, sway(0, 4, 3)), (Z, sway(0, 6, 1, 0.2))]})
    sip = lambda d: lambda t: d * through((0, 0), (0.3, 1), (0.65, 1), (1, 0))(t)
    make_body_clip(skeleton, "Drink", 3.0, {
        "upperarm_r": [(X, sip(52)), (Y, sip(14))], "lowerarm_r": [(X, sip(96))], "head": [(X, sip(14))], "spine_03": [(X, sip(5))]})
    shake = lambda d: lambda t: d + 1.5 * math.sin(2 * math.pi * t * 14)
    make_body_clip(skeleton, "Cower", 2.0, {
        "spine_01": [(X, still(-14))], "spine_02": [(X, still(-14))], "spine_03": [(X, shake(-14))], "head": [(X, shake(-16))],
        "upperarm_r": [(X, shake(105))], "upperarm_l": [(X, shake(105))], "lowerarm_r": [(X, shake(112))], "lowerarm_l": [(X, shake(112))]})


def main():
    skeleton = Skeleton()
    for bone in ("head", "upperarm_r", "hand_r", "middle_01_r", "lowerarm_twist_01_r", "lowerarm_twist_02_r"):
        if bone in skeleton.world:
            unreal.log("NIGHTVEIL ref %s at (%.1f, %.1f, %.1f)" % ((bone,) + skeleton.world[bone][0]))
    make_arms(skeleton)
    make_body_clips(skeleton)


if __name__ == "__main__":
    main()
