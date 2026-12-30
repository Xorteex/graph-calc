// Offscreen GPU tests: every expression is compiled by the real code generator, run on the GPU for a few
// points (1x1 render target, raw value read back) and compared with the CPU evaluator.
// Build: cmake --build build --target gpu_probe_tests      (needs a Vulkan driver; software drivers work)
#include <vulkan/vulkan.h>
#include <shaderc/shaderc.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "calc.hpp"

using calc::cd;
#define VK(x) do { VkResult r_ = (x); if (r_ != VK_SUCCESS) { std::fprintf(stderr, "%s failed (%d)\n", #x, int(r_)); std::exit(2); } } while (0)

struct UBO { float viewf[4], resv[4], gv[4]; uint32_t cxb[4], cyb[4], scb[4]; float P[64][4], C[16][4], S[16][4]; };
struct Pt { double re, im, reLo = 0, imLo = 0; };

class Probe {
public:
    bool f64 = false;
    std::string name;
    Probe() {
        VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        ai.apiVersion = VK_API_VERSION_1_0;
        VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ici.pApplicationInfo = &ai;
        VK(vkCreateInstance(&ici, nullptr, &inst));
        uint32_t n = 0;
        vkEnumeratePhysicalDevices(inst, &n, nullptr);
        std::vector<VkPhysicalDevice> devs(n);
        vkEnumeratePhysicalDevices(inst, &n, devs.data());
        for (auto d : devs) {
            VkPhysicalDeviceFeatures f; vkGetPhysicalDeviceFeatures(d, &f);
            uint32_t qn = 0; vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, nullptr);
            std::vector<VkQueueFamilyProperties> qf(qn); vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, qf.data());
            for (uint32_t i = 0; i < qn; ++i)
                if ((qf[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && (!phys || f.shaderFloat64)) { phys = d; qfam = i; f64 = f.shaderFloat64; }
        }
        VkPhysicalDeviceProperties pr; vkGetPhysicalDeviceProperties(phys, &pr); name = pr.deviceName;
        float prio = 1;
        VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        q.queueFamilyIndex = qfam; q.queueCount = 1; q.pQueuePriorities = &prio;
        VkPhysicalDeviceFeatures feats{}; feats.shaderFloat64 = f64;
        VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        dci.queueCreateInfoCount = 1; dci.pQueueCreateInfos = &q; dci.pEnabledFeatures = &feats;
        VK(vkCreateDevice(phys, &dci, nullptr, &dev));
        vkGetDeviceQueue(dev, qfam, 0, &queue);

        // 1x1 float render target + readback buffer
        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.imageType = VK_IMAGE_TYPE_2D; ii.format = VK_FORMAT_R32G32B32A32_SFLOAT; ii.extent = {1, 1, 1};
        ii.mipLevels = 1; ii.arrayLayers = 1; ii.samples = VK_SAMPLE_COUNT_1_BIT; ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT; ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        VK(vkCreateImage(dev, &ii, nullptr, &img));
        VkMemoryRequirements mr; vkGetImageMemoryRequirements(dev, img, &mr);
        alloc(mr, 0, imgMem);
        VK(vkBindImageMemory(dev, img, imgMem, 0));
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = img; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = ii.format; vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VK(vkCreateImageView(dev, &vi, nullptr, &view));

        VkAttachmentDescription at{};
        at.format = ii.format; at.samples = VK_SAMPLE_COUNT_1_BIT; at.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; at.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        at.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; at.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE; at.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        at.finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        VkAttachmentReference ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sp{}; sp.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS; sp.colorAttachmentCount = 1; sp.pColorAttachments = &ref;
        VkSubpassDependency dep{};
        dep.srcSubpass = 0; dep.dstSubpass = VK_SUBPASS_EXTERNAL; dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.dstStageMask = VK_PIPELINE_STAGE_TRANSFER_BIT; dep.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT; dep.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        VkRenderPassCreateInfo rci{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        rci.attachmentCount = 1; rci.pAttachments = &at; rci.subpassCount = 1; rci.pSubpasses = &sp; rci.dependencyCount = 1; rci.pDependencies = &dep;
        VK(vkCreateRenderPass(dev, &rci, nullptr, &rp));
        VkFramebufferCreateInfo fci{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fci.renderPass = rp; fci.attachmentCount = 1; fci.pAttachments = &view; fci.width = fci.height = 1; fci.layers = 1;
        VK(vkCreateFramebuffer(dev, &fci, nullptr, &fb));

        buffer(sizeof(UBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, ubo, uboMem, &uboPtr);
        buffer(16, VK_BUFFER_USAGE_TRANSFER_DST_BIT, rbuf, rmem, &rptr);
        VkDescriptorSetLayoutBinding b{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO}; li.bindingCount = 1; li.pBindings = &b;
        VK(vkCreateDescriptorSetLayout(dev, &li, nullptr, &dsl));
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO}; pl.setLayoutCount = 1; pl.pSetLayouts = &dsl;
        VK(vkCreatePipelineLayout(dev, &pl, nullptr, &layout));
        VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1};
        VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO}; dp.maxSets = 1; dp.poolSizeCount = 1; dp.pPoolSizes = &ps;
        VK(vkCreateDescriptorPool(dev, &dp, nullptr, &dpool));
        VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO}; da.descriptorPool = dpool; da.descriptorSetCount = 1; da.pSetLayouts = &dsl;
        VK(vkAllocateDescriptorSets(dev, &da, &dset));
        VkDescriptorBufferInfo dbi{ubo, 0, sizeof(UBO)};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet = dset; w.descriptorCount = 1; w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; w.pBufferInfo = &dbi;
        vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);
        VkCommandPoolCreateInfo cpi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; cpi.queueFamilyIndex = qfam; cpi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        VK(vkCreateCommandPool(dev, &cpi, nullptr, &pool));
        VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO}; cai.commandPool = pool; cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; cai.commandBufferCount = 1;
        VK(vkAllocateCommandBuffers(dev, &cai, &cmd));
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        VK(vkCreateFence(dev, &fi, nullptr, &fence));
        std::string err;
        std::vector<uint32_t> v;
        if (!compile(calc::vertexShaderSource(), shaderc_vertex_shader, v, err)) { std::fprintf(stderr, "vertex: %s\n", err.c_str()); std::exit(2); }
        vert = module(v);
    }

    // `lines`: definitions followed by the expression to test (last line).
    bool run(bool cm, calc::Tier tier, const std::vector<std::string>& lines, const std::vector<Pt>& pts, std::vector<cd>& out, std::string& err, bool raw = true) {
        calc::ParamMap pm;
        calc::Analysis A = calc::analyze(lines, cm, pm, 1000);
        int last = int(lines.size()) - 1;
        const calc::LineInfo& L = A.lines[last];
        if (L.type == calc::LT::Error) { err = "parse: " + L.error; return false; }
        std::map<std::string, int> slots; int k = 0;
        for (auto& kv : pm) slots[kv.first] = k++;
        calc::GenRequest rq; rq.complexMode = cm; rq.tier = tier; rq.an = &A; rq.slots = &slots; rq.params = &pm; rq.probe = raw;   // raw = false: the real colouring shader
        if (cm) { if (L.type != calc::LT::Field) { err = "not a field"; return false; } rq.fieldLine = last; }
        else { if (L.type != calc::LT::Implicit) { err = "not implicit"; return false; } rq.relLines = {last}; }
        calc::GenResult g = calc::generate(rq);
        if (!g.error.empty()) { err = "codegen: " + g.error; return false; }
        std::vector<uint32_t> spv;
        if (!compile(g.glsl, shaderc_fragment_shader, spv, err)) return false;
        VkShaderModule frag = module(spv);
        VkPipeline pipe = pipeline(frag);
        vkDestroyShaderModule(dev, frag, nullptr);
        out.clear();
        for (const Pt& p : pts) {
            UBO u; std::memset(&u, 0, sizeof u);
            u.viewf[0] = float(p.re); u.viewf[1] = float(p.im); u.viewf[2] = 1e-3f;
            u.resv[0] = u.resv[1] = 1; u.resv[2] = 5000; u.resv[3] = 100000;
            auto bits = [](double d, uint32_t* o) { uint64_t b; std::memcpy(&b, &d, 8); o[0] = uint32_t(b); o[1] = uint32_t(b >> 32); };
            bits(p.re, &u.cxb[0]); bits(p.reLo, &u.cxb[2]); bits(p.im, &u.cyb[0]); bits(p.imLo, &u.cyb[2]); bits(1e-3, u.scb);
            for (auto& kv : slots) { u.P[kv.second / 2][(kv.second % 2) * 2] = float(pm[kv.first].v.real()); u.P[kv.second / 2][(kv.second % 2) * 2 + 1] = float(pm[kv.first].v.imag()); }
            if (!raw) { u.C[0][0] = 1; u.C[0][3] = 1; u.S[0][0] = 2.5f; }  // line colour red, width 2.5 px
            std::memcpy(uboPtr, &u, sizeof u);
            VK(vkResetCommandBuffer(cmd, 0));
            VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
            VK(vkBeginCommandBuffer(cmd, &bi));
            VkClearValue cv{}; VkRenderPassBeginInfo rb{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
            rb.renderPass = rp; rb.framebuffer = fb; rb.renderArea = {{0, 0}, {1, 1}}; rb.clearValueCount = 1; rb.pClearValues = &cv;
            vkCmdBeginRenderPass(cmd, &rb, VK_SUBPASS_CONTENTS_INLINE);
            VkViewport vp{0, 0, 1, 1, 0, 1}; VkRect2D sc{{0, 0}, {1, 1}};
            vkCmdSetViewport(cmd, 0, 1, &vp); vkCmdSetScissor(cmd, 0, 1, &sc);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &dset, 0, nullptr);
            vkCmdDraw(cmd, 3, 1, 0, 0);
            vkCmdEndRenderPass(cmd);
            VkBufferImageCopy rg{}; rg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; rg.imageExtent = {1, 1, 1};
            vkCmdCopyImageToBuffer(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rbuf, 1, &rg);
            VK(vkEndCommandBuffer(cmd));
            VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO}; si.commandBufferCount = 1; si.pCommandBuffers = &cmd;
            VK(vkQueueSubmit(queue, 1, &si, fence));
            VK(vkWaitForFences(dev, 1, &fence, VK_TRUE, UINT64_MAX));
            VK(vkResetFences(dev, 1, &fence));
            const float* f = static_cast<const float*>(rptr);
            out.push_back(cd(f[0], f[1]));
        }
        vkDestroyPipeline(dev, pipe, nullptr);
        return true;
    }

