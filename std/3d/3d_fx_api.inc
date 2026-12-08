// Public functions of the 3D effects (skybox, noise textures, terrain, particles, post-processing, shaders).
// Included at the end of the extern "C" block of 3d.cpp.

// ----- sky --------------------------------------------------------------------------------------------------------------------------------
// A cube-map sky from six textures: right (+x), left (-x), top (+y), bottom (-y), front (-z, where the camera looks at first), back (+z).
void cxi_3d_skybox_cube(int64_t id, int64_t right, int64_t left, int64_t top, int64_t bottom, int64_t front, int64_t back) {
    SC(id);
    int64_t f[6] = {right, left, top, bottom, front, back};
    for (int i = 0; i < 6; ++i) { if (!tex(f[i])) return; s->sky.faces[i] = f[i]; }
    s->sky.mode = 1;
}
// A sky from one panorama picture (equirectangular: twice as wide as tall).
void cxi_3d_skybox_panorama(int64_t id, int64_t texture) { SC(id); if (!tex(texture)) return; s->sky.pano = texture; s->sky.mode = 2; }
// A computed sky: colours at the top, at the horizon and below it; the sun is the scene light (see scene_sun).
void cxi_3d_skybox_procedural(int64_t id, int64_t top, int64_t horizon, int64_t ground) { SC(id); s->sky.top = top; s->sky.horizon = horizon; s->sky.ground = ground; s->sky.mode = 3; }
// Clouds in the procedural sky: coverage 0..1, speed of the wind.
void cxi_3d_skybox_clouds(int64_t id, double coverage, double speed) { SC(id); s->sky.clouds = std::clamp(coverage, 0.0, 1.0); s->sky.cloudSpeed = speed; if (s->sky.mode != 3) s->sky.mode = 3; }
void cxi_3d_skybox_sun(int64_t id, int64_t color, double sizeDeg) { SC(id); s->sky.sunCol = color; s->sky.sunSize = std::clamp(sizeDeg, 0.3, 30.0); }
void cxi_3d_skybox_brightness(int64_t id, double k) { SC(id); s->sky.brightness = std::max(0.0, k); }
void cxi_3d_skybox_seed(int64_t id, int64_t seed) { SC(id); s->sky.seed = static_cast<uint32_t>(seed); }
void cxi_3d_skybox_off(int64_t id) { SC(id); s->sky.mode = 0; }
// Sets the sun: azimuth (0 = shines towards -z, 90 = towards +x... the compass direction it comes from) and elevation above the horizon, both in degrees.
// It becomes the directional light of the scene, the sun of the procedural sky and the source of post_godrays.
void cxi_3d_scene_sun(int64_t id, double azimuth, double elevation, int64_t color, double intensity) {
    SC(id);
    double az = azimuth * M_PI / 180, el = elevation * M_PI / 180;
    V3 toSun(std::sin(az) * std::cos(el), std::sin(el), std::cos(az) * std::cos(el));
    s->lightDir = toSun * -1;
    s->lightColor = color; s->lightIntensity = intensity;
}

