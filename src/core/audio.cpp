#include "audio.hpp"
#include "math_utils.hpp"
#include <SFML/Audio/SoundChannel.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

namespace yit {

namespace {

constexpr unsigned int kSampleRate = 22050u;
constexpr size_t kMaxPolyVoices = 24;

sf::SoundBuffer UploadMonoSamples(const std::vector<float>& rawSamples, float lpfAlpha, float gain) {
    const size_t n = rawSamples.size();
    std::vector<std::int16_t> pcm(n, 0);
    float lp = 0.0f;
    const float alpha = std::clamp(lpfAlpha, 0.05f, 1.0f);
    for (size_t i = 0; i < n; ++i) {
        lp = math::Lerp(lp, rawSamples[i], alpha);
        const float v = std::clamp(lp * gain, -0.96f, 0.96f);
        pcm[i] = static_cast<std::int16_t>(v * 31500.0f);
    }

    sf::SoundBuffer buf;
    const std::vector<sf::SoundChannel> monoMap{sf::SoundChannel::Mono};
    (void)buf.loadFromSamples(pcm.data(), pcm.size(), 1u, kSampleRate, monoMap);
    return buf;
}

float TriangleWave(float phase) {
    const float twoPi = math::TwoPi();
    float p = std::fmod(phase, twoPi);
    if (p < 0.0f) p += twoPi;
    const float norm = p / twoPi;
    return (norm < 0.5f) ? (-1.0f + 4.0f * norm) : (3.0f - 4.0f * norm);
}

float AdsrEnv(float tSec, float totalSec, float attackSec, float decaySec, float sustainLevel, float releaseSec) {
    if (tSec < 0.0f || tSec >= totalSec) return 0.0f;
    if (tSec < attackSec && attackSec > 0.0001f) {
        return tSec / attackSec;
    }
    const float tAfterAtk = tSec - attackSec;
    const float releaseStart = std::max(attackSec, totalSec - releaseSec);
    if (tSec >= releaseStart) {
        const float rem = (totalSec - tSec) / std::max(0.0001f, releaseSec);
        return std::clamp(rem, 0.0f, 1.0f) * sustainLevel;
    }
    if (tAfterAtk < decaySec && decaySec > 0.0001f) {
        const float d = tAfterAtk / decaySec;
        return math::Lerp(1.0f, sustainLevel, d);
    }
    return sustainLevel;
}

// Damped UI wood/soft-click tick (140Hz -> 360Hz, zero harsh square edge)
sf::SoundBuffer BuildSoftUiClick() {
    const float twoPi = math::TwoPi();
    const float dur = 0.048f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    float p1 = 0.0f;
    float p2 = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float u = t / dur;
        const float f = 190.0f + 175.0f * (1.0f - u);
        p1 += twoPi * f / static_cast<float>(kSampleRate);
        p2 += twoPi * (f * 1.5f) / static_cast<float>(kSampleRate);
        const float env = AdsrEnv(t, dur, 0.003f, 0.022f, 0.25f, 0.018f);
        const float body = 0.72f * std::sin(p1) + 0.28f * TriangleWave(p2);
        buf[i] = body * env;
    }
    return UploadMonoSamples(buf, 0.42f, 0.52f);
}

// Warm harmonic arpeggio chord (e.g. C5 -> E5 -> G5 for coins / payroll / heal)
sf::SoundBuffer BuildHarmonicArp(const std::vector<float>& freqs, float noteLenSec, float gapSec,
                                 float lpfAlpha, float gain, bool addFifthShimmer) {
    const float twoPi = math::TwoPi();
    const float total = static_cast<float>(freqs.size()) * gapSec + noteLenSec;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * total);
    std::vector<float> buf(n, 0.0f);

    for (size_t idx = 0; idx < freqs.size(); ++idx) {
        const float startT = static_cast<float>(idx) * gapSec;
        const float f = freqs[idx];
        float p1 = 0.0f;
        float p2 = 0.0f;
        float p3 = 0.0f;
        for (size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
            const float localT = t - startT;
            if (localT < 0.0f || localT > noteLenSec) continue;
            p1 += twoPi * f / static_cast<float>(kSampleRate);
            p2 += twoPi * (f * 2.0f) / static_cast<float>(kSampleRate);
            p3 += twoPi * (f * 1.498f) / static_cast<float>(kSampleRate);
            const float env = AdsrEnv(localT, noteLenSec, 0.008f, 0.08f, 0.35f, noteLenSec * 0.45f);
            const float tone = 0.68f * std::sin(p1) + 0.22f * std::sin(p2) +
                               (addFifthShimmer ? 0.14f * TriangleWave(p3) : 0.08f * TriangleWave(p2));
            buf[i] += tone * env * 0.6f;
        }
    }
    return UploadMonoSamples(buf, lpfAlpha, gain);
}

// Door latch click + gentle damped air whoosh
sf::SoundBuffer BuildDoorSound() {
    const float twoPi = math::TwoPi();
    const float dur = 0.18f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    std::mt19937 rng(0x51A7C491u);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    float pLatch = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float noise = dist(rng);
        pLatch += twoPi * (t < 0.035f ? 280.0f : 120.0f) / static_cast<float>(kSampleRate);
        const float latch = (t < 0.045f) ? std::sin(pLatch) * AdsrEnv(t, 0.045f, 0.003f, 0.02f, 0.2f, 0.02f) : 0.0f;
        const float whooshEnv = (t >= 0.03f) ? AdsrEnv(t - 0.03f, dur - 0.03f, 0.02f, 0.05f, 0.35f, 0.07f) : 0.0f;
        buf[i] = latch * 0.7f + noise * whooshEnv * 0.45f;
    }
    return UploadMonoSamples(buf, 0.32f, 0.54f);
}

// Low non-jarring thud / collision impact
sf::SoundBuffer BuildSoftImpact() {
    const float twoPi = math::TwoPi();
    const float dur = 0.26f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    std::mt19937 rng(0x2299AA33u);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    float p = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float u = t / dur;
        const float f = 145.0f * std::exp(-4.0f * u) + 48.0f;
        p += twoPi * f / static_cast<float>(kSampleRate);
        const float env = AdsrEnv(t, dur, 0.004f, 0.09f, 0.22f, 0.12f);
        const float noise = dist(rng) * std::exp(-9.0f * u);
        buf[i] = (0.78f * std::sin(p) + 0.25f * noise) * env;
    }
    return UploadMonoSamples(buf, 0.24f, 0.48f);
}

// Gentle two-note amber/thermal alert chime (non-jarring warm triangle)
sf::SoundBuffer BuildSoftAlert() {
    return BuildHarmonicArp({392.0f, 329.63f}, 0.14f, 0.10f, 0.34f, 0.46f, false);
}

// Mechanical circuit breaker clack + brief low relay drop
sf::SoundBuffer BuildBreakerSnap() {
    const float twoPi = math::TwoPi();
    const float dur = 0.16f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    std::mt19937 rng(0x99887766u);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    float p = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float f = (t < 0.025f) ? 340.0f : 95.0f;
        p += twoPi * f / static_cast<float>(kSampleRate);
        const float snapEnv = AdsrEnv(t, 0.045f, 0.001f, 0.018f, 0.2f, 0.02f);
        const float humEnv = AdsrEnv(t, dur, 0.01f, 0.06f, 0.25f, 0.07f);
        buf[i] = (TriangleWave(p) * 0.55f + dist(rng) * 0.45f) * snapEnv +
                 std::sin(p * 0.5f) * humEnv * 0.35f;
    }
    return UploadMonoSamples(buf, 0.36f, 0.42f);
}

