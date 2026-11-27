#pragma once

#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace yit::math {

inline glm::vec2 ToGlm(sf::Vector2f v) {
    return {v.x, v.y};
}

inline sf::Vector2f ToSf(glm::vec2 v) {
    return {v.x, v.y};
}

inline float TwoPi() {
    return glm::two_pi<float>();
}

inline float Length(sf::Vector2f v) {
    return glm::length(ToGlm(v));
}

inline float Distance(sf::Vector2f a, sf::Vector2f b) {
    return glm::distance(ToGlm(a), ToGlm(b));
}

inline sf::Vector2f SafeNormalize(sf::Vector2f v) {
    glm::vec2 g = ToGlm(v);
    float len = glm::length(g);
    if (len <= 1e-6f) {
        return {0.0f, 0.0f};
    }
    return ToSf(g / len);
}

inline float Lerp(float a, float b, float t) {
    return glm::mix(a, b, t);
}

inline sf::Vector2f Lerp(sf::Vector2f a, sf::Vector2f b, float t) {
    return ToSf(glm::mix(ToGlm(a), ToGlm(b), t));
}

inline sf::Vector2f RoundVec(sf::Vector2f v) {
    return ToSf(glm::round(ToGlm(v)));
}

inline sf::Vector2f FloorVec(sf::Vector2f v) {
    return ToSf(glm::floor(ToGlm(v)));
}

inline float ExpDampFactor(float lambda, float dt) {
    return 1.0f - std::exp(-lambda * dt);
}

inline float DistPointToRect(sf::Vector2f pt, const sf::FloatRect& r) {
    glm::vec2 p = ToGlm(pt);
    glm::vec2 rMin = ToGlm(r.position);
    glm::vec2 rMax = ToGlm(r.position + r.size);
    return glm::distance(p, glm::clamp(p, rMin, rMax));
}

inline bool RectIntersects(const sf::FloatRect& a, const sf::FloatRect& b) {
    return a.findIntersection(b).has_value();
}

inline bool RectContains(const sf::FloatRect& r, sf::Vector2f pt) {
    return r.contains(pt);
}

} // namespace yit::math
