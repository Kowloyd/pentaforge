#!/usr/bin/env python3
"""Writes Resources/FactoryPresets.txt. Every category has its own recipes; every preset picks one,
gives it a character in words, and sets details of its own. The script refuses unknown parameters,
values outside their range, and presets that are too much alike.   python3 Tools/make_presets.py
With the output of PENTAFORGE_ONLY=levels PentaforgeTests as an argument it also evens out how loud they are."""
import math, os, random, re, sys, zlib

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")

def names_of(header, space):
    block = re.search(r"namespace " + space + r"\s*\{.*?names\[count\] \{(.*?)\};", header, re.S).group(1)
    return re.findall(r'"([^"]+)"', block)
H = open(os.path.join(ROOT, "Source/Core/Parameters.h")).read()
OSC, FLT, ENV, LFO, SLOT = (names_of(H, s) for s in ("osc", "flt", "env", "lfo", "slot"))
ARP, SEQ, CLK, LAYER, GLOBAL, FXP = (names_of(H, s) for s in ("arp", "seq", "clk", "layer", "global", "fxp"))
VALID = set()
for l in "ab":
    VALID |= {f"{l}_osc{o}_{n}" for o in (1, 2, 3) for n in OSC} | {f"{l}_flt{f}_{n}" for f in (1, 2, 3) for n in FLT} | {f"{l}_flt_routing"}
    VALID |= {f"{l}_env{e}_{n}" for e in range(1, 7) for n in ENV} | {f"{l}_lfo{i}_{n}" for i in range(1, 7) for n in LFO}
    VALID |= {f"{l}_mod{s}_{n}" for s in range(1, 41) for n in SLOT} | {f"{l}_link{k}_{n}" for k in ("12", "23", "13") for n in ("mode", "amount")}
    VALID |= {f"{l}_arp_{n}" for n in ARP} | {f"{l}_seq_{n}" for n in SEQ} | {f"{l}_clock_{n}" for n in CLK} | {f"{l}_layer_{n}" for n in LAYER}
VALID |= {f"{r}_fx{s}_{n}" for r in "abm" for s in range(1, 6) for n in FXP} | {"g_" + n for n in GLOBAL}

# Ranges that are not 0..1
RANGE = {"octave": (-3, 3), "semi": (-12, 12), "fine": (-100, 100), "va_width": (.05, .95), "pan": (-1, 1), "unison": (1, 8), "wave": (0, 3), "engine": (0, 4), "va_shaper": (0, 3), "output": (0, 1),
         "wt_warp": (0, 2), "wt_frames": (0, 1), "gr_mode": (0, 1), "gr_speed": (0, 4), "gr_size": (.005, .5), "gr_density": (1, 100), "gr_sync": (0, 6), "gr_pitch": (-24, 24), "gr_window": (0, 3),
         "rs_model": (0, 5), "rs_exciter": (0, 5), "rs_decay": (.05, 30), "fm_depth": (0, 2), "fm_feedback": (0, 2), "fm_time": (.1, 10)}
def limits(key):
    p, n = key.split("_", 1)[0], key.split("_", 1)[1]
    if re.match(r"osc\d_", n): return RANGE.get(n.split("_", 1)[1], (0, 1))
    m = re.match(r"flt\d_(.*)", n)
    if m: return {"mode": (0, 13), "cutoff": (20, 20000), "env_amount": (-1, 1), "env_source": (0, 5), "mod_amount": (0, 2), "input": (-24, 24), "output": (-24, 24)}.get(m.group(1), (0, 1))
    m = re.match(r"env\d_(.*)", n)
    if m: return {"attack": (.001, 10), "decay": (.005, 20), "release": (.005, 20), "hold": (0, 10), "curve": (-1, 1)}.get(m.group(1), (0, 1))
    m = re.match(r"lfo\d_(.*)", n)
    if m: return {"shape": (0, 8), "rate": (.02, 40), "sync": (0, 16), "delay": (0, 10), "fade": (0, 10)}.get(m.group(1), (0, 1))
    m = re.match(r"mod\d+_(.*)", n)
    if m: return {"source": (0, 27), "dest": (0, 200), "amount": (-1, 1), "polarity": (0, 2), "curve": (-1, 1), "lag": (0, 5)}.get(m.group(1), (0, 1))
    m = re.match(r"fx\d_(.*)", n)
    if m: return {"type": (0, 23), "stereo": (0, 4)}.get(m.group(1), (0, 1))
    return {"flt_routing": (0, 3), "link12_mode": (0, 6), "link23_mode": (0, 6), "link13_mode": (0, 6), "arp_mode": (0, 5), "arp_rate": (0, 11), "arp_octaves": (1, 4), "arp_gate": (.05, 1), "arp_latch": (0, 2),
            "arp_velocity": (0, 6), "arp_length": (0, 12), "seq_mode": (0, 2), "seq_rate": (0, 11), "seq_length": (1, 32), "seq_direction": (0, 3), "clock_tempo": (20, 300), "layer_volume": (-60, 6),
            "layer_pan": (-1, 1), "layer_transpose": (-24, 24), "layer_octave": (-3, 3), "layer_detune": (-50, 50), "voices_a": (1, 15), "layer_balance": (-1, 1)}.get(n, (0, 1))

# --- names for numbers ---------------------------------------------------------
VA, WT, GR, RS, FM = range(5)
SINE, TRI, SAW, PULSE = range(4)
LP12, LP24, HP12, BP12, LP36, HP24, NOTCH, COMB, FORMANT, LADDER, SVF, SEM, DIODE, OFF = range(14)
TABLES = ["Basic Shapes", "Pulse Width", "Harmonic Sweep", "Vowels", "Drawbars", "FM Two", "FM Metal", "Sync Sweep", "Folded Sine", "Glass", "Spectral Noise", "Comb", "Digital Steps"]
SAMPLES = ["Glass cloud", "Choir", "Bowed strings", "Metal rain", "Wind", "Organ dust", "Kalimba phrase", "Bell field", "Swarm", "Vowels", "Machine", "Deep drone"]
SRC = {n: i for i, n in enumerate("none env2 lfo1 vel key wheel touch bend random env1 env3 env4 env5 env6 lfo2 lfo3 lfo4 lfo5 lfo6 level press slide mpitch expr lane1 lane2 lane3 lane4".split())}
DST = ["none", "pitch", "f1cut", "f1res", "volume", "pan", "link12", "link23", "link13"]
def per_osc(items): DST.extend(f"o{o}{i}" for o in (1, 2, 3) for i in items)
per_osc("pitch width level pan sub noise detune spread drift drive".split())
per_osc("pos spectrum warp".split())
per_osc("gpos gspeed gsize gdens grand gpitch gprand scatter gspread gshape".split())
per_osc("excite hard strike reso decay damp mat inharm rdens rspread rfeed".split())
per_osc("fmdepth fmfeed fmtime fmspread op1 op2 op3 op4 op5 op6".split())
DST += ["f1drive", "f1morph", "f1env", "f1in", "f1out"]
for f in "23": DST += [f"f{f}{x}" for x in "cut res drive morph env in out".split()]
DST += [f"rate{i}" for i in range(1, 7)]
for s in range(1, 6): DST += [f"fx{s}{x}" for x in "mix c1 c2 c3 c4 c5 c6".split()]
DST = {n: i for i, n in enumerate(DST)}
assert len(DST) == 201 and DST["o1pos"] == 39 and DST["o1excite"] == 78 and DST["f1drive"] == 141 and DST["fx1mix"] == 166

P, Z, S, D, N, X, R = "percent hertz seconds decibels number sync ratio".split()
FX = {  # type number, then for each control: unit, low, high, standard. The same as in FxInfo.cpp
 "reverb": (1, [(P,0,1,.5),(S,.1,30,2.5),(Z,500,20000,7000),(P,0,.25,.015),(Z,20,2000,120),(P,0,1,.3)]),
 "room": (2, [(P,0,1,.4),(S,.1,30,.6),(Z,500,20000,6000),(P,0,.25,0),(Z,20,2000,150),(P,0,1,.1)]),
 "hall": (3, [(P,0,1,.7),(S,.1,30,4.5),(Z,500,20000,5500),(P,0,.25,.03),(Z,20,2000,150),(P,0,1,.35)]),
 "plate": (4, [(P,0,1,.5),(S,.1,30,2),(Z,500,20000,12000),(P,0,.25,0),(Z,20,2000,200),(P,0,1,.2)]),
 "shimmer": (5, [(P,0,1,.7),(S,.1,30,6),(Z,500,20000,8000),(P,0,1,.5),(P,-12,24,12),(P,0,1,.3)]),
 "warp": (6, [(P,0,1,.6),(S,.1,30,5),(Z,500,20000,9000),(N,0,1,0),(P,0,1,.5),(P,0,1,.3)]),
 "delay": (7, [(S,.001,2,.35),(P,0,.98,.4),(Z,500,20000,7000),(P,0,1,.25),(Z,20,2000,100),(X,0,12,0)]),
 "pingpong": (8, [(S,.001,2,.3),(P,0,.98,.45),(Z,500,20000,7000),(P,0,1,1),(Z,20,2000,100),(X,0,12,0)]),
 "tape": (9, [(S,.001,2,.4),(P,0,1.1,.5),(Z,500,20000,3500),(P,0,1,.3),(P,0,1,.3),(X,0,12,0)]),
 "grains": (10, [(S,.001,2,.3),(P,0,.95,.4),(S,.02,.3,.12),(P,-24,24,12),(P,0,1,.3),(X,0,12,0)]),
 "chorus": (11, [(Z,.02,10,.6),(P,0,1,.4),(S,.001,.04,.012),(P,0,.9,0),(P,0,1,.8),(Z,500,20000,12000)]),
 "phaser": (12, [(Z,.02,10,.3),(P,0,1,.6),(Z,100,8000,900),(P,0,.95,.4),(N,2,12,6),(P,0,1,.5)]),
 "flanger": (13, [(Z,.02,10,.2),(P,0,1,.7),(S,.0005,.01,.002),(P,-.95,.95,.6),(P,0,1,.4),(Z,500,20000,16000)]),
 "distortion": (14, [(D,0,48,18),(Z,500,20000,6000),(P,0,1,.5),(P,0,1,.1),(Z,20,2000,60),(D,-24,12,0)]),
 "saturation": (15, [(D,0,24,8),(Z,500,20000,12000),(P,0,1,.4),(Z,20,2000,20),(D,-24,12,0),(P,0,1,0)]),
 "crusher": (16, [(N,1,16,8),(Z,200,48000,12000),(P,0,1,0),(Z,500,20000,16000),(D,0,24,0),(D,-24,12,0)]),
 "shifter": (17, [(P,-1000,1000,40),(P,-10,10,0),(P,0,.9,0),(S,.001,.5,.05),(P,0,1,0),(Z,500,20000,16000)]),
 "ring": (18, [(Z,1,5000,220),(P,0,1,0),(Z,.02,10,.5),(P,0,1,0),(P,0,1,0),(Z,500,20000,16000)]),
 "spectral": (19, [(P,0,1,.5),(N,0,1,0),(P,-12,12,0),(P,0,1,0),(P,-1,1,0),(P,0,1,0)]),
 "comb": (20, [(Z,20,5000,220),(P,-.98,.98,.8),(P,0,1,.3),(P,0,50,8),(Z,.02,10,.2),(P,0,1,0)]),
 "imager": (21, [(P,0,2,1.3),(Z,20,500,120),(P,0,.03,0),(P,-1,1,0),(D,-12,12,0),(D,-12,12,0)]),
 "compressor": (22, [(D,-60,0,-20),(R,1,20,3),(S,.0001,.2,.01),(S,.01,2,.15),(D,0,24,6),(D,0,24,4)]),
 "eq": (23, [(D,-18,18,0),(Z,30,600,150),(D,-18,18,0),(Z,100,10000,1200),(R,.3,8,1),(D,-18,18,0)]) }
