#version 120

uniform sampler2D texture;
uniform float uTime;
uniform float uWindStrength;
uniform float uPhaseOffset;
uniform vec2 uTexSize;

void main() {
    vec2 uv = gl_TexCoord[0].xy;

    // Rooted cleanly at bottom (uv.y = 1.0), gentle horizontal breeze shear near top crown (uv.y = 0.0)
    float heightFactor = pow(clamp(1.0 - uv.y, 0.0, 1.0), 1.45);
    float gust = sin(uTime * 2.1 + uPhaseOffset + uv.y * 2.4)
               + 0.35 * sin(uTime * 4.3 + uPhaseOffset * 1.7);
    float shiftPx = gust * uWindStrength * heightFactor * 1.35;

    // Snap strictly to whole pixel texels so sprites NEVER blur or sub-pixel shimmer!
    float snappedPx = floor(shiftPx + 0.5);
    vec2 warpedUv = uv + vec2(snappedPx / max(uTexSize.x, 1.0), 0.0);

    if (warpedUv.x < 0.0 || warpedUv.x > 1.0 || warpedUv.y < 0.0 || warpedUv.y > 1.0) {
        gl_FragColor = vec4(0.0);
        return;
    }

    vec4 col = texture2D(texture, warpedUv);
    gl_FragColor = col * gl_Color;
}
