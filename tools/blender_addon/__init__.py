bl_info = {
    "name": "Madnight Engine",
    "author": "Madnight & Rix",
    "version": (1, 0, 0),
    "blender": (4, 2, 0),
    "location": "3D View > Sidebar > Madnight",
    "description": "Exports levels, meshes, collision and animations to the files the Madnight engine loads",
    "category": "Import-Export",
}

# The Madnight tab. The work is done by the scripts it is packed with, see make_blender_addon.py

import contextlib
import importlib
import io
import json
import os
import re
import tempfile
import textwrap
import time
from functools import lru_cache
from pathlib import Path

import bpy
from bpy.props import BoolProperty, EnumProperty, FloatProperty, IntProperty, PointerProperty, StringProperty

from . import blender_animbin as animbin
from . import blender_colbin as colbin
from . import blender_obj_skeleton_exporter as exporter
from . import blender_split_mesh as splitter
from . import levelbin_converter as levelbin
from . import scenebin_converter as scenebin

MODULES = (exporter, splitter, colbin, animbin)

# Python keeps the old scripts when a newer version of the add-on is installed over this one
for module in (*MODULES, levelbin, scenebin):
    importlib.reload(module)

COLLISION_OPTIONS = ("cell_size", "floor_threshold", "merge_walls", "merge_tolerance", "fill_ratio", "min_wall_height")

# (what it is, x, y, width, height) of what the engine itself has in VRAM
ENGINE_VRAM = (("the screen", 0, 0, 320, 240), ("the screen", 0, 256, 320, 240), ("the system font", 960, 256, 64, 48))


def archive_name(text, fallback):
    return re.sub(r"[^A-Za-z0-9]+", "_", text).strip("_").upper() or fallback


# keep in sync with src/animation/animation.hh and MAX_BONES in src/mesh/skeleton/skeleton.hh
MAX_ANIMATIONS = 32
MAX_KEYS = 120
KEY_BYTES = 12  # in the engine's memory
MAX_BONES = 15
MAX_NAME_LENGTH = 31  # of an animation and of an object


def listed_objects(context):
    # what can go in the level, with the ones that are turned off
    objs = [o for o in context.view_layer.objects if o.visible_get()]
    return exporter.level_objects(context, objs, True)


def active_object_index(self):
    obj = bpy.context.view_layer.objects.active
    return bpy.data.objects.find(obj.name) if obj else -1


def pick_object(self, index):
    context = bpy.context
    obj = bpy.data.objects[index]
    if context.mode != "OBJECT" or obj.name not in context.view_layer.objects:
        return
    for other in context.selected_objects:
        other.select_set(False)
    obj.select_set(True)
    context.view_layer.objects.active = obj
    context.scene.madnight.objects_seen = True


class MadnightSceneSettings(bpy.types.PropertyGroup):
    assets: StringProperty(
        name="Assets",
        description="Your game's assets folder. Everything is written into it, and the TIMs are looked for in it",
        subtype="DIR_PATH",
    )
    toc: StringProperty(
        name="toc.json",
        description="Optional. The list of files that go on your disc. Files you export are added to it when they "
                    "aren't in there yet, and nothing else in it changes",
        subtype="FILE_PATH",
    )
    level_name: StringProperty(
        name="Name",
        description="STORE makes a scene file called STORE.SCN, which loads everything in the level. Empty takes "
                    "the name of the .blend file",
    )
    level_selected: BoolProperty(
        name="Selected Only",
        description="Leave everything that isn't selected out of the level. Otherwise it is every visible object",
    )
    level_meshes: BoolProperty(
        name="Export Meshes",
        description="Turn this off for a faster export when objects moved but no mesh changed",
        default=True,
    )
    split_size: FloatProperty(
        name="Chunk Size",
        description="Width of each square chunk in Blender units. 0 picks one from the size of the meshes",
        default=0.0, min=0.0,
    )
    split_facing: BoolProperty(
        name="By Facing",
        description="Split each chunk into its floor, its ceiling and its walls, so each piece is lit from its own side",
        default=True,
    )
    object_index: IntProperty(get=active_object_index, set=pick_object, options={"HIDDEN"})
    objects_seen: BoolProperty(options={"HIDDEN"})
    level_animations: BoolProperty(
        name="Make Animations",
        description="Export the animations with the level. With this off, the animation file that is already "
                    "there is used",
        default=True,
    )
    level_collision: BoolProperty(
        name="Make Collision",
        description="Make the collision again on every export, so it always fits the level. With this off, the "
                    "collision file that is already there is used",
        default=True,
    )
    mesh_at_origin: BoolProperty(
        name="Around Its Origin",
        description="Export a mesh around its own origin and not where it stands in the scene. For things your "
                    "game places itself, such as a character",
    )
    collision_source: EnumProperty(
        name="From",
        description="What the collision is made from",
        items=(("AUTO", "Automatic", "The COL collection when there is one, or else the scene"), *colbin.SOURCE_ITEMS),
        default="AUTO",
    )
    lines: StringProperty(options={"HIDDEN"})
    level_lines: StringProperty(options={"HIDDEN"})
    summary: StringProperty(options={"HIDDEN"})
    warnings: StringProperty(options={"HIDDEN"})


for option in COLLISION_OPTIONS:
    MadnightSceneSettings.__annotations__[option] = colbin.ExportCollBin.__annotations__[option]


def assets_folder(context):
    path = context.scene.madnight.assets
    return Path(bpy.path.abspath(path)) if path else None


