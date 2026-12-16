#include "Audio.h"
#include "raylib.h"
#include <cmath>
#include <cstdlib>
#include <algorithm>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

// All sounds are synthesised at start-up, so the game needs no asset files:
//   - kicks, whistle, post
//   - a stadium crowd: babble, excitement, groans, relief, goal roar,
//     terrace chants sung by dozens of shouting voices, a big ultras drum,
//     hand claps, and a stadium reverb on top.
//
// Real recordings can replace any of them: put files into a "sounds" folder next to the
// executable (or the working directory). Supported: .wav .ogg .mp3 .flac
//   crowd.*     background murmur (loops, streamed) excite.* attacking roar (loops, streamed)
//   goal.*      home goal                        awaygoal.* opponent goal
//   groan.*     near miss "oooh"                 relief.*   danger cleared
//   chant*.*    any number of songs (chant1.ogg, chant_drums.wav, ...)

namespace {

constexpr int SR = 22050;
constexpr float TAU = 6.28318530718f;

bool gReady = false;
bool gCrowdOn = false;
Sound gKick, gBounce, gCatch, gPost, gWhistleShort, gWhistleLong;
Sound gGoal, gAwayGoal, gGroan, gRelief;

// A looping crowd bed: a streamed recording if one exists, otherwise a synthesised Sound.
struct Loop {
    bool music = false;
    Music m{};
    Sound s{};
    void Play() { if (music) PlayMusicStream(m); else PlaySound(s); }
    void Stop() { if (music) StopMusicStream(m); else StopSound(s); }
    bool Playing() const { return music ? IsMusicStreamPlaying(m) : IsSoundPlaying(s); }
    void Volume(float v) { if (music) SetMusicVolume(m, v); else SetSoundVolume(s, v); }
    void Pitch(float p) { if (music) SetMusicPitch(m, p); else SetSoundPitch(s, p); }
    void Update() { if (music) UpdateMusicStream(m); }
    void Unload() { if (music) UnloadMusicStream(m); else UnloadSound(s); }
};
Loop gMurmur, gExcite;
std::vector<Sound> gChants;

struct Queued {
    float delay;
    bool longWhistle;
};
std::vector<Queued> gQueue;

// crowd state
float gAttack = 0, gDanger = 0;
float gExciteVol = 0, gMurmurVol = 0;
float gCalmTime = 0;
float gNextChant = 20.0f;
float gReactionDuck = 0;
int gCurrentChant = -1;
float gChantVol = 0;
std::vector<bool> gIsAnthem;   // the Viking "HUH!" thunderclap: special song, played at big moments
float gAnthemDelay = -1.0f;    // >= 0: start the anthem after this many seconds

float Noise() { return (float)rand() / (float)RAND_MAX * 2.0f - 1.0f; }
float Rand01() { return (float)rand() / (float)RAND_MAX; }
float Clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
float Midi(float m) { return 440.0f * powf(2.0f, (m - 69.0f) / 12.0f); }

using Buf = std::vector<float>;

Buf Make(float seconds) { return Buf((size_t)(seconds * SR), 0.0f); }

Sound Build(const Buf& s, const std::string& exportPath = "")
{
    std::vector<short> d(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        float v = s[i] > 1.0f ? 1.0f : (s[i] < -1.0f ? -1.0f : s[i]);
        d[i] = (short)(v * 32000.0f);
    }
    Wave w;
    w.frameCount = (unsigned int)d.size();
    w.sampleRate = SR;
    w.sampleSize = 16;
    w.channels = 1;
    w.data = d.data();
    if (!exportPath.empty()) ExportWave(w, exportPath.c_str());
    return LoadSoundFromWave(w);
}

void Normalize(Buf& s, float peak)
{
    float m = 1e-6f;
    for (float v : s) m = fmaxf(m, fabsf(v));
    for (float& v : s) v *= peak / m;
}

// Gentle saturation keeps big crowd peaks from clipping harshly
void SoftClip(Buf& s)
{
    for (float& v : s) v = tanhf(v);
}

// Crossfade the tail into the head so the buffer loops seamlessly.
Buf MakeLoop(const Buf& s, float fadeSec)
{
    size_t f = (size_t)(fadeSec * SR);
    if (s.size() < 2 * f) return s;
    Buf out(s.begin(), s.end() - f);
    for (size_t i = 0; i < f; ++i) {
        float a = (float)i / f;
        out[i] = s[i] * a + s[s.size() - f + i] * (1.0f - a);
    }
    return out;
}

// ---------------------------------------------------------------------------
// DSP helpers
// ---------------------------------------------------------------------------

struct Biquad {
    float b0 = 0, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    static Biquad BandPass(float f, float q)
    {
        Biquad b;
        float w = TAU * f / SR, al = sinf(w) / (2.0f * q), a0 = 1.0f + al;
        b.b0 = al / a0;
        b.b2 = -al / a0;
        b.a1 = -2.0f * cosf(w) / a0;
        b.a2 = (1.0f - al) / a0;
        return b;
    }
    static Biquad LowPass(float f, float q = 0.707f)
    {
        Biquad b;
        float w = TAU * f / SR, al = sinf(w) / (2.0f * q), c = cosf(w), a0 = 1.0f + al;
        b.b0 = (1.0f - c) * 0.5f / a0;
        b.b1 = (1.0f - c) / a0;
        b.b2 = b.b0;
        b.a1 = -2.0f * c / a0;
        b.a2 = (1.0f - al) / a0;
        return b;
    }
    static Biquad HighPass(float f, float q = 0.707f)
    {
        Biquad b;
        float w = TAU * f / SR, al = sinf(w) / (2.0f * q), c = cosf(w), a0 = 1.0f + al;
        b.b0 = (1.0f + c) * 0.5f / a0;
        b.b1 = -(1.0f + c) / a0;
        b.b2 = b.b0;
        b.a1 = -2.0f * c / a0;
        b.a2 = (1.0f - al) / a0;
        return b;
    }
    float Process(float x)
    {
        float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

void Filter(Buf& s, Biquad f)
{
    for (float& v : s) v = f.Process(v);
}

// Freeverb-style reverb: a big open stadium.
void Reverb(Buf& s, float wet, float room = 0.86f, float damp = 0.35f)
{
    const int combLen[8] = {558, 594, 638, 678, 711, 745, 778, 808};
    const int apLen[4] = {278, 220, 170, 112};
    std::vector<float> comb[8], ap[4];
    int ci[8] = {0}, ai[4] = {0};
    float store[8] = {0};
    for (int k = 0; k < 8; ++k) comb[k].assign(combLen[k] * 2, 0.0f);   // x2: bigger space
    for (int k = 0; k < 4; ++k) ap[k].assign(apLen[k], 0.0f);
    // add a reverb tail
    size_t tail = (size_t)(1.2f * SR);
    s.resize(s.size() + tail, 0.0f);
    Biquad pre = Biquad::HighPass(180.0f);
    for (size_t i = 0; i < s.size(); ++i) {
        float in = pre.Process(s[i]) * 0.03f;
        float out = 0;
        for (int k = 0; k < 8; ++k) {
            std::vector<float>& b = comb[k];
            float y = b[ci[k]];
            store[k] = y * (1.0f - damp) + store[k] * damp;
            b[ci[k]] = in + store[k] * room;
            if (++ci[k] >= (int)b.size()) ci[k] = 0;
            out += y;
        }
        for (int k = 0; k < 4; ++k) {
            std::vector<float>& b = ap[k];
            float bo = b[ai[k]];
            b[ai[k]] = out + bo * 0.5f;
            out = bo - out;
            if (++ai[k] >= (int)b.size()) ai[k] = 0;
        }
        s[i] = s[i] * (1.0f - wet * 0.5f) + out * wet;
    }
}

// ---------------------------------------------------------------------------
// Basic effects
// ---------------------------------------------------------------------------

Buf Thump(float dur, float f0, float f1, float noiseAmt, float decay)
{
    Buf s = Make(dur);
    float phase = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        float t = (float)i / SR;
        float f = f1 + (f0 - f1) * expf(-t * 30.0f);
        phase += TAU * f / SR;
        s[i] = (sinf(phase) * 0.9f + Noise() * noiseAmt * expf(-t * 90.0f)) * expf(-t * decay);
    }
    return s;
}

Buf WhistleWave(float dur)
{
    Buf s = Make(dur);
    float phase = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        float t = (float)i / SR;
        float f = 2850.0f + 60.0f * sinf(TAU * 7.0f * t);
        phase += TAU * f / SR;
        float trill = 0.65f + 0.35f * sinf(TAU * 32.0f * t);
        float env = fminf(1.0f, t / 0.015f) * fminf(1.0f, (dur - t) / 0.06f);
        s[i] = (sinf(phase) + 0.25f * sinf(phase * 2.0f) + 0.05f * Noise()) * trill * env * 0.45f;
    }
    return s;
}

Buf Clang()
{
    Buf s = Make(0.6f);
    const float f[3] = {523.0f, 1307.0f, 2153.0f};
    for (size_t i = 0; i < s.size(); ++i) {
        float t = (float)i / SR;
        float v = 0;
        for (int k = 0; k < 3; ++k) v += sinf(TAU * f[k] * t) * expf(-t * (6.0f + k * 4.0f)) / (1.0f + k);
        s[i] = v * 0.45f + Noise() * 0.3f * expf(-t * 120.0f);
    }
    return s;
}

// ---------------------------------------------------------------------------
// Stadium building blocks
// ---------------------------------------------------------------------------

// Big ultras bass drum (one hit)
void AddDrum(Buf& s, float t0, float gain)
{
    size_t i0 = (size_t)(t0 * SR);
    size_t len = (size_t)(0.7f * SR);
    float phase = 0;
    Biquad skin = Biquad::BandPass(180.0f, 1.0f);
    float g = gain * (0.85f + 0.3f * Rand01());
    for (size_t k = 0; k < len && i0 + k < s.size(); ++k) {
        float t = (float)k / SR;
        float f = 52.0f * (1.0f + 1.4f * expf(-t / 0.025f));
        phase += TAU * f / SR;
        float body = sinf(phase) * expf(-t / 0.28f);
        float thwack = skin.Process(Noise()) * expf(-t / 0.035f) * 2.0f;
        float click = Noise() * expf(-t / 0.004f) * 0.3f;
        s[i0 + k] += (body + thwack + click) * g;
    }
}

// Many people clapping once (slightly out of sync)
void AddClap(Buf& s, float t0, float gain, int people = 40)
{
    for (int p = 0; p < people; ++p) {
        size_t i0 = (size_t)((t0 + Rand01() * 0.04f) * SR);
        float g = gain * (0.4f + 0.6f * Rand01()) / sqrtf((float)people) * 3.0f;
        for (size_t k = 0; k < 220 && i0 + k < s.size(); ++k) s[i0 + k] += Noise() * expf(-(float)k / 45.0f) * g;
    }
}

// Continuous applause between t0 and t1
void AddApplause(Buf& s, float t0, float t1, float density, float gain)
{
    size_t a = (size_t)(t0 * SR), b = std::min(s.size(), (size_t)(t1 * SR));
    for (size_t i = a; i < b; ++i) {
        if (Rand01() < density / SR) {
            float t = (float)i / SR;
            float fade = fminf(1.0f, (t - t0) / 0.3f) * fminf(1.0f, (t1 - t) / 1.0f);
            int len = 150 + rand() % 150;
            float g = (0.3f + 0.7f * Rand01()) * gain * fade;
            for (int k = 0; k < len && i + k < s.size(); ++k) s[i + k] += Noise() * g * expf(-k / 45.0f);
        }
    }
}

// Background babble: band-limited noise with slow random level changes
void AddBabble(Buf& s, float gain, float brightness, std::function<float(float)> env)
{
    Biquad lp = Biquad::LowPass(600.0f + 2200.0f * brightness);
    Biquad bp1 = Biquad::BandPass(320.0f, 1.0f), bp2 = Biquad::BandPass(1000.0f, 1.4f);
    float mod = 0.7f, modT = 0.7f;
    for (size_t i = 0; i < s.size(); ++i) {
        if (i % 700 == 0) modT = 0.55f + 0.45f * Rand01();
        mod += (modT - mod) * 0.003f;
        float x = Noise();
        float v = lp.Process(x) * 0.7f + bp1.Process(x) * 0.8f + bp2.Process(x) * 0.5f * brightness;
        s[i] += v * mod * gain * env((float)i / SR);
    }
}

// Fans whistling (fingers in the mouth)
void AddFanWhistles(Buf& s, float t0, float t1, int count, float gain)
{
    for (int w = 0; w < count; ++w) {
        float a = t0 + Rand01() * (t1 - t0 - 0.6f);
        float len = 0.4f + Rand01() * 0.8f;
        float f0 = 1800.0f + Rand01() * 1400.0f, slide = (Rand01() - 0.4f) * 600.0f;
        float phase = 0;
        size_t i0 = (size_t)(a * SR), n = (size_t)(len * SR);
        for (size_t k = 0; k < n && i0 + k < s.size(); ++k) {
            float t = (float)k / SR, u = t / len;
            phase += TAU * (f0 + slide * u) / SR;
            float env = fminf(1.0f, t / 0.03f) * fminf(1.0f, (len - t) / 0.08f);
            s[i0 + k] += (sinf(phase) + Noise() * 0.15f) * env * gain;
        }
    }
}

// ---------------------------------------------------------------------------
// Singing / shouting crowd
// ---------------------------------------------------------------------------

enum Vowel { V_A, V_E, V_I, V_O, V_U, V_COUNT };
const float kFormants[V_COUNT][3] = {
    {730, 1090, 2440},   // A  "ah"
    {530, 1840, 2480},   // E  "eh"
    {300, 2200, 2900},   // I  "ee"
    {520, 850, 2400},    // O  "oh"
    {320, 800, 2240},    // U  "oo"
};

struct Syl {
    float t0, t1;   // seconds
    float f0, f1;   // pitch at start / end (glide)
    Vowel v;
    char cons;      // consonant at the onset: 0, 'h', 'k', 't', 's', 'f', 'n'
    float accent;   // loudness
};

// Dozens of untrained, shouting voices. Each voice has its own pitch, timing, drift and loudness;
// the onset of every syllable scoops up into the note like real shouting.
void AddCrowdVoices(Buf& s, const std::vector<Syl>& syls, int voices, float gain, float breath = 0.25f)
{
    size_t n = s.size();
    std::vector<Buf> dry(V_COUNT, Buf(n, 0.0f));
    Buf cons(n, 0.0f);

    for (int v = 0; v < voices; ++v) {
        float detune = powf(2.0f, (Rand01() - 0.5f) * 0.9f / 12.0f);                // +-45 cents: crowds are sloppy
        float octave = Rand01() < 0.12f ? 2.0f : (Rand01() < 0.25f ? 0.5f : 1.0f);   // a few kids / low voices
        float lateness = Rand01() * 0.09f - 0.02f;
        float amp = 0.4f + 0.6f * Rand01();
        float drift = 0, driftV = 0;
        float phase = Rand01();
        for (const Syl& sy : syls) {
            float a = sy.t0 + lateness + (Rand01() - 0.5f) * 0.03f;
            float b = sy.t1 + lateness * 0.5f + (Rand01() - 0.5f) * 0.05f;
            float rel = 0.09f;
            size_t i0 = (size_t)fmaxf(0.0f, a * SR), i1 = std::min(n, (size_t)((b + rel) * SR));
            Buf& out = dry[sy.v];
            for (size_t i = i0; i < i1; ++i) {
                float t = (float)i / SR;
                float u = Clamp01((t - a) / fmaxf(0.01f, b - a));
                float f = sy.f0 * powf(sy.f1 / sy.f0, u) * detune * octave;
                f *= 1.0f - 0.14f * expf(-(t - a) / 0.045f);   // scoop up into the note
                if ((i & 63) == 0) { driftV += (Noise() * 0.002f - drift * 0.01f); drift += driftV; drift = fmaxf(-0.03f, fminf(0.03f, drift)); }
                f *= 1.0f + drift;
                phase += f / SR;
                phase -= floorf(phase);
                float env = fminf(1.0f, (t - a) / 0.03f);
                if (t > b) env *= fmaxf(0.0f, 1.0f - (t - b) / rel);
                // buzzy glottal-ish source: saw plus a bit of pulse, plus breath
                float src = (2.0f * phase - 1.0f) * 0.8f + (phase < 0.3f ? 0.4f : -0.17f) + Noise() * breath;
                out[i] += src * env * amp * sy.accent;
            }
            // consonant burst at the onset
            if (sy.cons && v % 3 == 0) {
                float cl = sy.cons == 's' || sy.cons == 'f' ? 0.09f : (sy.cons == 'h' ? 0.06f : 0.025f);
                size_t c0 = (size_t)fmaxf(0.0f, (a - cl * 0.7f) * SR), cn = (size_t)(cl * SR);
                for (size_t k = 0; k < cn && c0 + k < n; ++k) {
                    float t = (float)k / SR;
                    cons[c0 + k] += Noise() * sinf(3.14159f * t / cl) * amp * sy.accent * (sy.cons == 'n' ? 0.2f : 0.9f);
                }
            }
        }
    }

    float norm = gain * 4.0f / sqrtf((float)voices);
    for (int vw = 0; vw < V_COUNT; ++vw) {
        Biquad f1 = Biquad::BandPass(kFormants[vw][0], 5.0f), f2 = Biquad::BandPass(kFormants[vw][1], 7.0f),
               f3 = Biquad::BandPass(kFormants[vw][2], 9.0f), body = Biquad::LowPass(3500.0f);
        for (size_t i = 0; i < n; ++i) {
            float x = body.Process(dry[vw][i]);
            s[i] += (f1.Process(x) * 1.4f + f2.Process(x) * 0.9f + f3.Process(x) * 0.35f + x * 0.04f) * norm;
        }
    }
    Biquad sib = Biquad::BandPass(4200.0f, 1.2f), hh = Biquad::BandPass(1800.0f, 0.8f);
    for (size_t i = 0; i < n; ++i) s[i] += (sib.Process(cons[i]) * 0.6f + hh.Process(cons[i]) * 0.4f) * norm * 0.7f;
}

// ---------------------------------------------------------------------------
// Terrace chants (original), written as syllables on a beat grid
// ---------------------------------------------------------------------------

struct ChantNote {
    const char* text;   // just for reading the source
    Vowel v;
    char cons;
    float midi;         // 0 = rest / drum-only beat
    float beats;
    float accent;
    bool drum;          // big drum on this syllable
    bool clap;
};

Buf MakeChant(const std::vector<ChantNote>& line, float bpm, int repeats, int voices, float extraDrumEvery = 0)
{
    float beat = 60.0f / bpm;
    float lineBeats = 0;
    for (const ChantNote& c : line) lineBeats += c.beats;
    float dur = lineBeats * beat * repeats + 0.8f;
    Buf s = Make(dur);
    AddBabble(s, 0.06f, 0.3f, [&](float t) { return fminf(1.0f, t / 0.5f) * fminf(1.0f, (dur - t) / 0.6f); });

    std::vector<Syl> syls;
    float t = 0.4f;
    for (int r = 0; r < repeats; ++r) {
        for (const ChantNote& c : line) {
            float len = c.beats * beat;
            if (c.midi > 0) {
                float hold = c.beats <= 0.5f ? 0.8f : 0.88f;
                syls.push_back({t, t + len * hold, Midi(c.midi), Midi(c.midi), c.v, c.cons, c.accent});
            }
            if (c.drum) AddDrum(s, t, 0.7f);
            if (c.clap) AddClap(s, t, 0.5f);
            t += len;
        }
    }
    if (extraDrumEvery > 0)
        for (float d = 0.4f; d < t; d += extraDrumEvery * beat) AddDrum(s, d, 0.45f);

    AddCrowdVoices(s, syls, voices, 1.0f);
    Filter(s, Biquad::LowPass(5000.0f));
    Reverb(s, 0.45f);
    Normalize(s, 1.6f);
    SoftClip(s);
    Normalize(s, 0.85f);
    return s;
}

// A big shouted reaction ("YEAH!", "OOOH", "AAAH")
Buf MakeReaction(float dur, const std::vector<Syl>& shout, int voices, float roar, float applauseFrom, float applause,
                 int whistles = 0, float drumsFrom = -1)
{
    Buf s = Make(dur);
    AddBabble(s, roar * 0.35f, 1.0f, [&](float t) { return fminf(1.0f, t / 0.12f) * expf(-t * 0.35f) * fminf(1.0f, (dur - t) / 0.6f); });
    AddCrowdVoices(s, shout, voices, 1.3f, 0.45f);
    if (applause > 0) AddApplause(s, applauseFrom, dur, 1400.0f, applause);
    if (whistles > 0) AddFanWhistles(s, 0.6f, dur, whistles, 0.025f);
    if (drumsFrom >= 0)
        for (float d = drumsFrom; d < dur - 0.4f; d += 0.25f) AddDrum(s, d, 0.6f);
    Filter(s, Biquad::LowPass(5500.0f));
    Reverb(s, 0.4f);
    Normalize(s, 1.5f);
    SoftClip(s);
    Normalize(s, 0.9f);
    return s;
}

// ---------------------------------------------------------------------------
// Optional real recordings from a "sounds" folder
// ---------------------------------------------------------------------------

std::vector<std::string> SoundDirs()
{
    std::vector<std::string> dirs;
    dirs.push_back(std::string(GetApplicationDirectory()) + "sounds");
    dirs.push_back("sounds");
    return dirs;
}

bool LoadUserSound(const char* name, Sound& out)
{
    const char* exts[] = {".wav", ".ogg", ".mp3", ".flac"};
    for (const std::string& d : SoundDirs()) {
        for (const char* e : exts) {
            std::string p = d + "/" + name + e;
            if (FileExists(p.c_str())) {
                out = LoadSound(p.c_str());
                if (out.frameCount > 0) {
                    TraceLog(LOG_INFO, "SFX: using recording %s", p.c_str());
                    return true;
                }
            }
        }
    }
    return false;
}

bool LoadUserLoop(const char* name, Loop& out)
{
    const char* exts[] = {".ogg", ".mp3", ".wav", ".flac"};
    for (const std::string& d : SoundDirs()) {
        for (const char* e : exts) {
            std::string p = d + "/" + name + e;
            if (FileExists(p.c_str())) {
                Music m = LoadMusicStream(p.c_str());
                if (m.frameCount > 0) {
                    m.looping = true;
                    out.music = true;
                    out.m = m;
                    TraceLog(LOG_INFO, "SFX: streaming recording %s", p.c_str());
                    return true;
                }
            }
        }
    }
    return false;
}

void LoadUserChants(std::vector<Sound>& out, std::vector<bool>& anthem)
{
    for (const std::string& d : SoundDirs()) {
        if (!DirectoryExists(d.c_str())) continue;
        FilePathList files = LoadDirectoryFilesEx(d.c_str(), ".wav;.ogg;.mp3;.flac", false);
        for (unsigned int i = 0; i < files.count; ++i) {
            const char* fn = GetFileName(files.paths[i]);
            if (strncmp(fn, "chant", 5) == 0 || strncmp(fn, "Chant", 5) == 0) {
                Sound snd = LoadSound(files.paths[i]);
                if (snd.frameCount > 0) {
                    out.push_back(snd);
                    anthem.push_back(strstr(fn, "huh") != nullptr || strstr(fn, "HUH") != nullptr);
                    TraceLog(LOG_INFO, "SFX: using chant %s", files.paths[i]);
                }
            }
        }
        UnloadDirectoryFiles(files);
        if (!out.empty()) return;
    }
}

// Crowd sounds take a few seconds to synthesise, so they are cached as WAV files next to
// the executable after the first run. Bump the version when the synthesis changes.
constexpr const char* kCacheVersion = "v3";

Sound Cached(const char* name, const std::function<Buf()>& gen)
{
    std::string dir = std::string(GetApplicationDirectory()) + "cache";
    std::string path = dir + "/" + name + "_" + kCacheVersion + ".wav";
    if (FileExists(path.c_str())) {
        Sound snd = LoadSound(path.c_str());
        if (snd.frameCount > 0) return snd;
    }
    if (!DirectoryExists(dir.c_str())) MakeDirectory(dir.c_str());
    return Build(gen(), path);
}

// user recording if present, otherwise cached synthesis
Sound Crowd(const char* name, const std::function<Buf()>& gen)
{
    Sound s;
    if (LoadUserSound(name, s)) return s;
    return Cached(name, gen);
}

void PlayReaction(Sound& s, float vol, float duck)
{
    if (!gReady || !gCrowdOn) return;
    SetSoundVolume(s, vol);
    SetSoundPitch(s, 1.0f);
    PlaySound(s);
    gReactionDuck = duck;
    if (gCurrentChant >= 0 && !gIsAnthem[gCurrentChant]) gChantVol = fminf(gChantVol, 0.2f);
}

void StartChant(int i)
{
    if (gCurrentChant >= 0) StopSound(gChants[gCurrentChant]);
    gCurrentChant = i;
    gChantVol = 0.85f;
    SetSoundVolume(gChants[i], gChantVol);
    PlaySound(gChants[i]);
    TraceLog(LOG_INFO, "SFX: crowd starts %s %d", gIsAnthem[i] ? "HUH thunderclap" : "song", i);
}

int PickChant()
{
    std::vector<int> anthems, songs;
    for (int i = 0; i < (int)gChants.size(); ++i) (gIsAnthem[i] ? anthems : songs).push_back(i);
    if (!anthems.empty() && (songs.empty() || Rand01() < 0.4f)) return anthems[rand() % anthems.size()];
    return songs[rand() % songs.size()];
}

} // namespace

