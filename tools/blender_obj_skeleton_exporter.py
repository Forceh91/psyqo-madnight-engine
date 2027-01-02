bl_info = {
    "name": "Export OBJ+SKEL (.objskel)",
    "author": "Madnight & Rix",
    "version": (1, 3),
    "blender": (3, 0, 0),
    "location": "File > Export > OBJ+SKEL, File > Export > Madnight level",
    "description": "Exports mesh with skeleton & vertex-bone mapping, and levels as meshes plus a list of objects",
    "category": "Import-Export",
}

import json
import math
import os
import re
import zlib
import bpy
import gpu
import mathutils
from bpy_extras.io_utils import ExportHelper, axis_conversion
from gpu_extras.batch import batch_for_shader
from bpy.props import (StringProperty, BoolProperty, FloatProperty, EnumProperty, FloatVectorProperty, IntProperty,
                       PointerProperty)
from mathutils import Vector

def scale_bone_translation(bone, translation, global_matrix, arm_world):
    bone_head_ws = arm_world @ bone.head
    if bone.parent:
        parent_head_ws = arm_world @ bone.parent.head
        actual_offset = bone_head_ws - parent_head_ws
    else:
        actual_offset = bone_head_ws

    decomposed_length = translation.length
    if decomposed_length > 0.0001:
        actual_length = actual_offset.length
        return translation.normalized() * actual_length
    else:
        return actual_offset

def generate_aabb_for_verts(verts):
    import sys
    min_coords = [sys.maxsize, sys.maxsize, sys.maxsize]
    max_coords = [-sys.maxsize, -sys.maxsize, -sys.maxsize]
    for vert in verts:
        x, y, z = vert.co.x, vert.co.y, vert.co.z
        if x < min_coords[0]: min_coords[0] = x
        if y < min_coords[1]: min_coords[1] = y
        if z < min_coords[2]: min_coords[2] = z
        if x > max_coords[0]: max_coords[0] = x
        if y > max_coords[1]: max_coords[1] = y
        if z > max_coords[2]: max_coords[2] = z
    return min_coords, max_coords

