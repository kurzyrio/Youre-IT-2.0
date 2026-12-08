#pragma once

#include "game_types.hpp"
#include <SFML/Audio/Sound.hpp>
#include <SFML/Audio/SoundBuffer.hpp>
#include <deque>
#include <optional>
#include <random>

namespace yit {

struct AudioBank {
    sf::SoundBuffer bufClick;
    sf::SoundBuffer bufCoin;
    sf::SoundBuffer bufDoor;
    sf::SoundBuffer bufImpact;
    sf::SoundBuffer bufAlert;
    sf::SoundBuffer bufBreaker;
    sf::SoundBuffer bufRepair;
    sf::SoundBuffer bufFootstepTile;
    sf::SoundBuffer bufFootstepWood;
    sf::SoundBuffer bufFootstepOutdoor;
    sf::SoundBuffer bufVending;
    sf::SoundBuffer bufHeal;
    sf::SoundBuffer bufRackOpen;
    sf::SoundBuffer bufFanHum;
    sf::SoundBuffer bufTitleBgm;
    sf::SoundBuffer bufIntroBgm;
    sf::SoundBuffer bufFanfare;
    sf::SoundBuffer bufTypeBlip;
    sf::SoundBuffer bufSwitchChar;
    sf::SoundBuffer bufHackerAlert;
    sf::SoundBuffer bufAirBlast;
    sf::SoundBuffer bufCircuitSnap;
    sf::SoundBuffer bufCyberZap;
    sf::SoundBuffer bufSprintBurst;
    sf::SoundBuffer bufCatPurr;
    sf::SoundBuffer bufWaterSplash;
    sf::SoundBuffer bufPasteSquirt;
    sf::SoundBuffer bufSizzle;
    sf::SoundBuffer bufTicketPing;
    sf::SoundBuffer bufPlayBgm;
    sf::SoundBuffer bufBreachBgm;
    sf::SoundBuffer bufRainLoop;

    // v2.9 Tactile Missions, Inventory & UI SFX Suite
    sf::SoundBuffer bufQuestStep;
    sf::SoundBuffer bufQuestComplete;
    sf::SoundBuffer bufBagPickup;
    sf::SoundBuffer bufSlotSwitch;
    sf::SoundBuffer bufEatCrunch;
    sf::SoundBuffer bufDrinkSip;
    sf::SoundBuffer bufCashRegister;
    sf::SoundBuffer bufErrorBuzz;
    sf::SoundBuffer bufModalOpen;
    sf::SoundBuffer bufModalClose;

    // v3.1 Procedural Comedy & Living-World SFX Suite
    sf::SoundBuffer bufCarHorn;
    sf::SoundBuffer bufBoing;
    sf::SoundBuffer bufBonk;
    sf::SoundBuffer bufPrinterJam;
    sf::SoundBuffer bufSadTrombone;
    sf::SoundBuffer bufCatMrrp;

    // Polyphonic voice pool (deque avoids moving active sf::Sound handles on push_back)
    mutable std::deque<sf::Sound> activeVoices;
    mutable std::mt19937 pitchRng{0x51A7F00Du};
    std::optional<sf::Sound> fanHumVoice;
    std::optional<sf::Sound> titleBgmVoice;
    std::optional<sf::Sound> introBgmVoice;
    std::optional<sf::Sound> playBgmVoice;
    std::optional<sf::Sound> breachBgmVoice;
    std::optional<sf::Sound> rainVoice;

    float fanHumVol = 0.0f;
    float titleBgmCurVol = 0.0f;
    float introBgmCurVol = 0.0f;
    float playBgmCurVol = 0.0f;
    float breachBgmCurVol = 0.0f;
    float rainCurVol = 0.0f;
    float sfxGain = 0.85f;
    float bgmGain = 0.65f;
    bool initialized = false;

    void Init();
    void Unload();
    void PlayClick() const;
    void PlayCoin() const;
    void PlayDoor() const;
    void PlayImpact() const;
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
    void UpdateDatacenterHum(bool inDatacenter, bool breakerTripped, float fanRpmRatio, float dt);
    void UpdateMusic(AppScreen screen, float bgmVolume01, float sfxVolume01, float dt,
                     bool breachActive = false, bool inHome = false, bool isRaining = false,
                     bool paused = false, bool windowFocused = true);

private:
    void PlayBuffer(const sf::SoundBuffer& buf, float pitch, float volume01) const;
    float NextPitchJitter(float minP, float maxP) const;
};

} // namespace yit
