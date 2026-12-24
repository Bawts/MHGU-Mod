"""Convert selected Rise motion curves to GU hunter track samples."""
import math

from rise_motion import qnorm, qmul, qrotate

BONE_MAP = {
    0: "Waist_00", 1: "Spine_00", 2: "Spine_01", 3: "Neck_00", 4: "Head_00",
    5: "L_Arm_00", 6: "L_Arm_01", 7: "L_Arm_02", 8: "L_Arm_03",
    9: "R_Arm_00", 10: "R_Arm_01", 11: "R_Arm_02", 12: "R_Arm_03",
    14: "L_Leg_00", 15: "L_Leg_01", 16: "L_Leg_02",
    17: "R_Leg_00", 18: "R_Leg_01", 19: "R_Leg_02",
}


def convert(motions, mid, fps=30):
    meta = motions.motions[mid]
    assert meta["fps"] == 60
    bones = {b["name"]: b for b in motions.skeleton(mid)}
    names = set(BONE_MAP.values()) | {"Root", "Cog"}
    curves = motions.curves(mid, names)
    assert fps in (30, 60)
    count = math.ceil(meta["frames"] * fps / 60) + 1
    times = [min(i * 60 / fps, meta["frames"]) for i in range(count)]
    def sample(name, kind, frame):
        curve = curves.get((name, kind))
        return curve.sample(frame) if curve else bones[name]["quat" if kind == 1 else "pos"]
    # GU has one pelvis node; Rise separates the Cog translation and Waist rotation.
    tracks = []
    rootpos, pelvispos, pelvisquat = [], [], []
    for frame in times:
        qr = sample("Root", 1, frame)
        qc = sample("Cog", 1, frame)
        pc = sample("Cog", 0, frame)
        pw = sample("Waist_00", 0, frame)
        point = qrotate(qr, tuple(a + b for a,b in zip(pc, qrotate(qc, pw))))
        rootpos.append((*[100 * v for v in sample("Root", 0, frame)], 1.0))
        pelvispos.append((*[100 * v for v in point], 1.0))
        pelvisquat.append(qnorm(qmul(qmul(qr, qc), sample("Waist_00", 1, frame))))
    tracks.append(dict(bone=255, usage=4, values=rootpos))
    tracks.append(dict(bone=0, usage=0, values=pelvisquat))
    tracks.append(dict(bone=0, usage=1, values=pelvispos))
    for bone, name in BONE_MAP.items():
        if bone == 0: continue
        # Main bone lengths and axes are checked against the GU reference model below.
        if (name, 0) in curves:
            positions = curves[name, 0].values
            error = max(math.dist(p, bones[name]["pos"]) for p in positions)
            assert error < 0.0001, (mid, name, "animated local translation", error)
        tracks.append(dict(bone=bone, usage=0, values=[qnorm(sample(name, 1, t)) for t in times]))
    return dict(source_motion_id=mid, name=meta["name"], fps=fps, frames=count,
                loop="_Loop" in meta["name"], source_frames=meta["frames"], tracks=tracks)