def export_obj_skel(context, filepath, apply_modifiers=True, export_selected=True,
                    global_scale=1.0, forward_axis='Z', up_axis='-Y',
                    aabb_auto=True, aabb_min=(0.0, 0.0, 0.0), aabb_max=(0.0, 0.0, 0.0), objs=None, placement=None):
    # placement is a transform to leave out of the vertices, for an object that gets its position
    # and rotation from the engine. Without one they're exported where they are in the scene
    global_matrix = axis_conversion(from_forward='Y', from_up='Z',
                                    to_forward=forward_axis, to_up=up_axis).to_4x4()
    global_matrix @= mathutils.Matrix.Scale(global_scale, 4)

    if placement is not None:
        global_matrix = global_matrix @ placement.inverted()

    ONE_ENGINE_METRE = global_scale

    if objs is None:
        objs = [context.object]
        if export_selected:
            objs = context.selected_objects

    with open(filepath, "w", encoding="utf-8") as f:
        f.write("# Exported from Blender OBJ+SKEL exporter\n")

        # obj indices count every v, vt and vn written so far in the file, not per object
        vert_offset = uv_offset = normal_offset = 0

        for obj in objs:
            if obj.type != "MESH":
                continue

            if obj.users_collection[0].name == "col":
                continue

            arm = obj.find_armature()
            depsgraph = context.evaluated_depsgraph_get()
            mesh_eval = obj.evaluated_get(depsgraph).to_mesh() if apply_modifiers else obj.to_mesh()

            to_engine = global_matrix @ obj.matrix_world
            mesh_eval.transform(to_engine)
            if to_engine.determinant() < 0:
                # a mirrored object comes out of transform() inside out
                mesh_eval.flip_normals()

            f.write(f"o {obj.name}\n")

            # Vertices
            for v in mesh_eval.vertices:
                if mesh_eval.color_attributes:
                    if mesh_eval.color_attributes.active_color:
                        color = mesh_eval.color_attributes.active_color.data[v.index].color
                        r = int(color[0] * 128) if color[0] >= 0.1 else 128
                        g = int(color[1] * 128) if color[1] >= 0.1 else 128
                        b = int(color[2] * 128) if color[2] >= 0.1 else 128
                        f.write(f"v {v.co.x:.6f} {v.co.y:.6f} {v.co.z:.6f} {r} {g} {b}\n")
                    else:
                        f.write(f"v {v.co.x:.6f} {v.co.y:.6f} {v.co.z:.6f}\n")
                else:
                    f.write(f"v {v.co.x:.6f} {v.co.y:.6f} {v.co.z:.6f}\n")

            # UVs
            uv_layer = mesh_eval.uv_layers.active
            if uv_layer:
                uvs = [None] * len(mesh_eval.loops)
                for li, loop in enumerate(mesh_eval.loops):
                    uvs[li] = uv_layer.data[li].uv
                for uv in uvs:
                    f.write(f"vt {uv.x:.6f} {uv.y:.6f}\n")

            # Normals, one per corner: obj-to-meshbin.py takes a face's front from them, and
            # the engine lights with them
            if hasattr(mesh_eval, "corner_normals"):
                normals = [n.vector for n in mesh_eval.corner_normals]
            else:
                mesh_eval.calc_normals_split()
                normals = [loop.normal for loop in mesh_eval.loops]
            for n in normals:
                f.write(f"vn {n.x:.6f} {n.y:.6f} {n.z:.6f}\n")

            # Faces
            for poly in mesh_eval.polygons:
                f.write("f")
                for loop_index in poly.loop_indices:
                    vertex_index = mesh_eval.loops[loop_index].vertex_index + vert_offset
                    normal_index = loop_index + normal_offset
                    if uv_layer:
                        f.write(f" {vertex_index + 1}/{loop_index + uv_offset + 1}/{normal_index + 1}")
                    else:
                        f.write(f" {vertex_index + 1}//{normal_index + 1}")
                f.write("\n")

            # AABB collision box
            if aabb_auto:
                min_coords, max_coords = generate_aabb_for_verts(mesh_eval.vertices)
            else:
                # override — convert from Blender units to engine units
                min_coords = [aabb_min[0] * ONE_ENGINE_METRE,
                              aabb_min[1] * ONE_ENGINE_METRE,
                              aabb_min[2] * ONE_ENGINE_METRE]
                max_coords = [aabb_max[0] * ONE_ENGINE_METRE,
                              aabb_max[1] * ONE_ENGINE_METRE,
                              aabb_max[2] * ONE_ENGINE_METRE]

            f.write(f"aabb {min_coords[0]:.6f} {min_coords[1]:.6f} {min_coords[2]:.6f} "
                    f"{max_coords[0]:.6f} {max_coords[1]:.6f} {max_coords[2]:.6f}\n")

            # bounding sphere from actual verts
            verts_world = [mesh_eval.vertices[v.index].co for v in mesh_eval.vertices]
            centroid = sum((Vector(v) for v in verts_world), Vector()) / len(verts_world)
            radius = max((Vector(v) - centroid).length for v in verts_world)

            # convert to engine units
            centroid_engine = [centroid.x * ONE_ENGINE_METRE, centroid.y * ONE_ENGINE_METRE, centroid.z * ONE_ENGINE_METRE]
            radius_engine = radius * ONE_ENGINE_METRE

            f.write(f"bsphere {centroid_engine[0]:.6f} {centroid_engine[1]:.6f} {centroid_engine[2]:.6f} {radius_engine:.6f}\n")                    

            # Skeleton
            if arm:
                deform_bones = [b for b in arm.pose.bones if b.bone.use_deform]
                bone_index_map = {b.name: i for i, b in enumerate(deform_bones)}
                f.write(f"skel {len(deform_bones)}\n")

                arm_world = global_matrix @ arm.matrix_world
                for i, bone in enumerate(deform_bones):
                    parent_idx = bone_index_map[bone.parent.name] if bone.parent else -1

                    if bone.parent is None:
                        # bones are relative to the armature object, which can be turned itself
                        transform = arm_world @ bone.matrix
                    else:
                        transform = bone.parent.matrix.inverted_safe() @ bone.matrix

                    translation, rotation, scale = transform.decompose()
                    translation = scale_bone_translation(bone, translation, global_matrix, arm_world)

                    if global_scale > 0.0:
                        translation.x *= global_scale
                        translation.y *= global_scale
                        translation.z *= global_scale

                    rest_quat = rotation
                    f.write(
                        f"bone {i} {bone.name} {parent_idx} "
                        f"{translation.x:.6f} {translation.y:.6f} {translation.z:.6f} "
                        f"{rest_quat.w:.6f} {rest_quat.x:.6f} {rest_quat.y:.6f} {rest_quat.z:.6f}\n"
                    )

                for v in mesh_eval.vertices:
                    if v.groups:
                        g = max(v.groups, key=lambda gr: gr.weight)
                        vg_name = obj.vertex_groups[g.group].name
                        bone_idx = next((i for i, pb in enumerate(deform_bones) if pb.name == vg_name), -1)
                        f.write(f"vw {v.index + vert_offset + 1} {bone_idx}\n")
                    else:
                        f.write(f"vw {v.index + vert_offset + 1} -1\n")

            vert_offset += len(mesh_eval.vertices)
            if uv_layer:
                uv_offset += len(mesh_eval.loops)
            normal_offset += len(normals)
            obj.to_mesh_clear()

    print(f"Exported {filepath}")


