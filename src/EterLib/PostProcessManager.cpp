#include "StdAfx.h"
#include "PostProcessManager.h"
#include "StateManager.h"

#include <d3dx9shader.h>
#include <algorithm>
#include <cmath>

namespace
{
	struct SPostVertex
	{
		float x, y, z, rhw;
		float u, v;
	};

	static const DWORD c_dwPostFVF = D3DFVF_XYZRHW | D3DFVF_TEX1;

	template <typename T>
	inline void SafeRelease(T*& ptr)
	{
		if (ptr)
		{
			ptr->Release();
			ptr = nullptr;
		}
	}

	// Pass 1: High-threshold selective bright-pass for bloom
	static const char* s_szPSBright = R"(
sampler2D sScene : register(s0);
float4 cParams : register(c0); // x=threshold, y=knee, z=intensity

float4 main(float2 uv : TEXCOORD0) : COLOR0
{
    float3 col = tex2D(sScene, uv).rgb;
    float lum = dot(col, float3(0.2126, 0.7152, 0.0722));
    float threshold = cParams.x;
    float knee = max(cParams.y, 0.001);
    float soft = clamp(lum - threshold + knee, 0.0, 2.0 * knee);
    soft = (soft * soft) / (4.0 * knee + 0.0001);
    float contrib = max(soft, lum - threshold) / max(lum, 0.0001);
    return float4(col * max(contrib, 0.0) * cParams.z, 1.0);
}
)";

	// Pass 2: Separable 5-tap Gaussian blur
	static const char* s_szPSBlur = R"(
sampler2D sInput : register(s0);
float4 cTexelDir : register(c0);

float4 main(float2 uv : TEXCOORD0) : COLOR0
{
    float2 off1 = cTexelDir.xy * 1.3846153846;
    float2 off2 = cTexelDir.xy * 3.2307692308;
    float3 sum = tex2D(sInput, uv).rgb * 0.2270270270;
    sum += tex2D(sInput, uv + off1).rgb * 0.3162162162;
    sum += tex2D(sInput, uv - off1).rgb * 0.3162162162;
    sum += tex2D(sInput, uv + off2).rgb * 0.0702702703;
    sum += tex2D(sInput, uv - off2).rgb * 0.0702702703;
    return float4(sum, 1.0);
}
)";

	// Pass 3: Atmospheric Procedural Skydome (Rayleigh/Mie scattering, anti-solar sunset transition,
	// 2-layer cumulus + cirrus clouds with perspective projection & 2-tap directional self-shadow,
	// cratered moon with halo, twinkling stars masked by clouds, rain storm overcast)
	static const char* s_szPSSkydome = R"(
float4 cSkyParams : register(c0); // x=skyMode(1=day,2=sunset,3=night), y=time, z=rainIntensity(0..1)
float4 cSunDir    : register(c1); // xyz=normalized direction toward sun/moon

float hash21(float2 p)
{
    p = frac(p * float2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return frac(p.x * p.y);
}

float noise2(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + float2(1.0, 0.0));
    float c = hash21(i + float2(0.0, 1.0));
    float d = hash21(i + float2(1.0, 1.0));
    return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}

float fbmN(float2 p, int oct)
{
    float v = 0.0;
    float a = 0.50;
    float2x2 rot = float2x2(0.80, 0.60, -0.60, 0.80);
    [loop]
    for (int i = 0; i < oct; ++i)
    {
        v += a * noise2(p);
        p = mul(rot, p) * 2.04 + float2(17.1, 31.7);
        a *= 0.50;
    }
    return v;
}

float fbm4(float2 p) { return fbmN(p, 4); }
float fbm3(float2 p) { return fbmN(p, 3); }

float4 main(float3 viewDir : TEXCOORD0) : COLOR0
{
    float3 dir = normalize(viewDir);
    float h = saturate(dir.z);
    float3 sunDir = normalize(cSunDir.xyz);
    float sunDot = max(dot(dir, sunDir), 0.0);
    float mode = cSkyParams.x;
    float t = cSkyParams.y;
    float rainInt = saturate(cSkyParams.z);

    // Horizontal alignment toward sun (1 = facing sun, 0 = anti-solar opposite side)
    float2 dirXY = normalize(dir.xy + float2(1e-4, 1e-4));
    float2 sunXY = normalize(sunDir.xy + float2(1e-4, 1e-4));
    float sunAzimuth = saturate(dot(dirXY, sunXY) * 0.5 + 0.5);

    float3 zenith, horizonBase, horizon, sunCol;
    float3 sky;
    if (mode > 1.5 && mode < 2.5)
    {
        // Golden Hour Sunset: warm gold-peach toward sun, cool plum-navy anti-solar side
        zenith      = float3(0.110, 0.132, 0.275);
        horizonBase = float3(0.851, 0.502, 0.322); // synced with fog (217, 128, 82)
        float3 solarHoriz = float3(0.980, 0.580, 0.310);
        float3 antiHoriz  = float3(0.380, 0.315, 0.465);
        float3 azHoriz    = lerp(antiHoriz, solarHoriz, pow(sunAzimuth, 1.15));
        // Keep exact fog-matching base right at horizon (h -> 0), bloom into directional band just above
        horizon = lerp(horizonBase, azHoriz, smoothstep(0.0, 0.14, h) * 0.85);
        float3 midBand = lerp(float3(0.36, 0.28, 0.44), float3(0.84, 0.42, 0.34), pow(sunAzimuth, 1.35));
        sky = lerp(horizon, midBand, smoothstep(0.02, 0.32, h));
        sky = lerp(sky, zenith, smoothstep(0.24, 0.88, h));
        sunCol = float3(1.00, 0.80, 0.46);
    }
    else if (mode > 2.5)
    {
        // Night: subtle cold navy airglow + soft horizon haze matching fog (15, 28, 60)
        zenith      = float3(0.016, 0.028, 0.072);
        horizonBase = float3(0.059, 0.110, 0.235);
        horizon     = horizonBase;
        sunCol      = float3(0.76, 0.86, 1.00);
        sky = lerp(horizon, zenith, pow(h, 0.60));
    }
    else
    {
        // Natural Rayleigh Day: deep natural azure zenith -> humid sky-blue-white horizon matching fog (178, 217, 250)
        zenith      = float3(0.145, 0.375, 0.760);
        horizonBase = float3(0.698, 0.851, 0.980);
        horizon     = horizonBase;
        sunCol      = float3(1.00, 0.96, 0.88);
        sky = lerp(horizon, zenith, pow(h, 0.54));
        // Slight warm horizon scatter toward sun
        sky += float3(0.16, 0.11, 0.05) * pow(sunAzimuth, 3.0) * exp(-h * 5.0) * (1.0 - rainInt * 0.85);
    }

    // Subtle diagonal Milky Way band behind clouds at night
    if (mode > 2.5 && dir.z > 0.04)
    {
        float3 mwAxis = normalize(float3(0.62, -0.35, 0.70));
        float planeDist = abs(dot(dir, mwAxis));
        float bandMask = exp(-planeDist * planeDist * 18.0) * smoothstep(0.04, 0.26, dir.z);
        float2 mwUV = dir.xy / (dir.z + 0.42) * 2.6;
        float mwDust = noise2(mwUV * 1.4 + float2(3.2, 8.7));
        float mwRift = smoothstep(0.32, 0.72, noise2(mwUV * 2.8 - float2(1.1, 4.3)));
        float3 mwColor = lerp(float3(0.12, 0.18, 0.34), float3(0.28, 0.34, 0.52), mwDust);
        sky += mwColor * bandMask * mwRift * 0.38 * (1.0 - rainInt);
    }

    // Mie scattering glow around sun (or subtle cool halo for moon)
    float skyGlowAtten = 1.0 - rainInt * 0.82;
    if (mode > 2.5)
    {
        float moonHalo = pow(sunDot, 20.0) * 0.09 + pow(sunDot, 96.0) * 0.16;
        sky += float3(0.56, 0.70, 0.94) * moonHalo * skyGlowAtten;
    }
    else
    {
        float mieBroad = pow(sunDot, 8.0) * ((mode > 1.5) ? 0.36 : 0.20);
        float mieCore  = pow(sunDot, 128.0) * 0.52;
        sky += sunCol * (mieBroad + mieCore) * skyGlowAtten;
    }

    // Twinkling Stars (Night only, masked by horizon & cloud density)
    float3 starAccum = float3(0.0, 0.0, 0.0);
    if (mode > 2.5 && dir.z > 0.03)
    {
        float starHoriz = smoothstep(0.04, 0.26, dir.z);
        float2 sp = dir.xy / (dir.z + 0.35);

        float2 g1 = sp * 220.0;
        float2 id1 = floor(g1);
        float2 f1 = frac(g1) - 0.5;
        float r1 = hash21(id1);
        if (r1 > 0.968)
        {
            float d = length(f1 - (float2(hash21(id1 + 3.1), hash21(id1 + 7.7)) - 0.5) * 0.6);
            float sz = lerp(0.04, 0.13, frac(r1 * 43.7));
            float br = smoothstep(sz, 0.0, d) * lerp(0.18, 0.55, frac(r1 * 91.3));
            float tw = 0.78 + 0.22 * sin(t * 2.2 + r1 * 500.0);
            float3 sc = lerp(float3(0.75, 0.85, 1.0), float3(1.0, 0.94, 0.80), hash21(id1 + 19.3));
            starAccum += sc * br * tw * starHoriz;
        }

        float2 g2 = sp * 95.0;
        float2 id2 = floor(g2);
        float2 f2 = frac(g2) - 0.5;
        float r2 = hash21(id2 + 41.9);
        if (r2 > 0.985)
        {
            float d = length(f2 - (float2(hash21(id2 + 11.2), hash21(id2 + 29.4)) - 0.5) * 0.5);
            float br = smoothstep(0.16, 0.0, d) * lerp(0.50, 0.95, frac(r2 * 17.9));
            float tw = 0.74 + 0.26 * sin(t * 3.1 + r2 * 800.0);
            float3 sc = lerp(float3(0.68, 0.84, 1.0), float3(1.0, 0.90, 0.72), hash21(id2 + 53.7));
            starAccum += sc * br * tw * starHoriz;
        }
    }

    // Cratered Moon (Night) or Crisp Non-Blown-Out Sun Disc (Day/Sunset)
    if (mode > 2.5)
    {
        float moonEdge = smoothstep(0.9960, 0.9968, sunDot);
        if (moonEdge > 0.001)
        {
            float3 right = normalize(cross(float3(0.0, 0.0, 1.0), sunDir));
            float3 up = cross(sunDir, right);
            float2 muv = float2(dot(dir - sunDir, right), dot(dir - sunDir, up)) * 20.0;
            float craters = noise2(muv * 2.8 + 4.2) * 0.65 + noise2(muv * 6.1 - 1.3) * 0.35;
            float maria = smoothstep(0.36, 0.66, noise2(muv * 1.4 + 1.5));
            float limb = saturate(1.0 - dot(muv, muv) * 0.22);
            float3 moonCol = lerp(float3(0.36, 0.42, 0.52), float3(0.80, 0.84, 0.92), maria * 0.68 + craters * 0.32);
            moonCol *= (0.70 + 0.30 * limb);
            sky = lerp(sky, moonCol, moonEdge * skyGlowAtten);
        }
    }
    else
    {
        float sunDisc = smoothstep(0.9986, 0.9994, sunDot);
        sky += sunCol * sunDisc * 1.15 * skyGlowAtten;
    }

    // 2-Layer Volumetric-Feel Clouds (Perspective Planar Projection + Cirrus + 2-tap Self-Shadow)
    if (dir.z > 0.02)
    {
        float horizFade = smoothstep(0.02, 0.22, dir.z);

        // Layer A: High-altitude wispy cirrus streaks
        float invZCir = 1.0 / (max(dir.z, 0.0) + 0.30);
        float2 cirUV = dir.xy * invZCir * 1.35 + float2(t * 0.005, t * 0.002);
        float cirrusNoise = noise2(float2(cirUV.x * 0.55, cirUV.y * 1.85)) * 0.65 + noise2(float2(cirUV.x * 1.25, cirUV.y * 3.70)) * 0.35;
        float cirrusAlpha = smoothstep(0.56, 0.82, cirrusNoise) * horizFade * ((mode > 2.5) ? 0.16 : 0.28) * (1.0 - rainInt * 0.8);
        float3 cirrusCol = (mode > 2.5) ? float3(0.11, 0.15, 0.26) : ((mode > 1.5) ? float3(0.98, 0.72, 0.54) : float3(0.92, 0.95, 0.99));
        sky = lerp(sky, cirrusCol, cirrusAlpha);

        // Layer B: Main fluffy cumulus clouds (perspective-corrected plane in Metin2 Z-up space)
        float invZ = 1.0 / (max(dir.z, 0.0) + 0.18);
        float2 cuv = dir.xy * invZ * 0.68 + float2(t * 0.010, t * 0.004);
        float nBase = fbm4(cuv);
        float nDetail = noise2(cuv * 2.35 - float2(t * 0.005, 0.0));
        float density = nBase * 0.80 + nDetail * 0.20;

        float coverage = (mode > 2.5) ? 0.52 : ((mode > 1.5) ? 0.47 : 0.49);
        float shape = smoothstep(coverage, coverage + 0.27, density);
        float cloudAlpha = shape * horizFade;

        // 2-tap directional derivative self-shadow toward sun/moon
        float2 sDir2 = sunXY;
        float s1 = noise2(cuv + sDir2 * 0.075);
        float s2 = noise2(cuv + sDir2 * 0.185);
        float shadowSample = s1 * 0.68 + s2 * 0.32;
        float lightTerm = saturate((density - shadowSample) * 3.1 + 0.56);
        float silverLining = pow(sunDot, 7.0) * (1.0 - shape * 0.52) * (1.0 - rainInt * 0.88);

        float3 cDark, cLit;
        if (mode > 2.5)
        {
            cDark = float3(0.024, 0.038, 0.084);
            cLit  = float3(0.100, 0.134, 0.225) + float3(0.28, 0.36, 0.52) * silverLining * 0.70;
            cloudAlpha *= 0.78;
        }
        else if (mode > 1.5)
        {
            cDark = float3(0.24, 0.18, 0.28);
            cLit  = float3(0.98, 0.69, 0.40) + float3(1.00, 0.84, 0.52) * silverLining * 0.72;
            cloudAlpha *= 0.84;
        }
        else
        {
            cDark = float3(0.56, 0.66, 0.78);
            cLit  = float3(0.97, 0.97, 0.99) + float3(1.00, 0.96, 0.88) * silverLining * 0.35;
            cloudAlpha *= 0.80;
        }

        // Rain overcast storm clouds
        if (rainInt > 0.005)
        {
            float stormShape = smoothstep(lerp(coverage, 0.18, rainInt), lerp(coverage + 0.27, 0.56, rainInt), density);
            cloudAlpha = lerp(cloudAlpha, max(stormShape * horizFade, 0.88 * horizFade), rainInt);
            float3 stormDark = (mode > 2.5) ? float3(0.022, 0.028, 0.044) : ((mode > 1.5) ? float3(0.10, 0.10, 0.13) : float3(0.13, 0.15, 0.19));
            float3 stormLit  = (mode > 2.5) ? float3(0.060, 0.072, 0.102) : ((mode > 1.5) ? float3(0.22, 0.21, 0.25) : float3(0.28, 0.32, 0.38));
            cDark = lerp(cDark, stormDark, rainInt);
            cLit  = lerp(cLit, stormLit, rainInt);
            sky = lerp(sky, stormDark * 1.15, rainInt * 0.72);
        }

        float3 cloudCol = lerp(cDark, cLit, lightTerm);
        // Fade clouds smoothly into horizon base color
        cloudCol = lerp(horizonBase, cloudCol, smoothstep(0.02, 0.16, dir.z));

        // Mask stars behind clouds & rain
        sky += starAccum * (1.0 - saturate(cloudAlpha * 1.45 + cirrusAlpha * 0.6)) * (1.0 - rainInt);
        sky = lerp(sky, cloudCol, saturate(cloudAlpha));
    }
    else
    {
        sky += starAccum * (1.0 - rainInt);
        if (rainInt > 0.005)
        {
            float3 stormHoriz = (mode > 2.5) ? float3(0.03, 0.04, 0.07) : ((mode > 1.5) ? float3(0.16, 0.15, 0.18) : float3(0.20, 0.24, 0.30));
            sky = lerp(sky, stormHoriz, rainInt * 0.78);
        }
    }

    return float4(saturate(sky), 1.0);
}
)";

	// Pass 4a: Next-Gen Water Vertex Shader (passes world position in Metin2 Z-up space)
	static const char* s_szVSWater = R"(
