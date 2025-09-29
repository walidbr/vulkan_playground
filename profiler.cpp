#include <vulkan/vulkan.h>
#include <stdio.h>
#include <dlfcn.h>
#include <vector>
#include <string.h>

// For debug messenger
#define VK_ENABLE_BETA_EXTENSIONS
#include <vulkan/vulkan_beta.h>

// Define function pointers for the original Vulkan functions
PFN_vkQueueSubmit original_vkQueueSubmit = nullptr;
PFN_vkQueueWaitIdle original_vkQueueWaitIdle = nullptr;
PFN_vkCreateInstance original_vkCreateInstance = nullptr;
PFN_vkDestroyInstance original_vkDestroyInstance = nullptr;

// Function pointers for debug messenger creation/destruction
PFN_vkCreateDebugUtilsMessengerEXT original_vkCreateDebugUtilsMessengerEXT = nullptr;
PFN_vkDestroyDebugUtilsMessengerEXT original_vkDestroyDebugUtilsMessengerEXT = nullptr;

// Global instance and debug messenger created by the profiler
static VkInstance g_instance = VK_NULL_HANDLE;
static VkDebugUtilsMessengerEXT g_debugMessenger = VK_NULL_HANDLE;

// Debug callback function for the profiler
static VKAPI_ATTR VkBool32 VKAPI_CALL profilerDebugCallback(
    VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
    VkDebugUtilsMessageTypeFlagsEXT messageType,
    const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData,
    void* pUserData) {

    // fprintf(stderr, "[PROFILER VALIDATION LAYER]:\t %s\n", pCallbackData->pMessage);

    return VK_FALSE;
}

VKAPI_ATTR VkResult VKAPI_CALL vkCreateInstance(
    const VkInstanceCreateInfo* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkInstance* pInstance) {

    if (!original_vkCreateInstance) {
        original_vkCreateInstance = (PFN_vkCreateInstance)dlsym(RTLD_NEXT, "vkCreateInstance");
        if (!original_vkCreateInstance) {
            fprintf(stderr, "[PROFILER]:\t Error: Could not find original vkCreateInstance\n");
            return VK_ERROR_UNKNOWN;
        }
    }

    // Modify pCreateInfo to inject validation layers and debug utils
    VkInstanceCreateInfo modifiedCreateInfo = *pCreateInfo;

    std::vector<const char*> enabledLayers;
    if (pCreateInfo->ppEnabledLayerNames) {
        for (uint32_t i = 0; i < pCreateInfo->enabledLayerCount; ++i) {
            enabledLayers.push_back(pCreateInfo->ppEnabledLayerNames[i]);
        }
    }
    // Add validation layer if not already present
    bool validationLayerFound = false;
    for (const auto& layer : enabledLayers) {
        if (strcmp(layer, "VK_LAYER_KHRONOS_validation") == 0) {
            validationLayerFound = true;
            break;
        }
    }
    if (!validationLayerFound) {
        enabledLayers.push_back("VK_LAYER_KHRONOS_validation");
    }
    modifiedCreateInfo.enabledLayerCount = static_cast<uint32_t>(enabledLayers.size());
    modifiedCreateInfo.ppEnabledLayerNames = enabledLayers.data();

    std::vector<const char*> enabledExtensions;
    if (pCreateInfo->ppEnabledExtensionNames) {
        for (uint32_t i = 0; i < pCreateInfo->enabledExtensionCount; ++i) {
            enabledExtensions.push_back(pCreateInfo->ppEnabledExtensionNames[i]);
        }
    }
    // Add debug utils extension if not already present
    bool debugUtilsExtensionFound = false;
    for (const auto& ext : enabledExtensions) {
        if (strcmp(ext, VK_EXT_DEBUG_UTILS_EXTENSION_NAME) == 0) {
            debugUtilsExtensionFound = true;
            break;
        }
    }
    if (!debugUtilsExtensionFound) {
        enabledExtensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }
    modifiedCreateInfo.enabledExtensionCount = static_cast<uint32_t>(enabledExtensions.size());
    modifiedCreateInfo.ppEnabledExtensionNames = enabledExtensions.data();

    // Setup debug messenger create info
    VkDebugUtilsMessengerCreateInfoEXT debugCreateInfo{};
    debugCreateInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
    debugCreateInfo.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    debugCreateInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    debugCreateInfo.pfnUserCallback = profilerDebugCallback;
    debugCreateInfo.pUserData = nullptr;

    // Chain our debug messenger create info to the pNext of the instance create info
    // Preserve existing pNext chain if any
    debugCreateInfo.pNext = modifiedCreateInfo.pNext;
    modifiedCreateInfo.pNext = &debugCreateInfo;

    VkResult result = original_vkCreateInstance(&modifiedCreateInfo, pAllocator, pInstance);
    if (result != VK_SUCCESS) {
        fprintf(stderr, "[profiler]: Error: Original vkCreateInstance failed with result %d\n", result);
        return result;
    }

    g_instance = *pInstance;

    // Dynamically load vkCreateDebugUtilsMessengerEXT
    original_vkCreateDebugUtilsMessengerEXT = (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(g_instance, "vkCreateDebugUtilsMessengerEXT");
    if (!original_vkCreateDebugUtilsMessengerEXT) {
        fprintf(stderr, "[profiler]: Error: Could not find original vkCreateDebugUtilsMessengerEXT\n");
        // This is not a fatal error for the instance creation, but debug messenger won't be created
    }

    // Create debug messenger
    if (original_vkCreateDebugUtilsMessengerEXT) {
        result = original_vkCreateDebugUtilsMessengerEXT(g_instance, &debugCreateInfo, pAllocator, &g_debugMessenger);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "[profiler]: Error: Failed to create debug messenger with result %d\n", result);
        }
    }

    return result;
}