private:
    VkInstance inst{}; VkPhysicalDevice phys{}; VkDevice dev{}; VkQueue queue{}; uint32_t qfam = 0;
    VkImage img{}; VkDeviceMemory imgMem{}; VkImageView view{}; VkRenderPass rp{}; VkFramebuffer fb{};
    VkBuffer ubo{}, rbuf{}; VkDeviceMemory uboMem{}, rmem{}; void *uboPtr{}, *rptr{};
    VkDescriptorSetLayout dsl{}; VkPipelineLayout layout{}; VkDescriptorPool dpool{}; VkDescriptorSet dset{};
    VkCommandPool pool{}; VkCommandBuffer cmd{}; VkFence fence{}; VkShaderModule vert{};

    void alloc(const VkMemoryRequirements& mr, VkMemoryPropertyFlags want, VkDeviceMemory& mem) {
        VkPhysicalDeviceMemoryProperties mp; vkGetPhysicalDeviceMemoryProperties(phys, &mp);
        for (uint32_t i = 0; i < mp.memoryTypeCount; ++i)
            if ((mr.memoryTypeBits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want) {
                VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO}; ai.allocationSize = mr.size; ai.memoryTypeIndex = i;
                VK(vkAllocateMemory(dev, &ai, nullptr, &mem));
                return;
            }
        std::fprintf(stderr, "no memory type\n"); std::exit(2);
    }
    void buffer(size_t size, VkBufferUsageFlags usage, VkBuffer& b, VkDeviceMemory& m, void** ptr) {
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO}; bi.size = size; bi.usage = usage; bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        VK(vkCreateBuffer(dev, &bi, nullptr, &b));
        VkMemoryRequirements mr; vkGetBufferMemoryRequirements(dev, b, &mr);
        alloc(mr, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, m);
        VK(vkBindBufferMemory(dev, b, m, 0));
        VK(vkMapMemory(dev, m, 0, VK_WHOLE_SIZE, 0, ptr));
    }
    bool compile(const std::string& src, shaderc_shader_kind kind, std::vector<uint32_t>& out, std::string& err) {
        shaderc::Compiler c; shaderc::CompileOptions o;
        o.SetTargetEnvironment(shaderc_target_env_vulkan, shaderc_env_version_vulkan_1_0);
        o.SetOptimizationLevel(shaderc_optimization_level_performance);
        auto r = c.CompileGlslToSpv(src, kind, "probe", o);
        if (r.GetCompilationStatus() != shaderc_compilation_status_success) { err = r.GetErrorMessage(); return false; }
        out.assign(r.cbegin(), r.cend());
        return true;
    }
    VkShaderModule module(const std::vector<uint32_t>& code) {
        VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO}; ci.codeSize = code.size() * 4; ci.pCode = code.data();
        VkShaderModule m; VK(vkCreateShaderModule(dev, &ci, nullptr, &m)); return m;
    }
    VkPipeline pipeline(VkShaderModule frag) {
        VkPipelineShaderStageCreateInfo st[2]{};
        st[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}; st[0].stage = VK_SHADER_STAGE_VERTEX_BIT; st[0].module = vert; st[0].pName = "main";
        st[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}; st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; st[1].module = frag; st[1].pName = "main";
        VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO}; ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO}; vp.viewportCount = vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO}; rs.polygonMode = VK_POLYGON_MODE_FILL; rs.cullMode = VK_CULL_MODE_NONE; rs.lineWidth = 1;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO}; ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState cba{}; cba.colorWriteMask = 0xF;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO}; cb.attachmentCount = 1; cb.pAttachments = &cba;
        VkDynamicState dyn[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO}; ds.dynamicStateCount = 2; ds.pDynamicStates = dyn;
        VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        ci.stageCount = 2; ci.pStages = st; ci.pVertexInputState = &vin; ci.pInputAssemblyState = &ia; ci.pViewportState = &vp; ci.pRasterizationState = &rs;
        ci.pMultisampleState = &ms; ci.pColorBlendState = &cb; ci.pDynamicState = &ds; ci.layout = layout; ci.renderPass = rp;
        VkPipeline p; VK(vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &ci, nullptr, &p)); return p;
    }
};

