/* Stub de NVK para compilar o NRO sem libnvk/libnvk_support (solo deko3d).
 * Unico simbolo que el runtime pide a NVK: vk_icdGetInstanceProcAddr (gxm_vk.cpp -> volkInitializeCustom).
 * Todo lo demas llega por punteros de Volk. Aqui las entradas globales devuelven VK_ERROR_INCOMPATIBLE_DRIVER,
 * asi gvk::init() (Vulkan) falla limpiamente ("renderizador indisponible") sin crashear. */
#define VK_NO_PROTOTYPES
#include <stdint.h>
#include <string.h>
#include <vulkan/vulkan.h>

static VKAPI_ATTR VkResult VKAPI_CALL no_driver(void) { return VK_ERROR_INCOMPATIBLE_DRIVER; }

VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vk_icdGetInstanceProcAddr(VkInstance inst, const char *name) {
    (void)inst;
    if (!name) return 0;
    if (!strcmp(name, "vkCreateInstance") ||
        !strcmp(name, "vkEnumerateInstanceExtensionProperties") ||
        !strcmp(name, "vkEnumerateInstanceLayerProperties") ||
        !strcmp(name, "vkEnumerateInstanceVersion"))
        return (PFN_vkVoidFunction)no_driver;
    return 0;
}
