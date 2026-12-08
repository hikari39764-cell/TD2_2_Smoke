// 第三段階の黒煙の大蛇の体。背骨に沿った管を「節」（輪 2 つの面にはさまれた短い筒）に分け、節を奥から順に、
// 不透明の後に描く（深度へは書かない）。節の中を視線に沿って少しずつ進みながら煙の濃さを足し合わせる。
// ・濃さは「軸からの距離」をノイズで削った形。体の座標（軸のまわりと頭からの長さ）でノイズを引くので、模様は体と
//   一緒に動き、尾の方へ流れる。
// ・数える点は、視線の上で画面全体に共通の刻み（カメラからの距離が 刻み × 整数 + ずらし）に置く。節の境目（輪の面）で
//   点を分け合うので、どの向きから見ても同じ所を二度数えない（頭を正面から見ても重ならない）。
// ・光り方：こぶの頂は太陽と空の光を受け、谷は暗い（もこもこが黒い煙の中でも読める）。体の中の雷は谷から漏れ、
//   目は頭の煙に空いた窪みの奥で光る。光る物の明るさは「画面の白を 1」として決める（露出が変わっても同じに見える）。
// インスタンス 0 は描かない値の置き場（目と陰の値。下の SerpentValues）、インスタンス 1 以降が節。
// 同じシェーダーで、体（黒い煙）と、吐き出す霧の塊（白い煙）を、値を変えて描く。
#include "HIKARI/Lighting.hlsli"
#include "HIKARI/Sky.hlsli"
#include "HIKARI/ShaderLib.hlsli"

struct SerpentSegment
{
    // row[0..2] が頭側の輪、row[3..5] が尾側の輪。
    // 輪：xyz 中心 + w 頭の先からの長さ (m)、xyz 軸の向き（尾の方）+ w 煙の半径 (m)、xyz 模様の基準の向き +
    //     w カメラからこの距離より近い煙を薄くする (m。0 は掛けない)
    float4 row[6];
};

StructuredBuffer<SerpentSegment> gSerpentSegments : HIKARI_SURFACE_INSTANCES;
// 繰り返すノイズ。rg は低い周波数の層（r がこの層、g が次の層）、ba は細かい周波数の層（同じ並び）。
Texture2DArray<float4> gSerpentNoise : HIKARI_SURFACE_TEXTURE_0;

HIKARI_SURFACE_CONSTANTS_BEGIN
    float4 gSerpentAlbedoDensity;  // rgb 煙の色、a 濃さ（1 m あたり）
    float4 gSerpentTimeNoise;      // x 秒、y 大きい模様の細かさ (1/m)、z 細かい模様の細かさ (1/m)、w 尾へ流れる速さ (m/秒)
    float4 gSerpentShape;          // x 削る強さ、y 縁の硬さ、z ねじれ (rad/m)、w 回る速さ (rad/秒)
    float4 gSerpentGlow;           // rgb 体の中の光（色 × 強さ。画面の白が 1）、a 霧の掛かり方（0〜1）
    float4 gSerpentEye;            // rgb 目の光（色 × 強さ。画面の白が 1）、a 目の短い方の半径 (m。0 で目なし)
    float4 gSerpentFade;           // x これより下で消える高さ、y 消える幅の逆数、z 現れ方、w 数える刻み (m)
    float4 gSerpentLight;          // x 太陽の倍率、y 空の光の倍率、z 影の濃さ、w 殻の倍率
    float4 gSerpentExtra;          // x 細かい模様の強さ、y 体の中の光の間隔の逆数 (1/m)、z 光が頭へ走る速さ（間隔/秒）、w 局所光の倍率
HIKARI_SURFACE_CONSTANTS_END

// インスタンス 0 の並び（SerpentBodyRender.h の SerpentTubeValues と同じ）：
//   row[0] xyz 目 A の位置、        w 細かいこぶの陰の強さ（0〜1）
//   row[1] xyz 目 B の位置、        w 丸みの陰の強さ（0〜1。谷を暗く、太陽の反対側を暗く）
//   row[2] xyz 目 A の向く先（外）、w 目の伸び（長い方 ÷ 短い方）
//   row[3] xyz 目 B の向く先、      w 体の中の光が閃く割合（0〜1）
//   row[4] xyz 目 A の長い方の向き、w 光がまたたく速さ（回/秒）
//   row[5] xyz 目 B の長い方の向き、w 目の窪みの広がり（奥行き 1 m あたりの広がり m）。負の時は、頭のモデルがある：
//          窪みは空けず、目の中点から尾の方へ「目の半径 × (−この値)」までは煙を置かない（下の kSerpentHeadRamp）