// Server latch + electric tool whir for repair / rack modal open
sf::SoundBuffer BuildRackLatchOrRepair(bool upwardSweep) {
    const float twoPi = math::TwoPi();
    const float dur = 0.15f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    float p1 = 0.0f;
    float p2 = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float u = t / dur;
        const float f = upwardSweep ? (330.0f + 220.0f * u) : (260.0f - 80.0f * u);
        p1 += twoPi * f / static_cast<float>(kSampleRate);
        p2 += twoPi * (f * 1.5f) / static_cast<float>(kSampleRate);
        const float env = AdsrEnv(t, dur, 0.006f, 0.05f, 0.38f, 0.06f);
        buf[i] = (0.65f * std::sin(p1) + 0.35f * TriangleWave(p2)) * env;
    }
    return UploadMonoSamples(buf, 0.38f, 0.50f);
}

// Soft low-volume surface-aware footstep (0=tile, 1=wood, 2=outdoor)
sf::SoundBuffer BuildFootstep(int surfaceKind) {
    const float twoPi = math::TwoPi();
    const float dur = 0.068f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    const uint32_t seed = (surfaceKind == 0) ? 0x112233u : (surfaceKind == 1 ? 0x445566u : 0x778899u);
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    const float baseF = (surfaceKind == 0) ? 210.0f : (surfaceKind == 1 ? 135.0f : 165.0f);
    const float lpf   = (surfaceKind == 0) ? 0.35f  : (surfaceKind == 1 ? 0.22f  : 0.26f);
    float p = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float u = t / dur;
        const float f = baseF * (1.0f - 0.35f * u);
        p += twoPi * f / static_cast<float>(kSampleRate);
        const float env = AdsrEnv(t, dur, 0.004f, 0.025f, 0.18f, 0.03f);
        const float grit = dist(rng) * (surfaceKind == 2 ? 0.55f : 0.28f);
        buf[i] = (0.65f * std::sin(p) + grit) * env;
    }
    return UploadMonoSamples(buf, lpf, 0.34f);
}

// Vending machine drop thud + soft carbonated fizz
sf::SoundBuffer BuildVendingSound() {
    const float twoPi = math::TwoPi();
    const float dur = 0.34f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    std::mt19937 rng(0x3377AA55u);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    float pClunk = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        pClunk += twoPi * 108.0f / static_cast<float>(kSampleRate);
        const float clunk = (t < 0.09f)
                          ? std::sin(pClunk) * AdsrEnv(t, 0.09f, 0.003f, 0.04f, 0.15f, 0.04f)
                          : 0.0f;
        const float fizzEnv = (t >= 0.08f)
                            ? AdsrEnv(t - 0.08f, dur - 0.08f, 0.03f, 0.10f, 0.42f, 0.12f)
                            : 0.0f;
        const float n1 = dist(rng);
        const float n2 = dist(rng);
        buf[i] = clunk * 0.85f + (n1 - 0.5f * n2) * fizzEnv * 0.35f;
    }
    return UploadMonoSamples(buf, 0.44f, 0.32f);
}

// Seamless 2.0-second datacenter cooling fan & low air hum loop
sf::SoundBuffer BuildFanHumLoop() {
    const float twoPi = math::TwoPi();
    const float dur = 2.0f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    std::mt19937 rng(0xA1B2C3D4u);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    float lpAir = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float motor = 0.42f * std::sin(twoPi * 58.0f * t) +
                            0.24f * std::sin(twoPi * 116.0f * t) +
                            0.14f * std::sin(twoPi * 174.0f * t);
        lpAir = math::Lerp(lpAir, dist(rng), 0.09f);
        buf[i] = motor * 0.35f + lpAir * 0.50f;
    }
    for (size_t i = 0; i < 64 && i < n; ++i) {
        const float w = static_cast<float>(i) / 64.0f;
        buf[i] *= w;
        buf[n - 1 - i] *= w;
    }
    return UploadMonoSamples(buf, 0.18f, 0.24f);
}

// Ultra-soft pixel dialogue typewriter tick
sf::SoundBuffer BuildTypeBlip() {
    const float twoPi = math::TwoPi();
    const float dur = 0.032f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    float p = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        p += twoPi * (490.0f - 90.0f * (t / dur)) / static_cast<float>(kSampleRate);
        const float env = AdsrEnv(t, dur, 0.002f, 0.012f, 0.2f, 0.014f);
        buf[i] = (0.7f * std::sin(p) + 0.3f * TriangleWave(p * 1.5f)) * env;
    }
    return UploadMonoSamples(buf, 0.42f, 0.38f);
}

// Cheerful 2-note switch chime when cycling playable Technicians
sf::SoundBuffer BuildSwitchChar() {
    return BuildHarmonicArp({440.0f, 587.33f}, 0.11f, 0.045f, 0.40f, 0.42f, true);
}

// Celebratory bright opening fanfare ("You're IT!" spotlight & Shift Start)
sf::SoundBuffer BuildOpeningFanfare() {
    return BuildHarmonicArp({523.25f, 659.25f, 783.99f, 987.77f, 1046.50f}, 0.32f, 0.075f, 0.46f, 0.54f, true);
}

// Urgent dual-tone cyber intrusion siren (Zero-Day Vex alert!)
sf::SoundBuffer BuildHackerAlert() {
    const float twoPi = math::TwoPi();
    const float dur = 0.42f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    float p1 = 0.0f, p2 = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const bool hi = (static_cast<int>(t * 10.0f) % 2) == 0;
        const float f = hi ? 740.0f : 520.0f;
        p1 += twoPi * f / static_cast<float>(kSampleRate);
        p2 += twoPi * (f * 1.5f) / static_cast<float>(kSampleRate);
        const float env = AdsrEnv(t, dur, 0.01f, 0.06f, 0.65f, 0.08f);
        buf[i] = (0.62f * TriangleWave(p1) + 0.38f * std::sin(p2)) * env;
    }
    return UploadMonoSamples(buf, 0.36f, 0.34f);
}

// Crisp compressed-air burst whoosh for radiator fan cleaning
sf::SoundBuffer BuildAirBlast() {
    const float dur = 0.14f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    std::mt19937 rng(0xD57B1A57u);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    float prev = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float raw = dist(rng);
        const float hp = raw - 0.65f * prev;
        prev = raw;
        const float env = AdsrEnv(t, dur, 0.01f, 0.04f, 0.55f, 0.06f);
        buf[i] = hp * env;
    }
    return UploadMonoSamples(buf, 0.52f, 0.28f);
}

// Tactile metallic PCB tile rotation / silicon latch snap
sf::SoundBuffer BuildCircuitSnap() {
    const float twoPi = math::TwoPi();
    const float dur = 0.065f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    float p = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float f = 420.0f + 260.0f * (t / dur);
        p += twoPi * f / static_cast<float>(kSampleRate);
        const float env = AdsrEnv(t, dur, 0.002f, 0.02f, 0.35f, 0.025f);
        buf[i] = (0.55f * std::sin(p) + 0.45f * TriangleWave(p * 2.0f)) * env;
    }
    return UploadMonoSamples(buf, 0.42f, 0.28f);
}

// Crisp high-energy firewall purge zap for Counter-Hack defense
sf::SoundBuffer BuildCyberZap() {
    const float twoPi = math::TwoPi();
    const float dur = 0.13f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    float p = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float u = t / dur;
        const float f = 980.0f * std::exp(-2.8f * u) + 260.0f;
        p += twoPi * f / static_cast<float>(kSampleRate);
        const float env = AdsrEnv(t, dur, 0.003f, 0.03f, 0.45f, 0.05f);
        buf[i] = (0.6f * TriangleWave(p) + 0.4f * std::sin(p * 1.5f)) * env;
    }
    return UploadMonoSamples(buf, 0.48f, 0.32f);
}

