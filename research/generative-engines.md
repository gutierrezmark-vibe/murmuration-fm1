# Generative Engines: research notes for Murmuration ("Murmur")

*Status: v0.1 complete (spec + lab). Last updated 2026-11-13.*

Murmuration is our custom firmware idea for the m-vave FM-1: notes wander around, slowly flock into a tune you can recognise, then every so often slip free again. This document looks at six generative sequencers, pulls out the useful idea from each one, and then specifies one combined engine ("the hybrid") that we can build on a small chip.

How to read it:
- Each reference has a **plain-language part** first (what it is, why it sounds good, what it's like for ambient music).
- The **Technical detail** blocks are for whoever writes the firmware.
- **Where each claim came from.** Every reference ends with a **Sources** line:
  - **verified**: I read it in the real source code (cloned into `vendor/`).
  - **unverified**: from memory or general knowledge. Probably right, but check it before relying on it.

---

## 1. Mutable Instruments Marbles

**The idea in two sentences.** Marbles is a "random sampler": it flips weighted coins to make rhythms (the **t** section) and draws random voltages from a shaped distribution that a scale-aware quantizer turns into notes (the **X** section). Its signature trick is **Deja vu**: a 16-step memory of recent random values that you can replay, so randomness can turn into a loop and back again with one knob.

**What makes it musical.**
- Randomness is *shaped*, not flat. **Spread** narrows or widens the range, **Bias** pushes it up or down, and **Steps** blends from smooth glides, through raw random voltage, into notes that favour the strong tones of a scale.
- The quantizer gives every note of the scale a **weight** (root and fifth heaviest, colour notes lighter). Turning Steps up drops the light notes first, so you go from "all scale notes" down to "just the root". That's much more musical than a plain on/off scale mask.
- Deja vu at 12 o'clock locks a loop. Below 12 the loop slowly takes in new random values. Above 12 it replays its own values in a shuffled order. So one knob runs "fresh, then repeating, then rearranged".

### Technical detail (verified from `vendor/eurorack/marbles/`)

**Deja vu loop** (`random/random_sequence.h`, `RandomSequence::NextValue`), simplified:

```c
// loop_[16] holds recent values; length_ = 1..16
float p_sqrt = 2.0f * deja_vu - 1.0f;
float p = p_sqrt * p_sqrt;               // 1 at either end, 0 at noon
bool mutate = rand_float() < p;
if (mutate && deja_vu <= 0.5f) {
    loop_[write_head] = rand_float();    // new value enters the loop
    write_head = (write_head + 1) % 16;
    step = length - 1;
} else if (mutate) {                     // deja_vu > 0.5
    step = (int)(rand_float() * length); // jump to a random step in the loop
} else {
    step = (step + 1) % length;          // replay the loop in order
}
value = loop_[(write_head + 16 - length + step) % 16];
```

The chance of something changing is `(2*dv - 1)^2`. It is 1 at both ends of the knob and 0 at noon, and it falls off gently near noon, so the "locked" zone feels wide and easy to find. Murmuration uses this curve for **Settle** and **Slip**.

**X value generation** (`random/output_channel.cc`, `GenerateNewVoltage`):
- Takes a uniform random `u`, then `BetaDistributionSample(u, spread, bias)` from `random/distributions.h`. That function reads pre-computed inverse-CDF tables (5 bias values x 9 spread values, 128 points each, plus finer tables for the bottom and top 5%), interpolated in two directions.
- Spread below 0.05 fades to a constant (the value is just the bias). Spread above 0.95 fades to a Bernoulli coin (only 0 or 1, with the chance set by bias).

**Steps** (`OutputChannel::Process`):
- Below noon the output goes through a lag processor (smoothness = `1 - 2*steps`).
- Above noon it is quantized with `amount = 2*steps - 1`.

**Quantizer** (`random/quantizer.cc`, `random/quantizer.h`):
- Each scale has up to 16 degrees with an 8-bit weight.
- `amount` is split into 8 levels by a hysteresis quantizer. Level 0 = no quantization. Levels 1 to 7 use the thresholds `{0, 16, 32, 64, 128, 192, 255}`, and only degrees whose weight is at least the threshold are kept. So turning clockwise gives: unquantized, then every degree, then fewer and fewer, then the root only.
- If the second-heaviest weight is above 192, the last-but-one threshold is lowered to it, so "root plus fifth" survives as its own level.
- Snapping picks the nearer of the closest allowed degree above and below the value (bitmask search, wrapping at the octave).
- Built-in major-scale weights, from C upward: `255, 16, 128, 16, 192, 64, 8, 224, 16, 96, 32, 160`. That's root 255, fifth 224, third 192, major 7th 160, 2nd 128, 6th 96, 4th 64. The out-of-scale notes get tiny weights rather than zero.
- The hysteresis feedback (`feedback_ = (q - raw) * 0.25`) exists in the code but `OutputChannel::Quantize` calls `Process(..., false)`, so it is switched off on the X outputs.

**t (rhythm) section** (`random/t_generator.cc`):
- A master phase ramp. Each time it wraps, a random vector is drawn from the same deja-vu sequence (`NextVector`: one seed value expanded with an LCG, `word * 1664525 + 1013904223`), and that drives one of 7 models:
  - complementary Bernoulli (coin toss between t1 and t3)
  - clusters
  - drums (18 fixed 8-step patterns)
  - independent Bernoulli
  - divider
  - three states
  - Markov (prefers repeating what happened 8 ticks ago and echoing the other channel 4 ticks later; avoids hits on both channels at once)
- **Jitter**: on each tick the next period is multiplied by `SemitonesToRatio((beta - 0.5) * 2 * jitter^4 * 36)`.
  - The key trick: the multiplier is then nudged by the built-up phase difference from a perfectly straight clock (`*= 1 + diff` or `/ (1 - diff)`). So a jittery clock wanders but is always pulled back to the grid, like a rubber band. Murmuration's timing drift uses this same idea.

**What it does well or badly for ambient.**
- Good: shaped randomness, weighted scales and the lockable loop are exactly the ambient toolkit. Spread at minimum plus jitter gives gentle "human" drift.
- Bad: on its own it has no sense of phrase or motif. A deja-vu loop is just "the last N values", not a melody that grows.
- Also bad for us: it's float-based and table-heavy, which needs porting to integer maths.

**Sources:** *verified* (the code paths above, read from the cloned repo). The note about how it feels to play is my own judgment.

---

## 2. Music Thing Modular Turing Machine

**The idea in two sentences.** A loop of 16 random bits goes round and round, and every time a bit comes back to the start there is a chance it gets flipped. One knob sets that chance: in the middle everything keeps changing, at one end the loop freezes into a repeating pattern, and in between the loop mostly repeats but slowly mutates.

**What makes it musical.**
- You don't write a melody. You *steer* randomness until you hear something you like, then turn the knob to keep it.
- That "wander, then lock" gesture is exactly the Murmuration story.
- The change can't be undone. Once a bit flips, the old pattern is gone (on purpose). That gives it a "live" feeling.
- The pitch comes from reading 8 of the bits as a number, so neighbouring steps share bits. Melodies shift along like a canon rather than jumping around randomly.

### Technical detail (verified from `vendor/Workshop_Computer/releases/03_Turing_Machine/Rev_1_5_Code/Turing.cpp`, v1.5.3)

```c
// state: uint16_t seq; int len (2,3,4,5,6,8,12,16)
#define ROT(v,len)      ((((v) >> ((len)-1)) & 1)  | ((v) << 1))   // bit leaving the top re-enters at bit 0
#define ROT_FLIP(v,len) (((~((v) >> ((len)-1))) & 1) | ((v) << 1))  // same, but inverted

void turing_update(int pot, int max_range) {     // called once per clock tick
    int safe = max_range >> 5;                    // ~3% dead zones at each end
    int sample = safe + rand_below(max_range - 2*safe);
    if (sample >= pot) seq = ROT_FLIP(seq, len);  // pot low  -> always flip  -> "double loop" of 2*len
    else               seq = ROT(seq, len);       // pot high -> never flip   -> locked loop of len
}
uint8_t dac8 = seq & 0xFF;                        // low 8 bits = the output value
note = note_pool[(dac8 * pool_size) >> 8];        // pool = scale notes across N octaves
```

- **Knob**:
  - 12 o'clock: fully random.
  - About 3 or 9 o'clock: "slipping loop".
  - 5 o'clock: locked.
  - 7 o'clock: double-locked (the pattern repeats at twice the length, because every bit gets inverted on each pass).
  - These are from the card's README.
- **Length** (X knob): 2, 3, 4, 5, 6, 8, 12 or 16 steps.
- **RNG**: a 32-bit LCG (`seed = 1103515245*seed + 12345`, the top 31 bits are used). It is seeded from the card's unique serial number, so a card started in the locked position replays its own first pattern every time. This is the "deterministic seed" idea we want.
- The card runs **separate Turing registers** for pitch, PWM and pulse length, each with its own seed. So rhythm-length and pitch lock and unlock together but are not identical.
- Scales are plain note lists (chromatic, major, minor, minor pentatonic, dorian, pelog, whole tone). There are no weights.
- There is an experimental "reset to start of cycle" feature that stores the value at step 0.

**For ambient.**
- Good: the knob gesture is perfect, it's tiny (2 bytes of state), and it's deterministic.
- Bad:
  - Pitch is "bits as a number", so melodies cluster oddly and jump octaves. No scale weighting.
  - The rhythm is a fixed clock, so it sounds mechanical without extra jitter.
  - A frozen loop can feel static. You need something that grows on top (Bloom-style).

**Sources:** *verified* (code and README in the clone). The "canon-like" description is my musical judgment.

---

## 3. Teenage Engineering OP-1 Tombola

**The idea in two sentences.** You drop notes into a spinning container like balls into a lottery drum. Gravity and bounce move them around, and every time a ball hits the wall it plays its note, louder the harder it hits.

**What makes it musical.**
- Rhythm comes from *physics*, not a grid. The result is irregular but not random-sounding, because the timing follows real motion (a ball that just bounced will come back at a related time).
- The pitches are only ever the notes you put in, so it stays "in key" automatically.
- Hit loudness follows impact speed, so dynamics come for free.
- Spinning faster packs the collisions closer together. Opening the drum lets balls fall out, so the texture thins out by itself.

### Technical detail

What the controls do (*verified* against the official OP-1 guide, `teenage.engineering/guides/op-1/original/sequencers`, read through a summarising fetch):
- Pressing a key "drops a note into the Tombola".
- Blue encoder: speed and direction of rotation. Shift + Blue: "crank" mode, where you spin it by hand.
- Green: heaviness ("gravity").
- Orange: bounciness ("mass").
- White: opens the Tombola to release notes.
- "The harder/faster a note bounces the louder the sound will play."
- The guide gives no ball limit.

How it probably works inside (*unverified*, my reconstruction; TE has not published Tombola's code):

```c
typedef struct { float x, y, vx, vy; uint8_t note; } Ball;
// container: a polygon rotating at angular speed w around the centre
for each ball:
    vy -= gravity * dt;                      // green
    x += vx*dt; y += vy*dt;
    for each wall edge (rotated by angle):
        if (penetrates(ball, edge)) {
            vn = dot(v - wall_velocity_at(point), n);
            if (vn < 0) {
                v -= (1 + bounce) * vn * n;  // orange: restitution
                trigger(ball.note, velocity = clamp(k * |vn|));
            }
            if (edge is an "opening" (white) && ball outside) remove(ball);
        }
angle += w * dt;                             // blue
```

- A moving wall passes energy to the balls, which is why a fast spin gives a busy pattern.
- A refractory time per ball stops a ball that is resting on a wall from re-triggering over and over.

**For ambient.**
- Good: organic, non-grid timing; velocity follows energy; very tactile.
- Bad:
  - No memory, so it never becomes a *motif* you can recognise. It's pure texture.
  - Pitch is fixed per ball, so there is no melodic development.
  - Physics in floats wants an FPU (fine on our chip, but we use fixed point anyway for determinism).

**Sources:** controls *verified* (official guide); internal algorithm *unverified* (reconstruction).

---

## 4. Qu-Bit Bloom (v1 and v2)

**The idea in two sentences.** Bloom is a "fractal sequencer": you start from a base sequence (the *trunk*) and Bloom grows *branches*, which are copies of the trunk with mutations, then plays the trunk and branches in turn. The result is a melody that keeps developing but always stays related to where it started.

**What makes it musical.**
- Variation is **inherited**. Every new phrase comes from an existing one, which is how composers develop themes (repeat, transpose, ornament, displace).
- A **Mutation range** sets how far variations may drift.
- Extras such as ratchets (repeated hits within a step), per-step probability and rotation add surface detail without losing the idea.

### Technical detail

Verified from the Qu-Bit Bloom v2 product page (`qubitelectronix.com/shop/p/bloom-v2`):
- "3-channel, 64-step-per-channel fractal sequencer"
- "dial in the Mutation range for random note variation"
- "save and recall your Branches with your saved sequence"
- "Apply clock-synced ratchets per step"
- "Sequences can be dynamically resized and rotated"
- one Mod CV output per channel
- MIDI Out / Host

*Unverified* (from memory of the v1 manual, not checked):
- v1 has a 16-step trunk and up to 8 branches.
- Branches are generated in order, each a mutation of the one before, so depth builds a tree.
- Controls include Pattern, Branch, Mutate, Ratchet, Ornament, Spread, Slew, Probability and playback-order modes (forward, reverse, pendulum, random).

A generic growth algorithm that captures the idea (our design, not Qu-Bit's code):

```c
typedef struct { int8_t deg; uint8_t vel; uint8_t len; uint8_t ratchet; } Step;
Step trunk[16];  Step branch[MAX_BRANCH][16];

void grow_branch(int b, const Step *parent, int len, int mutate_q15) {
    for (int i = 0; i < len; i++) {
        Step s = parent[i];
        if (chance(mutate_q15)) {                       // mutation range
            switch (weighted_pick(MUT_WEIGHTS)) {
              case TRANSPOSE: s.deg += pick_scale_step(+-1, +-2); break;
              case OCTAVE:    s.deg += +-7; break;          // in scale degrees
              case RATCHET:   s.ratchet = 1 + rand_below(3); break;
              case REST:      s.vel = 0; break;
              case DISPLACE:  /* swap with neighbour */ break;
            }
        }
        branch[b][i] = s;
    }
}
// playback: trunk, branch0, branch1, ... (or an order mode); depth = how many branches
```

**For ambient.**
- Good: long-form development that still sounds intentional; easy to make deterministic.
- Bad:
  - It's grid-based and a little "busy" if mutations are frequent.
  - It needs a seed melody (a trunk) to start from. Bloom generates or records one, but something has to set it.

**Sources:** v2 feature list *verified* (product page through a summarising fetch); v1 structure and controls *unverified*; the algorithm sketch is our own design.

---

## 5. OXI Instruments OXI One: Stochastic mode

**The idea in two sentences.** Instead of fixed steps, each step holds a set of *chances*: whether it plays, which note out of a pool, which octave, how long and how loud. Every pass through the pattern rolls the dice again, so the pattern keeps its shape but never plays exactly the same twice.

**What makes it musical.** You design the *odds* rather than the notes. Strong steps can be near-certain while decoration steps are rare, so you get a recognisable groove with living detail. It works like a "probability score".

### Technical detail (*unverified*; the OXI manual site was blocked by the proxy, and this is the general per-step stochastic design, not OXI's code)

```c
typedef struct {
    uint8_t p_play;        // 0..255 chance the step fires
    uint16_t note_mask;    // allowed pitch classes for this step
    uint8_t w_oct[3];      // weights for octave -1, 0, +1
    uint8_t vel_lo, vel_hi, len_lo, len_hi;
} StochStep;
void play_step(const StochStep *s) {
    if (rand_u8() >= s->p_play) return;
    int pc  = weighted_pick_from_mask(s->note_mask, scale_weights);
    int oct = weighted_pick(s->w_oct, 3) - 1;
    emit(root + pc + 12*oct, rand_range(s->vel_lo, s->vel_hi), rand_range(s->len_lo, s->len_hi));
}
```

**For ambient.** Good: the per-step probability idea is cheap, and great for sparse textures. Bad: there's no long-term memory or "settling"; it's only as interesting as the odds you program, and that takes a lot of editing on a small screen.

**Sources:** *unverified* (memory and general practice). Retry `oxiinstruments.com` manual when it's reachable.

---

## 6. Make Noise Wogglebug

**The idea in two sentences.** A random voltage generator with several "flavours" of the same randomness at once: a **stepped** version (hold a new random value each clock), a **smooth** version (the same values with the corners rounded off), a **woggle** version (stepped, but each jump rings and settles like a plucked spring), and **bursts** of random gates. Push a stepped or smooth voltage through a quantizer and it becomes a melody that either jumps or glides.

**What makes it musical.** The *shape* of the motion between notes matters as much as the notes. Smooth random sounds like wind, woggle sounds like something alive overshooting and correcting itself, and bursts give sudden flurries. **Disturb** (a button) is a performance gesture that kicks the system.

### Technical detail

*Verified* (Make Noise product page through a summarising fetch):
- seven simultaneous random signals in the lineage of the Buchla 265
- Woggle is "stepped voltages with decaying sinusoids edges"
- a voltage-controlled master clock that the random signals can sync to
- a Disturb button
- an external "Influence" input (also used for ring mod)
- Smooth VCO and Woggle VCO outputs

*Unverified* (manual blocked):
- panel knobs Speed / Chaos / Smooth
- Burst produces random clusters of gates

Digital equivalent (our design):

```c
// one new random target per clock tick
stepped = rand_bipolar();
// smooth: one-pole slew towards stepped
smooth += (stepped - smooth) >> SMOOTH_SHIFT;
// woggle: damped spring towards stepped -> overshoot ("decaying sinusoid edges")
wv += (stepped - woggle) >> K_SHIFT;  wv -= wv >> D_SHIFT;  woggle += wv;
// burst: on a random clock tick, emit N (1..6) gates spaced by a short random interval
```

**For ambient.** Good: smooth and woggle motion are perfect for slow drifting melodies and for modulating FM brightness; Disturb is a great "scatter" gesture. Bad: no memory and no phrase; on its own it never repeats.

**Sources:** product-page facts *verified*; control names and burst behaviour *unverified*; the code is our own design.

---

## 7. The Murmuration hybrid engine (spec v0.1)

### 7.1 The picture (plain language)

Imagine a round pond seen from above, with a **lighthouse beam** sweeping around it once per bar. Inside the pond fly up to 12 **birds**.
- How far a bird is from the centre is its **pitch**: near the middle is low, near the edge is high.
- Every time the beam sweeps over a bird, that bird **sings** its note.
- So *where* a bird sits around the circle decides *when* in the bar it sings.

At first the wind blows the birds about. They sing at odd moments and at wandering pitches (**Wander**).

The pond also has a **memory**: one marker per beat of the bar (like the 16 steps of a sequencer). When a bird sings, it may leave its note on the marker it's nearest to. Turn up **Settle** and two things happen together:
- birds stop overwriting the memory (the Turing Machine idea), and
- they are pulled more and more firmly to "roost" on their marker (the physics idea).

The rhythm slides onto the beat and the pitches slide onto their remembered notes (**Flock**). Once everyone is roosted, the bar repeats exactly: that's the **Motif**.

While the motif holds, it **grows**. Now and then a new, lighter bird hatches from an existing one and flies to an empty beat with a varied note: a step up or down the scale, an octave, an echo. That's the Bloom idea. Hatchlings live for a few bars and then fly away, so the motif breathes.

Every so often (set by **Slip**), a gust **scatters** the flock. Birds are flung about, some memories are forgotten, and the system goes back to wandering. When it settles again, the new motif shares some notes with the old one. That's the murmuration: wander, flock, hold, slip free, and a related motif next time.

Where each idea comes from:

| Idea | From |
|---|---|
| birds with mass and momentum; wall bounces make soft "chirps" whose loudness is the impact | Tombola |
| a memory loop that hardens as you turn Settle, using the `(2x-1)^2` style curve | Turing Machine + Marbles deja vu |
| scale weights: strong notes first, colour notes added as Harmony goes up | Marbles quantizer |
| timing drift that is rubber-banded back to the grid | Marbles t jitter |
| new notes as mutations of existing motif notes, with generation depth | Bloom |
| smooth random wind, and the Scatter kick | Wogglebug |

### 7.2 The 8 hero controls

All are 0..1 on screen (Q15 0..32767 inside) except Spin and Birds.

| # | Name | What you hear | Inside (variable) |
|---|---|---|---|
| 1 | **Settle** | Left: notes keep wandering, nothing repeats. Right: the flock locks into a repeating motif. | target for `focus`; memory-write chance `(1-focus)^2`; spring strength `focus^2` |
| 2 | **Slip** | How often a locked motif breaks free, and how much of it is forgotten. A little Slip gives occasional "wrong" notes inside the motif (borrowed from another beat, like Marbles deja vu past noon). | per-bar scatter chance `slip^2/4`; forget chance `1/4 + slip/2`; per-note stray chance `slip/10` |
| 3 | **Grow** | How many variations hatch from the motif and how far they stray (tree depth). | per-bar hatch chance `grow*0.6`; max generation `1 + 3*grow` |
| 4 | **Birds** (1..8) | How many core voices are in the flock: sparse to busy. Hatchlings can add up to 12 in total. | `n_core` |
| 5 | **Wind** | Turbulence while wandering: wider pitch range, looser timing, more wall chirps. | wind force amplitude, scaled by `(1-focus)` |
| 6 | **Altitude** | Where the flock flies: low register to high register. | pitch "home" for the gentle pull (Marbles bias) |
| 7 | **Harmony** | Left: only the strongest notes (root, then fifth...). Right: every note of the scale. | scale-weight threshold `255 - 254*harmony` |
| 8 | **Spin** (20..160 BPM) | Tempo. One turn of the pond = one bar. | beam phase increment |

Secondary settings (menu, not hero knobs): **Scale**, **Root**, **Steps per bar** (8, 12 or 16), **Seed**, and a **Scatter!** button (manual gust, like Wogglebug Disturb).

On the FM-1 the 7 encoders could be Settle, Slip, Grow, Birds, Wind, Altitude, Harmony, with Spin on the sequencer's own tempo control. That's a suggestion for the UI researcher.

### 7.3 States

```
            focus > 0.35                 cohesion ok for 2 bars AND focus > 0.60
  WANDER  -------------->  FLOCK  -------------------------------------->  MOTIF
    ^  ^   <--------------         <--------------------------------------   |
    |  |    focus < 0.25                       focus < 0.50                   |
    |  |                                                                      | per-bar roll
    |  +-------------- after 1 bar ---------  SCATTER  <---------------------+ (chance slip^2/4)
    |                                            ^                              or Scatter! button
    +--------------------------------------------+ (Scatter! button works from any state)
```

`focus` is the flock's hidden "togetherness" (0..1). It glides towards the Settle knob with a time constant of about 8 seconds, so turning Settle up makes the flock *gradually* come together rather than snapping.

| State | Wind | Roost spring | Memory writes | Growth | Notes |
|---|---|---|---|---|---|
| WANDER | full x `(1-focus)` | weak (`focus^2`) | chance `(1-focus)^2` per note | off | some notes rest (chance `(1-focus)/2`) |
| FLOCK | as above | rising | rare, then none | half rate | homeless birds adopt the nearest free beat each bar |
| MOTIF | as above (tiny) | strong, nearly critically damped | **frozen** (only growth writes) | on | birds sing their memory note; occasional "stray" note |
| SCATTER | x3 (a gust) | off | slot forgetting happens on entry | off | lasts 1 bar, then WANDER; `focus` is knocked down |

With Settle fully right and Slip at 0 the motif holds forever. With Settle around 0.7 and Slip around 0.4 the engine cycles by itself through all four states, with a related motif each time. With Settle low it never settles.

---

### 7.4 Technical detail: data and units

Everything is integer. The JavaScript in `research/generative-lab/murmur-core.js` and `murmur-engine.js` is the reference: same names, same order of operations. The C below is a faithful sketch of it. Where JS needs a helper to behave like C, the helper is given.

| Quantity | Format | Notes |
|---|---|---|
| angle `th`, beam `phase` | Q24 in `int32_t`, wraps with `& 0xFFFFFF` | one turn = one bar |
| height `y` | Q24, 0 .. 2^24-1 (walls at both ends) | maps to 37 semitones (3 octaves) |
| velocity, force | Q24 << 8 (8 extra fraction bits) | without the extra bits, rounding bias made the whole flock drift (found in testing) |
| knob params | Q15, 0..32767 | Birds 1..8, Spin 20..160 BPM, Steps 8/12/16 |
| `focus` | Q15, smoothed in a Q27 accumulator | |
| tick rate | `TICK_HZ = 1000` | see 7.10 for running it from the FM-1 audio block |

```c
#define POS_ONE   (1 << 24)
#define POS_MASK  (POS_ONE - 1)
#define POS_HALF  (1 << 23)
static inline int32_t mul_shr(int32_t a, int32_t b, int s) { return (int32_t)(((int64_t)a * b) >> s); }
static inline int32_t mul_q15(int32_t a, int32_t b) { return mul_shr(a, b, 15); }
static inline int32_t wrap_diff(int32_t b, int32_t a) { return ((b - a + POS_HALF) & POS_MASK) - POS_HALF; }
/* JS twins: mul_shr = Math.floor(a*b / 2**s)|0 ; idiv(a,b) = (a/b)|0 ; uint32 maths via Math.imul and >>>0 */

enum { ST_WANDER, ST_FLOCK, ST_MOTIF, ST_SCATTER };
enum { EV_SING, EV_CHIRP };
enum { P_SETTLE, P_SLIP, P_GROW, P_BIRDS, P_WIND, P_ALTITUDE, P_HARMONY, P_SPIN, P_SCALE, P_ROOT, P_STEPS, P_COUNT };

typedef struct {                 /* 48 bytes */
    uint8_t alive, core, gen, mass;   /* core = part of the Birds count; gen = Bloom depth; mass 1..8 */
    int8_t  home, last;               /* memory slot it roosts at (-1 none); last note (quantizer hysteresis) */
    uint8_t life;                     /* bars left (hatchlings only) */
    uint16_t refr;                    /* ticks before it may sing again */
    int16_t wtimer;                   /* ticks until next wind target */
    int32_t th, y, vth, vy;           /* position and velocity */
    int32_t wth, wy, tth, ty;         /* smoothed wind and its current target (Wogglebug "smooth") */
} Bird;

typedef struct { uint8_t on; int8_t note; uint8_t vel; int8_t owner; uint8_t gen; } Slot;   /* 5 bytes */

typedef struct {
    uint32_t seed, tick, bar;
    int32_t phase, focus, focus_acc;
    uint8_t state, lock_bars, scatter_bars, chirp_cool;
    int32_t p[P_COUNT];
    Bird bird[12];  Slot mem[16];
    Rng rng_wind, rng_ev, rng_grow, rng_flock;   /* 4 independent streams */
    Event ev[32];  uint8_t ev_head, ev_count;    /* ring buffer the voice layer drains */
} Murmur;      /* about 1.1 KB in total */
```

Tuned constants (from listening tests in the lab and the node smoke test):

```c
FOCUS_SHIFT 14            /* focus time constant ~16 s */
F_FLOCK_ON 11469 (0.35)   F_FLOCK_OFF 8192 (0.25)   F_LOCK 19661 (0.60)   F_UNLOCK 16384 (0.50)
K_SPRING_MAX 2600         /* roost spring at focus 1, applied with >>16 */
DAMP_MIN 200  DAMP_MAX 1800 (Q16 per tick)
WIND_MAX (64<<8)  WIND_HOLD 150 ticks       K_ALT 16  K_COH 8 (applied >>16)
SEP_TH (POS_ONE>>5)  SEP_SHIFT 4            RESTITUTION 52429 (0.8)
CHIRP_V (3000<<8)  CHIRP_COOL 80 ticks      V_MAX ((POS_ONE>>6)<<8)
NOTE_SPAN 37  BASE_NOTE 36 (C2) + root      Q_HYST 40 (1/256 semitone)
```

### 7.5 Technical detail: the tick (1 kHz)

```c
void murmur_tick(Murmur *e) {
    /* 1. focus glides toward Settle */
    e->focus_acc += ((e->p[P_SETTLE] << 12) - e->focus_acc) >> FOCUS_SHIFT;
    e->focus = e->focus_acc >> 12;
    int32_t f = e->focus, unf = 32767 - f;
    int32_t k    = mul_shr(K_SPRING_MAX, mul_q15(f, f), 15);        /* roost pull grows with focus^2 */
    int32_t damp = DAMP_MIN + mul_shr(DAMP_MAX - DAMP_MIN, f, 15);
    int32_t wamp = mul_q15(e->p[P_WIND], unf);                       /* wind fades as focus rises */
    if (e->state == ST_SCATTER) { wamp = min(32767, wamp * 3 + 8192); k = 0; }  /* the gust */
    int32_t alt_y = e->p[P_ALTITUDE] << 9, mean_y = mean of alive birds' y (computed via y>>4 to avoid overflow);

    /* 2. separation in time: pairs closer than SEP_TH push apart, scaled by unf  (<= 66 pairs) */
    /* 3. per bird: wind target every WIND_HOLD ticks (rng_wind), slew w += (t - w) >> 5,
          a_th = (wth*wamp >> 15) / 2 + sep;  a_y = (wy*wamp >> 15) + K_ALT pull to alt_y + K_COH pull to mean_y;
          if roosted: a += spring(k) toward (slot angle, note height);
          v += a * 8 / (mass + 4);  v -= v*damp >> 16;  pos += (v + 128) >> 8;
          y walls: reflect, v *= -0.8, and if |v| > CHIRP_V -> chirp (Tombola) */
    /* 4. beam: phase += (bpm << 24) / 240000; a bird sings when rel = (th - phase) & MASK
          goes from < 1/4 turn to > 3/4 turn (the beam just passed it) */
    /* 5. if phase wrapped: on_bar(e) */
    e->tick++;
}
```

Light birds are a little underdamped, so they overshoot their roost and settle, just like the Wogglebug's "woggle" output. Heavy birds glide in.

### 7.6 Technical detail: singing and the memory (Turing plus deja vu)

When the beam passes bird *b* (and its `refr` is 0, then `refr = ticks_per_bar/8`):
1. `k = slot_of(th)`: the nearest beat (round to nearest of `Steps`).
2. **At home in FLOCK/MOTIF** (`home == k` and slot on): play the **memory note**, re-snapped to the current Harmony, at the slot velocity. In MOTIF, with chance `slip/10`, borrow the note of a random other beat instead. That's the deja-vu "jump" idea, so a locked motif still has the odd surprise.
3. **Otherwise**:
   - rest with chance `(1-focus)/2` (or 1/2 for en-route hatchlings in MOTIF);
   - else quantize the bird's height (with hysteresis); velocity = `50 + 5*mass + min(20, speed) - 10*gen`.
   - Unless in MOTIF, **write it into memory** with chance `(1-focus)^2`. The bird takes slot `k` as its new home, and any previous owner becomes homeless.
   - That is the Turing Machine's knob: at focus 0 every note is recorded (the loop is always new), and as focus rises, writes die out and the loop "hardens".
4. Duration = `ticks_per_step * (2 + mass/4)`. Chirps: half a step, velocity from impact.

### 7.7 Technical detail: once per bar

```c
on_bar():
  WANDER : focus > 0.35                        -> FLOCK
  FLOCK  : focus < 0.25 -> WANDER;  cohesion ok 2 bars in a row and focus > 0.60 -> MOTIF
  MOTIF  : focus < 0.50 -> FLOCK;   chance slip^2/2 -> scatter()
  SCATTER: after 1 bar -> WANDER
  hatchlings: life--, die at 0 (their memory slot is cleared, so the motif breathes)
  core birds: spawn or remove ONE per bar until count == Birds (rng_flock gives position and mass 1..8)
  FLOCK/MOTIF: homeless birds adopt the nearest ownerless remembered slot, else the nearest empty
               slot (writing their current note)
  grow()

cohesion ok = every homed core bird is within 1/8 step of its beat and half a semitone of its note,
              and at least 3/4 of the core birds are homed

scatter(): every bird gets a random kick of (3000 + 6000*slip) << 8 on both axes;
           each remembered slot is forgotten with chance 1/4 + slip/2;
           focus *= 1 - (0.6 + 0.4*slip);  state = SCATTER for 1 bar.
           The Scatter! button calls scatter() directly.
```

### 7.8 Technical detail: growth (Bloom)

```c
grow():                                    /* once per bar */
  p = grow * 0.6 in MOTIF, half that in FLOCK, else nothing; roll rng_grow
  parent = first alive, homed bird with gen < 1 + round(3*grow), scanning from a random index
  target = parent.home + one of {+1,-1,+2,-2,+3,-3} (random start), the first EMPTY beat
  mutation = pick from {0, +1, -1, +1, -1, +2, -2, +octave, -octave}   /* scale steps (weights decide) */
  child: gen = parent.gen + 1, mass = max(1, parent.mass - 2), starts AT the parent (same position
         and velocity) and flies to its new beat, life = 2 + rand(3 + 6*grow) bars
  memory[target] = { note', vel = parent.vel - 14, owner = child }
```

Because the child starts where its parent is, you hear the variation *glide* out of the original note. Lighter birds and lower velocities make the branches sound like softer echoes. Depth (`gen`) is also passed to the voice, so deeper branches can sound more bell-like (see 7.11).

---

### 7.9 Technical detail: RNG, quantizer, rhythm

**RNG.**
- xorshift32 (`x ^= x<<13; x ^= x>>17; x ^= x<<5`): 3 shifts and 3 XORs, no multiply, a period of 2^32-1, good enough for music.
- Each of the **4 streams** (wind, events, growth, flock) is seeded with `fmix32(seed + stream * 0x632BE5AB)`. That's the MurmurHash3 finaliser, so similar seeds still give unrelated streams.
- Separate streams mean, for example, that moving Grow doesn't change the wind's dice rolls (though the birds' positions still interact).
- Helpers:
  - `rng_q15` = top 15 bits
  - `rng_below(n)` = `((x>>16)*n)>>16` (no division, no modulo bias worth worrying about)
  - `rng_bipolar(amp)`
  - `rng_chance(p_q15)`

**Quantizer** (weights after Marbles, *verified* design, our integer version):
- Height becomes a semitone position in 1/256 steps.
- Allowed notes are those whose scale weight is >= `255 - 222*Harmony`. So Harmony at 0 gives the root only; as it rises, the fifth comes in, then the third, and so on, up to every in-scale note (weight >= 33). Out-of-scale notes have weights <= 32 and never sound.
- The search goes outwards from the nearest semitone (at most 13 steps). Hysteresis of 40/256 semitone keeps a hovering bird from flickering between two notes.
- Major uses Marbles' exact weight table. Minor, Dorian, Lydian, the two pentatonics, In and Whole-tone use our tables built the same way (`SCALES` in `murmur-core.js`).
- A `scale_step(s, n)` helper walks n allowed notes up or down, for Bloom mutations.

**Rhythm.**
- There is no separate step clock. The beam *is* the clock, and the birds' angles are the rhythm.
- In WANDER the angles drift with the wind, so timing is free and unquantized: Tombola-like, irregular but continuous.
- As focus rises, the roost spring pulls each bird onto its beat, so timing slides onto the grid. It's Marbles' jitter idea turned into physics: the "rubber band" back to the straight clock is the spring.
- Separation keeps birds from bunching on the same moment.
- Rests come from `(1-focus)/2`, so wandering is sparse and the motif is full.
- An external MIDI clock just sets the beam's speed and resets its phase on Start (24 ppqn, 96 clocks = one bar).

### 7.10 Technical detail: running it on the FM-1

From `research/official-sdk.md`:
- 240 MHz dual-core JieLi PI32v2
- 512 KiB RAM (keep 48 KiB of heap free)
- 128-frame audio blocks at 44.1 kHz
- the sound engine is sealed; notes go in with `fm1_midi_post()` (control task only)
- 8 DX7 voices per track

Recommended integration:
- **Run Murmur in the control task, catching up by the millisecond clock**: `while (m.tick < fm1_millis() - t0) murmur_tick(&m);` then drain the event ring into `fm1_midi_post()` note-ons, and keep a 16-entry note-off table (`off_tick`, `note`, `channel`).
- Timing jitter is then the control loop's period (~10 ms in the simulator, to be measured on hardware). For drifting ambient music that's inaudible. For a tight locked MOTIF, an option is to write the memory into the sealed sequencer's `groove_step` pattern (on the grid, at 2.9 ms resolution) and let it play while locked.
- **Two tracks**: core birds go to track A (warm DX7 patch, PLAY role). Hatchlings and chirps go to track B (bell patch, PLAY role). This spreads the 12 birds plus chirps over 2 x 8 voices. If a track runs out, the engine's own voice stealing applies. We also cap ourselves at 7 sounding notes per track and drop the quietest new event.

**CPU** (estimate; the C port has not been profiled on the device yet):
- Per tick: about 12 birds x ~90 operations, plus up to 66 separation pairs x ~12 operations, ≈ 2,000 operations ≈ 3,000 to 5,000 cycles with loads and stores.
- At 1 kHz that is ≈ 3 to 5 M cycles/s, about 1.5 to 2% of one 240 MHz core, and it runs outside the audio interrupt. Per-bar work is negligible.
- The 64-bit multiplies in `mul_shr` are 32x32→64. Whether PI32v2 has a single-instruction widening multiply is *unverified*; if not, the compiler's helper is still fast enough at these rates.

**RAM**: engine state about 1.1 KB, note-off table 64 B, event ring 32 x 12 B. Under 2 KB in total, no heap, no allocation after init. **Code**: an estimated 6 to 10 KB of flash.

### 7.11 FM voice mapping (how a note event becomes sound)

Each event carries `note, vel, dur, kind (SING/CHIRP), gen, mass, focus, state`.

| Event field | 2-op lab voice (index.html) | FM-1 DX7 track (suggested) |
|---|---|---|
| `vel` | amplitude and **peak modulation index** (0.6 + 3.4*vel/127): louder = brighter | velocity, with the patch's modulator operators set to high key-velocity sensitivity, so velocity drives the modulation index |
| `focus` | ratio glides from 1.41 (airy, inharmonic) when wandering to 1.0 (warm, harmonic) when locked | optional CC to a macro (cutoff/brightness via `groove_control_edit`), sent once per bar, not per note |
| `gen` (Bloom depth) | ratio 2, 3, 4... and faster index decay: branches sound like bells | send to track B (bell patch) |
| `mass` | attack 10 ms (light) to 400 ms (heavy): heavy birds swell | small velocity offset, or route heavy birds to a pad patch |
| `kind = CHIRP` | ratio 3.5, very short, quiet | track B, short gate |
| `dur` | gate length; release about 1.5 s on top | note-off after `dur` ticks |

### 7.12 Determinism and recalling a performance

- Same seed + same control moves at the same ticks = **the same notes, bit for bit**. All maths is integer and every random choice comes from the seeded streams in a fixed order.
- The lab's smoke test checks this: the same seed gives an identical event hash, and a different seed differs.
- **Recall a performance** = store the seed plus a *control log* of `(tick, param id, value)` entries (6 bytes each; a 10-minute performance with plenty of knob moves is a few KB). Replaying restarts from the seed and applies the log at the same ticks. The lab has Record and Replay buttons that do exactly this.
- **Resume a moment** (instead of replaying from the start) = save the whole engine struct (about 1.1 KB) in a project slot. It's plain data with no pointers, so it can be copied straight to flash.
- Caveat: if a future firmware version changes any constant or the order of operations, old logs replay differently. So store an engine version number with every saved take.

---

## 8. Three alternative concepts (if the hybrid doesn't land)

1. **Tidepool (Turing rings at different speeds).** Three short Turing-style loops (say 5, 7 and 11 steps) run at once, each with its own Settle, and are summed into one weighted-quantized pitch. The patterns realign slowly over hundreds of steps (5x7x11 = 385), like waves in a rock pool. It's very cheap, deterministic, and gives long "phasing" ambient music in the spirit of Eno's tape loops. The controls are three lock knobs plus Harmony and Spin. Risk: less "physical" and less visual than the birds.

2. **Constellation (a gravity sky).** Notes are fixed "stars" placed on the pitch/time circle (from the keyboard, or grown Bloom-style). A single comet orbits under their gravity, Tombola-like, and sings whichever star it passes closest to, louder the closer it gets. Settle circularises the orbit, so it repeats a melody; Slip adds a nudge that sends it onto a new path. It gives very smooth, slowly changing melodies, and recording a few stars is a natural way to play it on the 27 keys.

3. **Lichen (cellular growth on a ring).** A 1-D cellular automaton on a ring of 16 cells. Each generation (one bar) cells are born or die by a rule chosen with a knob (rule 30, 90, 110...), and living cells play their scale-weighted note. A "mutation" chance flips cells, the Turing knob idea again. Settle moves toward rules that reach stable or periodic states. It's a classic generative technique, very cheap and easy to show on the 240x240 screen. Risk: some rules sound too busy, so it needs a curated rule list.

---

## 9. Source log

| Reference | What was read | Status |
|---|---|---|
| Marbles | `vendor/eurorack/marbles/random/{random_sequence.h, quantizer.cc/.h, output_channel.cc, distributions.h, t_generator.cc/.h}` (git clone, depth 1) | verified |
| Turing Machine | `vendor/Workshop_Computer/releases/03_Turing_Machine/{Rev_1_5_Code/Turing.cpp, Turing.h, MainApp.cpp, README.md, TECHNICAL_NOTES.md}` | verified |
| Tombola | teenage.engineering OP-1 guide, sequencers page (through a summarising fetch) | controls verified, internals unverified |
| Bloom | qubitelectronix.com Bloom v2 product page (through a summarising fetch) | v2 features verified; v1 trunk/branch details unverified |
| OXI One | oxiinstruments.com blocked by the proxy | unverified |
| Wogglebug | makenoisemusic.com product page (fetch); manual site makenoise-manuals.com blocked | partly verified |
| FM-1 hardware | `research/official-sdk.md` (another researcher, from `vendor/fm1_open`) | taken as given |

Downloaded code was only read, never built or run.
: Turing Machine, Tombola, Bloom, OXI One, Wogglebug, Murmuration hybrid spec, alternatives.)*
