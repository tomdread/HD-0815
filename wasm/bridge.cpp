/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (HD-0815), Tom Dread (WebAssembly bridge)
 * C ABI for running the HD-0815 engine inside a browser AudioWorklet. No JUCE. */
#include "Engine.h"
#include "Presets.h"
#include <cstdio>
#include <cstring>
#include <cmath>

using namespace pk;
#define API(name) extern "C" __attribute__((export_name("hd0815_" #name)))

namespace
{
template <typename T> T clampI(T v, T a, T b) { return v < a ? a : (v > b ? b : v); }
bool voiceKnob(int p) { return p >= 0 && p < P_VOICES_END && p % NVK >= KNOB0 && p % NVK < KNOB0 + NKNOB; }
} // namespace

struct State {
    Engine dsp;
    Pattern factory[NPATTERN];
    Transport clock;
    float sr = 48000.0f;
    int kit = 0;
    bool training = false;
    bool rec = false;
    uint32_t rev = 1;            /* bumped on every pattern edit, so the page refreshes its step keys */
    char speech[192] = {};
    int shiftWindow = 0;

    bool explain(const char *msg)
    {
        if (training) std::snprintf(speech, sizeof speech, "%s", msg);
        return training;
    }
    void run(bool start)
    {
        if (start && !clock.playing) clock.ppq = 0;
        clock.playing = start;
    }
    void render(float *l, float *r, int n)
    {
        clock.bpm = bpmOf(dsp.param(P_TEMPO));
        dsp.process(l, r, n, clock);
        if (clock.playing) clock.ppq += n * clock.bpm / (60.0 * sr);
    }
    Pattern *pattern(int i) { return i >= 0 && i < NPATTERN ? &dsp.patterns[i] : nullptr; }
    /* a hit recorded while the sequencer runs: on the nearest step of the track as it plays now (as the plugin) */
    void recordHit(int v)
    {
        Pattern &pat = dsp.patterns[dsp.activePattern()];
        const Track &tk = pat.t[v];
        const double Mb = (pat.master < 1 ? 1 : pat.master) * 0.25;
        const double d = 0.25 / SPEED[clampI((int)tk.speed, 0, NSPEED - 1)];
        const long long c = (long long)std::floor(clock.ppq / Mb);
        long long j = (long long)std::floor((clock.ppq - (double)c * Mb) / d + 0.5);
        const long long per = (long long)std::ceil(Mb / d - 1e-9);
        const bool next = j >= per;
        pat.s[v][trackIndex(tk, next ? 0 : j, next ? c + 1 : c, v)].on = true;
        ++rev;
    }
    void recordKnob(int p, float v)
    {
        const int voice = p / NVK, knob = p % NVK - KNOB0;
        const int s = dsp.stepNow[voice].load();
        if (s < 0 || s >= NSTEP) return;
        dsp.patterns[dsp.activePattern()].s[voice][s].lock[knob] = Step::enc(v);
        ++rev;
    }
};

/* ---------------------------------------------------------------------------------------- lifetime */
API(load_kit) void loadKit(State *s, int i);

API(new) State *create(float sr)
{
    auto s = new (malloc(sizeof(State))) State();
    s->sr = sr >= 8000 && sr <= 384000 ? sr : 48000;
    s->dsp.prepare(s->sr);
    loadFactoryPatterns(s->dsp.patterns);
    for (int i = 0; i < NPATTERN; ++i) s->factory[i] = s->dsp.patterns[i];
    loadKit(s, 0);
    return s;
}
API(free) void destroy(State *s)
{
    if (s) { s->~State(); free(s); }
}