// Seamless 8-second cozy town/title loop (upbeat Kairosoft-inspired marimba/triangle groove)
sf::SoundBuffer BuildCozyLoop(bool storytellingMode) {
    const float twoPi = math::TwoPi();
    const float stepSec = 0.25f; // 120 BPM eighth notes
    constexpr int kSteps = 32;   // 8.0 seconds exact seamless loop
    const float totalDur = static_cast<float>(kSteps) * stepSec;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * totalDur);
    std::vector<float> buf(n, 0.0f);

    // Melody frequencies (0 = rest): C major upbeat vs gentle Fmaj7/Am7 storytelling
    static const float kTitleMel[kSteps] = {
        523.25f, 0.0f, 659.25f, 783.99f, 659.25f, 0.0f, 587.33f, 523.25f,
        440.00f, 0.0f, 523.25f, 659.25f, 587.33f, 0.0f, 523.25f, 0.0f,
        698.46f, 0.0f, 659.25f, 587.33f, 523.25f, 0.0f, 587.33f, 659.25f,
        783.99f, 0.0f, 659.25f, 587.33f, 523.25f, 587.33f, 659.25f, 0.0f
    };
    static const float kIntroMel[kSteps] = {
        349.23f, 440.00f, 523.25f, 659.25f, 523.25f, 0.0f, 440.00f, 0.0f,
        392.00f, 493.88f, 587.33f, 659.25f, 587.33f, 0.0f, 493.88f, 0.0f,
        329.63f, 440.00f, 523.25f, 659.25f, 783.99f, 0.0f, 659.25f, 523.25f,
        587.33f, 0.0f, 523.25f, 493.88f, 523.25f, 0.0f, 0.0f,    0.0f
    };
    static const float kTitleBass[8] = {130.81f, 196.00f, 110.00f, 164.81f, 174.61f, 130.81f, 196.00f, 146.83f};
    static const float kIntroBass[8] = {174.61f, 174.61f, 196.00f, 196.00f, 220.00f, 164.81f, 146.83f, 196.00f};

    const float* mel = storytellingMode ? kIntroMel : kTitleMel;
    const float* bass = storytellingMode ? kIntroBass : kTitleBass;

    for (int s = 0; s < kSteps; ++s) {
        const float startT = static_cast<float>(s) * stepSec;
        const float mf = mel[s];
        if (mf > 1.0f) {
            const float noteLen = storytellingMode ? 0.34f : 0.22f;
            const size_t i0 = static_cast<size_t>(startT * static_cast<float>(kSampleRate));
            const size_t i1 = std::min(n, static_cast<size_t>((startT + noteLen) * static_cast<float>(kSampleRate)));
            float p1 = 0.0f, p2 = 0.0f;
            for (size_t i = i0; i < i1; ++i) {
                const float lt = static_cast<float>(i - i0) / static_cast<float>(kSampleRate);
                p1 += twoPi * mf / static_cast<float>(kSampleRate);
                p2 += twoPi * (mf * 2.0f) / static_cast<float>(kSampleRate);
                const float env = AdsrEnv(lt, noteLen, 0.008f, 0.06f, 0.32f, noteLen * 0.45f);
                const float voice = storytellingMode
                                  ? (0.74f * std::sin(p1) + 0.26f * std::sin(p2))
                                  : (0.62f * TriangleWave(p1) + 0.38f * std::sin(p2));
                buf[i] += voice * env * 0.34f;
            }
        }
        if (s % 4 == 0) {
            const float bf = bass[(s / 4) % 8];
            const float bLen = stepSec * 3.8f;
            const size_t i0 = static_cast<size_t>(startT * static_cast<float>(kSampleRate));
            const size_t i1 = std::min(n, static_cast<size_t>((startT + bLen) * static_cast<float>(kSampleRate)));
            float pb = 0.0f;
            for (size_t i = i0; i < i1; ++i) {
                const float lt = static_cast<float>(i - i0) / static_cast<float>(kSampleRate);
                pb += twoPi * bf / static_cast<float>(kSampleRate);
                const float env = AdsrEnv(lt, bLen, 0.02f, 0.14f, 0.42f, 0.22f);
                buf[i] += std::sin(pb) * env * 0.24f;
            }
        }
    }
    for (size_t i = 0; i < 128 && i < n; ++i) {
        const float w = static_cast<float>(i) / 128.0f;
        buf[i] *= w;
        buf[n - 1 - i] *= w;
    }
    return UploadMonoSamples(buf, storytellingMode ? 0.26f : 0.34f, 0.30f);
}

// Crisp light wind burst when kicking off a Shift Sprint
sf::SoundBuffer BuildSprintBurst() {
    const float dur = 0.13f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    std::mt19937 rng(0x5B170001u);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    float prev = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float u = t / dur;
        const float raw = dist(rng);
        const float bp = raw - 0.5f * prev;
        prev = raw;
        const float env = AdsrEnv(t, dur, 0.015f, 0.04f, 0.45f, 0.06f);
        buf[i] = bp * env * (0.7f + 0.5f * u);
    }
    return UploadMonoSamples(buf, 0.42f, 0.22f);
}

// Cozy warm cat purr + tiny playful chirp ("Bit" the server cat!)
sf::SoundBuffer BuildCatPurr() {
    const float twoPi = math::TwoPi();
    const float dur = 0.46f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    float pPurr = 0.0f, pChirp = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float mod = 0.55f + 0.45f * std::sin(twoPi * 26.0f * t);
        pPurr += twoPi * 92.0f / static_cast<float>(kSampleRate);
        const float purrEnv = AdsrEnv(t, dur, 0.04f, 0.10f, 0.72f, 0.14f);
        float s = (0.7f * std::sin(pPurr) + 0.3f * TriangleWave(pPurr * 2.0f)) * mod * purrEnv * 0.65f;
        if (t > 0.06f && t < 0.22f) {
            const float lt = (t - 0.06f) / 0.16f;
            const float cf = 560.0f + 360.0f * lt;
            pChirp += twoPi * cf / static_cast<float>(kSampleRate);
            s += std::sin(pChirp) * AdsrEnv(t - 0.06f, 0.16f, 0.015f, 0.04f, 0.4f, 0.06f) * 0.48f;
        }
        buf[i] = s;
    }
    return UploadMonoSamples(buf, 0.36f, 0.32f);
}

// Coin plop + bright fountain water splash shimmer
sf::SoundBuffer BuildWaterSplash() {
    const float twoPi = math::TwoPi();
    const float dur = 0.28f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    std::mt19937 rng(0x7A7E1234u);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    float p = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float u = t / dur;
        const float f = 310.0f + 780.0f * u * u;
        p += twoPi * f / static_cast<float>(kSampleRate);
        const float plop = (t < 0.11f) ? std::sin(p) * AdsrEnv(t, 0.11f, 0.005f, 0.04f, 0.3f, 0.05f) : 0.0f;
        const float splash = (t >= 0.04f) ? dist(rng) * AdsrEnv(t - 0.04f, dur - 0.04f, 0.01f, 0.08f, 0.25f, 0.10f) : 0.0f;
        buf[i] = plop * 0.72f + splash * 0.42f;
    }
    return UploadMonoSamples(buf, 0.46f, 0.30f);
}

// Soft thermal compound syringe squirt
sf::SoundBuffer BuildPasteSquirt() {
    const float twoPi = math::TwoPi();
    const float dur = 0.11f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    std::mt19937 rng(0x9A57E001u);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    float p = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float f = 220.0f + 160.0f * std::sin(3.14159f * (t / dur));
        p += twoPi * f / static_cast<float>(kSampleRate);
        const float env = AdsrEnv(t, dur, 0.01f, 0.03f, 0.45f, 0.04f);
        buf[i] = (0.55f * std::sin(p) + 0.45f * dist(rng)) * env;
    }
    return UploadMonoSamples(buf, 0.32f, 0.28f);
}

