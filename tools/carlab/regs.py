"""The generations: what the rules fix, and the middle-of-the-road figures each team's design starts from."""
import copy

G2013 = {
    "hub_front": (0.720, 0.3645, 1.7243), "hub_rear": (0.718, 0.3837, -1.7243),
    "tyre_front": (0.3645, 0.270), "tyre_rear": (0.3837, 0.356),      # radius, width
    "wing_front": {"half": 0.90, "neutral": 0.25, "y": 0.095}, "wing_rear": {"half": 0.375, "top": 0.95},
    "nose": {"tip_z": 2.62, "tip_y": 0.375, "tip_h": 0.15, "tip_w": 0.26, "top_mid": 0.535, "under": 0.345, "mid_w": 0.32, "round": 2.5, "step": 0.035, "ridge": 0.0, "blunt": 0.07},
    "tub": {"bulkhead_y": 0.625, "rim_y": 0.625, "under_front": 0.345, "front_w": 0.40, "square": 3.2, "vee": 0.25},
    "airbox": {"y": 0.875, "h": 0.165, "w": 0.215, "z": -0.02, "rake": -0.25, "n": 2.3, "tri": 0.15, "blend": 0.07, "rim": 0.018, "split": False},
    "cover": {"y60": 0.86, "y110": 0.70, "y160": 0.53, "y205": 0.415, "w": 0.27, "tail_w": 0.085, "full": 1.5, "fin": 0.0},
    "pods": {"inlet_z": 0.42, "out": 0.655, "belly": 0.02, "out70": 0.58, "out115": 0.40, "out165": 0.20, "top": 0.545, "hump": 0.015, "top70": 0.48, "top115": 0.385, "top165": 0.31, "bottom": 0.26,
             "undercut": 0.16, "cut_shape": 1.5, "slope": 0.06, "n": 3.6, "sweep": 0.18, "lean": 0.10, "rim": 0.020, "blend": 0.06},
    "exhaust": {"x": 0.37, "y": 0.325, "z": -1.06, "w": 0.085, "h": 0.065, "l": 0.26},
    "gills": [],
    "front_wing": {"flaps": 3, "arch": 0.03, "chord": 0.30, "rise": 0.145, "cascade": 1, "inner": 0.27, "endplate": "curved", "angle": 12},
    "rear_wing": {"chord": 0.23, "angle": 12, "spoon": 0.0, "louvres": 4, "pylon": "swan", "beam": 1},
    "floor": {"front_w": 0.62, "mid_w": 0.70, "slots": 2, "strakes": 2},
    "barge": {"kind": "single", "h": 0.34}, "mirror": {"kind": "stalk", "x": 0.47, "z": 0.66},
    "suspension": {"front_rod": "push", "rear_rod": "pull", "upper_front_y": 0.53, "anhedral": 0.02},
    "extras": [],
}
GENERATIONS = {"2013": G2013}


def merged(base, over):
    """The team's figures laid over the generation's."""
    out = copy.deepcopy(base)
    for k, v in over.items():
        out[k] = merged(out[k], v) if isinstance(v, dict) and isinstance(out.get(k), dict) else copy.deepcopy(v)
    return out
