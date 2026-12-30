// Model rounding (PlanetPort, a trial): the pipes and the light bulbs of Kirby: Planet Robobot's first level drawn with
// more triangles, along the curve their own normals describe. Part of vulkan.cpp, which includes it before vk_scene.inl;
// the shader is in vk_round_shaders.h.
//
// Nothing of the game is replaced: after its vertex programs ran, a compute shader makes the finer triangles from their
// output, in the same layout. The draw, the shadow map and the camera pass then all read those instead, so outline,
// shadows and depth agree. Off (the default: GPU_ROUND unset or below 2), nothing here runs.
struct RoundModel {
    u64 tex;        // hash of the draw's first texture
    u32 sf, df;     // its blending
    float umin;     // the part of the texture the models use (others share the draw)
    float reach;    // sides longer than this run along a straight pipe
};
constexpr RoundModel kRoundModels[] = {
    {0x93e25592fa923615ull, 1, 0, 0.62f, 2.5f},  // pipes (not the biscuits and sprouts drawn with them)
    {0xe97c5d3bffcf9638ull, 6, 7, -1e9f, 1e9f},  // light bulbs: the glass of the big ones...
    {0x2ed5e37247bef4ebull, 1, 1, -1e9f, 1e9f},  // ...its reflections...
    {0x2ed5e37247bef4ebull, 6, 7, -1e9f, 1e9f},  // ...and the small ones
};
struct RoundPush {
    u32 first, tris, to, n;
    float umin, reach;
    u32 boxes, pass;
};
struct {
    u32 n = 0;  // triangles a side
    VkDescriptorSetLayout dsl;
    VkPipelineLayout layout;
    VkPipeline pipe = VK_NULL_HANDLE;
    BufP verts, ids;                 // the finer vertices; 0, 1, 2... (the vertex shader's index buffer for them)
    BufP near;                       // for the shader's search of neighbours (vec4)
    std::map<const MSeg *, RoundPush> draws;  // the batch's
    u32 count = 0, before = 0;       // vertices
    u32 nears = 0;
} rounding;

void round_init() {
    const char *e = getenv("GPU_ROUND");
    const int n = e ? std::clamp(atoi(e), 0, 8) : 0;
    if (n < 2) return;
    VkDescriptorSetLayoutBinding b[5];
    for (u32 i = 0; i < 5; i++) b[i] = {15 + i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    ci.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
    ci.bindingCount = 5;
    ci.pBindings = b;
    VK_CHECK(vkCreateDescriptorSetLayout(dev, &ci, nullptr, &rounding.dsl));
    const VkPushConstantRange pr{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(RoundPush)};
    VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    li.setLayoutCount = 1;
    li.pSetLayouts = &rounding.dsl;
    li.pushConstantRangeCount = 1;
    li.pPushConstantRanges = &pr;
    VK_CHECK(vkCreatePipelineLayout(dev, &li, nullptr, &rounding.layout));
    rounding.pipe = make_kernel(kVkRoundGLSL, "model rounding", rounding.layout);
    if (rounding.pipe) rounding.n = (u32)n;
    LOG("gpu vulkan: model rounding %s, %u triangles for one\n", rounding.pipe ? "on" : "unavailable", rounding.n * rounding.n);
}

// which draws of the batch it is for
void round_begin(const MBatch &mb) {
    rounding.draws.clear();
    rounding.count = rounding.before = rounding.nears = 0;
    if (!rounding.n) return;
    for (const MSeg &seg : mb.segs) {
        const DrawState &ds = *seg.ds;
        if (!ds.lighting || !ds.blend || !ds.need_tex[0] || ds.tex[0].surf || !ds.tex[0].face[0] || ds.skip) continue;
        for (const RoundModel &r : kRoundModels) {
            if (ds.tex[0].face[0]->hash != r.tex || ds.sf_rgb != r.sf || ds.df_rgb != r.df) continue;
            rounding.draws[&seg] = {seg.first, seg.count / 3, rounding.count, rounding.n, r.umin, r.reach, rounding.nears, 0};
            rounding.nears += 3 + (seg.count / 3 + 31) / 32 * 2 + seg.count;
            rounding.count += seg.count * rounding.n * rounding.n;
            rounding.before += seg.count;
            break;
        }
    }
    if (rounding.count && (!rounding.ids || rounding.ids->size < (size_t)rounding.count * 4)) {
        ensure_buffer(rounding.ids, (size_t)rounding.count * 4, Mem::Upload);
        for (size_t i = 0; i < rounding.ids->size / 4; i++) ((u32 *)rounding.ids->p)[i] = (u32)i;
        rounding.ids->flush();
    }
}
const RoundPush *round_draw(const MSeg &seg) {
    const auto it = rounding.draws.find(&seg);
    return it == rounding.draws.end() ? nullptr : &it->second;
}
VkDescriptorBufferInfo round_verts() { return {rounding.verts->b, 0, VK_WHOLE_SIZE}; }
VkDescriptorBufferInfo round_ids() { return {rounding.ids->b, 0, VK_WHOLE_SIZE}; }

// the finer triangles, before anything draws them
void round_prepare(const VkDescriptorBufferInfo &gv, const VkDescriptorBufferInfo &cv, const VkDescriptorBufferInfo &idx) {
    if (rounding.draws.empty()) return;
    ensure_buffer(rounding.verts, (size_t)rounding.count * sizeof(OutVertex), Mem::Device);
    ensure_buffer(rounding.near, (size_t)rounding.nears * 16, Mem::Device);
    VkCommandBuffer cb = rec();
    barrier(cb);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, rounding.pipe);
    const VkDescriptorBufferInfo out = round_verts(), nr{rounding.near->b, 0, VK_WHOLE_SIZE}, *bi[5] = {&gv, &cv, &idx, &out, &nr};
    VkWriteDescriptorSet w[5];
    for (u32 i = 0; i < 5; i++) {
        w[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w[i].dstBinding = 15 + i;
        w[i].descriptorCount = 1;
        w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        w[i].pBufferInfo = bi[i];
    }
    vkPushDescriptors(cb, VK_PIPELINE_BIND_POINT_COMPUTE, rounding.layout, 0, 5, w);
    for (u32 pass = 0; pass < 2; pass++) {
        for (auto &d : rounding.draws) {
            d.second.pass = pass;
            vkCmdPushConstants(cb, rounding.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(RoundPush), &d.second);
            vkCmdDispatch(cb, (d.second.tris + 31) / 32, 1, 1);
        }
        barrier(cb);
    }
    if (static bool said = false; g_stats && !said) {
        said = true;
        LOG("gpu vulkan: model rounding: %u triangles become %u in this picture\n", rounding.before / 3, rounding.count / 3);
    }
}