// 節の形（SerpentBodyRender.cpp の頂点の並びと合わせる）：筒の側面（輪 × 17）、頭側のふた（中心 + 17）、
// 尾側のふた（中心 + 17）。
static const uint kSerpentColumns = 16u;
static const uint kSerpentRingVertices = 17u;
static const float kSerpentNoiseLayers = 32.0f;
static const float kSerpentTwoPi = 6.2831853f;
static const int kSerpentMaxSamples = 48;
// 頭のモデルがある時：煙を置かない所の後ろで、元の濃さへ戻すまでの長さと、この扱いをする頭の先からの長さの上限
// （どちらも、目の半径に対する倍率）。上限より後ろの体は、頭のそばを通っていても煙を消さない。
static const float kSerpentHeadRamp = 7.0f;
static const float kSerpentHeadZone = 40.0f;

struct SerpentVertex
{
    float4 position : SV_POSITION;
    float3 worldPosition : TEXCOORD0;
    // 節の面の外向き（側面は軸から外、ふたは軸の向き）。視線が入る面か出る面かを見分ける。
    float3 outward : TEXCOORD1;
    nointerpolation uint segment : TEXCOORD2;
};

SerpentVertex SurfaceVS(uint vertexId : SV_VertexID, uint instanceId : SV_InstanceID)
{
    SerpentVertex output;
    output.position = float4(0.0f, 0.0f, 0.0f, 1.0f);
    output.worldPosition = 0.0f.xxx;
    output.outward = float3(0.0f, 1.0f, 0.0f);
    output.segment = instanceId;
    if (instanceId == 0u)
    {
        return output;
    }
    const SerpentSegment segment = gSerpentSegments[instanceId];
    bool tail = false;
    bool cap = false;
    bool middle = false;
    uint column = 0u;
    if (vertexId < kSerpentRingVertices * 2u)
    {
        tail = vertexId >= kSerpentRingVertices;
        column = vertexId - (tail ? kSerpentRingVertices : 0u);
    }
    else
    {
        const uint capVertex = vertexId - kSerpentRingVertices * 2u;
        const uint capSize = kSerpentRingVertices + 1u;
        tail = capVertex >= capSize;
        cap = true;
        const uint local = capVertex - (tail ? capSize : 0u);
        middle = local == 0u;
        column = middle ? 0u : local - 1u;
    }
    const uint base = tail ? 3u : 0u;
    const float3 center = segment.row[base].xyz;
    const float3 tangent = normalize(segment.row[base + 1u].xyz);
    const float3 normal = normalize(segment.row[base + 2u].xyz);
    const float3 binormal = cross(tangent, normal);
    const float angle = (float)column / (float)kSerpentColumns * kSerpentTwoPi;
    const float3 around = normal * cos(angle) + binormal * sin(angle);
    // 殻は、節の両端の太い方の半径で作る（煙のある範囲を必ず包む）。
    const float reach = max(segment.row[1].w, segment.row[4].w) * gSerpentLight.w;
    output.worldPosition = center + (middle ? 0.0f.xxx : around * reach);
    output.outward = cap ? (tail ? tangent : -tangent) : around;
    output.position = mul(HikariSurfaceViewProjection, float4(output.worldPosition, 1.0f));
    return output;
}

// ノイズの箱の座標（1 で一巡り）で、低い層と細かい層を 1 回の読みで引く。z は層の間を自分で混ぜる。
float2 SerpentNoise(float3 coordinate)
{
    const float layer = coordinate.z * kSerpentNoiseLayers;
    const float base = floor(layer);
    const float blend = layer - base;
    const float wrapped = base - kSerpentNoiseLayers * floor(base / kSerpentNoiseLayers);
    const float4 texel = gSerpentNoise.SampleLevel(HIKARI_SAMPLER_LINEAR_WRAP, float3(coordinate.xy, wrapped), 0.0f);
    return float2(lerp(texel.r, texel.g, blend), lerp(texel.b, texel.a, blend));
}

// その点での体の断面（中心・軸・模様の基準・頭からの長さ・半径）。
struct SerpentFrame
{
    float3 center;
    float3 tangent;
    float3 normal;
    float3 binormal;
    float arc;
    float radius;
};

