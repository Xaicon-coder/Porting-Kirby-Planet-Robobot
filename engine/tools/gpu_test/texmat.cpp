// texmat                                   checks of the material maps (runtime/gpu/vk_texmat.h) on made-up textures
// texmat <in.raw> <w> <h> <out.raw> [light]   the map of a decoded RGBA8 texture, level 0; prints its kind and the time
#include <vulkan/vulkan.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <shaderc/shaderc.hpp>
#include <string>
#include <vector>

#include "gpu/vk_texmat.h"
using namespace gpu;

#define VK(x) do { if ((x) != VK_SUCCESS) { printf("failed: %s\n", #x); exit(2); } } while (0)
static VkDevice dev;
static VkPhysicalDevice phys;
static VkQueue queue;
static VkCommandPool pool;
static VkDescriptorSetLayout set_layout;
static VkPipelineLayout layout;
static VkDescriptorPool sets;
static VkPipeline pipes[kVkMatKernels];
static VkQueryPool times;
static float tick;

static VkDeviceMemory memory(VkMemoryRequirements r, VkMemoryPropertyFlags want) {
    VkPhysicalDeviceMemoryProperties p;
    vkGetPhysicalDeviceMemoryProperties(phys, &p);
    u32 i = 0;
    while (i < p.memoryTypeCount && !((r.memoryTypeBits >> i & 1) && (p.memoryTypes[i].propertyFlags & want) == want)) i++;
    VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, r.size, i};
    VkDeviceMemory m;
    VK(vkAllocateMemory(dev, &a, nullptr, &m));
    return m;
}
static void open() {
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ic{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ic.pApplicationInfo = &app;
    VkInstance inst;
    VK(vkCreateInstance(&ic, nullptr, &inst));
    u32 n = 8;
    VkPhysicalDevice all[8];
    vkEnumeratePhysicalDevices(inst, &n, all);
    if (!n) printf("no Vulkan device\n"), exit(2);
    phys = all[0];
    VkPhysicalDeviceProperties pr;
    for (u32 i = 0; i < n; i++) {
        vkGetPhysicalDeviceProperties(all[i], &pr);
        if (pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) phys = all[i];
    }
    vkGetPhysicalDeviceProperties(phys, &pr);
    tick = pr.limits.timestampPeriod;
    n = 32;
    VkQueueFamilyProperties q[32];
    vkGetPhysicalDeviceQueueFamilyProperties(phys, &n, q);
    u32 fam = 0;
    while (!((q[fam].queueFlags & VK_QUEUE_COMPUTE_BIT) && (q[fam].queueFlags & VK_QUEUE_GRAPHICS_BIT))) fam++;
    const float one = 1;
    VkDeviceQueueCreateInfo qc{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, fam, 1, &one};
    VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dc.queueCreateInfoCount = 1, dc.pQueueCreateInfos = &qc;
    VK(vkCreateDevice(phys, &dc, nullptr, &dev));
    vkGetDeviceQueue(dev, fam, 0, &queue);
    VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, 0, fam};
    VK(vkCreateCommandPool(dev, &pc, nullptr, &pool));
    const VkDescriptorSetLayoutBinding b[2] = {{0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT}, {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT}};
    VkDescriptorSetLayoutCreateInfo sl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0, 2, b};
    VK(vkCreateDescriptorSetLayout(dev, &sl, nullptr, &set_layout));
    const VkPushConstantRange pushed{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(VkMatPush)};
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, 1, &set_layout, 1, &pushed};
    VK(vkCreatePipelineLayout(dev, &pl, nullptr, &layout));
    const VkDescriptorPoolSize ps[2] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1024}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1024}};
    VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, 0, 1024, 2, ps};
    VK(vkCreateDescriptorPool(dev, &dp, nullptr, &sets));
    VkQueryPoolCreateInfo qp{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, nullptr, 0, VK_QUERY_TYPE_TIMESTAMP, 2};
    VK(vkCreateQueryPool(dev, &qp, nullptr, &times));
    shaderc::Compiler comp;
    shaderc::CompileOptions opt;
    opt.SetTargetEnvironment(shaderc_target_env_vulkan, shaderc_env_version_vulkan_1_3);
    for (int k = 0; k < kVkMatKernels; k++) {
        const auto r = comp.CompileGlslToSpv(vk_mat_glsl((VkMatKernel)k), shaderc_compute_shader, "map", opt);
        if (r.GetCompilationStatus() != shaderc_compilation_status_success) printf("%s\n", r.GetErrorMessage().c_str()), exit(2);
        const std::vector<u32> code(r.cbegin(), r.cend());
        VkShaderModuleCreateInfo mc{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0, code.size() * 4, code.data()};
        VkComputePipelineCreateInfo cc{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        cc.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        cc.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT, cc.stage.pName = "main", cc.layout = layout;
        VK(vkCreateShaderModule(dev, &mc, nullptr, &cc.stage.module));
        VK(vkCreateComputePipelines(dev, VK_NULL_HANDLE, 1, &cc, nullptr, &pipes[k]));
    }
    // the helper for the fragment shader compiles too
    const std::string fs = std::string("#version 450\nlayout(location=0) in vec3 p; layout(location=1) in vec2 uv; layout(location=0) out vec4 o;\n") +
                           vk_mat_normal_glsl() + "void main() { o = vec4(mat_normal(vec3(0, 0, 1), p, uv, vec4(0.6, 0.4, 1, 0)), 1); }";
    const auto r = comp.CompileGlslToSpv(fs, shaderc_fragment_shader, "normal", opt);
    if (r.GetCompilationStatus() != shaderc_compilation_status_success) printf("%s\n", r.GetErrorMessage().c_str()), exit(2);
}
struct Img { VkImage i; VkImageView v; };
static Img image(u32 w, u32 h) {
    VkImageCreateInfo c{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    c.imageType = VK_IMAGE_TYPE_2D, c.format = VK_FORMAT_R8G8B8A8_UNORM, c.extent = {w, h, 1}, c.mipLevels = c.arrayLayers = 1, c.samples = VK_SAMPLE_COUNT_1_BIT;
    c.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    Img m;
    VK(vkCreateImage(dev, &c, nullptr, &m.i));
    VkMemoryRequirements r;
    vkGetImageMemoryRequirements(dev, m.i, &r);
    VK(vkBindImageMemory(dev, m.i, memory(r, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT), 0));
    VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, nullptr, 0, m.i, VK_IMAGE_VIEW_TYPE_2D, c.format, {}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    VK(vkCreateImageView(dev, &v, nullptr, &m.v));
    return m;
}
// runs a kernel; ms: its time on the GPU
static std::vector<u32> run(VkMatKernel k, const std::vector<u32> &in, const VkMatPush &p, double *ms = nullptr) {
    const size_t bytes = std::max(in.size(), (size_t)p.dw * p.dh) * 4;
    VkBufferCreateInfo bc{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, nullptr, 0, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT};
    VkBuffer buf;
    VK(vkCreateBuffer(dev, &bc, nullptr, &buf));
    VkMemoryRequirements r;
    vkGetBufferMemoryRequirements(dev, buf, &r);
    const VkDeviceMemory mem = memory(r, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VK(vkBindBufferMemory(dev, buf, mem, 0));
    void *at;
    VK(vkMapMemory(dev, mem, 0, VK_WHOLE_SIZE, 0, &at));
    memcpy(at, in.data(), in.size() * 4);
    const Img a = image(p.sw, p.sh), b = image(p.dw, p.dh);
    VkDescriptorSetAllocateInfo sa{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, sets, 1, &set_layout};
    VkDescriptorSet set;
    VK(vkAllocateDescriptorSets(dev, &sa, &set));
    const VkDescriptorImageInfo ii[2] = {{VK_NULL_HANDLE, a.v, VK_IMAGE_LAYOUT_GENERAL}, {VK_NULL_HANDLE, b.v, VK_IMAGE_LAYOUT_GENERAL}};
    VkWriteDescriptorSet wr[2] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 0, 0, 1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &ii[0]},
                                  {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 1, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &ii[1]}};
    vkUpdateDescriptorSets(dev, 2, wr, 0, nullptr);
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
    VkCommandBuffer cb;
    VK(vkAllocateCommandBuffers(dev, &ca, &cb));
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    VK(vkBeginCommandBuffer(cb, &bi));
    const auto wait = [&] {
        VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &m, 0, nullptr, 0, nullptr);
    };
    for (VkImage i : {a.i, b.i}) {
        VkImageMemoryBarrier m{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr, 0, VK_ACCESS_MEMORY_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                               VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, i, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &m);
    }
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {p.sw, p.sh, 1};
    vkCmdCopyBufferToImage(cb, buf, a.i, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
    wait();
    vkCmdResetQueryPool(cb, times, 0, 2);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipes[k]);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &set, 0, nullptr);
    vkCmdPushConstants(cb, layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof p, &p);
    vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, times, 0);
    vkCmdDispatch(cb, (p.dw + 7) / 8, (p.dh + 7) / 8, 1);
    vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, times, 1);
    wait();
    c.imageExtent = {p.dw, p.dh, 1};
    vkCmdCopyImageToBuffer(cb, b.i, VK_IMAGE_LAYOUT_GENERAL, buf, 1, &c);
    VK(vkEndCommandBuffer(cb));
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1, si.pCommandBuffers = &cb;
    VK(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
    VK(vkQueueWaitIdle(queue));
    u64 t[2];
    VK(vkGetQueryPoolResults(dev, times, 0, 2, sizeof t, t, 8, VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT));
    if (ms) *ms = (t[1] - t[0]) * tick * 1e-6;
    const std::vector<u32> out((u32 *)at, (u32 *)at + (size_t)p.dw * p.dh);
    return out;
}