// ----- procedural textures --------------------------------------------------------------------------------------------------------------------
// Perlin noise texture: scale = how many noise cells fit into the picture, octaves = layers of detail (1..8); colours c1 (low) .. c2 (high). Tiles seamlessly.
int64_t cxi_3d_texture_noise(int64_t w, int64_t h, double scale, int64_t octaves, int64_t seed, int64_t c1, int64_t c2) {
    int ww = static_cast<int>(std::clamp<int64_t>(w, 1, 4096)), hh = static_cast<int>(std::clamp<int64_t>(h, 1, 4096)), oct = static_cast<int>(std::clamp<int64_t>(octaves, 1, 8));
    std::vector<uint32_t> px(static_cast<size_t>(ww) * static_cast<size_t>(hh));
    Col3 a = unpack(c1), b = unpack(c2);
    for (int y = 0; y < hh; ++y) for (int x = 0; x < ww; ++x) {
        double u = static_cast<double>(x) / ww, v = static_cast<double>(y) / hh;
        // blend four shifted samples so the texture wraps without a seam
        double n0 = fbm3(u * scale, v * scale, 0.5, oct, static_cast<int>(seed)), n1 = fbm3((u - 1) * scale, v * scale, 0.5, oct, static_cast<int>(seed));
        double n2 = fbm3(u * scale, (v - 1) * scale, 0.5, oct, static_cast<int>(seed)), n3 = fbm3((u - 1) * scale, (v - 1) * scale, 0.5, oct, static_cast<int>(seed));
        double n = mixd(mixd(n0, n1, u), mixd(n2, n3, u), v) * 0.5 + 0.5;
        Col3 c = mixCol3(a, b, std::clamp(n, 0.0, 1.0));
        px[static_cast<size_t>(y) * static_cast<size_t>(ww) + static_cast<size_t>(x)] = packRGB(c.r, c.g, c.b);
    }
    return addTexture(ww, hh, std::move(px));
}
int64_t cxi_3d_texture_gradient(int64_t w, int64_t h, int64_t top, int64_t bottom) {
    int ww = static_cast<int>(std::clamp<int64_t>(w, 1, 4096)), hh = static_cast<int>(std::clamp<int64_t>(h, 1, 4096));
    std::vector<uint32_t> px(static_cast<size_t>(ww) * static_cast<size_t>(hh));
    Col3 a = unpack(top), b = unpack(bottom);
    for (int y = 0; y < hh; ++y) { Col3 c = mixCol3(a, b, static_cast<double>(y) / std::max(1, hh - 1)); for (int x = 0; x < ww; ++x) px[static_cast<size_t>(y) * static_cast<size_t>(ww) + static_cast<size_t>(x)] = packRGB(c.r, c.g, c.b); }
    return addTexture(ww, hh, std::move(px));
}
// A texture computed by your own function: fn(u, v) -> colour (0xRRGGBB); u and v go from 0 to 1, v = 0 at the bottom.
int64_t cxi_3d_texture_from_function(int64_t w, int64_t h, CxFnScreen fn) {
    int ww = static_cast<int>(std::clamp<int64_t>(w, 1, 4096)), hh = static_cast<int>(std::clamp<int64_t>(h, 1, 4096));
    FnScreen f = reinterpret_cast<FnScreen>(fn);
    std::vector<uint32_t> px(static_cast<size_t>(ww) * static_cast<size_t>(hh));
    for (int y = 0; y < hh; ++y) for (int x = 0; x < ww; ++x) {
        int64_t c = f((x + 0.5) / ww, 1.0 - (y + 0.5) / hh);
        px[static_cast<size_t>(y) * static_cast<size_t>(ww) + static_cast<size_t>(x)] = 0xFF000000u | static_cast<uint32_t>(c & 0xFFFFFF);
    }
    return addTexture(ww, hh, std::move(px));
}
// Copies a texture (to change it without touching the original).
int64_t cxi_3d_texture_copy(int64_t t) { Texture* tx = tex(t); if (!tx) return 0; std::vector<uint32_t> px = tx->px; int64_t id = addTexture(tx->w, tx->h, std::move(px)); g_tex[id]->smooth = tx->smooth; return id; }

// ----- vertex colours and editing meshes ----------------------------------------------------------------------------------------------
int64_t cxi_3d_mesh_vertex_count(int64_t oi) { Object* o = ob(oi); return o ? static_cast<int64_t>(o->mesh->verts.size()) : 0; }
// Colours a single vertex (colours blend smoothly over the triangles). The first call switches the mesh to vertex colours.
void cxi_3d_mesh_vertex_color(int64_t oi, int64_t index, int64_t color) {
    Object* o = ob(oi);
    if (!o || index < 0 || index >= static_cast<int64_t>(o->mesh->verts.size())) return;
    if (!o->mesh->hasCol) { for (auto& v : o->mesh->verts) v.col = V3(1, 1, 1); o->mesh->hasCol = true; }
    Col3 c = unpack(color);
    o->mesh->verts[static_cast<size_t>(index)].col = V3(c.r, c.g, c.b);
}
void cxi_3d_mesh_set_vertex(int64_t oi, int64_t index, double x, double y, double z) {
    Object* o = ob(oi);
    if (!o || index < 0 || index >= static_cast<int64_t>(o->mesh->verts.size())) return;
    o->mesh->verts[static_cast<size_t>(index)].p = V3(x, y, z); o->mesh->boundsOk = false;
}
double cxi_3d_mesh_vertex_x(int64_t oi, int64_t i) { Object* o = ob(oi); return o && i >= 0 && i < static_cast<int64_t>(o->mesh->verts.size()) ? o->mesh->verts[static_cast<size_t>(i)].p.x : 0; }
double cxi_3d_mesh_vertex_y(int64_t oi, int64_t i) { Object* o = ob(oi); return o && i >= 0 && i < static_cast<int64_t>(o->mesh->verts.size()) ? o->mesh->verts[static_cast<size_t>(i)].p.y : 0; }
double cxi_3d_mesh_vertex_z(int64_t oi, int64_t i) { Object* o = ob(oi); return o && i >= 0 && i < static_cast<int64_t>(o->mesh->verts.size()) ? o->mesh->verts[static_cast<size_t>(i)].p.z : 0; }
// Recomputes the lighting normals after you moved vertices.
void cxi_3d_mesh_update(int64_t oi) { Object* o = ob(oi); if (o) { computeNormals(*o->mesh); o->mesh->boundsOk = false; } }