// 節の 2 つの輪の間を、点が輪の面からどれだけ進んだかで混ぜる（隣の節と輪の面でつながる）。
// 節の少し外（影を調べる点）でもそのまま延ばす。
SerpentFrame SerpentFrameAt(SerpentSegment segment, float3 position)
{
    const float3 headTangent = segment.row[1].xyz;
    const float3 tailTangent = segment.row[4].xyz;
    const float fromHead = dot(position - segment.row[0].xyz, headTangent);
    const float toTail = dot(segment.row[3].xyz - position, tailTangent);
    const float total = fromHead + toTail;
    const float blend = clamp(abs(total) > 1.0e-4f ? fromHead / total : 0.5f, -3.0f, 4.0f);
    SerpentFrame frame;
    frame.center = lerp(segment.row[0].xyz, segment.row[3].xyz, blend);
    frame.tangent = normalize(lerp(headTangent, tailTangent, saturate(blend)));
    const float3 guide = lerp(segment.row[2].xyz, segment.row[5].xyz, saturate(blend));
    frame.normal = normalize(guide - frame.tangent * dot(guide, frame.tangent));
    frame.binormal = cross(frame.tangent, frame.normal);
    frame.arc = lerp(segment.row[0].w, segment.row[3].w, blend);
    frame.radius = max(lerp(segment.row[1].w, segment.row[4].w, blend), 0.02f);
    return frame;
}

// 模様の値（0〜1）の山と谷をはっきりさせる。
float SerpentContrast(float value)
{
    return smoothstep(0.18f, 0.82f, value);
}

// 体の座標での煙の濃さ（0〜1）。height は軸からの距離（半径に対する割合。こぶの頂ほど大きい）、depth は煙の面からの
// 深さ（半径に対する割合）、fine は細かい模様（0〜1。小さい所が細かい谷）。
float SerpentDensity(SerpentFrame frame, float3 position, out float height, out float depth, out float fine)
{
    const float3 relative = position - frame.center;
    const float3 radial = relative - frame.tangent * dot(relative, frame.tangent);
    const float u = length(radial) / frame.radius;
    height = u;
    depth = 0.0f;
    fine = 1.0f;
    if (u > gSerpentLight.w)
    {
        return 0.0f;
    }
    // 体の座標：軸のまわりは長さに沿ってねじり、時間で回す。長さの向きは尾へ流す。
    const float twist = frame.arc * gSerpentShape.z + gSerpentTimeNoise.x * gSerpentShape.w;
    float sine;
    float cosine;
    sincos(twist, sine, cosine);
    const float x = dot(radial, frame.normal);
    const float y = dot(radial, frame.binormal);
    const float3 bodyPosition =
        float3(x * cosine - y * sine, x * sine + y * cosine, frame.arc - gSerpentTimeNoise.x * gSerpentTimeNoise.w);
    // 大きい模様で輪郭を押し引きし（もこもこ）、細かい模様で縁だけを削る（中は詰まったまま）。
    const float low = SerpentContrast(SerpentNoise(bodyPosition * gSerpentTimeNoise.y).x);
    const float shape = 1.0f - u + (low - 0.5f) * gSerpentShape.x;
    if (shape <= 0.0f)
    {
        return 0.0f;
    }
    // 細かい模様は少し速く流して、大きい模様の上を滑らせる。
    const float3 detailPosition =
        bodyPosition + float3(0.0f, 0.0f, -gSerpentTimeNoise.x * gSerpentTimeNoise.w * 0.35f);
    const float high = SerpentNoise(detailPosition * gSerpentTimeNoise.z + float3(0.37f, 0.11f, 0.53f)).y;
    fine = high;
    depth = shape - (1.0f - high) * gSerpentExtra.x * saturate(1.0f - shape * 1.6f);
    return saturate(depth * gSerpentShape.y);
}

// 軸に垂直な面で、点から向き direction へ進んで煙の半径の外へ出るまでの距離。
float SerpentExitDistance(SerpentFrame frame, float3 position, float3 direction)
{
    const float3 relative = position - frame.center;
    const float3 radial = relative - frame.tangent * dot(relative, frame.tangent);
    const float3 across = direction - frame.tangent * dot(direction, frame.tangent);
    const float a = dot(across, across);
    if (a < 1.0e-4f)
    {
        return frame.radius * 4.0f;
    }
    const float b = dot(radial, across);
    const float c = dot(radial, radial) - frame.radius * frame.radius;
    const float discriminant = max(b * b - a * c, 0.0f);
    return max((-b + sqrt(discriminant)) / a, 0.0f);
}