class ExportObjSkel(bpy.types.Operator, ExportHelper):
    """Export OBJ+SKEL format"""
    bl_idname = "export_scene.obj_skel"
    bl_label = ".obj with skeleton"
    filename_ext = ".obj"
    filter_glob: StringProperty(default="*.obj", options={'HIDDEN'})

    apply_modifiers: BoolProperty(
        name="Apply Modifiers",
        default=True,
    )
    use_selection: BoolProperty(
        name="Selected Objects Only",
        default=True,
    )
    one_file_per_object: BoolProperty(
        name="One File per Object",
        description="Write each mesh to its own <object name>.obj next to the chosen file. "
                    "With nothing selected, exports every mesh in the active collection",
        default=False,
    )
    global_scale: FloatProperty(
        name="Scale",
        default=1.0,
    )
    forward_axis: EnumProperty(
        name="Forward",
        items=(('X', "X Forward", ""), ('Y', "Y Forward", ""), ('Z', "Z Forward", ""),
               ('-X', "-X Forward", ""), ('-Y', "-Y Forward", ""), ('-Z', "-Z Forward", "")),
        default='Z',
    )
    up_axis: EnumProperty(
        name="Up",
        items=(('X', "X Up", ""), ('Y', "Y Up", ""), ('Z', "Z Up", ""),
               ('-X', "-X Up", ""), ('-Y', "-Y Up", ""), ('-Z', "-Z Up", "")),
        default='-Y',
    )
    aabb_auto: BoolProperty(
        name="Auto Generate Collision Box",
        description="Automatically generate AABB from mesh vertices",
        default=True,
    )
    aabb_min: FloatVectorProperty(
        name="AABB Min",
        description="Minimum corner of collision box in Blender units",
        default=(-0.5, -0.5, -0.5),
        size=3,
    )
    aabb_max: FloatVectorProperty(
        name="AABB Max",
        description="Maximum corner of collision box in Blender units",
        default=(0.5, 0.5, 0.5),
        size=3,
    )

    def draw(self, context):
        layout = self.layout
        layout.prop(self, "apply_modifiers")
        layout.prop(self, "use_selection")
        layout.prop(self, "one_file_per_object")
        layout.prop(self, "global_scale")
        layout.prop(self, "forward_axis")
        layout.prop(self, "up_axis")
        layout.separator()
        layout.prop(self, "aabb_auto")
        if not self.aabb_auto:
            layout.prop(self, "aabb_min")
            layout.prop(self, "aabb_max")

    def execute(self, context):
        objs = objects_to_export(context, self.use_selection)
        if not objs:
            self.report({'WARNING'}, "No meshes to export")
            return {'CANCELLED'}

        if not self.one_file_per_object:
            export_obj_skel(
                context, self.filepath,
                self.apply_modifiers, self.use_selection,
                self.global_scale, self.forward_axis, self.up_axis,
                self.aabb_auto, self.aabb_min, self.aabb_max, objs,
            )
            return {'FINISHED'}
        folder = os.path.dirname(self.filepath)
        for obj in objs:
            export_obj_skel(
                context, os.path.join(folder, bpy.path.clean_name(obj.name) + ".obj"),
                self.apply_modifiers, True,
                self.global_scale, self.forward_axis, self.up_axis,
                self.aabb_auto, self.aabb_min, self.aabb_max, [obj],
            )
        self.report({'INFO'}, "Exported %d .obj files to %s" % (len(objs), folder))
        return {'FINISHED'}


def outliner_collections(context):
    # collections selected in an outliner. The exporter runs from the File menu, where
    # selected_ids is empty, so look it up in each outliner on screen
    found = []
    for window in context.window_manager.windows:
        for area in window.screen.areas:
            if area.type != 'OUTLINER':
                continue
            region = next((r for r in area.regions if r.type == 'WINDOW'), None)
            if region is None:
                continue
            with context.temp_override(window=window, area=area, region=region):
                for item in getattr(bpy.context, "selected_ids", None) or []:
                    if isinstance(item, bpy.types.Collection) and item not in found:
                        found.append(item)
    return found