/* -------------------------------------------------------------------------------------- parameters */
API(param_count) int paramCount(State *) { return NPARAM; }
API(get_param) float getParam(State *s, int p) { return p >= 0 && p < NPARAM ? s->dsp.param(p) : 0; }
API(format_param) int format(State *s, int p, char *out, int cap)
{
    if (p < 0 || p >= NPARAM || cap <= 0) return 0;
    char value[48];
    paramText(p, s->dsp.param(p), value, sizeof value);
    std::snprintf(out, cap, "%s: %s", paramDef(p).name, value);
    return strlen(out);
}
API(touch_param) void touch(State *s, int p)
{
    if (s->training) format(s, p, s->speech, sizeof s->speech);
}
API(set_param) void setParam(State *s, int p, float v, int user)
{
    if (p < 0 || p >= NPARAM || !__builtin_isfinite(v)) return;
    if (user && s->training) return touch(s, p);
    v = v < 0 ? 0 : v > 1 ? 1 : v;
    s->dsp.setParam(p, v);
    if (user && s->rec && s->clock.playing && voiceKnob(p)) s->recordKnob(p, v);
}

/* ------------------------------------------------------------------------------------------- kits */
API(kit_count) int kitCount(State *) { return NFACTORY_KITS; }
API(kit_name) int kitName(State *, int i, char *out, int cap)
{
    if (i < 0 || i >= NFACTORY_KITS || cap <= 0) return 0;
    std::snprintf(out, cap, "%s", FACTORY_KITS[i].name);
    return strlen(out);
}
API(load_kit) void loadKit(State *s, int i)
{
    if (i < 0 || i >= NFACTORY_KITS || s->explain("Kit loads the switches, knobs and wobble of all four lanes")) return;
    float par[NPARAM];
    for (int p = 0; p < NPARAM; ++p) par[p] = s->dsp.param(p);
    applyKit(FACTORY_KITS[i], par);
    for (int p = 0; p < P_VOICES_END; ++p) s->dsp.setParam(p, par[p]);
    s->kit = i;
}

/* -------------------------------------------------------------------------------------- patterns */
API(pattern_name) int patternName(State *s, int i, char *out, int cap)
{
    Pattern *pat = s->pattern(i);
    if (!pat || cap <= 0) return 0;
    if (pat->name[0]) std::snprintf(out, cap, "%c%02d %s", 'A' + i / 16, i % 16 + 1, pat->name);
    else std::snprintf(out, cap, "%c%02d", 'A' + i / 16, i % 16 + 1);
    return strlen(out);
}
API(select_pattern) void selectPattern(State *s, int i)
{
    if (i < 0 || i >= NPATTERN || s->explain("Pattern picks one of 64 patterns, A01 to D16; it changes at the end of the bar")) return;
    s->dsp.setParam(P_PATTERN, valueOf(P_PATTERN, i));
}
API(reload_pattern) void reloadPattern(State *s, int i)
{
    if (!s->pattern(i) || s->explain("Reload restores this pattern as it came")) return;
    s->dsp.patterns[i] = s->factory[i];
    ++s->rev;
}
API(clear_pattern) void clearPattern(State *s, int i, int voice)
{
    Pattern *pat = s->pattern(i);
    if (!pat || s->explain(voice < 0 ? "Clear all empties all four lanes of this pattern" : "Clear lane empties this lane")) return;
    for (int v = 0; v < NVOICE; ++v)
        if (voice < 0 || voice == v) {
            for (auto &st : pat->s[v]) st = Step();
            pat->t[v] = Track();
        }
    if (voice < 0) pat->master = 16;
    ++s->rev;
}
API(copy_pattern) void copyPattern(State *s, int from, int to)
{
    if (!s->pattern(from) || !s->pattern(to) || from == to || s->explain("Copy puts this pattern into another slot")) return;
    s->dsp.patterns[to] = s->dsp.patterns[from];
    ++s->rev;
}
API(step_set) void stepSet(State *s, int i, int voice, int step, int on, int rat, int odds)
{
    Pattern *pat = s->pattern(i);
    if (!pat || voice < 0 || voice >= NVOICE || step < 0 || step >= NSTEP) return;
    if (s->explain("Step key sets or clears this step of the lane")) return;
    Step &st = pat->s[voice][step];
    st.on = on != 0;
    st.rat = (uint8_t)clampI(rat, 1, 5);
    st.odds = (uint8_t)clampI(odds, 0, NODDS - 1);
    ++s->rev;
}
/* knob -1: every lock of the step; value below 0: the lock cleared */
API(step_lock) void stepLock(State *s, int i, int voice, int step, int knob, float value)
{
    Pattern *pat = s->pattern(i);
    if (!pat || voice < 0 || voice >= NVOICE || step < 0 || step >= NSTEP || knob < -1 || knob >= NKNOB) return;
    Step &st = pat->s[voice][step];
    for (int k = 0; k < NKNOB; ++k)
        if (knob < 0 || knob == k) st.lock[k] = value < 0 || !__builtin_isfinite(value) ? 0 : Step::enc(value);
    ++s->rev;
}
API(track_set) void trackSet(State *s, int i, int voice, int last, int speed, int dir, int shuffle, int groove)
{
    Pattern *pat = s->pattern(i);
    if (!pat || voice < 0 || voice >= NVOICE) return;
    if (s->explain("Lane settings: length, rate, direction, swing and groove")) return;
    Track &t = pat->t[voice];
    t.last = (uint8_t)clampI(last, 1, NSTEP);
    t.speed = (uint8_t)clampI(speed, 0, NSPEED - 1);
    t.dir = (uint8_t)clampI(dir, 0, NDIR - 1);
    t.shuffle = (uint8_t)clampI(shuffle, 0, 15);
    t.groove = (uint8_t)clampI(groove, 0, NGROOVE - 1);
    ++s->rev;
}
API(set_master_len) void setMasterLen(State *s, int i, int len)
{
    Pattern *pat = s->pattern(i);
    if (!pat || s->explain("Master length: after it every lane starts again")) return;
    pat->master = (uint8_t)clampI(len, 1, 64);
    ++s->rev;
}