def position(control, value):
    unit, low, high, _ = control
    value = min(high, max(low, value))
    return math.log(value / low) / math.log(high / low) if unit in (Z, S, R) else (value - low) / (high - low)

# --- one preset ----------------------------------------------------------------
class Preset:
    def __init__(self, name, category, tags):
        self.name, self.category, self.tags = name, category, tags
        self.v, self.extra, self.slots, self.fxs = {}, [], {"a": 0, "b": 0}, {"a": 0, "b": 0, "m": 0}
        self.l = "a"
        self.r = random.Random(zlib.crc32(name.encode())) # the name decides, so a preset never changes by accident
    def set(self, key, value):
        if key not in VALID: sys.exit(f"{self.name}: unknown parameter {key}")
        low, high = limits(key)
        if not low - 1e-9 <= value <= high + 1e-9: sys.exit(f"{self.name}: {key}={value} is outside {low}..{high}")
        self.v[key] = value
    def layer(self, l): self.l = l; return self
    def u(self, low, high): return self.r.uniform(low, high)
    def e(self, low, high): return math.exp(self.r.uniform(math.log(low), math.log(high)))
    def pick(self, *options): return self.r.choice(options)

    def osc(self, o, engine, level, **k):
        self.set(f"{self.l}_osc{o}_engine", engine); self.set(f"{self.l}_osc{o}_level", level)
        for n, x in k.items(): self.set(f"{self.l}_osc{o}_" + {"width": "va_width", "sub": "va_sub", "noise": "va_noise", "drift": "va_drift", "shaper": "va_shaper", "drive": "va_drive"}.get(n, n), x)
    def va(self, o, wave, level, **k): self.osc(o, VA, level, wave=wave, **k)
    def wt(self, o, table, level, position=0, **k):
        self.osc(o, WT, level, wt_position=position, **k); self.extra.append(f"table {'ab'.index(self.l)} {o - 1} {TABLES.index(table)}")
    def gr(self, o, sample, level, **k):
        self.osc(o, GR, level, **{"gr_" + n if n not in ("octave", "semi", "fine", "pan", "output", "noise", "sub") else n: x for n, x in k.items()}); self.extra.append(f"sample {'ab'.index(self.l)} {o - 1} {SAMPLES.index(sample)}")
    def rs(self, o, model, exciter, level, **k):
        self.osc(o, RS, level, rs_model="string bar plate membrane bell modal".split().index(model), rs_exciter="strike pluck mallet noise bow input".split().index(exciter),
                 **{"rs_" + n if n not in ("octave", "semi", "fine", "pan", "output", "noise", "sub") else n: x for n, x in k.items()})
    def fm(self, o, level, alg, osc={}, **k):
        self.osc(o, FM, level, **osc)
        words = [f"alg={alg}"] + [f"{n}=" + ",".join(f"{x:g}" for x in v) for n, v in k.items() if n != "links"] + ["link=" + ",".join(f"{x:g}" for x in v) for v in k.get("links", [])]
        self.extra.append(f"fm {'ab'.index(self.l)} {o - 1} " + " ".join(words))
    def link(self, which, mode, amount):
        self.set(f"{self.l}_link{which}_mode", "off fm pm ring sync cross feed".split().index(mode)); self.set(f"{self.l}_link{which}_amount", amount)
    def flt(self, f, mode, cutoff, res=.1, **k):
        self.set(f"{self.l}_flt{f}_mode", mode); self.set(f"{self.l}_flt{f}_cutoff", min(20000, max(20, cutoff))); self.set(f"{self.l}_flt{f}_resonance", res)
        for n, x in k.items(): self.set(f"{self.l}_flt{f}_" + {"env": "env_amount", "key": "keytrack", "src": "env_source"}.get(n, n), x)
    def env(self, e, a, d, s, r, **k):
        for n, x in zip(("attack", "decay", "sustain", "release"), (a, d, s, r)): self.set(f"{self.l}_env{e}_{n}", x)
        for n, x in k.items(): self.set(f"{self.l}_env{e}_{n}", x)
    def lfo(self, i, shape, rate=None, sync=None, **k):
        self.set(f"{self.l}_lfo{i}_shape", shape)
        if rate is not None: self.set(f"{self.l}_lfo{i}_rate", rate)
        if sync is not None: self.set(f"{self.l}_lfo{i}_sync", sync)
        for n, x in k.items(): self.set(f"{self.l}_lfo{i}_{n}", x)
    def mod(self, source, dest, amount, **k):
        self.slots[self.l] += 1
        n = f"{self.l}_mod{self.slots[self.l]}_"
        self.set(n + "source", SRC[source]); self.set(n + "dest", DST[dest]); self.set(n + "amount", amount)
        for a, x in k.items(): self.set(n + a, x)
    def fx(self, kind, mix, rack=None, stereo=0, **k): # controls by number: c1=..., in real units
        rack = rack or self.l
        self.fxs[rack] += 1
        n = f"{rack}_fx{self.fxs[rack]}_"
        number, controls = FX[kind]
        self.set(n + "type", number); self.set(n + "mix", mix)
        if stereo: self.set(n + "stereo", stereo)
        for i, c in enumerate(controls, 1): self.set(f"{n}c{i}", round(position(c, k.get(f"c{i}", c[3])), 4))
    def g(self, **k):
        for n, x in k.items(): self.set("g_" + n, x)
    def lay(self, **k):
        for n, x in k.items(): self.set(f"{self.l}_layer_{n}", x)
    def arp(self, **k):
        self.set(f"{self.l}_arp_on", 1)
        for n, x in k.items(): self.set(f"{self.l}_arp_{n}", x)
    def seq(self, mode, rate, length, pattern, **k):
        for n, x in dict(mode=mode, rate=rate, length=length, **k).items(): self.set(f"{self.l}_seq_{n}", x)
        self.extra.append(f"seq {'ab'.index(self.l)} " + " ".join(f"{n}=" + (v if isinstance(v, str) else ",".join(f"{x:g}" for x in v)) for n, v in pattern.items()))
    def draw(self, i, values): self.extra.append(f"lfo {'ab'.index(self.l)} {i - 1} " + ",".join(f"{x:g}" for x in values))
    def points(self, e, sustain, loop, *pts):
        self.set(f"{self.l}_env{e}_type", 1); self.set(f"{self.l}_env{e}_loop", 1 if loop is not None else 0)
        self.extra.append(f"env {'ab'.index(self.l)} {e - 1} {sustain} {loop or 0} " + " ".join(",".join(f"{x:g}" for x in p) for p in pts))
    def text(self):
        out = [f"@{self.name}|{self.category}|{','.join(self.tags)}"]
        items = [f"{k}={v:.4g}" if isinstance(v, float) else f"{k}={v}" for k, v in sorted(self.v.items())]
        for i in range(0, len(items), 12): out.append("p " + " ".join(items[i:i + 12]))
        return "\n".join(out + self.extra)

# --- shared touches ------------------------------------------------------------
def hands(p, bright="f1cut", amount=.25):
    """What every preset gets: velocity, pressure and the wheel change its brightness."""
    p.mod("vel", bright, round(amount * p.u(.5, 1), 3))
    p.mod("touch", bright, round(amount, 3), lag=.08)
    p.mod("wheel", bright, round(amount * 1.1, 3), lag=.05)
def space(p, kind, mix, **k): p.fx(kind, round(mix, 3), **k)
def has(p, *words): return any(w in p.tags for w in words)
def shade(p, value): return value * (.45 if has(p, "dark") else 1.9 if has(p, "bright") else 1)

def character(p):
    """Makes the tags true: each of these words changes something that can be heard."""
    a, room = p.l, lambda kind, mix, **k: p.fx(kind, mix, rack="m", **k) if p.fxs["m"] < 5 else None
    def scale(key, factor):
        if key in p.v: low, high = limits(key); p.v[key] = min(high, max(low, p.v[key] * factor))
    if has(p, "warm"): room("saturation", .6, c1=p.u(3, 9), c2=p.e(5000, 10000), c3=p.u(.4, .8))
    if has(p, "cold"): room("eq", 1, c1=-p.u(2, 5), c2=250, c6=p.u(1.5, 4)); p.v[f"{a}_osc1_va_drift"] = 0
    if has(p, "wide"): room("imager", 1, c1=p.u(1.4, 1.8), c2=p.u(120, 220), c3=p.u(0, .008))
    if has(p, "soft"): room("eq", 1, c3=-p.u(1, 4), c4=p.e(1800, 3500), c5=.6, c6=-p.u(1, 4)); scale(f"{a}_env1_attack", 1.8); scale(f"{a}_env1_release", 1.4)
    if has(p, "sharp"): room("compressor", 1, c1=-p.u(18, 28), c2=p.u(3, 6), c3=.03, c4=.08, c6=p.u(3, 7)); scale(f"{a}_env2_decay", .6)
    if has(p, "large"): room("hall", p.u(.15, .28), c1=p.u(.8, 1), c2=p.e(6, 11), c4=p.u(.03, .08)); scale(f"{a}_env1_release", 1.8)
    if has(p, "moving"): p.lfo(5, p.pick(1, 2, 7), sync=p.pick(3, 5, 8, 10)); p.mod("lfo5", "f1cut", p.u(.12, .3)); p.mod("lfo5", "pan", p.u(.1, .4))
    if has(p, "noisy"): p.set(f"{a}_osc2_va_noise", p.u(.15, .4)); room("crusher", p.u(.15, .35), c1=p.pick(5, 6, 7), c2=p.e(6000, 16000))
    if has(p, "lofi"): room("crusher", p.u(.35, .7), c1=p.pick(6, 7, 8), c2=p.e(7000, 18000), c3=p.u(0, .3)); room("tape", .12, c4=.7)
    if has(p, "metal"): room("comb", p.u(.12, .28), c1=p.e(180, 900), c2=p.u(.5, .8), c3=p.u(.1, .5), c4=p.u(3, 20))
    if has(p, "strange"): room("shifter", p.u(.12, .35), c1=p.pick(-1, 1) * p.e(4, 160), c5=p.pick(0, 1), c3=p.u(0, .5))
    if has(p, "slow"): scale(f"{a}_env1_attack", 3); scale(f"{a}_lfo1_rate", .4)
    if has(p, "harsh"): room("distortion", p.u(.1, .25), c1=p.u(14, 26), c3=p.u(.5, 1))
    # The rest is left to the name: small settings that make one sound of a kind differ from the next
    if f"{a}_flt2_mode" not in p.v:
        second = p.pick(None, None, HP12, NOTCH, SVF, COMB)
        if second == HP12: p.flt(2, HP12, p.e(60, 260), p.u(0, .3))
        if second == NOTCH: p.flt(2, NOTCH, p.e(500, 4000), p.u(0, .4)); p.mod("lfo4", "f2cut", p.u(.05, .2))
        if second == SVF: p.flt(2, SVF, p.e(1500, 6000), p.u(0, .3), morph=p.u(0, .25))
        if second == COMB: p.flt(2, COMB, p.e(120, 900), p.u(.15, .4), morph=p.u(.3, .7), key=1)
    if p.v[f"{a}_osc1_engine"] in (VA, WT): p.set(f"{a}_osc1_va_sub", p.pick(0, 0, round(p.u(.1, .45), 2))); p.set(f"{a}_osc1_va_width", round(p.u(.12, .5), 2))
    if f"{a}_osc2_level" in p.v: p.set(f"{a}_osc2_pan", round(p.u(-.4, .4), 2)); p.set(f"{a}_osc2_level", round(min(1, p.v[f"{a}_osc2_level"] * p.u(.7, 1.3)), 3))
    p.set(f"{a}_env1_curve", round(p.u(-.4, .3), 2))
    p.set(f"{a}_env1_velocity", round(p.u(.3, .8), 2)); p.set(f"{a}_osc1_phase", round(p.u(0, 1), 2)); p.mod("key", "f1cut", round(p.u(-.1, .15), 3)); p.set(f"{a}_layer_volume", round(min(0, p.v.get(f"{a}_layer_volume", 0) - p.u(0, 2)), 1))
    p.lfo(4, p.pick(SINE, 1, 7), p.e(.08, .8), retrigger=p.pick(0, 1)); p.mod("lfo4", p.pick("o2pan", "o1pan", "o3level", "f1res"), round(p.u(.05, .25), 3))