// 誤差関数の近似（目の光を視線に沿って足し合わせるのに使う）。
float SerpentErf(float value)
{
    return tanh(value * 1.2025f);
}

// 目は細長い（長い方の向き axis へ stretch 倍）。長い方を縮めた座標へ写すと丸いぼかしになる。
float3 SerpentEyeSpace(float3 value, float3 axis, float squeeze)
{
    return value - axis * (dot(value, axis) * squeeze);
}

// 目 1 つの光を、視線の区間 [from, to] で足し合わせた量。目の真ん中を短い方へ横切ると 1。center は、視線が目に
// 一番近づく所までの距離（そこまでの煙で遮る）。lengthwise は、その所の、目の長い方に沿った位置（−1〜1 が目の
// 端から端）。crossing は、視線が目の芯にどれだけ近いか（芯を通ると 1、短い方の半径だけ離れると 1/e）。
float SerpentEyeAmount(float3 camera, float3 ray, float3 eye, float3 axis, float squeeze, float radius, float from,
                       float to, out float center, out float lengthwise, out float crossing)
{
    const float3 scaledRay = SerpentEyeSpace(ray, axis, squeeze);
    const float scale = max(length(scaledRay), 1.0e-3f);
    const float3 direction = scaledRay / scale;
    const float3 toEye = SerpentEyeSpace(eye - camera, axis, squeeze);
    const float along = dot(toEye, direction);
    center = along / scale;
    lengthwise = dot(camera + ray * center - eye, axis) * (1.0f - squeeze) / max(radius, 1.0e-3f);
    const float miss = max(dot(toEye, toEye) - along * along, 0.0f);
    const float inverse = 1.0f / max(radius, 1.0e-3f);
    const float across = exp(-miss * inverse * inverse);
    crossing = across;
    if (across < 1.0e-3f)
    {
        return 0.0f;
    }
    const float amount =
        0.5f * (SerpentErf((to * scale - along) * inverse) - SerpentErf((from * scale - along) * inverse)) / scale;
    return min(across * amount, 1.6f);
}

// 目の窪み：目のまわりと、目から外へ広がる穴で、煙を抜く（1 がそのまま、0 が抜く）。
float SerpentSocket(float3 position, float3 eye, float3 facing, float3 axis, float squeeze, float radius, float widen)
{
    const float3 offset = SerpentEyeSpace(position - eye, axis, squeeze);
    const float along = dot(offset, facing);
    // 頭の外まで届けば十分（その先の体は抜かない）。
    if (along > radius * 16.0f)
    {
        return 1.0f;
    }
    const float distance2 = dot(offset, offset);
    const float across = along > 0.0f ? sqrt(max(distance2 - along * along, 0.0f)) : sqrt(distance2);
    const float reach = radius * 1.7f + max(along, 0.0f) * widen;
    return smoothstep(0.65f, 1.0f, across / reach);
}

// 目の光が、まわりの煙を照らす強さ。
float SerpentEyeHalo(float3 position, float3 eye, float3 axis, float squeeze, float radius)
{
    const float3 offset = SerpentEyeSpace(position - eye, axis, squeeze);
    const float ratio = dot(offset, offset) / (radius * radius * 9.0f);
    return 1.0f / ((1.0f + ratio) * (1.0f + ratio));
}

// 体の中の光（雷）：長さに沿って並んだ区切りが、ばらばらに閃く。閃いた区切りの真ん中ほど強い。
float SerpentFlash(float arc, float chance, float rate)
{
    const float along = arc * gSerpentExtra.y + gSerpentTimeNoise.x * gSerpentExtra.z;
    const float cell = floor(along);
    const float within = along - cell - 0.5f;
    const float tick = floor(gSerpentTimeNoise.x * rate);
    const float pick = frac(sin(cell * 12.9898f + tick * 78.233f) * 43758.5453f);
    const float strength = frac(sin(cell * 39.346f + tick * 11.135f) * 24634.6345f);
    return step(1.0f - chance, pick) * (0.45f + 0.55f * strength) * exp(-within * within * 9.0f);
}