float4x4 cViewProj : register(c0);

struct VS_IN
{
    float3 pos  : POSITION0;
    float4 diff : COLOR0;
};

struct VS_OUT
{
    float4 pos      : POSITION0;
    float3 worldPos : TEXCOORD0;
    float4 diff     : COLOR0;
};

VS_OUT main(VS_IN input)
{
    VS_OUT o;
    o.pos      = mul(float4(input.pos, 1.0), cViewProj);
    o.worldPos = input.pos;
    o.diff     = input.diff;
    return o;
}
)";

	// Pass 4b: Real Next-Gen Water Pixel Shader (worldPos.xy dual-layer wave normals,
	// crisp water texture refraction, shoreline translucency, Schlick Fresnel sky reflection,
	// and sharp sun/moon specular sparkles)
	static const char* s_szPSWater = R"(
sampler2D sWater : register(s0);
float4 cWaterTime : register(c0); // x=time, y=skyMode(0/1/2/3), z=0, w=0
float4 cWaterSun  : register(c1); // xyz=sunDir (Z-up)
float4 cWaterCam  : register(c2); // xyz=camera world pos (Z-up)

float waveHash(float2 p)
{
    p = frac(p * float2(127.1, 311.7));
    p += dot(p, p + 34.23);
    return frac(p.x * p.y);
}

float waveNoise(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = waveHash(i);
    float b = waveHash(i + float2(1.0, 0.0));
    float c = waveHash(i + float2(0.0, 1.0));
    float d = waveHash(i + float2(1.0, 1.0));
    return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}

float sampleWaveHeight(float2 wp, float t)
{
    // Dual counter-scrolling wave layers + fine ripple detail (Metin2 horizontal plane = XY)
    float2 p1 = wp * 0.0024 + float2( t * 0.38,  t * 0.24);
    float2 p2 = wp * 0.0052 + float2(-t * 0.31,  t * 0.29);
    float2 p3 = wp * 0.0115 + float2( t * 0.19, -t * 0.26);
    float h = waveNoise(p1) * 0.50 + waveNoise(p2) * 0.34 + waveNoise(p3) * 0.16;
    return h;
}

float4 main(float3 worldPos : TEXCOORD0, float4 diff : COLOR0) : COLOR0
{
    float t = cWaterTime.x;
    float mode = cWaterTime.y;
    float2 wp = worldPos.xy;

    // Finite-difference wave normal from world-space heightfield (Z-up)
    const float eps = 18.0;
    float hL = sampleWaveHeight(wp - float2(eps, 0.0), t);
    float hR = sampleWaveHeight(wp + float2(eps, 0.0), t);
    float hD = sampleWaveHeight(wp - float2(0.0, eps), t);
    float hU = sampleWaveHeight(wp + float2(0.0, eps), t);
    float3 N = normalize(float3((hL - hR) * 2.2, (hD - hU) * 2.2, 0.85));
    float waveCrest = (hL + hR + hD + hU) * 0.25;

    // Crisp refracted sampling of Metin2 animated water texture using worldPos.xy
    float2 texUV = wp * 0.00105 + N.xy * 0.095 + float2(t * 0.015, t * 0.010);
    float3 baseTex = tex2D(sWater, texUV).rgb;

    float3 V = normalize(cWaterCam.xyz - worldPos);
    float3 L = normalize(cWaterSun.xyz);
    float NdotV = saturate(dot(N, V));
    // Schlick Fresnel (gentle base reflectivity + crisp grazing horizon reflection)
    float fresnel = 0.10 + 0.62 * pow(1.0 - NdotV, 3.2);

    // Rich translucent water colors per sky mode
    float3 deepCol, shallowCol, skyReflect, specCol;
    if (mode > 2.5)
    {
        // Night: deep midnight sapphire with cool silvery-blue moonlight
        deepCol    = float3(0.02, 0.07, 0.18);
        shallowCol = float3(0.05, 0.14, 0.28);
        skyReflect = float3(0.14, 0.24, 0.46);
        specCol    = float3(0.76, 0.86, 1.00);
    }
    else if (mode > 1.5 && mode < 2.5)
    {
        // Sunset: deep dark navy / petrol blue body so water never looks turquoise at dusk
        deepCol    = float3(0.018, 0.068, 0.145);
        shallowCol = float3(0.036, 0.135, 0.215);
        skyReflect = float3(0.94, 0.54, 0.26);
        specCol    = float3(1.00, 0.78, 0.36);
    }
    else
    {
        // Day / Classic: crystal azure-turquoise water
        deepCol    = float3(0.06, 0.26, 0.42);
        shallowCol = float3(0.14, 0.48, 0.60);
        skyReflect = float3(0.62, 0.84, 0.99);
        specCol    = float3(1.00, 0.97, 0.88);
    }

    float3 body = lerp(deepCol, shallowCol, saturate(waveCrest * 1.15));
    // Blend real water texture detail clearly for crispness
    body = lerp(body, body * (0.65 + baseTex * 1.35) + baseTex * 0.14, 0.62);

    // Combine body & Fresnel sky reflection
    float3 waterCol = lerp(body, skyReflect, fresnel * 0.72);

    // Sharp sun/moon specular glint (tight golden sparkles in Sunset) + shoreline foam
    float3 H = normalize(L + V);
    float NdotH = saturate(dot(N, H));
    float specPow   = (mode > 1.5 && mode < 2.5) ? 260.0 : ((mode > 2.5) ? 180.0 : 200.0);
    float specGain  = (mode > 1.5 && mode < 2.5) ? 1.25  : ((mode > 2.5) ? 0.90  : 1.05);
    float specSharp = pow(NdotH, specPow) * specGain;
    float specSoft  = pow(NdotH, 64.0)    * ((mode > 1.5 && mode < 2.5) ? 0.22 : 0.16);
    float crestFoam = smoothstep(0.64, 0.84, waveCrest) * 0.10;

    // Fine wispy shoreline foam ribbon (high-freq noise hugging the shore edge, zero blobby spots)
    float edgeAlpha = (diff.a > 0.01) ? diff.a : 0.84;
    float shoreBand = (1.0 - smoothstep(0.08, 0.44, edgeAlpha));
    float f1 = waveNoise(wp * 0.048 + float2(t * 0.55, -t * 0.32));
    float f2 = waveNoise(wp * 0.110 - float2(t * 0.42,  t * 0.28));
    float foamLace = smoothstep(0.46, 0.78, f1 * 0.60 + f2 * 0.40);
    float shoreFoam = shoreBand * foamLace * 0.36;
    float3 foamTint = (mode > 2.5) ? float3(0.50, 0.62, 0.78) : ((mode > 1.5) ? float3(0.92, 0.80, 0.68) : float3(0.88, 0.94, 0.99));

    waterCol += specCol * (specSharp + specSoft) + foamTint * (crestFoam * 0.6 + shoreFoam);

    float alpha = saturate(lerp(0.62, 0.88, fresnel * 0.65 + 0.35) * lerp(0.75, 1.0, edgeAlpha) + shoreFoam * 0.20);

    return float4(saturate(waterCol), alpha);
}
)";

	// Pass 5: Final composite (Bloom + 32-tap Volumetric Godrays + SSAO + Foliage Translucency + Deep ACES + Sharpen + Light DoF + Subtle Rim)
	static const char* s_szPSComposite = R"(
sampler2D sScene : register(s0);
sampler2D sBloom : register(s1);
sampler2D sSSAO  : register(s2);
float4 cTexel     : register(c0); // xy=invScreen, z=bloomStrength, w=sharpenStrength
float4 cGodrays   : register(c1); // xy=sunUV, z=strength, w=rimStrength
float4 cGrading   : register(c2); // x=mode(0/1/2), y=dofStrength, z=skyMode, w=sunVisible
float4 cExtra     : register(c3); // x=rainIntensity(0..1), y=time, z=ssaoEnabled(0/1), w=0

float3 ACESFilm(float3 x)
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