def level_name(context):
    settings = context.scene.madnight
    return archive_name(re.sub(r"\.lvl$", "", settings.level_name.strip(), flags=re.IGNORECASE)
                        or Path(bpy.data.filepath).stem, "LEVEL")


class ToolError(Exception):
    pass


def level_meshes(context):
    # every visible mesh that goes in the level, and what texture its materials use
    objs = [o for o in context.view_layer.objects if o.type == "MESH" and o.visible_get()]
    return {o: {s.material: exporter.material_texture(s.material, "TEXTURES/") for s in o.material_slots if s.material}
            for o in exporter.level_objects(context, objs)}


@lru_cache(maxsize=256)
def read_tim(path, modified):
    # what a TIM takes up in VRAM: [(x, y, width, height, contents)]. The contents are only there for
    # colours, because textures with the same ones can share them
    mode, clut, image = levelbin.tim_rects(path)
    rects = [(*image, None)]
    if clut:
        rects.append((*clut, path.read_bytes()[20:20 + clut[2] * clut[3] * 2]))
    return rects


def texture_problems(folder, names):
    # texture -> what is wrong with it
    problems, placed = {}, []
    for name in sorted(names):
        path = folder / name
        if not path.is_file():
            problems[name] = "%s isn't in your assets folder yet" % name
            if name.lower().startswith(folder.name.lower() + "/"):
                problems[name] = "%s: leave out the %s/ at the start" % (name, folder.name)
            continue
        if " " in name:
            problems[name] = "%s has a space in its name" % name
            continue
        try:
            rects = read_tim(path, path.stat().st_mtime_ns)
        except (levelbin.LevelError, OSError):
            problems[name] = "%s isn't a TIM" % name
            continue
        for x, y, width, height, contents in rects:
            what = "colours" if contents is not None else "image"
            if x + width > scenebin.VRAM_WIDTH or y + height > scenebin.VRAM_HEIGHT:
                problems.setdefault(name, "%s: its %s don't fit in VRAM at %d, %d" % (name, what, x, y)
                                    if what == "colours" else "%s doesn't fit in VRAM at %d, %d" % (name, x, y))
            for other, ox, oy, owidth, oheight, ocontents in [(*e, None) for e in ENGINE_VRAM] + placed:
                if x < ox + owidth and ox < x + width and y < oy + oheight and oy < y + height:
                    if contents is not None and (x, y, width, height, contents) == (ox, oy, owidth, oheight, ocontents):
                        continue
                    problems.setdefault(name, "%s is in the same place in VRAM as %s (its %s, at %d, %d)"
                                        % (name, other, what, x, y))
        placed += [(name, *rect) for rect in rects]
    return problems


def write_scene(assets, name, lines):
    # the scene file that loads a level and everything it uses
    with tempfile.TemporaryDirectory() as folder:
        source = Path(folder) / "scene.txt"
        source.write_text("\n".join(lines) + "\n", encoding="utf-8")
        (assets / (name + ".SCN")).write_bytes(scenebin.pack_binary(scenebin.parse_source(source)))


def add_to_toc(toc, assets, names):
    # adds the files that aren't in the list yet, as text, so the rest of it keeps its looks
    try:
        text = toc.read_bytes().decode("utf-8")
        files = json.loads(text)["files"]
        known = {entry.get("name", entry.get("path")) for entry in files}
        for match in re.finditer(r'"files"\s*:\s*(?=\[)', text):
            found, end = json.JSONDecoder().raw_decode(text, match.end())
            if found == files:
                break
        else:
            raise ValueError("it has no list of files")
    except (KeyError, TypeError, AttributeError):
        raise ValueError("it has no list of files")
    names = [n for n in names if n not in known and (assets / n).is_file()]
    if not names:
        return 0

    inside = text[match.end() + 1:end - 1]
    newline = "\r\n" if "\r\n" in text else "\n"
    key = text[text.rfind("\n", 0, match.start()) + 1:match.start()]
    key = key if key.isspace() else ""
    indent = re.search(r"\n([ \t]*)\{", inside)
    indent = indent[1] if indent else key + "    "
    entries = []
    for name in names:
        try:
            path = os.path.relpath(assets / name, toc.parent)
        except ValueError:  # another drive on Windows
            path = str(assets / name)
        entries.append('%s{ "path": %s, "name": %s }' % (indent, json.dumps(path.replace(os.sep, "/")), json.dumps(name)))
    inside = inside.rstrip() + ("," if files else "") + newline + ("," + newline).join(entries) + newline + key
    toc.write_bytes((text[:match.end() + 1] + inside + text[end - 1:]).encode("utf-8"))
    return len(names)


