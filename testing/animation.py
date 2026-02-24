import numpy as np
import matplotlib.pyplot as plt
from matplotlib.animation import FuncAnimation

# ----------------------------
# Axis-driven metaball orb demo
# Dependencies: numpy, matplotlib
# Controls: 1=calm, 2=flow, 3=tense, 4=overload, q=quit
# ----------------------------

# Render settings
N = 220                 # grid resolution (higher = nicer, slower)
FPS = 30
DT = 1.0 / FPS

# Coordinate grid (normalized)
x = np.linspace(-1.2, 1.2, N)
y = np.linspace(-1.2, 1.2, N)
X, Y = np.meshgrid(x, y)

def smoothstep(a, b, t):
    t = np.clip((t - a) / (b - a), 0.0, 1.0)
    return t * t * (3 - 2 * t)

def hsv_to_rgb(h, s, v):
    # Vectorized HSV->RGB (h,s,v in [0,1])
    i = np.floor(h * 6.0).astype(int)
    f = h * 6.0 - i
    p = v * (1.0 - s)
    q = v * (1.0 - f * s)
    t = v * (1.0 - (1.0 - f) * s)
    i = i % 6

    r = np.choose(i, [v, q, p, p, t, v])
    g = np.choose(i, [t, v, v, q, p, p])
    b = np.choose(i, [p, p, t, v, v, q])
    return np.stack([r, g, b], axis=-1)

def metaball_field(centers, radii, softness):
    """
    Sum of Gaussian-like blobs.
    softness: higher = blurrier blobs (gentler), lower = sharper
    """
    field = np.zeros((N, N), dtype=np.float32)
    for (cx, cy), r in zip(centers, radii):
        # Gaussian falloff; r sets scale
        dx = X - cx
        dy = Y - cy
        # softness affects exponent strength
        s = np.clip(softness, 0.15, 2.5)
        field += np.exp(-(dx*dx + dy*dy) / (2.0 * (r * s) ** 2))
    return field

def make_orb_rgb(field, time_t, saturation, glow, colorfulness, background_black=True):
    """
    Convert scalar field -> RGB with jewel-like inner glow.
    """
    # Normalize
    f = field
    f = (f - f.min()) / (f.max() - f.min() + 1e-8)

    # Orb mask: keep only the central "mass"
    # Threshold chosen to make metaballs merge nicely
    mask = smoothstep(0.30, 0.62, f)

    # Edge glow from gradient magnitude (cheap and effective)
    gx, gy = np.gradient(f)
    edge = np.clip(np.sqrt(gx*gx + gy*gy), 0.0, 1.0)
    edge = edge ** 0.7

    # Hue field: slow drifting hue inside orb
    # colorfulness controls how much hue changes across the orb
    hue = (0.58 + 0.08*np.sin(time_t*0.35) + colorfulness*(0.15*X + 0.12*Y)) % 1.0

    sat = np.clip(saturation, 0.0, 1.0)
    val = np.clip(0.05 + 0.95*(0.35*mask + 0.65*f*mask), 0.0, 1.0)

    base_rgb = hsv_to_rgb(hue, sat, val)

    # Glow: add edge + inner bloom
    inner = (f ** 1.8) * mask
    glow_strength = np.clip(glow, 0.0, 2.0)

    rgb = base_rgb
    rgb += glow_strength * (0.55*inner[..., None] + 0.75*edge[..., None]) * np.array([1.0, 1.0, 1.0])[None, None, :]

    # Clamp
    rgb = np.clip(rgb, 0.0, 1.0)

    if background_black:
        rgb *= mask[..., None] + (1.0 - mask[..., None]) * 0.0

    return rgb

class AxisController:
    def __init__(self):
        # Current axis values (the system's internal "energy state")
        self.axes = {
            "speed": 0.20,          # motion speed
            "noise": 0.05,          # path wobble amplitude
            "fragmentation": 0.05,  # 0=one mass, 1=many droplets
            "saturation": 0.20,     # color saturation
            "glow": 0.45,           # glow intensity
            "jitter": 0.02,         # micro jitter in blobs
            "softness": 1.55,       # blob softness (higher = smoother)
        }

        # Targets per named state
        self.targets = {
            "calm": {
                "speed": 0.12, "noise": 0.02, "fragmentation": 0.02,
                "saturation": 0.12, "glow": 0.35, "jitter": 0.01, "softness": 1.9
            },
            "flow": {
                "speed": 0.40, "noise": 0.08, "fragmentation": 0.12,
                "saturation": 0.55, "glow": 0.60, "jitter": 0.02, "softness": 1.55
            },
            "tense": {
                "speed": 0.75, "noise": 0.16, "fragmentation": 0.35,
                "saturation": 0.70, "glow": 0.85, "jitter": 0.06, "softness": 1.25
            },
            "overload": {
                "speed": 1.25, "noise": 0.28, "fragmentation": 0.85,
                "saturation": 0.95, "glow": 1.25, "jitter": 0.12, "softness": 0.95
            },
        }

        self.state = "calm"

        # Smoothing speed for parameter interpolation
        self.lerp_rate = 2.8  # higher = faster transitions

    def set_state(self, name):
        if name in self.targets:
            self.state = name

    def step(self, dt):
        # Exponential smoothing toward target axis vector
        target = self.targets[self.state]
        k = 1.0 - np.exp(-self.lerp_rate * dt)
        for key in self.axes:
            self.axes[key] += (target[key] - self.axes[key]) * k