// ----- terrain -------------------------------------------------------------------------------------------------------------------------------------
// A landscape from Perlin noise: size_x x size_z world units centred at the origin, res cells per side (up to 512), max height,
// scale = noise frequency (2..6 looks natural), octaves = detail layers, seed = a different world. Painted by height and slope: water, sand, grass, rock, snow.
int64_t cxi_3d_terrain(int64_t id, double sx, double sz, int64_t res, double height, double scale, int64_t octaves, int64_t seed) {
    SCR(id, 0);
    int r = static_cast<int>(std::clamp<int64_t>(res, 2, 512)), oct = static_cast<int>(std::clamp<int64_t>(octaves, 1, 8));
    Terrain t; t.cols = r + 1; t.rows = r + 1; t.sx = sx; t.sz = sz; t.h.resize(static_cast<size_t>(t.cols) * static_cast<size_t>(t.rows));
    for (int j = 0; j < t.rows; ++j) for (int i = 0; i < t.cols; ++i) {
        double u = static_cast<double>(i) / (t.cols - 1), v = static_cast<double>(j) / (t.rows - 1);
        double n = fbm3(u * scale, v * scale, 0.37, oct, static_cast<int>(seed)) * 0.5 + 0.5;
        n = std::clamp(n * 1.15 - 0.08, 0.0, 1.0);
        t.h[static_cast<size_t>(j) * static_cast<size_t>(t.cols) + static_cast<size_t>(i)] = std::pow(n, 1.35) * height;
    }
    t.water = height * 0.18;
    int64_t oid = addObject(s, Mesh());
    Object& o = *s->objects[oid];
    o.doubleSided = false; o.specular = 0.05; o.name = "terrain";
    terrainRebuild(o, t);
    g_terrain[oid] = std::move(t);
    return oid;
}
// A landscape from your own heights (a list of cols*rows numbers, row by row, in world units).
int64_t cxi_3d_terrain_from_list(int64_t id, CxF64List heights, int64_t cols, int64_t rows, double sx, double sz) {
    SCR(id, 0);
    std::vector<double> h; CxiList* l = static_cast<CxiList*>(heights);
    if (l) for (int64_t i = 0; i < l->len; ++i) h.push_back(*reinterpret_cast<double*>(l->data + i * l->elemSize));
    if (cols < 2 || rows < 2 || static_cast<int64_t>(h.size()) != cols * rows) { cxi_raise_cstr("terrain_from_list: the list must hold cols * rows heights (at least 2 x 2)"); return 0; }
    Terrain t; t.cols = static_cast<int>(cols); t.rows = static_cast<int>(rows); t.sx = sx; t.sz = sz; t.h = std::move(h);
    double mx = 0; for (double v : t.h) mx = std::max(mx, v);
    t.water = mx * 0.18;
    int64_t oid = addObject(s, Mesh());
    Object& o = *s->objects[oid];
    o.specular = 0.05; o.name = "terrain";
    terrainRebuild(o, t);
    g_terrain[oid] = std::move(t);
    return oid;
}
#define TER(oi) Object* o = ob(oi); if (!o) return; auto tit = g_terrain.find(oi); if (tit == g_terrain.end()) { cxi_raise_cstr("this object is not a terrain"); return; } Terrain& t = tit->second
// The height of the ground at world position (x, z); for walking, placing trees, cars...
double cxi_3d_terrain_height(int64_t oi, double x, double z) { Object* o = ob(oi); if (!o) return 0; auto it = g_terrain.find(oi); if (it == g_terrain.end()) return 0; return terrainHeightAt(*o, it->second, x, z); }
void cxi_3d_terrain_set_height(int64_t oi, int64_t i, int64_t j, double h) { TER(oi); if (i >= 0 && j >= 0 && i < t.cols && j < t.rows) t.h[static_cast<size_t>(j) * static_cast<size_t>(t.cols) + static_cast<size_t>(i)] = h; }
double cxi_3d_terrain_get_height(int64_t oi, int64_t i, int64_t j) { Object* o = ob(oi); if (!o) return 0; auto it = g_terrain.find(oi); if (it == g_terrain.end()) return 0; Terrain& t = it->second; return i >= 0 && j >= 0 && i < t.cols && j < t.rows ? t.h[static_cast<size_t>(j) * static_cast<size_t>(t.cols) + static_cast<size_t>(i)] : 0; }
int64_t cxi_3d_terrain_cols(int64_t oi) { auto it = g_terrain.find(oi); return it == g_terrain.end() ? 0 : it->second.cols; }
int64_t cxi_3d_terrain_rows(int64_t oi) { auto it = g_terrain.find(oi); return it == g_terrain.end() ? 0 : it->second.rows; }
// Rebuilds the mesh and the colours after terrain_set_height / palette changes.
void cxi_3d_terrain_update(int64_t oi) { TER(oi); terrainRebuild(*o, t); }
void cxi_3d_terrain_palette(int64_t oi, int64_t water, int64_t sand, int64_t grass, int64_t rock, int64_t snow) { TER(oi); t.cLow = water; t.cSand = sand; t.cGrass = grass; t.cRock = rock; t.cSnow = snow; terrainRebuild(*o, t); }
// Heights below this level are painted as water bed; place a water() plane at the same height.
void cxi_3d_terrain_water_level(int64_t oi, double level) { TER(oi); t.water = level; terrainRebuild(*o, t); }
// Share (0..1) of the height above which snow lies; 1 = no snow.
void cxi_3d_terrain_snow_line(int64_t oi, double share) { TER(oi); t.snowLine = std::clamp(share, 0.0, 1.0); terrainRebuild(*o, t); }
// A flat translucent water surface centred at the origin at the given height.
int64_t cxi_3d_water(int64_t id, double sx, double sz, double level, int64_t color, double opacity) {
    SCR(id, 0);
    int64_t oid = cxi_3d_plane(id, sx, sz);
    Object* o = ob(oid); if (!o) return 0;
    o->pos.y = level; o->color = color; o->opacity = std::clamp(opacity, 0.05, 1.0); o->specular = 0.9; o->shininess = 90; o->doubleSided = true; o->name = "water";
    return oid;
}