class MadnightExport:
    # what the export buttons have in common: they need the assets folder, and what a script prints
    # goes to the system console with its warnings shown in Blender as well
    bl_options = {"REGISTER"}

    @classmethod
    def poll(cls, context):
        folder = assets_folder(context)
        if not folder or not folder.is_dir():
            cls.poll_message_set("Pick your assets folder at the top of the tab first")
            return False
        return cls.ready(context)

    @classmethod
    def ready(cls, context):
        return True

    def execute(self, context):
        if context.mode != "OBJECT":
            bpy.ops.object.mode_set(mode="OBJECT")
        output = io.StringIO()
        error = None
        try:
            with contextlib.redirect_stdout(output):
                summary = self.export(context, assets_folder(context))
                summary += self.update_toc(context)
        except (ToolError, levelbin.LevelError, scenebin.SourceError, RuntimeError, OSError, SystemExit) as e:
            error = str(e)
        text = output.getvalue()
        print(text)
        if error:
            self.report({"ERROR"}, error)
            return {"CANCELLED"}

        warnings = list(dict.fromkeys(re.findall(r"^warning: (.*)", text, re.MULTILINE | re.IGNORECASE)))
        faces = [w for w in warnings if w.startswith("line ")]
        for warning in warnings:
            if warning not in faces:
                self.report({"WARNING"}, warning)
        if faces:
            summary += ". %d faces fixed up, see the console" % len(faces)
        context.scene.madnight.summary = summary
        context.scene.madnight.warnings = "\n".join(w for w in warnings if w not in faces)
        self.report({"INFO"}, summary)
        return {"FINISHED"}

    def update_toc(self, context):
        settings = context.scene.madnight
        if not settings.toc:
            return ""
        toc = Path(bpy.path.abspath(settings.toc))
        try:
            added = add_to_toc(toc, assets_folder(context), [line.split()[1] for line in settings.lines.split("\n")])
        except (OSError, ValueError) as e:
            print("Warning: nothing was added to %s: %s" % (toc.name, e))
            return ""
        return ". %d added to %s" % (added, toc.name) if added else ""


class MADNIGHT_OT_export_level(MadnightExport, bpy.types.Operator):
    """Write the level, its meshes, its collision and the scene file that loads them all to the assets folder"""
    bl_idname = "madnight.export_level"
    bl_label = "Export Level"

    def export(self, context, assets):
        settings = context.scene.madnight
        objs = (context.selected_objects if settings.level_selected
                else [o for o in context.view_layer.objects if o.visible_get()])
        name = level_name(context)
        clips = ticked_clips(context)
        if settings.level_animations:
            check_clips(clips)
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / "level.json"
            level = exporter.LevelExporter(context, str(source), "MODELS/", "TEXTURES/", True, 1.0, "Z", "-Y")
            entries = level.export(objs)
            if not entries:
                raise ToolError("There is nothing to export, is everything hidden?")
            lines = levelbin.convert_level(source, "LEVELS/%s.LVL" % name, assets, settings.level_meshes)
        for problem in texture_problems(assets, level.textures).values():
            print("Warning: " + problem)
        if settings.level_collision:
            write_collision(context, assets)
        if settings.level_animations and clips:
            write_animations(context, assets, clips)
        settings.level_lines = "\n".join(lines)
        write_level_scene(context, assets)
        settings.lines = "\n".join(["scene %s.SCN" % name] + level_scene_lines(context, assets))
        lamps = levelbin.count_type(entries, "point_light")
        return "%s.SCN: %d objects, %d meshes" % (name, len(entries) - lamps, len(level.meshes)) + (
            ", %d lamp%s" % (lamps, "s" * (lamps > 1)) if lamps else "")


def level_scene_lines(context, assets):
    # the collision and the animations can be made before the level or after it, or not at all
    settings = context.scene.madnight
    lines = settings.level_lines.split("\n")
    name = Path(lines[-1].split()[1]).stem
    extra = []
    if (assets / "COLBIN" / (name + ".CB")).is_file():
        extra.append("colbin COLBIN/%s.CB" % name)
    if (assets / "ANIMS" / (name + ".AB")).is_file() and (ticked_clips(context) or not settings.level_animations):
        extra.append("animation ANIMS/%s.AB" % name)
    return lines[:-1] + extra + lines[-1:]


def write_level_scene(context, assets):
    lines = level_scene_lines(context, assets)
    write_scene(assets, Path(lines[-1].split()[1]).stem, lines)


def action_bones(action):
    # the names of the bones an action moves
    curves = list(getattr(action, "fcurves", None) or ())
    for layer in getattr(action, "layers", ()):  # Blender 4.4 and later
        for strip in layer.strips:
            for channels in getattr(strip, "channelbags", ()):
                curves += channels.fcurves
    return {match[1] for match in (re.match(r'pose\.bones\["([^"]+)"\]', c.data_path) for c in curves) if match}


def armature_clips(context):
    # armature -> its actions. An action is only listed once, with the armature that has it now when more
    # than one has bones with these names
    arms = sorted((o for o in context.view_layer.objects if o.type == "ARMATURE" and o.visible_get()), key=lambda o: o.name)
    clips = {arm: [] for arm in arms}
    for action in bpy.data.actions if arms else ():
        bones = action_bones(action)
        fits = [arm for arm in arms if any(b in arm.pose.bones for b in bones)]
        uses = [arm for arm in fits if arm.animation_data and
                (arm.animation_data.action == action
                 or any(strip.action == action for track in arm.animation_data.nla_tracks for strip in track.strips))]
        if fits:
            clips[(uses or fits)[0]].append(action)
    return {arm: actions for arm, actions in clips.items() if actions}


def ticked_clips(context):
    return [(arm, action) for arm, actions in armature_clips(context).items() for action in actions
            if action.madnight_export]


def clip_frames(action):
    start, end = action.frame_range
    return int(start), max(int(end), int(start))


def deform_bones(arm):
    return sum(b.bone.use_deform for b in arm.pose.bones)


def clips_size(clips):
    # about how much of the engine's memory they take, in KB
    keys = sum(deform_bones(arm) * len(animbin.key_frames(*clip_frames(action), MAX_KEYS)) for arm, action in clips)
    return keys * KEY_BYTES / 1024