# --- pads ----------------------------------------------------------------------
def pad_analog(p):
    p.va(1, SAW, .6, unison=p.pick(4, 5, 6), detune=p.u(.18, .4), spread=.9, drift=.25)
    p.va(2, p.pick(SAW, PULSE), .5, unison=3, detune=p.u(.1, .3), fine=p.u(4, 9), octave=p.pick(0, -1), width=p.u(.2, .45))
    p.va(3, p.pick(SINE, TRI), .35, octave=-1)
    p.flt(1, p.pick(LADDER, LP24, SEM, LP12), shade(p, p.e(700, 1900)), p.u(.1, .35), key=.4, env=p.u(.05, .2))
    p.env(1, p.e(.35, 1.8), 2.5, .8, p.e(1.2, 4)); p.env(2, p.e(.8, 3), 4, .5, 3)
    p.lfo(1, 1, round(p.u(.06, .25), 3), retrigger=0); p.mod("lfo1", "f1cut", p.u(.05, .14)); p.lfo(2, SINE, .11, retrigger=0); p.mod("lfo2", "o2width", .3)
    p.fx("chorus", .45, c1=p.u(.2, .8), c2=p.u(.3, .6)); space(p, p.pick("hall", "reverb"), p.u(.25, .4), c2=p.e(3, 8)); hands(p)
def pad_table(p):
    a, b = p.r.sample(["Harmonic Sweep", "Vowels", "Drawbars", "Glass", "Folded Sine", "Spectral Noise", "Comb"], 2)
    p.wt(1, a, .6, p.u(.1, .6), unison=p.pick(3, 4), detune=p.u(.1, .25), spread=.9); p.wt(2, b, .45, p.u(.2, .8), octave=p.pick(0, 1), fine=p.u(-7, 7), pan=.2); p.va(3, SINE, .3, octave=-1)
    p.flt(1, p.pick(LP12, SVF, LP24), shade(p, p.e(1500, 4500)), p.u(.05, .3), key=.4)
    p.env(1, p.e(.4, 2), 3, .85, p.e(1.5, 4)); p.lfo(1, p.pick(SINE, 1, 7), p.e(.05, .3), retrigger=0); p.mod("lfo1", "o1pos", p.u(.2, .5)); p.lfo(2, 7, p.e(.08, .4), retrigger=0); p.mod("lfo2", "o2pos", p.u(.15, .4)); p.mod("random", "o1pan", .3)
    if p.r.random() < .5: p.fx("phaser", .35, c1=p.u(.08, .3), c2=.5)
    space(p, p.pick("hall", "reverb", "shimmer"), p.u(.28, .42), c2=p.e(4, 10)); hands(p)
def pad_choir(p):
    p.wt(1, "Vowels", .6, p.u(0, 1), unison=5, detune=p.u(.12, .25), spread=1); p.va(2, SAW, .35, unison=4, detune=.2, spread=.8, noise=p.u(.02, .08)); p.va(3, TRI, .3, octave=-1)
    p.flt(1, FORMANT, shade(p, 1000), p.u(.3, .6), morph=p.u(0, 1), output=6); p.flt(2, LP12, shade(p, p.e(2500, 6000)), .1); p.set(p.l + "_flt_routing", 0)
    p.env(1, p.e(.25, 1.2), 2, .85, p.e(1, 2.5)); p.lfo(1, 7, p.e(.1, .5), retrigger=0); p.mod("lfo1", "f1morph", p.u(.1, .35)); p.mod("lfo1", "o1pos", .2); p.mod("wheel", "f1morph", .5, lag=.1)
    p.fx("chorus", .4, c1=.4); space(p, "hall", p.u(.3, .45), c2=p.e(3.5, 7)); hands(p, "f2cut")
def pad_air(p):
    p.gr(1, p.pick("Choir", "Bowed strings", "Wind", "Swarm"), .65, position=p.u(0, 1), speed=p.u(.1, .5), size=p.u(.18, .4), density=p.u(14, 30), pos_random=p.u(.05, .3), scatter=.7, spread=.9)
    p.va(2, SAW, .3, unison=4, detune=.25, spread=1); p.va(3, SINE, .3, octave=-1)
    p.flt(1, p.pick(LP12, SVF), shade(p, p.e(1800, 5000)), .15, key=.4); p.flt(2, HP12, p.e(90, 220), .05); p.env(1, p.e(.6, 2.5), 3, .85, p.e(2, 5))
    p.lfo(1, 7, .15, retrigger=0); p.mod("lfo1", "f1cut", .12); p.mod("lfo1", "o1gpos", .1); p.fx("chorus", .3); space(p, p.pick("shimmer", "hall"), p.u(.35, .5), c2=p.e(5, 12)); hands(p)
def pad_dual(p):
    p.g(layer_mode=1, voices_a=8); pad_analog(p); p.lay(pan=-.25, volume=-3)
    p.layer("b"); pad_table(p); p.lay(pan=.25, volume=-3, octave=p.pick(0, 1)); p.layer("a")
def pad_fm(p):
    p.fm(1, p.u(.45, .65), p.pick(3, 4, 5), dict(fm_spread=p.u(.4, 1), fm_depth=p.u(.35, .85), fm_feedback=p.u(.5, 1.3)), ratio=[1, p.pick(1, 2, 3), p.pick(1, 2, 4), p.pick(1, 3, 5), p.pick(.5, 2), p.pick(1, 2, 7)], attack=[p.u(.3, 1), p.u(.8, 3), 1, p.u(1, 4), .6, 1], decay=[3, 4, 3, 5, 3, 3], sustain=[.9, p.u(.2, .7), .8, p.u(.1, .6), .9, .4], release=[2, 2, 2, 2, 2, 2], fine=[-3, 2, 4, -1, 0, 3])
    p.va(2, p.pick(SAW, PULSE, TRI), p.u(.2, .4), unison=p.pick(3, 4, 5, 6), detune=p.u(.12, .35), spread=p.u(.7, 1), octave=p.pick(0, 0, -1)); p.flt(1, LP12, shade(p, p.e(1500, 4000)), .1, key=.4); p.env(1, p.e(.4, 1.6), 3, .9, p.e(1.5, 3.5))
    p.lfo(1, SINE, p.e(.07, .3), retrigger=0); p.mod("lfo1", "o1fmdepth", p.u(.1, .25)); p.mod("wheel", "o1fmdepth", .3); p.fx("chorus", .35); space(p, "plate", p.u(.3, .4), c2=p.e(3, 7)); hands(p)
PADS = [("Northern Lights", pad_table, "bright wide"), ("Slow Tide", pad_analog, "warm dark"), ("Velvet Room", pad_analog, "warm"), ("Cathedral Breath", pad_choir, "vocal large"), ("Silver Fog", pad_air, "airy bright"),
 ("Amber Field", pad_analog, "warm bright"), ("Distant Shore", pad_air, "airy"), ("Morning Glass", pad_table, "bright"), ("Deep Orchard", pad_analog, "dark"), ("Paper Moon", pad_table, "soft"),
 ("Hollow Hills", pad_choir, "vocal dark"), ("Winter Choir", pad_choir, "vocal bright"), ("Sleeping City", pad_dual, "wide dark"), ("Cloud Harbor", pad_dual, "wide"), ("Lantern Festival", pad_fm, "bright"),
 ("Blue Hour", pad_fm, "soft dark"), ("Tall Grass", pad_air, "airy soft"), ("Old Observatory", pad_table, "dark"), ("Rosewood", pad_analog, "warm soft"), ("Weightless", pad_dual, "wide bright"),
 ("Salt Lake", pad_table, "cold"), ("Quiet Engine", pad_analog, "dark moving"), ("Halo", pad_choir, "vocal soft"), ("Snowfall", pad_fm, "cold bright"), ("Riverbed", pad_air, "dark airy"),
 ("Marble Hall", pad_table, "large"), ("Afterglow", pad_analog, "warm wide"), ("Opal", pad_table, "soft bright"), ("Lost Transmission", pad_air, "cold"), ("Garden at Night", pad_fm, "soft"),
 ("Saint Elmo", pad_choir, "vocal large"), ("Drifting Ice", pad_table, "cold bright"), ("Copper Sun", pad_analog, "bright"), ("Low Clouds", pad_dual, "dark"), ("First Snow", pad_air, "soft bright"),
 ("Warm Machine", pad_analog, "warm moving"), ("Monastery", pad_choir, "vocal dark"), ("Sea of Glass", pad_fm, "wide"), ("Far Horizon", pad_dual, "wide"), ("Dust and Light", pad_air, "bright moving"),
 ("Evening Primrose", pad_table, "warm"), ("Undertow", pad_analog, "dark wide"), ("Aurora Veil", pad_dual, "bright wide"), ("Silk Road", pad_fm, "warm"), ("Last Train Home", pad_analog, "soft")]

# --- digital -------------------------------------------------------------------
def digi_keys(p):
    p.wt(1, p.pick("Glass", "FM Two", "Drawbars", "Digital Steps"), .7, p.u(0, .7))
    p.wt(2, p.pick("Harmonic Sweep", "FM Metal", "Comb"), .35, p.u(.1, .6), octave=1, fine=p.u(-5, 5)); p.va(3, SINE, .3)
    p.flt(1, LP12, shade(p, p.e(2500, 7000)), .12, env=p.u(.05, .25), key=.6); p.env(1, .002, p.e(.8, 2.5), p.u(0, .35), p.e(.25, .8)); p.env(2, .001, p.e(.15, .6), 0, .3)
    p.mod("env2", "o1pos", p.u(.15, .5)); p.mod("vel", "o1pos", .2); p.fx(p.pick("chorus", "phaser"), .35); space(p, p.pick("plate", "room", "reverb"), p.u(.15, .28)); hands(p)
