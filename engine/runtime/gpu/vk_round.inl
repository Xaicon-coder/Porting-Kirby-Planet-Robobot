// Model rounding (PlanetPort, a trial): the scene's lit models drawn with more triangles, along the curve their own normals
// describe. Part of vulkan.cpp, which includes it before vk_scene.inl; the shader, and what it rounds, is in
// vk_round_shaders.h.
//
// Nothing of the game is replaced: after its vertex programs ran, a compute shader makes the finer triangles from their
// output, in the same layout. The draw, the shadow map and the camera pass then all read those instead, so outline,
// shadows and depth agree. Off (the default: GPU_ROUND unset or below 2, no GPU_LEVEL), nothing here runs.
constexpr u32 kRoundMin = 8;              // triangles: fewer are cards and glows
constexpr u32 kRoundHist = 1u << 20;      // (interpolation) vertices kept per picture
bool round_wanted(const DrawState &ds) {
    return ds.lighting && ds.need_shade && ds.depth_test && !ds.skip && !ds.shadow_mode && !ds.gas;
}
struct RoundPush {
    u32 first, tris, to, n;
    u32 tables, keep;
};
struct {
    u32 n = 0;  // triangles a side
    VkDescriptorSetLayout dsl;
    VkPipelineLayout layout;
    VkPipeline pipe[3] = {};         // the shader's passes
    BufP verts, ids;                 // the finer vertices; 0, 1, 2... (the vertex shader's index buffer for them)
    BufP near;                       // for the shader's search of neighbours (vec4)
    std::map<const MSeg *, RoundPush> draws;  // the batch's
    u32 count = 0, before = 0;       // vertices
    u32 nears = 0;
    // what touches what in each draw, by which vertices it is (MSeg::id): found once
    struct Links {
        BufP b;
        u64 used = 0;  // the last batch that had it
    };
    std::map<std::pair<u64, u32>, Links> links;
    std::map<const MSeg *, std::pair<Links *, bool>> link_of;  // the batch's, and whether they are still to be found
    u64 batches = 0;
    Hist past[2];                    // (interpolation) the finer vertices of the picture being drawn, and of the last one
} rounding;

