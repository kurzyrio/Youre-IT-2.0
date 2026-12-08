#pragma once

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/System/Vector2.hpp>
#include <SFML/Window/Keyboard.hpp>
#include <array>
#include <string>

namespace yit {

struct InputState {
    std::array<bool, sf::Keyboard::KeyCount> keysPressed{};
    std::string textEntered;
    bool backspacePressed = false;
    bool enterPressed = false;
    float backspaceHoldTimer = 0.0f;
    float backspaceRepeatTimer = 0.0f;
    sf::Vector2f mouseScreenPos{0.0f, 0.0f};
    bool mouseLeftDown = false;
    bool mouseLeftPressed = false;
    bool mouseLeftReleased = false;
    bool mouseRightReleased = false;
    bool uiConsumedClick = false;
    float mouseWheelDelta = 0.0f;
    bool windowFocused = true;
    bool windowResized = false;
    sf::Vector2u resizedSize{0u, 0u};
    bool pointerInside = false;
    bool closeRequested = false;

    void PollEvents(sf::RenderWindow& window);
    void UpdateTextKeyRepeat(float dt);
    void ResetFrameEdges();

    bool IsKeyPressed(sf::Keyboard::Key key) const;
    bool IsKeyDown(sf::Keyboard::Key key) const;
    void ConsumeKey(sf::Keyboard::Key key);
    void ConsumeConfirmKeys();
};

} // namespace yit