def objects_to_export(context, use_selection):
    # the selected meshes; with none selected, every mesh in the collections selected in the
    # outliner, or else in the active collection, so the collections made by
    # blender_split_mesh.py export all of their pieces
    if not use_selection:
        objs = [context.object] if context.object else []
    elif context.selected_objects:
        objs = list(context.selected_objects)
    else:
        collections = outliner_collections(context) or [context.view_layer.active_layer_collection.collection]
        objs = []
        for collection in collections:
            objs += [o for o in collection.all_objects if o not in objs]
    return sorted((o for o in objs if o.type == "MESH"), key=lambda o: o.name)


# --- levels: the meshes, plus a list of what stands where ---

# keep in sync with GameObjectTag in src/core/object/gameobject_defs.hh
LEVEL_TAGS = ("NONE", "ENVIRONMENT", "INTERACTABLE", "PORTAL", "PORTAL_ENTRANCE", "PORTAL_EXIT")

MAX_LODS = 2  # MAX_LOD_COUNT in src/core/object/gameobject.hh

# points spread over a triangle, as how much of each corner they have
LOD_SAMPLES = [((i + 1 / 3) / 12, (j + 1 / 3) / 12, 1 - (i + j + 2 / 3) / 12) for i in range(12) for j in range(12 - i)]
LOD_FLAT_DESCRIPTION = ("Draw this LOD in one colour, without the texture. That's faster, and from far away you can "
                        "hardly tell. Ticking it picks the average colour of the texture")


def lod_colour(obj, lod):
    # the average of what the faces of the LOD show of the object's texture
    image = next((image for slot in obj.material_slots if slot.material
                  for image in [material_image(slot.material)] if image), None)
    uvs = lod.data.uv_layers.active
    if not image or not uvs or not all(image.size):
        return None
    width, height = image.size
    pixels, channels = image.pixels[:], image.channels
    total, colour = 0.0, [0.0, 0.0, 0.0]
    lod.data.calc_loop_triangles()
    for triangle in lod.data.loop_triangles:
        corners = [uvs.data[i].uv for i in triangle.loops]
        for weights in LOD_SAMPLES:
            u, v = (sum(w * corner[axis] for w, corner in zip(weights, corners)) for axis in (0, 1))
            start = (int(v % 1 * height) * width + int(u % 1 * width)) * channels
            for i in range(3):
                colour[i] += pixels[start + min(i, channels - 1)] * triangle.area
        total += triangle.area * len(LOD_SAMPLES)
    return [c / total for c in colour] if total else None


def lod_flat_changed(number):
    def update(self, context):
        lod = getattr(self, "lod%d" % number)
        if getattr(self, "lod%d_flat" % number) and lod:
            colour = lod_colour(self.id_data, lod)
            if colour:
                setattr(self, "lod%d_colour" % number, colour)
    return update


