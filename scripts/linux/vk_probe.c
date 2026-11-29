/* What this machine's Vulkan gives the game's renderer, without the game (scripts/linux/vk_probe.py builds and runs it).

   1. The loader's devices as gpu/vk/vk_main.cpp's instance sees them (no portability enumeration: MoltenVK hidden), then
      with VK_KHR_portability_enumeration; each one's driver, Vulkan version, mesh shaders and external host memory.
   2. A window on SDL (SDL3, else SDL2; on macOS SDL is given the same loader, as host/posix/display_sdl.c does), its
      surface through the instance's window-system extensions (VK_EXT_metal_surface on macOS, X11 and Wayland's on
      Linux), and on the device pick_device would take: the surface's formats and colour spaces, present modes and image
      counts; a swapchain made, cleared frames presented with FIFO (and MAILBOX when there is one), the time between them.
   3. Host memory imported as the guest window would be (VK_EXT_external_memory_host): pieces of a 512 GB MAP_NORESERVE
      reservation at the guest base, touched or not, at the import alignment and 4 KB off it; the GPU filling one and
      copying within it, the CPU reading and writing the same bytes; what a 256 MB untouched import costs the memory
      (KosmicKrisp and MoltenVK: nothing until the pages are used; NVIDIA's Linux driver commits the whole import at once,
      which the Linux game does not meet: its guest memory goes to the GPU as dma-bufs of the memfd).

   Options: --portability (the device list's second instance for the window and import too, so MoltenVK can be picked),
   --device <n> (that device, as RX_VK_DEVICE), --frames <n> (each present mode's, default 90), --no-window. */
#define _GNU_SOURCE   /* (glibc: dladdr, Dl_info) */
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach/mach.h>
#endif

static int failures;
#define FAIL(...) (printf("  FAIL  " __VA_ARGS__), printf("\n"), failures++)
#define OK(...) (printf("  ok    " __VA_ARGS__), printf("\n"))
#define NOTE(...) (printf("        " __VA_ARGS__), printf("\n"))

/* ---- Vulkan, loaded as the renderer loads it ---- */
static PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr;
static PFN_vkEnumerateInstanceVersion vkEnumerateInstanceVersion;   /* (the loader's own: no instance) */
static PFN_vkEnumerateInstanceExtensionProperties vkEnumerateInstanceExtensionProperties;
static PFN_vkCreateInstance vkCreateInstance;
#define VKF(X) X(vkDestroyInstance) X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties) X(vkGetPhysicalDeviceProperties2) \
    X(vkEnumerateDeviceExtensionProperties) X(vkGetPhysicalDeviceQueueFamilyProperties) X(vkGetPhysicalDeviceMemoryProperties) \
    X(vkGetPhysicalDeviceExternalBufferProperties) X(vkGetPhysicalDeviceSurfaceSupportKHR) \
    X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) X(vkGetPhysicalDeviceSurfaceFormatsKHR) \
    X(vkGetPhysicalDeviceSurfacePresentModesKHR) X(vkDestroySurfaceKHR) X(vkCreateDevice) X(vkGetDeviceProcAddr) \
    X(vkDestroyDevice) X(vkGetDeviceQueue) X(vkCreateSwapchainKHR) X(vkGetSwapchainImagesKHR) X(vkAcquireNextImageKHR) \
    X(vkQueuePresentKHR) X(vkDestroySwapchainKHR) X(vkCreateCommandPool) X(vkDestroyCommandPool) \
    X(vkAllocateCommandBuffers) X(vkBeginCommandBuffer) X(vkEndCommandBuffer) X(vkResetCommandBuffer) \
    X(vkCmdPipelineBarrier) X(vkCmdClearColorImage) X(vkCmdFillBuffer) X(vkCmdCopyBuffer) X(vkQueueSubmit) \
    X(vkQueueWaitIdle) X(vkDeviceWaitIdle) X(vkCreateSemaphore) X(vkDestroySemaphore) X(vkCreateFence) X(vkDestroyFence) \
    X(vkWaitForFences) X(vkResetFences) X(vkGetMemoryHostPointerPropertiesEXT) X(vkAllocateMemory) X(vkFreeMemory) \
    X(vkCreateBuffer) X(vkDestroyBuffer) X(vkGetBufferMemoryRequirements) X(vkBindBufferMemory) \
    X(vkCmdCopyBufferToImage) X(vkCmdCopyImageToBuffer) X(vkCmdPipelineBarrier2) X(vkMapMemory)
#define DECL(f) static PFN_##f f;
VKF(DECL)
#define LOAD(f) if (!f) f = (PFN_##f)vkGetInstanceProcAddr(inst, #f);
static void load_vk(VkInstance inst) { VKF(LOAD) }
#define RELOAD(f) f = (PFN_##f)vkGetInstanceProcAddr(inst, #f);
static void reload_vk(VkInstance inst) { VKF(RELOAD) }

static const char *vk_names[] = {
#ifdef __APPLE__
    "libvulkan.1.dylib", "/opt/homebrew/lib/libvulkan.1.dylib", "/usr/local/lib/libvulkan.1.dylib",
#else
    "libvulkan.so.1",
#endif
};
static char vk_path[1024];
static int vk_open(void) {
    for (size_t i = 0; i < sizeof vk_names / sizeof *vk_names; i++) {
        void *m = dlopen(vk_names[i], RTLD_NOW | RTLD_LOCAL);
        if (!m) continue;
        vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)dlsym(m, "vkGetInstanceProcAddr");
        Dl_info di;
        if (vkGetInstanceProcAddr && dladdr((void *)vkGetInstanceProcAddr, &di) && di.dli_fname &&
            !realpath(di.dli_fname, vk_path))
            snprintf(vk_path, sizeof vk_path, "%s", di.dli_fname);
        if (vkGetInstanceProcAddr) return 1;
    }
    return 0;
}