// Savory skillet sizzle / espresso steam burst
sf::SoundBuffer BuildSizzle() {
    const float dur = 0.16f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    std::mt19937 rng(0xC00B1234u);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    float prev = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float raw = dist(rng);
        const float hp = raw - 0.72f * prev;
        prev = raw;
        const float env = AdsrEnv(t, dur, 0.015f, 0.04f, 0.55f, 0.06f);
        buf[i] = hp * env;
    }
    return UploadMonoSamples(buf, 0.62f, 0.24f);
}

// Crisp pager chime for incoming City IT Helpdesk Ticket
sf::SoundBuffer BuildTicketPing() {
    return BuildHarmonicArp({587.33f, 880.0f, 1174.66f}, 0.15f, 0.055f, 0.42f, 0.28f, true);
}

// Seamless 12-second relaxing Lo-Fi Tech Gameplay BGM (warm Rhodes-like chords + mellow groove)
sf::SoundBuffer BuildPlayBgmLoop() {
    const float twoPi = math::TwoPi();
    const float stepSec = 0.375f; // Chill ~80 BPM eighth notes
    constexpr int kSteps = 32;    // 12.0s exact seamless loop
    const float totalDur = static_cast<float>(kSteps) * stepSec;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * totalDur);
    std::vector<float> buf(n, 0.0f);

    static const float kMel[kSteps] = {
        523.25f, 0.0f, 659.25f, 0.0f, 587.33f, 523.25f, 0.0f, 440.00f,
        392.00f, 0.0f, 440.00f, 523.25f, 0.0f, 0.0f, 493.88f, 0.0f,
        440.00f, 0.0f, 523.25f, 659.25f, 783.99f, 0.0f, 659.25f, 587.33f,
        523.25f, 0.0f, 440.00f, 392.00f, 440.00f, 0.0f, 0.0f, 0.0f
    };
    static const float kBass[8] = {130.81f, 164.81f, 146.83f, 196.00f, 110.00f, 174.61f, 146.83f, 196.00f};
    static const float kChordMid[8] = {329.63f, 392.00f, 349.23f, 392.00f, 261.63f, 349.23f, 329.63f, 392.00f};

    for (int s = 0; s < kSteps; ++s) {
        const float startT = static_cast<float>(s) * stepSec;
        const float mf = kMel[s];
        if (mf > 1.0f) {
            const float noteLen = 0.42f;
            const size_t i0 = static_cast<size_t>(startT * static_cast<float>(kSampleRate));
            const size_t i1 = std::min(n, static_cast<size_t>((startT + noteLen) * static_cast<float>(kSampleRate)));
            float p1 = 0.0f, p2 = 0.0f;
            for (size_t i = i0; i < i1; ++i) {
                const float lt = static_cast<float>(i - i0) / static_cast<float>(kSampleRate);
                p1 += twoPi * mf / static_cast<float>(kSampleRate);
                p2 += twoPi * (mf * 2.0f) / static_cast<float>(kSampleRate);
                const float env = AdsrEnv(lt, noteLen, 0.014f, 0.11f, 0.28f, 0.18f);
                buf[i] += (0.76f * std::sin(p1) + 0.24f * std::sin(p2)) * env * 0.24f;
            }
        }
        if (s % 4 == 0) {
            const int bar = (s / 4) % 8;
            const float bLen = stepSec * 3.85f;
            const size_t i0 = static_cast<size_t>(startT * static_cast<float>(kSampleRate));
            const size_t i1 = std::min(n, static_cast<size_t>((startT + bLen) * static_cast<float>(kSampleRate)));
            float pb = 0.0f, pc = 0.0f;
            for (size_t i = i0; i < i1; ++i) {
                const float lt = static_cast<float>(i - i0) / static_cast<float>(kSampleRate);
                pb += twoPi * kBass[bar] / static_cast<float>(kSampleRate);
                pc += twoPi * kChordMid[bar] / static_cast<float>(kSampleRate);
                const float env = AdsrEnv(lt, bLen, 0.03f, 0.18f, 0.36f, 0.25f);
                buf[i] += (std::sin(pb) * 0.22f + std::sin(pc) * 0.10f) * env;
            }
        }
    }
    for (size_t i = 0; i < 160 && i < n; ++i) {
        const float w = static_cast<float>(i) / 160.0f;
        buf[i] *= w;
        buf[n - 1 - i] *= w;
    }
    return UploadMonoSamples(buf, 0.24f, 0.24f);
}

// Seamless 4-second tense Synth-Pulse loop during Zero-Day Vex Hacker Breach!
sf::SoundBuffer BuildBreachBgmLoop() {
    const float twoPi = math::TwoPi();
    const float stepSec = 0.125f;
    constexpr int kSteps = 32; // 4.0s
    const float totalDur = static_cast<float>(kSteps) * stepSec;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * totalDur);
    std::vector<float> buf(n, 0.0f);
    static const float kArp[8] = {220.0f, 261.63f, 329.63f, 261.63f, 207.65f, 246.94f, 311.13f, 246.94f};
    for (int s = 0; s < kSteps; ++s) {
        const float startT = static_cast<float>(s) * stepSec;
        const float f = kArp[s % 8] * ((s % 2 == 0) ? 0.5f : 1.0f);
        const float noteLen = 0.11f;
        const size_t i0 = static_cast<size_t>(startT * static_cast<float>(kSampleRate));
        const size_t i1 = std::min(n, static_cast<size_t>((startT + noteLen) * static_cast<float>(kSampleRate)));
        float p = 0.0f;
        for (size_t i = i0; i < i1; ++i) {
            const float lt = static_cast<float>(i - i0) / static_cast<float>(kSampleRate);
            p += twoPi * f / static_cast<float>(kSampleRate);
            const float env = AdsrEnv(lt, noteLen, 0.005f, 0.03f, 0.42f, 0.04f);
            buf[i] += (0.55f * TriangleWave(p) + 0.45f * std::sin(p * 2.0f)) * env * 0.28f;
        }
    }
    for (size_t i = 0; i < 96 && i < n; ++i) {
        const float w = static_cast<float>(i) / 96.0f;
        buf[i] *= w;
        buf[n - 1 - i] *= w;
    }
    return UploadMonoSamples(buf, 0.34f, 0.26f);
}

// Seamless 2.5-second soft pink-noise rain ambiance
sf::SoundBuffer BuildRainLoop() {
    const float dur = 2.5f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    std::mt19937 rng(0x8A170001u);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    float b0 = 0.0f, b1 = 0.0f, b2 = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float white = dist(rng);
        b0 = 0.96f * b0 + white * 0.04f;
        b1 = 0.85f * b1 + white * 0.15f;
        b2 = 0.65f * b2 + white * 0.35f;
        buf[i] = (b0 + b1 + b2) * 0.35f;
    }
    for (size_t i = 0; i < 160 && i < n; ++i) {
        const float w = static_cast<float>(i) / 160.0f;
        buf[i] *= w;
        buf[n - 1 - i] *= w;
    }
    return UploadMonoSamples(buf, 0.32f, 0.22f);
}

// v2.9: Genshin-inspired warm 3-note Quest Step harp/marimba chime
sf::SoundBuffer BuildQuestStepChime() {
    return BuildHarmonicArp({659.25f, 830.61f, 987.77f}, 0.24f, 0.07f, 0.48f, 0.52f, true);
}

// v2.9: Lush 5-note Mission Complete arpeggio
sf::SoundBuffer BuildQuestCompleteChime() {
    return BuildHarmonicArp({523.25f, 659.25f, 783.99f, 987.77f, 1046.50f, 1318.51f}, 0.34f, 0.068f, 0.50f, 0.58f, true);
}

