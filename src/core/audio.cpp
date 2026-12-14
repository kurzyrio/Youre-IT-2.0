#include "audio.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace yit {

namespace {

namespace fs = std::filesystem;

std::string ResolveAudioBaseDir() {
    for (const char* cand : {"assets/audio", "../assets/audio", "../../assets/audio"}) {
        if (fs::is_directory(cand)) {
            return cand;
        }
    }
    return "assets/audio";
}

bool LoadPoolVariants(const std::string& sfxDir, const std::string& id, int maxVariants, SfxPool& outPool) {
    outPool.variants.clear();
    outPool.lastIdx = 0;
    for (int i = 1; i <= maxVariants; ++i) {
        char suffix[16];
        std::snprintf(suffix, sizeof(suffix), "_%02d.wav", i);
        const std::string path = sfxDir + "/" + id + suffix;
        if (!fs::exists(path)) {
            if (i == 1) {
                const std::string fallback = sfxDir + "/" + id + ".wav";
                if (fs::exists(fallback)) {
                    sf::SoundBuffer buf;
                    if (buf.loadFromFile(fallback)) {
                        outPool.variants.push_back(std::move(buf));
                    }
                }
            }
            break;
        }
        sf::SoundBuffer buf;
        if (buf.loadFromFile(path)) {
            outPool.variants.push_back(std::move(buf));
        }
    }
    return !outPool.variants.empty();
}

std::unique_ptr<sf::Music> LoadLoopingMusic(const std::string& path) {
    if (!fs::exists(path)) return nullptr;
    auto m = std::make_unique<sf::Music>();
    if (!m->openFromFile(path)) return nullptr;
    m->setLooping(true);
    m->setVolume(0.0f);
    return m;
}

} // namespace