class MadnightObjectSettings(bpy.types.PropertyGroup):
    export: BoolProperty(
        name="Export",
        description="Put this object in the level. Turn it off for helpers and anything the game creates itself",
        default=True,
    )
    tag: EnumProperty(
        name="Tag",
        description="Game code can find objects by their tag, with GetGameObjectsWithTag",
        items=[(t, t.replace("_", " ").title(), "GameObjectTag::" + t, n) for n, t in enumerate(LEVEL_TAGS)]
        + [("NUMBER", "Number", "A tag of your own, as a number", 255)],
        default="NONE",
    )
    tag_number: IntProperty(name="Tag Number", description="The value of your own tag", min=0, max=255)
    box: EnumProperty(
        name="Box",
        description="The box this object collides with",
        items=(("none", "From Mesh", "A solid box around the mesh, or none for an empty"),
               ("trigger", "Trigger", "Nothing is blocked by it, the game checks when something is inside. "
                                      "Centred on the object's origin"),
               ("collision", "Collision", "A solid box of your own size")),
        default="none",
    )
    box_size: FloatVectorProperty(
        name="Box Size",
        description="Full size along the object's own axes, in Blender units. All 0 takes it from "
                    "the size of the mesh or the empty",
        size=3, min=0.0, default=(0.0, 0.0, 0.0),
    )
    quick_advanced_fog: BoolProperty(
        name="Quick Advanced Fog",
        description="With advanced fog on, covers the object with one see-through quad and doesn't draw it "
                    "twice. For detailed characters",
    )
    lod1: PointerProperty(
        name="LOD 1", type=bpy.types.Object, poll=lambda self, o: o.type == "MESH",
        description="A simpler mesh to draw when this object is far away. The object you pick is not placed "
                    "in the level itself",
    )
    lod1_distance: FloatProperty(
        name="From", description="How far from the camera LOD 1 takes over, in Blender units", min=0.0, default=5.0)
    lod1_flat: BoolProperty(
        name="One Colour", description=LOD_FLAT_DESCRIPTION, update=lod_flat_changed(1))
    lod1_colour: FloatVectorProperty(
        name="Colour", description="The colour of this LOD, before lights and fog", subtype="COLOR_GAMMA", size=3,
        min=0.0, max=1.0, default=(0.5, 0.5, 0.5))
    lod2: PointerProperty(
        name="LOD 2", type=bpy.types.Object, poll=lambda self, o: o.type == "MESH",
        description="An even simpler mesh for further away than LOD 1",
    )
    lod2_distance: FloatProperty(
        name="From", description="How far from the camera LOD 2 takes over, in Blender units", min=0.0, default=10.0)
    lod2_flat: BoolProperty(
        name="One Colour", description=LOD_FLAT_DESCRIPTION, update=lod_flat_changed(2))
    lod2_colour: FloatVectorProperty(
        name="Colour", description="The colour of this LOD, before lights and fog", subtype="COLOR_GAMMA", size=3,
        min=0.0, max=1.0, default=(0.5, 0.5, 0.5))
    light_radius: FloatProperty(
        name="Radius", description="How far the light reaches, in Blender units. It fades from full strength at the "
                                   "lamp to nothing here", min=0.25, max=256.0, default=4.0)
    light_advanced: BoolProperty(
        name="Advanced", description="Light every corner of a face on its own, for a pool of light on walls and floors. "
                                     "It takes memory for every face it reaches, and a lot of time in "
                                     "each frame where the lamp moves or changes", default=True)


def is_lamp(obj):
    # the engine only has point lights
    return obj.type == "LIGHT" and obj.data.type == "POINT"


def draw_lod_colour(layout, settings, number):
    layout.prop(settings, "lod%d_flat" % number)
    if getattr(settings, "lod%d_flat" % number):
        layout.prop(settings, "lod%d_colour" % number)


def draw_object_settings(layout, obj):
    layout.use_property_split = True
    settings = obj.madnight
    layout.active = settings.export
    if obj.type == "LIGHT" and not is_lamp(obj):
        layout.label(text="Only point lights go in a level", icon="INFO")
        return
    if obj.type == "LIGHT":
        layout.prop(obj.data, "color", text="Colour")
        layout.prop(settings, "light_radius")
        layout.prop(settings, "light_advanced")
        if settings.light_advanced:
            column = layout.column(align=True)
            column.scale_y = 0.85
            for n, line in enumerate(("Recommended for lamps that", "stay put. It's a lot slower if", "they move or flicker, and",
                                      "it takes more memory")):
                column.label(text=line, icon="BLANK1" if n else "ERROR")
        return
    layout.prop(settings, "tag")
    if settings.tag == "NUMBER":
        layout.prop(settings, "tag_number")
    layout.prop(settings, "box")
    if settings.box != "none":
        layout.prop(settings, "box_size")
    if obj.type == "MESH":
        layout.prop(settings, "quick_advanced_fog")
        layout.prop(settings, "lod1")
        if settings.lod1:
            layout.prop(settings, "lod1_distance")
            draw_lod_colour(layout, settings, 1)
            layout.prop(settings, "lod2")
            if settings.lod2:
                layout.prop(settings, "lod2_distance")
                draw_lod_colour(layout, settings, 2)


class MadnightMaterialPanel(bpy.types.Panel):
    bl_label = "Madnight"
    bl_idname = "MATERIAL_PT_madnight"
    bl_space_type = "PROPERTIES"
    bl_region_type = "WINDOW"
    bl_context = "material"

    @classmethod
    def poll(cls, context):
        return context.material

    def draw(self, context):
        self.layout.use_property_split = True
        self.layout.prop(context.material, "madnight_texture")


class MadnightObjectPanel(bpy.types.Panel):
    bl_label = "Madnight"
    bl_idname = "OBJECT_PT_madnight"
    bl_space_type = "PROPERTIES"
    bl_region_type = "WINDOW"
    bl_context = "object"

    @classmethod
    def poll(cls, context):
        return context.object and context.object.type in {"MESH", "EMPTY", "LIGHT"}

    def draw_header(self, context):
        self.layout.prop(context.object.madnight, "export", text="")

    def draw(self, context):
        draw_object_settings(self.layout, context.object)