static int checks, failures;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL line %d: %s: ", __LINE__, #c); printf(__VA_ARGS__); printf("\n"); } } while (0)
struct Mean { double x = 0, y = 0, rough = 0, metal = 0, tilt = 0; };
static Mean mean(const std::vector<u32> &m, u32 w, u32 x0, u32 y0, u32 x1, u32 y1) {
    Mean r;
    for (u32 y = y0; y < y1; y++)
        for (u32 x = x0; x < x1; x++) {
            const u32 c = m[y * w + x];
            const double a = ((int)(c & 255) - 128) / 127.0, b = ((int)(c >> 8 & 255) - 128) / 127.0;
            r.x += a, r.y += b, r.rough += (c >> 16 & 255) / 255.0, r.metal += (c >> 24) / 255.0, r.tilt += sqrt(a * a + b * b);
        }
    const double n = (x1 - x0) * (y1 - y0);
    return {r.x / n, r.y / n, r.rough / n, r.metal / n, r.tilt / n};
}
static int test() {
    u32 seed = 1;
    const auto grain = [&] { return (int)((seed = seed * 1103515245 + 12345) >> 16 & 31) - 16; };
    const auto px = [](int r, int g, int b, int a) { return (u32)r | (u32)g << 8 | (u32)b << 16 | (u32)a << 24; };
    std::vector<u32> t(64 * 64);
    // copper above, soil below, as the game has them: the shine in the alpha
    for (u32 i = 0; i < 4096; i++) t[i] = i < 2048 ? px(190, 100, 40, 120) : px(90 + grain(), 40 + grain(), 25, 0);
    VkMatPush p = vk_mat_push(t.data(), 64, 64, 0, false);
    CHECK(p.kind == kVkMatMixed && p.dw == 128 && p.dh == 128, "kind %u, %ux%u", p.kind, p.dw, p.dh);
    auto m = run(kVkMatMake, t, p);
    const Mean copper = mean(m, 128, 20, 20, 108, 44), soil = mean(m, 128, 20, 84, 108, 108);
    CHECK(copper.metal > 0.9 && soil.metal < 0.02, "metal %.2f, %.2f", copper.metal, soil.metal);
    CHECK(copper.rough < 0.45 && soil.rough > 0.85, "roughness %.2f, %.2f", copper.rough, soil.rough);
    CHECK(copper.tilt < 0.01 && soil.tilt > 0.03 && soil.tilt < 0.4, "relief %.3f, %.3f", copper.tilt, soil.tilt);
    u32 grey = 0;
    for (u32 c : m) grey += (c & 0xffff) == 0x8080;
    CHECK(grey > 5000, "flat surfaces are not exactly flat: %u", grey);
    const VkMatPush light = vk_mat_push(t.data(), 64, 64, 0, true);
    CHECK(light.dw == 64 && light.kind == p.kind, "the light map: %u", light.dw);
    CHECK(mean(run(kVkMatMake, t, light), 64, 10, 10, 54, 22).metal > 0.9, "the light map differs");
    // glittering grains leave the soil soil; worn spots leave the pipe metal
    for (u32 i = 0; i < 4096; i++) t[i] = i < 2048 ? px(190, 100, 40, i % 20 < 4 ? 0 : 60) : px(90, 40, 25, i % 5 == 0 ? 100 : 0);
    p = vk_mat_push(t.data(), 64, 64, 0, false);
    m = run(kVkMatMake, t, p);
    const Mean pipe = mean(m, 128, 0, 10, 128, 54), glitter = mean(m, 128, 0, 74, 128, 118);
    CHECK(pipe.metal > 0.9 && glitter.metal < 0.05, "worn %.2f, glittering %.2f", pipe.metal, glitter.metal);
    // the shaded side of a pipe, which the game paints without shine, is metal as the rest; what is beside it is not
    for (u32 i = 0; i < 4096; i++) t[i] = i % 32 < 10 ? px(190, 100, 40, 60) : i % 32 < 14 ? px(110, 58, 23, 0) : px(60, 80, 20, 0);
    m = run(kVkMatMake, t, vk_mat_push(t.data(), 64, 64, 0, false));
    const Mean shaded = mean(m, 128, 22, 0, 27, 128), beside = mean(m, 128, 40, 0, 56, 128);
    CHECK(shaded.metal > 0.8 && beside.metal < 0.05, "shaded %.2f, beside %.2f", shaded.metal, beside.metal);
    for (u32 i = 0; i < 4096; i++) t[i] = px(90 + grain(), 50 + grain(), 25, grain() > 6 ? 90 : 0);
    CHECK(vk_mat_push(t.data(), 64, 64, 0, false).kind == kVkMatEarth, "moss is %u", vk_mat_push(t.data(), 64, 64, 0, false).kind);
    // a light painted across is no relief; a groove is, and leans the right way
    for (u32 i = 0; i < 4096; i++) t[i] = px(60 + (i % 64) * 2, 40 + (i % 64), 20, 60);
    p = vk_mat_push(t.data(), 64, 64, 0, false);
    CHECK(mean(run(kVkMatMake, t, p), 128, 16, 16, 112, 112).tilt < 0.02, "painted light became relief");
    for (u32 i = 0; i < 4096; i++) t[i] = i % 64 == 32 ? px(40, 20, 10, 60) : px(160, 90, 40, 60);
    m = run(kVkMatMake, t, p);
    const Mean left = mean(m, 128, 62, 0, 64, 128), right = mean(m, 128, 66, 0, 68, 128);
    CHECK(left.x > 0.05 && right.x < -0.05 && fabs(left.x + right.x) < 0.02 && fabs(left.y) < 0.01, "groove %.2f, %.2f", left.x, right.x);
    CHECK(left.tilt < 0.6, "a wall: %.2f", left.tilt);
    // grass with a stone in it
    for (u32 i = 0; i < 4096; i++) t[i] = i % 64 < 16 && i < 1024 ? px(150, 140, 120, 100) : px(90 + grain(), 200 + grain(), 40, 0);
    p = vk_mat_push(t.data(), 64, 64, 0, false);
    CHECK(p.kind == kVkMatGrass, "grass is %u", p.kind);
    m = run(kVkMatMake, t, p);
    const Mean stone = mean(m, 128, 6, 6, 24, 24), grass = mean(m, 128, 50, 50, 120, 120);
    CHECK(stone.metal < 0.02 && stone.rough < 0.7 && grass.rough > 0.9 && grass.tilt > soil.tilt, "stone %.2f %.2f, grass %.2f %.3f", stone.metal, stone.rough, grass.rough, grass.tilt);
    // smaller levels: neutral stays neutral, relief that is lost makes it rougher
    const std::vector<u32> flat(256, kVkMatNeutral);
    VkMatPush d{16, 16, 8, 8};
    for (u32 c : run(kVkMatDown, flat, d)) if (c != kVkMatNeutral) { CHECK(false, "neutral became %08x", c); break; }
    std::vector<u32> bumps(256);
    for (u32 i = 0; i < 256; i++) bumps[i] = (i & 1 ? 190 : 66) | 128 << 8 | 60 << 16;
    const Mean less = mean(run(kVkMatDown, bumps, d), 8, 0, 0, 8, 8);
    CHECK(less.tilt < 0.02 && less.rough > 0.3, "relief lost: tilt %.2f, roughness %.2f from 0.24", less.tilt, less.rough);
    // no map: cut-out shapes, masks, a face without shine, coverage formats, small ones
    for (u32 i = 0; i < 4096; i++) t[i] = px(200, 120, 60, i % 64 < 30 ? 255 : 0);
    CHECK(vk_mat_push(t.data(), 64, 64, 0, false).kind == kVkMatNone, "a cut-out shape");
    for (u32 i = 0; i < 4096; i++) t[i] = px(i % 64 * 4, i % 64 * 4, i % 64 * 4, 255);
    CHECK(vk_mat_push(t.data(), 64, 64, 0, false).kind == kVkMatNone, "a grey ramp");
    for (int i = 0; i < 4096; i++) {  // a bulb: ring and reflections; then a glow
        const int x = i % 64 - 32, y = i / 64 - 32, d = x * x + y * y, v = d > 28 * 28 && d < 32 * 32 ? 160 : (x - 12) * (x - 12) + (y - 12) * (y - 12) < 16 ? 255 : 5;
        t[i] = px(v, v, v, 255);
    }
    p = vk_mat_push(t.data(), 64, 64, 0, false);
    const Mean glass = mean(run(kVkMatMake, t, p), 128, 0, 0, 128, 128);
    CHECK(p.kind == kVkMatGlass && glass.rough < 0.1 && glass.metal == 0 && glass.tilt < 0.01, "a bulb is %u, %.2f", p.kind, glass.rough);
    for (int i = 0; i < 4096; i++) {
        const int x = i % 64 - 32, y = i / 64 - 32, v = std::max(0, 255 - (x * x + y * y) / 2);
        t[i] = px(v, v, v, 255);
    }
    CHECK(vk_mat_push(t.data(), 64, 64, 0, false).kind == kVkMatNone, "a glow");
    for (u32 i = 0; i < 4096; i++) t[i] = px(230, 120, 160, 255);
    CHECK(vk_mat_push(t.data(), 64, 64, 0, false).kind == kVkMatNone, "an opaque colour");
    CHECK(vk_mat_push(t.data(), 64, 64, 8, false).kind == kVkMatNone && vk_mat_push(t.data(), 16, 16, 0, false).kind == kVkMatNone, "format or size");
    printf("%d/%d checks passed\n", checks - failures, checks);
    return failures != 0;
}
int main(int argc, char **argv) {
    open();
    if (argc < 5) return test();
    const u32 w = atoi(argv[2]), h = atoi(argv[3]);
    std::vector<u32> t((size_t)w * h);
    FILE *f = fopen(argv[1], "rb");
    if (!f || fread(t.data(), 4, t.size(), f) != t.size()) return printf("cannot read %s\n", argv[1]), 1;
    fclose(f);
    const auto t0 = std::chrono::steady_clock::now();
    VkMatPush p = vk_mat_push(t.data(), w, h, 0, argc > 5);
    const double cpu = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    p.wrap_s = p.wrap_t = 1;
    if (!p.kind) return printf("kind 0\n"), 0;
    double ms;
    run(kVkMatMake, t, p);  // (the clocks go up)
    const auto m = run(kVkMatMake, t, p, &ms);
    printf("kind %u, %ux%u, GPU %.3f ms, CPU %.3f ms\n", p.kind, p.dw, p.dh, ms, cpu);
    f = fopen(argv[4], "wb");
    fwrite(m.data(), 4, m.size(), f);
    fclose(f);
}