def clip_problems(clips):
    # the engine doesn't load any of a file that goes over one of these
    problems = []
    if len(clips) > MAX_ANIMATIONS:
        problems.append("%d animations are ticked, and a file can have %d" % (len(clips), MAX_ANIMATIONS))
    for _, action in clips:
        if len(action.name) > MAX_NAME_LENGTH or not action.name.isascii():
            problems.append("%s: the name of an animation is at most %d plain letters" % (action.name, MAX_NAME_LENGTH))
    return problems


def check_clips(clips):
    problems = clip_problems(clips)
    if problems:
        raise ToolError(problems[0])


def write_animations(context, assets, clips):
    # one file for all of them, because the next level's file replaces it. An object's own position and
    # rotation aren't in its mesh, so they can't be in its bones either
    name = "ANIMS/%s.AB" % level_name(context)
    (assets / "ANIMS").mkdir(parents=True, exist_ok=True)
    placements = {}
    for obj in level_meshes(context):
        arm = obj.find_armature()
        if arm and arm not in placements:
            placements[arm] = obj.matrix_world @ exporter.split_transform(obj)[2].to_4x4().inverted()
    animbin.write_animbin(context, str(assets / name),
                          [(arm, action, *clip_frames(action), placements.get(arm)) for arm, action in clips], MAX_KEYS)
    return name


def write_collision(context, assets):
    settings = context.scene.madnight
    name = "COLBIN/%s.CB" % level_name(context)
    (assets / "COLBIN").mkdir(parents=True, exist_ok=True)
    source = settings.collision_source
    if source == "AUTO":
        source = "COL" if colbin.find_collection(colbin.COLLECTION_NAME) else "SCENE"
    # what moves, and what isn't solid, would leave a wall behind in the scene
    placed = [o for o in level_meshes(context) if not o.find_armature() and o.madnight.box != "trigger"]
    ignore = [o for o in context.scene.objects if o.type == "MESH" and o not in placed
              and not o.name.lower().startswith("col_")]
    message = colbin.do_export(context, str(assets / name), settings.floor_threshold, "Z", "-Y", 128.0,
                               settings.cell_size, source, settings.merge_walls,
                               settings.fill_ratio, settings.merge_tolerance, settings.min_wall_height, ignore)
    if message.startswith("ERROR"):
        raise ToolError(message.removeprefix("ERROR").lstrip(": "))
    print(message)
    return name


class MADNIGHT_OT_export_meshes(MadnightExport, bpy.types.Operator):
    """Write each selected mesh to its own .MB in the assets folder"""
    bl_idname = "madnight.export_meshes"
    bl_label = "Export Selected Meshes"

    @classmethod
    def ready(cls, context):
        if not any(o.type == "MESH" for o in context.selected_objects):
            cls.poll_message_set("Select the meshes to export")
            return False
        return True

    def export(self, context, assets):
        settings = context.scene.madnight
        objs = sorted((o for o in context.selected_objects if o.type == "MESH"), key=lambda o: o.name)
        converter = levelbin.load_mesh_converter()
        names = {}
        for obj in objs:
            name = "MODELS/%s.MB" % archive_name(obj.name, "MESH")
            if name in names:
                raise ToolError("%s and %s would both be %s, rename one" % (names[name], obj.name, name))
            names[name] = obj.name

        (assets / "MODELS").mkdir(parents=True, exist_ok=True)
        lines, textures = [], []
        with tempfile.TemporaryDirectory() as folder:
            for obj, name in zip(objs, names):
                placement = None
                if settings.mesh_at_origin:
                    _, _, bake = exporter.split_transform(obj)
                    placement = obj.matrix_world @ bake.to_4x4().inverted()
                used = exporter.object_textures(obj, "TEXTURES/")
                size = 256
                for texture in list(used)[:1]:
                    size = levelbin.texture_size(texture, used[texture], assets)
                    if texture not in textures:
                        textures.append(texture)
                source = os.path.join(folder, "mesh.obj")
                exporter.export_obj_skel(context, source, True, True, 1.0, "Z", "-Y", objs=[obj], placement=placement)
                converter.convert(source, str(assets / name), size)
                lines.append("object " + name)
        settings.lines = "\n".join(lines + ["texture %s auto auto auto auto" % t for t in textures])
        return next(iter(names)) if len(names) == 1 else "%d meshes in MODELS/" % len(names)


class MADNIGHT_OT_export_collision(MadnightExport, bpy.types.Operator):
    """Write the collision to the assets folder, with the same name as the level"""
    bl_idname = "madnight.export_collision"
    bl_label = "Export Collision Only"

    def export(self, context, assets):
        settings = context.scene.madnight
        name = write_collision(context, assets)
        settings.lines = "colbin " + name
        if settings.level_lines and settings.level_lines.endswith("level LEVELS/%s.LVL" % level_name(context)):
            write_level_scene(context, assets)
        return "%s written" % name


class MADNIGHT_OT_export_animations(MadnightExport, bpy.types.Operator):
    """Write the ticked animations to the assets folder, with the same name as the level"""
    bl_idname = "madnight.export_animations"
    bl_label = "Export Animations Only"

    @classmethod
    def ready(cls, context):
        if not ticked_clips(context):
            cls.poll_message_set("There are no animations, or none are ticked")
            return False
        return True

    def export(self, context, assets):
        settings = context.scene.madnight
        clips = ticked_clips(context)
        check_clips(clips)
        name = write_animations(context, assets, clips)
        settings.lines = "animation " + name
        if settings.level_lines and settings.level_lines.endswith("level LEVELS/%s.LVL" % level_name(context)):
            write_level_scene(context, assets)
        return "%s written" % name