void AudioBank::Init() {
    if (initialized) return;

    const std::string base = ResolveAudioBaseDir();
    const std::string sfxDir = base + "/sfx";
    const std::string bgmDir = base + "/bgm";

    LoadPoolVariants(sfxDir, "ui_click",        3, sfxClick);
    LoadPoolVariants(sfxDir, "ui_type",         3, sfxType);
    LoadPoolVariants(sfxDir, "ui_slot",         3, sfxSlot);
    LoadPoolVariants(sfxDir, "ui_modal_open",   2, sfxModalOpen);
    LoadPoolVariants(sfxDir, "ui_modal_close",  2, sfxModalClose);
    LoadPoolVariants(sfxDir, "ui_error",        2, sfxError);
    LoadPoolVariants(sfxDir, "ui_switch_char",  2, sfxSwitchChar);
    LoadPoolVariants(sfxDir, "coin",            3, sfxCoin);
    LoadPoolVariants(sfxDir, "cash_register",   2, sfxCashRegister);
    LoadPoolVariants(sfxDir, "quest_step",      2, sfxQuestStep);
    LoadPoolVariants(sfxDir, "quest_complete",  1, sfxQuestComplete);
    LoadPoolVariants(sfxDir, "fanfare",         1, sfxFanfare);
    LoadPoolVariants(sfxDir, "step_tile",       4, sfxStepTile);
    LoadPoolVariants(sfxDir, "step_wood",       4, sfxStepWood);
    LoadPoolVariants(sfxDir, "step_outdoor",    4, sfxStepOutdoor);
    LoadPoolVariants(sfxDir, "door_latch",      3, sfxDoor);
    LoadPoolVariants(sfxDir, "sit_cushion",     2, sfxSit);
    LoadPoolVariants(sfxDir, "impact_thud",     2, sfxImpact);
    LoadPoolVariants(sfxDir, "delivery_arrive", 2, sfxDelivery);
    LoadPoolVariants(sfxDir, "rack_open",       2, sfxRackOpen);
    LoadPoolVariants(sfxDir, "breaker_clunk",   2, sfxBreaker);
    LoadPoolVariants(sfxDir, "repair_wrench",   3, sfxRepair);
    LoadPoolVariants(sfxDir, "circuit_snap",    3, sfxCircuitSnap);
    LoadPoolVariants(sfxDir, "air_blast",       3, sfxAirBlast);
    LoadPoolVariants(sfxDir, "paste_squirt",    3, sfxPasteSquirt);
    LoadPoolVariants(sfxDir, "cyber_zap",       3, sfxCyberZap);
    LoadPoolVariants(sfxDir, "alert_soft",      2, sfxAlert);
    LoadPoolVariants(sfxDir, "ticket_ping",     2, sfxTicketPing);
    LoadPoolVariants(sfxDir, "hacker_alert",    1, sfxHackerAlert);
    LoadPoolVariants(sfxDir, "vending_drop",    2, sfxVending);
    LoadPoolVariants(sfxDir, "heal_chime",      2, sfxHeal);
    LoadPoolVariants(sfxDir, "bag_pickup",      2, sfxBagPickup);
    LoadPoolVariants(sfxDir, "eat_crunch",      3, sfxEatCrunch);
    LoadPoolVariants(sfxDir, "drink_sip",       2, sfxDrinkSip);
    LoadPoolVariants(sfxDir, "cook_sizzle",     2, sfxSizzle);
    LoadPoolVariants(sfxDir, "sprint_burst",    2, sfxSprintBurst);
    LoadPoolVariants(sfxDir, "water_splash",    2, sfxWaterSplash);
    LoadPoolVariants(sfxDir, "cat_purr",        2, sfxCatPurr);
    LoadPoolVariants(sfxDir, "cat_mrrp",        2, sfxCatMrrp);
    LoadPoolVariants(sfxDir, "car_horn",        2, sfxCarHorn);
    LoadPoolVariants(sfxDir, "boing",           2, sfxBoing);
    LoadPoolVariants(sfxDir, "bonk",            2, sfxBonk);
    LoadPoolVariants(sfxDir, "printer_jam",     1, sfxPrinterJam);
    LoadPoolVariants(sfxDir, "sad_trombone",    1, sfxSadTrombone);

    // Seamless ambient loops
    if (fs::exists(sfxDir + "/amb_fan_hum_01.wav") && bufFanHum.loadFromFile(sfxDir + "/amb_fan_hum_01.wav")) {
        fanHumVoice.emplace(bufFanHum);
        fanHumVoice->setLooping(true);
        fanHumVoice->setVolume(0.0f);
    }
    if (fs::exists(sfxDir + "/amb_rain_01.wav") && bufRainLoop.loadFromFile(sfxDir + "/amb_rain_01.wav")) {
        rainVoice.emplace(bufRainLoop);
        rainVoice->setLooping(true);
        rainVoice->setVolume(0.0f);
    }

    // 4 Calm, mood-distinct stereo BGM loops
    musicTitle      = LoadLoopingMusic(bgmDir + "/bgm_title.wav");
    musicTown       = LoadLoopingMusic(bgmDir + "/bgm_town_cozy.wav");
    musicDatacenter = LoadLoopingMusic(bgmDir + "/bgm_datacenter_focus.wav");
    musicCrisis     = LoadLoopingMusic(bgmDir + "/bgm_crisis.wav");

    activeMood = MusicMood::NONE;
    pendingMood = MusicMood::NONE;
    musicFadeVol = 0.0f;
    musicCuttingOut = false;
    initialized = true;
}

void AudioBank::Unload() {
    if (!initialized) return;
    for (auto& v : activeVoices) v.stop();
    activeVoices.clear();
    if (fanHumVoice) { fanHumVoice->stop(); fanHumVoice.reset(); }
    if (rainVoice)   { rainVoice->stop(); rainVoice.reset(); }
    if (musicTitle)      { musicTitle->stop(); musicTitle.reset(); }
    if (musicTown)       { musicTown->stop(); musicTown.reset(); }
    if (musicDatacenter) { musicDatacenter->stop(); musicDatacenter.reset(); }
    if (musicCrisis)     { musicCrisis->stop(); musicCrisis.reset(); }
    activeMood = MusicMood::NONE;
    pendingMood = MusicMood::NONE;
    musicFadeVol = 0.0f;
    initialized = false;
}