def digi_pluck(p):
    p.wt(1, p.pick("Sync Sweep", "Comb", "Pulse Width", "Folded Sine"), .7, p.u(.2, .9), unison=p.pick(1, 2, 4), detune=.15); p.wt(2, p.pick("Glass", "Digital Steps"), .35, p.u(0, 1), octave=1)
    p.flt(1, p.pick(LP24, SEM, DIODE), shade(p, p.e(500, 1600)), p.u(.15, .5), env=p.u(.25, .5), key=.5); p.env(1, .001, p.e(.2, .7), 0, p.e(.15, .4)); p.env(2, .001, p.e(.08, .35), 0, .2)
    p.mod("env2", "o1pos", -p.u(.2, .6)); p.fx("pingpong", p.u(.18, .32), c6=p.pick(3, 5, 6)); space(p, "plate", p.u(.12, .25)); hands(p)
def digi_sweep(p):
    p.wt(1, p.pick("Harmonic Sweep", "Sync Sweep", "Pulse Width", "Vowels"), .65, 0, unison=p.pick(4, 6), detune=p.u(.15, .35), spread=.9); p.va(2, SAW, .3, octave=-1)
    p.flt(1, p.pick(LADDER, SVF, LP24), shade(p, p.e(1800, 5000)), p.u(.1, .4), key=.4); p.env(1, p.e(.01, .2), 2, .8, p.e(.3, 1.2)); p.env(3, p.e(.6, 3), 3, .3, 1)
    p.mod("env3", "o1pos", p.u(.5, .95)); p.lfo(1, 1, sync=p.pick(3, 5, 8), retrigger=0); p.mod("lfo1", "o1pos", p.u(.08, .25)); p.fx("chorus", .3); space(p, "reverb", p.u(.2, .32)); hands(p)
def digi_warp(p):
    p.wt(1, p.pick("Basic Shapes", "FM Two", "Vowels", "Drawbars"), .65, p.u(.2, .8), wt_warp=p.pick(1, 2), wt_warp_amount=p.u(.1, .5), unison=2, detune=.12); p.wt(2, p.pick("Digital Steps", "Spectral Noise", "FM Metal"), .3, p.u(0, 1), octave=p.pick(-1, 1), wt_frames=p.pick(0, 1))
    p.flt(1, p.pick(LP12, SEM, NOTCH), shade(p, p.e(2000, 6000)), p.u(.1, .4), key=.5); p.env(1, p.e(.003, .05), 1.2, .7, p.e(.2, .6)); p.lfo(1, p.pick(SINE, SAW, 7), p.e(.2, 4)); p.mod("lfo1", "o1warp", p.u(.15, .45)); p.mod("wheel", "o1warp", .5)
    if p.r.random() < .5: p.fx("crusher", p.u(.2, .5), c1=p.pick(6, 8, 10), c2=p.e(8000, 24000))
    p.fx("delay", .22, c6=p.pick(0, 5, 6)); space(p, "room", .2); hands(p)
def digi_step(p):
    p.wt(1, p.pick("Digital Steps", "FM Metal", "Comb", "Spectral Noise"), .65, .5, wt_frames=1, unison=2); p.va(2, PULSE, .35, octave=-1, width=.3)
    p.flt(1, p.pick(LP24, SVF, BP12), shade(p, p.e(1500, 4500)), p.u(.2, .5)); p.env(1, .004, 1, .8, .3); p.lfo(1, 4, sync=p.pick(11, 14, 10)); p.mod("lfo1", "o1pos", p.u(.4, .9)); p.lfo(2, 1, .13, retrigger=0); p.mod("lfo2", "f1cut", p.u(.1, .3))
    p.fx("pingpong", .25, c6=p.pick(3, 5)); space(p, "plate", .2); hands(p)
DIGITAL = [("Pixel Garden", digi_step, "moving bright"), ("Cold Boot", digi_keys, "keys cold"), ("Data Bells", digi_keys, "keys bells bright"), ("Vector Dawn", digi_sweep, "sweep wide"), ("Quartz Keys", digi_keys, "keys bright"),
 ("Binary Rain", digi_step, "moving"), ("Glass Circuit", digi_pluck, "pluck bright"), ("Aliased Memory", digi_warp, "lofi"), ("Neon Grid", digi_sweep, "sweep bright"), ("Sample Rate", digi_warp, "lofi dark"),
 ("Frame by Frame", digi_step, "moving"), ("Crystal Logic", digi_pluck, "pluck"), ("Ninety-Two", digi_keys, "keys warm"), ("Modem Lullaby", digi_warp, "strange"), ("Polygon", digi_pluck, "pluck dark"),
 ("Clear Signal", digi_keys, "keys"), ("Folded Paper", digi_warp, "moving"), ("Night Terminal", digi_sweep, "dark sweep"), ("Prism Pluck", digi_pluck, "pluck bright"), ("Satellite Keys", digi_keys, "keys wide"),
 ("Shift Register", digi_step, "moving dark"), ("Liquid Crystal", digi_sweep, "sweep"), ("Tin Robot", digi_warp, "strange vocal"), ("Parallel Port", digi_pluck, "pluck"), ("Blue Laser", digi_sweep, "bright"),
 ("Lattice", digi_step, "bright moving"), ("Carbon Copy", digi_keys, "keys dark"), ("Wire Frame", digi_pluck, "pluck cold"), ("Zero Crossing", digi_warp, "sharp bright"), ("Phase Garden", digi_sweep, "soft"),
 ("Ghost Packet", digi_step, "strange"), ("Mirror Tables", digi_sweep, "wide"), ("Bitwise", digi_warp, "lofi bright"), ("Chrome Marimba", digi_pluck, "pluck mallet"), ("Orbit Keys", digi_keys, "keys soft"),
 ("Interference", digi_warp, "dark moving"), ("Fast Fourier", digi_step, "sharp"), ("Plastic Organ", digi_keys, "organ"), ("Slow Scan", digi_sweep, "slow dark"), ("Hyper Pluck", digi_pluck, "pluck wide")]

# --- granular ------------------------------------------------------------------
def grain_cloud(p, sample):
    p.gr(1, sample, .75, position=p.u(0, 1), speed=p.u(.05, .8), size=p.u(.08, .3), density=p.u(18, 50), pos_random=p.u(.1, .5), pitch_random=p.u(0, .02), scatter=p.u(.5, 1), spread=.95)
    if p.r.random() < .5: p.gr(2, sample, .35, octave=1, position=p.u(0, 1), speed=p.u(.05, .4), size=.12, density=20, pos_random=.4, scatter=1, spread=1)
    p.flt(1, p.pick(LP12, SVF, LP24), shade(p, p.e(2500, 8000)), .1, key=.3); p.env(1, p.e(.1, 1.2), 3, .85, p.e(1, 4)); p.lfo(1, 7, p.e(.05, .3), retrigger=0); p.mod("lfo1", "o1gpos", p.u(.1, .4)); p.mod("wheel", "o1gsize", -.4)
    p.fx("grains", p.u(.15, .35), c4=p.pick(12, 7, 0)); space(p, p.pick("hall", "shimmer", "warp"), p.u(.3, .5)); hands(p)
def grain_frozen(p, sample):
    p.gr(1, sample, .75, position=p.u(.05, .95), freeze=1, size=p.u(.12, .45), density=p.u(15, 40), pos_random=p.u(.01, .06), scatter=.8, spread=.9); p.va(2, SINE, .35, octave=-1)
    p.flt(1, p.pick(LP24, LADDER), shade(p, p.e(1200, 4000)), p.u(.1, .3), key=.3); p.env(1, p.e(.3, 1.5), 3, .9, p.e(1.5, 4)); p.lfo(1, SINE, p.e(.03, .15), retrigger=0); p.mod("lfo1", "o1gpos", p.u(.03, .15)); p.mod("random", "o1gpos", .1); p.fx("chorus", .3); space(p, "hall", p.u(.35, .5), c2=p.e(5, 12)); hands(p)
def grain_rhythm(p, sample):
    p.gr(1, sample, .8, position=p.u(0, .9), sync=p.pick(2, 4, 6, 3), size=p.u(.05, .15), pos_random=p.u(.2, .9), scatter=0, window=p.pick(1, 3), shape=.3, spread=.8); p.flt(1, p.pick(BP12, LP24, SEM), shade(p, p.e(1200, 4000)), p.u(.2, .5)); p.env(1, .005, 1, 1, .4)
    p.lfo(1, 4, sync=p.pick(11, 14)); p.mod("lfo1", "f1cut", p.u(.15, .4)); p.mod("lfo1", "o1gpitch", p.pick(0, .25)); p.fx("pingpong", .3, c6=p.pick(3, 5, 6)); space(p, "plate", .22); hands(p)
def grain_swell(p, sample):
    p.gr(1, sample, .7, position=0, speed=p.u(.5, 1.5), reverse=p.pick(0, 1), size=p.u(.1, .25), density=p.u(20, 45), pos_random=.05, scatter=.5, spread=.7); p.gr(2, p.pick("Wind", "Glass cloud", "Swarm"), .3, position=p.u(0, 1), speed=.2, size=.3, density=15, pos_random=.3, scatter=1, spread=1)
    p.flt(1, LP12, shade(p, p.e(900, 2500)), .15, env=p.u(.2, .4), src=2); p.env(3, p.e(1, 4), 3, .4, 2); p.env(1, p.e(.8, 3), 3, .9, p.e(1.5, 4)); p.mod("env3", "o1gsize", .3); p.fx("tape", .25, c6=p.pick(0, 3)); space(p, "warp", p.u(.3, .45)); hands(p)
def grain_play(p, sample):
    p.gr(1, sample, .85, mode=1, position=p.u(0, .2)); p.gr(2, sample, .35, octave=p.pick(-1, 1), position=p.u(0, 1), size=.2, density=25, pos_random=.2, scatter=.8, spread=1)
    p.flt(1, LP12, shade(p, p.e(3000, 9000)), .1); p.env(1, .003, 2, .8, p.e(.4, 1.2)); p.fx("delay", .22, c6=p.pick(0, 6)); space(p, "reverb", .28); hands(p)