def split_meshes(context):
    # mesh -> the pieces it was split into
    found = {}
    for collection in bpy.data.collections:
        obj = bpy.data.objects.get(collection.name.removesuffix("_split")) if collection.name.endswith("_split") else None
        if obj and obj.type == "MESH" and collection.objects and obj.name in context.scene.objects:
            found[obj] = list(collection.objects)
    return found


def meshes_to_split(context):
    # mesh -> why it can't go in the level in one piece
    max_faces = splitter.engine_limits()[0] - 1
    found = {}
    for obj, used in level_meshes(context).items():
        if obj.find_armature():
            continue
        textures = len({texture[0] for texture in used.values() if texture})
        if len(obj.data.polygons) > max_faces:
            found[obj] = "has %d faces, a mesh can have %d" % (len(obj.data.polygons), max_faces)
        elif textures > 1:
            found[obj] = "has %d textures, an object can have one" % textures
    return found


def meshes_chosen(context):
    # what the split button splits: the selected meshes, or else the ones that need it
    if any(o.type == "MESH" for o in context.selected_objects):
        return [o for o in splitter.meshes_in_scope(context) if not o.find_armature()]
    return list(meshes_to_split(context))


class MADNIGHT_OT_split(bpy.types.Operator):
    """Cut the selected meshes into pieces, or with none selected the ones that have to be. The mesh itself is kept, hidden"""
    bl_idname = "madnight.split"
    bl_label = "Split"
    bl_options = {"REGISTER", "UNDO"}

    target: StringProperty(options={"HIDDEN", "SKIP_SAVE"})

    @classmethod
    def description(cls, context, properties):
        return "Split it again, with the settings below" if properties.target else cls.__doc__

    @classmethod
    def poll(cls, context):
        # the buttons on the meshes that were split use this too
        if context.mode != "OBJECT" or not (meshes_chosen(context) or split_meshes(context)):
            cls.poll_message_set("Select the meshes to split")
            return False
        return True

    def execute(self, context):
        settings = context.scene.madnight
        objs = [bpy.data.objects[self.target]] if self.target else meshes_chosen(context)
        if not objs:
            self.report({"WARNING"}, "Select the meshes to split")
            return {"CANCELLED"}
        lines = []
        made = splitter.split_objects(context, objs, settings.split_size, None, settings.split_facing, log=lines.append)
        print("\n".join(lines))
        for line in lines:
            kind, _, text = line.partition(": ")
            if kind in {"ERROR", "WARNING"}:
                self.report({kind}, text)
        self.report({"INFO"}, "%d pieces" % len(made))
        return {"FINISHED"}


class MADNIGHT_OT_unsplit(bpy.types.Operator):
    """Delete the pieces and show the mesh again"""
    bl_idname = "madnight.unsplit"
    bl_label = "Put Back Together"
    bl_options = {"REGISTER", "UNDO"}

    target: StringProperty(options={"HIDDEN", "SKIP_SAVE"})

    @classmethod
    def poll(cls, context):
        return context.mode == "OBJECT"

    def execute(self, context):
        obj = bpy.data.objects.get(self.target)
        pieces = split_meshes(context).get(obj)
        if not pieces:
            return {"CANCELLED"}
        for piece in pieces:
            mesh = piece.data
            bpy.data.objects.remove(piece)
            if mesh and mesh.users == 0:
                bpy.data.meshes.remove(mesh)
        bpy.data.collections.remove(bpy.data.collections[obj.name + "_split"])
        obj.hide_set(False)
        obj.hide_render = False
        return {"FINISHED"}


class MADNIGHT_OT_next_object(bpy.types.Operator):
    bl_idname = "madnight.next_object"
    bl_label = "Next Object"
    bl_options = {"REGISTER", "UNDO"}

    step: IntProperty(default=1, options={"HIDDEN"})

    @classmethod
    def description(cls, context, properties):
        return "Go to the %s object in the list and show it" % ("next" if properties.step > 0 else "previous")

    @classmethod
    def poll(cls, context):
        return context.mode == "OBJECT" and bool(listed_objects(context))

    def execute(self, context):
        objs = listed_objects(context)
        obj = context.view_layer.objects.active
        index = objs.index(obj) + self.step if obj in objs else 0
        obj = objs[index % len(objs)]
        context.scene.madnight.object_index = bpy.data.objects.find(obj.name)
        region = next((r for r in context.area.regions if r.type == "WINDOW"), None) if context.area else None
        if region:
            with context.temp_override(region=region):
                bpy.ops.view3d.view_selected()
        return {"FINISHED"}


class MADNIGHT_OT_copy_settings(bpy.types.Operator):
    """Give the other selected objects the same settings as this one"""
    bl_idname = "madnight.copy_settings"
    bl_label = "Copy to Selected"
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, context):
        source = context.object
        targets = [o for o in context.selected_objects if o != source and o in listed_objects(context)
                   and (o.type == "LIGHT") == (source.type == "LIGHT")]
        for name, value in splitter.object_settings(source).items():
            for obj in targets:
                if name not in {"lod1", "lod2"} or value != obj:
                    setattr(obj.madnight, name, value)
        self.report({"INFO"}, "Copied to %d objects" % len(targets))
        return {"FINISHED"}