float4 main(float2 uv : TEXCOORD0) : COLOR0
{
    float2 tx = cTexel.xy;
    float3 col = tex2D(sScene, uv).rgb;

    // Texture-safe sharpening (used when FXAA is off; FXAA applies post-AA sharpen otherwise)
    if (cTexel.w > 0.001)
    {
        float3 n = tex2D(sScene, uv + float2(0.0, -tx.y)).rgb;
        float3 s = tex2D(sScene, uv + float2(0.0,  tx.y)).rgb;
        float3 e = tex2D(sScene, uv + float2( tx.x, 0.0)).rgb;
        float3 w = tex2D(sScene, uv + float2(-tx.x, 0.0)).rgb;
        float3 blur = (n + s + e + w) * 0.25;
        float3 detail = clamp(col - blur, -0.04, 0.04);
        col = saturate(col + detail * cTexel.w);
    }

    // Light peripheral DoF blur
    if (cGrading.y > 0.001)
    {
        float dist = length((uv - float2(0.5, 0.58)) * float2(1.0, 1.15));
        float dofMask = smoothstep(0.42, 0.90, dist) * cGrading.y;
        float3 blurDof = (
            tex2D(sScene, uv + float2( tx.x * 2.0, 0.0)).rgb +
            tex2D(sScene, uv + float2(-tx.x * 2.0, 0.0)).rgb +
            tex2D(sScene, uv + float2(0.0,  tx.y * 2.0)).rgb +
            tex2D(sScene, uv + float2(0.0, -tx.y * 2.0)).rgb
        ) * 0.25;
        col = lerp(col, blurDof, dofMask);
    }

    // Selective bloom
    if (cTexel.z > 0.001)
    {
        float3 bloom = tex2D(sBloom, uv).rgb;
        col += bloom * cTexel.z;
    }

    // True 32-tap Volumetric Radial Godrays (tuned per sky mode for vivid Day/Sunset shafts & subtle Night rays)
    if (cGodrays.z > 0.001 && cGrading.w > 0.01)
    {
        float2 sunUV = cGodrays.xy;
        bool isNight = (cGrading.z > 2.5);
        bool isSunset = (cGrading.z > 1.5 && cGrading.z < 2.5);
        float density = isNight ? 0.84 : 0.94;
        float weight  = isNight ? 0.034 : 0.068;
        float decay   = isNight ? 0.940 : 0.958;
        float gapLo   = isNight ? 0.68 : (isSunset ? 0.40 : 0.46);
        float gapHi   = isNight ? 0.92 : (isSunset ? 0.80 : 0.84);
        float2 delta = (uv - sunUV) * (density / 32.0);
        float2 sampleUV = uv;
        float illum = 1.0;
        float3 rays = float3(0.0, 0.0, 0.0);
        for (int i = 0; i < 32; ++i)
        {
            sampleUV -= delta;
            float3 sCol = tex2D(sScene, saturate(sampleUV)).rgb;
            float l = dot(sCol, float3(0.299, 0.587, 0.114));
            float skyGap = smoothstep(gapLo, gapHi, l);
            rays += sCol * skyGap * illum * weight;
            illum *= decay;
        }
        float distFade = 1.0 - saturate(length(uv - sunUV) * 0.80);
        float3 rayTint = isSunset
            ? float3(1.0, 0.68, 0.34)
            : (isNight ? float3(0.68, 0.80, 0.96) : float3(1.0, 0.92, 0.72));
        col += rays * rayTint * cGodrays.z * cGrading.w * distFade;
    }

    // Rain wet-ground sheen & moody atmosphere contrast scaled by smooth m_fRainIntensity
    if (cExtra.x > 0.01)
    {
        float rInt = saturate(cExtra.x);
        float groundMask = smoothstep(0.42, 0.96, uv.y);
        float luma = dot(col, float3(0.299, 0.587, 0.114));
        float wetSpec = pow(saturate(luma * 1.15), 2.4) * groundMask * 0.10 * rInt;
        col = col * lerp(1.0, lerp(0.84, 0.91, groundMask), rInt) + float3(0.62, 0.72, 0.86) * wetSpec;
    }

    // Foliage back-lighting translucency when looking toward the sun (Day/Sunset)
    if (cGrading.z > 0.5 && cGrading.z < 2.5 && cGrading.w > 0.05)
    {
        float greenMask = smoothstep(0.03, 0.14, col.g - col.r) * smoothstep(0.03, 0.16, col.g - col.b);
        float sunProx   = 1.0 - saturate(length(uv - cGodrays.xy) * 1.15);
        float3 backCol  = (cGrading.z > 1.5) ? float3(0.88, 0.72, 0.24) : float3(0.64, 0.88, 0.30);
        col += backCol * greenMask * sunProx * cGrading.w * 0.22;
    }

    // Half-res bilateral SSAO darkening at building bases, bridges & contact creases
    if (cExtra.z > 0.5)
    {
        float ao = tex2D(sSSAO, uv).r;
        col *= lerp(1.0, ao, 0.20);
    }

    // Natural Narkowicz ACES Filmic Tone Mapping & Color Grading
    if (cGrading.x > 0.5)
    {
        float3 mapped = ACESFilm(col * 1.04);
        float lum = dot(mapped, float3(0.2126, 0.7152, 0.0722));
        if (cGrading.x < 1.5)
        {
            col = lerp(float3(lum, lum, lum), mapped, 1.06);
        }
        else
        {
            col = lerp(float3(lum, lum, lum), mapped, 1.01);
            col *= lerp(float3(0.96, 0.98, 1.03), float3(1.04, 1.00, 0.95), smoothstep(0.20, 0.80, lum));
            col = pow(max(col, 0.0), 1.02);
        }

        // Subtle cinematic vignette (8% outermost corners only)
        float vigDist = length((uv - float2(0.5, 0.5)) * float2(1.16, 1.02));
        float vig = 1.0 - smoothstep(0.52, 1.08, vigDist) * 0.08;
        col *= vig;
    }

    return float4(saturate(col), 1.0);
}
)";

	// Pass 6: Instant FXAA 3.11 edge smoothing (applied right before 2D UI)
	static const char* s_szPSFXAA = R"(
sampler2D sInput : register(s0);
float4 cInvScreen : register(c0); // xy=1/width, 1/height, z=post-FXAA sharpen strength

float fxaaLuma(float3 rgb)
{
    return dot(rgb, float3(0.299, 0.587, 0.114));
}

float4 main(float2 uv : TEXCOORD0) : COLOR0
{
    float2 tx = cInvScreen.xy;
    float3 rgbM  = tex2D(sInput, uv).rgb;
    float3 rgbNW = tex2D(sInput, uv + float2(-tx.x, -tx.y)).rgb;
    float3 rgbNE = tex2D(sInput, uv + float2( tx.x, -tx.y)).rgb;
    float3 rgbSW = tex2D(sInput, uv + float2(-tx.x,  tx.y)).rgb;
    float3 rgbSE = tex2D(sInput, uv + float2( tx.x,  tx.y)).rgb;

    float lumaM  = fxaaLuma(rgbM);
    float lumaNW = fxaaLuma(rgbNW);
    float lumaNE = fxaaLuma(rgbNE);
    float lumaSW = fxaaLuma(rgbSW);
    float lumaSE = fxaaLuma(rgbSE);

    float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
    float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));
    float lumaRange = lumaMax - lumaMin;

    if (lumaRange < max(0.0312, lumaMax * 0.125))
    {
        float3 flatCol = rgbM;
        if (cInvScreen.z > 0.001)
        {
            float3 avgFlat = (rgbNW + rgbNE + rgbSW + rgbSE) * 0.25;
            flatCol = saturate(flatCol + clamp(flatCol - avgFlat, -0.04, 0.04) * cInvScreen.z);
        }
        return float4(flatCol, 1.0);
    }

    float2 dir;
    dir.x = -((lumaNW + lumaNE) - (lumaSW + lumaSE));
    dir.y =  ((lumaNW + lumaSW) - (lumaNE + lumaSE));

    float dirReduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * 0.03125, 0.0078125);
    float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);
    dir = clamp(dir * rcpDirMin, float2(-8.0, -8.0), float2(8.0, 8.0)) * tx;

    float3 rgbA = 0.5 * (
        tex2D(sInput, uv + dir * (1.0 / 3.0 - 0.5)).rgb +
        tex2D(sInput, uv + dir * (2.0 / 3.0 - 0.5)).rgb);
    float3 rgbB = rgbA * 0.5 + 0.25 * (
        tex2D(sInput, uv + dir * -0.5).rgb +
        tex2D(sInput, uv + dir *  0.5).rgb);

    float lumaB = fxaaLuma(rgbB);
    float3 finalCol = (lumaB < lumaMin || lumaB > lumaMax) ? rgbA : rgbB;
    if (cInvScreen.z > 0.001)
    {
        // Edge-aware light CAS-like sharpen after FXAA (zero extra render pass)
        float3 avgNb = (rgbNW + rgbNE + rgbSW + rgbSE) * 0.25;
        float casWeight = 1.0 - saturate(lumaRange * 1.25);
        float3 detail = clamp(finalCol - avgNb, -0.04, 0.04);
        finalCol = saturate(finalCol + detail * (cInvScreen.z * casWeight));
    }
    return float4(finalCol, 1.0);
}
)";

	// Pass 7: World-space Weather Terrain Overlay (Rain SSR puddles + micro-ripples / Drifting Cloud Shadows)
	static const char* s_szVSWeatherTerrain = R"(
float4x4 cViewProj : register(c0);

struct VS_IN
{
    float3 pos    : POSITION0;
    float3 normal : NORMAL0;
    float  edge   : TEXCOORD0;
};

struct VS_OUT
{
    float4 pos      : POSITION0;
    float3 worldPos : TEXCOORD0;
    float3 worldNrm : TEXCOORD1;
    float  edgeFade : TEXCOORD2;
    float4 clipPos  : TEXCOORD3;
};

VS_OUT main(VS_IN input)
{
    VS_OUT o;
    float4 cp  = mul(float4(input.pos, 1.0), cViewProj);
    o.pos      = cp;
    o.clipPos  = cp;
    o.worldPos = input.pos;
    o.worldNrm = input.normal;
    o.edgeFade = input.edge;
    return o;
}
)";

	static const char* s_szPSWeatherTerrain = R"(
sampler2D sReflect : register(s0);
float4 cParams      : register(c0); // x=time, y=mode(0=cloudShadows,1=rainPuddles), z=skyMode(0/1/2/3), w=wetness(0..1)
float4 cSunDir      : register(c1); // xyz=sunDir (Z-up)
float4 cCamPos      : register(c2); // xyz=camera pos (Z-up)
float4x4 cViewProj  : register(c3); // transposed ViewProj for true 3D reflection projection

float wHash21(float2 p)
{
    p = frac(p * float2(127.1, 311.7));
    p += dot(p, p + 34.23);
    return frac(p.x * p.y);
}

float wNoise2(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = wHash21(i);
    float b = wHash21(i + float2(1.0, 0.0));
    float c = wHash21(i + float2(0.0, 1.0));
    float d = wHash21(i + float2(1.0, 1.0));
    return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}

float wFbm(float2 p)
{
    float v = 0.0;
    float a = 0.52;
    [unroll]
    for (int i = 0; i < 3; ++i)
    {
        v += a * wNoise2(p);
        p = p * 2.07 + float2(13.1, 29.7);
        a *= 0.48;
    }
    return v;
}

float rainMicroRipple(float2 wp, float t, float cellSize, float seed)
{
    float2 uv = wp / cellSize;
    float2 id = floor(uv);
    float2 f  = frac(uv) - 0.5;
    float r   = wHash21(id + seed);
    float phase = frac(t * (1.25 + r * 0.65) + r * 9.17);
    float2 offset = (float2(wHash21(id + seed + 3.1), wHash21(id + seed + 8.7)) - 0.5) * 0.56;
    float d = length(f - offset);
    float ringR = phase * 0.28;
    // Ultra-thin, small, fast-fading micro-ripple ring
    float ring = exp(-pow((d - ringR) * 52.0, 2.0)) * pow(1.0 - phase, 1.8);
    return ring;
}

