"""Create the Botanicus soil material whose appearance reacts to wetness."""

import unreal


ASSET_FOLDER = "/Game/Botanicus/Materials/Soil"
ASSET_NAME = "M_BotanicusSoilWetPatchesV2"
ASSET_PATH = f"{ASSET_FOLDER}/{ASSET_NAME}"
DRY_TINT = (0.036, 0.021, 0.013, 1.0)
DRY_COLOR_PARAMETER = "Dry Soil Color"
WET_TINT = (0.010, 0.006, 0.004, 1.0)
DRY_SPECULAR = 0.02
WET_SPECULAR = 0.05
WET_ROUGHNESS = 0.76
BASE_COLOR_PATH = (
    "/Game/Botanicus/Items/itemsMesh/TerreauDansPot/"
    "base_color_001.base_color_001"
)
NORMAL_PATH = (
    "/Game/Botanicus/Items/itemsMesh/TerreauDansPot/normal_001.normal_001"
)


def expression(material, expression_class, x, y):
    return unreal.MaterialEditingLibrary.create_material_expression(
        material, expression_class, x, y
    )


def connect(source, target, target_input, source_output=""):
    if not unreal.MaterialEditingLibrary.connect_material_expressions(
        source, source_output, target, target_input
    ):
        raise RuntimeError(f"Connexion impossible vers {target_input} sur {target.get_name()}")


def scalar_parameter(material, name, value, x, y):
    node = expression(material, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", value)
    return node


def vector_parameter(material, name, value, x, y):
    node = expression(material, unreal.MaterialExpressionVectorParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", value)
    return node


def texture_parameter(material, name, texture, x, y, sampler_type=None):
    node = expression(
        material, unreal.MaterialExpressionTextureSampleParameter2D, x, y
    )
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("texture", texture)
    if sampler_type is not None:
        node.set_editor_property("sampler_type", sampler_type)
    return node


def get_or_create_material():
    material = unreal.load_asset(ASSET_PATH)
    if isinstance(material, unreal.Material):
        return material
    unreal.EditorAssetLibrary.make_directory(ASSET_FOLDER)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        ASSET_NAME,
        ASSET_FOLDER,
        unreal.Material,
        unreal.MaterialFactoryNew(),
    )
    if not isinstance(material, unreal.Material):
        raise RuntimeError(f"Impossible de créer {ASSET_PATH}")
    return material



def configure_grain(material, texcoord, base_sample, dry_tint, wet_tint, patch_wetness):
    grain = next((node for node in unreal.ObjectIterator(unreal.MaterialExpressionCustom)
                  if node.get_outer() == material and
                  node.get_editor_property("description") == "Stylized clumps and fine grains"), None)
    if grain is None:
        grain = expression(material, unreal.MaterialExpressionCustom, -560, -220)
    grain.set_editor_property("description", "Stylized clumps and fine grains")
    grain.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    input_names = ("UV", "TextureDetail", "PieceTone", "DryColor", "WetColor", "Moisture")
    if tuple(str(pin.get_editor_property("input_name")) for pin in grain.get_editor_property("inputs")) != input_names:
        inputs = []
        for name in input_names:
            pin = unreal.CustomInput()
            pin.set_editor_property("input_name", name)
            inputs.append(pin)
        grain.set_editor_property("inputs", inputs)
    grain.set_editor_property("code", """
float2 Cells = UV * 33.0 + 1.25 * sin(UV.yx * float2(31.0,23.0));
float2 Cell = floor(Cells);
float2 Jitter = frac(sin(float2(dot(Cell,float2(127.1,311.7)),
                               dot(Cell,float2(269.5,183.3)))) * 43758.5453);
float Radius = lerp(0.17,0.43,Jitter.y);
float Clump = 1.0 - smoothstep(Radius * 0.40,Radius,length(frac(Cells) - lerp(0.28,0.72,Jitter)));
float Fine = frac(sin(dot(floor(UV * 146.0),float2(12.9898,78.233))) * 43758.5453);
float Detail = lerp(0.72,1.02,saturate(TextureDetail));
float3 Chip = Jitter.x > 0.74 ? float3(1.45,1.55,1.65) :
             Jitter.x < 0.38 ? float3(0.40,0.44,0.50) : float3(0.88,0.85,0.82);
float Pocket = 0.80 + 0.20 * sin(UV.x * 32.0 + sin(UV.y * 22.0));
float3 Earth = lerp(float3(Pocket,Pocket,Pocket),Chip,Clump * 0.90);
return lerp(DryColor.rgb,WetColor.rgb,Moisture) * Detail * Earth *
       (0.86 + Fine * 0.27) * lerp(0.42,1.0,PieceTone);
""")
    connect(texcoord, grain, "UV")
    connect(base_sample, grain, "TextureDetail", "R")
    vertex_color = next((node for node in unreal.ObjectIterator(unreal.MaterialExpressionVertexColor)
                         if node.get_outer() == material), None)
    if vertex_color is None:
        vertex_color = expression(material, unreal.MaterialExpressionVertexColor, -900, -380)
    connect(vertex_color, grain, "PieceTone", "R")
    connect(dry_tint, grain, "DryColor")
    connect(wet_tint, grain, "WetColor")
    connect(patch_wetness, grain, "Moisture")
    if not unreal.MaterialEditingLibrary.connect_material_property(
        grain, "", unreal.MaterialProperty.MP_BASE_COLOR
    ):
        raise RuntimeError(f"Impossible de connecter la couleur de {ASSET_PATH}")


def update_existing(material):
    nodes = [node for node in unreal.ObjectIterator(unreal.MaterialExpression)
             if node.get_outer() == material]
    params = {str(node.get_editor_property("parameter_name")): node for node in nodes
              if isinstance(node, (unreal.MaterialExpressionVectorParameter,
                                   unreal.MaterialExpressionTextureSampleParameter2D,
                                   unreal.MaterialExpressionScalarParameter))}
    texcoord = next(node for node in nodes
                    if isinstance(node, unreal.MaterialExpressionTextureCoordinate))
    # Older pot Blueprints write an orange tint to the legacy parameter.
    dry_color = params.get(DRY_COLOR_PARAMETER) or params["Dry Tint"]
    dry_color.set_editor_property("parameter_name", DRY_COLOR_PARAMETER)
    dry_color.set_editor_property("default_value", unreal.LinearColor(*DRY_TINT))
    params["Wet Tint"].set_editor_property("default_value",
                                           unreal.LinearColor(*WET_TINT))
    params["Dry Specular"].set_editor_property("default_value", DRY_SPECULAR)
    params["Wet Specular"].set_editor_property("default_value", WET_SPECULAR)
    params["Wet Roughness"].set_editor_property("default_value", WET_ROUGHNESS)
    patch_wetness = next(node for node in nodes if isinstance(node, unreal.MaterialExpressionMin))
    configure_grain(material, texcoord, params["Soil Base Texture"],
                    dry_color, params["Wet Tint"], patch_wetness)
    unreal.MaterialEditingLibrary.recompile_material(material)
    if not unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False):
        raise RuntimeError(f"Impossible d’enregistrer {ASSET_PATH}")


