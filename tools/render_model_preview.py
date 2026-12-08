"""Render a genuine exported model into a small offline catalogue thumbnail.

No game files are modified. Geometry comes from a local vicerpf GLB export.
The thumbnail shows geometry, not an assurance of the factory colour or preset.
"""
import sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
import trimesh


def render(source, destination):
    scene = trimesh.load(str(source), force="scene", process=False)
    vertices, faces, shades = [], [], []
    offset = 0
    light = np.array([-.45, .8, -.4])
    light /= np.linalg.norm(light)
    for node in scene.graph.nodes_geometry:
        transform, geometry = scene.graph[node]
        mesh = scene.geometry[geometry]
        if not len(mesh.faces):
            continue
        points = trimesh.transform_points(mesh.vertices, transform)
        triangles = points[mesh.faces]
        normals = np.cross(triangles[:, 1] - triangles[:, 0], triangles[:, 2] - triangles[:, 0])
        normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-12)
        # Two-sided illumination: exports may contain reversed faces and no normals.
        brightness = .32 + .68 * np.abs(normals @ light)
        colour = np.array([142., 177., 195.])
        material = getattr(mesh.visual, "material", None)
        material_name = (getattr(material, "name", "") or "").lower()
        if any(s in material_name for s in ["tyre", "tire", "rubber", "glass"]):
            colour = np.array([45., 58., 67.])
        vertices.append(points)
        faces.append(mesh.faces + offset)
        shades.append((brightness[:, None] * colour).clip(0, 255).astype(np.uint8))
        offset += len(points)
    if not vertices:
        raise ValueError("No triangles in model")
    vertices = np.concatenate(vertices)
    faces = np.concatenate(faces)
    shades = np.concatenate(shades)
    center = (vertices.min(axis=0) + vertices.max(axis=0)) / 2
    vertices -= center
    # glTF uses Y-up. Three-quarter view of the real model.
    camera = np.array([1.2, .75, 1.8]); camera /= np.linalg.norm(camera)
    right = np.cross([0, 1, 0], camera); right /= np.linalg.norm(right)
    up = np.cross(camera, right)
    projected = np.column_stack((vertices @ right, -(vertices @ up)))
    bounds = np.ptp(projected, axis=0)
    scale = min(462 / max(bounds[0], 1e-6), 234 / max(bounds[1], 1e-6))
    projected = (projected - (projected.min(axis=0) + projected.max(axis=0)) / 2) * scale + [256, 143]
    polygon = projected[faces]
    area = np.abs(np.cross(polygon[:, 1] - polygon[:, 0], polygon[:, 2] - polygon[:, 0]))
    visible = np.flatnonzero(area > .4)
    depth = (vertices @ camera)[faces].mean(axis=1)
    order = visible[np.argsort(depth[visible])]
    image = Image.new("RGB", (512, 288), "#16232d")
    draw = ImageDraw.Draw(image)
    draw.ellipse((64, 230, 452, 274), fill="#101a22")
    for index in order:
        draw.polygon([tuple(p) for p in polygon[index]], fill=tuple(shades[index]))
    destination = Path(destination)
    destination.parent.mkdir(parents=True, exist_ok=True)
    image.resize((384, 216), Image.Resampling.LANCZOS).save(destination, optimize=True)


if __name__ == "__main__":
    render(sys.argv[1], sys.argv[2])
