"""Counts the project's textures by size, texture group and whether they are virtual textures.

Reads the asset registry only, nothing is loaded or changed.
Run with:
  UnrealEditor-Cmd.exe <project> -run=pythonscript -script=<this file>
"""
import collections
import os

import unreal

registry = unreal.AssetRegistryHelpers.get_asset_registry()
registry.search_all_assets(True)
flt = unreal.ARFilter(class_paths=[unreal.TopLevelAssetPath("/Script/Engine", "Texture2D")],
                      package_paths=["/Game"], recursive_paths=True)

rows = collections.Counter()
for data in registry.get_assets(flt):
    dims = str(data.get_tag_value("Dimensions") or "0x0")
    try:
        side = max(int(part) for part in dims.split("x"))
    except ValueError:
        side = 0
    bucket = "8K+" if side >= 8192 else "4K" if side >= 4096 else "2K" if side >= 2048 else "<=1K"
    virtual = str(data.get_tag_value("VirtualTextureStreaming") or "False")
    group = str(data.get_tag_value("LODGroup") or "?")
    max_size = str(data.get_tag_value("MaxTextureSize") or "0")
    rows[(bucket, "VT" if virtual == "True" else "plain", group, max_size)] += 1

out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "texture_stats.txt")
with open(out, "w") as handle:
    for key, count in sorted(rows.items(), key=lambda item: -item[1]):
        handle.write("%5d  %s\n" % (count, "  ".join(key)))
unreal.log("texture stats written")