// v2.9: Backpack zip + bubbly pocket pop
sf::SoundBuffer BuildBagPickup() {
    const float twoPi = math::TwoPi();
    const float dur = 0.14f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    std::mt19937 rng(0xBA905123u);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    float p = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float u = t / dur;
        const float zip = (t < 0.055f) ? dist(rng) * AdsrEnv(t, 0.055f, 0.005f, 0.02f, 0.3f, 0.02f) * 0.45f : 0.0f;
        const float f = 320.0f + 560.0f * u;
        p += twoPi * f / static_cast<float>(kSampleRate);
        const float popEnv = (t >= 0.035f) ? AdsrEnv(t - 0.035f, dur - 0.035f, 0.004f, 0.03f, 0.35f, 0.05f) : 0.0f;
        buf[i] = zip + (0.72f * std::sin(p) + 0.28f * TriangleWave(p * 1.5f)) * popEnv;
    }
    return UploadMonoSamples(buf, 0.44f, 0.56f);
}

// v2.9: Woody soft inventory slot tick
sf::SoundBuffer BuildSlotSwitch() {
    const float twoPi = math::TwoPi();
    const float dur = 0.042f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    float p = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float f = 540.0f - 180.0f * (t / dur);
        p += twoPi * f / static_cast<float>(kSampleRate);
        const float env = AdsrEnv(t, dur, 0.002f, 0.015f, 0.25f, 0.018f);
        buf[i] = (0.75f * std::sin(p) + 0.25f * TriangleWave(p * 2.0f)) * env;
    }
    return UploadMonoSamples(buf, 0.44f, 0.46f);
}

// v2.9: Crispy double-crunch eat SFX
sf::SoundBuffer BuildEatCrunch() {
    const float dur = 0.28f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    std::mt19937 rng(0xEA7C400Cu);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    float prev = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float e1 = AdsrEnv(t, 0.11f, 0.004f, 0.03f, 0.45f, 0.04f);
        const float e2 = (t >= 0.13f) ? AdsrEnv(t - 0.13f, 0.14f, 0.004f, 0.04f, 0.42f, 0.05f) : 0.0f;
        const float raw = dist(rng);
        const float hp = raw - 0.55f * prev;
        prev = raw;
        const float chomp = std::sin(math::TwoPi() * 145.0f * t) * 0.25f;
        buf[i] = (hp * 0.85f + chomp) * std::max(e1, e2);
    }
    return UploadMonoSamples(buf, 0.56f, 0.52f);
}

// v2.9: Smooth liquid drink sip + refreshing sparkle chime
sf::SoundBuffer BuildDrinkSip() {
    const float twoPi = math::TwoPi();
    const float dur = 0.26f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    float p1 = 0.0f, p2 = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float u = t / dur;
        const float fGulp = 240.0f + 420.0f * (u * u);
        p1 += twoPi * fGulp / static_cast<float>(kSampleRate);
        p2 += twoPi * 1046.5f / static_cast<float>(kSampleRate);
        const float gulpEnv = AdsrEnv(t, 0.18f, 0.015f, 0.06f, 0.45f, 0.06f);
        const float chimeEnv = (t >= 0.13f) ? AdsrEnv(t - 0.13f, 0.13f, 0.005f, 0.04f, 0.35f, 0.06f) : 0.0f;
        buf[i] = std::sin(p1) * gulpEnv * 0.72f + std::sin(p2) * chimeEnv * 0.48f;
    }
    return UploadMonoSamples(buf, 0.46f, 0.52f);
}

// v2.9: Crisp metallic two-bell Cash Register cha-ching!
sf::SoundBuffer BuildCashRegister() {
    const float twoPi = math::TwoPi();
    const float dur = 0.30f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    std::mt19937 rng(0xCA541234u);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    float p1 = 0.0f, p2 = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float latch = (t < 0.035f) ? dist(rng) * AdsrEnv(t, 0.035f, 0.002f, 0.012f, 0.25f, 0.015f) * 0.55f : 0.0f;
        p1 += twoPi * 1318.51f / static_cast<float>(kSampleRate);
        p2 += twoPi * 1760.00f / static_cast<float>(kSampleRate);
        const float b1 = (t >= 0.025f) ? (0.7f * std::sin(p1) + 0.3f * std::sin(p1 * 2.0f)) *
                         AdsrEnv(t - 0.025f, 0.14f, 0.003f, 0.04f, 0.35f, 0.08f) : 0.0f;
        const float b2 = (t >= 0.085f) ? (0.7f * std::sin(p2) + 0.3f * std::sin(p2 * 2.0f)) *
                         AdsrEnv(t - 0.085f, 0.21f, 0.003f, 0.05f, 0.38f, 0.12f) : 0.0f;
        buf[i] = latch + b1 * 0.55f + b2 * 0.65f;
    }
    return UploadMonoSamples(buf, 0.58f, 0.54f);
}

// v2.9: Damped low double-thud Error / Locked / Bag Full buzz
sf::SoundBuffer BuildErrorBuzz() {
    const float twoPi = math::TwoPi();
    const float dur = 0.22f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    float p = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float f = (t < 0.10f) ? 185.0f : 132.0f;
        p += twoPi * f / static_cast<float>(kSampleRate);
        const float e1 = AdsrEnv(t, 0.085f, 0.005f, 0.03f, 0.45f, 0.03f);
        const float e2 = (t >= 0.10f) ? AdsrEnv(t - 0.10f, 0.115f, 0.005f, 0.035f, 0.45f, 0.045f) : 0.0f;
        buf[i] = (0.58f * TriangleWave(p) + 0.42f * std::sin(p * 1.5f)) * std::max(e1, e2);
    }
    return UploadMonoSamples(buf, 0.32f, 0.52f);
}

// v2.9: Soft parchment / UI modal open & close whoosh
sf::SoundBuffer BuildModalWhoosh(bool opening) {
    const float twoPi = math::TwoPi();
    const float dur = 0.13f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    std::mt19937 rng(opening ? 0xD00D1111u : 0xD00D2222u);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    float p = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float u = t / dur;
        const float f = opening ? (240.0f + 260.0f * u) : (440.0f - 220.0f * u);
        p += twoPi * f / static_cast<float>(kSampleRate);
        const float env = AdsrEnv(t, dur, 0.012f, 0.04f, 0.35f, 0.06f);
        buf[i] = (0.55f * std::sin(p) + 0.45f * dist(rng)) * env;
    }
    return UploadMonoSamples(buf, 0.30f, 0.42f);
}

// v3.1 Procedural Comedy SFX: Dual-detuned brassy car horn double-toot
sf::SoundBuffer BuildCarHorn() {
    const float twoPi = math::TwoPi();
    const float dur = 0.34f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    float p1 = 0.0f, p2 = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        float env = 0.0f;
        if (t < 0.12f) env = AdsrEnv(t, 0.12f, 0.01f, 0.02f, 0.85f, 0.03f);
        else if (t >= 0.15f && t < 0.33f) env = AdsrEnv(t - 0.15f, 0.18f, 0.01f, 0.03f, 0.82f, 0.05f);
        p1 += twoPi * 349.23f / static_cast<float>(kSampleRate);
        p2 += twoPi * 440.00f / static_cast<float>(kSampleRate);
        const float tone = 0.46f * TriangleWave(p1) + 0.42f * TriangleWave(p2) + 0.18f * std::sin(p1 * 2.0f);
        buf[i] = tone * env;
    }
    return UploadMonoSamples(buf, 0.34f, 0.48f);
}

// v3.1 Cartoon elastic spring boing (burnout fumbles & vending tilt)
sf::SoundBuffer BuildBoing() {
    const float twoPi = math::TwoPi();
    const float dur = 0.36f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    float p = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float u = t / dur;
        const float baseF = 160.0f + 260.0f * std::sin(std::min(1.0f, u * 1.45f) * 2.15f);
        const float wob = 28.0f * std::sin(twoPi * 20.0f * t) * (1.0f - u * 0.65f);
        p += twoPi * std::max(95.0f, baseF + wob) / static_cast<float>(kSampleRate);
        const float env = AdsrEnv(t, dur, 0.006f, 0.07f, 0.55f, 0.14f);
        buf[i] = (0.76f * std::sin(p) + 0.24f * TriangleWave(p * 1.5f)) * env;
    }
    return UploadMonoSamples(buf, 0.38f, 0.54f);
}

