#include "precision.glsl"
#include "lighting.glsl"
#include "water.glsl"

in vec4 vertexColour;
in vec2 texuv;
flat in float olayer;
in vec3 vsPos;
in vec3 vsNorm;
flat in int vsAttrib;
flat in int vsSector;

out vec4 FragColour;

uniform int waterframe;
uniform Sunlight sun;
uniform vec3 CameraPos;
uniform int flowtimer;
uniform int flowtimerms; // TODO(Nik-RE-dev): use a single timer for everything
uniform int watertiles;
uniform int texturescale;
uniform float gamma;

#define num_point_lights 40
uniform PointLight fspointlights[num_point_lights];
uniform int numPointLights;
uniform float maxLight;

uniform sampler2DArray textureArray0;

uniform bool useSectorLights;
uniform sampler2D sectorLights; // Rows are sectors: light level and number of lights, then position and radius of each.

// Light level change from a light, from -30 at the light to 0 at its radius.
float lightLevelStep(vec3 position, float radius, vec3 normal) {
    vec3 toLight = position - vsPos;
    if (radius < 1.0 || dot(toLight, normal) < 0.0)
        return 0.0;
    return min(30.0 * length(toLight) / radius - 30.0, 0.0);
}

// Brightness from 0 to 1. MM6 has 32 light levels, 0 is the brightest.
float sectorBrightness(vec3 normal) {
    vec4 sector = texelFetch(sectorLights, ivec2(0, vsSector), 0);
    float level = sector.x;
    for (int i = 1; i <= int(sector.y); i++) {
        vec4 light = texelFetch(sectorLights, ivec2(i, vsSector), 0);
        level += lightLevelStep(light.xyz, light.w, normal);
    }
    for (int i = 0; i < numPointLights; i++)
        level += lightLevelStep(fspointlights[i].position, fspointlights[i].radius, normal);
    return 1.0 - clamp(level, 0.0, 31.0) / 32.0;
}

void main() {
    vec3 fragnorm = normalize(vsNorm);
    vec3 fragviewdir = normalize(CameraPos - vsPos);

    vec4 fragcol = vec4(1.0);
    vec2 texcoords = vec2(0.0);
    vec2 texuvmod = vec2(0.0);
    vec2 deltas = vec2(0.0);
    ivec3 texsize = textureSize(textureArray0,0) / texturescale;

    // texture flow mods
    if (abs(vsNorm.z) >= 0.9) {
        if ((vsAttrib & 0x400) > 0) texuvmod.y = 1.0;
        if ((vsAttrib & 0x800) > 0) texuvmod.y = -1.0;
    } else {
        if ((vsAttrib & 0x400) > 0) texuvmod.y = -1.0;
        if ((vsAttrib & 0x800) > 0) texuvmod.y = 1.0;
    }

    if ((vsAttrib & 0x1000) > 0) {
        texuvmod.x = -1.0;
    } else if ((vsAttrib & 0x2000) > 0) {
        texuvmod.x = 1.0;
    }

    if ((vsAttrib & 0x4000) > 0 || (vsAttrib & 0x2) > 0) {
        // Portals & fluids.
        // In-out movement.
        float pongperiod = mod(float(flowtimerms), 8000.0);
        float pongradians = pongperiod * radians(360.0) / 8000.0;
        float pongprogress = sin(pongradians);
        deltas.x = pongprogress * float(texsize.x) * 0.01 * sin(texuv.x / float(texsize.x) * radians(360.0));
        deltas.y = pongprogress * float(texsize.y) * 0.01 * sin(texuv.y / float(texsize.y) * radians(360.0));

        // Swirling movement.
        float flowperiod = mod(float(flowtimerms), 5000.0);
        float flowradians = flowperiod * radians(360.0) / 5000.0;
        deltas.x += float(texsize.x) * 0.01 * sin(flowradians + texuv.y / float(texsize.y) * radians(360.0));
        deltas.y += float(texsize.y) * 0.01 * cos(flowradians + texuv.x / float(texsize.x) * radians(360.0));

        // Small ripples.
        // TODO(captainurist): radians(360 * 32) looks better on portals, radians(360 * 16) looks better on lava,
        //                     but we don't have a way to differentiate, 0x4000 and 0x2 is set on both. Settling on
        //                     radians(360 * 24).
        float rippleperiod = mod(float(flowtimerms), 2000.0);
        float rippleradians = rippleperiod * radians(360.0) / 2000.0;
        deltas.x = deltas.x - float(texsize.x) * 0.005 * cos(rippleradians + (texuv.y + deltas.y) / float(texsize.y) * radians(360.0 * 24.0));
    } else {
        deltas.x = texuvmod.x * mod(float(flowtimer), float(texsize.x));
        deltas.y = texuvmod.y * mod(float(flowtimer), float(texsize.y));
    }

    texcoords.x = (deltas.x + texuv.x) / float(texsize.x);
    texcoords.y = (deltas.y + texuv.y) / float(texsize.y);
    fragcol = texture(textureArray0, vec3(texcoords.x,texcoords.y,olayer));

    // Layer 0 is the water tile, flow flags on it disable the animation.
    if ((watertiles == 1) && (olayer == 0.0) && (vsAttrib & 0x3C00) == 0)
        fragcol = texture(textureArray0, vec3(waveTexCoords(texcoords),waterframe));


    vec3 result = CalcSunLight(sun, fragnorm, fragviewdir, vec3(1)); //fragcol.rgb);
    result = clamp(result, 0.0, 0.85);

    if (numPointLights > 0)
        result += CalcPointLight(fspointlights[0], fragnorm, vsPos, fragviewdir);

    // stack stationary
    for(int i = 1; i < numPointLights; i++) {
        if (fspointlights[i].type == 1.0)
            result += CalcPointLight(fspointlights[i], fragnorm, vsPos, fragviewdir);
    }

    result *= fragcol.rgb;

    // stack mobile

    for(int i = 1; i < numPointLights; i++) {
        if (fspointlights[i].type == 2.0)
            result += CalcPointLight(fspointlights[i], fragnorm, vsPos, fragviewdir);
    }

    result = min(result, max(fragcol.rgb * maxLight, vec3(maxLight - 1.0))); // At maxLight 1 nothing gets brighter than its texture.

    if (useSectorLights)
        result = fragcol.rgb * sectorBrightness(fragnorm);

    vec3 clamps = result; // fragcol.rgb * // clamp(result,0,1) * ;

        vec3 dull;

    // percpetion red fade
    if ((vsAttrib & 0x10000) > 0) {
        float ss = (sin(float(flowtimer) / 30.0) + 1.0) / 2.0;
        dull = vec3(1, ss, ss);
    } else {
        dull = vec3(1,1,1);
    }

    FragColour = vec4(clamps,1)  * vec4(dull,1); // result, 1.0);

    FragColour.rgb = pow(FragColour.rgb, vec3(1.0/gamma));

}