def draw_light_reach():
    # circles around the selected lamps, as far as their light reaches
    if not bpy.context.space_data.overlay.show_overlays:
        return
    points = []
    for obj in bpy.context.selected_objects:
        if is_lamp(obj) and obj.madnight.export:
            centre, radius = obj.matrix_world.translation, obj.madnight.light_radius
            for axis in range(3):
                circle = [Vector((math.cos(a), math.sin(a), 0)) * radius for a in (n * math.pi / 32 for n in range(65))]
                circle = [centre + Vector(p[axis:] + p[:axis]) for p in circle]
                points += [p for line in zip(circle, circle[1:]) for p in line]
    if points:
        shader = gpu.shader.from_builtin("UNIFORM_COLOR")
        shader.uniform_float("color", (1.0, 0.8, 0.3, 1.0))
        batch_for_shader(shader, "LINES", {"pos": points}).draw(shader)


def split_transform(obj):
    # a game object has a position and a rotation but no scale, so what's left of the object's
    # transform once those two are taken out has to go in the mesh
    position, rotation, _ = obj.matrix_world.decompose()
    rotation = rotation.to_matrix()
    return position, rotation, rotation.transposed() @ obj.matrix_world.to_3x3()


def engine_rotation(rotation, axes):
    # GameObject::GenerateRotationMatrix turns about z, then y, then x, and its angles go the
    # other way round to Blender's
    euler = (axes @ rotation @ axes.transposed()).to_euler("ZYX")
    return [round(-math.degrees(a), 4) + 0.0 for a in euler]


def material_image(material):
    nodes = material.node_tree.nodes if material.node_tree else []
    return next((n.image for n in nodes if n.type == "TEX_IMAGE" and n.image), None)


def material_texture(material, folder):
    # the archive path of the texture a material uses, and its width. The width is only a
    # fallback, the converter goes by the TIM
    image = material_image(material)
    name = material.madnight_texture.strip()
    if not name:
        if not image:
            return None
        # Blender puts .001 on the end of a name that is taken
        stem = os.path.splitext(re.sub(r"\.\d{3}$", "", image.name))[0]
        name = re.sub(r"[^A-Za-z0-9]+", "_", stem).upper()
    if "/" not in name:
        name = folder + name
    if "." not in name:
        name += ".TIM"
    return name, image.size[0] if image and image.size[0] else 256


def object_textures(obj, folder):
    # archive path -> width, for each of the object's materials that has a texture
    textures = {}
    for slot in obj.material_slots:
        texture = material_texture(slot.material, folder) if slot.material else None
        if texture:
            textures.setdefault(*texture)
    return textures


def level_objects(context, objs, turned_off=False):
    # the ones that go in a level. turned_off is for the add-on's list: it adds those with their checkbox off, and
    # the lights that can't go in one. LODs are part of another object, and the shapes for blender_colbin.py aren't drawn
    lods = {lod for o in context.scene.objects for lod in (o.madnight.lod1, o.madnight.lod2) if lod}
    collision = {o for c in bpy.data.collections if c.name.lower() == "col" for o in c.all_objects}
    return [o for o in sorted(objs, key=lambda o: o.name)
            if o.type in {"MESH", "EMPTY", "LIGHT"}
            and (turned_off or o.madnight.export and (o.type != "LIGHT" or is_lamp(o)))
            and o not in lods and o not in collision and not o.name.lower().startswith("col_")]