/* ---- SDL3 or SDL2, loaded by name as host/hos_sdl.c does ---- */
static int sdl_ver;
static void *sdl;
static const char *(*SDL_GetError)(void);
static const char *(*SDL_GetCurrentVideoDriver)(void);
static int (*SDL_SetHint_)(const char *, const char *);
static void (*SDL_DestroyWindow)(void *);
static void (*SDL_Quit)(void);
static void (*SDL_PumpEvents)(void);
static void *sym(const char *n) { return dlsym(sdl, n); }
static int sdl_open(void) {
    static const char *names3[] = {"libSDL3.0.dylib", "/opt/homebrew/lib/libSDL3.0.dylib", "/usr/local/lib/libSDL3.0.dylib",
                                   "libSDL3.so.0"};
    static const char *names2[] = {"libSDL2-2.0.0.dylib", "/opt/homebrew/lib/libSDL2-2.0.0.dylib",
                                   "/usr/local/lib/libSDL2-2.0.0.dylib", "libSDL2-2.0.so.0"};
    const char *want = getenv("VK_PROBE_SDL");
    for (int v = 3; v >= 2 && !sdl; v--) {
        if (want && atoi(want) != v) continue;
        const char **names = v == 3 ? names3 : names2;
        for (int i = 0; i < 4 && !sdl; i++)
            if ((sdl = dlopen(names[i], RTLD_NOW | RTLD_LOCAL))) sdl_ver = v;
    }
    if (!sdl) return 0;
    SDL_GetError = sym("SDL_GetError"), SDL_GetCurrentVideoDriver = sym("SDL_GetCurrentVideoDriver");
    SDL_SetHint_ = sym("SDL_SetHint"), SDL_DestroyWindow = sym("SDL_DestroyWindow"), SDL_Quit = sym("SDL_Quit");
    SDL_PumpEvents = sym("SDL_PumpEvents");
    return 1;
}
static int sdl_init_video(void) {
    if (sdl_ver == 3) return ((_Bool (*)(uint32_t))sym("SDL_Init"))(0x20);
    return ((int (*)(uint32_t))sym("SDL_Init"))(0x20) == 0;
}
static void *sdl_window(int w, int h) {   /* (SDL_WINDOW_VULKAN | RESIZABLE | HIGH_PIXEL_DENSITY, as hos_sdl.c's) */
    if (sdl_ver == 3) return ((void *(*)(const char *, int, int, uint64_t))sym("SDL_CreateWindow"))("ReLink Vulkan probe", w, h,
                                                                                                  0x10000000 | 0x20 | 0x2000);
    return ((void *(*)(const char *, int, int, int, int, uint32_t))sym("SDL_CreateWindow"))(
        "ReLink Vulkan probe", 0x2FFF0000, 0x2FFF0000, w, h, 0x10000000 | 0x20 | 0x2000 | 0x4);
}
static int sdl_surface(void *win, VkInstance inst, VkSurfaceKHR *out) {
    if (sdl_ver == 3) return ((_Bool (*)(void *, VkInstance, const void *, VkSurfaceKHR *))sym("SDL_Vulkan_CreateSurface"))(
        win, inst, NULL, out);
    return ((int (*)(void *, VkInstance, VkSurfaceKHR *))sym("SDL_Vulkan_CreateSurface"))(win, inst, out) != 0;
}
static void sdl_pixels(void *win, int *w, int *h) {
    if (sdl_ver == 3) ((_Bool (*)(void *, int *, int *))sym("SDL_GetWindowSizeInPixels"))(win, w, h);
    else ((void (*)(void *, int *, int *))sym("SDL_Vulkan_GetDrawableSize"))(win, w, h);
}
static void sdl_needs(void *win, char *out, size_t cap) {   /* (the instance extensions SDL asks for) */
    out[0] = 0;
    const char *const *names = NULL;
    unsigned n = 0;
    const char *buf[16];
    if (sdl_ver == 3) {
        uint32_t k = 0;
        names = ((const char *const *(*)(uint32_t *))sym("SDL_Vulkan_GetInstanceExtensions"))(&k);
        n = k;
    } else {
        n = 16;
        if (((int (*)(void *, unsigned *, const char **))sym("SDL_Vulkan_GetInstanceExtensions"))(win, &n, buf)) names = buf;
        else n = 0;
    }
    for (unsigned i = 0; names && i < n; i++)
        snprintf(out + strlen(out), cap - strlen(out), "%s%s", i ? ", " : "", names[i]);
}

/* ---- names ---- */
static const char *type_name(VkPhysicalDeviceType t) {
    static const char *n[] = {"other", "integrated GPU", "discrete GPU", "virtual GPU", "CPU"};
    return (unsigned)t < 5 ? n[t] : "?";
}
static const char *mode_name(VkPresentModeKHR m) {
    static const char *n[] = {"IMMEDIATE", "MAILBOX", "FIFO", "FIFO_RELAXED"};
    return (unsigned)m < 4 ? n[m] : m == 1000111000 ? "SHARED_DEMAND_REFRESH" : m == 1000111001 ? "SHARED_CONTINUOUS_REFRESH"
         : m == 1000361000 ? "FIFO_LATEST_READY" : "?";
}
static const char *space_name(VkColorSpaceKHR c) {
    switch ((int)c) {
    case 0: return "SRGB_NONLINEAR";
    case 1000104001: return "DISPLAY_P3_NONLINEAR";
    case 1000104002: return "EXTENDED_SRGB_LINEAR";
    case 1000104003: return "DISPLAY_P3_LINEAR";
    case 1000104004: return "DCI_P3_NONLINEAR";
    case 1000104005: return "BT709_LINEAR";
    case 1000104006: return "BT709_NONLINEAR";
    case 1000104007: return "BT2020_LINEAR";
    case 1000104008: return "HDR10_ST2084";
    case 1000104009: return "DOLBYVISION";
    case 1000104010: return "HDR10_HLG";
    case 1000104011: return "ADOBERGB_LINEAR";
    case 1000104012: return "ADOBERGB_NONLINEAR";
    case 1000104013: return "PASS_THROUGH";
    case 1000104014: return "EXTENDED_SRGB_NONLINEAR";
    default: return "?";
    }
}
static const char *format_name(VkFormat f) {
    switch ((int)f) {
    case 37: return "R8G8B8A8_UNORM";
    case 43: return "R8G8B8A8_SRGB";
    case 44: return "B8G8R8A8_UNORM";
    case 50: return "B8G8R8A8_SRGB";
    case 58: return "A2R10G10B10_UNORM";
    case 64: return "A2B10G10R10_UNORM";
    case 97: return "R16G16B16A16_SFLOAT";
    case 122: return "B10G11R11_UFLOAT";
    default: return "?";
    }
}

static int has_ext(const VkExtensionProperties *e, uint32_t n, const char *name) {
    for (uint32_t i = 0; i < n; i++)
        if (!strcmp(e[i].extensionName, name)) return 1;
    return 0;
}
static VkExtensionProperties *device_exts(VkPhysicalDevice pd, uint32_t *n) {
    *n = 0;
    vkEnumerateDeviceExtensionProperties(pd, NULL, n, NULL);
    VkExtensionProperties *e = calloc(*n + 1, sizeof *e);
    vkEnumerateDeviceExtensionProperties(pd, NULL, n, e);
    return e;
}
static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}
static uint64_t footprint(void) {   /* (what the process costs the memory now) */
#ifdef __APPLE__
    task_vm_info_data_t vi;
    mach_msg_type_number_t n = TASK_VM_INFO_COUNT;
    return task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&vi, &n) == KERN_SUCCESS ? vi.phys_footprint : 0;
#else
    unsigned long size = 0, rss = 0;
    FILE *f = fopen("/proc/self/statm", "r");
    if (f) { if (fscanf(f, "%lu %lu", &size, &rss) != 2) rss = 0; fclose(f); }
    return (uint64_t)rss * (uint64_t)sysconf(_SC_PAGESIZE);