float4 main(float3 worldPos : TEXCOORD0, float3 worldNrm : TEXCOORD1, float edgeFade : TEXCOORD2, float4 clipPos : TEXCOORD3) : COLOR0
{
    float t         = cParams.x;
    float passMode  = cParams.y;
    float skyMode   = cParams.z;
    float rainInt   = saturate(cParams.w);
    float2 wp       = worldPos.xy;
    float3 N        = normalize(worldNrm);
    float3 V        = normalize(cCamPos.xyz - worldPos);
    float3 L        = normalize(cSunDir.xyz);

    if (passMode < 0.5)
    {
        // DRIFTING CLOUD SHADOWS (Day & Sunset only, subtle soft darkening)
        if (skyMode < 0.5 || skyMode > 2.5)
            return float4(0.0, 0.0, 0.0, 0.0);
        float cNoise = wFbm(wp * 0.00048 + float2(t * 0.022, t * 0.011));
        float shadow = smoothstep(0.48, 0.74, cNoise) * edgeFade * 0.20;
        return float4(0.04, 0.06, 0.12, shadow);
    }

    // RAIN PUDDLES: Organic irregular pools (never a flat solid square) + SSR + micro-ripples
    float flatMask = smoothstep(0.86, 0.96, N.z);
    float pNoise   = wFbm(wp * 0.00145);
    const float threshLo = lerp(0.76, 0.42, rainInt);
    const float threshHi = lerp(0.88, 0.62, rainInt);
    const float puddle   = smoothstep(threshLo, threshHi, pNoise) * flatMask * edgeFade * saturate(rainInt);
    if (puddle < 0.01)
        return float4(0.0, 0.0, 0.0, 0.0);

    float r1 = rainMicroRipple(wp, t, 76.0, 1.3);
    float r2 = rainMicroRipple(wp, t + 0.37, 54.0, 19.7);
    float ripple = saturate(r1 + r2);

    float2 ripDistort = float2(r1 - r2, r2 - r1) * 0.012;
    float2 screenUV = float2(
        clipPos.x / max(clipPos.w, 0.001) * 0.5 + 0.5,
        -clipPos.y / max(clipPos.w, 0.001) * 0.5 + 0.5);

    float3 pN = normalize(float3(N.x + (r1 - r2) * 0.18, N.y + (r2 - r1) * 0.18, N.z));
    float NdotV = saturate(dot(pN, V));
    float fresnel = 0.28 + 0.62 * pow(1.0 - NdotV, 2.6);

    // True 3D reflection ray projection (dual distance picks up nearby NPCs/props AND far sky/buildings)
    float3 R = reflect(-V, pN);
    float4 refClipNear = mul(float4(worldPos + R * 320.0, 1.0), cViewProj);
    float4 refClipFar  = mul(float4(worldPos + R * 920.0, 1.0), cViewProj);

    float ssrWeight = 0.0;
    float3 ssrCol = float3(0.0, 0.0, 0.0);
    float wSum = 0.0;
    if (refClipNear.w > 0.001)
    {
        float2 uvN = float2(refClipNear.x / refClipNear.w * 0.5 + 0.5, -refClipNear.y / refClipNear.w * 0.5 + 0.5) + ripDistort;
        float aN = smoothstep(screenUV.y, screenUV.y - 0.04, uvN.y);
        float eN = smoothstep(0.0, 0.06, uvN.x) * smoothstep(1.0, 0.94, uvN.x) * smoothstep(0.0, 0.06, uvN.y) * smoothstep(1.0, 0.94, uvN.y);
        float wN = aN * eN * 0.65;
        if (wN > 0.005) { ssrCol += tex2D(sReflect, saturate(uvN)).rgb * wN; wSum += wN; }
    }
    if (refClipFar.w > 0.001)
    {
        float2 uvF = float2(refClipFar.x / refClipFar.w * 0.5 + 0.5, -refClipFar.y / refClipFar.w * 0.5 + 0.5) + ripDistort;
        float aF = smoothstep(screenUV.y, screenUV.y - 0.06, uvF.y);
        float eF = smoothstep(0.0, 0.07, uvF.x) * smoothstep(1.0, 0.93, uvF.x) * smoothstep(0.0, 0.07, uvF.y) * smoothstep(1.0, 0.93, uvF.y);
        float wF = aF * eF * 0.35;
        if (wF > 0.005) { ssrCol += tex2D(sReflect, saturate(uvF)).rgb * wF; wSum += wF; }
    }
    if (wSum > 0.005)
    {
        ssrCol /= wSum;
        ssrWeight = saturate(wSum) * 0.85;
    }

    float3 skyFallback, darkBed, glintCol;
    if (skyMode > 2.5)
    {
        skyFallback = float3(0.10, 0.18, 0.38);
        darkBed     = float3(0.02, 0.04, 0.08);
        glintCol    = float3(0.66, 0.78, 0.96);
    }
    else if (skyMode > 1.5)
    {
        skyFallback = float3(0.86, 0.48, 0.26);
        darkBed     = float3(0.06, 0.05, 0.06);
        glintCol    = float3(1.00, 0.80, 0.46);
    }
    else
    {
        skyFallback = float3(0.54, 0.76, 0.94);
        darkBed     = float3(0.05, 0.10, 0.15);
        glintCol    = float3(0.90, 0.96, 1.00);
    }

    float3 refl = lerp(skyFallback, ssrCol, ssrWeight);
    float3 H = normalize(L + V);
    float spec = pow(saturate(dot(pN, H)), 140.0) * 0.48;
    float3 col = lerp(darkBed, refl, fresnel) + glintCol * (spec + ripple * 0.16);
    float alpha = puddle * lerp(0.24, 0.50, fresnel);
    return float4(saturate(col), alpha);
}
)";

	// Pass 8: Half-res bilateral luminance/edge-aware SSAO
	static const char* s_szPSSSAO = R"(
sampler2D sScene : register(s0);
float4 cInvScreen : register(c0); // xy=inv full res

float sLuma(float3 c) { return dot(c, float3(0.299, 0.587, 0.114)); }

float4 main(float2 uv : TEXCOORD0) : COLOR0
{
    float2 tx = cInvScreen.xy * 2.5;
    float centerL = sLuma(tex2D(sScene, uv).rgb);
    float occ = 0.0;
    float wSum = 0.0;
    static const float2 dirs[8] = {
        float2(1, 0), float2(-1, 0), float2(0, 1), float2(0, -1),
        float2(0.7, 0.7), float2(-0.7, 0.7), float2(0.7, -0.7), float2(-0.7, -0.7)
    };
    [unroll]
    for (int i = 0; i < 8; ++i)
    {
        float sL = sLuma(tex2D(sScene, saturate(uv + dirs[i] * tx)).rgb);
        float diff = sL - centerL;
        // Bilateral weight avoids haloing across sharp sky/object edges
        float bw = exp(-abs(diff) * 6.5);
        float crease = saturate(diff * 2.8);
        occ += crease * bw;
        wSum += bw;
    }
    float ao = saturate(1.0 - (occ / max(wSum, 0.001)) * 1.15);
    return float4(ao, ao, ao, 1.0);
}
)";

	// Pass 9: Volumetric World-Space Height / Valley Fog (FBM noise + directional sun/moon in-scattering)
	static const char* s_szVSHeightFog = R"(
float4x4 cViewProj : register(c0);

struct VS_IN
{
    float3 pos  : POSITION0;
    float  edge : TEXCOORD0;
};

struct VS_OUT
{
    float4 pos      : POSITION0;
    float3 worldPos : TEXCOORD0;
    float  edgeFade : TEXCOORD1;
};

VS_OUT main(VS_IN input)
{
    VS_OUT o;
    o.pos      = mul(float4(input.pos, 1.0), cViewProj);
    o.worldPos = input.pos;
    o.edgeFade = input.edge;
    return o;
}
)";

	static const char* s_szPSHeightFog = R"(
float4 cFogParams : register(c0); // x=time, y=skyMode(0/1/2/3), z=0, w=0
float4 cFogSun    : register(c1); // xyz=sunDir
float4 cFogCam    : register(c2); // xyz=camPos

float fHash(float2 p)
{
    p = frac(p * float2(127.1, 311.7));
    p += dot(p, p + 34.23);
    return frac(p.x * p.y);
}

float fNoise(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(fHash(i), fHash(i + float2(1, 0)), f.x),
                lerp(fHash(i + float2(0, 1)), fHash(i + float2(1, 1)), f.x), f.y);
}

float fFbm(float2 p)
{
    float v = 0.0;
    float a = 0.50;
    [unroll]
    for (int i = 0; i < 3; ++i)
    {
        v += a * fNoise(p);
        p = p * 2.08 + float2(11.3, 27.1);
        a *= 0.50;
    }
    return v;
}

float4 main(float3 worldPos : TEXCOORD0, float edgeFade : TEXCOORD1) : COLOR0
{
    float t    = cFogParams.x;
    float mode = cFogParams.y;
    float2 wp  = worldPos.xy;
    float3 V   = normalize(worldPos - cFogCam.xyz);
    float3 L   = normalize(cFogSun.xyz);

    float n1 = fFbm(wp * 0.00032 + float2(t * 0.015, t * 0.008));
    float n2 = fFbm(wp * 0.00068 - float2(t * 0.010, -t * 0.012));
    float density = smoothstep(0.28, 0.78, n1 * 0.65 + n2 * 0.35);

    // Distance fade to prevent sharp rings near camera
    float dist = length(worldPos - cFogCam.xyz);
    float nearFade = smoothstep(800.0, 3200.0, dist);
    float scatter  = pow(saturate(dot(V, L)), 4.0);

    float3 baseCol, scatterCol;
    if (mode > 2.5)
    {
        baseCol    = float3(0.06, 0.12, 0.26);
        scatterCol = float3(0.22, 0.34, 0.58);
    }
    else if (mode > 1.5)
    {
        baseCol    = float3(0.84, 0.44, 0.26);
        scatterCol = float3(1.00, 0.72, 0.38);
    }
    else
    {
        baseCol    = float3(0.70, 0.84, 0.98);
        scatterCol = float3(1.00, 0.96, 0.86);
    }

    float3 col = lerp(baseCol, scatterCol, scatter * 0.62);
    float alpha = density * nearFade * edgeFade * ((mode > 2.5) ? 0.26 : 0.30);
    return float4(saturate(col), alpha);
}
)";
}

CPostProcessManager& CPostProcessManager::Instance()
{
	static CPostProcessManager s_instance;
	return s_instance;
}

CPostProcessManager::~CPostProcessManager()
{
	Destroy();
}

void CPostProcessManager::Initialize(LPDIRECT3DDEVICE9EX pDevice)
{
	m_pDevice = pDevice;
	EnsureShaders(pDevice);
}

void CPostProcessManager::Destroy()
{
	ReleaseRenderTargets();
	ReleaseShaders();
	m_pDevice = nullptr;
	m_bShaderTried = false;
	m_bShaderOK = false;
}

void CPostProcessManager::OnLostDevice()
{
	ReleaseRenderTargets();
	m_bInScene3D = false;
}

void CPostProcessManager::OnResetDevice(LPDIRECT3DDEVICE9EX pDevice, UINT uWidth, UINT uHeight)
{
	m_pDevice = pDevice;
	ReleaseRenderTargets();
	m_bInScene3D = false;
	if (IsActive() && pDevice && uWidth > 0 && uHeight > 0)
	{
		EnsureShaders(pDevice);
		EnsureRenderTargets(pDevice, uWidth, uHeight);
	}
}

bool CPostProcessManager::IsActive() const
{
	return (m_Settings.iGodrays > 0 ||
	        m_Settings.iBloom > 0 ||
	        m_Settings.iColorGrading > 0 ||
	        m_Settings.iSharpen > 0 ||
	        m_Settings.iDoF > 0 ||
	        m_Settings.bRimLight ||
	        m_Settings.bFXAA ||
	        m_Settings.bSSAO ||
	        m_Settings.iWeather == 1 ||
	        m_fRainIntensity > 0.01f ||
	        m_fWetness > 0.01f);
}

float CPostProcessManager::UpdateRainIntensity(int iWeather, float fTime)
{
	if (m_fLastRainTime < 0.0f)
	{
		m_fLastRainTime = fTime;
		m_fRainIntensity = 0.0f;
		m_fWetness = 0.0f;
		return 0.0f;
	}
	float dt = std::min(0.25f, std::max(0.0f, fTime - m_fLastRainTime));
	m_fLastRainTime = fTime;
	if (iWeather == 1)
	{
		m_fRainIntensity = std::min(1.0f, m_fRainIntensity + dt / 7.0f);
		// Surface wetness builds slowly over ~18s once rain starts falling
		m_fWetness = std::min(1.0f, m_fWetness + (dt / 18.0f) * (0.25f + 0.75f * m_fRainIntensity));
	}
	else
	{
		m_fRainIntensity = std::max(0.0f, m_fRainIntensity - dt / 5.0f);
		// Ground dries slowly over ~16s after rain stops
		m_fWetness = std::max(0.0f, m_fWetness - dt / 16.0f);
	}
	return m_fRainIntensity;
}

void CPostProcessManager::CaptureSceneForSSR(LPDIRECT3DDEVICE9EX pDevice)
{
	if (!pDevice || !m_bInScene3D || !m_pSceneSurf || !m_pReflectSurf)
		return;
	pDevice->StretchRect(m_pSceneSurf, nullptr, m_pReflectSurf, nullptr, D3DTEXF_LINEAR);
}

void CPostProcessManager::SetFogOverride(bool bOverrideColor, DWORD dwFogColor, bool bOverrideRange, float fFogStart, float fFogEnd)
{
	m_bOverrideFogColor = bOverrideColor;
	m_dwFogColor        = dwFogColor;
	m_bOverrideFogRange = bOverrideRange;
	m_fFogStart         = fFogStart;
	m_fFogEnd           = fFogEnd;
}

