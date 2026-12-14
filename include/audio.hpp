#pragma once

#include "game_types.hpp"
#include <SFML/Audio/Music.hpp>
#include <SFML/Audio/Sound.hpp>
#include <SFML/Audio/SoundBuffer.hpp>
#include <deque>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace yit {

struct SfxPool {
    std::vector<sf::SoundBuffer> variants;
    mutable size_t lastIdx = 0;

    bool empty() const { return variants.empty(); }
};

enum class MusicMood : int {
    NONE = 0,
    TITLE = 1,
    TOWN_COZY = 2,
    DATACENTER_FOCUS = 3,
    CRISIS = 4
};

struct AudioBank {
    // sfx-skill exported 16-bit 48 kHz WAV variant pools (warm tactile cozy foley)
    SfxPool sfxClick;
    SfxPool sfxType;
    SfxPool sfxSlot;
    SfxPool sfxModalOpen;
    SfxPool sfxModalClose;
    SfxPool sfxError;
    SfxPool sfxSwitchChar;
    SfxPool sfxCoin;
    SfxPool sfxCashRegister;
    SfxPool sfxQuestStep;
    SfxPool sfxQuestComplete;
    SfxPool sfxFanfare;
    SfxPool sfxStepTile;
    SfxPool sfxStepWood;
    SfxPool sfxStepOutdoor;
    SfxPool sfxDoor;
    SfxPool sfxSit;
    SfxPool sfxImpact;
    SfxPool sfxDelivery;
    SfxPool sfxRackOpen;
    SfxPool sfxBreaker;
    SfxPool sfxRepair;
    SfxPool sfxCircuitSnap;
    SfxPool sfxAirBlast;
    SfxPool sfxPasteSquirt;
    SfxPool sfxCyberZap;
    SfxPool sfxAlert;
    SfxPool sfxTicketPing;
    SfxPool sfxHackerAlert;
    SfxPool sfxVending;
    SfxPool sfxHeal;
    SfxPool sfxBagPickup;
    SfxPool sfxEatCrunch;
    SfxPool sfxDrinkSip;
    SfxPool sfxSizzle;
    SfxPool sfxSprintBurst;
    SfxPool sfxWaterSplash;
    SfxPool sfxCatPurr;
    SfxPool sfxCatMrrp;
    SfxPool sfxCarHorn;
    SfxPool sfxBoing;
    SfxPool sfxBonk;
    SfxPool sfxPrinterJam;
    SfxPool sfxSadTrombone;

    // Seamless stereo ambience loops (sfx-skill)
    sf::SoundBuffer bufFanHum;
    sf::SoundBuffer bufRainLoop;

    // Polyphonic voice pool + persistent ambient voices
    mutable std::deque<sf::Sound> activeVoices;
    mutable std::mt19937 pitchRng{0x51A7F00Du};
    std::optional<sf::Sound> fanHumVoice;
    std::optional<sf::Sound> rainVoice;

    // 4 Mood-distinct streaming stereo BGM tracks with hard/clean cut transitions
    std::unique_ptr<sf::Music> musicTitle;
    std::unique_ptr<sf::Music> musicTown;
    std::unique_ptr<sf::Music> musicDatacenter;
    std::unique_ptr<sf::Music> musicCrisis;

    MusicMood activeMood = MusicMood::NONE;
    MusicMood pendingMood = MusicMood::NONE;
    float musicFadeVol = 0.0f;
    bool musicCuttingOut = false;

    float fanHumVol = 0.0f;
    float rainCurVol = 0.0f;
    float sfxGain = 0.85f;
    float bgmGain = 0.55f;
    bool initialized = false;

    void Init();
    void Unload();
    void PlayClick() const;
    void PlayCoin() const;
    void PlayDoor() const;
    void PlaySit() const;
    void PlayImpact() const;
    void PlayDeliveryArrive() const;
    void PlayAlert() const;
    void PlayBreaker() const;
    void PlayRepair() const;
    void PlayFootstep(int surfaceKind, bool sprinting = false) const;
    void PlayVending() const;
    void PlayHeal() const;
    void PlayRackOpen() const;
    void PlayFanfare() const;
    void PlayTypeBlip() const;
    void PlaySwitchChar() const;
    void PlayHackerAlert() const;
    void PlayAirBlast() const;
    void PlayCircuitSnap() const;
    void PlayCyberZap() const;
    void PlaySprintBurst() const;
    void PlayCatPurr() const;
    void PlayWaterSplash() const;
    void PlayPasteSquirt() const;
    void PlaySizzle() const;
    void PlayTicketPing() const;
    void PlayFlowChime(int streakLevel) const;
    void PlayStampThump() const;
    void PlayGoldenCrit() const;
    void PlayQuestStep() const;
    void PlayQuestComplete() const;
    void PlayBagPickup() const;
    void PlaySlotSwitch() const;
    void PlayEatCrunch() const;
    void PlayDrinkSip() const;
    void PlayCashRegister() const;
    void PlayErrorBuzz() const;
    void PlayModalWhoosh(bool open) const;
    void PlayVoiceBlip(int portraitId, int spouseId = 0) const;
    void PlayCarHorn(int vehicleKind) const;
    void PlayBoing() const;
    void PlayPercussiveBonk() const;
    void PlayPrinterJam() const;
    void PlaySadTrombone() const;
    void PlayCatMrrp() const;

    void UpdateDatacenterHum(bool inDatacenter, bool breakerTripped, float fanRpmRatio, float dt,
                             bool paused = false);
    void UpdateMusic(AppScreen screen, float bgmVolume01, float sfxVolume01, float dt,
                     bool breachActive = false, bool inDatacenter = false, bool isRaining = false,
                     bool paused = false, bool windowFocused = true);

private:
    void PlayPool(const SfxPool& pool, float pitchMin, float pitchMax, float volume01) const;
    void PlayBuffer(const sf::SoundBuffer& buf, float pitch, float volume01) const;
    float NextPitchJitter(float minP, float maxP) const;
    sf::Music* GetMusicForMood(MusicMood mood) const;
};

} // namespace yit