void round_init() {
    const char *e = getenv("GPU_ROUND");
    const int n = e ? std::clamp(atoi(e), 0, 8) : (int)scene_round();
    if (n < 2) return;
    VkDescriptorSetLayoutBinding b[7];
    for (u32 i = 0; i < 7; i++) b[i] = {15 + i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    ci.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
    ci.bindingCount = 7;
    ci.pBindings = b;
    VK_CHECK(vkCreateDescriptorSetLayout(dev, &ci, nullptr, &rounding.dsl));
    const VkPushConstantRange pr{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(RoundPush)};
    VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    li.setLayoutCount = 1;
    li.pSetLayouts = &rounding.dsl;
    li.pushConstantRangeCount = 1;
    li.pPushConstantRanges = &pr;
    VK_CHECK(vkCreatePipelineLayout(dev, &li, nullptr, &rounding.layout));
    bool ok = true;
    for (int p = 0; p < 3; p++) {
        const std::string src = "#version 450\n#define PASS " + std::to_string(p) + "\n" + kVkRoundGLSL;
        ok &= (rounding.pipe[p] = make_kernel(src.c_str(), "model rounding", rounding.layout)) != VK_NULL_HANDLE;
    }
    if (ok) rounding.n = (u32)n;
    LOG("gpu vulkan: model rounding %s, %u triangles for one\n", ok ? "on" : "unavailable", rounding.n * rounding.n);
}

// which draws of the batch it is for
void round_begin(const MBatch &mb) {
    rounding.draws.clear();
    rounding.link_of.clear();
    rounding.count = rounding.before = rounding.nears = 0;
    if (!rounding.n || !scene_place(mb)) return;
    for (const MSeg &seg : mb.segs) {
        if (!round_wanted(*seg.ds) || seg.count < kRoundMin * 3) continue;
        rounding.draws[&seg] = {seg.first, seg.count / 3, rounding.count, rounding.n, rounding.nears, ~0u};
        rounding.nears += 3 + (seg.count / 3 + 31) / 32 * 2 + seg.count;
        rounding.count += seg.count * rounding.n * rounding.n;
        rounding.before += seg.count;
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
// (interpolation) keeps this draw's finer vertices for the next picture, and finds the last one's: true, and where, when
// it had this draw
bool round_moves(const MSeg &seg, const HistKey &key, u32 &from) {
    RoundPush &d = rounding.draws.at(&seg);
    Hist &now = rounding.past[0], &last = rounding.past[1];
    const u32 n = d.tris * 3 * d.n * d.n;
    if (now.used + n > kRoundHist) return false;
    if (!now.verts) now.verts = make_buf((size_t)kRoundHist * 16, Mem::Device);
    d.keep = now.used;
    now.used += n;
    std::vector<u32> &k = now.draws[key];
    const auto it = last.draws.find(key);
    const bool had = last.verts && it != last.draws.end() && k.size() < it->second.size();
    if (had) from = it->second[k.size()] - d.to;
    k.push_back(d.keep);
    return had;
}
void round_next_picture() {
    if (!rounding.n) return;
    std::swap(rounding.past[0], rounding.past[1]);
    rounding.past[0].used = 0;
    rounding.past[0].draws.clear();
}
void round_forget() {
    for (Hist &h : rounding.past) h = Hist{};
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
    const VkDescriptorBufferInfo out = round_verts(), nr{rounding.near->b, 0, VK_WHOLE_SIZE},
                                 now{rounding.past[0].verts ? rounding.past[0].verts->b : dummy_buf->b, 0, VK_WHOLE_SIZE},
                                 *bi[6] = {&gv, &cv, &idx, &out, &nr, &now};
    VkWriteDescriptorSet w[7];
    for (u32 i = 0; i < 7; i++) {
        w[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w[i].dstBinding = 15 + i;
        w[i].descriptorCount = 1;
        w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        if (i < 6) w[i].pBufferInfo = bi[i];
    }
    rounding.batches++;
    u32 looked = 0;
    u64 unknown = 0;
    for (const auto &d : rounding.draws) {
        // (one not known has its own place and is looked at every time; a model drawn twice needs it once)
        const u64 id = d.first->id;
        auto &l = id ? rounding.links[{id, d.first->count}] : rounding.links[{++unknown, d.first->count | 1u << 31}];
        const bool fresh = !l.b || !id;
        if (!l.b) l.b = make_buf((size_t)d.second.tris * 40, Mem::Device);
        l.used = rounding.batches;
        rounding.link_of[d.first] = {&l, fresh};
        looked += fresh;
    }
    if (rounding.batches % 256 == 0)
        std::erase_if(rounding.links, [](const auto &l) { return l.second.used + 1024 < rounding.batches; });
    for (u32 pass = 0; pass < 3; pass++) {
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, rounding.pipe[pass]);
        for (const auto &d : rounding.draws) {
            const auto &[links, fresh] = rounding.link_of[d.first];
            if (pass == 1 && !fresh) continue;
            const VkDescriptorBufferInfo lk{links->b->b, 0, VK_WHOLE_SIZE};
            w[6].pBufferInfo = &lk;
            vkPushDescriptors(cb, VK_PIPELINE_BIND_POINT_COMPUTE, rounding.layout, 0, 7, w);
            vkCmdPushConstants(cb, rounding.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(RoundPush), &d.second);
            vkCmdDispatch(cb, (d.second.tris + 31) / 32, 1, 1);
        }
        barrier(cb);
    }
    if (static u32 said = 0; g_stats && looked && said < 64) {
        said++;
        LOG("gpu vulkan: model rounding: %u triangles become %u in this picture, %u of %zu draws new\n", rounding.before / 3,
            rounding.count / 3, looked, rounding.draws.size());
    }
}