float AudioBank::NextPitchJitter(float minP, float maxP) const {
    std::uniform_real_distribution<float> dist(minP, maxP);
    return dist(pitchRng);
}

void AudioBank::PlayBuffer(const sf::SoundBuffer& buf, float pitch, float volume01) const {
    if (!initialized || sfxGain <= 0.001f || buf.getSampleCount() == 0) return;

    while (!activeVoices.empty() && activeVoices.front().getStatus() == sf::SoundSource::Status::Stopped) {
        activeVoices.pop_front();
    }
    if (activeVoices.size() >= 28u) {
        activeVoices.front().stop();
        activeVoices.pop_front();
    }

    activeVoices.emplace_back(buf);
    sf::Sound& voice = activeVoices.back();
    voice.setPitch(std::clamp(pitch, 0.45f, 2.15f));
    voice.setVolume(std::clamp(volume01 * sfxGain, 0.0f, 1.0f) * 100.0f);
    voice.play();
}

void AudioBank::PlayPool(const SfxPool& pool, float pitchMin, float pitchMax, float volume01) const {
    if (!initialized || pool.empty() || sfxGain <= 0.001f) return;
    size_t idx = 0;
    if (pool.variants.size() > 1u) {
        std::uniform_int_distribution<size_t> dist(0, pool.variants.size() - 1u);
        idx = dist(pitchRng);
        if (idx == pool.lastIdx) {
            idx = (idx + 1u) % pool.variants.size();
        }
        pool.lastIdx = idx;
    }
    PlayBuffer(pool.variants[idx], NextPitchJitter(pitchMin, pitchMax), volume01);
}

sf::Music* AudioBank::GetMusicForMood(MusicMood mood) const {
    switch (mood) {
        case MusicMood::TITLE:            return musicTitle.get();
        case MusicMood::TOWN_COZY:        return musicTown.get();
        case MusicMood::DATACENTER_FOCUS: return musicDatacenter.get();
        case MusicMood::CRISIS:           return musicCrisis.get();
        default:                          return nullptr;
    }
}