def build():
    base_texture = unreal.load_asset(BASE_COLOR_PATH)
    normal_texture = unreal.load_asset(NORMAL_PATH)
    if base_texture is None or normal_texture is None:
        raise RuntimeError("Textures de terreau introuvables")

    material = get_or_create_material()
    existing_base = unreal.MaterialEditingLibrary.get_material_property_input_node(
        material, unreal.MaterialProperty.MP_BASE_COLOR
    )
    if existing_base:
        update_existing(material)
        return

    base_sample = texture_parameter(
        material, "Soil Base Texture", base_texture, -900, -180
    )
    dry_tint = vector_parameter(
        material,
        DRY_COLOR_PARAMETER,
        unreal.LinearColor(*DRY_TINT),
        -900,
        20,
    )
    wet_tint = vector_parameter(
        material,
        "Wet Tint",
        unreal.LinearColor(*WET_TINT),
        -900,
        150,
    )
    wetness = scalar_parameter(material, "Wetness", 0.0, -900, 300)

    # Wetness does not cover the surface uniformly. A broad procedural noise
    # controls which patches become wet first. The threshold is built so that
    # Wetness=0 remains completely dry and Wetness=1 is guaranteed to cover
    # the entire surface.
    texcoord = expression(
        material, unreal.MaterialExpressionTextureCoordinate, -900, 470
    )
    patch_scale = scalar_parameter(
        material, "Wet Patch Scale", 3.2, -900, 580
    )
    scaled_uv = expression(
        material, unreal.MaterialExpressionMultiply, -650, 500
    )
    connect(texcoord, scaled_uv, "A")
    connect(patch_scale, scaled_uv, "B")
    patch_noise = expression(material, unreal.MaterialExpressionNoise, -440, 500)
    patch_noise.set_editor_property("quality", 2)
    patch_noise.set_editor_property("levels", 3)
    connect(scaled_uv, patch_noise, "Position")

    patchiness = scalar_parameter(
        material, "Wet Patchiness", 0.70, -420, 650
    )
    noise_threshold = expression(
        material, unreal.MaterialExpressionMultiply, -190, 510
    )
    connect(patch_noise, noise_threshold, "A")
    connect(patchiness, noise_threshold, "B")

    wetness_range = scalar_parameter(
        material, "Wetness Coverage Range", 1.70, -420, 790
    )
    scaled_wetness = expression(
        material, unreal.MaterialExpressionMultiply, -190, 760
    )
    connect(wetness, scaled_wetness, "A")
    connect(wetness_range, scaled_wetness, "B")
    coverage_threshold = expression(
        material, unreal.MaterialExpressionSubtract, 40, 590
    )
    connect(scaled_wetness, coverage_threshold, "A")
    connect(noise_threshold, coverage_threshold, "B")
    transition_softness = scalar_parameter(
        material, "Wet Edge Softness", 0.22, 20, 780
    )
    softened_coverage = expression(
        material, unreal.MaterialExpressionDivide, 260, 590
    )
    connect(coverage_threshold, softened_coverage, "A")
    connect(transition_softness, softened_coverage, "B")
    # Clamp explicitly with Max/Min nodes. MaterialExpressionSaturate does not
    # expose a connectable input under the same name on every UE version.
    clamp_minimum = scalar_parameter(
        material, "Wet Mask Minimum", 0.0, 260, 720
    )
    clamp_low = expression(material, unreal.MaterialExpressionMax, 480, 590)
    connect(softened_coverage, clamp_low, "A")
    connect(clamp_minimum, clamp_low, "B")
    clamp_maximum = scalar_parameter(
        material, "Wet Mask Maximum", 1.0, 480, 720
    )
    patch_wetness = expression(material, unreal.MaterialExpressionMin, 700, 590)
    connect(clamp_low, patch_wetness, "A")
    connect(clamp_maximum, patch_wetness, "B")

    configure_grain(material, texcoord, base_sample, dry_tint, wet_tint, patch_wetness)

    normal_sample = texture_parameter(
        material,
        "Soil Normal Texture",
        normal_texture,
        -300,
        160,
        unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL,
    )
    dry_roughness = scalar_parameter(material, "Dry Roughness", 0.92, -300, 360)
    wet_roughness = scalar_parameter(material, "Wet Roughness", WET_ROUGHNESS, -300, 470)
    roughness = expression(
        material, unreal.MaterialExpressionLinearInterpolate, 20, 390
    )
    connect(dry_roughness, roughness, "A")
    connect(wet_roughness, roughness, "B")
    connect(patch_wetness, roughness, "Alpha")

    dry_specular = scalar_parameter(material, "Dry Specular", DRY_SPECULAR, -300, 600)
    wet_specular = scalar_parameter(material, "Wet Specular", WET_SPECULAR, -300, 710)
    specular = expression(
        material, unreal.MaterialExpressionLinearInterpolate, 20, 620
    )
    connect(dry_specular, specular, "A")
    connect(wet_specular, specular, "B")
    connect(patch_wetness, specular, "Alpha")

    unreal.MaterialEditingLibrary.connect_material_property(
        normal_sample, "RGB", unreal.MaterialProperty.MP_NORMAL
    )
    unreal.MaterialEditingLibrary.connect_material_property(
        roughness, "", unreal.MaterialProperty.MP_ROUGHNESS
    )
    unreal.MaterialEditingLibrary.connect_material_property(
        specular, "", unreal.MaterialProperty.MP_SPECULAR
    )
    material.set_editor_property("two_sided", False)
    unreal.MaterialEditingLibrary.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False)
    unreal.log(f"Botanicus: {ASSET_PATH} créé avec le paramètre Wetness.")


build()