void CPostProcessManager::FilterRenderState(D3DRENDERSTATETYPE Type, DWORD& Value) const
{
	if (m_bOverrideFogColor && Type == D3DRS_FOGCOLOR)
		Value = m_dwFogColor;
	else if (m_bOverrideFogRange && Type == D3DRS_FOGSTART)
		Value = *reinterpret_cast<const DWORD*>(&m_fFogStart);
	else if (m_bOverrideFogRange && Type == D3DRS_FOGEND)
		Value = *reinterpret_cast<const DWORD*>(&m_fFogEnd);
}

void CPostProcessManager::ReleaseRenderTargets()
{
	SafeRelease(m_pSavedBackBuffer);
	SafeRelease(m_pSceneSurf);
	SafeRelease(m_pSceneTex);
	SafeRelease(m_pBloomSurfA);
	SafeRelease(m_pBloomTexA);
	SafeRelease(m_pBloomSurfB);
	SafeRelease(m_pBloomTexB);
	SafeRelease(m_pPostSurf);
	SafeRelease(m_pPostTex);
	SafeRelease(m_pReflectSurf);
	SafeRelease(m_pReflectTex);
	SafeRelease(m_pSSAOSurf);
	SafeRelease(m_pSSAOTex);
	m_uWidth = 0;
	m_uHeight = 0;
}

void CPostProcessManager::ReleaseShaders()
{
	SafeRelease(m_pOldWaterPS);
	SafeRelease(m_pOldWaterVS);
	SafeRelease(m_pOldWaterDecl);
	SafeRelease(m_pPSBright);
	SafeRelease(m_pPSBlur);
	SafeRelease(m_pPSComposite);
	SafeRelease(m_pPSSkydome);
	SafeRelease(m_pPSWater);
	SafeRelease(m_pPSFXAA);
	SafeRelease(m_pPSWeatherTerrain);
	SafeRelease(m_pPSSSAO);
	SafeRelease(m_pPSHeightFog);
	SafeRelease(m_pVSWater);
	SafeRelease(m_pVSWeatherTerrain);
	SafeRelease(m_pVSHeightFog);
	SafeRelease(m_pWaterDecl);
	SafeRelease(m_pWTerrainDecl);
	SafeRelease(m_pHFogDecl);
}

bool CPostProcessManager::EnsureShaders(LPDIRECT3DDEVICE9EX pDevice)
{
	if (!pDevice)
		return false;
	if (m_bShaderTried)
		return m_bShaderOK;

	m_bShaderTried = true;
	m_bShaderOK = false;

	auto compilePS = [&](const char* src, IDirect3DPixelShader9** ppOut) -> bool
	{
		ID3DXBuffer* pCode = nullptr;
		ID3DXBuffer* pErr  = nullptr;
		HRESULT hr = D3DXCompileShader(
			src, static_cast<UINT>(strlen(src)),
			nullptr, nullptr, "main", "ps_3_0",
			0, &pCode, &pErr, nullptr);
		SafeRelease(pErr);
		if (FAILED(hr) || !pCode)
		{
			SafeRelease(pCode);
			return false;
		}
		hr = pDevice->CreatePixelShader(static_cast<const DWORD*>(pCode->GetBufferPointer()), ppOut);
		SafeRelease(pCode);
		return SUCCEEDED(hr) && (*ppOut != nullptr);
	};

	auto compileVS = [&](const char* src, IDirect3DVertexShader9** ppOut) -> bool
	{
		ID3DXBuffer* pCode = nullptr;
		ID3DXBuffer* pErr  = nullptr;
		HRESULT hr = D3DXCompileShader(
			src, static_cast<UINT>(strlen(src)),
			nullptr, nullptr, "main", "vs_3_0",
			0, &pCode, &pErr, nullptr);
		SafeRelease(pErr);
		if (FAILED(hr) || !pCode)
		{
			SafeRelease(pCode);
			return false;
		}
		hr = pDevice->CreateVertexShader(static_cast<const DWORD*>(pCode->GetBufferPointer()), ppOut);
		SafeRelease(pCode);
		return SUCCEEDED(hr) && (*ppOut != nullptr);
	};

	static const D3DVERTEXELEMENT9 c_waterDecl[] = {
		{ 0,  0, D3DDECLTYPE_FLOAT3,   D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 },
		{ 0, 12, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR,    0 },
		D3DDECL_END()
	};

	static const D3DVERTEXELEMENT9 c_wtDecl[] = {
		{ 0,  0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 },
		{ 0, 12, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_NORMAL,   0 },
		{ 0, 24, D3DDECLTYPE_FLOAT1, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 },
		D3DDECL_END()
	};

	static const D3DVERTEXELEMENT9 c_hfDecl[] = {
		{ 0,  0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 },
		{ 0, 12, D3DDECLTYPE_FLOAT1, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 },
		D3DDECL_END()
	};

	if (compilePS(s_szPSBright, &m_pPSBright) &&
	    compilePS(s_szPSBlur, &m_pPSBlur) &&
	    compilePS(s_szPSComposite, &m_pPSComposite) &&
	    compilePS(s_szPSSkydome, &m_pPSSkydome) &&
	    compilePS(s_szPSWater, &m_pPSWater) &&
	    compilePS(s_szPSFXAA, &m_pPSFXAA) &&
	    compilePS(s_szPSWeatherTerrain, &m_pPSWeatherTerrain) &&
	    compilePS(s_szPSSSAO, &m_pPSSSAO) &&
	    compilePS(s_szPSHeightFog, &m_pPSHeightFog) &&
	    compileVS(s_szVSWater, &m_pVSWater) &&
	    compileVS(s_szVSWeatherTerrain, &m_pVSWeatherTerrain) &&
	    compileVS(s_szVSHeightFog, &m_pVSHeightFog) &&
	    SUCCEEDED(pDevice->CreateVertexDeclaration(c_waterDecl, &m_pWaterDecl)) &&
	    SUCCEEDED(pDevice->CreateVertexDeclaration(c_wtDecl, &m_pWTerrainDecl)) &&
	    SUCCEEDED(pDevice->CreateVertexDeclaration(c_hfDecl, &m_pHFogDecl)))
	{
		m_bShaderOK = true;
	}
	else
	{
		ReleaseShaders();
	}
	return m_bShaderOK;
}

bool CPostProcessManager::EnsureRenderTargets(LPDIRECT3DDEVICE9EX pDevice, UINT uWidth, UINT uHeight)
{
	if (!pDevice || uWidth == 0 || uHeight == 0)
		return false;
	if (m_pSceneTex && m_uWidth == uWidth && m_uHeight == uHeight)
		return true;

	ReleaseRenderTargets();

	const UINT bw = std::max(1u, uWidth / 2);
	const UINT bh = std::max(1u, uHeight / 2);

	if (FAILED(pDevice->CreateTexture(uWidth, uHeight, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &m_pSceneTex, nullptr)) ||
	    FAILED(pDevice->CreateTexture(uWidth, uHeight, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &m_pPostTex, nullptr)) ||
	    FAILED(m_pSceneTex->GetSurfaceLevel(0, &m_pSceneSurf)) ||
	    FAILED(m_pPostTex->GetSurfaceLevel(0, &m_pPostSurf)) ||
	    FAILED(pDevice->CreateTexture(bw, bh, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &m_pReflectTex, nullptr)) ||
	    FAILED(m_pReflectTex->GetSurfaceLevel(0, &m_pReflectSurf)) ||
	    FAILED(pDevice->CreateTexture(bw, bh, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &m_pSSAOTex, nullptr)) ||
	    FAILED(m_pSSAOTex->GetSurfaceLevel(0, &m_pSSAOSurf)) ||
	    FAILED(pDevice->CreateTexture(bw, bh, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &m_pBloomTexA, nullptr)) ||
	    FAILED(m_pBloomTexA->GetSurfaceLevel(0, &m_pBloomSurfA)) ||
	    FAILED(pDevice->CreateTexture(bw, bh, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &m_pBloomTexB, nullptr)) ||
	    FAILED(m_pBloomTexB->GetSurfaceLevel(0, &m_pBloomSurfB)))
	{
		ReleaseRenderTargets();
		return false;
	}

	m_uWidth = uWidth;
	m_uHeight = uHeight;
	return true;
}