/* Master length, the name (20 bytes), four tracks (last, speed, dir, shuffle, groove), then 4 x 16 steps of
 * (on, ratchets, odds, eight lock bytes: 0 not locked, else 1 + knob * 254). */
constexpr int SNAP = 1 + 20 + NVOICE * 5 + NVOICE * NSTEP * (3 + NKNOB);
API(snapshot_size) int snapshotSize(State *) { return SNAP; }
API(pattern_snapshot) int snapshot(State *s, int i, uint8_t *out, int cap)
{
    Pattern *pat = s->pattern(i);
    if (!pat || cap < SNAP) return 0;
    uint8_t *o = out;
    *o++ = pat->master;
    std::memset(o, 0, 20);
    std::memcpy(o, pat->name, sizeof pat->name < 20 ? sizeof pat->name : 20);
    o += 20;
    for (const auto &t : pat->t) {
        *o++ = t.last;
        *o++ = t.speed;
        *o++ = t.dir;
        *o++ = t.shuffle;
        *o++ = t.groove;
    }
    for (const auto &lane : pat->s)
        for (const auto &st : lane) {
            *o++ = st.on;
            *o++ = st.rat;
            *o++ = st.odds;
            for (uint8_t l : st.lock) *o++ = l;
        }
    return SNAP;
}

/* ---------------------------------------------------------------------------------- performance */
API(set_run) void setRun(State *s, int on)
{
    if (!s->explain("Play starts and stops the four-lane sequencer")) s->run(on);
}
API(set_rec) void setRec(State *s, int on)
{
    if (!s->explain("Record writes tap keys and knob moves into the playing pattern")) s->rec = on != 0;
}
API(set_mute) void setMute(State *s, int mask)
{
    if (!s->explain("Mute silences a lane")) s->dsp.live.mute = (uint32_t)mask & 15u;
}
API(trigger) void trigger(State *s, int v, float velocity, int user)
{
    if (v < 0 || v >= NVOICE || !(velocity > 0)) return;
    if (user && s->training) {
        std::snprintf(s->speech, sizeof s->speech, "%d %s tap key, MIDI note %d, computer key %d", v + 1, VOICE_NAME[v],
                      VOICE_NOTE[v], v + 1);
        return;
    }
    Hit h;
    h.vel = velocity > 1 ? 1 : velocity;
    s->dsp.play(v, h);
    if (user && s->rec && s->clock.playing && !((s->dsp.live.mute >> v) & 1u)) s->recordHit(v);
}