class MADNIGHT_OT_copy_lines(bpy.types.Operator):
    """Copy the lines for the files of the last export"""
    bl_idname = "madnight.copy_lines"
    bl_label = "Copy Lines"

    kind: EnumProperty(items=(("SCENE", "Scene File", "Lines for the text file you make a scenebin from"),
                              ("TOC", "toc.json", "Entries for the files list in toc.json")))

    @classmethod
    def description(cls, context, properties):
        return "Copy the last export's " + ("lines for your scene file" if properties.kind == "SCENE"
                                            else "entries for the files list in your toc.json")

    @classmethod
    def poll(cls, context):
        return bool(context.scene.madnight.lines)

    def execute(self, context):
        lines = context.scene.madnight.lines.split("\n")
        if self.kind == "SCENE":
            lines = [line for line in lines if not line.startswith("scene ")]
        if self.kind == "TOC":
            folder = assets_folder(context).name if assets_folder(context) else "assets"
            names = [line.split()[1] for line in lines]
            text = ",\n".join('{ "path": %s, "name": %s }' % (json.dumps(folder + "/" + n), json.dumps(n)) for n in names)
        else:
            text = "\n".join(lines)
        context.window_manager.clipboard = text + "\n"
        self.report({"INFO"}, "Copied %d lines" % len(lines))
        return {"FINISHED"}


def note(context, layout, text, icon="BLANK1"):
    # a label that goes on over more lines when the tab is too narrow for it
    width = int(context.region.width / context.preferences.system.ui_scale / 7.4) - 7
    column = layout.column(align=True)
    column.scale_y = 0.85
    for n, line in enumerate(textwrap.wrap(text, max(width, 12))):
        column.label(text=line, icon="BLANK1" if n else icon)


class MadnightTab:
    bl_space_type = "VIEW_3D"
    bl_region_type = "UI"
    bl_category = "Madnight"


class MadnightStep(MadnightTab):
    # one of the numbered steps: a tick in front of its name once it's done, or a warning
    def draw_header(self, context):
        done = self.done(context)
        self.layout.label(text="", icon="RADIOBUT_OFF" if done is None else "CHECKMARK" if done else "ERROR")


class MADNIGHT_PT_assets(MadnightStep, bpy.types.Panel):
    bl_label = "1. Assets Folder"

    @staticmethod
    def done(context):
        folder = assets_folder(context)
        return folder.is_dir() if folder else None

    def draw(self, context):
        settings = context.scene.madnight
        layout = self.layout
        layout.prop(settings, "assets", text="")
        folder = assets_folder(context)
        if not folder:
            note(context, layout, "Pick your game's assets folder", "INFO")
        elif not folder.is_dir():
            note(context, layout, "That folder doesn't exist", "ERROR")
        layout.prop(settings, "toc", placeholder="Optional")
        if settings.toc and not Path(bpy.path.abspath(settings.toc)).is_file():
            note(context, layout, "That file doesn't exist", "ERROR")


class MADNIGHT_PT_textures(MadnightStep, bpy.types.Panel):
    bl_label = "2. Textures"

    @staticmethod
    def find(context):
        # material -> its texture, and what is wrong with the textures
        materials = {}
        for used in level_meshes(context).values():
            materials.update(used)
        folder = assets_folder(context)
        names = {texture[0] for texture in materials.values() if texture}
        return materials, texture_problems(folder, names) if folder and folder.is_dir() else None

    @classmethod
    def done(cls, context):
        materials, problems = cls.find(context)
        return None if problems is None or not materials else not problems

    def draw(self, context):
        layout = self.layout
        materials, problems = self.find(context)
        if not materials:
            note(context, layout, "Nothing in the scene has a material yet", "INFO")
            return
        column = layout.column(align=True)
        for material in sorted(materials, key=lambda m: m.name):
            texture = materials[material]
            split = column.split(factor=0.4, align=True)
            split.label(text=material.name)
            row = split.row(align=True)
            row.prop(material, "madnight_texture", text="",
                     placeholder=texture[0].removeprefix("TEXTURES/").removesuffix(".TIM") if texture else "No texture")
            row.label(text="", icon="BLANK1" if not texture or problems is None
                      else "ERROR" if texture[0] in problems else "CHECKMARK")
        for problem in (problems or {}).values():
            note(context, layout, problem, "ERROR")


class MADNIGHT_PT_split(MadnightStep, bpy.types.Panel):
    bl_label = "3. Split"

    @classmethod
    def done(cls, context):
        return not meshes_to_split(context) if level_meshes(context) else None

    def draw(self, context):
        settings = context.scene.madnight
        layout = self.layout
        needed = meshes_to_split(context)
        for obj, why in needed.items():
            note(context, layout, "%s %s" % (obj.name, why), "ERROR")
        done = split_meshes(context)
        if done:
            column = layout.box().column(align=True)
            for obj, pieces in done.items():
                row = column.row(align=True)
                row.label(text=obj.name, icon="MOD_EXPLODE")
                right = row.row(align=True)
                right.alignment = "RIGHT"
                right.label(text="%d pieces" % len(pieces))
                right.operator(MADNIGHT_OT_split.bl_idname, text="", icon="FILE_REFRESH").target = obj.name
                right.operator(MADNIGHT_OT_unsplit.bl_idname, text="", icon="LOOP_BACK").target = obj.name
        if not needed:
            note(context, layout, "Nothing else has to be split" if done else
                 "Nothing has to be split. A big mesh is lit better in pieces, select it to split it")

        options = layout.column()
        options.use_property_split = True
        options.use_property_decorate = False
        options.prop(settings, "split_size", text="Chunk Size" if settings.split_size else "Automatic Size")
        options.prop(settings, "split_facing")
        chosen = meshes_chosen(context)
        row = layout.row()
        row.enabled = bool(chosen)
        row.operator(MADNIGHT_OT_split.bl_idname, icon="MOD_EXPLODE",
                     text="Select a Mesh to Split" if not chosen else "Split " + chosen[0].name if len(chosen) == 1
                     else "Split %d Meshes" % len(chosen)).target = ""