GRAINS = [("Shattered Window", grain_cloud, "Glass cloud", "bright cloud"), ("Ghost Choir", grain_frozen, "Choir", "vocal frozen"), ("Rain on Tin", grain_cloud, "Metal rain", "metal"), ("Bowed Horizon", grain_frozen, "Bowed strings", "strings"), ("Desert Wind", grain_cloud, "Wind", "airy dark"),
 ("Dusty Organ", grain_play, "Organ dust", "organ warm"), ("Thumb Loops", grain_rhythm, "Kalimba phrase", "rhythm"), ("Bells Underwater", grain_swell, "Bell field", "bells dark"), ("Beehive", grain_cloud, "Swarm", "strange moving"), ("Whisper Walk", grain_swell, "Vowels", "vocal"),
 ("Broken Conveyor", grain_rhythm, "Machine", "rhythm noisy"), ("Magma", grain_frozen, "Deep drone", "dark drone"), ("Ice Needles", grain_rhythm, "Glass cloud", "bright rhythm"), ("Angel Dust", grain_cloud, "Choir", "vocal bright"), ("Slow Strings", grain_swell, "Bowed strings", "strings soft"),
 ("Falling Coins", grain_cloud, "Metal rain", "bright metal"), ("Mountain Pass", grain_swell, "Wind", "airy large"), ("Chapel Ruins", grain_frozen, "Organ dust", "organ dark"), ("Kalimba Mist", grain_cloud, "Kalimba phrase", "soft"), ("Frozen Bell", grain_frozen, "Bell field", "bells cold"),
 ("Insect Night", grain_rhythm, "Swarm", "strange"), ("Five Vowels", grain_play, "Vowels", "vocal"), ("Assembly Line", grain_cloud, "Machine", "noisy metal"), ("Tectonic", grain_swell, "Deep drone", "dark large"), ("Glass Harp", grain_frozen, "Glass cloud", "soft bright"),
 ("Stuttering Saints", grain_rhythm, "Choir", "vocal rhythm"), ("Silk Threads", grain_cloud, "Bowed strings", "strings bright"), ("Tin Roof Dream", grain_frozen, "Metal rain", "metal soft"), ("Breathing Room", grain_frozen, "Wind", "airy soft"), ("Fairground", grain_cloud, "Organ dust", "organ strange"),
 ("Music Box Memory", grain_play, "Kalimba phrase", "pluck"), ("Bell Tower Fog", grain_cloud, "Bell field", "bells large"), ("Glass Insects", grain_swell, "Swarm", "bright strange"), ("Speaking Clock", grain_rhythm, "Vowels", "vocal rhythm"), ("Factory Sleep", grain_frozen, "Machine", "dark"),
 ("Sub Continent", grain_cloud, "Deep drone", "dark bass"), ("Sugar Crystals", grain_play, "Glass cloud", "bright"), ("Reversed Hymn", grain_swell, "Choir", "vocal reverse"), ("Cello Shadows", grain_rhythm, "Bowed strings", "strings dark"), ("Meteor Shower", grain_swell, "Metal rain", "metal large")]

# --- FM ------------------------------------------------------------------------
def fm_ep(p):
    r = p.pick(1, 14, 7, 11)
    p.fm(1, .75, 3, dict(fm_spread=p.u(.1, .4), fm_depth=p.u(.5, .85)), ratio=[1, 1, 1, r, .5 if has(p, "dark") else 2, 1], decay=[2.5, 1.2, 1.6, .25, 1.4, .6], sustain=[.15, .05, 0, 0, .1, 0], release=[.35] * 6, velocity=[0, .6, 0, .8, 0, .5], fine=[0, 2, -3, 0, 3, -1])
    p.flt(1, LP12, shade(p, 7000), .05, key=.5); p.env(1, .002, p.e(2, 5), .1, p.e(.3, .6)); p.mod("vel", "o1fmdepth", p.u(.1, .25)); p.fx(p.pick("chorus", "phaser"), p.u(.25, .45)); space(p, "plate", p.u(.12, .22)); hands(p)
def fm_bell(p):
    a, b = p.pick((3.5, 1.41), (2.76, 5.4), (1.4, 3.5), (3.01, 7.2), (4.2, 2.4))
    p.fm(1, .65, 4, dict(fm_spread=.6, fm_depth=p.u(.5, .9)), ratio=[1, a, 1, 2, b, 1], decay=[p.e(2, 6), p.e(.8, 3), 1.5, p.e(1.5, 5), p.e(.4, 2), 1], sustain=[0] * 6, release=[2] * 6, velocity=[0, .4, .3, 0, .6, .4], fine=[0, 3, 0, -4, 5, 0])
    p.flt(1, OFF, 8000); p.env(1, .001, p.e(4, 9), 0, p.e(1.5, 4)); p.fx("delay", .18, c6=p.pick(0, 5)); space(p, p.pick("hall", "shimmer", "plate"), p.u(.25, .42)); hands(p, "o1fmdepth", .15)
def fm_brass(p):
    p.fm(1, .7, 4, dict(fm_spread=.4, fm_depth=p.u(.6, 1)), ratio=[1, 1, p.pick(1, 2), 1, 1, 1], attack=[.02, .06, .08, .03, .09, .1], decay=[1, .8, .6, 1, .9, .5], sustain=[.9, .7, .5, .9, .6, .4], release=[.2] * 6, fine=[-4, 0, 0, 4, 1, 0], links=[(6, 6, p.u(.2, .5))])
    p.va(2, SAW, .25, unison=3, detune=.15); p.flt(1, LP24, shade(p, p.e(1500, 3500)), .1, env=.2, key=.4); p.env(2, .06, .7, .5, .3); p.env(1, .015, 1, .85, .25); p.fx("saturation", .7, c1=6); space(p, "room", .2); hands(p)
def fm_glass(p):
    p.fm(1, .6, 5, dict(fm_spread=.9, fm_depth=p.u(.4, .8)), ratio=[1, 2, p.pick(3, 4), p.pick(5, 7, 9), 1, 1], wave=[0, 0, 0, p.pick(0, 4, 5), 0, 0], attack=[.01, .05, .1, .2, .1, .1], decay=[3, 3, 2, p.e(.6, 3), 1, 1], sustain=[.6, .5, .3, .1, 0, 0], release=[1.2] * 6)
    p.lfo(1, 7, p.e(.2, 1.5), retrigger=0); p.mod("lfo1", "o1op4", -.4); p.flt(1, HP12, p.e(120, 350), .05); p.env(1, p.e(.005, .3), 3, .7, p.e(.8, 2.5)); p.fx("chorus", .3); space(p, "plate", p.u(.25, .4)); hands(p, "o1fmdepth", .2)
def fm_harsh(p):
    p.fm(1, .6, p.pick(2, 9, 6), dict(fm_feedback=p.u(.8, 1.6), fm_depth=p.u(.6, 1.1)), ratio=[1, p.pick(1, 2), p.pick(.5, 3), p.pick(1.5, 5), p.pick(2, 7), p.pick(1, 4)], sustain=[1, .8, .7, .6, .5, .5], attack=[.005, .01, .05, .2, .01, .3], decay=[1, 1.5, 2, 1, .5, 2])
    p.flt(1, p.pick(LADDER, DIODE, SEM), shade(p, p.e(1200, 4500)), p.u(.2, .5), drive=p.u(.1, .4), env=.15); p.env(1, .004, 1.5, .8, p.e(.15, .5)); p.lfo(1, p.pick(1, 2, 4), sync=p.pick(8, 11, 14)); p.mod("lfo1", "o1fmdepth", p.u(.1, .4)); p.mod("wheel", "o1fmfeed", .5)
    p.fx("distortion", p.u(.2, .5), c1=p.u(8, 20)); space(p, "room", .2); hands(p)
def fm_ring(p):
    p.fm(1, .6, 8, dict(fm_spread=.7, fm_depth=1), ratio=[1, p.pick(1.41, 2.5, .73), 2, p.pick(3.3, 5.1), .5, p.pick(1.01, .99)], decay=[2, 1.5, 1.4, .8, 3, 3], sustain=[.4, .3, .2, .1, .6, .6], attack=[.003] * 6, links=[(6, 1, p.u(.1, .3))])
    p.flt(1, LP12, shade(p, p.e(3000, 7000)), .1); p.env(1, .003, 2.5, .4, 1); p.mod("env2", "o1fmdepth", -.3); p.fx("tape", .25, c6=p.pick(0, 6)); space(p, "warp", .3); hands(p)
FMS = [("Tine Piano", fm_ep, "keys warm"), ("Night Rhodes", fm_ep, "keys dark"), ("Milk Bottle", fm_ep, "keys soft"), ("Suitcase", fm_ep, "keys"), ("Studio Tines", fm_ep, "keys bright"), ("Velvet Hammer", fm_ep, "keys dark soft"),
 ("Temple Bell", fm_bell, "bells large"), ("Tubular Dawn", fm_bell, "bells bright"), ("Frozen Chimes", fm_bell, "bells cold"), ("Clock Shop", fm_bell, "bells"), ("Iron Gate", fm_bell, "bells dark"), ("Alpine Bells", fm_bell, "bells bright large"), ("Singing Bowl", fm_bell, "bells soft"),
 ("Six Trumpets", fm_brass, "brass bright"), ("Digital Horns", fm_brass, "brass"), ("Dark Fanfare", fm_brass, "brass dark"), ("Soft Section", fm_brass, "brass soft"), ("Regal", fm_brass, "brass large"),
 ("Glass Flute", fm_glass, "airy"), ("Spun Sugar", fm_glass, "bright soft"), ("Water Organ", fm_glass, "organ moving"), ("Ice Palace", fm_glass, "cold large"), ("Moon Tides", fm_glass, "soft moving"), ("Hologram", fm_glass, "bright strange"),
 ("Matrix Growl", fm_harsh, "harsh dark"), ("Operator Error", fm_harsh, "harsh strange"), ("Angry Wasp", fm_harsh, "harsh bright"), ("Loop Logic", fm_harsh, "harsh moving"), ("Red Alert", fm_harsh, "harsh"), ("Feedback Saint", fm_harsh, "harsh wide"),
 ("Gamelan Machine", fm_ring, "metal bells"), ("Tin Temple", fm_ring, "metal"), ("Alien Harp", fm_ring, "strange"), ("Prepared Piano", fm_ring, "keys strange"), ("Cracked Mirror", fm_ring, "metal bright")]

# --- resonator -----------------------------------------------------------------
def rs_string(p):
    p.rs(1, "string", p.pick("pluck", "strike"), .8, excitation=p.u(.6, .85), hardness=p.u(.3, .85), position=p.u(.1, .4), decay=p.e(1.5, 8), damping=p.u(.15, .5), material=p.u(.4, .9), density=p.u(.5, .9), spread=.4)
    if p.r.random() < .6: p.rs(2, "string", "pluck", .4, fine=p.u(3, 9), octave=p.pick(0, 1), hardness=.5, position=.2, decay=p.e(1, 5), damping=.3, density=.6, spread=.8)
    p.flt(1, LP12, shade(p, 9000), .05); p.env(1, .001, 8, 1, p.e(.2, 1)); space(p, p.pick("room", "plate", "reverb"), p.u(.15, .3)); hands(p, "o1hard", .25)
def rs_bell(p):
    p.rs(1, p.pick("bell", "plate"), p.pick("mallet", "strike"), .75, excitation=p.u(.6, .85), hardness=p.u(.3, .8), position=p.u(.1, .5), decay=p.e(4, 14), damping=p.u(.05, .35), material=p.u(.6, 1), density=p.u(.4, .9), spread=.7); p.rs(2, "bell", "mallet", .3, octave=p.pick(-1, 1), decay=p.e(3, 9), hardness=.4, damping=.2, material=.8, density=.4, spread=1)
    p.flt(1, OFF, 9000); p.env(1, .001, 10, 1, p.e(2, 6)); space(p, p.pick("hall", "shimmer"), p.u(.25, .4)); hands(p, "o1hard", .25)
def rs_mallet(p):
    p.rs(1, "bar", "mallet", .85, excitation=p.u(.7, .9), hardness=p.u(.2, .7), position=p.u(.2, .5), decay=p.e(.4, 2.5), damping=p.u(.3, .7), material=p.u(.2, .6), density=p.u(.3, .7), spread=.4); p.rs(2, "membrane", "mallet", .3, octave=-1, decay=.3, hardness=.2, damping=.6, density=.4)
    p.flt(1, LP12, shade(p, 8000), .05); p.env(1, .001, 4, 1, p.e(.3, .9)); p.fx("delay", p.u(.08, .2), c6=p.pick(0, 6, 5)); space(p, "room", p.u(.15, .28)); hands(p, "o1hard", .3)
