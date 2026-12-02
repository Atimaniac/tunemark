"""Builds the logo that is laid onto a rock of the level itself.

The decal follows the surface of whatever rock it lands on: the rock stays the level's own,
only darkened under the logo, and the logo's lines glow.

Expects next to this file (made by decal_maps.ps1):
  T_TuneDecal_Color.png   the logo's colours
  T_TuneDecal_Glow.png    what the logo gives off as light
  T_TuneDecal_Mask.png    green: round soft-edged area the logo covers

Run with:
  UnrealEditor-Cmd.exe <project> -run=pythonscript -script=<this file>
"""
import os

import unreal

SOURCE = os.path.dirname(os.path.abspath(__file__))
DEST = "/Game/TuneBench/Decal"

tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
Sampler = unreal.MaterialSamplerType

if eal.does_directory_exist(DEST):
    eal.delete_directory(DEST)

for name in ("T_TuneDecal_Color", "T_TuneDecal_Glow", "T_TuneDecal_Mask"):
    task = unreal.AssetImportTask()
    task.filename = os.path.join(SOURCE, name + ".png")
    task.destination_path = DEST
    task.automated = True
    task.replace_existing = True
    task.save = True
    tools.import_asset_tasks([task])

mask = unreal.load_asset(DEST + "/T_TuneDecal_Mask")
mask.set_editor_property("srgb", False)
mask.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
eal.save_loaded_asset(mask)

decal = tools.create_asset("M_TuneDecal", DEST, unreal.Material, unreal.MaterialFactoryNew())
decal.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
decal.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)


def node(kind, x, y):
    return mel.create_material_expression(decal, kind, x, y)


def sample(name, sampler, x, y):
    made = node(unreal.MaterialExpressionTextureSample, x, y)
    made.set_editor_property("texture", unreal.load_asset(DEST + "/" + name))
    made.set_editor_property("sampler_type", sampler)
    return made


def times(source, output, factor, x, y):
    made = node(unreal.MaterialExpressionMultiply, x, y)
    made.set_editor_property("const_b", factor)
    mel.connect_material_expressions(source, output, made, "A")
    return made


color = sample("T_TuneDecal_Color", Sampler.SAMPLERTYPE_COLOR, -1000, -200)
glow = sample("T_TuneDecal_Glow", Sampler.SAMPLERTYPE_COLOR, -1000, 200)
area = sample("T_TuneDecal_Mask", Sampler.SAMPLERTYPE_MASKS, -1000, 600)

# Surface colour: the logo, kept dark, because its light comes from the glow.
surface = times(color, "RGB", 0.3, -600, -200)

# Where the logo's lines are, the decal covers the rock fully; between them the rock shows
# through, only darkened, so its own cracks and moss stay visible.
lines = times(glow, "G", 2.5, -600, 300)
backing = times(area, "G", 0.6, -600, 600)
cover = node(unreal.MaterialExpressionAdd, -400, 450)
mel.connect_material_expressions(lines, "", cover, "A")
mel.connect_material_expressions(backing, "", cover, "B")
limited = node(unreal.MaterialExpressionSaturate, -250, 450)
mel.connect_material_expressions(cover, "", limited, "")
opacity = node(unreal.MaterialExpressionMultiply, -100, 450)
mel.connect_material_expressions(limited, "", opacity, "A")
mel.connect_material_expressions(area, "G", opacity, "B")

# The level is lit at real-world sun strength, so the glow follows the camera exposure;
# otherwise it would be lost in daylight.
strength = times(glow, "RGB", 2.5, -600, 0)
exposed = node(unreal.MaterialExpressionEyeAdaptationInverse, -400, 0)
mel.connect_material_expressions(strength, "", exposed, "LightValueInput")
lit = node(unreal.MaterialExpressionMultiply, -200, 0)
mel.connect_material_expressions(exposed, "", lit, "A")
mel.connect_material_expressions(area, "G", lit, "B")

rough = node(unreal.MaterialExpressionConstant, -600, 800)
rough.set_editor_property("r", 0.7)

mel.connect_material_property(surface, "", unreal.MaterialProperty.MP_BASE_COLOR)
mel.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
mel.connect_material_property(lit, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
mel.recompile_material(decal)
eal.save_loaded_asset(decal)
eal.save_directory(DEST, only_if_is_dirty=False, recursive=True)
unreal.log("TuneBench decal ready")