// ---------------------------------------------------------------------------------------------------------
static Probe* P;
static int fails = 0, checks = 0;

static cd cpuValue(bool cm, const std::vector<std::string>& lines, const Pt& p, std::string& err) {
    calc::ParamMap pm;
    calc::Analysis A = calc::analyze(lines, cm, pm, 1000);
    const calc::LineInfo& L = A.lines.back();
    calc::Env env; env.complexMode = cm; env.funcs = &A.funcs; env.maxTerms = 5000;
    for (auto& kv : pm) env.set(kv.first, kv.second.v);
    try {
        if (cm) { env.set("z", cd(p.re, p.im)); env.set("x", p.re); env.set("y", p.im); return calc::eval(*L.expr, env); }
        env.set("x", p.re); env.set("y", p.im);
        return calc::eval(*L.lhs, env) - calc::eval(*L.rhs, env);
    } catch (const std::exception& e) { err = e.what(); return cd(NAN, NAN); }
}

// tol = 0 demands bit-exact agreement; otherwise |gpu - cpu| <= tol * (1 + |cpu|).  NaN must match NaN.
static void test(const char* latex, bool cm, calc::Tier tier, std::vector<Pt> pts, double tol, std::vector<std::string> defs = {}) {
    std::vector<std::string> lines = defs;
    lines.push_back(latex);
    std::vector<cd> gpu; std::string err;
    if (!P->run(cm, tier, lines, pts, gpu, err)) { std::printf("FAIL %-44s %s\n", latex, err.c_str()); ++fails; return; }
    double worst = 0; int bad = 0; std::string detail;
    for (size_t i = 0; i < pts.size(); ++i) {
        std::string e2; cd c = cpuValue(cm, lines, pts[i], e2);
        if (!cm && std::fabs(c.imag()) > 1e-9 * (1 + std::fabs(c.real()))) c = cd(NAN, 0);   // complex result in real mode = undefined
        bool cnan = std::isnan(c.real()) || std::isnan(c.imag()), gnan = std::isnan(gpu[i].real()) || std::isnan(gpu[i].imag());
        ++checks;
        if (cnan || gnan) {
            if (cnan != gnan) { ++bad; char b[160]; std::snprintf(b, sizeof b, "\n      at (%g,%g): cpu %s, gpu (%g,%g)", pts[i].re, pts[i].im, cnan ? "NaN" : "value", gpu[i].real(), gpu[i].imag()); detail += b; }
            continue;
        }
        double err_ = std::abs(gpu[i] - c), lim = tol * (1 + std::abs(c));
        bool ok = tol == 0 ? (gpu[i] == cd(float(c.real()), float(c.imag()))) : err_ <= lim;
        worst = std::max(worst, err_ / (1 + std::abs(c)));
        if (!ok) { ++bad; char b[200]; std::snprintf(b, sizeof b, "\n      at (%g,%g): cpu (%.9g,%.9g) gpu (%.9g,%.9g)", pts[i].re, pts[i].im, c.real(), c.imag(), gpu[i].real(), gpu[i].imag()); detail += b; }
    }
    if (bad) { std::printf("FAIL %-44s worst %.2e%s\n", latex, worst, detail.c_str()); ++fails; }
}