namespace sfx {

void Init()
{
    if (!IsAudioDeviceReady()) return;
    gKick = Build(Thump(0.14f, 140.0f, 55.0f, 0.6f, 32.0f));
    gBounce = Build(Thump(0.09f, 110.0f, 60.0f, 0.2f, 45.0f));
    gCatch = Build(Thump(0.10f, 90.0f, 70.0f, 0.8f, 40.0f));
    gPost = Build(Clang());
    gWhistleShort = Build(WhistleWave(0.32f));
    gWhistleLong = Build(WhistleWave(0.9f));

    // --- background murmur (loops): babble plus the odd individual shout ---
    if (!LoadUserLoop("crowd", gMurmur)) gMurmur.s = Cached("crowd", [] {
        Buf m = Make(9.0f);
        AddBabble(m, 0.5f, 0.2f, [](float) { return 1.0f; });
        std::vector<Syl> shouts;
        for (int k = 0; k < 7; ++k) {
            float t = 0.5f + Rand01() * 7.5f;
            Vowel v = (Vowel)(rand() % V_COUNT);
            float f = Midi(52.0f + Rand01() * 10.0f);
            shouts.push_back({t, t + 0.25f + Rand01() * 0.4f, f, f * 0.9f, v, "hkt"[rand() % 3], 0.6f});
        }
        AddCrowdVoices(m, shouts, 3, 0.5f, 0.4f);
        AddApplause(m, 3.0f, 4.0f, 60.0f, 0.15f);
        Reverb(m, 0.35f);
        m = MakeLoop(m, 1.5f);
        Normalize(m, 0.6f);
        return m;
    });

    // --- excitement (loops): sustained roar that swells, drum pounding ---
    if (!LoadUserLoop("excite", gExcite)) gExcite.s = Cached("excite", [] {
        Buf e = Make(8.0f);
        AddBabble(e, 0.3f, 1.0f, [](float t) { return 0.8f + 0.2f * sinf(t * 1.3f); });
        std::vector<Syl> roar;
        for (int k = 0; k < 4; ++k) {
            float t = k * 2.0f;
            roar.push_back({t, t + 2.2f, Midi(57.0f + (k % 2) * 2.0f), Midi(59.0f + (k % 2) * 2.0f), V_A, 0, 0.9f});
        }
        AddCrowdVoices(e, roar, 40, 0.8f, 0.5f);
        for (float d = 0.0f; d < 8.0f; d += 0.5f) AddDrum(e, d, 0.55f);   // ultras drum keeps the pace
        Reverb(e, 0.4f);
        e = MakeLoop(e, 1.5f);
        Normalize(e, 1.4f);
        SoftClip(e);
        Normalize(e, 0.75f);
        return e;
    });

    // --- reactions ---
    gGoal = Crowd("goal", [] {   // "YEEEAAAH!" then applause and frantic drums
        return MakeReaction(5.5f,
                                   {{0.0f, 0.5f, Midi(62), Midi(66), V_E, 'h', 1.0f},
                                    {0.45f, 3.4f, Midi(66), Midi(60), V_A, 0, 1.0f},
                                    {3.3f, 5.0f, Midi(59), Midi(55), V_A, 0, 0.6f}},
                                   60, 0.9f, 1.2f, 0.9f, 6, 2.0f); });
    gAwayGoal = Crowd("awaygoal", [] {   // deflated groan, then whistles of disapproval
        return MakeReaction(3.5f, {{0.0f, 2.0f, Midi(55), Midi(47), V_O, 0, 0.8f}}, 45, 0.35f, 99.0f, 0.0f, 18); });
    gGroan = Crowd("groan", [] {   // near miss: "OOOOOH"
        return MakeReaction(2.6f, {{0.0f, 0.35f, Midi(57), Midi(61), V_O, 'h', 0.9f}, {0.35f, 1.9f, Midi(61), Midi(52), V_O, 0, 1.0f}},
                                    55, 0.5f, 99.0f, 0.0f); });
    gRelief = Crowd("relief", [] {   // danger cleared: relieved "AAAAH" + applause
        return MakeReaction(3.0f, {{0.0f, 1.3f, Midi(64), Midi(55), V_A, 'h', 1.0f}}, 55, 0.6f, 0.8f, 0.7f); });

    // --- terrace chants: real recordings if present, otherwise our own songs ---
    LoadUserChants(gChants, gIsAnthem);
    if (gChants.empty()) {
        // 1) "SCHWEI-NE!  boom boom boom" - shouted, with the big drum
        gChants.push_back(Cached("chant_schweine", [] { return MakeChant({{"SCHWEI", V_A, 's', 59, 1, 1.0f, true, false},
                                           {"NE", V_E, 'n', 55, 1, 0.9f, true, false},
                                           {"", V_A, 0, 0, 0.5f, 0, true, false},
                                           {"", V_A, 0, 0, 0.5f, 0, true, false},
                                           {"", V_A, 0, 0, 1, 0, true, false}},
                                          118.0f, 6, 60); }));
        // 2) "HEY! clap clap clap  HEY! clap clap clap ... SCHWEINS - F - C!"
        gChants.push_back(Cached("chant_hey", [] { return MakeChant({{"HEY", V_E, 'h', 60, 1, 1.0f, true, false},
                                           {"", V_A, 0, 0, 0.5f, 0, false, true},
                                           {"", V_A, 0, 0, 0.5f, 0, false, true},
                                           {"", V_A, 0, 0, 1, 0, false, true},
                                           {"HEY", V_E, 'h', 62, 1, 1.0f, true, false},
                                           {"", V_A, 0, 0, 0.5f, 0, false, true},
                                           {"", V_A, 0, 0, 0.5f, 0, false, true},
                                           {"", V_A, 0, 0, 1, 0, false, true},
                                           {"SCHWEINS", V_A, 's', 60, 1, 1.0f, true, false},
                                           {"EFF", V_E, 0, 60, 1, 0.9f, true, false},
                                           {"CEE", V_I, 't', 57, 2, 1.0f, true, false}},
                                          124.0f, 3, 60); }));
        // 3) a sung "oh-oh" terrace anthem with the drum on every beat
        gChants.push_back(Cached("chant_oh", [] { return MakeChant({{"OH", V_O, 0, 55, 1, 0.9f, true, false},
                                           {"OH", V_O, 'h', 59, 1, 0.9f, true, false},
                                           {"OH", V_O, 'h', 62, 1.5f, 1.0f, true, false},
                                           {"OH", V_O, 'h', 60, 0.5f, 0.8f, false, false},
                                           {"OH", V_O, 'h', 59, 1, 0.9f, true, false},
                                           {"OH", V_O, 'h', 57, 1, 0.9f, true, false},
                                           {"OH", V_O, 'h', 55, 2, 1.0f, true, false},
                                           {"KICK", V_I, 'k', 59, 1, 1.0f, true, false},
                                           {"OFF", V_O, 0, 55, 1, 1.0f, true, false},
                                           {"KICK", V_I, 'k', 59, 1, 1.0f, true, false},
                                           {"OFF", V_O, 0, 55, 1, 1.0f, true, false}},
                                          108.0f, 2, 60); }));
    }
    gIsAnthem.resize(gChants.size(), false);   // synthesised songs are ordinary songs
    gReady = true;
}

void Shutdown()
{
    if (!gReady) return;
    Sound all[] = {gKick, gBounce, gCatch, gPost, gWhistleShort, gWhistleLong, gGoal, gAwayGoal, gGroan, gRelief};
    for (Sound& s : all) UnloadSound(s);
    gMurmur.Unload();
    gExcite.Unload();
    for (Sound& s : gChants) UnloadSound(s);
    gChants.clear();
    gIsAnthem.clear();
    gReady = false;
}

void Update(float dt)
{
    if (!gReady) return;
    for (size_t i = 0; i < gQueue.size();) {
        gQueue[i].delay -= dt;
        if (gQueue[i].delay <= 0) {
            PlaySound(gQueue[i].longWhistle ? gWhistleLong : gWhistleShort);
            gQueue.erase(gQueue.begin() + i);
        } else {
            ++i;
        }
    }

    if (!gCrowdOn) {
        if (gMurmur.Playing()) gMurmur.Stop();
        if (gExcite.Playing()) gExcite.Stop();
        if (gCurrentChant >= 0) StopSound(gChants[gCurrentChant]);
        gCurrentChant = -1;
        return;
    }

    gReactionDuck = fmaxf(0.0f, gReactionDuck - dt);
    float duck = gReactionDuck > 0 ? 0.35f : 1.0f;
    float tension = fmaxf(gAttack, gDanger * 0.8f);
    float chantDuck = (gCurrentChant >= 0) ? 0.5f : 1.0f;
    float targetExcite = (0.05f + 0.85f * tension * tension) * duck;
    float targetMurmur = (0.6f - 0.25f * tension) * duck * chantDuck;
    float k = fminf(1.0f, dt * 2.5f);
    gExciteVol += (targetExcite - gExciteVol) * k;
    gMurmurVol += (targetMurmur - gMurmurVol) * k;

    if (!gMurmur.Playing()) gMurmur.Play();
    if (!gExcite.Playing()) gExcite.Play();
    gMurmur.Update();
    gExcite.Update();
    gMurmur.Volume(gMurmurVol);
    gExcite.Volume(gExciteVol);
    if (!gExcite.music) gExcite.Pitch(0.97f + 0.08f * gAttack);   // keep real recordings at natural pitch

    // the anthem at its big moments
    if (gAnthemDelay >= 0) {
        gAnthemDelay -= dt;
        if (gAnthemDelay < 0) {
            std::vector<int> anthems;
            for (int i = 0; i < (int)gChants.size(); ++i) if (gIsAnthem[i]) anthems.push_back(i);
            if (!anthems.empty()) {
                StartChant(anthems[rand() % anthems.size()]);
                gNextChant = 45.0f + Rand01() * 15.0f;
            }
        }
    }

    // songs in the calm moments
    gNextChant -= dt;
    if (tension < 0.3f) gCalmTime += dt;
    else gCalmTime = 0;

    if (gCurrentChant >= 0) {
        Sound& c = gChants[gCurrentChant];
        if (!IsSoundPlaying(c)) {
            gCurrentChant = -1;
        } else if (gIsAnthem[gCurrentChant]) {
            // the thunderclap goes on whatever happens on the pitch; it only dips under a big reaction
            float target = gReactionDuck > 0 ? 0.45f : 0.9f;
            gChantVol += (target - gChantVol) * fminf(1.0f, dt * 2.0f);
            SetSoundVolume(c, gChantVol);
        } else {
            float target = tension > 0.5f ? 0.0f : 0.8f;
            gChantVol += (target - gChantVol) * fminf(1.0f, dt * (target < gChantVol ? 2.5f : 1.0f));
            SetSoundVolume(c, gChantVol);
            if (gChantVol < 0.02f) {
                StopSound(c);
                gCurrentChant = -1;
            }
        }
    } else if (gCalmTime > 4.0f && gNextChant <= 0 && gReactionDuck <= 0) {
        StartChant(PickChant());
        gNextChant = 20.0f + Rand01() * 15.0f;
    }
}

void Kick(float power)
{
    if (!gReady) return;
    SetSoundVolume(gKick, 0.35f + 0.65f * power);
    SetSoundPitch(gKick, 0.9f + 0.3f * power);
    PlaySound(gKick);
}

void Bounce(float power)
{
    if (!gReady) return;
    SetSoundVolume(gBounce, 0.15f + 0.5f * power);
    PlaySound(gBounce);
}

void Catch()
{
    if (gReady) PlaySound(gCatch);
}

void Post()
{
    if (gReady) PlaySound(gPost);
}

void Whistle(int count, bool longLast)
{
    if (!gReady) return;
    for (int i = 0; i < count; ++i) gQueue.push_back({i * 0.45f, longLast && i == count - 1});
}

void Anthem(float delay)
{
    gAnthemDelay = delay;
}

void SetCrowd(bool on)
{
    gCrowdOn = on;
    gAnthemDelay = -1.0f;
    if (on) {
        gCalmTime = 0;
        gNextChant = 8.0f + Rand01() * 8.0f;
    }
}

void SetCrowdMood(float attack, float danger)
{
    gAttack = attack;
    gDanger = danger;
}

void Goal() { PlayReaction(gGoal, 1.0f, 5.0f); }
void AwayGoal() { PlayReaction(gAwayGoal, 0.85f, 3.0f); }
void Groan() { PlayReaction(gGroan, 0.9f, 2.0f); }
void Relief() { PlayReaction(gRelief, 0.9f, 2.2f); }

} // namespace sfx
