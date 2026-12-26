# Builds every material of the game in /Game/Gunship/Materials. With the editor closed:
#   UnrealEditor-Cmd.exe <full path>/Gunship.uproject -run=pythonscript -script=<full path>/Tools/Look/make_materials.py
#     -unattended -nosplash -AllowCommandletRendering -EnablePlugins=PythonScriptPlugin
# Without -AllowCommandletRendering Unreal 5.9 refuses to compile materials. Look for "LOOK done" or "LOOK ERROR" in the log.
import unreal

FOLDER = "/Game/Gunship/Materials"
lib = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
P = unreal.MaterialProperty
problems = []


def pick(enum, name):
    # Python spells the names of the engine a little differently (BL_SceneColorAfterDOF, BL_SCENE_COLOR_AFTER_DOF)
    wanted = name.replace("_", "").lower()
    for key in dir(enum):
        if key.replace("_", "").lower() == wanted:
            return getattr(enum, key)
    raise RuntimeError("no %s in %s" % (name, enum))


class Paint:
    def __init__(self, name, **properties):
        path = FOLDER + "/" + name
        if assets.does_asset_exist(path):
            self.made = assets.load_asset(path)
            lib.delete_all_material_expressions(self.made)
        else:
            self.made = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
        self.name = name
        self.y = 0
        for key, value in properties.items():
            self.made.set_editor_property(key, value)

    def node(self, kind, **properties):
        self.y += 120
        made = lib.create_material_expression(self.made, kind, -900, self.y)
        for key, value in properties.items():
            made.set_editor_property(key, value)
        return made

    def scalar(self, name, value):
        return self.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=value)

    def vector(self, name, value):
        return self.node(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=unreal.LinearColor(*value))

    def data(self, index, default):
        # A number of its own for each instance. Things that are not instances get the default
        return self.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=index, const_default_value=default)

    def link(self, source, target, pin, output=""):
        if not lib.connect_material_expressions(source, output, target, pin):
            raise RuntimeError("%s: cannot link %s to %s" % (self.name, source.get_name(), pin))

    def custom(self, code, inputs, outputs=()):
        made = self.node(unreal.MaterialExpressionCustom, code=code, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3)
        pins = []
        for name in inputs:
            pin = unreal.CustomInput()
            pin.set_editor_property("input_name", name)
            pins.append(pin)
        made.set_editor_property("inputs", pins)
        extra = []
        for name, size in outputs:
            pin = unreal.CustomOutput()
            pin.set_editor_property("output_name", name)
            pin.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3 if size == 3 else unreal.CustomMaterialOutputType.CMOT_FLOAT1)
            extra.append(pin)
        made.set_editor_property("additional_outputs", extra)
        for name, value in inputs.items():
            source, output = value if isinstance(value, tuple) else (value, "")
            self.link(source, made, name, output)
        return made

    def out(self, source, prop, output=""):
        if not lib.connect_material_property(source, output, prop):
            raise RuntimeError("%s: cannot link output %s" % (self.name, output))

    def round_normal(self):
        # The normal of a ball around the middle of the thing, so that a chunky puff still gets a soft rim
        local = self.node(unreal.MaterialExpressionLocalPosition)
        turned = self.node(unreal.MaterialExpressionTransform, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
        self.link(local, turned, "")
        return turned

    def finish(self):
        for text in lib.recompile_material(self.made):
            problems.append(self.name)
            unreal.log_error("LOOK ERROR %s: %s" % (self.name, text))
        assets.save_loaded_asset(self.made, False)
        unreal.log("LOOK made " + self.name)


DECODE = """
float3 Paint = lerp(VC / 12.92, pow((VC + 0.055) / 1.055, 2.4), step(0.04045, VC));
"""


def make_low_poly():
    m = Paint("M_LowPoly", used_with_instanced_static_meshes=True)
    vertex = m.node(unreal.MaterialExpressionVertexColor)
    body = m.custom("float3 VC = Raw;" + DECODE + """
Paint *= Tint.rgb * (1 + Variation * (Random - 0.5));
Glow = Paint * saturate(1 - Alpha) * GlowStrength;
return saturate(Paint);
""", {"Raw": vertex, "Alpha": (vertex, "A"), "Tint": m.vector("Tint", (1, 1, 1, 1)), "Random": m.node(unreal.MaterialExpressionPerInstanceRandom),
      "Variation": m.scalar("Variation", 0.10), "GlowStrength": m.scalar("GlowStrength", 8.0)}, [("Glow", 3)])
    m.out(body, P.MP_BASE_COLOR, "return")
    m.out(body, P.MP_EMISSIVE_COLOR, "Glow")
    m.out(m.scalar("Roughness", 0.9), P.MP_ROUGHNESS)
    m.out(m.scalar("Specular", 0.15), P.MP_SPECULAR)
    m.finish()


def make_glow():
    # Tracers, flashes. Soft above 0 fades the rim of a ball
    m = Paint("M_Glow", blend_mode=pick(unreal.BlendMode, "BLEND_Additive"), shading_model=pick(unreal.MaterialShadingModel, "MSM_Unlit"), two_sided=False,
              used_with_instanced_static_meshes=True, translucency_pass=pick(unreal.MaterialTranslucencyPass, "MTP_BeforeDOF"),
              use_translucency_vertex_fog=False, enable_responsive_aa=True)
    body = m.custom("float3 VC = Raw;" + DECODE + """
float Facing = saturate(dot(normalize(Round), normalize(Cam)));
return Paint * Color.rgb * float3(R, G, B) * (Strength * Power * pow(max(Facing, 0.001), Soft));
""", {"Raw": m.node(unreal.MaterialExpressionVertexColor), "Color": m.vector("Color", (1, 1, 1, 1)), "Strength": m.scalar("Strength", 10.0), "Soft": m.scalar("Soft", 0.0),
      "Round": m.round_normal(), "Cam": m.node(unreal.MaterialExpressionCameraVectorWS),
      "R": m.data(0, 1.0), "G": m.data(1, 1.0), "B": m.data(2, 1.0), "Power": m.data(3, 1.0)})
    m.out(body, P.MP_EMISSIVE_COLOR)
    m.finish()


def make_fire():
    # Solid chunks of fire: white hot, orange, red, soot. Solid, so the heat stencil works on them
    m = Paint("M_Fire", shading_model=pick(unreal.MaterialShadingModel, "MSM_Unlit"), used_with_instanced_static_meshes=True)
    body = m.custom("""
float3 F = normalize(N);
float T = saturate(Temp + 0.16 * F.z + 0.22 * (dot(F, normalize(Cam)) - 0.6));
float3 Fire = lerp(float3(0.022, 0.017, 0.014), float3(1.5, 0.13, 0.015), smoothstep(0.05, 0.35, T));
Fire = lerp(Fire, float3(6.0, 1.5, 0.12), smoothstep(0.3, 0.62, T));
Fire = lerp(Fire, float3(14.0, 8.5, 3.2), smoothstep(0.6, 1.0, T));
return Fire * Strength;
""", {"N": m.node(unreal.MaterialExpressionVertexNormalWS), "Cam": m.node(unreal.MaterialExpressionCameraVectorWS), "Temp": m.data(0, 0.8), "Strength": m.scalar("Strength", 1.0)})
    m.out(body, P.MP_EMISSIVE_COLOR)
    m.finish()


def make_smoke():
    # Light is how much light falls on it: about 1 by day, 0.05 at night
    m = Paint("M_Smoke", blend_mode=pick(unreal.BlendMode, "BLEND_Translucent"), shading_model=pick(unreal.MaterialShadingModel, "MSM_Unlit"), two_sided=False,
              used_with_instanced_static_meshes=True, translucency_pass=pick(unreal.MaterialTranslucencyPass, "MTP_BeforeDOF"))
    body = m.custom("""
float3 F = normalize(N);
float Facing = saturate(dot(normalize(Round), normalize(Cam)));
Alpha = saturate(smoothstep(0.12, 0.8, Facing) * Opacity * Fade);
float3 Body = lerp(float3(0.045, 0.042, 0.04), float3(0.66, 0.57, 0.46), saturate(Pale)) * Color.rgb;
return Body * Light * (0.62 + 0.42 * F.z) + float3(2.4, 0.62, 0.08) * Warm * saturate(0.6 - 0.5 * F.z);
""", {"N": m.node(unreal.MaterialExpressionVertexNormalWS), "Round": m.round_normal(), "Cam": m.node(unreal.MaterialExpressionCameraVectorWS),
      "Opacity": m.data(0, 1.0), "Pale": m.data(1, 0.6), "Warm": m.data(2, 0.0),
      "Fade": m.scalar("Fade", 1.0), "Light": m.scalar("Light", 1.0), "Color": m.vector("Color", (1, 1, 1, 1))}, [("Alpha", 1)])
    m.out(body, P.MP_EMISSIVE_COLOR, "return")
    fade = m.node(unreal.MaterialExpressionDepthFade, fade_distance_default=200.0)
    m.link(body, fade, "Opacity", "Alpha")
    m.out(fade, P.MP_OPACITY)
    m.finish()


# Every read names its texture outright: the engine scans this text to learn which ones to bind
READ = """
#define GS_UV(P, Id) ClampSceneTextureUV(ViewportUVToSceneTextureUV(P, Id), Id)
#define GS_COLOR(P) SceneTextureLookup(GS_UV(P, PPI_PostProcessInput0), PPI_PostProcessInput0, true).rgb
#define GS_DEPTH(P) SceneTextureLookup(GS_UV(P, PPI_SceneDepth), PPI_SceneDepth, false).r
#define GS_HEATDEPTH(P) SceneTextureLookup(GS_UV(P, PPI_CustomDepth), PPI_CustomDepth, false).r
#define GS_STENCIL(P) SceneTextureLookup(GS_UV(P, PPI_CustomStencil), PPI_CustomStencil, false).r
#define GS_BASE(P) SceneTextureLookup(GS_UV(P, PPI_BaseColor), PPI_BaseColor, false).rgb
#define GS_NORMAL(P) SceneTextureLookup(GS_UV(P, PPI_WorldNormal), PPI_WorldNormal, false).rgb
#define GS_NOISE(P) frac(sin(dot(P, float2(12.9898, 78.233))) * 43758.5453)
// Hidden things stay hidden: what wrote the stencil has to be what the camera sees there
#define GS_SEEN(P, D) (GS_HEATDEPTH(P) <= (D) * 1.0004 + 40.0 ? 1.0 : 0.0)
float2 UV = GetViewportUV(Parameters);
float4 Size = GetSceneTextureViewSize(PPI_PostProcessInput0);
float2 Px = Size.zw;
float2 Pixel = UV * Size.xy;
"""


def screen(name, where, code, **scalars):
    m = Paint(name, material_domain=pick(unreal.MaterialDomain, "MD_PostProcess"), blendable_location=pick(unreal.BlendableLocation, where))
    inputs = {"Time": m.node(unreal.MaterialExpressionTime)}
    for key, value in scalars.items():
        inputs[key] = m.scalar(key, value)
    # Only what it uses, or the engine would bind the rest for nothing
    if "GS_SEEN" not in code:
        used = code
    else:
        used = code + "GS_HEATDEPTH("
    lines = [line for line in READ.split("\n") if not line.startswith("#define GS_") or line.startswith("#define GS_UV") or line.split("(")[0].split(" ")[1] + "(" in used]
    m.out(m.custom("\n".join(lines) + code, inputs), P.MP_EMISSIVE_COLOR)
    m.finish()


# Turns the scene into heat. Before temporal anti-aliasing, or the edges of the depth and stencil would crawl
THERMAL = """
static const float2 Taps[8] = {float2(1.2, 0), float2(-1.2, 0), float2(0, 1.2), float2(0, -1.2), float2(2.1, 2.1), float2(-2.1, 2.1), float2(2.1, -2.1), float2(-2.1, -2.1)};
float D = GS_DEPTH(UV);
// The picture of cold things, from what they are and not from how they are lit
float3 N = GS_NORMAL(UV);
N /= max(length(N), 0.001);
float Bright = sqrt(saturate(dot(GS_BASE(UV), float3(0.3, 0.59, 0.11))));
float Cold = 0.31 + 0.26 * (Bright - 0.5) + 0.11 * (1 - saturate(N.z)) + 0.05 * dot(N.xy, float2(0.8, 0.6));
Cold = lerp(0.35, Cold, exp(-D / 600000.0));
Cold = D > 5000000.0 ? 0.1 : Cold;

float Heat = GS_STENCIL(UV) / 255.0 * GS_SEEN(UV, D);
float Halo = 0;
[unroll] for (int I = 0; I < 8; ++I)
{
	float2 Q = UV + Taps[I] * Px;
	float QD = GS_DEPTH(Q);
	Halo = max(Halo, GS_STENCIL(Q) / 255.0 * GS_SEEN(Q, QD) * (I < 4 ? 0.62 : 0.34));
}
// Flashes and tracers have no stencil. Daylight never gets above 2 on the screen, they do
float3 Lit = GS_COLOR(UV);
float Extra = smoothstep(2.6, 8.0, max(Lit.r, max(Lit.g, Lit.b)));
float Hot = max(max(Heat, Halo), Extra);

float Shade = 0.88 + 0.12 * N.z;
float V = Heat > 0.01 ? lerp(Cold, 0.45 + 0.6 * Heat * Shade, saturate(Heat * 2.5)) : Cold;
V = max(V, lerp(Cold, 0.4 + 0.65 * Hot, saturate(Hot * 1.4)));
// Above 1 it blooms
float Out = pow(max(V, 0), 2.2) * (1 + 2.0 * pow(Hot, 4)) * View.OneOverPreExposure;
return Out.xxx;
"""

# The screen of the sensor. After tone mapping
THERMAL_SCREEN = """
float3 W = float3(0.3, 0.59, 0.11);
float V = dot(GS_COLOR(UV), W);
float Around = (dot(GS_COLOR(UV + float2(1, 0) * Px), W) + dot(GS_COLOR(UV - float2(1, 0) * Px), W) + dot(GS_COLOR(UV + float2(0, 1) * Px), W) + dot(GS_COLOR(UV - float2(0, 1) * Px), W)) * 0.25;
V = lerp(V, Around, 0.4);
V = saturate((V - 0.05) * Contrast);
V = lerp(V, V * V * (3 - 2 * V), 0.35);
V = lerp(V, 0.93 - 0.9 * V, Polarity);
float2 Grain = floor(Pixel / 1.5);
V += (GS_NOISE(Grain + frac(Time * 7.13) * 311.0) - 0.5) * 0.055 * Noise;
// Every column of the sensor is a little off, always in the same way
V += (GS_NOISE(float2(floor(Pixel.x / 2.0), 3.0)) - 0.5) * 0.016 * Noise;
V *= 1 - 0.045 * Noise * step(0.5, frac(Pixel.y / 3.0));
float2 C = (UV - 0.5) * float2(1.15, 1.0);
V *= 1 - 0.75 * smoothstep(0.12, 0.6, dot(C, C));
return saturate(V) * float3(0.97, 1.0, 0.98);
"""

# An image intensifier. After temporal anti-aliasing so that the grain lives, before bloom so that lights bleed
NIGHT_VISION = """
static const float2 Ring[12] = {float2(2, 0), float2(-2, 0), float2(0, 2), float2(0, -2), float2(3.5, 3.5), float2(-3.5, 3.5), float2(3.5, -3.5), float2(-3.5, -3.5), float2(7, 0), float2(-7, 0), float2(0, 7), float2(0, -7)};
float3 W = float3(0.4, 0.5, 0.1);
float2 C = (UV - 0.5) * float2(1.15, 1.0);
float Rim = dot(C, C);
float2 Soft = Px * (0.8 + 5.0 * Rim);
float L = dot(GS_COLOR(UV), W) * 0.4;
L += dot(GS_COLOR(UV + float2(1, 0) * Soft), W) * 0.15 + dot(GS_COLOR(UV - float2(1, 0) * Soft), W) * 0.15;
L += dot(GS_COLOR(UV + float2(0, 1) * Soft), W) * 0.15 + dot(GS_COLOR(UV - float2(0, 1) * Soft), W) * 0.15;
float D = GS_DEPTH(UV);
// Strobes are heat 1, too small to see from here unless they flash over a few pixels
float Flash = GS_STENCIL(UV) > 251.0 ? GS_SEEN(UV, D) : 0;
float Glare = 0;
[unroll] for (int I = 0; I < 12; ++I)
{
	float2 Q = UV + Ring[I] * Px;
	float Near = I < 4 ? 0.8 : (I < 8 ? 0.4 : 0.18);
	Glare += max(dot(GS_COLOR(Q), W) - 0.8, 0) * Near * 0.12;
	if (GS_STENCIL(Q) > 251.0)
	{
		float QD = GS_DEPTH(Q);
		Flash = max(Flash, GS_SEEN(Q, QD) * Near);
	}
}
L += min(Glare, 2.0);
float V = L * Gain;
V = 1.15 * V / (V + 0.55) + min(max(L - 0.6, 0) * 0.35, 2.5);
V += Flash * 3.5;
float G1 = GS_NOISE(floor(Pixel / 1.6) + frac(Time * 5.37) * 271.0);
float G2 = GS_NOISE(floor(Pixel / 3.0) + frac(Time * 3.71) * 173.0);
V += (G1 + G2 - 1.0) * (0.035 + 0.10 * saturate(V));
V = max(V, 0.004) * (1 - 0.9 * smoothstep(0.13, 0.42, Rim));
float3 Tint = lerp(float3(0.16, 1.0, 0.30), float3(0.72, 1.0, 0.78), saturate(V * 0.55 - 0.15));
return Tint * V * View.OneOverPreExposure;
"""

DAY_CAMERA = """
float3 Mid = GS_COLOR(UV);
float3 Around = (GS_COLOR(UV + float2(1, 0) * Px) + GS_COLOR(UV - float2(1, 0) * Px) + GS_COLOR(UV + float2(0, 1) * Px) + GS_COLOR(UV - float2(0, 1) * Px)) * 0.25;
float3 Out = Mid + clamp(Mid - Around, -0.12, 0.12) * 0.45;
Out += (GS_NOISE(floor(Pixel / 1.3) + frac(Time * 6.1) * 199.0) - 0.5) * 0.012;
float2 C = (UV - 0.5) * float2(1.15, 1.0);
return saturate(Out * (1 - 0.32 * smoothstep(0.15, 0.6, dot(C, C))));
"""


def main():
    make_low_poly()
    make_glow()
    make_fire()
    make_smoke()
    screen("M_Thermal", "BL_SceneColorAfterDOF", THERMAL)
    screen("M_ThermalScreen", "BL_SceneColorAfterTonemapping", THERMAL_SCREEN, Polarity=0.0, Contrast=1.08, Noise=1.0)
    screen("M_NightVision", "BL_SceneColorBeforeBloom", NIGHT_VISION, Gain=9.0)
    screen("M_DayCamera", "BL_SceneColorAfterTonemapping", DAY_CAMERA)
    if problems:
        unreal.log_error("LOOK FAILED: " + ", ".join(sorted(set(problems))))
    else:
        unreal.log("LOOK done")


main()