# Metaball "agents" that form the orb
rng = np.random.default_rng(7)
MAX_BLOBS = 18

# Each blob has a base orbit phase and base radius
blob_phase = rng.uniform(0, 2*np.pi, size=MAX_BLOBS)
blob_radius = rng.uniform(0.08, 0.20, size=MAX_BLOBS)   # metaball size
blob_orbit = rng.uniform(0.00, 0.55, size=MAX_BLOBS)    # how far from center blob wants to orbit
blob_spin = rng.uniform(0.6, 1.6, size=MAX_BLOBS)       # individual angular velocity multiplier

controller = AxisController()
t = 0.0

# Setup plot
fig, ax = plt.subplots(figsize=(5.5, 5.5), facecolor="black")
ax.set_facecolor("black")
ax.axis("off")

# Initial frame
initial_centers = [(0.0, 0.0)]
initial_radii = [0.18]
field0 = metaball_field(initial_centers, initial_radii, softness=1.8)
rgb0 = make_orb_rgb(field0, 0.0, saturation=0.2, glow=0.4, colorfulness=0.1)
im = ax.imshow(rgb0, interpolation="bilinear", origin="lower")

# UI text (small, subtle)
txt = ax.text(
    0.02, 0.02, "State: calm (press 1-4)",
    transform=ax.transAxes, color=(0.85, 0.85, 0.85),
    fontsize=10, ha="left", va="bottom"
)

def centers_for_axes(time_t, axes):
    """
    Build blob centers based on axis system.
    fragmentation controls how many blobs are active and how separated they are.
    noise and jitter add wobble.
    """
    frag = np.clip(axes["fragmentation"], 0.0, 1.0)
    speed = axes["speed"]
    noise = axes["noise"]
    jitter = axes["jitter"]

    # Active blob count increases with fragmentation
    count = int(np.clip(1 + frag * (MAX_BLOBS - 1), 1, MAX_BLOBS))

    # Separation increases with fragmentation but keep it within orb bounds
    sep = 0.05 + 0.55 * frag

    centers = []
    radii = []

    # A dominant core blob keeps the orb coherent
    centers.append((0.0 + 0.02*np.sin(time_t*0.4), 0.0 + 0.02*np.cos(time_t*0.35)))
    radii.append(0.22 - 0.06*frag)

    # Orbiting droplets
    for i in range(count - 1):
        ph = blob_phase[i]
        base_orbit = blob_orbit[i] * sep
        ang = ph + time_t * speed * blob_spin[i]

        # Smooth wobble, loop friendly
        wobx = noise * 0.18 * np.sin(time_t * (0.7 + 0.15*i) + ph*1.7)
        woby = noise * 0.18 * np.cos(time_t * (0.65 + 0.17*i) + ph*1.3)

        # Micro jitter (small, more noticeable in tense/overload)
        jx = jitter * 0.06 * np.sin(time_t*7.0 + ph*2.9)
        jy = jitter * 0.06 * np.cos(time_t*6.3 + ph*2.2)

        cx = base_orbit * np.cos(ang) + wobx + jx
        cy = base_orbit * np.sin(ang) + woby + jy

        centers.append((cx, cy))
        radii.append(blob_radius[i] * (0.85 + 0.45*(1.0 - frag)))

    return centers, radii

def animate(_frame):
    global t
    t += DT
    controller.step(DT)
    axes = controller.axes

    centers, radii = centers_for_axes(t, axes)
    field = metaball_field(centers, radii, softness=axes["softness"])

    # Colorfulness grows with saturation and fragmentation for "expressive" and "alert"
    colorfulness = np.clip(0.05 + 0.55*axes["saturation"] + 0.35*axes["fragmentation"], 0.0, 1.0)

    rgb = make_orb_rgb(
        field,
        time_t=t,
        saturation=axes["saturation"],
        glow=axes["glow"],
        colorfulness=colorfulness
    )

    im.set_data(rgb)
    txt.set_text(f"State: {controller.state} (press 1-4, q=quit)")
    return (im, txt)

def on_key(event):
    if event.key == "1":
        controller.set_state("calm")
    elif event.key == "2":
        controller.set_state("flow")
    elif event.key == "3":
        controller.set_state("tense")
    elif event.key == "4":
        controller.set_state("overload")
    elif event.key == "q":
        plt.close(fig)

fig.canvas.mpl_connect("key_press_event", on_key)

ani = FuncAnimation(fig, animate, interval=1000/FPS, blit=True)
plt.show()
