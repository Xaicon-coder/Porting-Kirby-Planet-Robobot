// Scene effects (PlanetPort): soft shadows and contact shadows added to the game's own picture. Part of vulkan.cpp,
// which includes it in its anonymous namespace; the shaders are in vk_scene_shaders.h.
//
// Before a batch is drawn, a small compute shader fits the game's camera from the vertices of its lit draws and marks
// those that belong to the scene. They are drawn again from the light (the shadow map) and from the camera (distance
// and normal, for the contact shadows); then the batch is drawn as always, the lit opaque draws with a fragment
// shader that also takes away the light they do not get. Models, textures, transparency and the pictures over the
// scene stay the game's. Off (the default), nothing here runs and the shaders are the same as without it.
// (4: a warm sun, a cool sky and highlights; 8: light along the outlines; 16: light the ground throws back; 32: haze
// far away; 64: reflections on glass; 128: material maps, vk_texmat.h: relief, highlights and reflections on metal)
constexpr u32 kSceneSoft = 1, kSceneContact = 2, kSceneLight = 4, kSceneRim = 8, kSceneBounce = 16, kSceneHaze = 32,
              kSceneGlass = 64, kSceneMats = 128, kSceneAll = 255, kSceneRich = kSceneAll & ~3u;
constexpr u32 kSceneMax = 128, kSceneBalls = 16;
// GPU_LEVEL, 1 very low to 5 ultra: which effects, and how finely done. (GPU_SCENE and GPU_ROUND still choose for
// themselves. Very low keeps the game's own round shadow under the characters)
struct SceneLevel {
    u32 fx, map, samples, round;
    bool mat_light;
};
constexpr SceneLevel kSceneLevels[6] = {
    {0, 2048, 32, 0, false},
    {kSceneLight | kSceneRim | kSceneHaze, 1024, 8, 0, true},
    {kSceneLight | kSceneRim | kSceneHaze | kSceneSoft | kSceneGlass, 1024, 8, 2, true},
    {kSceneAll & ~kSceneContact, 2048, 16, 4, true},
    {kSceneAll, 2048, 32, 4, false},
    {kSceneAll, 4096, 64, 6, false},
};
u32 scene_level() {
    static const u32 l = [] { const char *e = getenv("GPU_LEVEL"); return e ? (u32)std::clamp(atoi(e), 0, 5) : 0u; }();
    return l;
}

u32 scene_round() { return kSceneLevels[scene_level()].round; }

struct SceneU {  // VK_SCENE_BLOCK
    float m[3][4], inv[4], light[4], lamp[4], s[3][4], size[4], view[4], opt[4], target[4];
    u32 on[kSceneMax][4], nballs[4];
    float ball[kSceneBalls][4];
    u32 under[kSceneBalls][4];
    u32 fx[4];
    float sky[4], horizon[4];
};
struct SceneIn {  // the setup shader's
    float view[4], opt[4], target[4];
    u32 n[4];
    u32 seg[kSceneMax][4];
    float dir[kSceneMax][4];
    u32 ball[kSceneBalls][4];
    u32 fx[4];
};
struct {
    u32 fx = 0;       // kScene* wanted
    bool ok = false;  // everything below was made
    u32 map_size = 2048, samples = 32;
    VkPipelineLayout setup_layout, contact_layout;
    VkPipeline setup, contact, smooth, map = VK_NULL_HANDLE, near = VK_NULL_HANDLE;
    VkDescriptorSetLayout setup_dsl, contact_dsl;
    VkSampler cmp, linear;
    VkPipelineLayout sky_layout;
    VkDescriptorSetLayout sky_dsl;
    VkPipeline sky = VK_NULL_HANDLE;
    ImgP last;                        // the last picture, a quarter as large, with mipmaps (kSceneRich)
    BufP u;
    ImgP map_img, near_img, near_depth, ao, ao2;
    std::vector<const MSeg *> draws;  // the batch's lit opaque draws, in the order of Scene::on
    bool active = false;              // ...and it has enough of them for a scene
    std::vector<std::array<u32, 3>> balls;  // the game's shadow volumes: first index, count, place in the batch
    std::map<u64, u64> who;           // characters, by their vertices (MSeg::id): the last batch that showed them to be some
    u64 batches = 0;
    float amount = 1;                 // of the effects in the picture: 0 none, 1 all (scene_place)
    std::vector<float> share;         // ... in each of the draws: less on one whose shader has just come
    BufP found;                       // was the last one a scene? (written by the GPU: a picture or two late)
    VkPipeline mat[kVkMatKernels] = {};
    bool mats = false;                // the material maps' shaders are there
    bool mat_light = false;           // (maps as large as the game's textures, not twice)
    size_t mat_bytes = 0;
    // GPU time (GPU_STATS): setup and shadow map, camera pass and contacts, the batch itself
    VkQueryPool q = VK_NULL_HANDLE;
    u64 qn = 0;
    bool timed = false;  // this batch
    double ms[4] = {};
    u32 nms = 0;
} scene;