// Wrapper for vkDestroyInstance
VKAPI_ATTR void VKAPI_CALL vkDestroyInstance(
    VkInstance instance,
    const VkAllocationCallbacks* pAllocator) {

    if (!original_vkDestroyInstance) {
        original_vkDestroyInstance = (PFN_vkDestroyInstance)dlsym(RTLD_NEXT, "vkDestroyInstance");
        if (!original_vkDestroyInstance) {
            fprintf(stderr, "[profiler]: Error: Could not find original vkDestroyInstance\n");
            // Cannot proceed with destruction if original is not found
            return;
        }
    }

    // Destroy debug messenger if it was created by the profiler
    if (g_debugMessenger != VK_NULL_HANDLE && original_vkDestroyDebugUtilsMessengerEXT) {
        original_vkDestroyDebugUtilsMessengerEXT(g_instance, g_debugMessenger, pAllocator);
        g_debugMessenger = VK_NULL_HANDLE;
    }

    original_vkDestroyInstance(instance, pAllocator);
    g_instance = VK_NULL_HANDLE;
}


// Wrapper for vkQueueSubmit
VKAPI_ATTR VkResult VKAPI_CALL vkQueueSubmit(
    VkQueue                                     queue,
    uint32_t                                    submitCount,
    const VkSubmitInfo*                         pSubmits,
    VkFence                                     fence) {
    
    printf("[profiler]: vkQueueSubmit called from profiler! Queue: %p, Submit Count: %u\n", (void*)queue, submitCount);

    for (uint32_t i = 0; i < submitCount; ++i) {
        for (uint32_t j = 0; j < pSubmits[i].commandBufferCount; ++j) {
            printf("[profiler]:   Command Buffer[%u][%u]: %p\n", i, j, (void*)pSubmits[i].pCommandBuffers[j]);
        }
    }

    // Load the original function if not already loaded
    if (!original_vkQueueSubmit) {
        original_vkQueueSubmit = (PFN_vkQueueSubmit)dlsym(RTLD_NEXT, "vkQueueSubmit");
        if (!original_vkQueueSubmit) {
            fprintf(stderr, "[profiler]: Error: Could not find original vkQueueSubmit\n");
            return VK_ERROR_UNKNOWN; // Or appropriate error
        }
    }

    // Call the original function
    return original_vkQueueSubmit(queue, submitCount, pSubmits, fence);
}

// Wrapper for vkQueueWaitIdle
VKAPI_ATTR VkResult VKAPI_CALL vkQueueWaitIdle(
    VkQueue                                     queue) {

    printf("[profiler]: vkQueueWaitIdle called from profiler! Queue: %p\n", (void*)queue);

    // Load the original function if not already loaded
    if (!original_vkQueueWaitIdle) {
        original_vkQueueWaitIdle = (PFN_vkQueueWaitIdle)dlsym(RTLD_NEXT, "vkQueueWaitIdle");
        if (!original_vkQueueWaitIdle) {
            fprintf(stderr, "[profiler]: Error: Could not find original vkQueueWaitIdle\n");
            return VK_ERROR_UNKNOWN; // Or appropriate error
        }
    }

    // Call the original function
    return original_vkQueueWaitIdle(queue);
}