class LevelExporter:
    def __init__(self, context, filepath, mesh_folder, texture_folder, apply_modifiers, global_scale, forward_axis, up_axis):
        self.context = context
        self.mesh_folder = mesh_folder
        self.texture_folder = texture_folder
        self.apply_modifiers = apply_modifiers
        self.global_scale = global_scale
        self.forward_axis = forward_axis
        self.up_axis = up_axis
        self.axes = axis_conversion(from_forward="Y", from_up="Z", to_forward=forward_axis, to_up=up_axis)
        self.filepath = filepath
        self.obj_folder = os.path.splitext(filepath)[0] + "_meshes"
        self.meshes = {}  # what makes a mesh the same -> its entry
        self.mesh_names = set()
        self.textures = {}  # archive path -> width of the image in Blender
        self.warnings = []

    def warn(self, message):
        if message not in self.warnings:
            self.warnings.append(message)
            print("Warning: " + message)

    def mesh(self, obj, bake, texture):
        # objects that share a mesh in Blender and are the same size share one in the engine
        data = obj if any(m.type != "ARMATURE" for m in obj.modifiers) else obj.data
        key = (data, self.textures.get(texture), tuple(round(v, 4) + 0.0 for row in bake for v in row))
        if key in self.meshes:
            if texture and texture not in self.meshes[key]["textures"]:
                self.meshes[key]["textures"].append(texture)
            return self.meshes[key]["name"]

        # a mesh keeps its name from one export to the next, whatever else is in the level, so
        # that a scenebin can list it. A scaled one is named after its scale
        base = re.sub(r"[^A-Za-z0-9]+", "_", data.name).strip("_").upper() or "MESH"
        if any(abs(bake[row][col] - (row == col)) > 0.0001 for row in range(3) for col in range(3)):
            base += "_%04X" % (zlib.crc32(repr(key[2]).encode()) & 0xffff)
        name, n = base, 1
        while name in self.mesh_names:
            name = "%s_%d" % (base, n)
            n += 1
        self.mesh_names.add(name)

        os.makedirs(self.obj_folder, exist_ok=True)
        export_obj_skel(self.context, os.path.join(self.obj_folder, name + ".obj"), self.apply_modifiers, True,
                        self.global_scale, self.forward_axis, self.up_axis, objs=[obj],
                        placement=obj.matrix_world @ bake.to_4x4().inverted())
        self.meshes[key] = {"name": self.mesh_folder + name + ".MB",
                            "source": "%s/%s.obj" % (os.path.basename(self.obj_folder), name),
                            "textures": [texture] if texture else []}
        return self.meshes[key]["name"]

    def box_size(self, obj, bake):
        size = Vector(obj.madnight.box_size)
        if size.length == 0:
            if obj.type == "EMPTY":
                full = Vector([obj.empty_display_size * 2] * 3)
                size = Vector([full[i] * bake.col[i].length for i in range(3)])
            else:
                corners = [bake @ Vector(c) for c in obj.bound_box]
                size = Vector([max(c[i] for c in corners) - min(c[i] for c in corners) for i in range(3)])
        # the engine's axes are Blender's in another order, a size has no sign
        return [round(abs(v) * self.global_scale, 6) for v in self.axes @ size]

    def light(self, obj):
        # what it looks like in the colour picker. a lamp can also have a temperature since Blender 4.5
        colour = obj.data.color.copy()
        if getattr(obj.data, "use_temperature", False):
            colour = mathutils.Color(a * b for a, b in zip(colour, obj.data.temperature_color))
            colour /= max(1.0, *colour)
        return {
            "type": "point_light",
            "name": obj.name,
            "position": [round(v * self.global_scale, 6) + 0.0 for v in self.axes @ obj.matrix_world.translation],
            "radius": round(obj.madnight.light_radius * self.global_scale, 6),
            "colour": [round(min(max(c, 0.0), 1.0) * 255) for c in colour.from_scene_linear_to_srgb()],
            "advanced": obj.madnight.light_advanced,
        }

    def entry(self, obj):
        settings = obj.madnight
        position, rotation, bake = split_transform(obj)
        entry = {
            "type": "object",
            "name": obj.name,
            "position": [round(v * self.global_scale, 6) + 0.0 for v in self.axes @ position],
            "rotation": engine_rotation(rotation, self.axes),
            "tag": settings.tag_number if settings.tag == "NUMBER" else LEVEL_TAGS.index(settings.tag),
        }
        if settings.box != "none":
            entry["box"] = settings.box
            entry["boxSize"] = self.box_size(obj, bake)
        if obj.type != "MESH" or not obj.data.polygons:
            return entry

        textures = object_textures(obj, self.texture_folder)
        texture = next(iter(textures), None)
        if texture:
            if len(textures) > 1:
                self.warn("%s uses %d textures and a game object takes one, only %s is used. "
                          "blender_split_mesh.py splits a mesh by material" % (obj.name, len(textures), texture))
            entry["texture"] = texture
            self.textures[texture] = textures[texture]
        entry["mesh"] = self.mesh(obj, bake, texture)

        if settings.quick_advanced_fog:
            entry["renderFlags"] = ["quick_advanced_fog"]

        # a LOD is the same size as the object it stands in for, whatever its own scale says
        lods = []
        for n in range(1, MAX_LODS + 1):
            lod = getattr(settings, "lod%d" % n)
            if not lod:
                continue
            distance = getattr(settings, "lod%d_distance" % n)
            lods.append({"mesh": self.mesh(lod, bake, texture), "distance": round(distance * self.global_scale, 6)})
            if getattr(settings, "lod%d_flat" % n):
                lods[-1]["colour"] = [round(c * 255) for c in getattr(settings, "lod%d_colour" % n)]
        if lods:
            entry["lods"] = lods
        return entry

    def export(self, objs):
        entries = []
        for obj in sorted(objs, key=lambda o: o.name):
            if obj.type == "LIGHT" and not is_lamp(obj) and obj.madnight.export:
                self.warn("%s was left out, only point lights go in a level and it's a %s light" % (obj.name, obj.data.type.lower()))
        for obj in level_objects(self.context, objs):
            if obj.type == "EMPTY" and obj.instance_type == "COLLECTION":
                self.warn("%s is a collection instance and was left out, use Object > Apply > Make Instances Real" % obj.name)
                continue
            entries.append(self.light(obj) if obj.type == "LIGHT" else self.entry(obj))

        with open(self.filepath, "w", encoding="utf-8") as f:
            json.dump({"version": 1, "textures": self.textures, "meshes": list(self.meshes.values()),
                       "entries": entries}, f, indent=2)
            f.write("\n")
        print("Exported %d objects and %d meshes to %s" % (len(entries), len(self.meshes), self.filepath))
        return entries