def rs_bow(p):
    p.rs(1, p.pick("string", "plate", "bar"), "bow", .7, excitation=p.u(.5, .8), hardness=p.u(.2, .6), position=p.u(.1, .3), decay=p.e(1, 6), damping=p.u(.2, .5), material=p.u(.4, .9), density=.7, spread=.6); p.rs(2, "string", "bow", .4, fine=6, octave=p.pick(0, -1), excitation=.6, hardness=.3, decay=2, damping=.4, density=.6, spread=.8)
    p.flt(1, LP12, shade(p, p.e(2500, 6000)), .1, key=.4); p.env(1, p.e(.08, .8), 2, .9, p.e(.4, 1.5)); p.lfo(1, SINE, p.u(4.5, 5.5), delay=.4, fade=.6); p.mod("lfo1", "pitch", .06); p.mod("press", "o1excite", .4); p.fx("chorus", .2); space(p, "hall", p.u(.25, .4)); hands(p, "o1hard", .2)
def rs_drum(p):
    p.rs(1, "membrane", p.pick("strike", "mallet"), .9, excitation=p.u(.75, .95), hardness=p.u(.3, .9), position=p.u(.1, .5), decay=p.e(.3, 2.5), damping=p.u(.2, .6), material=p.u(.2, .7), density=p.u(.5, 1), spread=.5); p.va(2, SINE, .4, octave=-1)
    p.env(3, .001, .08, 0, .05); p.mod("env3", "pitch", p.u(.2, .45)); p.flt(1, LP24, shade(p, p.e(3000, 9000)), .1); p.env(1, .001, p.e(.8, 3), 0, .6); p.fx("compressor", 1); space(p, p.pick("room", "plate"), p.u(.15, .3)); hands(p, "o1hard", .4)
def rs_feed(p):
    p.va(1, SAW, 0, noise=.6); p.rs(2, p.pick("modal", "plate", "string"), "input", .8, resonance=1, decay=p.e(.6, 5), damping=p.u(.1, .4), material=p.u(.5, 1), inharmonicity=p.u(0, .3), density=p.u(.4, .9), spread=.9, feedback=p.u(0, .3)); p.link("12", "feed", p.u(.4, .8))
    p.lfo(1, 7, p.e(.2, 2), retrigger=0); p.mod("lfo1", "o2mat", .3); p.flt(1, SVF, shade(p, p.e(3000, 9000)), .1); p.env(1, p.e(.05, 1), 2, .9, p.e(.5, 2)); p.fx("chorus", .25); space(p, "hall", .32); hands(p, "o2damp", -.3)
RESONATORS = [("Nylon Morning", rs_string, "strings pluck warm"), ("Steel Wire", rs_string, "strings pluck bright"), ("Old Harpsichord", rs_string, "keys pluck"), ("Bass Strings", rs_string, "strings dark"), ("Koto Garden", rs_string, "strings pluck"), ("Wire Harp", rs_string, "strings large"),
 ("Bronze Bell", rs_bell, "bells"), ("Church Tower", rs_bell, "bells large dark"), ("Glass Bells", rs_bell, "bells bright"), ("Ship's Bell", rs_bell, "bells metal"), ("Hand Bells", rs_bell, "bells soft"),
 ("Rosewood Marimba", rs_mallet, "mallet warm"), ("Vibes at Two", rs_mallet, "mallet soft"), ("Toy Glockenspiel", rs_mallet, "mallet bright"), ("Log Drum", rs_mallet, "mallet dark"), ("Balafon", rs_mallet, "mallet"),
 ("Bowed Plate", rs_bow, "bowed metal"), ("Glass Violin", rs_bow, "bowed bright"), ("Rusty Cello", rs_bow, "bowed dark"), ("Saw Player", rs_bow, "bowed strange"), ("Hurdy Gurdy", rs_bow, "bowed"),
 ("Frame Drum", rs_drum, "drums"), ("Sky Toms", rs_drum, "drums large"), ("Tabla Circuit", rs_drum, "drums bright"), ("Giant Taiko", rs_drum, "drums dark large"),
 ("Breath in Bronze", rs_feed, "airy metal"), ("Pipe Dream", rs_feed, "airy soft"), ("Wind Harp", rs_feed, "airy strings"), ("Boiler Room", rs_feed, "dark metal"), ("Crystal Cave", rs_feed, "bright large")]

# --- analog --------------------------------------------------------------------
def va_poly(p):
    p.va(1, SAW, .6, unison=p.pick(1, 2, 3), detune=p.u(.08, .2), drift=.2); p.va(2, p.pick(SAW, PULSE), .5, fine=p.u(4, 10), octave=p.pick(0, 0, -1), width=p.u(.25, .5)); p.va(3, PULSE, p.pick(0, .3), octave=-1, width=.5)
    p.flt(1, p.pick(LADDER, LP24, SEM), shade(p, p.e(900, 3000)), p.u(.1, .4), env=p.u(.15, .4), key=.4); p.env(1, p.e(.003, .03), 1.2, .7, p.e(.2, .7)); p.env(2, .005, p.e(.3, 1.2), .25, .4); p.fx("chorus", p.u(.3, .55), c1=p.u(.4, 1)); space(p, "plate", p.u(.1, .22)); hands(p)
def va_brass(p):
    p.va(1, SAW, .65, unison=3, detune=p.u(.1, .2), spread=.6); p.va(2, SAW, .55, fine=p.u(-9, -4), octave=p.pick(0, -1)); p.flt(1, p.pick(LADDER, LP24), shade(p, p.e(500, 1000)), p.u(.05, .25), env=p.u(.3, .5), key=.4)
    p.env(1, p.e(.01, .06), 1, .85, .25); p.env(2, p.e(.03, .12), .8, .5, .3); p.mod("env2", "pitch", -.05); p.fx("saturation", .6, c1=6); space(p, "hall", p.u(.15, .28)); hands(p)
def va_strings(p):
    p.va(1, SAW, .55, unison=6, detune=p.u(.2, .35), spread=1); p.va(2, SAW, .45, unison=4, detune=.25, octave=1, spread=1); p.va(3, PULSE, .3, unison=2, width=.3); p.lfo(1, SINE, p.u(.4, 1), retrigger=0); p.mod("lfo1", "o3width", .4)
    p.flt(1, LP12, shade(p, p.e(2500, 6000)), .05, key=.3); p.flt(2, HP12, p.e(120, 300), .05); p.env(1, p.e(.08, .5), 1.5, .85, p.e(.4, 1.4)); p.fx("chorus", .6, c1=.7, c2=.6); space(p, "hall", p.u(.2, .32)); hands(p)
def va_pluck(p):
    p.va(1, p.pick(SAW, PULSE), .7, width=.3, unison=p.pick(1, 2)); p.va(2, SAW, .4, octave=p.pick(-1, 1), fine=6); p.flt(1, p.pick(LADDER, DIODE, LP24), shade(p, p.e(250, 800)), p.u(.2, .6), env=p.u(.35, .55), key=.5)
    p.env(1, .001, p.e(.25, .9), 0, p.e(.15, .4)); p.env(2, .001, p.e(.1, .4), 0, .2); p.fx("tape", p.u(.15, .3), c6=p.pick(3, 5, 6)); space(p, "room", .15); hands(p)
def va_organ(p):
    p.va(1, SINE, .6); p.va(2, SINE, .45, octave=1); p.va(3, p.pick(SINE, TRI), .35, octave=p.pick(1, 0), semi=7);
    p.flt(1, LP12, shade(p, 6000), .05, drive=p.u(.1, .35)); p.env(1, .003, .5, 1, .06); p.lfo(1, SINE, p.u(5.5, 7)); p.mod("lfo1", "pan", p.u(.1, .3)); p.mod("lfo1", "pitch", .06); p.mod("wheel", "rate1", .3); p.fx("saturation", .7, c1=p.u(4, 12)); p.fx("chorus", .4, c1=6, c2=.25); space(p, "room", .2); hands(p)
def va_sync(p):
    p.va(1, SAW, .1); p.va(2, SAW, .7, semi=p.pick(3, 5, 7)); p.link("12", "sync", 1); p.env(3, .003, p.e(.3, 1.8), .1, .4); p.mod("env3", "o2pitch", p.u(.4, .8)); p.flt(1, LP24, shade(p, p.e(2500, 6000)), .15, key=.4); p.env(1, .003, 1.5, .7, .3); p.mod("wheel", "o2pitch", .5); p.fx("flanger", .25); space(p, "plate", .18); hands(p)
ANALOG = [("Classic Poly", va_poly, "warm"), ("Eighty-Four", va_poly, "bright"), ("Worn Leather", va_poly, "warm dark"), ("Studio B", va_poly, "keys"), ("Sunday Chords", va_poly, "soft warm"), ("Chrome Poly", va_poly, "bright wide"), ("Midnight Blue", va_poly, "dark"), ("Hot Circuit", va_poly, "bright warm"),
 ("Big Brass", va_brass, "brass bright"), ("Soft Brass", va_brass, "brass soft"), ("Stadium Horns", va_brass, "brass large"), ("Muted Section", va_brass, "brass dark"), ("Jump Start", va_brass, "brass sharp"), ("Golden Fanfare", va_brass, "brass wide"),
 ("String Machine", va_strings, "strings"), ("Solina Sunset", va_strings, "strings warm"), ("Silver Strings", va_strings, "strings bright"), ("Velvet Strings", va_strings, "strings dark"), ("Ensemble", va_strings, "strings wide"), ("Paris Seventy", va_strings, "strings soft"),
 ("Rubber Pluck", va_pluck, "pluck"), ("Mint", va_pluck, "pluck bright"), ("Dry Clay", va_pluck, "pluck dark"), ("Bouncing Ball", va_pluck, "pluck sharp"), ("Short Story", va_pluck, "pluck soft"), ("Resin", va_pluck, "pluck warm"), ("Pinball", va_pluck, "pluck bright sharp"),
 ("Corner Church", va_organ, "organ"), ("Smoky Organ", va_organ, "organ dark"), ("Roller Rink", va_organ, "organ bright"), ("Green Draw", va_organ, "organ warm"),
 ("Sync City", va_sync, "sync bright"), ("Hard Candy", va_sync, "sync"), ("Tearing Paper", va_sync, "sync sharp"), ("Slow Tear", va_sync, "sync dark")]

# --- bass and leads ------------------------------------------------------------
def bass_sub(p):
    p.va(1, p.pick(SINE, TRI), .85, octave=-1, shaper=p.pick(0, 2), drive=p.u(.1, .4)); p.va(2, p.pick(SAW, PULSE), p.u(.15, .4), octave=-1, width=.4); p.flt(1, LADDER, shade(p, p.e(250, 900)), p.u(.05, .25), env=p.u(.1, .3), key=.4); p.env(1, .003, p.e(.5, 2), p.u(.5, .9), .12); p.env(2, .001, .25, .1, .1); p.fx("saturation", .8, c1=p.u(4, 12)); p.fx("compressor", 1, c1=-18); hands(p)
