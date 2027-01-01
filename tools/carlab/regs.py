"""The generations: what the rules fix, and the middle-of-the-road figures each team's design starts from."""
import copy

G2013 = {
    "hub_front": (0.720, 0.3645, 1.7243), "hub_rear": (0.718, 0.3837, -1.7243),
    "tyre_front": (0.3645, 0.270), "tyre_rear": (0.3837, 0.356),      # radius, width
    "wing_front": {"half": 0.90, "neutral": 0.25, "y": 0.095}, "wing_rear": {"half": 0.375, "top": 1.005},
    # (the middle of what eleven cars of that year measure; each team goes its own way from here)
    "nose": {"tip_z": 2.86, "tip_y": 0.465, "tip_h": 0.115, "tip_w": 0.27, "top_mid": 0.615, "under": 0.385, "mid_w": 0.30, "round": 4.5, "step": 0.02, "ridge": 0.0, "blunt": 0.03, "plan": 0.11, "plan_n": 2.4},
    "tub": {"bulkhead_y": 0.645, "rim_y": 0.613, "under_front": 0.345, "front_w": 0.35, "square": 6.0, "vee": 0.25},
    "airbox": {"y": 0.885, "h": 0.17, "w": 0.165, "z": -0.03, "rake": -0.25, "n": 2.4, "tri": 0.15, "gap": 0.20, "blend": 0.03, "neck": 0.02, "rim": 0.019, "split": False, "splay": 0.25, "leg": 0.034, "ears": False},
    "tail": {"y": 0.35, "h": 0.088, "w": 0.068, "n": 5.0, "n_top": 2.8, "end": -2.40, "light": [0.084, 0.118, 0.0], "frame": True},
    "cover": {"y60": 0.955, "y110": 0.82, "y160": 0.645, "y205": 0.47, "w": 0.27, "tail_w": 0.085, "full": 1.0, "fin": 0.0},
    "pods": {"inlet_z": 0.54, "mouth": 0.345, "knee": 0.47, "chin": 1.45, "out": 0.69, "belly": 0.005, "out70": 0.59, "out115": 0.41, "out165": 0.19, "top": 0.585, "hump": 0.005, "top70": 0.475, "top115": 0.36, "top165": 0.30, 
             "undercut": 0.26, "slope": 0.03, "slope_rear": 0.17, "n": 7.0, "sweep": 0.12, "lean": 0.10, "rim": 0.034, "blend": 0.03, "corner": 5.0},
    "exhaust": {"x": 0.41, "y": 0.335, "z": -0.86, "w": 0.10, "h": 0.075, "l": 0.30},
    "gills": [],
    "front_wing": {"flaps": 3, "arch": 0.015, "chord": 0.30, "rise": 0.085, "cascade": 1, "inner": 0.27, "endplate": "curved", "angle": 12},
    "rear_wing": {"chord": 0.23, "angle": 12, "spoon": 0.0, "louvres": 4, "pylon": "swan", "beam": 1},
    "floor": {"front_w": 0.60, "mid_w": 0.73, "slots": 2, "strakes": 2},
    "barge": {"kind": "single", "h": 0.34, "under": 1}, "mirror": {"kind": "stalk", "x": 0.47, "z": 0.70, "y": 0.715},
    "suspension": {"front_rod": "push", "rear_rod": "pull", "upper_front_y": 0.565, "anhedral": 0.02},
    "extras": ["antennae"],
}
GENERATIONS = {"2013": G2013}


def merged(base, over):
    """The team's figures laid over the generation's."""
    out = copy.deepcopy(base)
    for k, v in over.items():
        out[k] = merged(out[k], v) if isinstance(v, dict) and isinstance(out.get(k), dict) else copy.deepcopy(v)
    return out