void AudioBank::PlayClick() const           { PlayPool(sfxClick, 0.96f, 1.04f, 0.56f); }
void AudioBank::PlayCoin() const            { PlayPool(sfxCoin, 0.97f, 1.04f, 0.62f); }
void AudioBank::PlayDoor() const            { PlayPool(sfxDoor, 0.95f, 1.05f, 0.62f); }
void AudioBank::PlaySit() const             { PlayPool(sfxSit, 0.94f, 1.06f, 0.58f); }
void AudioBank::PlayImpact() const          { PlayPool(sfxImpact, 0.93f, 1.05f, 0.72f); }
void AudioBank::PlayDeliveryArrive() const  { PlayPool(sfxDelivery, 0.98f, 1.02f, 0.76f); }
void AudioBank::PlayAlert() const           { PlayPool(sfxAlert, 0.98f, 1.02f, 0.66f); }
void AudioBank::PlayBreaker() const         { PlayPool(sfxBreaker, 0.96f, 1.04f, 0.76f); }
void AudioBank::PlayRepair() const          { PlayPool(sfxRepair, 0.95f, 1.06f, 0.66f); }
void AudioBank::PlayVending() const         { PlayPool(sfxVending, 0.96f, 1.04f, 0.68f); }
void AudioBank::PlayHeal() const            { PlayPool(sfxHeal, 0.98f, 1.02f, 0.70f); }
void AudioBank::PlayRackOpen() const        { PlayPool(sfxRackOpen, 0.96f, 1.04f, 0.60f); }
void AudioBank::PlayFanfare() const         { PlayPool(sfxFanfare, 1.00f, 1.00f, 0.72f); }
void AudioBank::PlayTypeBlip() const        { PlayPool(sfxType, 0.94f, 1.08f, 0.34f); }
void AudioBank::PlaySwitchChar() const      { PlayPool(sfxSwitchChar, 0.97f, 1.04f, 0.60f); }
void AudioBank::PlayHackerAlert() const     { PlayPool(sfxHackerAlert, 1.00f, 1.00f, 0.74f); }
void AudioBank::PlayAirBlast() const        { PlayPool(sfxAirBlast, 0.94f, 1.08f, 0.58f); }
void AudioBank::PlayCircuitSnap() const     { PlayPool(sfxCircuitSnap, 0.96f, 1.06f, 0.64f); }
void AudioBank::PlayCyberZap() const        { PlayPool(sfxCyberZap, 0.94f, 1.08f, 0.66f); }
void AudioBank::PlaySprintBurst() const     { PlayPool(sfxSprintBurst, 0.96f, 1.05f, 0.42f); }
void AudioBank::PlayCatPurr() const         { PlayPool(sfxCatPurr, 0.96f, 1.04f, 0.70f); }
void AudioBank::PlayWaterSplash() const     { PlayPool(sfxWaterSplash, 0.94f, 1.06f, 0.62f); }
void AudioBank::PlayPasteSquirt() const     { PlayPool(sfxPasteSquirt, 0.94f, 1.08f, 0.56f); }
void AudioBank::PlaySizzle() const          { PlayPool(sfxSizzle, 0.95f, 1.06f, 0.54f); }
void AudioBank::PlayTicketPing() const      { PlayPool(sfxTicketPing, 0.98f, 1.03f, 0.66f); }
void AudioBank::PlayQuestStep() const       { PlayPool(sfxQuestStep, 0.99f, 1.03f, 0.68f); }
void AudioBank::PlayQuestComplete() const   { PlayPool(sfxQuestComplete, 1.00f, 1.00f, 0.74f); }
void AudioBank::PlayBagPickup() const       { PlayPool(sfxBagPickup, 0.96f, 1.05f, 0.60f); }
void AudioBank::PlaySlotSwitch() const      { PlayPool(sfxSlot, 0.96f, 1.06f, 0.44f); }
void AudioBank::PlayEatCrunch() const       { PlayPool(sfxEatCrunch, 0.94f, 1.06f, 0.64f); }
void AudioBank::PlayDrinkSip() const        { PlayPool(sfxDrinkSip, 0.96f, 1.05f, 0.62f); }
void AudioBank::PlayCashRegister() const    { PlayPool(sfxCashRegister, 0.98f, 1.02f, 0.66f); }
void AudioBank::PlayErrorBuzz() const       { PlayPool(sfxError, 0.97f, 1.03f, 0.60f); }
void AudioBank::PlayBoing() const           { PlayPool(sfxBoing, 0.94f, 1.06f, 0.66f); }
void AudioBank::PlayPercussiveBonk() const  { PlayPool(sfxBonk, 0.95f, 1.05f, 0.72f); }
void AudioBank::PlayPrinterJam() const      { PlayPool(sfxPrinterJam, 0.98f, 1.02f, 0.64f); }
void AudioBank::PlaySadTrombone() const     { PlayPool(sfxSadTrombone, 1.00f, 1.00f, 0.64f); }
void AudioBank::PlayCatMrrp() const         { PlayPool(sfxCatMrrp, 0.95f, 1.07f, 0.72f); }

void AudioBank::PlayFootstep(int surfaceKind, bool sprinting) const {
    const float vol = sprinting ? 0.44f : 0.32f;
    const float pLo = sprinting ? 1.03f : 0.95f;
    const float pHi = sprinting ? 1.12f : 1.05f;
    if (surfaceKind == 1)      PlayPool(sfxStepWood, pLo, pHi, vol);
    else if (surfaceKind == 2) PlayPool(sfxStepOutdoor, pLo, pHi, vol);
    else                       PlayPool(sfxStepTile, pLo, pHi, vol);
}

void AudioBank::PlayFlowChime(int streakLevel) const {
    static constexpr float kRatios[6] = {1.00f, 1.06f, 1.12f, 1.19f, 1.26f, 1.335f};
    const int idx = std::clamp(streakLevel - 1, 0, 5);
    const float p = kRatios[idx];
    PlayPool(sfxQuestStep, p, p, 0.66f);
}

