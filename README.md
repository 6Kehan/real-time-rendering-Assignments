# Real-Time Rendering Assignments

CS7GV3 course assignments demonstrating real-time graphics techniques with OpenGL.

## Assignment 1 — Shading Models Comparison

[![Assignment 1 Demo](https://img.youtube.com/vi/_ptSc-xAvxI/0.jpg)](https://youtu.be/_ptSc-xAvxI)

Three shading models implemented side-by-side on a rotating monkey head:

- **Phong Shading** — classic ambient + diffuse + specular model with configurable shininess
- **Cook-Torrance PBR** — microfacet BRDF with GGX distribution, Smith geometry, Schlick Fresnel, roughness/metalness parameters
- **Toon Shading** — cel-style quantized lighting with stepped specular

Includes a custom-built slider GUI (no external UI library) for real-time parameter adjustment.

**Controls:** Mouse drag sliders | Spacebar to pause rotation

---

## Assignment 2 — Reflection & Refraction

[![Assignment 2 Demo](https://img.youtube.com/vi/OEo5oZfGwwE/0.jpg)](https://youtu.be/OEo5oZfGwwE)

Environment mapping using an HDR skybox with four optical rendering modes:

- **Pure Reflection** — sample skybox along reflected view direction
- **Pure Refraction** — Snell's law refraction with adjustable IOR
- **Fresnel Mix** — Schlick-approximated blend of reflection and refraction
- **Dispersion** — wavelength-dependent RGB refraction offsets for chromatic aberration

Switch between Monkey Head and Teapot models. Full camera controls with WASD and right-click mouse look.

**Controls:** WASD + Right-click mouse look | M to switch model | ImGui panel for all parameters

---

## Assignment 3 — Normal Mapping & Bump Mapping

[![Assignment 3 Demo](https://img.youtube.com/vi/NstXPmQjoUA/0.jpg)](https://youtu.be/NstXPmQjoUA)

Surface detail techniques implemented in tangent space:

- **Normal Mapping** — tangent-space normal map decoded via TBN matrix, per-pixel lighting
- **Bump Mapping** — heightfield gradient derived from diffuse luminance, screen-space derivatives (`dFdx`/`dFdy`) perturb normals
- **No Mapping** — raw geometric normals for baseline comparison

Three models (Teapot, Cube, Sphere) with three materials (Rock, Metal, Wood), each with custom diffuse + normal map pairs. HDR equirectangular skybox.

**Controls:** WASD + Right-click mouse look | Spacebar to cycle models | Tab to cycle materials | FOV scroll

---

## Assignment 4 — Texture Filtering & Mipmapping

[![Assignment 4 Demo](https://img.youtube.com/vi/AO4-CBKEO2Q/0.jpg)](https://youtu.be/AO4-CBKEO2Q)

Texture sampling quality comparison across six filtering modes:

1. No Mipmap (Nearest)
2. No Mipmap (Linear)
3. Nearest Texel / Nearest Mip
4. Nearest Texel / Linear Mip
5. Linear Texel / Nearest Mip
6. Linear Texel / Linear Mip (Trilinear)

Five materials: Default, Metal, Wood, Procedural Checkerboard, **Colored Mipmaps** (each level rendered in a distinct color for visual mip level debugging). Includes anisotropic filtering with configurable level (1x–16x) and adjustable UV tiling. MSAA enabled.

**Controls:** WASD + Right-click mouse look | Tab to cycle materials | ImGui panel for filter mode, tiling, and anisotropy
