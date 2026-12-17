"""Export the editable Santa DJ Blender scene to a runtime GLB.

Run this manual command from the repository root after editing the .blend:

  blender --background \
    vis/plugins/christmas_santa_dj/blender/christmas_santa_dj.blend \
    --python vis/plugins/christmas_santa_dj/blender/export_christmas_santa_dj.py -- \
    vis/plugins/christmas_santa_dj/assets/christmas_santa_dj.glb
"""
from pathlib import Path
import sys

import bpy


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if len(args) != 1:
        raise SystemExit("usage: blender --background <blend> --python "
                         "export_christmas_santa_dj.py -- <output.glb>")
    output = Path(args[0])
    output.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.export_scene.gltf(
        filepath=str(output),
        export_format="GLB",
        export_apply=True,
        export_yup=True,
        export_materials="EXPORT",
        export_texcoords=False,
        export_cameras=False,
        export_lights=False,
        export_animations=False,
        export_skins=False,
        export_morph=False,
        export_extras=False,
        use_selection=False,
    )
    print(f"exported {output}")


if __name__ == "__main__":
    main()