void AudioBank::PlayStampThump() const {
    PlayPool(sfxImpact, 0.88f, 0.94f, 0.68f);
    PlayPool(sfxCircuitSnap, 1.08f, 1.14f, 0.45f);
}

void AudioBank::PlayGoldenCrit() const {
    PlayPool(sfxCoin, 1.12f, 1.16f, 0.64f);
    PlayPool(sfxQuestStep, 1.18f, 1.22f, 0.56f);
}

void AudioBank::PlayModalWhoosh(bool open) const {
    if (open) PlayPool(sfxModalOpen, 0.98f, 1.02f, 0.52f);
    else      PlayPool(sfxModalClose, 0.98f, 1.02f, 0.48f);
}

void AudioBank::PlayVoiceBlip(int portraitId, int spouseId) const {
    float basePitch = 1.00f;
    if (portraitId == 10)      basePitch = 0.78f; // Mr. Hale warm baritone keycap/wood tap
    else if (portraitId == 11) basePitch = std::clamp(GetSpouseArchetype(spouseId).voicePitch * 0.92f, 0.88f, 1.18f);
    else if (portraitId == 12) basePitch = 1.08f; // Dr. Vance calm tone
    else if (portraitId == 13) basePitch = 0.98f; // Sam / Marcus friendly
    else if (portraitId == 14) basePitch = 1.18f; // Zero-Day Vex crisp
    else if (portraitId == -2) { PlayCatMrrp(); return; }
    else                       basePitch = 1.00f;
    PlayPool(sfxType, basePitch * 0.95f, basePitch * 1.05f, 0.30f);
}

void AudioBank::PlayCarHorn(int vehicleKind) const {
    float p = 1.00f;
    if (vehicleKind == 3) p = 0.72f;      // City bus deeper horn
    else if (vehicleKind == 2) p = 0.86f; // Delivery van
    else if (vehicleKind == 1) p = 1.08f; // Taxi
    PlayPool(sfxCarHorn, p * 0.97f, p * 1.03f, 0.54f);
}

void AudioBank::UpdateDatacenterHum(bool inDatacenter, bool breakerTripped, float fanRpmRatio, float dt,
                                    bool paused) {
    if (!initialized || !fanHumVoice.has_value()) return;
    const float targetVol = (inDatacenter && !breakerTripped && !paused)
                          ? std::clamp(0.10f + 0.14f * fanRpmRatio, 0.08f, 0.24f)
                          : 0.0f;
    const float rate = paused ? 9.0f : 3.0f;
    fanHumVol += (targetVol - fanHumVol) * std::min(1.0f, dt * rate);
    const float outVol = fanHumVol * sfxGain;

    if (outVol > 0.004f) {
        if (fanHumVoice->getStatus() != sf::SoundSource::Status::Playing) {
            fanHumVoice->play();
        }
        fanHumVoice->setPitch(0.92f + 0.16f * std::clamp(fanRpmRatio, 0.0f, 1.0f));
        fanHumVoice->setVolume(std::clamp(outVol, 0.0f, 1.0f) * 100.0f);
    } else if (fanHumVoice->getStatus() == sf::SoundSource::Status::Playing) {
        fanHumVoice->stop();
    }
}