class MADNIGHT_UL_objects(bpy.types.UIList):
    def draw_item(self, context, layout, data, item, icon, active_data, active_property, index):
        settings = item.madnight
        row = layout.row(align=True)
        row.prop(settings, "export", text="")
        name = row.row()
        name.active = settings.export
        name.label(text=item.name, icon="OUTLINER_OB_" + item.type)
        # what is set on it
        if settings.tag != "NONE":
            row.label(text="", icon="BOOKMARKS")
        if settings.box != "none":
            row.label(text="", icon="CUBE" if settings.box == "trigger" else "MESH_CUBE")
        if settings.quick_advanced_fog:
            row.label(text="", icon="VOLUME_DATA")
        if settings.lod1:
            row.label(text="", icon="MOD_DECIM")

    def filter_items(self, context, data, property):
        listed = set(listed_objects(context))
        search = self.filter_name.lower()
        return [self.bitflag_filter_item if o in listed and search in o.name.lower() else 0
                for o in getattr(data, property)], []


class MADNIGHT_PT_object(MadnightStep, bpy.types.Panel):
    bl_label = "4. Objects"

    @staticmethod
    def problems(context):
        problems = []
        for obj in listed_objects(context):
            if not obj.madnight.export:
                continue
            if len(obj.name) > MAX_NAME_LENGTH or not obj.name.isascii():
                problems.append("%s: the name of an object is at most %d plain letters" % (obj.name, MAX_NAME_LENGTH))
            arm = obj.find_armature()
            if arm and deform_bones(arm) > MAX_BONES:
                problems.append("%s has %d bones that deform, a mesh can have %d" % (obj.name, deform_bones(arm), MAX_BONES))
            if obj.type == "LIGHT" and not exporter.is_lamp(obj):
                problems.append("%s is a %s light, and only point lights go in a level. Change its type or untick it"
                                % (obj.name, obj.data.type.lower()))
        lamps = sum(exporter.is_lamp(o) and o.madnight.export for o in listed_objects(context))
        if lamps > levelbin.MAX_POINT_LIGHTS:
            problems.append("There are %d lamps, and the engine has room for %d" % (lamps, levelbin.MAX_POINT_LIGHTS))
        return problems

    @classmethod
    def done(cls, context):
        return False if cls.problems(context) else True if context.scene.madnight.objects_seen else None

    def draw(self, context):
        settings = context.scene.madnight
        layout = self.layout
        if not listed_objects(context):
            note(context, layout, "There are no objects in the scene yet", "INFO")
            return
        if not settings.objects_seen:
            note(context, layout, "Go through your objects and set what they're for. Most can stay as they are", "INFO")
        layout.template_list("MADNIGHT_UL_objects", "", bpy.data, "objects", settings, "object_index", rows=5)
        row = layout.row(align=True)
        row.operator(MADNIGHT_OT_next_object.bl_idname, text="Previous", icon="TRIA_LEFT").step = -1
        row.operator(MADNIGHT_OT_next_object.bl_idname, text="Next", icon="TRIA_RIGHT").step = 1
        for problem in self.problems(context):
            note(context, layout, problem, "ERROR")
        obj = context.object
        if obj and obj in listed_objects(context):
            box = layout.box()
            box.label(text=obj.name, icon="OUTLINER_OB_" + obj.type)
            box.use_property_decorate = False
            exporter.draw_object_settings(box.column(), obj)
            others = len(context.selected_objects) - obj.select_get()
            if others:
                box.operator(MADNIGHT_OT_copy_settings.bl_idname, text="Copy to %d Selected" % others, icon="COPYDOWN")


class MADNIGHT_PT_collision(MadnightStep, bpy.types.Panel):
    bl_label = "5. Collision"

    @staticmethod
    def done(context):
        folder = assets_folder(context)
        return True if folder and (folder / "COLBIN" / (level_name(context) + ".CB")).is_file() else None

    def draw(self, context):
        settings = context.scene.madnight
        layout = self.layout
        layout.use_property_split = True
        layout.use_property_decorate = False
        layout.prop(settings, "level_collision")
        if settings.level_collision:
            layout.prop(settings, "collision_source")
        elif self.done(context):
            note(context, layout, "COLBIN/%s.CB is used as it is" % level_name(context))
        else:
            note(context, layout, "The level won't have any collision", "INFO")


class MADNIGHT_PT_collision_options(MadnightTab, bpy.types.Panel):
    bl_label = "Options"
    bl_parent_id = "MADNIGHT_PT_collision"
    bl_options = {"DEFAULT_CLOSED"}

    def draw(self, context):
        self.layout.use_property_split = True
        self.layout.use_property_decorate = False
        for option in COLLISION_OPTIONS:
            self.layout.prop(context.scene.madnight, option)
        self.layout.operator(MADNIGHT_OT_export_collision.bl_idname, icon="MOD_PHYSICS")