void CPostProcessManager::ApplyAnisotropicFiltering(LPDIRECT3DDEVICE9EX pDevice, int iAnisoLevel)
{
	if (!pDevice)
		return;

	DWORD dwMaxAniso = 1;
	if (iAnisoLevel == 1) dwMaxAniso = 4;
	else if (iAnisoLevel == 2) dwMaxAniso = 8;
	else if (iAnisoLevel >= 3) dwMaxAniso = 16;

	D3DCAPS9 caps{};
	if (SUCCEEDED(pDevice->GetDeviceCaps(&caps)) && caps.MaxAnisotropy > 0)
		dwMaxAniso = std::min(dwMaxAniso, caps.MaxAnisotropy);

	for (DWORD stage = 0; stage < 2; ++stage)
	{
		if (iAnisoLevel > 0 && dwMaxAniso > 1)
		{
			pDevice->SetSamplerState(stage, D3DSAMP_MINFILTER, D3DTEXF_ANISOTROPIC);
			pDevice->SetSamplerState(stage, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
			pDevice->SetSamplerState(stage, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
			pDevice->SetSamplerState(stage, D3DSAMP_MAXANISOTROPY, dwMaxAniso);
		}
		else
		{
			pDevice->SetSamplerState(stage, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
			pDevice->SetSamplerState(stage, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
			pDevice->SetSamplerState(stage, D3DSAMP_MAXANISOTROPY, 1);
		}
	}
}

void CPostProcessManager::RenderSkydome(LPDIRECT3DDEVICE9EX pDevice, const D3DXVECTOR3& vCamPos, const D3DXVECTOR3& vSunDir, int iSkyMode, float fTime, float fRainIntensity)
{
	if (!pDevice || iSkyMode <= 0)
		return;
	if (!EnsureShaders(pDevice) || !m_pPSSkydome)
		return;

	D3DXMATRIX matView, matProj, matVP, matInvVP;
	pDevice->GetTransform(D3DTS_VIEW, &matView);
	pDevice->GetTransform(D3DTS_PROJECTION, &matProj);
	D3DXMatrixMultiply(&matVP, &matView, &matProj);
	if (!D3DXMatrixInverse(&matInvVP, nullptr, &matVP))
		return;

	struct SQuadSkyVertex
	{
		float x, y, z, rhw;
		float dx, dy, dz;
	};

	D3DVIEWPORT9 vp{};
	if (FAILED(pDevice->GetViewport(&vp)) || vp.Width == 0 || vp.Height == 0)
		return;

	auto unprojectDir = [&](float ndcX, float ndcY) -> D3DXVECTOR3
	{
		D3DXVECTOR4 p(ndcX, ndcY, 1.0f, 1.0f);
		D3DXVECTOR4 w;
		D3DXVec4Transform(&w, &p, &matInvVP);
		if (fabsf(w.w) > 1e-6f)
		{
			w.x /= w.w;
			w.y /= w.w;
			w.z /= w.w;
		}
		D3DXVECTOR3 dir(w.x - vCamPos.x, w.y - vCamPos.y, w.z - vCamPos.z);
		D3DXVec3Normalize(&dir, &dir);
		return dir;
	};

	const D3DXVECTOR3 dTL = unprojectDir(-1.0f,  1.0f);
	const D3DXVECTOR3 dTR = unprojectDir( 1.0f,  1.0f);
	const D3DXVECTOR3 dBL = unprojectDir(-1.0f, -1.0f);
	const D3DXVECTOR3 dBR = unprojectDir( 1.0f, -1.0f);

	const float fw = static_cast<float>(vp.Width);
	const float fh = static_cast<float>(vp.Height);
	const SQuadSkyVertex quad[4] = {
		{ -0.5f,     -0.5f,     0.9999f, 1.0f, dTL.x, dTL.y, dTL.z },
		{ fw - 0.5f, -0.5f,     0.9999f, 1.0f, dTR.x, dTR.y, dTR.z },
		{ -0.5f,     fh - 0.5f, 0.9999f, 1.0f, dBL.x, dBL.y, dBL.z },
		{ fw - 0.5f, fh - 0.5f, 0.9999f, 1.0f, dBR.x, dBR.y, dBR.z },
	};

	DWORD dwZEnable = TRUE, dwZWrite = TRUE, dwFog = FALSE, dwCull = D3DCULL_CCW, dwAlpha = FALSE, dwFVF = 0;
	IDirect3DPixelShader9* pOldPS = nullptr;
	IDirect3DVertexShader9* pOldVS = nullptr;
	pDevice->GetRenderState(D3DRS_ZENABLE, &dwZEnable);
	pDevice->GetRenderState(D3DRS_ZWRITEENABLE, &dwZWrite);
	pDevice->GetRenderState(D3DRS_FOGENABLE, &dwFog);
	pDevice->GetRenderState(D3DRS_CULLMODE, &dwCull);
	pDevice->GetRenderState(D3DRS_ALPHABLENDENABLE, &dwAlpha);
	pDevice->GetFVF(&dwFVF);
	pDevice->GetPixelShader(&pOldPS);
	pDevice->GetVertexShader(&pOldVS);

	pDevice->SetRenderState(D3DRS_ZENABLE, FALSE);
	pDevice->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
	pDevice->SetRenderState(D3DRS_FOGENABLE, FALSE);
	pDevice->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
	pDevice->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	pDevice->SetVertexShader(nullptr);
	pDevice->SetPixelShader(m_pPSSkydome);

	const float cSky[4] = { static_cast<float>(iSkyMode), fTime, fRainIntensity, 0.0f };
	const float cSun[4] = { vSunDir.x, vSunDir.y, vSunDir.z, 0.0f };
	pDevice->SetPixelShaderConstantF(0, cSky, 1);
	pDevice->SetPixelShaderConstantF(1, cSun, 1);

	pDevice->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1 | D3DFVF_TEXCOORDSIZE3(0));
	pDevice->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(SQuadSkyVertex));

	pDevice->SetPixelShader(pOldPS);
	pDevice->SetVertexShader(pOldVS);
	SafeRelease(pOldPS);
	SafeRelease(pOldVS);
	pDevice->SetFVF(dwFVF);
	pDevice->SetRenderState(D3DRS_ZENABLE, dwZEnable);
	pDevice->SetRenderState(D3DRS_ZWRITEENABLE, dwZWrite);
	pDevice->SetRenderState(D3DRS_FOGENABLE, dwFog);
	pDevice->SetRenderState(D3DRS_CULLMODE, dwCull);
	pDevice->SetRenderState(D3DRS_ALPHABLENDENABLE, dwAlpha);
}

void CPostProcessManager::BeginWaterPass(LPDIRECT3DDEVICE9EX pDevice, const D3DXVECTOR3& vSunDir, int iSkyMode, float fTime)
{
	m_bInWaterPass = false;
	if (!pDevice || !EnsureShaders(pDevice) || !m_pPSWater || !m_pVSWater || !m_pWaterDecl)
		return;

	SafeRelease(m_pOldWaterPS);
	SafeRelease(m_pOldWaterVS);
	SafeRelease(m_pOldWaterDecl);
	pDevice->GetPixelShader(&m_pOldWaterPS);
	pDevice->GetVertexShader(&m_pOldWaterVS);
	pDevice->GetVertexDeclaration(&m_pOldWaterDecl);
	pDevice->GetRenderState(D3DRS_ZWRITEENABLE, &m_dwOldWaterZWrite);
	pDevice->GetRenderState(D3DRS_ALPHABLENDENABLE, &m_dwOldWaterAlpha);
	pDevice->GetRenderState(D3DRS_SRCBLEND, &m_dwOldWaterSrc);
	pDevice->GetRenderState(D3DRS_DESTBLEND, &m_dwOldWaterDst);

	D3DXMATRIX matView, matProj, matVP, matVPT, matInvView;
	pDevice->GetTransform(D3DTS_VIEW, &matView);
	pDevice->GetTransform(D3DTS_PROJECTION, &matProj);
	D3DXMatrixMultiply(&matVP, &matView, &matProj);
	D3DXMatrixTranspose(&matVPT, &matVP);

	D3DXVECTOR3 vCamPos(0.0f, 0.0f, 0.0f);
	if (D3DXMatrixInverse(&matInvView, nullptr, &matView))
		vCamPos = D3DXVECTOR3(matInvView._41, matInvView._42, matInvView._43);

	pDevice->SetVertexDeclaration(m_pWaterDecl);
	pDevice->SetVertexShader(m_pVSWater);
	pDevice->SetVertexShaderConstantF(0, reinterpret_cast<const float*>(&matVPT), 4);

	pDevice->SetPixelShader(m_pPSWater);
	const float cTime[4] = { fTime, static_cast<float>(iSkyMode), 0.0f, 0.0f };
	const float cSun[4]  = { vSunDir.x, vSunDir.y, vSunDir.z, 0.0f };
	const float cCam[4]  = { vCamPos.x, vCamPos.y, vCamPos.z, 0.0f };
	pDevice->SetPixelShaderConstantF(0, cTime, 1);
	pDevice->SetPixelShaderConstantF(1, cSun, 1);
	pDevice->SetPixelShaderConstantF(2, cCam, 1);

	pDevice->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
	pDevice->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
	pDevice->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	pDevice->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	m_bInWaterPass = true;
}

void CPostProcessManager::EndWaterPass(LPDIRECT3DDEVICE9EX pDevice)
{
	if (!m_bInWaterPass || !pDevice)
	{
		m_bInWaterPass = false;
		SafeRelease(m_pOldWaterPS);
		SafeRelease(m_pOldWaterVS);
		SafeRelease(m_pOldWaterDecl);
		return;
	}
	m_bInWaterPass = false;
	pDevice->SetPixelShader(nullptr);
	pDevice->SetVertexShader(nullptr);
	if (m_pOldWaterDecl)
		pDevice->SetVertexDeclaration(m_pOldWaterDecl);
	SafeRelease(m_pOldWaterPS);
	SafeRelease(m_pOldWaterVS);
	SafeRelease(m_pOldWaterDecl);
	pDevice->SetRenderState(D3DRS_ZWRITEENABLE, m_dwOldWaterZWrite);
	pDevice->SetRenderState(D3DRS_ALPHABLENDENABLE, m_dwOldWaterAlpha);
	pDevice->SetRenderState(D3DRS_SRCBLEND, m_dwOldWaterSrc);
	pDevice->SetRenderState(D3DRS_DESTBLEND, m_dwOldWaterDst);
}

void CPostProcessManager::RenderWeather(LPDIRECT3DDEVICE9EX pDevice, const D3DXVECTOR3& vFocusPos, int iWeather, int iSkyMode, float fTime)
{
	if (!pDevice || iWeather <= 0)
		return;

	auto hashF = [](int n) -> float {
		float x = sinf(static_cast<float>(n) * 12.9898f) * 43758.5453f;
		return x - floorf(x);
	};
	// True world-space wrapping so player genuinely WALKS THROUGH rain and snow
	auto wrapAround = [](float worldCoord, float center, float span) -> float {
		float half = span * 0.5f;
		float d = fmodf(worldCoord - center, span);
		if (d >  half) d -= span;
		if (d < -half) d += span;
		return center + d;
	};

	DWORD dwZEn = TRUE, dwZWr = TRUE, dwAB = FALSE, dwSrc = D3DBLEND_SRCALPHA, dwDst = D3DBLEND_INVSRCALPHA;
	DWORD dwCull = D3DCULL_CCW, dwFog = FALSE, dwLit = TRUE, dwFVF = 0;
	IDirect3DPixelShader9* pOldPS = nullptr;
	IDirect3DVertexShader9* pOldVS = nullptr;
	IDirect3DBaseTexture9* pOldTex = nullptr;
	D3DXMATRIX matOldWorld;

	pDevice->GetRenderState(D3DRS_ZENABLE, &dwZEn);
	pDevice->GetRenderState(D3DRS_ZWRITEENABLE, &dwZWr);
	pDevice->GetRenderState(D3DRS_ALPHABLENDENABLE, &dwAB);
	pDevice->GetRenderState(D3DRS_SRCBLEND, &dwSrc);
	pDevice->GetRenderState(D3DRS_DESTBLEND, &dwDst);
	pDevice->GetRenderState(D3DRS_CULLMODE, &dwCull);
	pDevice->GetRenderState(D3DRS_FOGENABLE, &dwFog);
	pDevice->GetRenderState(D3DRS_LIGHTING, &dwLit);
	pDevice->GetFVF(&dwFVF);
	pDevice->GetPixelShader(&pOldPS);
	pDevice->GetVertexShader(&pOldVS);
	pDevice->GetTexture(0, &pOldTex);
	pDevice->GetTransform(D3DTS_WORLD, &matOldWorld);

	D3DXMATRIX matIdentity;
	D3DXMatrixIdentity(&matIdentity);
	pDevice->SetTransform(D3DTS_WORLD, &matIdentity);
	pDevice->SetPixelShader(nullptr);
	pDevice->SetVertexShader(nullptr);
	pDevice->SetRenderState(D3DRS_ZENABLE, TRUE);
	pDevice->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
	pDevice->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
	pDevice->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	pDevice->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	pDevice->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
	pDevice->SetRenderState(D3DRS_FOGENABLE, FALSE);
	pDevice->SetRenderState(D3DRS_LIGHTING, FALSE);

	if (m_fRainIntensity > 0.01f)
	{
		// Wide-FOV world-space slanted rain streaks wrapping smoothly around vFocusPos (zero edge cut-off)
		struct SRainVtx { float x, y, z; DWORD color; };
		const int c_maxDrops = 2200;
		const int c_nDrops = std::max(1, static_cast<int>(c_maxDrops * m_fRainIntensity));
		static SRainVtx s_rain[c_maxDrops * 2];
		const float boxXY = 5500.0f;
		const float boxZ  = 1800.0f;
		const int aTop = static_cast<int>(((iSkyMode == 3) ? 24 : 34) * m_fRainIntensity);
		const int aBot = static_cast<int>(((iSkyMode == 3) ? 102 : 124) * m_fRainIntensity);
		const DWORD colTop = (iSkyMode == 3) ? D3DCOLOR_ARGB(aTop, 155, 182, 224) : D3DCOLOR_ARGB(aTop, 205, 222, 240);
		const DWORD colBot = (iSkyMode == 3) ? D3DCOLOR_ARGB(aBot, 178, 204, 238) : D3DCOLOR_ARGB(aBot, 222, 236, 250);

		pDevice->SetTexture(0, nullptr);
		pDevice->SetFVF(D3DFVF_XYZ | D3DFVF_DIFFUSE);

		for (int i = 0; i < c_nDrops; ++i)
		{
			float spd = 1550.0f + hashF(i * 5 + 7) * 520.0f;
			float origX = hashF(i * 3 + 1) * boxXY + fTime * 210.0f;
			float origY = hashF(i * 3 + 2) * boxXY + fTime * 105.0f;
			float origZ = hashF(i * 7 + 3) * boxZ  - fTime * spd;

			float wx = wrapAround(origX, vFocusPos.x, boxXY);
			float wy = wrapAround(origY, vFocusPos.y, boxXY);
			float wz = wrapAround(origZ, vFocusPos.z + 250.0f, boxZ);
			float len = (62.0f + hashF(i * 11 + 13) * 44.0f) * (0.65f + 0.35f * m_fRainIntensity);

			s_rain[i * 2 + 0] = { wx, wy, wz, colTop };
			s_rain[i * 2 + 1] = { wx + len * 0.14f, wy + len * 0.07f, wz - len, colBot };
		}
		pDevice->DrawPrimitiveUP(D3DPT_LINELIST, c_nDrops, s_rain, sizeof(SRainVtx));
	}

	pDevice->SetTransform(D3DTS_WORLD, &matOldWorld);
	pDevice->SetTexture(0, pOldTex);
	pDevice->SetPixelShader(pOldPS);
	pDevice->SetVertexShader(pOldVS);
	SafeRelease(pOldTex);
	SafeRelease(pOldPS);
	SafeRelease(pOldVS);
	pDevice->SetFVF(dwFVF);
	pDevice->SetRenderState(D3DRS_ZENABLE, dwZEn);
	pDevice->SetRenderState(D3DRS_ZWRITEENABLE, dwZWr);
	pDevice->SetRenderState(D3DRS_ALPHABLENDENABLE, dwAB);
	pDevice->SetRenderState(D3DRS_SRCBLEND, dwSrc);
	pDevice->SetRenderState(D3DRS_DESTBLEND, dwDst);
	pDevice->SetRenderState(D3DRS_CULLMODE, dwCull);
	pDevice->SetRenderState(D3DRS_FOGENABLE, dwFog);
	pDevice->SetRenderState(D3DRS_LIGHTING, dwLit);
}

void CPostProcessManager::RenderWeatherTerrain(LPDIRECT3DDEVICE9EX pDevice, const D3DXVECTOR3& vFocusPos, const D3DXVECTOR3& vSunDir, int iWeather, int iSkyMode, float fTime, TGetHeightFn fnGetHeight, void* pUser)
{
	const bool bCloudPass = (iSkyMode == 1 || iSkyMode == 2);
	const bool bRainPass  = (m_fWetness > 0.01f || m_fRainIntensity > 0.01f);
	if (!pDevice || (!bCloudPass && !bRainPass) || !fnGetHeight)
		return;
	if (!EnsureShaders(pDevice) || !m_pVSWeatherTerrain || !m_pPSWeatherTerrain || !m_pWTerrainDecl)
		return;

	struct SWTVtx { float x, y, z; float nx, ny, nz; float edge; };
	const int   N    = 34;          // 34x34 quads
	const float step = 190.0f;      // world units per quad (~6460x6460 area around player)
	const float halfSpan = (N * step) * 0.5f;
	const float baseX = floorf(vFocusPos.x / step) * step - halfSpan;
	const float baseY = floorf(vFocusPos.y / step) * step - halfSpan;

	static SWTVtx s_grid[(N + 1) * (N + 1)];
	static WORD   s_idx[N * N * 6];
	static bool   s_idxInit = false;
	if (!s_idxInit)
	{
		s_idxInit = true;
		int k = 0;
		for (int y = 0; y < N; ++y)
		{
			for (int x = 0; x < N; ++x)
			{
				WORD i0 = static_cast<WORD>(y * (N + 1) + x);
				WORD i1 = i0 + 1;
				WORD i2 = static_cast<WORD>((y + 1) * (N + 1) + x);
				WORD i3 = i2 + 1;
				s_idx[k++] = i0; s_idx[k++] = i1; s_idx[k++] = i2;
				s_idx[k++] = i1; s_idx[k++] = i3; s_idx[k++] = i2;
			}
		}
	}

	const float eps = step * 0.5f;
	for (int y = 0; y <= N; ++y)
	{
		float wy = baseY + y * step;
		for (int x = 0; x <= N; ++x)
		{
			float wx = baseX + x * step;
			float hC = fnGetHeight(wx, wy, pUser);
			float hL = fnGetHeight(wx - eps, wy, pUser);
			float hR = fnGetHeight(wx + eps, wy, pUser);
			float hD = fnGetHeight(wx, wy - eps, pUser);
			float hU = fnGetHeight(wx, wy + eps, pUser);
			D3DXVECTOR3 n(hL - hR, hD - hU, 2.0f * eps);
			D3DXVec3Normalize(&n, &n);

			float dx = (wx - vFocusPos.x) / halfSpan;
			float dy = (wy - vFocusPos.y) / halfSpan;
			float dist = sqrtf(dx * dx + dy * dy);
			float edge = std::max(0.0f, std::min(1.0f, 1.0f - (dist - 0.25f) / 0.55f));

			s_grid[y * (N + 1) + x] = { wx, wy, hC + 2.5f, n.x, n.y, n.z, edge };
		}
	}

	DWORD dwZEn = TRUE, dwZWr = TRUE, dwAB = FALSE, dwAT = FALSE, dwFog = FALSE, dwLit = TRUE;
	DWORD dwSrc = D3DBLEND_SRCALPHA, dwDst = D3DBLEND_INVSRCALPHA;
	DWORD dwCull = D3DCULL_CCW, dwDepthBias = 0, dwSlopeBias = 0;
	IDirect3DPixelShader9* pOldPS = nullptr;
	IDirect3DVertexShader9* pOldVS = nullptr;
	IDirect3DVertexDeclaration9* pOldDecl = nullptr;

	pDevice->GetRenderState(D3DRS_ZENABLE, &dwZEn);
	pDevice->GetRenderState(D3DRS_ZWRITEENABLE, &dwZWr);
	pDevice->GetRenderState(D3DRS_ALPHABLENDENABLE, &dwAB);
	pDevice->GetRenderState(D3DRS_ALPHATESTENABLE, &dwAT);
	pDevice->GetRenderState(D3DRS_FOGENABLE, &dwFog);
	pDevice->GetRenderState(D3DRS_LIGHTING, &dwLit);
	pDevice->GetRenderState(D3DRS_SRCBLEND, &dwSrc);
	pDevice->GetRenderState(D3DRS_DESTBLEND, &dwDst);
	pDevice->GetRenderState(D3DRS_CULLMODE, &dwCull);
	pDevice->GetRenderState(D3DRS_DEPTHBIAS, &dwDepthBias);
	pDevice->GetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, &dwSlopeBias);
	pDevice->GetPixelShader(&pOldPS);
	pDevice->GetVertexShader(&pOldVS);
	pDevice->GetVertexDeclaration(&pOldDecl);

	D3DXMATRIX matView, matProj, matVP, matVPT, matInvView;
	pDevice->GetTransform(D3DTS_VIEW, &matView);
	pDevice->GetTransform(D3DTS_PROJECTION, &matProj);
	D3DXMatrixMultiply(&matVP, &matView, &matProj);
	D3DXMatrixTranspose(&matVPT, &matVP);

	D3DXVECTOR3 vCamPos = vFocusPos;
	if (D3DXMatrixInverse(&matInvView, nullptr, &matView))
		vCamPos = D3DXVECTOR3(matInvView._41, matInvView._42, matInvView._43);

	float fBias = -0.00002f;
	float fSlope = -1.0f;
	pDevice->SetRenderState(D3DRS_ZENABLE, TRUE);
	pDevice->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
	pDevice->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
	pDevice->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
	pDevice->SetRenderState(D3DRS_FOGENABLE, FALSE);
	pDevice->SetRenderState(D3DRS_LIGHTING, FALSE);
	pDevice->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	pDevice->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	pDevice->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
	pDevice->SetRenderState(D3DRS_DEPTHBIAS, *reinterpret_cast<DWORD*>(&fBias));
	pDevice->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, *reinterpret_cast<DWORD*>(&fSlope));

	pDevice->SetVertexDeclaration(m_pWTerrainDecl);
	pDevice->SetVertexShader(m_pVSWeatherTerrain);
	pDevice->SetVertexShaderConstantF(0, reinterpret_cast<const float*>(&matVPT), 4);
	pDevice->SetPixelShader(m_pPSWeatherTerrain);

	const float cSun[4]    = { vSunDir.x, vSunDir.y, vSunDir.z, 0.0f };
	const float cCam[4]    = { vCamPos.x, vCamPos.y, vCamPos.z, 0.0f };
	pDevice->SetPixelShaderConstantF(1, cSun, 1);
	pDevice->SetPixelShaderConstantF(2, cCam, 1);
	pDevice->SetPixelShaderConstantF(3, reinterpret_cast<const float*>(&matVPT), 4);

	IDirect3DBaseTexture9* pOldTex0 = nullptr;
	pDevice->GetTexture(0, &pOldTex0);

	if (bCloudPass)
	{
		const float cCloud[4] = { fTime, 0.0f, static_cast<float>(iSkyMode), m_fRainIntensity };
		pDevice->SetPixelShaderConstantF(0, cCloud, 1);
		pDevice->SetTexture(0, nullptr);
		pDevice->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, (N + 1) * (N + 1), N * N * 2, s_idx, D3DFMT_INDEX16, s_grid, sizeof(SWTVtx));
	}

	if (bRainPass)
	{
		const float cRain[4] = { fTime, 1.0f, static_cast<float>(iSkyMode), m_fWetness };
		pDevice->SetPixelShaderConstantF(0, cRain, 1);
		pDevice->SetTexture(0, m_pReflectTex ? m_pReflectTex : m_pSceneTex);
		pDevice->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		pDevice->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		pDevice->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
		pDevice->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
		pDevice->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, (N + 1) * (N + 1), N * N * 2, s_idx, D3DFMT_INDEX16, s_grid, sizeof(SWTVtx));
		pDevice->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
		pDevice->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
	}

	pDevice->SetTexture(0, pOldTex0);
	SafeRelease(pOldTex0);

	pDevice->SetPixelShader(nullptr);
	pDevice->SetVertexShader(nullptr);
	if (pOldDecl)
		pDevice->SetVertexDeclaration(pOldDecl);
	SafeRelease(pOldPS);
	SafeRelease(pOldVS);
	SafeRelease(pOldDecl);
	pDevice->SetRenderState(D3DRS_ZENABLE, dwZEn);
	pDevice->SetRenderState(D3DRS_ZWRITEENABLE, dwZWr);
	pDevice->SetRenderState(D3DRS_ALPHABLENDENABLE, dwAB);
	pDevice->SetRenderState(D3DRS_ALPHATESTENABLE, dwAT);
	pDevice->SetRenderState(D3DRS_FOGENABLE, dwFog);
	pDevice->SetRenderState(D3DRS_LIGHTING, dwLit);
	pDevice->SetRenderState(D3DRS_SRCBLEND, dwSrc);
	pDevice->SetRenderState(D3DRS_DESTBLEND, dwDst);
	pDevice->SetRenderState(D3DRS_CULLMODE, dwCull);
	pDevice->SetRenderState(D3DRS_DEPTHBIAS, dwDepthBias);
	pDevice->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, dwSlopeBias);

}