def bass_acid(p):
    p.va(1, p.pick(SAW, PULSE), .85, octave=-1, width=.5); p.flt(1, DIODE, shade(p, p.e(220, 500)), p.u(.6, .85), env=p.u(.3, .5), drive=p.u(.1, .4)); p.env(1, .002, 1, .6, .08); p.env(2, .001, p.e(.12, .35), 0, .1); p.fx("distortion", p.u(.25, .6), c1=p.u(8, 18)); p.fx("tape", .15, c6=5); hands(p, "f1cut", .35)
def bass_growl(p):
    p.wt(1, p.pick("Vowels", "Sync Sweep", "FM Two", "Folded Sine"), .7, .3, octave=-1, unison=2, detune=.1); p.va(2, SINE, .6, octave=-2, output=1); p.flt(1, p.pick(FORMANT, SVF, LP24), shade(p, p.e(500, 1500)), p.u(.3, .6), drive=p.u(.2, .6)); p.env(1, .003, 1, .9, .12)
    p.lfo(1, p.pick(SINE, 2, 1), sync=p.pick(8, 11, 12, 14)); p.mod("lfo1", "o1pos", p.u(.3, .6)); p.mod("lfo1", "f1cut", p.u(.2, .45)); p.mod("wheel", "rate1", .4); p.fx("distortion", .4, c1=p.u(10, 22)); p.fx("compressor", 1, c1=-22, c2=4); hands(p)
def bass_fm(p):
    p.fm(1, .8, 1, dict(octave=-1, fm_depth=p.u(.5, 1)), ratio=[1, p.pick(1, 2, 3), p.pick(1, 5), 1, 1, 1], decay=[1.5, p.e(.12, .5), p.e(.05, .2), 1, 1, 1], sustain=[.7, .2, 0, 0, 0, 0], release=[.12] * 6, velocity=[0, .5, .7, 0, 0, 0]); p.va(2, SINE, .4, octave=-2); p.flt(1, LP24, shade(p, p.e(1200, 4000)), .1); p.env(1, .001, 1.5, .7, .1); p.fx("saturation", .6); hands(p, "o1fmdepth", .2)
def lead_mono(p):
    p.va(1, SAW, .65, unison=p.pick(2, 3, 5), detune=p.u(.1, .3)); p.va(2, p.pick(PULSE, SAW), .5, fine=8, octave=p.pick(0, 1), width=.35); p.flt(1, p.pick(LADDER, SEM), shade(p, p.e(1800, 5000)), p.u(.1, .4), env=.15, key=.5, drive=p.u(0, .3)); p.env(1, .004, 1, .85, p.e(.15, .4)); p.lfo(1, SINE, p.u(5, 6), delay=.25, fade=.5); p.mod("lfo1", "pitch", .07)
    p.fx("tape", p.u(.18, .3), c6=p.pick(3, 5, 6)); space(p, "plate", p.u(.15, .28)); hands(p)
def lead_soft(p):
    p.va(1, p.pick(SINE, TRI), .75, noise=p.u(0, .04)); p.wt(2, p.pick("Drawbars", "Harmonic Sweep"), .3, p.u(.1, .4), octave=p.pick(0, 1)); p.flt(1, LP12, shade(p, p.e(2000, 5000)), .1, key=.6); p.env(1, p.e(.01, .08), 1, .85, .3); p.lfo(1, SINE, p.u(4.6, 5.6), delay=.3, fade=.7); p.mod("lfo1", "pitch", .07); p.mod("press", "f1cut", .3); p.fx("delay", .25, c6=p.pick(0, 5, 6)); space(p, "hall", p.u(.2, .32)); hands(p)
BASSES = [("Foundation", bass_sub, "bass sub"), ("Round Bottom", bass_sub, "bass warm"), ("Basement", bass_sub, "bass dark"), ("Thick Rope", bass_sub, "bass bright"), ("Silver Acid", bass_acid, "bass acid bright"), ("Black Acid", bass_acid, "bass acid dark"), ("Squelch Box", bass_acid, "bass acid"),
 ("Talking Bass", bass_growl, "bass vocal"), ("Grizzly", bass_growl, "bass dark harsh"), ("Wobble Theory", bass_growl, "bass moving"), ("Snake Oil", bass_growl, "bass bright"), ("Slap Matrix", bass_fm, "bass sharp"), ("Solid State", bass_fm, "bass"), ("Rubber Band", bass_fm, "bass warm"), ("Lately", bass_fm, "bass bright"),
 ("Solo Flight", lead_mono, "lead"), ("Laser Lead", lead_mono, "lead bright"), ("Fat Controller", lead_mono, "lead warm"), ("Skyline", lead_mono, "lead wide"), ("Burning Wire", lead_mono, "lead sharp bright"), ("Smoke Lead", lead_mono, "lead dark"),
 ("Whistle Past", lead_soft, "lead soft"), ("Paper Flute", lead_soft, "lead airy"), ("Theremin Ghost", lead_soft, "lead strange"), ("Blue Note", lead_soft, "lead warm")]

# --- cinematic -----------------------------------------------------------------
def cine_drone(p):
    p.gr(1, p.pick("Deep drone", "Wind", "Bowed strings"), .65, octave=p.pick(-1, 0), position=p.u(0, 1), speed=p.u(.03, .2), size=.4, density=15, pos_random=.2, scatter=.8, spread=1); p.va(2, SAW, .4, octave=-2, unison=6, detune=p.u(.15, .4), spread=1); p.wt(3, p.pick("Spectral Noise", "FM Metal"), .25, .3, unison=3, detune=.3, spread=1)
    p.flt(1, p.pick(LADDER, LP24), shade(p, p.e(350, 1100)), p.u(.15, .4), drive=.2); p.env(1, p.e(1.5, 5), 4, .95, p.e(3, 7)); p.lfo(1, 7, p.e(.03, .12), retrigger=0); p.mod("lfo1", "f1cut", p.u(.15, .35)); p.lfo(2, 7, .07, retrigger=0); p.mod("lfo2", "o3pos", .5); p.fx("shifter", .15, c1=p.pick(-3, 2, 5)); space(p, "warp", p.u(.35, .5), c2=p.e(8, 20)); hands(p)
def cine_hit(p):
    p.rs(1, p.pick("plate", "membrane", "bell"), "strike", .85, octave=-1, excitation=.9, hardness=p.u(.5, 1), decay=p.e(3, 12), damping=p.u(.1, .4), density=1, spread=1, inharmonicity=p.u(0, .4)); p.va(2, SINE, .7, octave=-2, noise=p.u(.05, .3), output=1); p.env(3, .001, p.e(.2, 1), 0, .3); p.mod("env3", "o2pitch", p.u(.3, .7)); p.wt(3, "FM Metal", .3, p.u(0, 1), octave=-1)
    p.flt(1, LP12, shade(p, p.e(2000, 7000)), .1); p.env(1, .001, p.e(3, 8), 0, p.e(2, 5)); p.fx("distortion", .35, c1=12); p.fx("compressor", 1, c1=-24, c2=5); space(p, "warp", p.u(.35, .5), c2=p.e(5, 14)); hands(p)
def cine_rise(p):
    p.wt(1, p.pick("Sync Sweep", "Spectral Noise", "Harmonic Sweep"), .6, 0, unison=6, detune=.4, spread=1); p.va(2, SAW, .4, unison=5, detune=.5, noise=.3, spread=1); p.points(3, 1, None, (p.u(3, 8), 1, -.4), (.5, 1, 0), (.4, 0, 0)); p.mod("env3", "o1pos", .9); p.mod("env3", "pitch", p.pick(.5, .7, 1)); p.mod("env3", "f1cut", .7)
    p.flt(1, p.pick(BP12, SVF, LADDER), shade(p, p.e(300, 700)), .3); p.env(1, p.e(1, 4), 3, 1, .5); p.lfo(1, SINE, 3); p.mod("env3", "rate1", .8); p.mod("lfo1", "volume", -.25); p.fx("flanger", .3); space(p, "hall", .35, c2=7); hands(p)
def cine_tension(p):
    p.gr(1, p.pick("Swarm", "Bowed strings", "Metal rain", "Glass cloud"), .6, position=p.u(0, 1), speed=p.u(.1, 2), size=p.u(.03, .1), density=p.u(30, 70), pos_random=.6, pitch_random=p.u(.02, .15), scatter=1, spread=1); p.rs(2, "string", "bow", .45, excitation=.7, hardness=.7, semi=p.pick(1, 6), decay=2, damping=.3, density=.8, spread=.6)
    p.flt(1, p.pick(HP12, BP12, SVF), shade(p, p.e(600, 1800)), p.u(.2, .5)); p.env(1, p.e(.5, 3), 3, .9, p.e(1, 3)); p.lfo(1, p.pick(4, 6), p.u(3, 12)); p.mod("lfo1", "o1gpitch", p.u(.1, .3)); p.mod("lfo1", "pan", .4); p.mod("wheel", "o1gdens", .6); p.fx("ring", .2, c1=p.e(60, 900)); space(p, "warp", .4); hands(p)
def cine_broken(p):
    p.fm(1, .55, p.pick(8, 9, 6), dict(fm_feedback=1.5), ratio=[1, 1.41, 2.3, .37, 3.7, 5.2], sustain=[.8] * 6, decay=[2] * 6); p.wt(2, "Digital Steps", .35, p.u(0, 1), wt_frames=1); p.link("12", p.pick("ring", "pm", "cross"), p.u(.2, .6)); p.lfo(1, 6, p.u(1, 8)); p.mod("lfo1", "o1fmdepth", .5); p.mod("lfo1", "o2pos", .6); p.lfo(2, 4, sync=14); p.mod("lfo2", "f1cut", .4)
    p.flt(1, p.pick(COMB, NOTCH, SEM), shade(p, p.e(400, 2500)), p.u(.4, .75), morph=p.u(.2, .7)); p.env(1, .01, 2, .8, .8); p.fx("spectral", p.u(.4, .7), c1=p.u(.3, .8), c3=p.pick(-5, 0, 7)); p.fx("crusher", .3, c1=7); space(p, "warp", .35); hands(p)
def cine_dual(p):
    p.g(layer_mode=1, voices_a=8); cine_drone(p); p.lay(volume=-4); p.layer("b"); p.gr(1, p.pick("Bell field", "Choir", "Glass cloud"), .6, octave=1, position=p.u(0, 1), speed=.3, size=.2, density=20, pos_random=.3, scatter=1, spread=1); p.flt(1, HP12, 400, .1); p.env(1, 1.5, 3, .8, 4); p.lay(volume=-6); space(p, "shimmer", .5, c2=12); p.layer("a")