/* ------------------------------------------------------------------------------- training mode */
API(set_training) void training(State *s, int on)
{
    s->training = on;
    std::snprintf(s->speech, sizeof s->speech, "Training Mode %s", on ? "on" : "off");
}
API(shift) void shift(State *s, int down)
{
    if (!down) return;
    if (s->shiftWindow > 0) {
        training(s, !s->training);
        s->shiftWindow = 0;
    } else s->shiftWindow = int(0.45f * s->sr);
}
API(sysex) int pending(State *s, int, int, int) { return s->speech[0] ? 0 : -1; }
API(announcement) int announce(State *s, char *out, int cap)
{
    if (cap <= 0) return 0;
    std::snprintf(out, cap, "%s", s->speech);
    s->speech[0] = 0;
    return strlen(out);
}

/* ---------------------------------------------------------------------------------------- audio */
struct Midi { int frame; uint8_t len, status, data1, data2; };
API(process) int process(State *s, float *l, float *r, int n, const Midi *events, int count, void *, int)
{
    if (s->shiftWindow > 0) s->shiftWindow -= n;
    int cursor = 0;
    for (int i = 0; i < count; ++i) {
        const auto &m = events[i];
        if (m.frame >= n || m.len < 3) continue;
        if (m.frame > cursor) {
            s->render(l + cursor, r + cursor, m.frame - cursor);
            cursor = m.frame;
        }
        const int kind = m.status & 240;
        if (kind == 144 && m.data2 > 0) {
            for (int v = 0; v < NVOICE; ++v)
                if (m.data1 == VOICE_NOTE[v]) trigger(s, v, m.data2 / 127.0f, 1);
        } else if (kind == 176 && m.data1 == 74) {
            s->dsp.live.cutoffShift = (m.data2 - 64.0f) / 127.0f;
        } else if (kind == 176 && (m.data1 == 120 || m.data1 == 123)) {
            s->run(false);
            s->dsp.live.cutoffShift = 0;
            s->dsp.reset();
        }
    }
    s->render(l + cursor, r + cursor, n - cursor);
    return 0;
}

/* 64 status bytes: run, active pattern, chosen pattern, training, kit, record, mute mask, gain reduction (dB x 10),
 * four step positions (255 stopped), four levels, the wobble (0..254), four trigger counters, three reserved, the
 * pattern revision (u32 LE), the tempo (BPM x 10, u16 LE), two reserved, then the 32 knobs as the voices play them. */
constexpr int STATUS = 64;
API(status_size) int statusSize(State *) { return STATUS; }
API(status) void status(State *s, uint8_t *out)
{
    std::memset(out, 0, STATUS);
    out[0] = s->clock.playing;
    out[1] = (uint8_t)s->dsp.activePattern();
    out[2] = (uint8_t)stepOf(P_PATTERN, s->dsp.param(P_PATTERN));
    out[3] = s->training;
    out[4] = (uint8_t)s->kit;
    out[5] = s->rec;
    out[6] = (uint8_t)s->dsp.live.mute;
    out[7] = (uint8_t)clampI((int)std::lround(s->dsp.reduction.load() * 10.0f), 0, 255);
    for (int v = 0; v < NVOICE; ++v) {
        const int st = s->dsp.stepNow[v].load();
        out[8 + v] = st < 0 ? 255 : (uint8_t)st;
        const float m = s->dsp.meter[v].load();
        out[12 + v] = (uint8_t)clampI((int)std::lround(m * 255.0f), 0, 255);
        out[17 + v] = (uint8_t)s->dsp.trigs[v].load();
        for (int k = 0; k < NKNOB; ++k)
            out[32 + v * NKNOB + k] = (uint8_t)clampI((int)std::lround(s->dsp.knobNow(v, k) * 255.0f), 0, 255);
    }
    out[16] = (uint8_t)clampI((int)std::lround((1.0f + s->dsp.lfoNow.load()) * 127.0f), 0, 254);
    for (int b = 0; b < 4; ++b) out[24 + b] = (uint8_t)(s->rev >> (8 * b));
    const int bpm10 = (int)std::lround(bpmOf(s->dsp.param(P_TEMPO)) * 10.0f);
    out[28] = (uint8_t)bpm10;
    out[29] = (uint8_t)(bpm10 >> 8);
}