int main() {
    Probe probe; P = &probe;
    std::printf("GPU: %s (float64: %s)\n", probe.name.c_str(), probe.f64 ? "yes" : "no");
    using calc::Tier;
    const std::vector<Pt> zs = {{0.3, 0.4}, {-1.2, 0.7}, {2.5, -1.5}, {0.5, 0.5}, {-2.0, 0.1}, {1.1, 1.9}, {0.01, -0.6}, {-0.7, -1.3}};

    // ---- exactness: roots and fractional powers must be exact for perfect powers ------------------------------
    test("x^{1/2}=0", false, Tier::F32, {{4, 0}, {9, 0}, {2.25, 0}, {0, 0}, {16, 0}}, 0);
    test("x^{1/3}=0", false, Tier::F32, {{27, 0}, {8, 0}, {-8, 0}, {-27, 0}, {1, 0}}, 0);
    test("x^{2/3}=0", false, Tier::F32, {{8, 0}, {27, 0}, {-8, 0}}, 0);
    test("x^{3/2}=0", false, Tier::F32, {{4, 0}, {9, 0}, {16, 0}}, 0);
    test("x^{-1/2}=0", false, Tier::F32, {{4, 0}, {16, 0}, {0.25, 0}}, 0);
    test("x^{0.5}=0", false, Tier::F32, {{4, 0}, {100, 0}}, 0);
    test("x^{1/4}=0", false, Tier::F32, {{16, 0}, {81, 0}, {-16, 0}}, 0);
    test("\\sqrt[3]{x}=0", false, Tier::F32, {{125, 0}, {-64, 0}}, 0);
    test("z^{1/2}", true, Tier::F32, {{4, 0}, {-4, 0}, {9, 0}, {-9, 0}, {0, 2}, {0, -2}}, 0);
    test("z^{1/3}", true, Tier::F32, {{8, 0}, {27, 0}, {1, 0}}, 0);
    test("\\sqrt{z}", true, Tier::F32, {{4, 0}, {-4, 0}, {-9, 0}, {0, 0}}, 0);
    // ---- complex functions vs CPU ---------------------------------------------------------------------------------
    const char* cfun[] = {"z^2", "z^3-1", "e^z", "\\ln z", "\\sin z", "\\cos z", "\\tan z", "\\sinh z", "\\cosh z", "\\tanh z",
        "\\arcsin z", "\\arccos z", "\\arctan z", "\\operatorname{asinh}(z)", "\\operatorname{acosh}(z)", "\\operatorname{atanh}(z)",
        "\\sqrt{z}", "\\frac{1}{z}", "z^{5/2}", "z^{\\pi}", "z^{-3/4}", "|z|", "\\operatorname{arg}(z)", "\\operatorname{Re}(z)+\\operatorname{Im}(z)",
        "\\overline{z}", "\\sec z", "\\csc z", "\\cot z", "\\log z", "\\log_{3}z", "\\frac{z^2-1}{z^2+i}", "(1+2i)z^2-3iz+4",
        "\\operatorname{floor}(z)", "\\operatorname{sign}(z)", "z^{i}", "e^{iz}+e^{-iz}"};
    for (const char* f : cfun) test(f, true, Tier::F32, zs, 3e-5);
    // special functions and loops
    test("\\Gamma(z)", true, Tier::F32, {{0.3, 0.4}, {2.5, -1.5}, {1.1, 1.9}, {4.2, 0.3}, {-0.7, 0.8}, {-1.5, 1.5}}, 2e-4);
    test("\\zeta(z)", true, Tier::F32, {{0.3, 0.4}, {2.5, -1.5}, {1.1, 1.9}, {4.2, 0.3}, {-0.7, 0.8}, {0.5, 14.1347}, {-3.5, 2}}, 2e-3);
    test("z!", true, Tier::F32, {{0.3, 0.4}, {2.5, 0.0}, {3.0, 0.0}}, 2e-4);
    test("\\Gamma(z)", true, Tier::F32, {{-2, 0}, {-1, 0}, {0, 0}, {-2.999, 0}, {-5.001, 0}, {-3, 0.001}}, 2e-3);
    test("\\sum_{n=0}^{20}z^n", true, Tier::F32, zs, 5e-5);
    test("\\sum_{n=0}^{\\infty}\\left(\\frac{z}{3}\\right)^n", true, Tier::F32, {{0.3, 0.4}, {1, 1}, {-1.2, 0.7}}, 5e-5);
    test("\\prod_{n=1}^{12}\\left(1-\\frac{z^2}{n^2}\\right)", true, Tier::F32, zs, 5e-5);
    test("\\sum_{n=-\\infty}^{\\infty}\\frac{1}{n^2+z^2+1}", true, Tier::F32, {{0.3, 0.4}, {1, 1}}, 1e-3);
    test("\\operatorname{iter}_{w=z}^{8}\\left(w-\\frac{w^3-1}{3w^2}\\right)", true, Tier::F32, {{0.7, 0.2}, {-0.5, 0.9}, {1.3, -0.4}}, 1e-4);
    test("\\operatorname{esc}_{w=0}^{60}\\left(w^2+z\\right)", true, Tier::F32, {{0.3, 0.5}, {-0.8, 0.2}, {0.4, 0.4}, {1.0, 1.0}}, 1e-3);
    test("f(z)+g(z,2)", true, Tier::F32, zs, 5e-5, {"f(z)=z^2+1", "g(z,w)=f(z)w"});
    test("a z+b", true, Tier::F32, zs, 5e-5, {"a=2.5", "b=-1.25"});
    // ---- real mode ---------------------------------------------------------------------------------------------------
    const std::vector<Pt> xs = {{0.3, 0}, {-1.2, 0}, {2.5, 0}, {0.5, 0}, {-2.0, 0}, {1.1, 0}, {4.7, 0}, {-0.7, 0}};
    const char* rfun[] = {"\\sin(x)=0", "\\cos(x)=0", "\\tan(x)=0", "\\arcsin(x)=0", "\\arccos(x)=0", "\\arctan(x)=0", "\\sinh(x)=0",
        "\\cosh(x)=0", "\\tanh(x)=0", "\\operatorname{asinh}(x)=0", "\\operatorname{acosh}(x)=0", "\\operatorname{atanh}(x)=0", "e^{x}=0",
        "\\ln(x)=0", "\\log(x)=0", "\\sqrt{x}=0", "|x|=0", "\\lfloor x\\rfloor=0", "\\lceil x\\rceil=0", "\\operatorname{round}(x)=0",
        "\\operatorname{sign}(x)=0", "\\operatorname{mod}(x,0.7)=0", "\\min(x,0.5)+\\max(x,-0.5)=0", "\\operatorname{atan2}(x,2)=0",
        "x^{2.5}=0", "x^{\\pi}=0", "x^3-2x^2+x=0", "\\frac{1}{x}=0", "\\sec(x)=0", "\\log_{2}(x)=0", "\\Gamma(x)=0", "\\zeta(x)=0",
        "x!=0", "\\sum_{n=1}^{30}\\frac{\\sin(nx)}{n}=0", "\\prod_{n=1}^{10}\\left(1-\\frac{x^2}{n^2}\\right)=0", "x^2+y^2=0", "a x+b=0"};
    const std::vector<Pt> xg = {{0.3, 0}, {-1.5, 0}, {2.5, 0}, {0.5, 0}, {-2.5, 0}, {1.1, 0}, {4.7, 0}, {-0.7, 0}};  // no poles
    for (const char* f : rfun) {
        std::string n = f;
        bool pole = n == "\\Gamma(x)=0" || n == "x!=0";  // poles at negative integers: compare away from them
        test(f, false, Tier::F32, pole ? xg : xs, 5e-5, n == "a x+b=0" ? std::vector<std::string>{"a=3", "b=-1"} : std::vector<std::string>{});
    }
    // ---- calculus: integrals run as a Gauss-Legendre loop on the GPU, derivatives are expanded symbolically ------------------
    test("\\int_{0}^{1}t^{2}\\,dt+x=0", false, Tier::F32, xs, 5e-5);
    test("\\int_{0}^{x}\\sin t\\,dt=0", false, Tier::F32, xs, 1e-4);
    test("\\int_{1}^{2}\\frac{\\ln(t)}{t}\\,dt\\cdot x=0", false, Tier::F32, xs, 1e-4);
    test("\\frac{d}{dx}\\sin\\left(x^{2}\\right)=0", false, Tier::F32, xs, 5e-5);
    test("\\frac{d^{2}}{dx^{2}}\\left(x^{3}e^{x}\\right)=0", false, Tier::F32, xs, 1e-4);
    test("f'(x)+f''(x)=0", false, Tier::F32, xs, 1e-4, {"f(x)=\\sin x+x^{3}"});
    test("\\int_{0}^{1}e^{zt}\\,dt", true, Tier::F32, zs, 2e-4);
    test("\\frac{d}{dz}\\left(z^{3}+\\sin z\\right)", true, Tier::F32, zs, 5e-5);
    // ---- piecewise / domain restriction: GPU ternary chain vs CPU (NaN outside the domain must match)
    test("\\left\\{x<0:-x,x^{2}\\right\\}=0", false, Tier::F32, xs, 5e-5);
    test("\\left\\{x<-1:x,x<1:x^{2},2x\\right\\}=0", false, Tier::F32, xs, 5e-5);
    test("\\sin(x)=0\\left\\{0<x<3\\right\\}", false, Tier::F32, xs, 5e-5);
    test("\\left\\{\\operatorname{Re}(z)<0:z^{2},\\overline{z}\\right\\}", true, Tier::F32, zs, 5e-5);
    test("\\frac{d}{dx}\\left\\{x<0.4:x^{3},\\sin x\\right\\}=0", false, Tier::F32, xs, 1e-4);
    test("\\operatorname{approx}(x,0.5,0)=0", false, Tier::F32, xs, 0);
    test("\\operatorname{round}(x,0)+\\operatorname{round}(2x,1)=0", false, Tier::F32, xs, 5e-5);
    // ---- polar relations: substituted r = sqrt(x^2+y^2), theta = atan2(y, x), compared with the CPU
    const std::vector<Pt> ps = {{0.5, 0.3}, {-1, 0.2}, {1.2, -0.8}, {-0.4, -0.9}, {2, 0.1}, {0.01, 1.5}, {-2.2, -0.5}};
    test("r<1+\\cos\\theta", false, Tier::F32, ps, 1e-4);
    test("r^{2}=\\cos(2\\theta)", false, Tier::F32, ps, 1e-4);
    test("r\\sin\\theta=1", false, Tier::F32, ps, 1e-4);
    test("r>\\frac{\\theta}{2}", false, Tier::F32, ps, 1e-4);
    // ---- root, argmin, argmax on the GPU
    test("\\operatorname{root}(x^{2}-2,0,2)+x=0", false, Tier::F32, xs, 2e-5);
    test("\\operatorname{argmin}((x-1)^{2},0,3)+x=0", false, Tier::F32, xs, 2e-3);
    test("\\operatorname{argmax}(\\sin x,0,3)=x", false, Tier::F32, xs, 2e-3);
    test("y-\\operatorname{root}(x^{2}-a,0,9)=0", false, Tier::F32, {{0, 0}, {1, 2}, {3, -1}}, 2e-5, {"a=4"});
    test("\\operatorname{root}(\\frac{1}{x},-1,1)=y", false, Tier::F32, {{0.5, 0.5}}, 2e-5);
    // ---- high-precision tiers ---------------------------------------------------------------------------------------
    if (probe.f64) {
        for (Tier t : {Tier::F64, Tier::DD}) {
            const char* nm = t == Tier::F64 ? "f64" : "dd";
            const char* alg[] = {"z^2+z", "\\frac{z}{z^2+1}", "(1+2i)z^3-\\overline{z}", "\\operatorname{esc}_{w=0}^{40}\\left(w^2+z\\right)",
                                 "\\operatorname{iter}_{w=z}^{6}\\left(w-\\frac{w^3-1}{3w^2}\\right)", "\\sum_{n=0}^{10}\\frac{z}{n+1}", "\\operatorname{Re}(z)z"};
            for (const char* f : alg) { std::printf("  [%s] ", nm); test(f, true, t, zs, 1e-5); }
        }
        // the lo part of a double-double centre must matter: (1+1e-20)^2 - 1 = 2e-20, impossible in double
        std::vector<cd> o; std::string e;
        probe.run(true, Tier::DD, {"z^2-1"}, {{1.0, 0.0, 1e-20, 0.0}}, o, e);
        bool ok = e.empty() && !o.empty() && std::fabs(o[0].real() - 2e-20) < 1e-24;
        std::printf("%s double-double keeps the low part: (1+1e-20)^2-1 = %g (expected 2e-20)\n", ok ? "ok  " : "FAIL", o.empty() ? NAN : o[0].real());
        if (!ok) ++fails;
    }
    // systems of relations have no single value to compare: check that their shaders compile
    for (const char* s : {"x^2+y^2<4, y\\ge 0", "x\\le -1 \\lor x\\ge 1", "1\\le x^2+y^2\\le 4", "x^2+y^2=4, y>0", "r\\le 2, \\theta\\ge 0"}) {
        calc::ParamMap pm;
        calc::Analysis A = calc::analyze({s}, false, pm, 100);
        std::map<std::string, int> slots;
        calc::GenRequest rq;
        rq.an = &A; rq.slots = &slots; rq.params = &pm; rq.relLines = {0};
        calc::GenResult g = calc::generate(rq);
        shaderc::Compiler comp;
        bool ok = g.error.empty() && comp.CompileGlslToSpv(g.glsl, shaderc_fragment_shader, "sys").GetCompilationStatus() == shaderc_compilation_status_success;
        std::printf("%s system shader compiles: %s %s\n", ok ? "ok  " : "FAIL", s, g.error.c_str());
        if (!ok) ++fails;
    }
    // the real colouring shader: green channel is 1 outside, ~0.72 in the shaded region, ~0 on a solid boundary line
    {
        struct Px { double x, y; double g; const char* what; };
        auto colour = [&](const char* line, std::vector<Px> px) {
            std::vector<Pt> pts;
            for (auto& q : px) pts.push_back({q.x, q.y});
            std::vector<cd> out; std::string err;
            if (!P->run(false, calc::Tier::F32, {line}, pts, out, err, false)) { std::printf("FAIL %s %s\n", line, err.c_str()); ++fails; return; }
            for (size_t i = 0; i < px.size(); ++i) {
                bool ok = std::fabs(out[i].imag() - px[i].g) < 0.05;
                std::printf("%s pixel %-28s at (%g,%g) %-22s green=%.2f\n", ok ? "ok  " : "FAIL", line, px[i].x, px[i].y, px[i].what, out[i].imag());
                if (!ok) ++fails;
            }
        };
        colour("x^2+y^2\\le 4, y\\ge 0", {{0, 1, 0.72, "inside"}, {0, -1, 1, "other half"}, {3, 1, 1, "outside"}, {2, 0.0, 0, "on circle/axis"},
                                           {1, 0, 0, "solid edge y=0"}, {3, 0, 1, "line beyond region"}, {0, -2, 1, "circle not bounding"}});
        // a repeated factor must not draw a double-width line (pixels are 0.001 apart; line width 2.5 px)
        colour("(x-y)^{2}=0", {{0, 0, 0, "on line"}, {0.0025, 0, 1, "1.8 px away"}});
        colour("x-y=0", {{0, 0, 0, "on line"}, {0.0025, 0, 1, "1.8 px away"}});
        colour("xy=0", {{0, 0, 0, "crossing point"}, {0.5, 0, 0, "on axis"}, {0.5, 0.01, 1, "off axis"}});
        colour("\\frac{1}{x}=y", {{0, 3, 1, "asymptote is not a line"}});
        // exponential growth must not paint a band: |f| / |grad f| stays below a pixel far from the curve
        colour("e^{2000y}=1", {{0, 0, 0, "on line"}, {0, 0.004, 1, "4 px above"}, {0, 0.02, 1, "20 px above"}, {0, -0.004, 1, "4 px below"}});
        colour("(1+x)^{2000y}=2", {{1, 0.0005, 0, "on curve"}, {1, 0.006, 1, "above"}, {1, 0.03, 1, "far above"}});
        // a region stays filled where the values overflow
        colour("e^{2000y}>1", {{0, 0.02, 0.72, "large value"}, {0, 0.1, 0.72, "overflow"}, {0, -0.02, 1, "outside"}});
        colour("x<-1 \\lor x>1", {{-2, 0, 0.72, "left part"}, {0, 0, 1, "between"}, {1, 0.5, 1, "strict edge not solid"}});
    }
    std::printf("\n%d point checks, %d failing expression(s)\n", checks, fails);
    return fails != 0;
}
