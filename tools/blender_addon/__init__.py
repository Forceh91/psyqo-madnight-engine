bl_info = {
    "name": "Madnight Engine",
    "author": "Madnight & Rix",
    "version": (1, 0, 0),
    "blender": (4, 0, 0),
    "location": "3D View > Sidebar > Madnight",
    "description": "Exports levels, meshes, collision and animations to the files the Madnight engine loads",
    "category": "Import-Export",
}

# The Madnight tab. The work is done by the scripts it is packed with, see make_blender_addon.py

import contextlib
import io
import json
import os
import re
import tempfile
from pathlib import Path

import bpy
from bpy.props import BoolProperty, EnumProperty, PointerProperty, StringProperty

from . import blender_animbin as animbin
from . import blender_colbin as colbin
from . import blender_obj_skeleton_exporter as exporter
from . import blender_split_mesh as splitter
from . import levelbin_converter as levelbin

MODULES = (exporter, splitter, colbin, animbin)

COLLISION_OPTIONS = ("cell_size", "floor_threshold", "merge_walls", "merge_tolerance", "fill_ratio", "min_wall_height")


def archive_name(text, fallback):
    return re.sub(r"[^A-Za-z0-9]+", "_", text).strip("_").upper() or fallback


class MadnightSceneSettings(bpy.types.PropertyGroup):
    assets: StringProperty(
        name="Assets",
        description="Your game's assets folder. Everything is written into it, and the TIMs are looked for in it",
        subtype="DIR_PATH",
    )
    level_name: StringProperty(
        name="Name",
        description="STORE is written to LEVELS/STORE.LVL. Empty takes the name of the .blend file",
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
    mesh_at_origin: BoolProperty(
        name="Around Its Origin",
        description="Export a mesh around its own origin and not where it stands in the scene. For things your "
                    "game places itself, such as a character",
    )
    collision_source: EnumProperty(
        name="From",
        description="What the collision is made from",
        items=colbin.SOURCE_ITEMS,
        default="SCENE",
    )
    animation_mode: EnumProperty(
        name="Actions",
        description="Which animations go in the file",
        items=(("ACTIVE", "Active", "The action the armature has now, over the length of the action"),
               ("ALL", "All", "Every action in the .blend, up to 30 frames of each")),
        default="ACTIVE",
    )
    lines: StringProperty(options={"HIDDEN"})
    summary: StringProperty(options={"HIDDEN"})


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
        except (ToolError, levelbin.LevelError, RuntimeError, OSError, SystemExit) as e:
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
        self.report({"INFO"}, summary)
        return {"FINISHED"}


class MADNIGHT_OT_export_level(MadnightExport, bpy.types.Operator):
    """Write the level and every mesh in it to the assets folder"""
    bl_idname = "madnight.export_level"
    bl_label = "Export Level"

    def export(self, context, assets):
        settings = context.scene.madnight
        objs = (context.selected_objects if settings.level_selected
                else [o for o in context.view_layer.objects if o.visible_get()])
        name = level_name(context)
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / "level.json"
            level = exporter.LevelExporter(context, str(source), "MODELS/", "TEXTURES/", True, 1.0, "Z", "-Y")
            entries = level.export(objs)
            if not entries:
                raise ToolError("There is nothing to export, is everything hidden?")
            lines = levelbin.convert_level(source, "LEVELS/%s.LVL" % name, assets, settings.level_meshes)
        settings.lines = "\n".join(lines)
        return "LEVELS/%s.LVL: %d objects, %d meshes" % (name, len(entries), len(level.meshes))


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
    bl_label = "Export Collision"

    def export(self, context, assets):
        settings = context.scene.madnight
        name = "COLBIN/%s.CB" % level_name(context)
        (assets / "COLBIN").mkdir(parents=True, exist_ok=True)
        message = colbin.do_export(context, str(assets / name), settings.floor_threshold, "Z", "-Y", 128.0,
                                   settings.cell_size, settings.collision_source, settings.merge_walls,
                                   settings.fill_ratio, settings.merge_tolerance, settings.min_wall_height)
        if message.startswith("ERROR"):
            raise ToolError(message.removeprefix("ERROR").lstrip(": "))
        print(message)
        settings.lines = "colbin " + name
        return "%s written" % name


class MADNIGHT_OT_export_animation(MadnightExport, bpy.types.Operator):
    """Write the armature's animations to the assets folder"""
    bl_idname = "madnight.export_animation"
    bl_label = "Export Animations"

    @classmethod
    def ready(cls, context):
        obj = context.object
        if not obj or obj.type != "ARMATURE":
            cls.poll_message_set("Select an armature")
            return False
        return True

    def export(self, context, assets):
        settings = context.scene.madnight
        arm = context.object
        action = arm.animation_data.action if arm.animation_data else None
        if settings.animation_mode == "ACTIVE" and not action:
            raise ToolError("%s has no active action" % arm.name)
        start, end = (int(f) for f in action.frame_range) if action else (1, 30)
        name = "ANIMS/%s.AB" % archive_name(arm.name, "ANIM")
        (assets / "ANIMS").mkdir(parents=True, exist_ok=True)
        animbin.export_animbin(context, str(assets / name), start, end, settings.animation_mode, [])
        settings.lines = "animation " + name
        return "%s written" % name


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
        if self.kind == "TOC":
            folder = assets_folder(context).name if assets_folder(context) else "assets"
            names = [line.split()[1] for line in lines]
            text = ",\n".join('{ "path": %s, "name": %s }' % (json.dumps(folder + "/" + n), json.dumps(n)) for n in names)
        else:
            text = "\n".join(lines)
        context.window_manager.clipboard = text + "\n"
        self.report({"INFO"}, "Copied %d lines" % len(lines))
        return {"FINISHED"}


class MadnightTab:
    bl_space_type = "VIEW_3D"
    bl_region_type = "UI"
    bl_category = "Madnight"


class MADNIGHT_PT_project(MadnightTab, bpy.types.Panel):
    bl_label = "Project"

    def draw(self, context):
        settings = context.scene.madnight
        layout = self.layout
        layout.prop(settings, "assets", text="")
        folder = assets_folder(context)
        if not folder:
            layout.label(text="Pick your assets folder", icon="INFO")
        elif not folder.is_dir():
            layout.label(text="That folder doesn't exist", icon="ERROR")


class MADNIGHT_PT_object(MadnightTab, bpy.types.Panel):
    bl_label = "Object"

    @classmethod
    def poll(cls, context):
        return context.object and context.object.type in {"MESH", "EMPTY"}

    def draw(self, context):
        obj = context.object
        layout = self.layout
        row = layout.row()
        row.label(text=obj.name, icon="OUTLINER_OB_" + obj.type)
        row.prop(obj.madnight, "export", text="In Level")
        exporter.draw_object_settings(layout.column(), obj)
        if obj.type != "MESH":
            return

        materials = list(dict.fromkeys(s.material for s in obj.material_slots if s.material))
        folder = assets_folder(context)
        for material in materials:
            box = layout.box()
            box.label(text=material.name, icon="MATERIAL")
            box.prop(material, "madnight_texture", text="Texture")
            used = exporter.material_texture(material, "TEXTURES/")
            if not used:
                box.label(text="No texture", icon="INFO")
            elif folder and (folder / used[0]).is_file():
                box.label(text=used[0], icon="CHECKMARK")
            else:
                box.label(text=used[0], icon="ERROR")
                box.label(text="Not in your assets folder yet", icon="BLANK1")
        if len(materials) > 1:
            layout.label(text="An object takes one texture, split it", icon="ERROR")


class MADNIGHT_PT_split(MadnightTab, bpy.types.Panel):
    bl_label = "Split"

    def draw(self, context):
        count = len(splitter.meshes_in_scope(context))
        what = "selected" if any(o.type == "MESH" for o in context.selected_objects) else "in the scene"
        self.layout.label(text="%d mesh%s %s" % (count, "" if count == 1 else "es", what))
        self.layout.operator(splitter.OBJECT_OT_madnight_split_mesh.bl_idname, text="Split into Chunks...", icon="MOD_EXPLODE")


class MADNIGHT_PT_level(MadnightTab, bpy.types.Panel):
    bl_label = "Level"

    def draw(self, context):
        settings = context.scene.madnight
        layout = self.layout
        layout.use_property_split = True
        row = layout.row()
        row.prop(settings, "level_name", placeholder=level_name(context))
        column = layout.column(align=True)
        column.prop(settings, "level_selected")
        column.prop(settings, "level_meshes")
        row = layout.row()
        row.scale_y = 1.4
        row.operator(MADNIGHT_OT_export_level.bl_idname, icon="EXPORT")


class MADNIGHT_PT_meshes(MadnightTab, bpy.types.Panel):
    bl_label = "Meshes"
    bl_options = {"DEFAULT_CLOSED"}

    def draw(self, context):
        self.layout.prop(context.scene.madnight, "mesh_at_origin")
        self.layout.operator(MADNIGHT_OT_export_meshes.bl_idname, icon="MESH_DATA")


class MADNIGHT_PT_collision(MadnightTab, bpy.types.Panel):
    bl_label = "Collision"
    bl_options = {"DEFAULT_CLOSED"}

    def draw(self, context):
        layout = self.layout
        layout.use_property_split = True
        layout.prop(context.scene.madnight, "collision_source")
        layout.operator(MADNIGHT_OT_export_collision.bl_idname, icon="MOD_PHYSICS")


class MADNIGHT_PT_collision_options(MadnightTab, bpy.types.Panel):
    bl_label = "Options"
    bl_parent_id = "MADNIGHT_PT_collision"
    bl_options = {"DEFAULT_CLOSED"}

    def draw(self, context):
        self.layout.use_property_split = True
        for option in COLLISION_OPTIONS:
            self.layout.prop(context.scene.madnight, option)


class MADNIGHT_PT_animation(MadnightTab, bpy.types.Panel):
    bl_label = "Animation"
    bl_options = {"DEFAULT_CLOSED"}

    def draw(self, context):
        layout = self.layout
        layout.row().prop(context.scene.madnight, "animation_mode", expand=True)
        layout.operator(MADNIGHT_OT_export_animation.bl_idname, icon="ARMATURE_DATA")


class MADNIGHT_PT_last_export(MadnightTab, bpy.types.Panel):
    bl_label = "Last Export"

    @classmethod
    def poll(cls, context):
        return bool(context.scene.madnight.lines)

    def draw(self, context):
        layout = self.layout
        for part in context.scene.madnight.summary.split(". "):
            layout.label(text=part)
        layout.label(text="Copy the lines for:")
        row = layout.row(align=True)
        row.operator(MADNIGHT_OT_copy_lines.bl_idname, text="Scene File", icon="COPYDOWN").kind = "SCENE"
        row.operator(MADNIGHT_OT_copy_lines.bl_idname, text="toc.json", icon="COPYDOWN").kind = "TOC"


CLASSES = (
    MadnightSceneSettings,
    MADNIGHT_OT_export_level,
    MADNIGHT_OT_export_meshes,
    MADNIGHT_OT_export_collision,
    MADNIGHT_OT_export_animation,
    MADNIGHT_OT_copy_lines,
    MADNIGHT_PT_project,
    MADNIGHT_PT_object,
    MADNIGHT_PT_split,
    MADNIGHT_PT_level,
    MADNIGHT_PT_meshes,
    MADNIGHT_PT_collision,
    MADNIGHT_PT_collision_options,
    MADNIGHT_PT_animation,
    MADNIGHT_PT_last_export,
)


def register():
    for module in MODULES:
        module.register()
    for cls in CLASSES:
        bpy.utils.register_class(cls)
    bpy.types.Scene.madnight = PointerProperty(type=MadnightSceneSettings)


def unregister():
    del bpy.types.Scene.madnight
    for cls in reversed(CLASSES):
        bpy.utils.unregister_class(cls)
    for module in reversed(MODULES):
        module.unregister()