bool scene_opaque(const DrawState &ds) {
    return ds.depth_write && (ds.blend ? ds.sf_rgb == 1 && ds.df_rgb == 0 && ds.eq_rgb == 0 : ds.logic_op == 3);
}
// lit and with depth: gets the shadows. Also what is laid over the ground with its transparency (paths, stains).
bool scene_draw(const DrawState &ds) {
    const bool over = ds.blend && ds.sf_rgb == 6 && ds.df_rgb == 7 && ds.eq_rgb == 0;
    return ds.lighting && ds.need_shade && ds.color_write && ds.depth_test && (scene_opaque(ds) || over) && !ds.skip &&
           !ds.shadow_mode && !ds.gas;
}
// ...and, for the new lights, glass and what adds light (halos: the haze covers them too)
bool scene_adds(const DrawState &ds) { return ds.blend && ds.eq_rgb == 0 && ds.df_rgb == 1 && ds.sf_rgb != 0; }
u32 scene_kind(const DrawState &ds) {
    const bool over = ds.blend && ds.sf_rgb == 6 && ds.df_rgb == 7 && ds.eq_rgb == 0;
    return over && !ds.depth_write && !ds.alpha_test && (ds.light.d0.enabled || ds.light.fr.enabled) ? 1u : scene_adds(ds) ? 2u : 0u;
}
bool scene_wants(const DrawState &ds) {
    return scene_draw(ds) || ((scene.fx & kSceneRich) && ds.lighting && ds.need_shade && ds.color_write && ds.depth_test &&
                              scene_adds(ds) && !ds.skip && !ds.shadow_mode && !ds.gas);
}
// ...and makes them (cut-out textures do not: their holes would too)
bool scene_casts(const DrawState &ds) { return scene_opaque(ds) && !ds.alpha_test; }
// the last pass of the game's own shadow under the characters: a dark shape where a volume marked the target's alpha
bool scene_old_shadow(const DrawState &ds) {
    return !ds.lighting && ds.blend && ds.sf_rgb == 8 && ds.df_rgb == 9 && ds.depth_test && !ds.depth_write &&
           !ds.need_tex[0] && !ds.need_tex[1] && !ds.need_tex[2];
}

// The material maps, one for each texture the scene is drawn with (vk_texmat.h). Made when a texture comes back in a
// later picture: those the game redraws all the time get none.
struct SceneMat {
    const Img *map = nullptr;
    VkSampler sampler = VK_NULL_HANDLE;
    u32 unit = 0;
};
struct SceneMap {
    ImgP map;
    bool done = false;
    u32 seen = 0;
    u64 first = 0, last = 0;
    size_t bytes = 0;
};
constexpr size_t kSceneMatBytes = 128u << 20;
std::unordered_map<u64, SceneMap> &scene_maps = *new std::unordered_map<u64, SceneMap>;
u32 scene_wrap(u32 w) { return w == 2 || w == 6 || w == 7 ? 1u : w == 3 ? 2u : 0u; }  // (as addr_mode)
VkSampler scene_map_sampler(u32 s, u32 t) {
    static VkSampler made[3][3] = {};
    VkSampler &r = made[s][t];
    if (!r) {
        constexpr VkSamplerAddressMode m[3] = {VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_SAMPLER_ADDRESS_MODE_REPEAT,
                                               VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT};
        VkSamplerCreateInfo ci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        ci.magFilter = ci.minFilter = VK_FILTER_LINEAR;
        ci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        ci.maxLod = VK_LOD_CLAMP_NONE;
        ci.addressModeU = m[s], ci.addressModeV = m[t], ci.addressModeW = m[0];
        ci.anisotropyEnable = aniso > 1;
        ci.maxAnisotropy = (float)aniso;
        VK_CHECK(vkCreateSampler(dev, &ci, nullptr, &r));
    }
    return r;
}
const SceneMap *scene_map(const TexUnitState &t) {
    const TexEntry *e = t.face[0];
    if (!e || e->lv.empty() || e->lv[0].data.empty() || e->pack || t.surf) return nullptr;
    const u32 ws = scene_wrap(t.wrap_s), wt = scene_wrap(t.wrap_t);
    SceneMap &m = scene_maps[e->hash * 9 + ws * 3 + wt];
    if (!m.seen++) m.first = flush_no;
    m.last = flush_no;
    if (m.done || m.first == flush_no) return m.map ? &m : nullptr;
    m.done = true;
    VkMatPush p = vk_mat_push(e->lv[0].data.data(), e->w, e->h, e->fmt, scene.mat_light);
    if (p.kind == kVkMatNone) return nullptr;
    p.wrap_s = ws, p.wrap_t = wt;
    u32 levels = 1;
    while (std::max(p.dw, p.dh) >> levels) levels++;
    const size_t bytes = (size_t)p.dw * p.dh * 4 * 4 / 3;
    if (scene.mat_bytes + bytes > kSceneMatBytes)  // (those of other levels make room)
        std::erase_if(scene_maps, [](const auto &o) {
            const bool old = o.second.map && o.second.last + 120 < flush_no;
            if (old) scene.mat_bytes -= o.second.bytes;
            return old;
        });
    if (scene.mat_bytes + bytes > kSceneMatBytes) return nullptr;
    scene.mat_bytes += m.bytes = bytes;
    ImgP src = make_img(e->w, e->h, VK_FORMAT_R8G8B8A8_UNORM, 1, kTexUsage);
    upload_levels(e, 1, *src);
    m.map = make_img(p.dw, p.dh, VK_FORMAT_R8G8B8A8_UNORM, levels, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT);
    VkCommandBuffer cb = rec();
    const VkMatPush whole = p;
    for (u32 l = 0; l < levels; l++) {
        barrier(cb);
        if (l) {
            p.sw = p.dw, p.sh = p.dh;
            p.dw = std::max(whole.dw >> l, 1u), p.dh = std::max(whole.dh >> l, 1u);
        }
        const VkDescriptorImageInfo a{VK_NULL_HANDLE, l ? level_view(*m.map, l - 1) : src->view, VK_IMAGE_LAYOUT_GENERAL},
            b{VK_NULL_HANDLE, level_view(*m.map, l), VK_IMAGE_LAYOUT_GENERAL};
        VkWriteDescriptorSet w[2];
        for (u32 k = 0; k < 2; k++) {
            w[k] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w[k].dstBinding = k;
            w[k].descriptorCount = 1;
            w[k].descriptorType = k ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            w[k].pImageInfo = k ? &b : &a;
        }
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, scene.mat[l ? kVkMatDown : kVkMatMake]);
        vkPushDescriptors(cb, VK_PIPELINE_BIND_POINT_COMPUTE, tf_layout, 0, 2, w);
        vkCmdPushConstants(cb, tf_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof p, &p);
        vkCmdDispatch(cb, (p.dw + 7) / 8, (p.dh + 7) / 8, 1);
    }
    barrier(cb);
    if (g_stats) LOG("gpu vulkan: material map %ux%u of a %ux%u texture, kind %u\n", whole.dw, whole.dh, e->w, e->h, whole.kind);
    return &m;
}
SceneMat scene_material(const DrawState &ds) {
    SceneMat r;
    if (!scene.mats || !(scene.fx & kSceneMats) || !ds.lighting) return r;
    for (u32 k = 0; k < 3; k++) {
        const TexUnitState &t = ds.tex[k];
        if (!ds.need_tex[k] || t.null_tex) continue;
        if (t.type == 3) continue;  // (light, shadows and moss thrown on the surface are not what it is made of)
        if (t.type != 0) break;
        // the first with a map. Where the first texture of all is painted over it (its alpha), it does not count
        if (const SceneMap *m = scene_map(t)) {
            const bool over = k && ds.need_tex[0] && !ds.tex[0].null_tex && ds.tex[0].type == 0;
            r = {m->map.get(), scene_map_sampler(scene_wrap(t.wrap_s), scene_wrap(t.wrap_t)), k | (over ? 4u : 0u)};
            break;
        }
    }
    return r;
}