// ----- materials: shaders and glow ----------------------------------------------------------------------------------------------------------------
// Your own surface colour per pixel: fn(u, v, world_x, world_y, world_z) -> colour 0xRRGGBB, or -1 to make the pixel transparent.
// Globals of your program work as uniforms; shader_time() gives the scene time. Lighting is still applied (see object_unlit).
void cxi_3d_object_shader(int64_t oi, CxFnShade fn) { OB(oi); o->shader = reinterpret_cast<FnShade>(fn); }
void cxi_3d_object_shader_off(int64_t oi) { OB(oi); o->shader = nullptr; }
// The object glows with its own light (it is added after lighting); with post_bloom it shines.
void cxi_3d_object_emissive(int64_t oi, int64_t color, double strength) { OB(oi); o->emissive = color; o->emissiveK = std::max(0.0, strength); }

// ----- screen shaders ------------------------------------------------------------------------------------------------------------------------------------
// The sky is computed by your function fn(u, v) -> colour for every pixel: u, v from 0 to 1 (v = 0 at the top). Use shader_ray_x/y/z to ray-march clouds, planets, anything.
void cxi_3d_scene_sky_shader(int64_t id, CxFnScreen fn) { SC(id); s->skyShader = reinterpret_cast<FnScreen>(fn); }
// Runs after the scene is drawn: fn(u, v) -> colour, or -1 to keep the pixel. shader_color(u, v) reads the finished picture, so it can warp, blur, outline, replace...
void cxi_3d_scene_screen_shader(int64_t id, CxFnScreen fn) { SC(id); s->screenShader = reinterpret_cast<FnScreen>(fn); }
// Like screen_shader but one call per pixel with the colour already in hand: fn(colour, u, v, depth) -> colour. depth is 0 (near) .. 1 (far, or empty sky).
void cxi_3d_scene_post_shader(int64_t id, CxFnPost fn) { SC(id); s->postShader = reinterpret_cast<FnPost>(fn); }
// sky_shader and screen_shader are evaluated once per block of k x k pixels (2 or 3 makes ray marching fast enough).
void cxi_3d_shader_scale(int64_t id, int64_t k) { SC(id); s->shaderScale = static_cast<int>(std::clamp<int64_t>(k, 1, 16)); }
void cxi_3d_shaders_off(int64_t id) { SC(id); s->skyShader = nullptr; s->screenShader = nullptr; s->postShader = nullptr; }
// Helpers for shader functions
double cxi_3d_shader_time() { return g_ctx.s ? g_ctx.s->time : 0; }
int64_t cxi_3d_shader_width() { return g_ctx.w; }
int64_t cxi_3d_shader_height() { return g_ctx.h; }
double cxi_3d_shader_eye_x() { return g_ctx.eye.x; }
double cxi_3d_shader_eye_y() { return g_ctx.eye.y; }
double cxi_3d_shader_eye_z() { return g_ctx.eye.z; }
// The direction of the camera ray through the screen point (u, v), a unit vector.
double cxi_3d_shader_ray_x(double u, double v) { return rayDir(u, v).x; }
double cxi_3d_shader_ray_y(double u, double v) { return rayDir(u, v).y; }
double cxi_3d_shader_ray_z(double u, double v) { return rayDir(u, v).z; }
// The picture drawn so far at (u, v) in a screen shader (0xRRGGBB), and the distance to the surface there.
int64_t cxi_3d_shader_color(double u, double v) {
    if (!g_ctx.snap || g_ctx.w <= 0) return 0;
    int x = std::clamp(static_cast<int>(u * g_ctx.w), 0, g_ctx.w - 1), y = std::clamp(static_cast<int>(v * g_ctx.h), 0, g_ctx.h - 1);
    return static_cast<int64_t>((*g_ctx.snap)[static_cast<size_t>(y) * static_cast<size_t>(g_ctx.w) + static_cast<size_t>(x)] & 0xFFFFFF);
}
double cxi_3d_shader_depth(double u, double v) {
    if (!g_ctx.s || g_ctx.s->depth.size() != static_cast<size_t>(g_ctx.w) * static_cast<size_t>(g_ctx.h)) return 0;
    int x = std::clamp(static_cast<int>(u * g_ctx.w), 0, g_ctx.w - 1), y = std::clamp(static_cast<int>(v * g_ctx.h), 0, g_ctx.h - 1);
    return viewDepthOf(*g_ctx.s, g_ctx.s->depth[static_cast<size_t>(y) * static_cast<size_t>(g_ctx.w) + static_cast<size_t>(x)]);
}