class MADNIGHT_PT_animations(MadnightStep, bpy.types.Panel):
    bl_label = "6. Animations"

    @staticmethod
    def done(context):
        clips = ticked_clips(context)
        if not clips:
            return True
        folder = assets_folder(context)
        if clip_problems(clips):
            return False
        return True if folder and (folder / "ANIMS" / (level_name(context) + ".AB")).is_file() else None

    def draw(self, context):
        settings = context.scene.madnight
        layout = self.layout
        armatures = armature_clips(context)
        if not armatures:
            note(context, layout, "Nothing in the scene is animated")
            return
        layout.prop(settings, "level_animations")
        column = layout.column()
        column.active = settings.level_animations
        for arm, actions in armatures.items():
            box = column.box().column(align=True)
            box.label(text=arm.name, icon="ARMATURE_DATA")
            for action in actions:
                start, end = clip_frames(action)
                row = box.row()
                row.prop(action, "madnight_export", text=action.name)
                right = row.row()
                right.alignment = "RIGHT"
                right.label(text="%d frames" % (end - start + 1))
        clips = ticked_clips(context)
        for problem in clip_problems(clips):
            note(context, layout, problem, "ERROR")
        if clips:
            note(context, layout, "About %d KB of memory in the game" % max(1, round(clips_size(clips))))
        layout.operator(MADNIGHT_OT_export_animations.bl_idname, icon="ARMATURE_DATA")


class MADNIGHT_PT_export(MadnightStep, bpy.types.Panel):
    bl_label = "7. Export"

    @staticmethod
    def scene_file(context):
        folder = assets_folder(context)
        return folder / (level_name(context) + ".SCN") if folder else None

    @classmethod
    def done(cls, context):
        path = cls.scene_file(context)
        return True if path and path.is_file() else None

    def draw(self, context):
        settings = context.scene.madnight
        layout = self.layout
        layout.use_property_split = True
        layout.use_property_decorate = False
        layout.row().prop(settings, "level_name", placeholder=level_name(context))
        column = layout.column(align=True)
        column.prop(settings, "level_selected")
        column.prop(settings, "level_meshes")
        row = layout.row()
        row.scale_y = 1.6
        row.operator(MADNIGHT_OT_export_level.bl_idname, icon="EXPORT")
        if self.done(context):
            path = self.scene_file(context)
            note(context, layout, "Exported %s. Load %s in your game"
                 % (time.strftime("%d %b at %H:%M", time.localtime(path.stat().st_mtime)), path.name), "CHECKMARK")
        for warning in settings.warnings.split("\n") if settings.warnings else ():
            note(context, layout, warning, "ERROR")


class MADNIGHT_PT_meshes(MadnightTab, bpy.types.Panel):
    bl_label = "Single Meshes"
    bl_options = {"DEFAULT_CLOSED"}

    def draw(self, context):
        self.layout.prop(context.scene.madnight, "mesh_at_origin")
        self.layout.operator(MADNIGHT_OT_export_meshes.bl_idname, icon="MESH_DATA")


class MADNIGHT_PT_lines(MadnightTab, bpy.types.Panel):
    bl_label = "Scene File by Hand"
    bl_options = {"DEFAULT_CLOSED"}

    def draw(self, context):
        layout = self.layout
        if not context.scene.madnight.lines:
            note(context, layout, "Export something first", "INFO")
            return
        for part in context.scene.madnight.summary.split(". "):
            note(context, layout, part)
        layout.label(text="Copy the lines for:")
        row = layout.row(align=True)
        row.operator(MADNIGHT_OT_copy_lines.bl_idname, text="Scene File", icon="COPYDOWN").kind = "SCENE"
        row.operator(MADNIGHT_OT_copy_lines.bl_idname, text="toc.json", icon="COPYDOWN").kind = "TOC"


CLASSES = (
    MadnightSceneSettings,
    MADNIGHT_OT_export_level,
    MADNIGHT_OT_export_meshes,
    MADNIGHT_OT_export_collision,
    MADNIGHT_OT_export_animations,
    MADNIGHT_OT_split,
    MADNIGHT_OT_unsplit,
    MADNIGHT_OT_next_object,
    MADNIGHT_OT_copy_settings,
    MADNIGHT_UL_objects,
    MADNIGHT_OT_copy_lines,
    MADNIGHT_PT_assets,
    MADNIGHT_PT_textures,
    MADNIGHT_PT_split,
    MADNIGHT_PT_object,
    MADNIGHT_PT_collision,
    MADNIGHT_PT_collision_options,
    MADNIGHT_PT_animations,
    MADNIGHT_PT_export,
    MADNIGHT_PT_meshes,
    MADNIGHT_PT_lines,
)


def register():
    for module in MODULES:
        module.register()
    for cls in CLASSES:
        bpy.utils.register_class(cls)
    bpy.types.Scene.madnight = PointerProperty(type=MadnightSceneSettings)
    bpy.types.Action.madnight_export = BoolProperty(
        name="Export", description="Put this animation in the level's animation file", default=True)


def unregister():
    del bpy.types.Action.madnight_export
    del bpy.types.Scene.madnight
    for cls in reversed(CLASSES):
        bpy.utils.unregister_class(cls)
    for module in reversed(MODULES):
        module.unregister()
