#include "input.hpp"
#include <SFML/Window/Event.hpp>
#include <SFML/Window/Mouse.hpp>

namespace yit {

void InputState::ResetFrameEdges() {
    keysPressed.fill(false);
    textEntered.clear();
    backspacePressed = false;
    enterPressed = false;
    mouseLeftPressed = false;
    mouseLeftReleased = false;
    mouseRightReleased = false;
    uiConsumedClick = false;
    mouseWheelDelta = 0.0f;
    windowResized = false;
}

void InputState::PollEvents(sf::RenderWindow& window) {
    ResetFrameEdges();

    while (const auto event = window.pollEvent()) {
        if (event->is<sf::Event::Closed>()) {
            closeRequested = true;
        } else if (const auto* resized = event->getIf<sf::Event::Resized>()) {
            windowResized = true;
            resizedSize = resized->size;
        } else if (event->is<sf::Event::FocusGained>()) {
            windowFocused = true;
        } else if (event->is<sf::Event::FocusLost>()) {
            windowFocused = false;
            mouseLeftDown = false;
            backspaceHoldTimer = 0.0f;
            backspaceRepeatTimer = 0.0f;
            ResetFrameEdges();
        } else if (event->is<sf::Event::MouseEntered>()) {
            pointerInside = true;
        } else if (event->is<sf::Event::MouseLeft>()) {
            pointerInside = false;
        } else if (const auto* kp = event->getIf<sf::Event::KeyPressed>()) {
            if (!windowFocused) continue;
            const int idx = static_cast<int>(kp->code);
            if (idx >= 0 && idx < static_cast<int>(sf::Keyboard::KeyCount)) {
                keysPressed[static_cast<size_t>(idx)] = true;
            }
            if (kp->code == sf::Keyboard::Key::Backspace) {
                backspacePressed = true;
                backspaceHoldTimer = 0.0f;
                backspaceRepeatTimer = 0.0f;
            } else if (kp->code == sf::Keyboard::Key::Enter) {
                enterPressed = true;
            }
        } else if (const auto* te = event->getIf<sf::Event::TextEntered>()) {
            if (!windowFocused) continue;
            const char32_t u = te->unicode;
            if (u >= 32u && u <= 126u) {
                textEntered.push_back(static_cast<char>(u));
            }
        } else if (const auto* mbp = event->getIf<sf::Event::MouseButtonPressed>()) {
            if (!windowFocused) continue;
            if (mbp->button == sf::Mouse::Button::Left) {
                mouseLeftDown = true;
                mouseLeftPressed = true;
                mouseScreenPos = {static_cast<float>(mbp->position.x), static_cast<float>(mbp->position.y)};
            }
        } else if (const auto* mbr = event->getIf<sf::Event::MouseButtonReleased>()) {
            if (!windowFocused) continue;
            if (mbr->button == sf::Mouse::Button::Left) {
                mouseLeftDown = false;
                mouseLeftReleased = true;
                mouseScreenPos = {static_cast<float>(mbr->position.x), static_cast<float>(mbr->position.y)};
            } else if (mbr->button == sf::Mouse::Button::Right) {
                mouseRightReleased = true;
                mouseScreenPos = {static_cast<float>(mbr->position.x), static_cast<float>(mbr->position.y)};
            }
        } else if (const auto* mm = event->getIf<sf::Event::MouseMoved>()) {
            mouseScreenPos = {static_cast<float>(mm->position.x), static_cast<float>(mm->position.y)};
            pointerInside = true;
        } else if (const auto* mw = event->getIf<sf::Event::MouseWheelScrolled>()) {
            if (!windowFocused) continue;
            if (mw->wheel == sf::Mouse::Wheel::Vertical) {
                mouseWheelDelta += mw->delta;
            }
        }
    }

    windowFocused = window.hasFocus();
    if (!windowFocused) {
        ResetFrameEdges();
        mouseLeftDown = false;
        backspaceHoldTimer = 0.0f;
        backspaceRepeatTimer = 0.0f;
        return;
    }
    if (windowFocused) {
        const sf::Vector2i mp = sf::Mouse::getPosition(window);
        mouseScreenPos = {static_cast<float>(mp.x), static_cast<float>(mp.y)};
        const sf::Vector2u sz = window.getSize();
        pointerInside = (mp.x >= 0 && mp.y >= 0 &&
                         mp.x < static_cast<int>(sz.x) &&
                         mp.y < static_cast<int>(sz.y));
        mouseLeftDown = sf::Mouse::isButtonPressed(sf::Mouse::Button::Left);
    }
}

void InputState::UpdateTextKeyRepeat(float dt) {
    if (!windowFocused) {
        backspaceHoldTimer = 0.0f;
        backspaceRepeatTimer = 0.0f;
        return;
    }
    if (IsKeyDown(sf::Keyboard::Key::Backspace)) {
        backspaceHoldTimer += dt;
        if (backspaceHoldTimer >= 0.36f) {
            backspaceRepeatTimer += dt;
            if (backspaceRepeatTimer >= 0.055f) {
                backspaceRepeatTimer -= 0.055f;
                backspacePressed = true;
            }
        }
    } else {
        backspaceHoldTimer = 0.0f;
        backspaceRepeatTimer = 0.0f;
    }
}

bool InputState::IsKeyPressed(sf::Keyboard::Key key) const {
    if (!windowFocused) return false;
    const int idx = static_cast<int>(key);
    if (idx < 0 || idx >= static_cast<int>(sf::Keyboard::KeyCount)) return false;
    return keysPressed[static_cast<size_t>(idx)];
}

bool InputState::IsKeyDown(sf::Keyboard::Key key) const {
    if (!windowFocused) return false;
    return sf::Keyboard::isKeyPressed(key);
}

void InputState::ConsumeKey(sf::Keyboard::Key key) {
    const int idx = static_cast<int>(key);
    if (idx >= 0 && idx < static_cast<int>(sf::Keyboard::KeyCount)) {
        keysPressed[static_cast<size_t>(idx)] = false;
    }
    if (key == sf::Keyboard::Key::Enter) {
        enterPressed = false;
    } else if (key == sf::Keyboard::Key::Backspace) {
        backspacePressed = false;
    }
}

void InputState::ConsumeConfirmKeys() {
    ConsumeKey(sf::Keyboard::Key::Space);
    ConsumeKey(sf::Keyboard::Key::Enter);
    ConsumeKey(sf::Keyboard::Key::E);
}

} // namespace yit