// ----- post-processing ------------------------------------------------------------------------------------------------------------------------------------
// Effects applied to the whole picture after rendering; each needs one line and they combine.
void cxi_3d_post_bloom(int64_t id, double threshold, double strength) { SC(id); s->post.bloom = true; s->post.bloomThr = threshold; s->post.bloomStr = strength; }
void cxi_3d_post_vignette(int64_t id, double strength) { SC(id); s->post.vignette = true; s->post.vigStr = strength; }
// contrast 1 = unchanged, saturation 1 = unchanged (0 = grey), brightness 0 = unchanged.
void cxi_3d_post_grade(int64_t id, double contrast, double saturation, double brightness) { SC(id); s->post.grade = true; s->post.contrast = contrast; s->post.sat = saturation; s->post.bright = brightness; }
void cxi_3d_post_tint(int64_t id, int64_t color, double amount) { SC(id); s->post.tint = true; s->post.tintCol = color; s->post.tintAmt = amount; }
void cxi_3d_post_tonemap(int64_t id, double exposure) { SC(id); s->post.tonemap = true; s->post.exposure = exposure; }
void cxi_3d_post_pixelate(int64_t id, int64_t size) { SC(id); s->post.pixelate = true; s->post.pixSize = static_cast<int>(std::clamp<int64_t>(size, 2, 64)); }
void cxi_3d_post_scanlines(int64_t id, double strength) { SC(id); s->post.scan = true; s->post.scanStr = std::clamp(strength, 0.0, 1.0); }
void cxi_3d_post_chromatic(int64_t id, double pixels) { SC(id); s->post.chroma = true; s->post.chromaAmt = pixels; }
void cxi_3d_post_blur(int64_t id, int64_t radius) { SC(id); s->post.blur = true; s->post.blurR = static_cast<int>(std::clamp<int64_t>(radius, 1, 40)); }
void cxi_3d_post_grain(int64_t id, double strength) { SC(id); s->post.grain = true; s->post.grainStr = strength; }
// Draws the outlines of objects (cartoon look).
void cxi_3d_post_outline(int64_t id, int64_t color, double strength, int64_t thickness) { SC(id); s->post.outline = true; s->post.outlineCol = color; s->post.outlineStr = strength; s->post.outlineW = static_cast<int>(std::clamp<int64_t>(thickness, 1, 6)); }
// Volumetric light: beams of the sun (scene_sun / light_direction) fanning out from behind objects. Works best with a sun in the sky.
void cxi_3d_post_godrays(int64_t id, double strength, double decay) { SC(id); s->post.rays = true; s->post.raysStr = strength; s->post.raysDecay = std::clamp(decay, 0.5, 1.0); }
void cxi_3d_post_off(int64_t id) { SC(id); s->post = PostFx(); }