// v3.1 Hollow woody/metallic Fonzie-smack bonk (printer exorcism & vending shake)
sf::SoundBuffer BuildPercussiveBonk() {
    const float twoPi = math::TwoPi();
    const float dur = 0.16f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    std::mt19937 rng(0xB04C1337u);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    float p1 = 0.0f, p2 = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float u = t / dur;
        const float f = 275.0f * std::exp(-5.5f * u) + 88.0f;
        p1 += twoPi * f / static_cast<float>(kSampleRate);
        p2 += twoPi * (f * 2.3f) / static_cast<float>(kSampleRate);
        const float env = AdsrEnv(t, dur, 0.003f, 0.05f, 0.25f, 0.08f);
        const float slap = dist(rng) * std::exp(-28.0f * u) * 0.45f;
        buf[i] = (0.68f * std::sin(p1) + 0.22f * TriangleWave(p2) + slap) * env;
    }
    return UploadMonoSamples(buf, 0.36f, 0.58f);
}

// v3.1 Haunted NOC Printer stuttering stepper grind + error double-beep
sf::SoundBuffer BuildPrinterJam() {
    const float twoPi = math::TwoPi();
    const float dur = 0.52f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    std::mt19937 rng(0x704E5211u);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    float pMotor = 0.0f, pBeep = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        if (t < 0.28f) {
            const float stutter = (std::fmod(t, 0.085f) < 0.055f) ? 1.0f : 0.15f;
            pMotor += twoPi * (108.0f + 22.0f * std::sin(twoPi * 19.0f * t)) / static_cast<float>(kSampleRate);
            const float env = AdsrEnv(t, 0.28f, 0.01f, 0.04f, 0.72f, 0.05f);
            buf[i] = (0.55f * TriangleWave(pMotor) + 0.30f * dist(rng)) * env * stutter;
        } else {
            const float bt = t - 0.28f;
            const float bf = (bt < 0.11f) ? 880.0f : 659.25f;
            const float localT = (bt < 0.11f) ? bt : (bt - 0.11f);
            const float bEnv = AdsrEnv(localT, 0.105f, 0.005f, 0.02f, 0.75f, 0.03f);
            pBeep += twoPi * bf / static_cast<float>(kSampleRate);
            buf[i] = (0.75f * std::sin(pBeep) + 0.20f * TriangleWave(pBeep)) * bEnv * 0.75f;
        }
    }
    return UploadMonoSamples(buf, 0.36f, 0.50f);
}

// v3.1 Gentle warm retro 3-note descending wah-wah-waaah sad trombone
sf::SoundBuffer BuildSadTrombone() {
    const float twoPi = math::TwoPi();
    const float dur = 0.92f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    float p = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        float f = 233.08f; // Bb3
        float env = 0.0f;
        if (t < 0.24f) {
            f = 233.08f;
            env = AdsrEnv(t, 0.23f, 0.015f, 0.05f, 0.75f, 0.05f);
        } else if (t < 0.49f) {
            f = 220.00f; // A3
            env = AdsrEnv(t - 0.24f, 0.23f, 0.015f, 0.05f, 0.75f, 0.05f);
        } else {
            const float u = std::clamp((t - 0.49f) / 0.43f, 0.0f, 1.0f);
            f = math::Lerp(207.65f, 192.0f, u) + 4.5f * std::sin(twoPi * 6.5f * t); // Ab3 droop + vibrato
            env = AdsrEnv(t - 0.49f, 0.43f, 0.02f, 0.08f, 0.72f, 0.16f);
        }
        p += twoPi * f / static_cast<float>(kSampleRate);
        const float brass = 0.58f * TriangleWave(p) + 0.30f * std::sin(p) + 0.14f * std::sin(p * 2.0f);
        buf[i] = brass * env;
    }
    return UploadMonoSamples(buf, 0.28f, 0.48f);
}

// v3.1 Chirpy feline trill "Mrrp?!" when Bit hops on/off a rack or keyboard
sf::SoundBuffer BuildCatMrrp() {
    const float twoPi = math::TwoPi();
    const float dur = 0.24f;
    const size_t n = static_cast<size_t>(static_cast<float>(kSampleRate) * dur);
    std::vector<float> buf(n, 0.0f);
    float p = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float u = t / dur;
        const float f = 370.0f + 360.0f * (u * u * (3.0f - 2.0f * u));
        p += twoPi * f / static_cast<float>(kSampleRate);
        const float trill = 0.74f + 0.26f * std::sin(twoPi * 28.0f * t);
        const float env = AdsrEnv(t, dur, 0.015f, 0.05f, 0.65f, 0.07f);
        buf[i] = (0.72f * std::sin(p) + 0.25f * TriangleWave(p * 2.0f)) * trill * env;
    }
    return UploadMonoSamples(buf, 0.42f, 0.52f);
}

} // namespace

void AudioBank::Init() {
    if (initialized) return;
    bufClick           = BuildSoftUiClick();
    bufCoin            = BuildHarmonicArp({523.25f, 659.25f, 783.99f}, 0.16f, 0.055f, 0.42f, 0.50f, true);
    bufDoor            = BuildDoorSound();
    bufImpact          = BuildSoftImpact();
    bufAlert           = BuildSoftAlert();
    bufBreaker         = BuildBreakerSnap();
    bufRepair          = BuildRackLatchOrRepair(true);
    bufFootstepTile    = BuildFootstep(0);
    bufFootstepWood    = BuildFootstep(1);
    bufFootstepOutdoor = BuildFootstep(2);
    bufVending         = BuildVendingSound();
    bufHeal            = BuildHarmonicArp({523.25f, 659.25f, 783.99f, 1046.50f}, 0.22f, 0.07f, 0.36f, 0.48f, true);
    bufRackOpen        = BuildRackLatchOrRepair(false);
    bufFanHum          = BuildFanHumLoop();
    bufTitleBgm        = BuildCozyLoop(false);
    bufIntroBgm        = BuildCozyLoop(true);
    bufFanfare         = BuildOpeningFanfare();
    bufTypeBlip        = BuildTypeBlip();
    bufSwitchChar      = BuildSwitchChar();
    bufHackerAlert     = BuildHackerAlert();
    bufAirBlast        = BuildAirBlast();
    bufCircuitSnap     = BuildCircuitSnap();
    bufCyberZap        = BuildCyberZap();
    bufSprintBurst     = BuildSprintBurst();
    bufCatPurr         = BuildCatPurr();
    bufWaterSplash     = BuildWaterSplash();
    bufPasteSquirt     = BuildPasteSquirt();
    bufSizzle          = BuildSizzle();
    bufTicketPing      = BuildTicketPing();
    bufPlayBgm         = BuildPlayBgmLoop();
    bufBreachBgm       = BuildBreachBgmLoop();
    bufRainLoop        = BuildRainLoop();
    bufQuestStep       = BuildQuestStepChime();
    bufQuestComplete   = BuildQuestCompleteChime();
    bufBagPickup       = BuildBagPickup();
    bufSlotSwitch      = BuildSlotSwitch();
    bufEatCrunch       = BuildEatCrunch();
    bufDrinkSip        = BuildDrinkSip();
    bufCashRegister    = BuildCashRegister();
    bufErrorBuzz       = BuildErrorBuzz();
    bufModalOpen       = BuildModalWhoosh(true);
    bufModalClose      = BuildModalWhoosh(false);
    bufCarHorn         = BuildCarHorn();
    bufBoing           = BuildBoing();
    bufBonk            = BuildPercussiveBonk();
    bufPrinterJam      = BuildPrinterJam();
    bufSadTrombone     = BuildSadTrombone();
    bufCatMrrp         = BuildCatMrrp();

    if (bufFanHum.getSampleCount() > 0u) {
        fanHumVoice.emplace(bufFanHum);
        fanHumVoice->setLooping(true);
        fanHumVoice->setVolume(0.0f);
    }
    if (bufTitleBgm.getSampleCount() > 0u) {
        titleBgmVoice.emplace(bufTitleBgm);
        titleBgmVoice->setLooping(true);
        titleBgmVoice->setVolume(0.0f);
    }
    if (bufIntroBgm.getSampleCount() > 0u) {
        introBgmVoice.emplace(bufIntroBgm);
        introBgmVoice->setLooping(true);
        introBgmVoice->setVolume(0.0f);
    }
    if (bufPlayBgm.getSampleCount() > 0u) {
        playBgmVoice.emplace(bufPlayBgm);
        playBgmVoice->setLooping(true);
        playBgmVoice->setVolume(0.0f);
    }
    if (bufBreachBgm.getSampleCount() > 0u) {
        breachBgmVoice.emplace(bufBreachBgm);
        breachBgmVoice->setLooping(true);
        breachBgmVoice->setVolume(0.0f);
    }
    if (bufRainLoop.getSampleCount() > 0u) {
        rainVoice.emplace(bufRainLoop);
        rainVoice->setLooping(true);
        rainVoice->setVolume(0.0f);
    }
    fanHumVol = 0.0f;
    titleBgmCurVol = 0.0f;
    introBgmCurVol = 0.0f;
    playBgmCurVol = 0.0f;
    breachBgmCurVol = 0.0f;
    rainCurVol = 0.0f;
    initialized = true;
}

