#version 120

uniform sampler2D texture;
uniform vec2 uResolution;
uniform float uTime;
uniform float uNightFactor;
uniform float uSunsetFactor;
uniform float uRainFactor;
uniform float uHeatShimmer;
uniform float uFlashAmount;
uniform vec3 uEmergencyTint;
uniform float uEmergencyStrength;
uniform int uLightCount;
uniform vec4 uLightPosRad[24];
uniform vec3 uLightColor[24];

float bayer4x4(vec2 fragPos) {
    vec2 p = mod(floor(fragPos * 0.5), 4.0);
    int x = int(p.x);
    int y = int(p.y);
    int idx = y * 4 + x;
    if (idx == 0)  return 0.0  / 16.0;
    if (idx == 1)  return 8.0  / 16.0;
    if (idx == 2)  return 2.0  / 16.0;
    if (idx == 3)  return 10.0 / 16.0;
    if (idx == 4)  return 12.0 / 16.0;
    if (idx == 5)  return 4.0  / 16.0;
    if (idx == 6)  return 14.0 / 16.0;
    if (idx == 7)  return 6.0  / 16.0;
    if (idx == 8)  return 3.0  / 16.0;
    if (idx == 9)  return 11.0 / 16.0;
    if (idx == 10) return 1.0  / 16.0;
    if (idx == 11) return 9.0  / 16.0;
    if (idx == 12) return 15.0 / 16.0;
    if (idx == 13) return 7.0  / 16.0;
    if (idx == 14) return 13.0 / 16.0;
    return 5.0 / 16.0;
}

void main() {
    vec2 uv = gl_TexCoord[0].xy;

    // 1. Subtle rising thermal shimmer during Heatwaves or >83C Datacenter overheat
    if (uHeatShimmer > 0.005) {
        float wave = sin(uv.y * 54.0 - uTime * 7.5 + sin(uv.x * 18.0) * 1.4);
        uv.x += wave * 0.0014 * uHeatShimmer;
        uv = clamp(uv, vec2(0.001), vec2(0.999));
    }

    vec4 src = texture2D(texture, uv);
    vec3 col = src.rgb;

    // 2. Selective crisp emissive bloom (only bright windows, neon signs, LEDs, fountain sparkles)
    vec2 px = vec2(2.0) / max(uResolution, vec2(1.0));
    vec3 b0 = texture2D(texture, uv + vec2( px.x,  0.0)).rgb;
    vec3 b1 = texture2D(texture, uv + vec2(-px.x,  0.0)).rgb;
    vec3 b2 = texture2D(texture, uv + vec2( 0.0,  px.y)).rgb;
    vec3 b3 = texture2D(texture, uv + vec2( 0.0, -px.y)).rgb;
    vec3 avgN = (b0 + b1 + b2 + b3) * 0.25;
    float hiLuma = max(0.0, dot(avgN, vec3(0.299, 0.587, 0.114)) - 0.72);
    float bloomAmt = mix(0.22, 0.58, max(uNightFactor, uSunsetFactor * 0.65));
    col += avgN * hiLuma * bloomAmt;

    // 3. Physically inspired Time-of-Day ambient & split-tone grading
    vec3 noonTint   = vec3(1.02, 1.01, 0.99);
    vec3 sunsetTint = vec3(1.10, 0.87, 0.72);
    vec3 nightTint  = vec3(0.42, 0.49, 0.74);

    vec3 ambient = mix(noonTint, sunsetTint, uSunsetFactor);
    ambient = mix(ambient, nightTint, uNightFactor);

    // Cozy rain cool-slate overcast balance
    vec3 rainTint = vec3(0.84, 0.90, 0.98);
    ambient = mix(ambient, ambient * rainTint, uRainFactor * 0.55);

    // 4. HD-2D Dynamic Multi-Light Point Illumination with subtle Bayer pixel-art dither bands
    float aspect = uResolution.x / max(uResolution.y, 1.0);
    vec3 lightAccum = vec3(0.0);
    float dither = (bayer4x4(gl_FragCoord.xy) - 0.5) * 0.085;

    for (int i = 0; i < 24; ++i) {
        if (i >= uLightCount) break;
        vec2 delta = uv - uLightPosRad[i].xy;
        delta.x *= aspect;
        float rad = max(0.01, uLightPosRad[i].z);
        float dist01 = length(delta) / rad;
        if (dist01 < 1.0) {
            float falloff = clamp(1.0 - dist01, 0.0, 1.0);
            falloff = falloff * falloff * (3.0 - 2.0 * falloff);
            // Soft pixel-stepped light ring so illumination harmonizes with pixel sprites!
            float stepped = floor(clamp(falloff + dither, 0.0, 1.0) * 7.0) / 7.0;
            float finalF = mix(falloff, stepped, 0.42);
            lightAccum += uLightColor[i] * (finalF * uLightPosRad[i].w);
        }
    }

    // Apply ambient + dynamic lights (prevent clipping bright spots harshly)
    vec3 lit = col * (ambient + lightAccum * 1.08) + lightAccum * 0.16;

    // 5. Diagonal golden sunbeams during Dawn / Sunset / Clear Morning (uv.y=1 at top of RenderTexture)
    float beamStrength = (1.0 - uNightFactor) * (1.0 - uRainFactor * 0.85) * (0.12 + 0.36 * uSunsetFactor);
    if (beamStrength > 0.01) {
        float rayCoord = uv.x * 5.2 - uv.y * 2.1;
        float rays = pow(max(0.0, sin(rayCoord) * 0.5 + 0.5), 3.0) * (0.35 + 0.65 * uv.y);
        vec3 sunCol = mix(vec3(1.0, 0.96, 0.82), vec3(1.0, 0.72, 0.42), uSunsetFactor);
        lit += sunCol * rays * beamStrength * 0.22;
    }

    // 6. Subtle wet-rain sheen & storm lightning sky flash
    if (uRainFactor > 0.05) {
        float luma = dot(lit, vec3(0.299, 0.587, 0.114));
        lit += vec3(0.05, 0.08, 0.12) * smoothstep(0.45, 0.85, luma) * uRainFactor * 0.25;
    }
    if (uFlashAmount > 0.005) {
        lit = mix(lit, lit + vec3(0.76, 0.86, 1.0), clamp(uFlashAmount * 0.55, 0.0, 0.65));
    }

    // 7. Datacenter Breaker / Overheat atmospheric emergency grading
    if (uEmergencyStrength > 0.005) {
        lit = mix(lit, lit * 0.55 + uEmergencyTint * 0.45, clamp(uEmergencyStrength, 0.0, 0.55));
    }

    // 8. Gentle framing vignette (preserves cozy crisp readability)
    vec2 vc = uv - vec2(0.5);
    float vig = 1.0 - dot(vc, vc) * mix(0.22, 0.46, uNightFactor);
    lit *= clamp(vig, 0.68, 1.02);

    gl_FragColor = vec4(clamp(lit, 0.0, 1.0), src.a) * gl_Color;
}