#endif
}

/* ---- 1. the instance and its devices ---- */
static VkInstance make_instance(int portability, int *surface_exts) {
    uint32_t n = 0;
    vkEnumerateInstanceExtensionProperties(NULL, &n, NULL);
    VkExtensionProperties *all = calloc(n + 1, sizeof *all);
    vkEnumerateInstanceExtensionProperties(NULL, &n, all);
    const char *exts[12];
    uint32_t k = 0;
    exts[k++] = VK_KHR_SURFACE_EXTENSION_NAME;
#ifdef __APPLE__
    static const char *ws[] = {"VK_EXT_metal_surface"};
#else
    static const char *ws[] = {"VK_KHR_xlib_surface", "VK_KHR_xcb_surface", "VK_KHR_wayland_surface"};
#endif
    *surface_exts = 0;
    for (size_t i = 0; i < sizeof ws / sizeof *ws; i++)
        if (has_ext(all, n, ws[i])) exts[k++] = ws[i], (*surface_exts)++;
    /* (the HDR row's: the extra colour spaces; capabilities2 as vk_main's HDR path asks for them) */
    if (has_ext(all, n, VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME)) exts[k++] = VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME;
    VkInstanceCreateFlags flags = 0;
    if (portability) {
        if (!has_ext(all, n, "VK_KHR_portability_enumeration")) { free(all); return VK_NULL_HANDLE; }
        exts[k++] = "VK_KHR_portability_enumeration";
        flags |= 0x00000001;   /* (VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR) */
    }
    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "relink-vk-probe";
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ci = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ci.flags = flags;
    ci.pApplicationInfo = &app;
    ci.enabledExtensionCount = k;
    ci.ppEnabledExtensionNames = exts;
    VkInstance inst = VK_NULL_HANDLE;
    const VkResult r = vkCreateInstance(&ci, NULL, &inst);
    free(all);
    if (r != VK_SUCCESS) { FAIL("vkCreateInstance%s: %d", portability ? " (portability)" : "", r); return VK_NULL_HANDLE; }
    return inst;
}

typedef struct {
    VkPhysicalDevice pd;
    VkPhysicalDeviceProperties p;
    int host_mem, mesh, portability_subset;
    VkDeviceSize host_align;
} Dev;

static int list_devices(VkInstance inst, Dev *out, int max) {
    uint32_t n = 0;
    vkEnumeratePhysicalDevices(inst, &n, NULL);
    VkPhysicalDevice pds[16];
    if (n > 16) n = 16;
    vkEnumeratePhysicalDevices(inst, &n, pds);
    for (uint32_t i = 0; i < n && (int)i < max; i++) {
        Dev *d = &out[i];
        memset(d, 0, sizeof *d);
        d->pd = pds[i];
        vkGetPhysicalDeviceProperties(pds[i], &d->p);
        uint32_t ne;
        VkExtensionProperties *e = device_exts(pds[i], &ne);
        d->host_mem = has_ext(e, ne, VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME);
        d->mesh = has_ext(e, ne, "VK_EXT_mesh_shader");
        d->portability_subset = has_ext(e, ne, "VK_KHR_portability_subset");
        free(e);
        VkPhysicalDeviceDriverProperties drv = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
        VkPhysicalDeviceExternalMemoryHostPropertiesEXT hp = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_MEMORY_HOST_PROPERTIES_EXT};
        if (d->host_mem) drv.pNext = &hp;
        VkPhysicalDeviceProperties2 p2 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &drv};
        vkGetPhysicalDeviceProperties2(pds[i], &p2);
        d->host_align = hp.minImportedHostPointerAlignment;
        printf("  device %u: %s, %s, Vulkan %u.%u.%u, driver %s (%s)%s\n", i, d->p.deviceName, type_name(d->p.deviceType),
               VK_API_VERSION_MAJOR(d->p.apiVersion), VK_API_VERSION_MINOR(d->p.apiVersion), VK_API_VERSION_PATCH(d->p.apiVersion),
               drv.driverName, drv.driverInfo, d->p.apiVersion < VK_API_VERSION_1_3 ? ": below 1.3, the renderer skips it" : "");
        NOTE("mesh shaders %s; portability subset %s; external host memory %s", d->mesh ? "yes" : "no (the fallback)",
             d->portability_subset ? "yes" : "no", d->host_mem ? "yes" : "no");
        if (d->host_mem) {
            static const struct { VkExternalMemoryHandleTypeFlagBits t; const char *n; } types[] = {
                {VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, "host allocation"},
                {VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_MAPPED_FOREIGN_MEMORY_BIT_EXT, "host mapped foreign memory"},
                {VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, "dma-buf"},
                {VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT, "opaque fd"}};
            char line[400] = "";
            for (size_t t = 0; t < sizeof types / sizeof *types; t++) {
                VkPhysicalDeviceExternalBufferInfo bi = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_BUFFER_INFO};
                bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
                bi.handleType = types[t].t;
                VkExternalBufferProperties ep = {VK_STRUCTURE_TYPE_EXTERNAL_BUFFER_PROPERTIES};
                vkGetPhysicalDeviceExternalBufferProperties(pds[i], &bi, &ep);
                const VkExternalMemoryFeatureFlags f = ep.externalMemoryProperties.externalMemoryFeatures;
                if (f) snprintf(line + strlen(line), sizeof line - strlen(line), "%s%s (%s%s%s)", line[0] ? ", " : "",
                                types[t].n, f & VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT ? "import" : "",
                                f & VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT ? " export" : "",
                                f & VK_EXTERNAL_MEMORY_FEATURE_DEDICATED_ONLY_BIT ? " dedicated only" : "");
            }
            NOTE("minImportedHostPointerAlignment %llu; buffer handle types: %s", (unsigned long long)d->host_align,
                 line[0] ? line : "none");
        }
        VkPhysicalDeviceMemoryProperties mp;
        vkGetPhysicalDeviceMemoryProperties(pds[i], &mp);
        for (uint32_t h = 0; h < mp.memoryHeapCount; h++)
            NOTE("heap %u: %llu MB%s", h, (unsigned long long)(mp.memoryHeaps[h].size >> 20),
                 mp.memoryHeaps[h].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT ? ", device-local" : "");
    }
    return (int)(n < (uint32_t)max ? n : (uint32_t)max);
}

/* pick_device's choice (gpu/vk/vk_main.cpp): Vulkan 1.3; discrete over integrated over the rest; the newer driver */
static int pick(const Dev *d, int n, int want) {
    if (want >= 0) return want < n && d[want].p.apiVersion >= VK_API_VERSION_1_3 ? want : -1;
    int best = -1, best_score = -1;
    uint32_t best_driver = 0;
    for (int i = 0; i < n; i++) {
        if (d[i].p.apiVersion < VK_API_VERSION_1_3) continue;
        const int s = d[i].p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 2 : d[i].p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
        if (s > best_score || (s == best_score && d[i].p.driverVersion > best_driver))
            best = i, best_score = s, best_driver = d[i].p.driverVersion;
    }
    return best;
}