class ExportMadnightLevel(bpy.types.Operator, ExportHelper):
    """Export the meshes of a level and a list of its objects, for tools/levelbin_converter.py"""
    bl_idname = "export_scene.madnight_level"
    bl_label = "Madnight level"
    filename_ext = ".json"
    filter_glob: StringProperty(default="*.json", options={'HIDDEN'})

    use_selection: BoolProperty(
        name="Selected Objects Only",
        description="Otherwise every visible object is exported",
        default=False,
    )
    apply_modifiers: BoolProperty(name="Apply Modifiers", description="Export meshes the way their modifiers "
                                  "make them look", default=True)
    mesh_folder: StringProperty(name="Mesh Folder", description="Where the meshes go in the archive", default="MODELS/")
    texture_folder: StringProperty(name="Texture Folder", description="Where the textures are in the archive",
                                   default="TEXTURES/")
    global_scale: FloatProperty(name="Scale", description="Leave this at 1 unless the other exporters use a "
                                "different scale too", default=1.0, min=0.0001)
    forward_axis: ExportObjSkel.__annotations__["forward_axis"]
    up_axis: ExportObjSkel.__annotations__["up_axis"]

    def execute(self, context):
        objs = context.selected_objects if self.use_selection else [o for o in context.view_layer.objects if o.visible_get()]
        exporter = LevelExporter(context, self.filepath, self.mesh_folder, self.texture_folder, self.apply_modifiers,
                                 self.global_scale, self.forward_axis, self.up_axis)
        entries = exporter.export(objs)
        for warning in exporter.warnings:
            self.report({'WARNING'}, warning)
        self.report({'INFO'}, "Exported %d objects and %d meshes" % (len(entries), len(exporter.meshes)))
        return {'FINISHED'}


def menu_func_export(self, context):
    self.layout.operator(ExportObjSkel.bl_idname, text="Madnight mesh (.obj)")
    self.layout.operator(ExportMadnightLevel.bl_idname, text="Madnight level (.json)")


CLASSES = (ExportObjSkel, MadnightObjectSettings, MadnightMaterialPanel, MadnightObjectPanel, ExportMadnightLevel)


def register():
    for cls in CLASSES:
        bpy.utils.register_class(cls)
    bpy.types.Object.madnight = PointerProperty(type=MadnightObjectSettings)
    bpy.types.Material.madnight_texture = StringProperty(
        name="Texture Name",
        description="The TIM that objects with this material use, by its name in the engine and not where it is on "
                    "your disk. HALL is short for TEXTURES/HALL.TIM. Empty takes the name of the image",
    )
    bpy.types.TOPBAR_MT_file_export.append(menu_func_export)
    global light_reach
    light_reach = bpy.types.SpaceView3D.draw_handler_add(draw_light_reach, (), "WINDOW", "POST_VIEW")


def unregister():
    bpy.types.SpaceView3D.draw_handler_remove(light_reach, "WINDOW")
    bpy.types.TOPBAR_MT_file_export.remove(menu_func_export)
    del bpy.types.Material.madnight_texture
    del bpy.types.Object.madnight
    for cls in reversed(CLASSES):
        bpy.utils.unregister_class(cls)


if __name__ == "__main__":
    register()