VkPipeline scene_gfx(const char *vs_src, const char *fs_src, VkFormat color, bool bias) {
    VkShaderModule vs = vs_src ? make_module(compile_glsl(vs_src, shaderc_vertex_shader, "scene vertex shader")) : vs_module;
    VkShaderModule fs = make_module(compile_glsl(fs_src, shaderc_fragment_shader, "scene fragment shader"));
    VkPipeline p = VK_NULL_HANDLE;
    if (vs && fs) {
        VkPipelineShaderStageCreateInfo st[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},
                                                 {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
        st[0].stage = VK_SHADER_STAGE_VERTEX_BIT, st[0].module = vs, st[0].pName = "main";
        st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT, st[1].module = fs, st[1].pName = "main";
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vp.viewportCount = vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.depthClampEnable = VK_TRUE;
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.lineWidth = 1.0f;
        rs.depthBiasEnable = bias;
        rs.depthBiasConstantFactor = 2.0f;
        rs.depthBiasSlopeFactor = 2.0f;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo dss{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        dss.depthTestEnable = dss.depthWriteEnable = VK_TRUE;
        VkPipelineColorBlendAttachmentState ca{};
        ca.colorWriteMask = 0xf;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount = color ? 1 : 0;
        cb.pAttachments = &ca;
        const VkDynamicState dyn[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_CULL_MODE,
                                      VK_DYNAMIC_STATE_FRONT_FACE, VK_DYNAMIC_STATE_DEPTH_COMPARE_OP};
        VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dy.dynamicStateCount = 5;
        dy.pDynamicStates = dyn;
        VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        ri.colorAttachmentCount = cb.attachmentCount;
        ri.pColorAttachmentFormats = &color;
        ri.depthAttachmentFormat = depth_format;
        VkGraphicsPipelineCreateInfo pi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        pi.pNext = &ri;
        pi.stageCount = 2;
        pi.pStages = st;
        pi.pVertexInputState = &vi;
        pi.pInputAssemblyState = &ia;
        pi.pViewportState = &vp;
        pi.pRasterizationState = &rs;
        pi.pMultisampleState = &ms;
        pi.pDepthStencilState = &dss;
        pi.pColorBlendState = &cb;
        pi.pDynamicState = &dy;
        pi.layout = g_layout;
        if (vkCreateGraphicsPipelines(dev, pcache, 1, &pi, nullptr, &p) != VK_SUCCESS) p = VK_NULL_HANDLE;
    }
    if (vs_src && vs) vkDestroyShaderModule(dev, vs, nullptr);
    if (fs) vkDestroyShaderModule(dev, fs, nullptr);
    return p;
}

void scene_init() {
    // GPU_SCENE: the sum of the effects wanted (kScene*), 127 all of them; 0 none, but with GPU_STATS the batch is timed all the same
    const char *e = getenv("GPU_SCENE");
    if (!e && !scene_level()) return;
    const SceneLevel &lv = kSceneLevels[scene_level()];
    scene.fx = e ? (u32)atoi(e) & kSceneAll : lv.fx;
    scene.map_size = std::min(lv.map, props.limits.maxImageDimension2D);
    scene.samples = lv.samples;
    scene.mat_light = lv.mat_light;
    if (g_stats && ts_ok) {
        VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        qi.queryType = VK_QUERY_TYPE_TIMESTAMP;
        qi.queryCount = 5 * 64;
        VK_CHECK(vkCreateQueryPool(dev, &qi, nullptr, &scene.q));
    }
    if (!scene.fx) return;
    auto layout = [&](std::initializer_list<VkDescriptorSetLayoutBinding> b, VkDescriptorSetLayout &dsl, VkPipelineLayout &pl) {
        VkDescriptorSetLayoutCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        ci.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
        ci.bindingCount = (u32)b.size();
        ci.pBindings = b.begin();
        VK_CHECK(vkCreateDescriptorSetLayout(dev, &ci, nullptr, &dsl));
        VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        li.setLayoutCount = 1;
        li.pSetLayouts = &dsl;
        VK_CHECK(vkCreatePipelineLayout(dev, &li, nullptr, &pl));
    };
    constexpr VkShaderStageFlags C = VK_SHADER_STAGE_COMPUTE_BIT;
    layout({{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, C, nullptr},
            {15, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, C, nullptr},
            {16, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, C, nullptr},
            {17, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, C, nullptr},
            {18, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, C, nullptr}},
           scene.setup_dsl, scene.setup_layout);
    layout({{3, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, C, nullptr},
            {4, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, C, nullptr},
            {19, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, C, nullptr},
            {23, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, C, nullptr}},
           scene.contact_dsl, scene.contact_layout);
    layout({{3, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, C, nullptr},
            {4, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, C, nullptr},
            {18, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, C, nullptr}},
           scene.sky_dsl, scene.sky_layout);
    scene.sky = make_kernel(kVkSceneSky, "scene sky", scene.sky_layout);
    scene.mats = tf_ok;
    for (int k = 0; k < kVkMatKernels && scene.mats && (scene.fx & kSceneMats); k++)
        scene.mats = (scene.mat[k] = make_kernel(vk_mat_glsl((VkMatKernel)k), "material map", tf_layout)) != VK_NULL_HANDLE;
    scene.setup = make_kernel(kVkSceneSetup, "scene setup", scene.setup_layout);
    scene.contact = make_kernel(kVkSceneContact, "contact shadows", scene.contact_layout);
    scene.smooth = make_kernel(kVkSceneSmooth, "contact shadows (smoothing)", scene.contact_layout);
    scene.map = scene_gfx(kVkSceneMapVS, kVkSceneMapFS, VK_FORMAT_UNDEFINED, true);
    scene.near = scene_gfx(nullptr, kVkSceneNearFS, VK_FORMAT_R32G32_UINT, false);
    VkSamplerCreateInfo ci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    ci.magFilter = ci.minFilter = VK_FILTER_LINEAR;
    ci.addressModeU = ci.addressModeV = ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    ci.compareEnable = VK_TRUE;
    ci.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    VK_CHECK(vkCreateSampler(dev, &ci, nullptr, &scene.cmp));
    ci.compareEnable = VK_FALSE;
    ci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    ci.maxLod = VK_LOD_CLAMP_NONE;
    VK_CHECK(vkCreateSampler(dev, &ci, nullptr, &scene.linear));
    scene.u = make_buf(sizeof(SceneU), Mem::Device);
    scene.found = make_buf(16, Mem::Readback);
    memset(scene.found->p, 0, 16);
    scene.map_img = make_img(scene.map_size, scene.map_size, depth_format, 1, kDepthUsage);
    scene.ok = scene.setup && scene.contact && scene.smooth && scene.sky && scene.map && scene.near;
    {
        VkCommandBuffer cb = rec();  // (SceneU::sky starts empty)
        vkCmdFillBuffer(cb, scene.u->b, 0, VK_WHOLE_SIZE, 0);
        barrier(cb);
    }
    std::string on;
    const char *const names[] = {"soft shadows", "contact shadows", "light", "outlines", "bounced light", "haze", "glass", "materials"};
    for (u32 i = 0; i < 8; i++)
        if (scene.fx >> i & 1) on += std::string(on.empty() ? " " : ", ") + names[i];
    LOG("gpu vulkan: scene effects %s:%s\n", scene.ok ? "on" : "unavailable", on.c_str());
}

// GPU times: k = 0 starts a batch's, 4 ends it
void scene_stamp(VkCommandBuffer cb, u32 k) {
    if (!scene.timed) return;
    const u32 at = (u32)(scene.qn % 64) * 5;
    if (!k) {
        u64 t[5];
        if (scene.qn >= 64 && vkGetQueryPoolResults(dev, scene.q, at, 5, sizeof t, t, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
            for (int i = 0; i < 4; i++) scene.ms[i] += (t[i + 1] - t[i]) * ts_ns * 1e-6;
            if (++scene.nms == 256) {
                LOG("gpu vulkan: scene, GPU ms a picture: rounding and shadow map %.3f, camera pass %.3f, contacts %.3f, the batch %.3f\n",
                    scene.ms[0] / 256, scene.ms[1] / 256, scene.ms[2] / 256, scene.ms[3] / 256);
                for (double &m : scene.ms) m = 0;
                scene.nms = 0;
            }
        }
        vkCmdResetQueryPool(cb, scene.q, at, 5);
    }
    vkCmdWriteTimestamp2(cb, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, scene.q, at + k);
    if (k == 4) scene.qn++;
}

// GPU_LEVEL is for the places the effects were tuned for, and only level 1-1 is so far. The world map, menus, movies and
// the other levels stay as the game draws them. GPU_SCENE and GPU_ROUND, for tests, hold everywhere.
// The place is told by the files the game reads (g_scene_place: every room of 1-1 is a file of its own, and so are the
// maps, the title and the other levels). A room's file may come while the map is still on the screen: the effects wait
// for the first picture built of 1-1's ground, pipes and towers (hashes of the game's data, as texture packs name them),
// then stay until another place's file. What is in sight says nothing about leaving: parts of 1-1 show 3 of these.
constexpr u64 kPlace11[] = {0x9430540f07f90ebe, 0x81381a65c82b28dd, 0xa786cc0adb99e46d, 0x80ee85714f881df4,
                            0x93e25592fa923615, 0x585d5265903c41b8, 0x2ed5e37247bef4eb, 0x40beb156d6f95126};
constexpr int kPlaceMin = 6;
constexpr float kSceneFade = 1.0f / 20;  // (a picture: they come and go in a third of a second, never at once)
void scene_place(const MBatch &mb) {
    static const bool anywhere = !scene_level() || getenv("GPU_SCENE") || getenv("GPU_ROUND");
    if (anywhere) return;
    static bool in = false;
    static float amount = 0;
    u32 found = 0;
    size_t tris = 0;
    for (const MSeg &seg : mb.segs) {
        if (!seg.ds->lighting) continue;
        tris += seg.count / 3;
        for (int k = 0; k < 3; k++) {
            const TexUnitState &t = seg.ds->tex[k];
            if (!seg.ds->need_tex[k] || t.null_tex || !t.face[0]) continue;
            for (size_t i = 0; i < std::size(kPlace11); i++)
                if (t.face[0]->hash == kPlace11[i]) found |= 1u << i;
        }
    }
    scene.amount = 0;
    if (tris < 200) return;  // (not a scene: interface, or the other screen)
    const int place = g_scene_place.load(std::memory_order_relaxed), seen = std::popcount(found);
    const bool is = place != 0 && (seen >= kPlaceMin || (in && place > 0));
    if (is != in) LOG("gpu vulkan: scene effects %s (%d of %zu textures of level 1-1 in sight)\n", is ? "on: level 1-1" : "off: another place", seen, std::size(kPlace11));
    in = is;
    // (a captured picture tells no place: at once)
    scene.amount = amount = place < 0 ? (float)in : std::clamp(amount + (in ? kSceneFade : -kSceneFade), 0.0f, 1.0f);
}
bool scene_here() { return scene.amount > 0; }

// which draws of the batch the effects are for
void scene_begin(const MBatch &mb) {
    scene.draws.clear();
    scene.balls.clear();
    scene.active = false;
    scene.timed = scene.q && mb.idx.size() >= 1000 * 3;
    if (!scene.ok || !scene.fx || !scene_here()) return;
    u32 tris = 0;
    for (const MSeg &seg : mb.segs)
        if (scene_wants(*seg.ds) && scene.draws.size() < kSceneMax) scene.draws.push_back(&seg), tris += seg.count / 3;
    for (const MSeg &seg : mb.segs)
        if (scene_old_shadow(*seg.ds)) {
            // several characters' volumes may have come together in one: kBall indices each
            constexpr u32 kBall = 144 * 3;
            const u32 each = seg.count % kBall ? seg.count : kBall;
            for (u32 i = 0; i < seg.count && scene.balls.size() < kSceneBalls; i += each)
                scene.balls.push_back({seg.first + i, each, (u32)(&seg - mb.segs.data())});
        }
    scene.active = tris >= 200;
    if (!scene.active) scene.draws.clear();
    scene.share.assign(scene.draws.size(), scene.amount);
}
// is the game's own shadow under the characters replaced?
bool scene_skips(const DrawState &ds) {
    return scene.active && scene.amount >= 0.5f && (scene.fx & kSceneSoft) && scene_old_shadow(ds) && *(volatile float *)scene.found->p != 0;
}
// a draw's place in Scene::on, or -1
s32 scene_index(const MSeg &seg) {
    for (size_t i = 0; i < scene.draws.size(); i++)
        if (scene.draws[i] == &seg) return (s32)i;
    return -1;
}

struct SceneBufs {
    VkDescriptorBufferInfo gv, cv, idx;
};
void scene_write(VkWriteDescriptorSet *w, u32 &n, u32 binding, VkDescriptorType t, const VkDescriptorBufferInfo *b,
                 const VkDescriptorImageInfo *i) {
    w[n] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w[n].dstBinding = binding;
    w[n].descriptorCount = 1;
    w[n].descriptorType = t;
    w[n].pBufferInfo = b;
    w[n++].pImageInfo = i;
}

// everything the batch's draws need, before its pass
void scene_prepare(const RTConfig &rt, u32 H, const MBatch &mb, const SceneBufs &b) {
    if (scene.timed) scene_stamp(rec(), 0);
    round_prepare(b.gv, b.cv, b.idx);
    if (!scene.active) {
        for (u32 k = 1; k < 4 && scene.timed; k++) scene_stamp(rec(), k);
        return;
    }
    const DrawState &d0 = *scene.draws[0]->ds;
    const u32 W = rt.w * S, HH = H * S;
    const Slice in = arena(sizeof(SceneIn));
    SceneIn &I = *(SceneIn *)in.p;
    memset(&I, 0, sizeof I);
    I.view[0] = d0.vp_hw, I.view[1] = d0.vp_hh, I.view[2] = d0.vp_x, I.view[3] = d0.vp_y;
    I.opt[0] = (float)S;
    I.opt[1] = scene.fx & kSceneSoft ? 1.0f : 0.0f;
    I.opt[2] = scene.fx & kSceneContact ? 1.0f : 0.0f;
    I.opt[3] = (float)scene.map_size;
    I.target[0] = (float)rt.h, I.target[1] = (float)rt.w;
    I.fx[0] = scene.fx, I.fx[1] = scene.samples, I.fx[2] = scene.last != nullptr, I.fx[3] = rounding.n >= 2;
    I.n[0] = (u32)scene.draws.size();
    I.n[1] = (u32)scene.balls.size();
    scene.batches++;
    if (scene.batches % 256 == 0) std::erase_if(scene.who, [](const auto &k) { return k.second + 1800 < scene.batches; });
    for (size_t i = 0; i < scene.balls.size(); i++)
        for (int k = 0; k < 3; k++) I.ball[i][k] = scene.balls[i][k];
    for (size_t i = 0; i < scene.draws.size(); i++) {
        const MSeg &s = *scene.draws[i];
        I.seg[i][0] = s.first;
        I.seg[i][1] = s.count;
        I.seg[i][2] = (u32)(&s - mb.segs.data());
        // The game draws its characters after the shadows under them, everything else before. Where one has no shadow (over
        // a hole) it is still the same one
        bool who = false;
        for (const auto &b : scene.balls) who |= I.seg[i][2] > b[2];
        if (who && s.id) scene.who[s.id] = scene.batches;
        if (!who && s.id) who = scene.who.count(s.id) != 0;
        I.seg[i][3] = (u32)who | (u32)lroundf(scene.share[i] * 255) << 1;
        const auto &l = s.ds->light.lights[0];
        for (int k = 0; k < 3; k++) I.dir[i][k] = l.pos[k];
        if (!l.directional) I.dir[i][0] = 0, I.dir[i][1] = 0.87f, I.dir[i][2] = 0.49f;  // (a lamp: from above)
    }
    VkCommandBuffer cb = rec();
    barrier(cb);
    const VkDescriptorBufferInfo ib{in.buf->b, in.off, sizeof(SceneIn)}, ub{scene.u->b, 0, sizeof(SceneU)};
    const VkDescriptorBufferInfo last{dummy_buf->b, 0, VK_WHOLE_SIZE};
    VkWriteDescriptorSet w[8];
    u32 n = 0;
    constexpr VkDescriptorType SB = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, UB = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    scene_write(w, n, 0, UB, &ib, nullptr);
    scene_write(w, n, 15, SB, &b.gv, nullptr);
    scene_write(w, n, 16, SB, &b.cv, nullptr);
    scene_write(w, n, 17, SB, &b.idx, nullptr);
    scene_write(w, n, 18, SB, &ub, nullptr);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, scene.setup);
    vkPushDescriptors(cb, VK_PIPELINE_BIND_POINT_COMPUTE, scene.setup_layout, 0, n, w);
    vkCmdDispatch(cb, 1, 1, 1);
    barrier(cb);
    const VkBufferCopy fc{offsetof(SceneU, light) + 12, 0, 4};
    vkCmdCopyBuffer(cb, scene.u->b, scene.found->b, 1, &fc);

    auto pass = [&](VkPipeline p, u32 pw, u32 ph, const Img *color, const Img &depth, float far, bool flip, auto &&each) {
        VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}, da = ca;
        ca.imageView = color ? color->view : VK_NULL_HANDLE;
        ca.imageLayout = da.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        ca.loadOp = da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        ca.storeOp = da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        da.imageView = depth.view;
        da.clearValue.depthStencil = {far, 0};
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea = {{0, 0}, {pw, ph}};
        ri.layerCount = 1;
        ri.colorAttachmentCount = color ? 1 : 0;
        ri.pColorAttachments = &ca;
        ri.pDepthAttachment = &da;
        vkCmdBeginRendering(cb, &ri);
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
        VkViewport v = {0, 0, (float)pw, (float)ph, 0, 1};
        if (flip) v.y = (float)(rt.h * S), v.height = -v.y;  // (as the batch's own pass: PICA y up)
        const VkRect2D full = {{0, 0}, {pw, ph}};
        vkCmdSetViewport(cb, 0, 1, &v);
        vkCmdSetScissor(cb, 0, 1, &full);
        vkCmdSetFrontFace(cb, VK_FRONT_FACE_COUNTER_CLOCKWISE);
        vkCmdSetCullMode(cb, VK_CULL_MODE_NONE);
        vkCmdSetDepthCompareOp(cb, far == 0 ? VK_COMPARE_OP_GREATER_OR_EQUAL : VK_COMPARE_OP_LESS_OR_EQUAL);
        auto vertices = [&](bool round) {  // the game's, or the finer ones of its rounded models
            const VkDescriptorBufferInfo rv = round ? round_verts() : b.gv, ri = round ? round_ids() : b.idx;
            n = 0;
            scene_write(w, n, 15, SB, &rv, nullptr);
            scene_write(w, n, 16, SB, &b.cv, nullptr);
            scene_write(w, n, 17, SB, &ri, nullptr);
            scene_write(w, n, 18, SB, &last, nullptr);
            scene_write(w, n, 19, UB, &ub, nullptr);
            vkPushDescriptors(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, g_layout, 0, n, w);
        };
        vertices(false);
        bool rounded = false;
        for (u32 i = 0; i < scene.draws.size(); i++) {
            const DrawState &ds = *scene.draws[i]->ds;
            if (!scene_casts(ds) || !each(ds)) continue;
            const VsDraw vd = {{(float)rt.w, (float)rt.h, ds.depth_scale, ds.depth_offset},
                               {ds.vp_hw, ds.vp_hh, ds.vp_x, ds.vp_y},
                               {ds.clip[0], ds.clip[1], ds.clip[2], ds.clip[3]},
                               {(u32)ds.clip_enable, 0, 0, i}};
            const u32 fp[4] = {i, 0, 0, 0};
            vkCmdPushConstants(cb, g_layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof vd, &vd);
            vkCmdPushConstants(cb, g_layout, VK_SHADER_STAGE_FRAGMENT_BIT, sizeof vd, sizeof fp, fp);
            const RoundPush *rd = round_draw(*scene.draws[i]);
            if ((rd != nullptr) != rounded) vertices(rounded = rd != nullptr);
            if (rd) vkCmdDraw(cb, rd->tris * 3 * rd->n * rd->n, 1, rd->to, 0);
            else vkCmdDraw(cb, scene.draws[i]->count, 1, scene.draws[i]->first, 0);
        }
        vkCmdEndRendering(cb);
    };
    if (scene.fx & kSceneSoft)
        pass(scene.map, scene.map_size, scene.map_size, nullptr, *scene.map_img, 1.0f, false, [](const DrawState &) { return true; });
    scene_stamp(cb, 1);
    if (!scene.near_img || scene.near_img->w != W || scene.near_img->h != HH) {
        scene.near_img = make_img(W, HH, VK_FORMAT_R32G32_UINT, 1, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        scene.near_depth = make_img(W, HH, depth_format, 1, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
        for (ImgP *i : {&scene.ao, &scene.ao2})
            *i = make_img(W, HH, VK_FORMAT_R16G16B16A16_SFLOAT, 1, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    }
    if (scene.fx & ~kSceneSoft) {
        const bool rev = d0.depth_func == 6 || d0.depth_func == 7;  // (depth growing towards the camera)
        pass(scene.near, W, HH, scene.near_img.get(), *scene.near_depth, rev ? 0.0f : 1.0f, true, [&](const DrawState &ds) {
            u32 sc[4];
            if (!scissor_rect(ds, rt, S, sc)) return false;
            const VkRect2D r = {{(s32)sc[0], (s32)sc[1]}, {sc[2], sc[3]}};
            vkCmdSetScissor(cb, 0, 1, &r);
            vkCmdSetCullMode(cb, ds.cull == 1 ? VK_CULL_MODE_FRONT_BIT : ds.cull == 2 ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE);
            return true;
        });
        barrier(cb);
    }
    scene_stamp(cb, 2);
    if (scene.fx & kSceneContact) {
        auto run = [&](VkPipeline p, const Img &from, const Img &to) {
            const VkDescriptorImageInfo a{VK_NULL_HANDLE, scene.near_img->view, VK_IMAGE_LAYOUT_GENERAL},
                f{VK_NULL_HANDLE, from.view, VK_IMAGE_LAYOUT_GENERAL}, t{VK_NULL_HANDLE, to.view, VK_IMAGE_LAYOUT_GENERAL};
            n = 0;
            scene_write(w, n, 3, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, nullptr, &a);
            scene_write(w, n, 4, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, nullptr, &f);
            scene_write(w, n, 19, UB, &ub, nullptr);
            scene_write(w, n, 23, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, nullptr, &t);
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, p);
            vkPushDescriptors(cb, VK_PIPELINE_BIND_POINT_COMPUTE, scene.contact_layout, 0, n, w);
            vkCmdDispatch(cb, (W + 7) / 8, (HH + 7) / 8, 1);
            barrier(cb);
        };
        run(scene.contact, *scene.ao2, *scene.ao);
        run(scene.smooth, *scene.ao, *scene.ao2);
    }
    scene_stamp(cb, 3);
}
// the picture is drawn: what the next one's lights take from it
void scene_end(const Img &pic) {
    if (scene.active && (scene.fx & kSceneRich)) {
        const u32 w = std::max(pic.w / 4, 1u), h = std::max(pic.h / 4, 1u), levels = 7;
        if (!scene.last || scene.last->w != w || scene.last->h != h)
            scene.last = make_img(w, h, VK_FORMAT_R8G8B8A8_UNORM, levels, kTexUsage | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        VkCommandBuffer cb = rec();
        const auto shrink = [&](const Img &from, u32 fl, u32 fw, u32 fh, u32 tl, u32 tw, u32 th) {
            barrier(cb);
            VkImageBlit b{};
            b.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, fl, 0, 1};
            b.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, tl, 0, 1};
            b.srcOffsets[1] = {(s32)fw, (s32)fh, 1};
            b.dstOffsets[1] = {(s32)tw, (s32)th, 1};
            vkCmdBlitImage(cb, from.img, VK_IMAGE_LAYOUT_GENERAL, scene.last->img, VK_IMAGE_LAYOUT_GENERAL, 1, &b, VK_FILTER_LINEAR);
        };
        shrink(pic, 0, pic.w, pic.h, 0, w, h);
        for (u32 l = 1; l < levels; l++)
            shrink(*scene.last, l - 1, std::max(w >> (l - 1), 1u), std::max(h >> (l - 1), 1u), l, std::max(w >> l, 1u), std::max(h >> l, 1u));
        barrier(cb);
        const VkDescriptorImageInfo a{VK_NULL_HANDLE, scene.near_img->view, VK_IMAGE_LAYOUT_GENERAL},
            f{VK_NULL_HANDLE, scene.last->view, VK_IMAGE_LAYOUT_GENERAL};
        const VkDescriptorBufferInfo ub{scene.u->b, 0, sizeof(SceneU)};
        VkWriteDescriptorSet ws[3];
        u32 n = 0;
        scene_write(ws, n, 3, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, nullptr, &a);
        scene_write(ws, n, 4, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, nullptr, &f);
        scene_write(ws, n, 18, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &ub, nullptr);
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, scene.sky);
        vkPushDescriptors(cb, VK_PIPELINE_BIND_POINT_COMPUTE, scene.sky_layout, 0, n, ws);
        vkCmdDispatch(cb, 1, 1, 1);
        barrier(cb);
    }
    if (scene.timed) scene_stamp(rec(), 4);
}

// The fragment shaders with the effects, beside the game's own (which draw meanwhile, while these compile).
VkPipeline build_pipeline(const DrawState &ds, bool with_scene);
std::unordered_map<std::string, std::unique_ptr<Pipe>> &scene_pipes = *new std::unordered_map<std::string, std::unique_ptr<Pipe>>;
std::deque<std::pair<Pipe *, std::string>> &scene_queue = *new std::deque<std::pair<Pipe *, std::string>>;
void scene_worker() {
    name_thread("vk-scene-progs");
    std::unique_lock<std::mutex> lk(pipe_mtx);
    for (;;) {
        pipe_cv.wait(lk, [] { return !scene_queue.empty(); });
        auto job = std::move(scene_queue.front());
        scene_queue.pop_front();
        lk.unlock();
        const VkPipeline ps = build_pipeline(decode_key(job.second), true);
        lk.lock();
        job.first->ps = ps;
        job.first->state = 2;
    }
}
std::unordered_map<const Pipe *, u64> scene_late;  // shaders some draw had to wait for: the batch they came in
VkPipeline scene_pipeline(const DrawState &ds, float &share) {
    const std::string key = fs_key(ds);
    std::unique_lock<std::mutex> lk(pipe_mtx);
    auto &p = scene_pipes[key];
    if (!p) {
        p = std::make_unique<Pipe>();
        if (sync_shaders) {
            lk.unlock();
            const VkPipeline ps = build_pipeline(ds, true);
            lk.lock();
            p->ps = ps;
            p->state = 2;
        } else {
            static bool started = false;
            if (!started) std::thread(scene_worker).detach();
            started = true;
            scene_queue.emplace_back(p.get(), key);
            pipe_cv.notify_all();
        }
    }
    if (p->state != 2) {
        scene_late[p.get()] = 0;
        return VK_NULL_HANDLE;
    }
    // drawn without the effects until now: they come little by little
    if (const auto l = scene_late.find(p.get()); l != scene_late.end()) {
        if (!l->second) l->second = scene.batches;
        const float t = (scene.batches - l->second + 1) * kSceneFade;
        if (t < 1) share *= t;
        else scene_late.erase(l);
    }
    return p->ps;
}