CINEMA = [("Event Horizon", cine_drone, "drone dark large"), ("Subterranean", cine_drone, "drone dark"), ("Cold Reactor", cine_drone, "drone metal"), ("The Deep", cine_drone, "drone large"), ("Waiting Room", cine_drone, "drone soft"), ("Black Water", cine_dual, "drone wide dark"), ("Elegy", cine_dual, "drone soft wide"), ("Lost Colony", cine_dual, "drone cold"),
 ("Collapse", cine_hit, "impact dark"), ("Iron Curtain", cine_hit, "impact metal"), ("Trailer Door", cine_hit, "impact large"), ("Broken Gong", cine_hit, "impact metal bright"), ("Thunder Sheet", cine_hit, "impact noisy"), ("First Contact", cine_hit, "impact strange"),
 ("Countdown", cine_rise, "riser"), ("Launch Sequence", cine_rise, "riser bright"), ("Pressure Drop", cine_rise, "riser dark"), ("Vertigo", cine_rise, "riser strange"), ("Breaking Orbit", cine_rise, "riser wide"),
 ("Needle Rain", cine_tension, "tension bright"), ("Someone Is Here", cine_tension, "tension dark"), ("Nervous Strings", cine_tension, "tension strings"), ("Corridor", cine_tension, "tension cold"), ("Static Forest", cine_tension, "tension noisy"), ("Wrong Turn", cine_tension, "tension strange"),
 ("Damaged Tape", cine_broken, "broken lofi"), ("Alien Radio", cine_broken, "broken strange"), ("Machine Prayer", cine_broken, "broken vocal"), ("Ghost in the Grid", cine_broken, "broken dark"), ("Entropy", cine_broken, "broken moving")]

# --- rhythmic ------------------------------------------------------------------
SCALES = [[0, 3, 5, 7, 10], [0, 2, 3, 7, 8], [0, 2, 4, 7, 9], [0, 1, 5, 7, 8], [0, 2, 3, 5, 7, 9, 10]]
def line(p, n, density):
    scale, place, notes, on = p.pick(*SCALES), 0, [], ""
    for i in range(n):
        place = max(-3, min(7, place + p.pick(-2, -1, 0, 1, 2, 3 if i % 8 == 0 else 1)))
        notes.append(scale[place % len(scale)] + 12 * (place // len(scale)))
        on += "1" if i % 4 == 0 or p.r.random() < density else "0"
    return dict(on=on, note=notes, velocity=[round(p.u(.55, .95), 2) for _ in range(n)], gate=[round(p.u(.25, .8), 2) for _ in range(n)], accent=[1 if i % 4 == 0 and p.r.random() < .6 else 0 for i in range(n)],
                probability=[1 if i % 4 == 0 else p.pick(1, 1, .7) for i in range(n)], ratchet=[p.pick(1, 1, 1, 1, 1, 2, 3) if i % 8 == 7 else 1 for i in range(n)], glide=[p.pick(0, 0, 0, .4) for _ in range(n)],
                lane1=[round(p.u(-1, 1), 2) for _ in range(n)], lane2=[round(math.sin(2 * math.pi * i / n), 2) for i in range(n)])
def rhythm_seq(p):
    n = p.pick(8, 16, 16, 12); p.seq(2, p.pick(8, 8, 5), n, line(p, n, p.u(.35, .7)), swing=p.pick(0, 0, .2, .35), direction=p.pick(0, 0, 2)); body = p.pick("va", "wt", "fm")
    if body == "va": p.va(1, SAW, .7, unison=2, detune=.12); p.va(2, PULSE, .4, octave=-1, width=.35)
    elif body == "wt": p.wt(1, p.pick("Sync Sweep", "Comb", "FM Two"), .7, .3); p.va(2, SINE, .4, octave=-1); p.mod("lane1", "o1pos", .5)
    else: p.fm(1, .7, 1, dict(fm_depth=.7), ratio=[1, p.pick(1, 2, 3), 1, 1, 1, 1], decay=[1, .25, .1, 1, 1, 1], sustain=[.4, .1, 0, 0, 0, 0]); p.mod("lane1", "o1fmdepth", .3)
    p.flt(1, p.pick(LADDER, DIODE, SEM), shade(p, p.e(400, 1500)), p.u(.2, .55), env=p.u(.2, .45)); p.env(1, .002, p.e(.2, .8), .2, .15); p.env(2, .001, p.e(.08, .3), 0, .1); p.mod("lane1", "f1cut", p.u(.15, .35)); p.mod("lane2", "f1res", .2); p.fx("pingpong", p.u(.2, .32), c6=p.pick(3, 5, 6)); space(p, "plate", .18); hands(p)
def rhythm_arp(p):
    p.arp(mode=p.pick(0, 1, 2, 3, 4), rate=p.pick(8, 8, 9, 5), octaves=p.pick(1, 2, 3), gate=p.u(.3, .8), swing=p.pick(0, 0, .25), latch=p.pick(0, 2), velocity=p.pick(1, 2, 3, 4)); digi_pluck(p) if p.r.random() < .5 else va_pluck(p); p.lfo(3, 1, sync=2, retrigger=0); p.mod("lfo3", "f1cut", p.u(.15, .35))
def rhythm_gate(p):
    p.va(1, SAW, .6, unison=6, detune=.25, spread=1); p.wt(2, p.pick("Vowels", "Harmonic Sweep"), .45, .4, unison=3, detune=.15); n = 16; hits = "".join("1" if i % p.pick(2, 3) == 0 or p.r.random() < .3 else "0" for i in range(n)); p.seq(1, 8, n, dict(on=hits, lane1=[1 if c == "1" else -1 for c in hits], lane2=[round(p.u(-1, 1), 2) for _ in range(n)], lane3=[round(-1 + 2 * i / n, 2) for i in range(n)]))
    p.mod("lane1", "volume", .5); p.lay(volume=-6); p.mod("lane2", "f1cut", p.u(.15, .3)); p.mod("lane3", "o2pos", .4); p.flt(1, LP24, shade(p, p.e(1200, 3500)), .2); p.env(1, .01, 1, 1, .5); p.fx("pingpong", .28, c6=p.pick(3, 5)); space(p, "hall", .25); hands(p)
def rhythm_dual(p):
    p.g(layer_mode=1, voices_a=8); rhythm_seq(p); p.lay(volume=-3); p.layer("b"); p.arp(mode=2, rate=p.pick(5, 8), octaves=2, gate=.4, velocity=3); p.rs(1, p.pick("bar", "bell"), "mallet", .7, octave=1, excitation=.8, hardness=.5, decay=1.5, damping=.4, density=.5, spread=.5); p.flt(1, OFF, 8000); p.env(1, .001, 3, 1, .5); p.fx("delay", .25, c6=6); space(p, "reverb", .25); p.lay(volume=-5); p.layer("a")
RHYTHMS = [("Night Drive", rhythm_seq, "sequence dark"), ("Running Lights", rhythm_seq, "sequence bright"), ("Clockwork", rhythm_seq, "sequence"), ("Berlin Morning", rhythm_seq, "sequence warm"), ("Rail Yard", rhythm_seq, "sequence metal"), ("Heart Rate", rhythm_seq, "sequence soft"), ("Subway Map", rhythm_seq, "sequence sharp"),
 ("Falling Stairs", rhythm_arp, "arp"), ("Fountain", rhythm_arp, "arp bright"), ("Spiral Case", rhythm_arp, "arp dark"), ("Arcade Lights", rhythm_arp, "arp sharp bright"), ("Water Wheel", rhythm_arp, "arp soft"),
 ("Trance Gate", rhythm_gate, "gate wide"), ("Morse Pads", rhythm_gate, "gate soft"), ("Shutter", rhythm_gate, "gate bright"), ("Pulse Garden", rhythm_gate, "gate warm"),
 ("Two Machines", rhythm_dual, "sequence wide"), ("Conversation", rhythm_dual, "sequence bells"), ("Carousel", rhythm_dual, "sequence bright bells"), ("Midnight Factory", rhythm_dual, "sequence dark metal")]

BOOK = [("Pads & Atmospheres", PADS, 45), ("Digital & Wavetable", DIGITAL, 40), ("Granular & Textures", GRAINS, 40), ("FM & Matrix", FMS, 35), ("Resonator & Physical", RESONATORS, 30), ("Virtual Analog", ANALOG, 35), ("Bass & Leads", BASSES, 25), ("Cinematic & Experimental", CINEMA, 30), ("Rhythmic & Sequenced", RHYTHMS, 20)]

LEVELS = os.path.join(ROOT, "Tools/preset_levels.txt") # name|dB to add, found by measuring; see balance()
def balance(p, db):
    """Turns a preset up or down: with the layer volume as far as it goes, then behind the first filter."""
    for l in "ab":
        if l == "b" and p.v.get("g_layer_mode", 0) == 0: continue
        now = p.v.get(f"{l}_layer_volume", 0); volume = max(-40, min(6, now + db)); rest = now + db - volume
        p.v[f"{l}_layer_volume"] = round(volume, 1)
        if rest > .05:
            if p.v.get(f"{l}_flt1_mode", 1) == OFF: p.v[f"{l}_flt1_mode"] = LP12; p.v[f"{l}_flt1_cutoff"] = 20000; p.v[f"{l}_flt1_resonance"] = 0
            p.v[f"{l}_flt1_output"] = round(min(24, p.v.get(f"{l}_flt1_output", 0) + rest), 1)

def main():
    corrections = {n: float(d) for n, d in (x.split("|") for x in open(LEVELS).read().splitlines())} if os.path.exists(LEVELS) else {}
    if len(sys.argv) > 1: # output of PENTAFORGE_ONLY=levels PentaforgeTests
        for x in open(sys.argv[1]):
            if x.startswith("LEVEL|"):
                _, n, loud, top = x.strip().split("|")
                corrections[n] = round(corrections.get(n, 0) + min(-23 - float(loud), -5 - float(top)), 2) # the same loudness, unless the peaks do not allow it
        open(LEVELS, "w").write("".join(f"{n}|{d}\n" for n, d in sorted(corrections.items())))
    presets = []
    for category, entries, wanted in BOOK:
        if len(entries) != wanted: sys.exit(f"{category}: {len(entries)} presets instead of {wanted}")
        for entry in entries:
            p = Preset(entry[0], category, entry[-1].split())
            entry[1](p, entry[2]) if len(entry) == 4 else entry[1](p)
            character(p)
            if p.name in corrections: balance(p, corrections[p.name])
            presets.append(p)
    if len({p.name for p in presets}) != 300: sys.exit("names are not unique")
    # Alike: the same data lines and nearly the same numbers
    alike = []
    def differ(key, x, y):
        if x is None or y is None: return True
        low, high = limits(key)
        if low > 0 and high / low >= 100: return abs(math.log(x / y)) > .12 # heard as a ratio
        return abs(x - y) > .03 * (high - low)
    for i, a in enumerate(presets):
        for b in presets[:i]:
            keys = set(a.v) | set(b.v)
            lines = sum(x != y for x, y in zip(re.split("[ ,]", " ".join(a.extra)), re.split("[ ,]", " ".join(b.extra)))) + abs(len(" ".join(a.extra).split()) - len(" ".join(b.extra).split()))
            different = min(lines, 6) + sum(1 for k in keys if differ(k, a.v.get(k), b.v.get(k)))
            if different < 12: alike.append(f"{a.name} and {b.name} ({different})")
    if alike: sys.exit("too much alike: " + ", ".join(alike))
    head = "# Factory presets of Pentaforge. Written by Tools/make_presets.py: change that file, not this one.\n# @Name|Category|tags, then lines: p id=value ... | table layer osc number | sample layer osc number | fm | seq | lfo | env\n"
    with open(os.path.join(ROOT, "Resources/FactoryPresets.txt"), "w", newline="\n") as f: f.write(head + "\n".join(p.text() for p in presets) + "\n")
    print(len(presets), "presets,", sum(len(p.v) for p in presets), "parameter values")
if __name__ == "__main__": main()