/* ---- the device ---- */
static const Dev *probe_dev;   /* (the picked device, for the start-up screen path's buffers) */
typedef struct {
    VkDevice dev;
    VkQueue q;
    uint32_t qf;
    VkCommandPool pool;
    VkCommandBuffer cmd;
    VkFence fence;
} Gpu;

static int make_device(const Dev *d, VkSurfaceKHR surface, Gpu *g) {
    uint32_t nq = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(d->pd, &nq, NULL);
    VkQueueFamilyProperties qp[16];
    if (nq > 16) nq = 16;
    vkGetPhysicalDeviceQueueFamilyProperties(d->pd, &nq, qp);
    g->qf = UINT32_MAX;
    for (uint32_t i = 0; i < nq && g->qf == UINT32_MAX; i++) {
        VkBool32 present = VK_TRUE;
        if (surface) vkGetPhysicalDeviceSurfaceSupportKHR(d->pd, i, surface, &present);
        if ((qp[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present) g->qf = i;
    }
    if (g->qf == UINT32_MAX) { FAIL("no queue family with graphics%s", surface ? " and present" : ""); return 0; }
    const char *exts[4];
    uint32_t k = 0;
    if (surface) exts[k++] = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    if (d->host_mem) exts[k++] = VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME;
    if (d->portability_subset) exts[k++] = "VK_KHR_portability_subset";   /* (required when the device has it) */
    const float prio = 1.0f;
    VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qi.queueFamilyIndex = g->qf, qi.queueCount = 1, qi.pQueuePriorities = &prio;
    VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    f13.synchronization2 = VK_TRUE;   /* (the renderer's barriers: vkCmdPipelineBarrier2) */
    VkDeviceCreateInfo ci = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    if (d->p.apiVersion >= VK_API_VERSION_1_3) ci.pNext = &f13;
    ci.queueCreateInfoCount = 1, ci.pQueueCreateInfos = &qi, ci.enabledExtensionCount = k, ci.ppEnabledExtensionNames = exts;
    VkResult r = vkCreateDevice(d->pd, &ci, NULL, &g->dev);
    if (r != VK_SUCCESS) { FAIL("vkCreateDevice: %d", r); return 0; }
    vkGetDeviceQueue(g->dev, g->qf, 0, &g->q);
    VkCommandPoolCreateInfo pi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, pi.queueFamilyIndex = g->qf;
    vkCreateCommandPool(g->dev, &pi, NULL, &g->pool);
    VkCommandBufferAllocateInfo ai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = g->pool, ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, ai.commandBufferCount = 1;
    vkAllocateCommandBuffers(g->dev, &ai, &g->cmd);
    VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    vkCreateFence(g->dev, &fi, NULL, &g->fence);
    OK("device made on %s (queue family %u; %s%s%s)", d->p.deviceName, g->qf, surface ? "swapchain" : "no swapchain",
       d->host_mem ? ", external host memory" : "", d->portability_subset ? ", portability subset" : "");
    return 1;
}
static void begin(Gpu *g) {
    vkResetCommandBuffer(g->cmd, 0);
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(g->cmd, &bi);
}
static VkResult submit_wait(Gpu *g) {
    vkEndCommandBuffer(g->cmd);
    VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1, si.pCommandBuffers = &g->cmd;
    vkResetFences(g->dev, 1, &g->fence);
    VkResult r = vkQueueSubmit(g->q, 1, &si, g->fence);
    if (r == VK_SUCCESS) r = vkWaitForFences(g->dev, 1, &g->fence, VK_TRUE, 5000000000ull);
    return r;
}

/* ---- 2. the surface and the swapchain ---- */
static void surface_report(const Dev *d, VkSurfaceKHR s, VkSurfaceCapabilitiesKHR *caps, VkSurfaceFormatKHR *fmt,
                           VkPresentModeKHR *modes, uint32_t *n_modes) {
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(d->pd, s, caps);
    OK("surface: images %u to %u%s, current extent %ux%u, usage %#x%s", caps->minImageCount, caps->maxImageCount,
       caps->maxImageCount ? "" : " (no maximum)", caps->currentExtent.width, caps->currentExtent.height,
       caps->supportedUsageFlags, caps->supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT ? " (transfer dst)" : "");
    uint32_t n = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(d->pd, s, &n, NULL);
    VkSurfaceFormatKHR *f = calloc(n + 1, sizeof *f);
    vkGetPhysicalDeviceSurfaceFormatsKHR(d->pd, s, &n, f);
    int hdr10 = 0, ext_srgb = 0;
    *fmt = f[0];
    for (uint32_t i = 0; i < n; i++) {   /* (one line a format, its colour spaces after it) */
        if (f[i].format == VK_FORMAT_B8G8R8A8_UNORM && f[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) *fmt = f[i];
        hdr10 |= f[i].colorSpace == VK_COLOR_SPACE_HDR10_ST2084_EXT;
        ext_srgb |= f[i].colorSpace == VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT || f[i].colorSpace == VK_COLOR_SPACE_EXTENDED_SRGB_NONLINEAR_EXT;
        int seen = 0;
        for (uint32_t j = 0; j < i && !seen; j++) seen = f[j].format == f[i].format;
        if (seen) continue;
        char line[600] = "";
        for (uint32_t j = i; j < n; j++)
            if (f[j].format == f[i].format)
                snprintf(line + strlen(line), sizeof line - strlen(line), "%s%s", line[0] ? ", " : "", space_name(f[j].colorSpace));
        NOTE("format %s (%d): %s", format_name(f[i].format), f[i].format, line);
    }
    NOTE("HDR10 (ST 2084): %s; extended sRGB: %s", hdr10 ? "yes" : "no", ext_srgb ? "yes" : "no");
    free(f);
    vkGetPhysicalDeviceSurfacePresentModesKHR(d->pd, s, &n, NULL);
    if (n > 16) n = 16;
    vkGetPhysicalDeviceSurfacePresentModesKHR(d->pd, s, &n, modes);
    *n_modes = n;
    char line[200] = "";
    for (uint32_t i = 0; i < n; i++)
        snprintf(line + strlen(line), sizeof line - strlen(line), "%s%s", i ? ", " : "", mode_name(modes[i]));
    NOTE("present modes: %s", line);
}

/* ---- the renderer's start-up screen path (gpu/vk/vk_menu.cpp copy_over): a picture drawn by the CPU into a host-visible
   buffer, copied onto the swapchain image in TRANSFER_DST layout after a transfer-to-transfer vkCmdPipelineBarrier2, as one
   region or as one region a run of pixels (a "keyed" bitmap, the menu's: hundreds of regions) ---- */
static int find_type(const VkPhysicalDeviceMemoryProperties *mp, uint32_t bits, VkMemoryPropertyFlags want) {
    for (uint32_t i = 0; i < mp->memoryTypeCount; i++)
        if ((bits >> i & 1) && (mp->memoryTypes[i].propertyFlags & want) == want) return (int)i;
    for (uint32_t i = 0; i < mp->memoryTypeCount; i++)
        if (bits >> i & 1) return (int)i;
    return -1;
}
typedef struct { VkBuffer buf; VkDeviceMemory mem; uint8_t *map; VkDeviceSize size; } HostBuf;
static int host_buffer(const Dev *d, Gpu *g, VkDeviceSize size, VkBufferUsageFlags usage, HostBuf *b) {
    memset(b, 0, sizeof *b);
    VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = size, bi.usage = usage;
    if (vkCreateBuffer(g->dev, &bi, NULL, &b->buf) != VK_SUCCESS) return 0;
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(g->dev, b->buf, &req);
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(d->pd, &mp);
    const int type = find_type(&mp, req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size, ai.memoryTypeIndex = (uint32_t)type;
    if (type < 0 || vkAllocateMemory(g->dev, &ai, NULL, &b->mem) != VK_SUCCESS) return 0;
    vkBindBufferMemory(g->dev, b->buf, b->mem, 0);
    if (vkMapMemory(g->dev, b->mem, 0, VK_WHOLE_SIZE, 0, (void **)&b->map) != VK_SUCCESS) return 0;
    b->size = size;
    return 1;
}
static void host_buffer_free(Gpu *g, HostBuf *b) {
    if (b->buf) vkDestroyBuffer(g->dev, b->buf, NULL);
    if (b->mem) vkFreeMemory(g->dev, b->mem, NULL);
    memset(b, 0, sizeof *b);
}
static uint32_t picture_px(uint32_t x, uint32_t y, uint32_t w, uint32_t h) {   /* (B, G, R, A in memory: B8G8R8A8) */
    const uint32_t r = 255 * x / (w ? w : 1), gr = 255 * y / (h ? h : 1), bl = 255 - r;
    return bl | gr << 8 | r << 16 | 0xFFu << 24;
}
static void transfer_barrier(Gpu *g) {   /* (menu_record's, before copy_over) */
    VkMemoryBarrier2 mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    mb.srcStageMask = mb.dstStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
    mb.srcAccessMask = mb.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    VkDependencyInfo di = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    di.memoryBarrierCount = 1, di.pMemoryBarriers = &mb;
    vkCmdPipelineBarrier2(g->cmd, &di);
}
/* the picture (pw x ph) at (x, y): one region, or keyed (two runs a line, its middle left out) */
static uint32_t record_copy(Gpu *g, VkImage img, HostBuf *pic, uint32_t pw, uint32_t ph, int32_t x, int32_t y, int keyed) {
    static VkBufferImageCopy at[4096];
    uint32_t n = 0;
    if (!keyed) {
        VkBufferImageCopy c = {0};
        c.bufferRowLength = pw;
        c.imageSubresource = (VkImageSubresourceLayers){VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        c.imageOffset = (VkOffset3D){x, y, 0};
        c.imageExtent = (VkExtent3D){pw, ph, 1};
        at[n++] = c;
    } else {
        for (uint32_t ry = 0; ry < ph && n + 2 <= 4096; ry++)
            for (int k = 0; k < 2; k++) {   /* (the line's left and right thirds: copy_over's runs, offsets within the bitmap) */
                VkBufferImageCopy c = {0};
                const uint32_t rx = k ? 2 * pw / 3 : 0, rw = pw / 3;
                c.bufferOffset = ((uint64_t)ry * pw + rx) * 4;
                c.bufferRowLength = pw;
                c.imageSubresource = (VkImageSubresourceLayers){VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
                c.imageOffset = (VkOffset3D){x + (int32_t)rx, y + (int32_t)ry, 0};
                c.imageExtent = (VkExtent3D){rw, 1, 1};
                at[n++] = c;
            }
    }
    vkCmdCopyBufferToImage(g->cmd, pic->buf, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, n, at);
    return n;
}
/* frame 0's check: the image read back where each picture went, against the picture (keyed: only its two runs) */
static void copy_check(Gpu *g, VkImage img, VkExtent2D e, HostBuf *pic, uint32_t pw, uint32_t ph, const int32_t at[2][2],
                       const uint32_t regions[2], const Dev *d) {
    HostBuf rb;
    if (!host_buffer(d, g, (VkDeviceSize)e.width * e.height * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, &rb)) {
        FAIL("start-up screen path: no read-back buffer");
        return;
    }
    begin(g);
    VkImageMemoryBarrier b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    b.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(g->cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &b);
    VkBufferImageCopy c = {0};
    c.imageSubresource = (VkImageSubresourceLayers){VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageExtent = (VkExtent3D){e.width, e.height, 1};
    vkCmdCopyImageToBuffer(g->cmd, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb.buf, 1, &c);
    b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    b.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT, b.dstAccessMask = 0;
    vkCmdPipelineBarrier(g->cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, NULL, 0, NULL, 1, &b);
    VkBufferMemoryBarrier hb = {VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
    hb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, hb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    hb.srcQueueFamilyIndex = hb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    hb.buffer = rb.buf, hb.size = VK_WHOLE_SIZE;
    vkCmdPipelineBarrier(g->cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 0, NULL, 1, &hb, 0, NULL);
    const VkResult r = submit_wait(g);
    for (int k = 0; k < 2 && r == VK_SUCCESS; k++) {
        uint64_t bad = 0, checked = 0;
        for (uint32_t y = 0; y < ph; y++)
            for (uint32_t x = 0; x < pw; x++) {
                if (k && x >= pw / 3 && x < 2 * pw / 3) continue;   /* (the keyed picture's middle is not copied) */
                if (k && x >= 2 * pw / 3 + pw / 3) continue;
                const uint32_t want = ((const uint32_t *)pic->map)[(uint64_t)y * pw + x];
                const uint32_t got = ((const uint32_t *)rb.map)[(uint64_t)(at[k][1] + (int32_t)y) * e.width + (uint32_t)(at[k][0] + (int32_t)x)];
                checked++, bad += got != want;
            }
        if (!bad) OK("start-up screen path, %s (%u region%s): %llu pixels copied from host memory onto the swapchain image, read back exact",
                     k ? "keyed" : "one region", regions[k], regions[k] == 1 ? "" : "s", (unsigned long long)checked);
        else FAIL("start-up screen path, %s (%u regions): %llu of %llu pixels differ on the swapchain image", k ? "keyed" : "one region",
                  regions[k], (unsigned long long)bad, (unsigned long long)checked);
    }
    if (r != VK_SUCCESS) FAIL("start-up screen path: the read-back's submit %d", r);
    host_buffer_free(g, &rb);
}

static void present_test(Gpu *g, VkSurfaceKHR s, const VkSurfaceCapabilitiesKHR *caps, VkSurfaceFormatKHR fmt,
                         VkExtent2D extent, VkPresentModeKHR mode, int frames) {
    VkSwapchainCreateInfoKHR ci = {VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    ci.surface = s;
    ci.minImageCount = caps->minImageCount + 1;
    if (caps->maxImageCount && ci.minImageCount > caps->maxImageCount) ci.minImageCount = caps->maxImageCount;
    ci.imageFormat = fmt.format, ci.imageColorSpace = fmt.colorSpace, ci.imageExtent = extent, ci.imageArrayLayers = 1;
    ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                    (caps->supportedUsageFlags & (VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT));
    ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.preTransform = caps->currentTransform;
    ci.compositeAlpha = caps->supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR
                      : (VkCompositeAlphaFlagBitsKHR)(caps->supportedCompositeAlpha & -caps->supportedCompositeAlpha);
    ci.presentMode = mode, ci.clipped = VK_TRUE;
    VkSwapchainKHR sc;
    VkResult r = vkCreateSwapchainKHR(g->dev, &ci, NULL, &sc);
    if (r != VK_SUCCESS) { FAIL("swapchain (%s): vkCreateSwapchainKHR %d", mode_name(mode), r); return; }
    uint32_t n = 0;
    vkGetSwapchainImagesKHR(g->dev, sc, &n, NULL);
    VkImage img[16];
    if (n > 16) n = 16;
    vkGetSwapchainImagesKHR(g->dev, sc, &n, img);
    VkSemaphoreCreateInfo si = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VkSemaphore acquired, done;
    vkCreateSemaphore(g->dev, &si, NULL, &acquired);
    vkCreateSemaphore(g->dev, &si, NULL, &done);
    const int clear = (ci.imageUsage & VK_IMAGE_USAGE_TRANSFER_DST_BIT) != 0;
    /* (the start-up screen's path, on FIFO's run: a picture a third of the window each way, twice: one region at the left,
       keyed at the right; checked on frame 0 when the image can be read back) */
    HostBuf pic = {0};
    const uint32_t pw = extent.width / 3, ph = extent.height / 3;
    const int32_t at[2][2] = {{(int32_t)(extent.width / 12), (int32_t)(extent.height / 3)},
                              {(int32_t)(extent.width - extent.width / 12 - pw), (int32_t)(extent.height / 3)}};
    uint32_t regions[2] = {0, 0};
    const int copies = clear && mode == VK_PRESENT_MODE_FIFO_KHR && vkCmdPipelineBarrier2 && pw && ph &&
                       host_buffer(probe_dev, g, (VkDeviceSize)pw * ph * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &pic);
    if (copies)
        for (uint32_t y = 0; y < ph; y++)
            for (uint32_t x = 0; x < pw; x++) ((uint32_t *)pic.map)[(uint64_t)y * pw + x] = picture_px(x, y, pw, ph);
    double first = 0, last = 0;
    int shown = 0;
    for (int f = 0; f < frames; f++) {
        if (SDL_PumpEvents) SDL_PumpEvents();
        uint32_t idx;
        r = vkAcquireNextImageKHR(g->dev, sc, 2000000000ull, acquired, VK_NULL_HANDLE, &idx);
        if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) { FAIL("swapchain (%s): vkAcquireNextImageKHR %d at frame %d", mode_name(mode), r, f); break; }
        begin(g);
        VkImageMemoryBarrier b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = img[idx];
        b.subresourceRange = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        b.newLayout = clear ? VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL : VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        b.dstAccessMask = clear ? VK_ACCESS_TRANSFER_WRITE_BIT : 0;
        vkCmdPipelineBarrier(g->cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &b);
        if (clear) {
            const float t = (float)f / (float)(frames > 1 ? frames - 1 : 1);
            VkClearColorValue c = {{0.1f + 0.6f * t, 0.3f, 0.7f - 0.5f * t, 1.0f}};
            vkCmdClearColorImage(g->cmd, img[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &c, 1, &b.subresourceRange);
            if (copies) {
                transfer_barrier(g);
                regions[0] = record_copy(g, img[idx], &pic, pw, ph, at[0][0], at[0][1], 0);
                regions[1] = record_copy(g, img[idx], &pic, pw, ph, at[1][0], at[1][1], 1);
            }
            b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, b.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
            b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, b.dstAccessMask = 0;
            vkCmdPipelineBarrier(g->cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, NULL, 0, NULL, 1, &b);
        }
        vkEndCommandBuffer(g->cmd);
        const VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        VkSubmitInfo sub = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
        sub.waitSemaphoreCount = 1, sub.pWaitSemaphores = &acquired, sub.pWaitDstStageMask = &wait_stage;
        sub.commandBufferCount = 1, sub.pCommandBuffers = &g->cmd;
        sub.signalSemaphoreCount = 1, sub.pSignalSemaphores = &done;
        vkResetFences(g->dev, 1, &g->fence);
        r = vkQueueSubmit(g->q, 1, &sub, g->fence);
        if (r != VK_SUCCESS) { FAIL("swapchain (%s): vkQueueSubmit %d", mode_name(mode), r); break; }
        VkPresentInfoKHR pi = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        pi.waitSemaphoreCount = 1, pi.pWaitSemaphores = &done, pi.swapchainCount = 1, pi.pSwapchains = &sc, pi.pImageIndices = &idx;
        r = vkQueuePresentKHR(g->q, &pi);
        vkWaitForFences(g->dev, 1, &g->fence, VK_TRUE, 2000000000ull);
        if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) { FAIL("swapchain (%s): vkQueuePresentKHR %d at frame %d", mode_name(mode), r, f); break; }
        last = now_ms();
        if (!shown++) first = last;
        if (copies && f == 0 && (ci.imageUsage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT)) {
            vkQueueWaitIdle(g->q);
            copy_check(g, img[idx], extent, &pic, pw, ph, at, regions, probe_dev);
        }
    }
    if (copies) host_buffer_free(g, &pic);
    vkDeviceWaitIdle(g->dev);
    if (shown == frames)
        OK("swapchain (%s): %u images %ux%u, %d %s frames presented, %.2f ms apart", mode_name(mode), n, extent.width,
           extent.height, shown, clear ? "cleared" : "uncleared", shown > 1 ? (last - first) / (shown - 1) : 0.0);
    vkDestroySemaphore(g->dev, acquired, NULL);
    vkDestroySemaphore(g->dev, done, NULL);
    vkDestroySwapchainKHR(g->dev, sc, NULL);
}

/* ---- 3. host memory as the guest window ---- */
#define GUEST_BASE 0x100000000000ULL   /* (third_party/a64-kit/rt/a64.h A64_HOST_BASE) */
#define GUEST_SPACE (1ULL << 39)


/* one import: the memory and a buffer over it; 0 when the driver refuses, with why */
static int import_one(const Dev *d, Gpu *g, uint8_t *p, VkDeviceSize size, VkDeviceMemory *mem, VkBuffer *buf, char *why,
                      size_t cap) {
    *mem = VK_NULL_HANDLE, *buf = VK_NULL_HANDLE;
    VkMemoryHostPointerPropertiesEXT hp = {VK_STRUCTURE_TYPE_MEMORY_HOST_POINTER_PROPERTIES_EXT};
    VkResult r = vkGetMemoryHostPointerPropertiesEXT(g->dev, VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, p, &hp);
    if (r != VK_SUCCESS || !hp.memoryTypeBits) {
        snprintf(why, cap, "vkGetMemoryHostPointerPropertiesEXT %d, memory types %#x", r, hp.memoryTypeBits);
        return 0;
    }
    VkExternalMemoryBufferCreateInfo eb = {VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO};
    eb.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT;
    VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, &eb};
    bi.size = size;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    r = vkCreateBuffer(g->dev, &bi, NULL, buf);
    if (r != VK_SUCCESS) { snprintf(why, cap, "vkCreateBuffer %d", r); return 0; }
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(g->dev, *buf, &req);
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(d->pd, &mp);
    const int type = find_type(&mp, hp.memoryTypeBits & req.memoryTypeBits,
                               VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (type < 0) {
        snprintf(why, cap, "no memory type both the pointer (%#x) and the buffer (%#x) take", hp.memoryTypeBits, req.memoryTypeBits);
        vkDestroyBuffer(g->dev, *buf, NULL), *buf = VK_NULL_HANDLE;
        return 0;
    }
    VkImportMemoryHostPointerInfoEXT imp = {VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT};
    imp.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, imp.pHostPointer = p;
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &imp};
    ai.allocationSize = size, ai.memoryTypeIndex = (uint32_t)type;
    r = vkAllocateMemory(g->dev, &ai, NULL, mem);
    if (r != VK_SUCCESS) {
        snprintf(why, cap, "vkAllocateMemory %d (memory type %d)", r, type);
        vkDestroyBuffer(g->dev, *buf, NULL), *buf = VK_NULL_HANDLE, *mem = VK_NULL_HANDLE;
        return 0;
    }
    r = vkBindBufferMemory(g->dev, *buf, *mem, 0);
    if (r != VK_SUCCESS) {
        snprintf(why, cap, "vkBindBufferMemory %d", r);
        vkDestroyBuffer(g->dev, *buf, NULL), vkFreeMemory(g->dev, *mem, NULL);
        *buf = VK_NULL_HANDLE, *mem = VK_NULL_HANDLE;
        return 0;
    }
    snprintf(why, cap, "memory type %d, flags %#x", type, mp.memoryTypes[type].propertyFlags);
    return 1;
}

static void import_test(const Dev *d, Gpu *g) {
    if (!d->host_mem) { NOTE("host memory import: the device has no VK_EXT_external_memory_host"); return; }
    const VkDeviceSize align = d->host_align ? d->host_align : 4096;
    uint8_t *base = mmap((void *)GUEST_BASE, GUEST_SPACE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_NORESERVE, -1, 0);
    if (base == MAP_FAILED) { FAIL("host memory import: no 512 GB reservation (MAP_NORESERVE)"); return; }
    OK("guest-window reservation: 512 GB at %p%s", (void *)base, base == (uint8_t *)GUEST_BASE ? " (the guest base)" : "");
    const VkDeviceSize size = 16ull << 20;
    struct { uint64_t off; int touch; const char *what; } cases[] = {
        {1ull << 30, 0, "untouched"}, {2ull << 30, 1, "touched"}, {(3ull << 30) + 4096, 0, "4 KB off the alignment"}};
    for (size_t c = 0; c < sizeof cases / sizeof *cases; c++) {
        uint8_t *p = base + cases[c].off;
        if (cases[c].touch) memset(p, 0x11, size);
        VkDeviceMemory mem;
        VkBuffer buf;
        char why[200];
        const int aligned = ((uintptr_t)p % align) == 0;
        if (!import_one(d, g, p, size, &mem, &buf, why, sizeof why)) {
            if (aligned) FAIL("host memory import, 16 MB %s at +%#llx: %s", cases[c].what, (unsigned long long)cases[c].off, why);
            else OK("host memory import, 16 MB %s at +%#llx: refused, as the alignment (%llu) asks: %s", cases[c].what,
                    (unsigned long long)cases[c].off, (unsigned long long)align, why);
            continue;
        }
        /* the GPU fills it, the CPU reads; the CPU writes, the GPU copies, the CPU reads the copy */
        begin(g);
        vkCmdFillBuffer(g->cmd, buf, 0, VK_WHOLE_SIZE, 0xA5A5A5A5u);
        VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, mb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(g->cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
        VkResult r = submit_wait(g);
        const int filled = r == VK_SUCCESS && p[0] == 0xA5 && p[size / 2] == 0xA5 && p[size - 1] == 0xA5;
        for (int i = 0; i < 4096; i++) p[i] = (uint8_t)(i * 7 + 3);
        begin(g);
        VkBufferCopy region = {0, 8ull << 20, 4096};
        vkCmdCopyBuffer(g->cmd, buf, buf, 1, &region);
        vkCmdPipelineBarrier(g->cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
        r = submit_wait(g);
        int copied = r == VK_SUCCESS;
        for (int i = 0; copied && i < 4096; i++) copied = p[(8 << 20) + i] == (uint8_t)(i * 7 + 3);
        if (filled && copied && !aligned)
            OK("host memory import, 16 MB %s at +%#llx: taken although the alignment is %llu (beyond what Vulkan promises); %s;"
               " the GPU's fill and copy as the CPU's", cases[c].what, (unsigned long long)cases[c].off, (unsigned long long)align, why);
        else if (filled && copied)
            OK("host memory import, 16 MB %s at +%#llx: %s; the GPU's fill read by the CPU, the CPU's bytes copied by the GPU",
               cases[c].what, (unsigned long long)cases[c].off, why);
        else
            FAIL("host memory import, 16 MB %s at +%#llx: imported (%s), but %s (submit %d)", cases[c].what,
                 (unsigned long long)cases[c].off, why, !filled ? "the CPU did not see the GPU's fill" : "the GPU's copy was not the CPU's bytes", r);
        vkDestroyBuffer(g->dev, buf, NULL);
        vkFreeMemory(g->dev, mem, NULL);
    }
    /* a big untouched import: does the driver touch or wire it? */
    {
        uint8_t *p = base + (8ull << 30);
        const VkDeviceSize big = 256ull << 20;
        const uint64_t before = footprint();
        VkDeviceMemory mem;
        VkBuffer buf;
        char why[200];
        if (import_one(d, g, p, big, &mem, &buf, why, sizeof why)) {
            const uint64_t after = footprint();
            OK("host memory import, 256 MB untouched: %s; the process grew by %lld MB", why,
               (long long)((int64_t)(after - before) >> 20));
            vkDestroyBuffer(g->dev, buf, NULL);
            vkFreeMemory(g->dev, mem, NULL);
        } else {
            FAIL("host memory import, 256 MB untouched: %s", why);
        }
    }
    munmap(base, GUEST_SPACE);
}

int main(int argc, char **argv) {
    int want_device = -1, portability = 0, frames = 90, window = 1;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--device") && i + 1 < argc) want_device = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--portability")) portability = 1;
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--no-window")) window = 0;
    }
    if (want_device < 0 && getenv("RX_VK_DEVICE") && *getenv("RX_VK_DEVICE")) want_device = atoi(getenv("RX_VK_DEVICE"));
    setvbuf(stdout, NULL, _IOLBF, 0);

    printf("==> the Vulkan loader\n");
    if (!vk_open()) { FAIL("no Vulkan loader (%s)", vk_names[0]); return 1; }
    VkInstance inst = VK_NULL_HANDLE;
    vkEnumerateInstanceVersion = (PFN_vkEnumerateInstanceVersion)vkGetInstanceProcAddr(NULL, "vkEnumerateInstanceVersion");
    vkEnumerateInstanceExtensionProperties =
        (PFN_vkEnumerateInstanceExtensionProperties)vkGetInstanceProcAddr(NULL, "vkEnumerateInstanceExtensionProperties");
    vkCreateInstance = (PFN_vkCreateInstance)vkGetInstanceProcAddr(NULL, "vkCreateInstance");
    uint32_t version = VK_API_VERSION_1_0;
    if (vkEnumerateInstanceVersion) vkEnumerateInstanceVersion(&version);
    OK("%s, Vulkan %u.%u.%u", vk_path, VK_API_VERSION_MAJOR(version), VK_API_VERSION_MINOR(version), VK_API_VERSION_PATCH(version));

    printf("\n==> the devices the renderer's instance sees (no portability enumeration)\n");
    int surface_exts = 0;
    inst = make_instance(0, &surface_exts);
    if (!inst) return 1;
    load_vk(inst);
    Dev devs[16];
    int n = list_devices(inst, devs, 16);
    if (!n) FAIL("no device");
    printf("\n==> with VK_KHR_portability_enumeration (MoltenVK and other portability drivers)\n");
    int dummy;
    VkInstance pinst = make_instance(1, &dummy);
    if (pinst) {
        reload_vk(pinst);
        Dev pdevs[16];
        list_devices(pinst, pdevs, 16);
        if (portability) {   /* (the window and imports on this instance: --device picks among its devices) */
            reload_vk(inst);
            vkDestroyInstance(inst, NULL);
            inst = pinst, pinst = VK_NULL_HANDLE;
            reload_vk(inst);
            n = list_devices(inst, devs, 16);
        } else {
            vkDestroyInstance(pinst, NULL);
            reload_vk(inst);
        }
    } else NOTE("the loader has no VK_KHR_portability_enumeration");
    const int pick_i = pick(devs, n, want_device);
    if (pick_i < 0) { FAIL("no Vulkan 1.3 device to pick%s", want_device >= 0 ? " (--device)" : ""); return 1; }
    printf("\n==> the renderer's pick: device %d, %s\n", pick_i, devs[pick_i].p.deviceName);
    const Dev *d = &devs[pick_i];
    probe_dev = d;

    VkSurfaceKHR surface = VK_NULL_HANDLE;
    void *win = NULL;
    printf("\n==> a window and its surface\n");
#ifndef __APPLE__
    if (window && !getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY")) { NOTE("skipped: no display (DISPLAY, WAYLAND_DISPLAY)"); window = 0; }
#endif
    if (!window) NOTE("no window: --no-window, or no display");
    else if (!surface_exts) FAIL("the loader has no window-system surface extension");
    else if (!sdl_open()) FAIL("no SDL3 or SDL2 library");
    else {
#ifdef __APPLE__
        SDL_SetHint_("SDL_VULKAN_LIBRARY", vk_path);   /* (as host/posix/display_sdl.c: the instance's own loader) */
#endif
        if (!sdl_init_video()) { NOTE("skipped: SDL's video did not start (%s): no display here?", SDL_GetError()); window = 0; }
        else if (!(win = sdl_window(640, 360))) FAIL("SDL_CreateWindow: %s", SDL_GetError());
        else {
            char need[300];
            sdl_needs(win, need, sizeof need);
            OK("SDL%d, video driver %s; SDL asks for: %s", sdl_ver, SDL_GetCurrentVideoDriver ? SDL_GetCurrentVideoDriver() : "?", need);
            if (!sdl_surface(win, inst, &surface)) FAIL("SDL_Vulkan_CreateSurface: %s", SDL_GetError());
            else OK("surface made through the instance's own extensions");
        }
    }
    Gpu g = {0};
    if (make_device(d, surface, &g)) {
        if (surface) {
            VkSurfaceCapabilitiesKHR caps;
            VkSurfaceFormatKHR fmt;
            VkPresentModeKHR modes[16];
            uint32_t n_modes = 0;
            surface_report(d, surface, &caps, &fmt, modes, &n_modes);
            int w = 640, h = 360;
            sdl_pixels(win, &w, &h);
            VkExtent2D extent = caps.currentExtent.width != UINT32_MAX ? caps.currentExtent : (VkExtent2D){(uint32_t)w, (uint32_t)h};
            /* (FIFO, which every surface has; MAILBOX and IMMEDIATE, the renderer's others, where the surface has them) */
            static const VkPresentModeKHR tried[] = {VK_PRESENT_MODE_FIFO_KHR, VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR};
            for (size_t t = 0; t < sizeof tried / sizeof *tried; t++)
                for (uint32_t m = 0; m < n_modes; m++)
                    if (modes[m] == tried[t]) { present_test(&g, surface, &caps, fmt, extent, tried[t], frames); break; }
        }
        printf("\n==> host memory as the guest window (VK_EXT_external_memory_host)\n");
        import_test(d, &g);
        vkDeviceWaitIdle(g.dev);
        vkDestroyFence(g.dev, g.fence, NULL);
        vkDestroyCommandPool(g.dev, g.pool, NULL);
        vkDestroyDevice(g.dev, NULL);
    }
    if (surface) vkDestroySurfaceKHR(inst, surface, NULL);
    if (win) SDL_DestroyWindow(win);
    if (sdl && SDL_Quit) SDL_Quit();
    vkDestroyInstance(inst, NULL);
    printf("\n%s\n", failures ? "Something failed (above)." : "All passed.");
    return failures ? 1 : 0;
}