void AudioBank::Unload() {
    if (!initialized) return;
    for (auto& voice : activeVoices) {
        voice.stop();
    }
    activeVoices.clear();
    auto stopVoice = [](std::optional<sf::Sound>& v) {
        if (v.has_value()) {
            v->stop();
            v.reset();
        }
    };
    stopVoice(fanHumVoice);
    stopVoice(titleBgmVoice);
    stopVoice(introBgmVoice);
    stopVoice(playBgmVoice);
    stopVoice(breachBgmVoice);
    stopVoice(rainVoice);
    initialized = false;
}

float AudioBank::NextPitchJitter(float minP, float maxP) const {
    std::uniform_real_distribution<float> dist(minP, maxP);
    return dist(pitchRng);
}

void AudioBank::PlayBuffer(const sf::SoundBuffer& buf, float pitch, float volume01) const {
    if (!initialized || buf.getSampleCount() == 0u || sfxGain <= 0.001f) return;

    // Reap ALL stopped voices so one long fanfare never blocks short footsteps/clicks from freeing slots
    for (auto it = activeVoices.begin(); it != activeVoices.end();) {
        if (it->getStatus() == sf::Sound::Status::Stopped) {
            it = activeVoices.erase(it);
        } else {
            ++it;
        }
    }
    if (activeVoices.size() >= kMaxPolyVoices) {
        activeVoices.front().stop();
        activeVoices.pop_front();
    }

    auto& voice = activeVoices.emplace_back(buf);
    voice.setPitch(pitch);
    voice.setVolume(std::clamp(volume01 * sfxGain, 0.0f, 1.0f) * 100.0f);
    voice.play();
}

void AudioBank::PlayClick() const {
    PlayBuffer(bufClick, NextPitchJitter(0.96f, 1.05f), 0.72f);
}

void AudioBank::PlayCoin() const {
    PlayBuffer(bufCoin, NextPitchJitter(0.98f, 1.03f), 0.85f);
}

void AudioBank::PlayDoor() const {
    PlayBuffer(bufDoor, 1.0f, 0.82f);
}

void AudioBank::PlayImpact() const {
    PlayBuffer(bufImpact, 1.0f, 0.90f);
}

void AudioBank::PlayAlert() const {
    PlayBuffer(bufAlert, 1.0f, 0.68f);
}

void AudioBank::PlayBreaker() const {
    PlayBuffer(bufBreaker, 1.0f, 0.85f);
}

void AudioBank::PlayRepair() const {
    PlayBuffer(bufRepair, 1.0f, 0.78f);
}

void AudioBank::PlayFootstep(int surfaceKind, bool sprinting) const {
    const sf::SoundBuffer* target = &bufFootstepOutdoor;
    if (surfaceKind == 0) target = &bufFootstepTile;
    else if (surfaceKind == 1) target = &bufFootstepWood;
    const float pitchScale = sprinting ? 1.18f : 1.0f;
    const float vol = sprinting ? 0.78f : 0.65f;
    PlayBuffer(*target, NextPitchJitter(0.93f, 1.08f) * pitchScale, vol);
}

void AudioBank::PlayVending() const {
    PlayBuffer(bufVending, 1.0f, 0.82f);
}

void AudioBank::PlayHeal() const {
    PlayBuffer(bufHeal, 1.0f, 0.80f);
}

void AudioBank::PlayRackOpen() const {
    PlayBuffer(bufRackOpen, 1.0f, 0.72f);
}

void AudioBank::PlayFanfare() const {
    PlayBuffer(bufFanfare, 1.0f, 0.90f);
}

void AudioBank::PlayTypeBlip() const {
    PlayBuffer(bufTypeBlip, NextPitchJitter(0.92f, 1.12f), 0.55f);
}

void AudioBank::PlaySwitchChar() const {
    PlayBuffer(bufSwitchChar, NextPitchJitter(0.98f, 1.04f), 0.72f);
}

void AudioBank::PlayHackerAlert() const {
    PlayBuffer(bufHackerAlert, 1.0f, 0.85f);
}

void AudioBank::PlayAirBlast() const {
    PlayBuffer(bufAirBlast, NextPitchJitter(0.92f, 1.12f), 0.65f);
}

void AudioBank::PlayCircuitSnap() const {
    PlayBuffer(bufCircuitSnap, NextPitchJitter(0.95f, 1.08f), 0.76f);
}

void AudioBank::PlayCyberZap() const {
    PlayBuffer(bufCyberZap, NextPitchJitter(0.94f, 1.10f), 0.80f);
}

void AudioBank::PlaySprintBurst() const {
    PlayBuffer(bufSprintBurst, NextPitchJitter(0.96f, 1.08f), 0.58f);
}

void AudioBank::PlayCatPurr() const {
    PlayBuffer(bufCatPurr, NextPitchJitter(0.96f, 1.06f), 0.82f);
}

void AudioBank::PlayWaterSplash() const {
    PlayBuffer(bufWaterSplash, NextPitchJitter(0.95f, 1.06f), 0.76f);
}

void AudioBank::PlayPasteSquirt() const {
    PlayBuffer(bufPasteSquirt, NextPitchJitter(0.92f, 1.10f), 0.74f);
}

void AudioBank::PlaySizzle() const {
    PlayBuffer(bufSizzle, NextPitchJitter(0.94f, 1.12f), 0.64f);
}

void AudioBank::PlayTicketPing() const {
    PlayBuffer(bufTicketPing, 1.0f, 0.76f);
}

void AudioBank::PlayFlowChime(int streakLevel) const {
    static constexpr float kPitches[6] = {0.96f, 1.06f, 1.18f, 1.32f, 1.48f, 1.62f};
    const int idx = std::clamp(streakLevel - 1, 0, 5);
    PlayBuffer(bufSwitchChar, kPitches[idx], 0.80f);
    if (streakLevel >= 5) {
        PlayBuffer(bufFanfare, 1.08f, 0.85f);
    }
}

void AudioBank::PlayStampThump() const {
    PlayBuffer(bufImpact, 0.78f, 0.78f);
    PlayBuffer(bufCoin, 1.12f, 0.72f);
}

void AudioBank::PlayGoldenCrit() const {
    PlayBuffer(bufCoin, NextPitchJitter(1.24f, 1.36f), 0.62f);
}