// ----- particles -------------------------------------------------------------------------------------------------------------------------------------------------
// A burst of count particles flying out in all directions: speed in units/s, life in seconds, size = radius in world units.
void cxi_3d_particles_burst(int64_t id, double x, double y, double z, int64_t count, int64_t color, double speed, double life, double size) {
    SC(id);
    for (int64_t i = 0; i < count; ++i) spawnParticle(*s, V3(x, y, z), V3(0, 1, 0), 180, speed, life, size, color, -1);
}
// Particles in a cone: direction (dx,dy,dz), spread = the opening angle in degrees; the colour fades from color to color_end over the life.
void cxi_3d_particles_spray(int64_t id, double x, double y, double z, double dx, double dy, double dz, double spread, int64_t count, int64_t color, int64_t colorEnd, double speed, double life, double size) {
    SC(id);
    for (int64_t i = 0; i < count; ++i) spawnParticle(*s, V3(x, y, z), V3(dx, dy, dz), spread, speed, life, size, color, colorEnd);
}
// A continuous source (fire, smoke, fountain, engine exhaust): rate particles per second. Returns an emitter id.
int64_t cxi_3d_emitter(int64_t id, double x, double y, double z, double rate, int64_t color, double speed, double life, double size) {
    SCR(id, 0);
    Emitter e; e.id = g_nextHandle++; e.pos = V3(x, y, z); e.rate = rate; e.c1 = color; e.speed = speed; e.life = life; e.size = size;
    s->emitters[e.id] = e;
    g_emitterOwner[e.id] = id;
    return e.id;
}
#define EM(eid) auto ow = g_emitterOwner.find(eid); if (ow == g_emitterOwner.end()) { cxi_raise_cstr(("invalid emitter id " + std::to_string(eid)).c_str()); return; } Scene* es = sc(ow->second); if (!es) return; Emitter& e = es->emitters[eid]
void cxi_3d_emitter_pos(int64_t eid, double x, double y, double z) { EM(eid); e.pos = V3(x, y, z); e.follow = 0; }
// The emitter follows an object.
void cxi_3d_emitter_attach(int64_t eid, int64_t obj) { EM(eid); e.follow = obj; }
void cxi_3d_emitter_direction(int64_t eid, double dx, double dy, double dz, double spreadDeg) { EM(eid); e.dir = V3(dx, dy, dz); e.spread = spreadDeg; }
void cxi_3d_emitter_colors(int64_t eid, int64_t from, int64_t to) { EM(eid); e.c1 = from; e.c2 = to; }
void cxi_3d_emitter_rate(int64_t eid, double rate) { EM(eid); e.rate = std::max(0.0, rate); }
void cxi_3d_emitter_gravity(int64_t eid, double g) { EM(eid); e.grav = g; }
void cxi_3d_emitter_on(int64_t eid, cxbool on) { EM(eid); e.on = B(on); }
void cxi_3d_emitter_destroy(int64_t eid) { auto ow = g_emitterOwner.find(eid); if (ow == g_emitterOwner.end()) return; Scene* es = sc(ow->second); if (es) es->emitters.erase(eid); g_emitterOwner.erase(ow); }
// Acceleration of new burst/spray particles (negative = they fall).
void cxi_3d_particles_gravity(int64_t id, double g) { SC(id); s->partGrav = g; }
// Additive blending makes particles glow and add up (fire, magic); false = ordinary transparency (smoke, dust).
void cxi_3d_particles_additive(int64_t id, cxbool on) { SC(id); s->partAdditive = B(on); }
void cxi_3d_particles_clear(int64_t id) { SC(id); s->particles.clear(); }
int64_t cxi_3d_particles_count(int64_t id) { SCR(id, 0); return static_cast<int64_t>(s->particles.size()); }