void AudioBank::UpdateMusic(AppScreen screen, float bgmVolume01, float sfxVolume01, float dt,
                            bool breachActive, bool inDatacenter, bool isRaining,
                            bool paused, bool windowFocused) {
    if (!initialized) return;
    bgmGain = std::clamp(bgmVolume01, 0.0f, 1.0f);
    sfxGain = std::clamp(sfxVolume01, 0.0f, 1.0f);

    const float focusScale = windowFocused ? 1.0f : 0.0f;

    // Select distinct mood track for each screen/area
    MusicMood desiredMood = MusicMood::NONE;
    if (screen == AppScreen::TITLE_MENU || screen == AppScreen::CHAR_SELECT) {
        desiredMood = MusicMood::TITLE;
    } else if (screen == AppScreen::INTRO_STORY) {
        desiredMood = MusicMood::TOWN_COZY;
    } else if (screen == AppScreen::PLAYING) {
        if (breachActive)      desiredMood = MusicMood::CRISIS;
        else if (inDatacenter) desiredMood = MusicMood::DATACENTER_FOCUS;
        else                   desiredMood = MusicMood::TOWN_COZY;
    }

    // Crisp hard/clean cut whenever mood changes (fade current track to 0 in ~0.20s, stop, then enter new mood!)
    if (desiredMood != activeMood) {
        pendingMood = desiredMood;
        if (activeMood == MusicMood::NONE) {
            activeMood = pendingMood;
            musicFadeVol = 0.0f;
            musicCuttingOut = false;
            if (sf::Music* m = GetMusicForMood(activeMood)) {
                m->setPlayingOffset(sf::Time::Zero);
                m->setVolume(0.0f);
                m->play();
            }
        } else {
            musicCuttingOut = true;
        }
    }

    if (musicCuttingOut) {
        musicFadeVol = std::max(0.0f, musicFadeVol - dt * 5.2f); // Crisp ~0.19s fade-to-silence cut!
        if (sf::Music* cur = GetMusicForMood(activeMood)) {
            cur->setVolume(musicFadeVol * bgmGain * focusScale * 100.0f);
            if (musicFadeVol <= 0.002f) {
                cur->stop();
            }
        }
        if (musicFadeVol <= 0.002f) {
            activeMood = pendingMood;
            musicCuttingOut = false;
            if (sf::Music* nxt = GetMusicForMood(activeMood)) {
                nxt->setPlayingOffset(sf::Time::Zero);
                nxt->setVolume(0.0f);
                if (!paused) nxt->play();
            }
        }
    } else if (sf::Music* cur = GetMusicForMood(activeMood)) {
        // Calm per-mood mix headroom (in-game sits noticeably softer under SFX than Title!)
        float moodMix = 0.62f;
        if (activeMood == MusicMood::TITLE)            moodMix = 0.68f;
        else if (activeMood == MusicMood::TOWN_COZY)   moodMix = 0.44f;
        else if (activeMood == MusicMood::DATACENTER_FOCUS) moodMix = 0.36f;
        else if (activeMood == MusicMood::CRISIS)      moodMix = 0.48f;

        if (paused || !windowFocused) {
            // True Game Pause: cleanly duck to zero and pause playback!
            musicFadeVol = std::max(0.0f, musicFadeVol - dt * 6.5f);
            cur->setVolume(musicFadeVol * bgmGain * 100.0f);
            if (musicFadeVol <= 0.002f && cur->getStatus() == sf::SoundSource::Status::Playing) {
                cur->pause();
            }
        } else {
            if (bgmGain > 0.005f) {
                if (cur->getStatus() != sf::SoundSource::Status::Playing) {
                    cur->play();
                }
                const float target = moodMix;
                musicFadeVol += (target - musicFadeVol) * std::min(1.0f, dt * 3.0f);
                cur->setVolume(std::clamp(musicFadeVol * bgmGain, 0.0f, 1.0f) * 100.0f);
            } else {
                musicFadeVol = 0.0f;
                cur->setVolume(0.0f);
                if (cur->getStatus() == sf::SoundSource::Status::Playing) cur->pause();
            }
        }
    }

    // Gentle Cozy Rain Ambience (strictly paused on Pause Menu!)
    if (rainVoice.has_value()) {
        const float rTarget = (screen == AppScreen::PLAYING && isRaining && !paused && windowFocused)
                            ? (inDatacenter ? 0.14f : 0.34f)
                            : 0.0f;
        rainCurVol += (rTarget - rainCurVol) * std::min(1.0f, dt * (paused ? 8.0f : 2.2f));
        const float outR = rainCurVol * sfxGain;
        if (outR > 0.004f) {
            if (rainVoice->getStatus() != sf::SoundSource::Status::Playing) {
                rainVoice->play();
            }
            rainVoice->setVolume(std::clamp(outR, 0.0f, 1.0f) * 100.0f);
        } else if (rainVoice->getStatus() == sf::SoundSource::Status::Playing) {
            rainVoice->stop();
        }
    }
}

} // namespace yit
