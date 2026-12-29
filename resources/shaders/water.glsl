uniform vec2 waterwave; // Amplitude in tiles, and phase in radians. The amplitude is zero in MM7.

// Moves the still water texture of MM6 in waves.
vec2 waveTexCoords(vec2 uv) {
    if (waterwave.x == 0.0)
        return uv;
    vec2 angles = radians(360.0) * uv.yx + waterwave.y;
    return fract(uv + waterwave.x * vec2(cos(angles.x), sin(angles.y)));
}