void CPostProcessManager::RenderHeightFog(LPDIRECT3DDEVICE9EX pDevice, const D3DXVECTOR3& vAnchorXY, const D3DXVECTOR3& vSunDir, float fFixedWorldZ, int iSkyMode, float fTime)
{
	if (!pDevice || !EnsureShaders(pDevice) || !m_pVSHeightFog || !m_pPSHeightFog || !m_pHFogDecl)
		return;

	struct SHFVtx { float x, y, z; float edge; };
	DWORD dwZEn = TRUE, dwZWr = TRUE, dwAB = FALSE, dwSrc = D3DBLEND_SRCALPHA, dwDst = D3DBLEND_INVSRCALPHA;
	DWORD dwCull = D3DCULL_CCW, dwFog = FALSE, dwLit = TRUE;
	IDirect3DPixelShader9* pOldPS = nullptr;
	IDirect3DVertexShader9* pOldVS = nullptr;
	IDirect3DVertexDeclaration9* pOldDecl = nullptr;

	pDevice->GetRenderState(D3DRS_ZENABLE, &dwZEn);
	pDevice->GetRenderState(D3DRS_ZWRITEENABLE, &dwZWr);
	pDevice->GetRenderState(D3DRS_ALPHABLENDENABLE, &dwAB);
	pDevice->GetRenderState(D3DRS_SRCBLEND, &dwSrc);
	pDevice->GetRenderState(D3DRS_DESTBLEND, &dwDst);
	pDevice->GetRenderState(D3DRS_CULLMODE, &dwCull);
	pDevice->GetRenderState(D3DRS_FOGENABLE, &dwFog);
	pDevice->GetRenderState(D3DRS_LIGHTING, &dwLit);
	pDevice->GetPixelShader(&pOldPS);
	pDevice->GetVertexShader(&pOldVS);
	pDevice->GetVertexDeclaration(&pOldDecl);

	D3DXMATRIX matView, matProj, matVP, matVPT, matInvView;
	pDevice->GetTransform(D3DTS_VIEW, &matView);
	pDevice->GetTransform(D3DTS_PROJECTION, &matProj);
	D3DXMatrixMultiply(&matVP, &matView, &matProj);
	D3DXMatrixTranspose(&matVPT, &matVP);
	D3DXVECTOR3 vCamPos = vAnchorXY;
	if (D3DXMatrixInverse(&matInvView, nullptr, &matView))
		vCamPos = D3DXVECTOR3(matInvView._41, matInvView._42, matInvView._43);

	pDevice->SetRenderState(D3DRS_ZENABLE, TRUE);
	pDevice->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
	pDevice->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
	pDevice->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	pDevice->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	pDevice->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
	pDevice->SetRenderState(D3DRS_FOGENABLE, FALSE);
	pDevice->SetRenderState(D3DRS_LIGHTING, FALSE);

	pDevice->SetVertexDeclaration(m_pHFogDecl);
	pDevice->SetVertexShader(m_pVSHeightFog);
	pDevice->SetVertexShaderConstantF(0, reinterpret_cast<const float*>(&matVPT), 4);
	pDevice->SetPixelShader(m_pPSHeightFog);

	const float cFogP[4] = { fTime, static_cast<float>(iSkyMode), 0.0f, 0.0f };
	const float cFogS[4] = { vSunDir.x, vSunDir.y, vSunDir.z, 0.0f };
	const float cFogC[4] = { vCamPos.x, vCamPos.y, vCamPos.z, 0.0f };
	pDevice->SetPixelShaderConstantF(0, cFogP, 1);
	pDevice->SetPixelShaderConstantF(1, cFogS, 1);
	pDevice->SetPixelShaderConstantF(2, cFogC, 1);

	const float snap = 2000.0f;
	const float cx = floorf(vAnchorXY.x / snap) * snap + snap * 0.5f;
	const float cy = floorf(vAnchorXY.y / snap) * snap + snap * 0.5f;
	const float R = 14000.0f;
	const float z = fFixedWorldZ + 75.0f;

	SHFVtx fan[18];
	fan[0] = { cx, cy, z, 1.0f };
	for (int i = 0; i <= 16; ++i)
	{
		float ang = (static_cast<float>(i) / 16.0f) * 6.2831853f;
		fan[i + 1] = { cx + cosf(ang) * R, cy + sinf(ang) * R, z, 0.0f };
	}
	pDevice->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, 16, fan, sizeof(SHFVtx));

	pDevice->SetPixelShader(nullptr);
	pDevice->SetVertexShader(nullptr);
	if (pOldDecl)
		pDevice->SetVertexDeclaration(pOldDecl);
	SafeRelease(pOldPS);
	SafeRelease(pOldVS);
	SafeRelease(pOldDecl);
	pDevice->SetRenderState(D3DRS_ZENABLE, dwZEn);
	pDevice->SetRenderState(D3DRS_ZWRITEENABLE, dwZWr);
	pDevice->SetRenderState(D3DRS_ALPHABLENDENABLE, dwAB);
	pDevice->SetRenderState(D3DRS_SRCBLEND, dwSrc);
	pDevice->SetRenderState(D3DRS_DESTBLEND, dwDst);
	pDevice->SetRenderState(D3DRS_CULLMODE, dwCull);
	pDevice->SetRenderState(D3DRS_FOGENABLE, dwFog);
	pDevice->SetRenderState(D3DRS_LIGHTING, dwLit);
}