float4 SurfaceDepthAwarePS(SerpentVertex input) : SV_TARGET
{
    const SerpentSegment segment = gSerpentSegments[input.segment];
    const SerpentSegment values = gSerpentSegments[0];
    const float3 headCenter = segment.row[0].xyz;
    const float3 tailCenter = segment.row[3].xyz;
    const float3 headTangent = segment.row[1].xyz;
    const float3 tailTangent = segment.row[4].xyz;
    const float reach = max(segment.row[1].w, segment.row[4].w) * gSerpentLight.w;

    const float3 camera = HikariViewCameraPosition();
    const float3 toSurface = input.worldPosition - camera;
    const float3 ray = toSurface / max(length(toSurface), 1.0e-3f);

    // 節の筒の軸（輪の中心を結ぶ線）。
    const float3 span = tailCenter - headCenter;
    const float spanLength = length(span);
    const float3 axis = spanLength > 1.0e-4f ? span / spanLength : headTangent;

    // カメラが節の中にいる時は視線が入る面が無いので、出る面で描く。外にいる時は入る面だけで描く
    // （どの画素も節 1 つにつき 1 回）。
    const float cameraFromHead = dot(camera - headCenter, headTangent);
    const float cameraToTail = dot(tailCenter - camera, tailTangent);
    const float3 cameraOffset = camera - headCenter;
    const float3 cameraAcross = cameraOffset - axis * dot(cameraOffset, axis);
    const float cameraGap = dot(cameraAcross, cameraAcross) - reach * reach;
    const bool inside = cameraFromHead >= 0.0f && cameraToTail >= 0.0f && cameraGap < -0.04f * reach * reach;
    const bool entering = dot(input.outward, ray) < 0.0f;
    if (entering == inside)
    {
        discard;
    }

    // 視線が節の中にある区間 [from, to]（カメラからの距離）：輪の面 2 つと筒。
    float from = 0.0f;
    float to = 1.0e9f;
    const float headRate = dot(ray, headTangent);
    if (abs(headRate) > 1.0e-5f)
    {
        const float crossing = -cameraFromHead / headRate;
        if (headRate > 0.0f)
        {
            from = max(from, crossing);
        }
        else
        {
            to = min(to, crossing);
        }
    }
    else if (cameraFromHead < 0.0f)
    {
        discard;
    }
    const float tailRate = -dot(ray, tailTangent);
    if (abs(tailRate) > 1.0e-5f)
    {
        const float crossing = -cameraToTail / tailRate;
        if (tailRate > 0.0f)
        {
            from = max(from, crossing);
        }
        else
        {
            to = min(to, crossing);
        }
    }
    else if (cameraToTail < 0.0f)
    {
        discard;
    }
    const float3 rayAcross = ray - axis * dot(ray, axis);
    const float quadA = dot(rayAcross, rayAcross);
    if (quadA > 1.0e-6f)
    {
        const float quadB = dot(cameraAcross, rayAcross);
        const float discriminant = quadB * quadB - quadA * cameraGap;
        if (discriminant <= 0.0f)
        {
            discard;
        }
        const float root = sqrt(discriminant);
        from = max(from, (-quadB - root) / quadA);
        to = min(to, (-quadB + root) / quadA);
    }
    else if (cameraGap > 0.0f)
    {
        discard;
    }
    // 不透明の物の手前で止める。
    const uint2 size = HikariSceneDepthSize();
    const float2 screenUv = input.position.xy / float2(size);
    float3 receiver;
    if (HikariSceneWorldPosition(screenUv, HikariSceneDepthAt(int2(input.position.xy)), receiver))
    {
        to = min(to, dot(receiver - camera, ray));
    }
    if (to <= from)
    {
        discard;
    }

    // 数える点：カメラからの距離が 刻み × (整数 + ずらし)。隣の節と同じ並びを分け合う。
    const float stride = max(gSerpentFade.w, 0.02f);
    const uint frameIndex = (uint)(gSerpentTimeNoise.x * 60.0f) & 63u;
    const float jitter = HikariInterleavedGradientNoise(input.position.xy, frameIndex);
    float distance = (ceil(from / stride - jitter) + jitter) * stride;

    const float3 sunDirection = HikariSunDirection();
    const float3 sunRadiance = HikariSunRadiance(input.worldPosition) * gSerpentLight.x;
    const float3 skyUp = HikariSkyDiffuse(float3(0.0f, 1.0f, 0.0f)) * gSerpentLight.y;
    const float3 skyDown = HikariSkyDiffuse(float3(0.0f, -1.0f, 0.0f)) * gSerpentLight.y;
    const float3 albedo = gSerpentAlbedoDensity.rgb;
    const float sigma = gSerpentAlbedoDensity.a * gSerpentFade.z;
    // 太陽の光が煙でカメラの方へ曲がる割合（どの向きにも同じなら 1）。太陽に向かって見ると縁が明るく抜け、
    // 太陽を背にすると少し明るい。面の拡散（色 × 輝度）に対して、煙は 1/4。
    const float sunCosine = dot(ray, sunDirection);
    const float forwardLobe = 0.6975f / pow(max(1.3025f - 1.1f * sunCosine, 1.0e-3f), 1.5f);
    const float backLobe = 0.9375f / pow(max(1.0625f + 0.5f * sunCosine, 1.0e-3f), 1.5f);
    const float fineShade = values.row[0].w;
    const float formShade = values.row[1].w;
    const float flashChance = values.row[3].w;
    const float flashRate = values.row[4].w;
    const bool glowing = dot(gSerpentGlow.rgb, 1.0f.xxx) > 0.0f && flashChance > 0.0f;

    // 目：長い方を縮める割合、区間の中の光の量、目の位置までの距離。
    const bool eyed = gSerpentEye.a > 0.0f;
    const float eyeRadius = max(gSerpentEye.a, 1.0e-3f);
    const float eyeSqueeze = 1.0f - 1.0f / max(values.row[2].w, 1.0f);
    const float eyeWiden = values.row[5].w;
    float eyeCenterA = 0.0f;
    float eyeCenterB = 0.0f;
    float eyeAmountA = 0.0f;
    float eyeAmountB = 0.0f;
    float eyeAlongA = 0.0f;
    float eyeAlongB = 0.0f;
    float eyeCrossA = 0.0f;
    float eyeCrossB = 0.0f;
    if (eyed)
    {
        eyeAmountA = SerpentEyeAmount(camera, ray, values.row[0].xyz, values.row[4].xyz, eyeSqueeze, eyeRadius, from,
                                      to, eyeCenterA, eyeAlongA, eyeCrossA);
        eyeAmountB = SerpentEyeAmount(camera, ray, values.row[1].xyz, values.row[5].xyz, eyeSqueeze, eyeRadius, from,
                                      to, eyeCenterB, eyeAlongB, eyeCrossB);
    }
    // 頭のモデルがある時：目の光は、目が向いている側（前と外）から見た時だけ描く。後ろや反対側からは、頭に隠れる
    // （頭を流体の煙で作っている時は、煙の管の煙が無いので、こうしないと頭の後ろから目の光が透けて見える）。
    if (eyed && eyeWiden < 0.0f)
    {
        eyeAmountA *= smoothstep(-0.2f, 0.25f, dot(-ray, values.row[2].xyz));
        eyeAmountB *= smoothstep(-0.2f, 0.25f, dot(-ray, values.row[3].xyz));
    }
    float eyeClearA = 1.0f;
    float eyeClearB = 1.0f;

    // color は物理の量（太陽と空の光）、shine は画面の白を 1 とした光る物（最後に露出に合わせて足す）。
    float3 color = 0.0f.xxx;
    float3 shine = 0.0f.xxx;
    float transmittance = 1.0f;
    float3 litPosition = input.worldPosition;
    float3 litNormal = input.outward;
    bool litFound = false;
    for (int count = 0; count < kSerpentMaxSamples && distance < to; ++count, distance += stride)
    {
        const float3 position = camera + ray * distance;
        const SerpentFrame frame = SerpentFrameAt(segment, position);
        float height;
        float depth;
        float fine;
        float density = SerpentDensity(frame, position, height, depth, fine);
        // 雲海の下は見せない。
        density *= saturate((position.y - gSerpentFade.x) * gSerpentFade.y);
        // カメラのすぐ前の煙は薄くする（追跡戦で体のそばを飛ぶ時に、画面が黒く塞がらないように）。輪の w が 0 なら掛けない。
        const float nearFade = max(segment.row[2].w, segment.row[5].w);
        if (nearFade > 0.0f)
            density *= smoothstep(nearFade * 0.25f, nearFade, distance);
        float haloA = 0.0f;
        float haloB = 0.0f;
        if (eyed && density > 0.0f && eyeWiden < 0.0f)
        {
            // 頭のモデルがある時：モデルの頭が出ている所には、煙を置かない（薄い煙の層が、頭の上に縞になって透けて
            // 見える）。目の光は、煙が無くても描く。
            if (frame.arc < kSerpentHeadZone * eyeRadius)
            {
                const float behind = dot(position - 0.5f * (values.row[0].xyz + values.row[1].xyz), frame.tangent);
                density *= smoothstep(-eyeWiden * eyeRadius, (kSerpentHeadRamp - eyeWiden) * eyeRadius, behind);
            }
        }
        else if (eyed && density > 0.0f)
        {
            density *= SerpentSocket(position, values.row[0].xyz, values.row[2].xyz, values.row[4].xyz, eyeSqueeze,
                                     eyeRadius, eyeWiden) *
                       SerpentSocket(position, values.row[1].xyz, values.row[3].xyz, values.row[5].xyz, eyeSqueeze,
                                     eyeRadius, eyeWiden);
            haloA = SerpentEyeHalo(position, values.row[0].xyz, values.row[4].xyz, eyeSqueeze, eyeRadius);
            haloB = SerpentEyeHalo(position, values.row[1].xyz, values.row[5].xyz, eyeSqueeze, eyeRadius);
        }

        if (density > 0.002f)
        {
            const float3 relativePosition = position - frame.center;
            const float3 outward =
                normalize(relativePosition - frame.tangent * dot(relativePosition, frame.tangent) +
                          float3(0.0f, 1.0e-4f, 0.0f));
            if (!litFound)
            {
                litFound = true;
                litPosition = position;
                litNormal = outward;
            }
            // こぶの頂は開けていて（1）、谷の底は囲まれている（0）。細かい谷も少し暗くする。
            const float open = saturate((height - 0.4f) / 0.9f);
            const float crease = lerp(1.0f, smoothstep(0.1f, 0.7f, fine), fineShade);
            const float valley = lerp(1.0f, 0.05f + 0.95f * open * open, formShade) * crease;
            // 太陽の影：太陽の向きへ体を抜けるまでの長さのうち、手前は少し先の濃さ（もこもこの影）、
            // その先は詰まった体として数える。
            float lightHeight;
            float lightDepth;
            float lightFine;
            const float probe = frame.radius * 0.4f;
            const float3 probePosition = position + sunDirection * probe;
            const float towardSun = SerpentDensity(SerpentFrameAt(segment, probePosition), probePosition, lightHeight,
                                                   lightDepth, lightFine);
            const float exitDistance = SerpentExitDistance(frame, position, sunDirection);
            const float opticalDepth = sigma * gSerpentLight.z *
                                       ((density * 0.5f + towardSun * 0.5f) * min(exitDistance, probe * 2.0f) +
                                        0.8f * max(exitDistance - probe * 2.0f, 0.0f));
            // 影の中にも少し回り込ませる（厚い煙の中で何度も曲がった光の代わり）。
            const float sunVisibility = exp(-opticalDepth) * 0.86f + exp(-opticalDepth * 0.2f) * 0.14f;
            // 厚い煙は面のように光を受ける：太陽の側のこぶが明るく、反対側と谷が暗い。縁を抜ける光（太陽に向かって
            // 見た時の縁の輝き）は向きに依らない。
            const float wrap = saturate((dot(outward, sunDirection) + 0.35f) / 1.35f);
            const float facing = lerp(1.0f, wrap * (0.35f + 0.65f * open), formShade) * crease;
            const float3 sunLight =
                sunRadiance * (sunVisibility * 0.25f * (backLobe * 0.55f * facing + forwardLobe * 0.45f));
            // 空の光は、煙の面から深いほど、谷の底ほど届かない。
            const float skyBlend = saturate(outward.y * 0.5f + 0.5f);
            const float skyVisibility = exp(-max(depth, 0.0f) * sigma * frame.radius * 0.55f) * 0.9f + 0.1f;
            const float3 ambient = lerp(skyDown, skyUp, skyBlend) * (skyVisibility * valley);
            const float alpha = 1.0f - exp(-density * sigma * stride);
            const float weight = transmittance * alpha;
            color += weight * albedo * (sunLight + ambient);
            // 体の中の雷：谷の底ほど強く漏れる。
            if (glowing)
            {
                const float leak = (1.0f - open) * (1.0f - open) + 0.05f;
                // 頭のまわりでは閃かせない（顔は黒い煙のまま残し、目の光を立たせる）。目の無い管（霧の塊）はそのまま。
                const float faceKeep = eyed ? smoothstep(2.0f, 6.0f, frame.arc / frame.radius) : 1.0f;
                shine += weight * gSerpentGlow.rgb * (SerpentFlash(frame.arc, flashChance, flashRate) * leak * faceKeep);
            }
            // 目の光が窪みの煙を照らす。
            shine += weight * gSerpentEye.rgb * ((haloA + haloB) * 0.12f);
            transmittance *= 1.0f - alpha;
        }
        if (distance < eyeCenterA)
        {
            eyeClearA = transmittance;
        }
        if (distance < eyeCenterB)
        {
            eyeClearB = transmittance;
        }
        if (transmittance < 0.01f)
        {
            break;
        }
    }
    // 目：焼けた獣の目。両端がとがった細長い形で、縁は赤く締まり、瞳の側ほど明るく白く焼ける。真ん中に、レンズ形の
    // 縦の瞳が暗く残る。熾火のように、むらがゆっくり流れ、細かく明るさが揺らぐ。まわりへは、淡くにじむだけ。
    const float eyeTime = gSerpentTimeNoise.x;
    const float eyeFlicker = 0.88f + 0.12f * sin(eyeTime * 21.0f) * sin(eyeTime * 6.7f + 1.3f);
    const float eyeLuminance = dot(gSerpentEye.rgb, float3(0.2126f, 0.7152f, 0.0722f));
    const float3 eyeHot = float3(1.0f, 0.84f, 0.56f) * (eyeLuminance * 2.4f);
    float3 eyeLight = 0.0f.xxx;
    {
        const float eyeAlongs[2] = {eyeAlongA, eyeAlongB};
        const float eyeAmounts[2] = {eyeAmountA, eyeAmountB};
        const float eyeCrosses[2] = {eyeCrossA, eyeCrossB};
        const float eyeClears[2] = {eyeClearA, eyeClearB};
        for (int side = 0; side < 2; ++side)
        {
            const float along = eyeAlongs[side];
            const float shape = eyeAmounts[side] * sqrt(saturate(1.0f - along * along * 0.5f));
            const float rim = smoothstep(0.36f, 0.5f, shape);
            const float core = smoothstep(0.58f, 0.95f, shape);
            // 視線が芯からどれだけ離れているか（0 が芯、1 が縁）。
            const float off = saturate(sqrt(-log(max(eyeCrosses[side], 1.0e-3f))) / 1.1f);
            // 瞳：芯の所でいちばん広く、縁へ細くなるレンズ形。
            const float pupilHalf = 0.1f * sqrt(saturate(1.0f - off * off)) + 0.012f;
            const float pupil = lerp(0.05f, 1.0f, smoothstep(pupilHalf * 0.6f, pupilHalf * 1.5f, abs(along)));
            // 虹彩：瞳の側が明るく、両端へ暗く沈む。熾火のむら（長い方に沿った縞が、ゆっくり流れる）。
            const float iris = lerp(0.45f, 1.0f, exp(-along * along * 2.2f));
            const float phase = side == 0 ? 0.0f : 2.1f;
            const float mottle = 0.8f + 0.2f * sin(along * 9.0f + phase + sin(eyeTime * 1.7f + phase) * 1.4f) *
                                            sin(off * 6.0f - eyeTime * 2.3f + phase);
            eyeLight += (gSerpentEye.rgb * (rim * iris) + eyeHot * (core * iris * iris)) *
                        (pupil * mottle * eyeClears[side]);
        }
    }
    const float eyeSoft = eyeAmountA * eyeClearA + eyeAmountB * eyeClearB;
    shine += eyeLight * eyeFlicker + gSerpentEye.rgb * (eyeSoft * 0.1f);

    const float opacity = 1.0f - transmittance;
    if (opacity <= 0.002f && dot(shine, 1.0f.xxx) <= 1.0e-4f)
    {
        discard;
    }
    // 局所光（雷の光など）：最初に煙に当たった所の外向きを法線にして、煙の濃さの分だけ受ける。
    if (gSerpentExtra.w > 0.0f && litFound)
    {
        const HikariPbrSurface surface = HikariBuildPbrSurface(albedo, 0.0f, 1.0f, litNormal, -ray);
        const HikariLightLobes local = HikariEvaluateLocalLightLobes(surface, litPosition, input.position.xy, litNormal);
        color += local.diffuse * (opacity * gSerpentExtra.w);
    }
    const float fog = HikariFogAmount(litPosition) * gSerpentGlow.a;
    color = lerp(color, HikariFogColor() * opacity, fog);
    float4 result = HikariOutputRadiance(float4(color, opacity));
    // 光る物は、画面の白を 1 とした明るさ。公開のシェーダー層に、その明るさを出力へ写す関数が無いので、出力へそのまま
    // 足す（出力に掛かっている露出は、表示の露出とほぼ同じ）。霧には半分だけ隠れる（遠くでも目が見える）。
    result.rgb += shine * (1.0f - fog * 0.5f);
    return result;
}