void AudioBank::PlayQuestStep() const {
    PlayBuffer(bufQuestStep, NextPitchJitter(0.99f, 1.02f), 0.88f);
}

void AudioBank::PlayQuestComplete() const {
    PlayBuffer(bufQuestComplete, 1.0f, 0.94f);
}

void AudioBank::PlayBagPickup() const {
    PlayBuffer(bufBagPickup, NextPitchJitter(0.96f, 1.06f), 0.86f);
}

void AudioBank::PlaySlotSwitch() const {
    PlayBuffer(bufSlotSwitch, NextPitchJitter(0.95f, 1.06f), 0.72f);
}

void AudioBank::PlayEatCrunch() const {
    PlayBuffer(bufEatCrunch, NextPitchJitter(0.94f, 1.08f), 0.84f);
}

void AudioBank::PlayDrinkSip() const {
    PlayBuffer(bufDrinkSip, NextPitchJitter(0.96f, 1.06f), 0.86f);
}

void AudioBank::PlayCashRegister() const {
    PlayBuffer(bufCashRegister, NextPitchJitter(0.98f, 1.03f), 0.86f);
}

void AudioBank::PlayErrorBuzz() const {
    PlayBuffer(bufErrorBuzz, NextPitchJitter(0.97f, 1.03f), 0.82f);
}

void AudioBank::PlayModalWhoosh(bool open) const {
    PlayBuffer(open ? bufModalOpen : bufModalClose, NextPitchJitter(0.97f, 1.03f), 0.72f);
}

void AudioBank::PlayVoiceBlip(int portraitId, int spouseId) const {
    float basePitch = 1.00f;
    if (portraitId == 10) basePitch = 0.76f;      // Mr. Hale (rich baritone)
    else if (portraitId == 11) basePitch = GetSpouseArchetype(spouseId).voicePitch;
    else if (portraitId == 12) basePitch = 1.10f; // Dr. Vance (crisp clear)
    else if (portraitId == 13) basePitch = 0.94f; // Sam / Marcus (friendly mid)
    else if (portraitId == 14) basePitch = 1.38f; // Zero-Day Vex (sharp glitch)
    else if (portraitId == -2) basePitch = 1.54f; // Bit the Server Cat (chirp!)
    PlayBuffer(bufTypeBlip, basePitch * NextPitchJitter(0.94f, 1.08f), 0.64f);
}

void AudioBank::PlayCarHorn(int vehicleKind) const {
    float basePitch = 1.00f;
    if (vehicleKind == 3 || vehicleKind == 2) basePitch = 0.68f;      // City Bus / Delivery Van air-horn
    else if (vehicleKind == 1) basePitch = 1.10f;                     // Taxi perky toot
    else if (vehicleKind == 4 || vehicleKind == 5) basePitch = 1.26f; // Police / Ambulance chirp
    PlayBuffer(bufCarHorn, basePitch * NextPitchJitter(0.96f, 1.05f), 0.72f);
}

void AudioBank::PlayBoing() const {
    PlayBuffer(bufBoing, NextPitchJitter(0.94f, 1.08f), 0.80f);
}

void AudioBank::PlayPercussiveBonk() const {
    PlayBuffer(bufBonk, NextPitchJitter(0.94f, 1.06f), 0.86f);
}

void AudioBank::PlayPrinterJam() const {
    PlayBuffer(bufPrinterJam, NextPitchJitter(0.96f, 1.04f), 0.78f);
}

void AudioBank::PlaySadTrombone() const {
    PlayBuffer(bufSadTrombone, 1.0f, 0.76f);
}

void AudioBank::PlayCatMrrp() const {
    PlayBuffer(bufCatMrrp, NextPitchJitter(0.95f, 1.08f), 0.82f);
}

void AudioBank::UpdateDatacenterHum(bool inDatacenter, bool breakerTripped, float fanRpmRatio, float dt) {
    if (!initialized || !fanHumVoice.has_value()) return;
    const float targetVol = (inDatacenter && !breakerTripped)
                            ? (0.045f + 0.085f * std::clamp(fanRpmRatio, 0.1f, 1.2f)) * sfxGain
                            : 0.0f;
    if (sfxGain <= 0.001f) {
        fanHumVol = 0.0f;
    } else {
        fanHumVol = math::Lerp(fanHumVol, targetVol, std::clamp(dt * 4.0f, 0.0f, 1.0f));
    }
    if (fanHumVol > 0.008f) {
        if (fanHumVoice->getStatus() != sf::Sound::Status::Playing) {
            fanHumVoice->play();
        }
        fanHumVoice->setPitch(0.88f + 0.24f * std::clamp(fanRpmRatio, 0.0f, 1.0f));
        fanHumVoice->setVolume(std::clamp(fanHumVol, 0.0f, 1.0f) * 100.0f);
    } else if (fanHumVoice->getStatus() == sf::Sound::Status::Playing) {
        fanHumVoice->stop();
    }
}

void AudioBank::UpdateMusic(AppScreen screen, float bgmVolume01, float sfxVolume01, float dt,
                            bool breachActive, bool inHome, bool isRaining,
                            bool paused, bool windowFocused) {
    const float focusMult = windowFocused ? 1.0f : 0.0f;
    bgmGain = std::clamp(bgmVolume01, 0.0f, 1.0f) * focusMult;
    sfxGain = std::clamp(sfxVolume01, 0.0f, 1.0f) * focusMult;
    if (!initialized) return;

    // Instantly silence playing SFX voices when SFX is muted or window loses focus
    if (sfxGain <= 0.001f) {
        for (auto& v : activeVoices) {
            if (v.getStatus() == sf::Sound::Status::Playing) {
                v.setVolume(0.0f);
            }
        }
    }

    const bool playing = (screen == AppScreen::PLAYING);
    const float targetTitle  = (screen == AppScreen::TITLE_MENU || screen == AppScreen::CHAR_SELECT)
                             ? (0.34f * bgmGain) : 0.0f;
    const float targetIntro  = (screen == AppScreen::INTRO_STORY || (playing && inHome && !breachActive))
                             ? ((screen == AppScreen::INTRO_STORY ? 0.32f : 0.22f) * bgmGain) : 0.0f;
    const float targetPlay   = (playing && !inHome && !breachActive) ? (0.24f * bgmGain) : 0.0f;
    const float targetBreach = (playing && breachActive) ? (0.30f * bgmGain) : 0.0f;
    const float targetRain   = (playing && isRaining && !paused) ? (0.14f * sfxGain) : 0.0f;
    const float k = std::clamp(dt * 3.5f, 0.0f, 1.0f);

    auto fadeLoop = [&](std::optional<sf::Sound>& voice, float& curVol, float targetVol, bool snapMute) {
        if (!voice.has_value()) return;
        if (snapMute) {
            curVol = 0.0f;
        } else {
            curVol = math::Lerp(curVol, targetVol, k);
        }
        if (curVol > 0.006f) {
            if (voice->getStatus() != sf::Sound::Status::Playing) voice->play();
            voice->setVolume(std::clamp(curVol, 0.0f, 1.0f) * 100.0f);
        } else if (voice->getStatus() == sf::Sound::Status::Playing) {
            voice->stop();
        }
    };
    const bool snapBgm = (bgmGain <= 0.001f);
    const bool snapSfx = (sfxGain <= 0.001f);
    fadeLoop(titleBgmVoice, titleBgmCurVol, targetTitle, snapBgm);
    fadeLoop(introBgmVoice, introBgmCurVol, targetIntro, snapBgm);
    fadeLoop(playBgmVoice, playBgmCurVol, targetPlay, snapBgm);
    fadeLoop(breachBgmVoice, breachBgmCurVol, targetBreach, snapBgm);
    fadeLoop(rainVoice, rainCurVol, targetRain, snapSfx);
}

} // namespace yit