void CPostProcessManager::DrawFullscreenQuad(LPDIRECT3DDEVICE9EX pDevice, UINT uWidth, UINT uHeight)
{
	const float w = static_cast<float>(uWidth);
	const float h = static_cast<float>(uHeight);
	const SPostVertex quad[4] = {
		{ -0.5f,     -0.5f,     0.0f, 1.0f, 0.0f, 0.0f },
		{ w - 0.5f,  -0.5f,     0.0f, 1.0f, 1.0f, 0.0f },
		{ -0.5f,     h - 0.5f,  0.0f, 1.0f, 0.0f, 1.0f },
		{ w - 0.5f,  h - 0.5f,  0.0f, 1.0f, 1.0f, 1.0f },
	};
	pDevice->SetFVF(c_dwPostFVF);
	pDevice->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(SPostVertex));
}

bool CPostProcessManager::BeginScene3D(LPDIRECT3DDEVICE9EX pDevice)
{
	m_bInScene3D = false;
	if (!IsActive() || !pDevice)
		return false;

	m_pDevice = pDevice;
	if (!EnsureShaders(pDevice))
		return false;

	D3DVIEWPORT9 vp{};
	if (FAILED(pDevice->GetViewport(&vp)) || vp.Width == 0 || vp.Height == 0)
		return false;

	if (!EnsureRenderTargets(pDevice, vp.Width, vp.Height))
		return false;

	SafeRelease(m_pSavedBackBuffer);
	if (FAILED(pDevice->GetRenderTarget(0, &m_pSavedBackBuffer)) || !m_pSavedBackBuffer)
		return false;

	if (FAILED(pDevice->SetRenderTarget(0, m_pSceneSurf)))
	{
		SafeRelease(m_pSavedBackBuffer);
		return false;
	}

	pDevice->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xff000000, 1.0f, 0);
	m_bInScene3D = true;
	return true;
}

void CPostProcessManager::EndScene3D(LPDIRECT3DDEVICE9EX pDevice)
{
	if (!m_bInScene3D || !pDevice || !m_pSavedBackBuffer)
	{
		m_bInScene3D = false;
		SafeRelease(m_pSavedBackBuffer);
		return;
	}
	m_bInScene3D = false;

	DWORD dwOldZEnable = TRUE, dwOldZWrite = TRUE, dwOldAlphaBlend = FALSE, dwOldAlphaTest = FALSE;
	DWORD dwOldFog = FALSE, dwOldCull = D3DCULL_CCW, dwOldLighting = TRUE;
	DWORD dwOldFVF = 0;
	IDirect3DPixelShader9* pOldPS = nullptr;
	IDirect3DVertexShader9* pOldVS = nullptr;
	pDevice->GetRenderState(D3DRS_ZENABLE, &dwOldZEnable);
	pDevice->GetRenderState(D3DRS_ZWRITEENABLE, &dwOldZWrite);
	pDevice->GetRenderState(D3DRS_ALPHABLENDENABLE, &dwOldAlphaBlend);
	pDevice->GetRenderState(D3DRS_ALPHATESTENABLE, &dwOldAlphaTest);
	pDevice->GetRenderState(D3DRS_FOGENABLE, &dwOldFog);
	pDevice->GetRenderState(D3DRS_CULLMODE, &dwOldCull);
	pDevice->GetRenderState(D3DRS_LIGHTING, &dwOldLighting);
	pDevice->GetFVF(&dwOldFVF);
	pDevice->GetPixelShader(&pOldPS);
	pDevice->GetVertexShader(&pOldVS);

	pDevice->SetRenderState(D3DRS_ZENABLE, FALSE);
	pDevice->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
	pDevice->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	pDevice->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
	pDevice->SetRenderState(D3DRS_FOGENABLE, FALSE);
	pDevice->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
	pDevice->SetRenderState(D3DRS_LIGHTING, FALSE);
	pDevice->SetVertexShader(nullptr);

	pDevice->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
	pDevice->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
	pDevice->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	pDevice->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
	pDevice->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
	pDevice->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
	pDevice->SetSamplerState(1, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	pDevice->SetSamplerState(1, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);

	const UINT bw = std::max(1u, m_uWidth / 2);
	const UINT bh = std::max(1u, m_uHeight / 2);

	if (m_Settings.iBloom > 0)
	{
		const float fNightOffset = (m_Settings.iSkyMode == 3) ? -0.04f : 0.0f;
		const float fThreshold = ((m_Settings.iBloom >= 2) ? 0.72f : 0.80f) + fNightOffset;
		const float fIntensity = (m_Settings.iBloom >= 2) ? 0.90f : 0.65f;
		const float brightParams[4] = { fThreshold, 0.25f, fIntensity, 0.0f };

		pDevice->SetRenderTarget(0, m_pBloomSurfA);
		pDevice->SetPixelShader(m_pPSBright);
		pDevice->SetPixelShaderConstantF(0, brightParams, 1);
		pDevice->SetTexture(0, m_pSceneTex);
		DrawFullscreenQuad(pDevice, bw, bh);

		const float blurH[4] = { 1.0f / static_cast<float>(bw), 0.0f, 0.0f, 0.0f };
		const float blurV[4] = { 0.0f, 1.0f / static_cast<float>(bh), 0.0f, 0.0f };
		pDevice->SetPixelShader(m_pPSBlur);

		// 2-iteration ping-pong blur (H -> V -> H -> V) for wider, smoother atmospheric bloom
		for (int iPass = 0; iPass < 2; ++iPass)
		{
			pDevice->SetRenderTarget(0, m_pBloomSurfB);
			pDevice->SetPixelShaderConstantF(0, blurH, 1);
			pDevice->SetTexture(0, m_pBloomTexA);
			DrawFullscreenQuad(pDevice, bw, bh);

			pDevice->SetRenderTarget(0, m_pBloomSurfA);
			pDevice->SetPixelShaderConstantF(0, blurV, 1);
			pDevice->SetTexture(0, m_pBloomTexB);
			DrawFullscreenQuad(pDevice, bw, bh);
		}
	}

	const bool bUseSSAO = (m_Settings.bSSAO && m_pPSSSAO && m_pSSAOSurf && m_pSSAOTex);
	if (bUseSSAO)
	{
		const float cInvAO[4] = { 1.0f / static_cast<float>(m_uWidth), 1.0f / static_cast<float>(m_uHeight), 0.0f, 0.0f };
		pDevice->SetRenderTarget(0, m_pSSAOSurf);
		pDevice->SetPixelShader(m_pPSSSAO);
		pDevice->SetPixelShaderConstantF(0, cInvAO, 1);
		pDevice->SetTexture(0, m_pSceneTex);
		DrawFullscreenQuad(pDevice, bw, bh);
	}

	const bool bUseFXAA = (m_Settings.bFXAA && m_pPSFXAA && m_pPostSurf && m_pPostTex);
	pDevice->SetRenderTarget(0, bUseFXAA ? m_pPostSurf : m_pSavedBackBuffer);
	pDevice->SetPixelShader(m_pPSComposite);

	const float bloomStr   = (m_Settings.iBloom == 2) ? 0.44f : (m_Settings.iBloom == 1 ? 0.28f : 0.0f);
	const float sharpenStr = (m_Settings.iSharpen == 2) ? 0.22f : (m_Settings.iSharpen == 1 ? 0.10f : 0.0f);
	float godrayStr        = (m_Settings.iGodrays == 2) ? 0.46f : (m_Settings.iGodrays == 1 ? 0.26f : 0.0f);
	if (m_Settings.iSkyMode == 3)
		godrayStr *= 0.38f; // Night mode: keep moonlit rays crisp and low
	const float rimStr     = 0.0f; // Screen-space rim disabled to eliminate shimmering; character 3D specular only
	const float dofStr     = (m_Settings.iDoF == 1) ? 0.30f : 0.0f;

	const float cTexel[4]   = { 1.0f / static_cast<float>(m_uWidth), 1.0f / static_cast<float>(m_uHeight), bloomStr, bUseFXAA ? 0.0f : sharpenStr };
	const float cGodrays[4] = { m_Settings.fSunScreenX, m_Settings.fSunScreenY, godrayStr, rimStr };
	const float cGrading[4] = { static_cast<float>(m_Settings.iColorGrading), dofStr, static_cast<float>(m_Settings.iSkyMode), m_Settings.fSunVisible };
	const float cExtra[4]   = { m_fWetness, m_Settings.fTime, bUseSSAO ? 1.0f : 0.0f, 0.0f };

	pDevice->SetPixelShaderConstantF(0, cTexel, 1);
	pDevice->SetPixelShaderConstantF(1, cGodrays, 1);
	pDevice->SetPixelShaderConstantF(2, cGrading, 1);
	pDevice->SetPixelShaderConstantF(3, cExtra, 1);
	pDevice->SetTexture(0, m_pSceneTex);
	pDevice->SetTexture(1, (m_Settings.iBloom > 0) ? m_pBloomTexA : m_pSceneTex);
	pDevice->SetTexture(2, bUseSSAO ? m_pSSAOTex : m_pSceneTex);
	pDevice->SetSamplerState(2, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
	pDevice->SetSamplerState(2, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
	pDevice->SetSamplerState(2, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	pDevice->SetSamplerState(2, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
	DrawFullscreenQuad(pDevice, m_uWidth, m_uHeight);

	if (bUseFXAA)
	{
		const float cInv[4] = { 1.0f / static_cast<float>(m_uWidth), 1.0f / static_cast<float>(m_uHeight), sharpenStr, 0.0f };
		pDevice->SetRenderTarget(0, m_pSavedBackBuffer);
		pDevice->SetPixelShader(m_pPSFXAA);
		pDevice->SetPixelShaderConstantF(0, cInv, 1);
		pDevice->SetTexture(0, m_pPostTex);
		pDevice->SetTexture(1, nullptr);
		pDevice->SetTexture(2, nullptr);
		DrawFullscreenQuad(pDevice, m_uWidth, m_uHeight);
	}

	pDevice->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
	pDevice->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
	pDevice->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
	pDevice->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
	pDevice->SetSamplerState(2, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
	pDevice->SetSamplerState(2, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
	STATEMANAGER.SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
	STATEMANAGER.SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
	STATEMANAGER.SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
	STATEMANAGER.SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
	STATEMANAGER.SetSamplerState(2, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
	STATEMANAGER.SetSamplerState(2, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);

	pDevice->SetTexture(0, nullptr);
	pDevice->SetTexture(1, nullptr);
	pDevice->SetTexture(2, nullptr);
	pDevice->SetPixelShader(pOldPS);
	pDevice->SetVertexShader(pOldVS);
	SafeRelease(pOldPS);
	SafeRelease(pOldVS);
	pDevice->SetFVF(dwOldFVF);
	pDevice->SetRenderState(D3DRS_ZENABLE, dwOldZEnable);
	pDevice->SetRenderState(D3DRS_ZWRITEENABLE, dwOldZWrite);
	pDevice->SetRenderState(D3DRS_ALPHABLENDENABLE, dwOldAlphaBlend);
	pDevice->SetRenderState(D3DRS_ALPHATESTENABLE, dwOldAlphaTest);
	pDevice->SetRenderState(D3DRS_FOGENABLE, dwOldFog);
	pDevice->SetRenderState(D3DRS_CULLMODE, dwOldCull);
	pDevice->SetRenderState(D3DRS_LIGHTING, dwOldLighting);


	SafeRelease(m_pSavedBackBuffer);
}
