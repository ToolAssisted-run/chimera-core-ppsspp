// Stubs for subsystems the chimera build compiles out: VR, retro
// achievements, the websocket debugger, HW GPU backend probing, GL feature
// state, and shader translation. Each returns the inert answer the callers
// already handle.
#include <string>

#include "Common/GPU/OpenGL/GLFeatures.h"
#include "Common/GPU/ShaderTranslation.h"
#include "Common/GPU/Vulkan/VulkanLoader.h"
#include "Common/VR/PPSSPPVR.h"
#include "Core/RetroAchievements.h"
#include "Core/Debugger/WebSocket.h"

// --- GL feature state (read by the shader generators; never initialized) ---
GLExtensions gl_extensions;
std::string g_all_gl_extensions;
std::string g_all_egl_extensions;

// --- Vulkan probing (Core/Config.cpp asks) ---
// (the guest has the real one: its Vulkan renderer is compiled in)
#ifndef CHIMERA_GUEST_VK
bool VulkanMayBeAvailable() { return false; }
// (Core/Config.cpp, for a custom Android driver, which this core never has)
void VulkanApplyCustomDriverEnvVars(AdrenoEnvVar envVars) {}
#endif

// --- VR ---
bool IsVREnabled() { return false; }
bool IsBigScreenVRMode() { return false; }
bool IsFlatVRGame() { return false; }
bool IsGameVRScene() { return false; }
bool IsImmersiveVRMode() { return false; }
// (GPU/Common/ShaderUniforms.cpp, reached only with VR on)
void SetVRCompat(VRCompatFlag flag, long value) {}
bool IsFlatVRScene() { return true; }
bool Is2DVRObject(float *projMatrix, bool ortho) { return true; }
void UpdateVRParams(float *projMatrix) {}
void UpdateVRProjection(float *projMatrix, float *output) {}
void UpdateVRView(float *leftEye, float *rightEye) {}

// --- VR on the Vulkan renderer (OpenXR; the guest's Vulkan code asks) ---
#ifdef CHIMERA_GUEST_VK
#include "Common/VR/VRVulkan.h"
#include "Common/GPU/Vulkan/VulkanContext.h"
bool VR_VulkanSupported() { return false; }
bool VR_VulkanUnsupported() { return true; }
std::vector<std::string> VR_GetVulkanInstanceExtensions() { return {}; }
const std::vector<const char *> &VR_GetVulkanDeviceExtensions() { static const std::vector<const char *> none; return none; }
int VR_GetVulkanPhysicalDevice(VulkanContext *vulkan) { return -1; }
std::unique_ptr<VulkanPresentation> VR_CreateVulkanPresentation(VulkanContext *vulkan, std::string *error) { return nullptr; }
void VR_DestroyVulkanSession() {}
void PreprocessVulkanStepVR(VKRStep *step) {}
int GetVRPassesCount() { return 1; }
#endif

// --- shader translation (postshaders only; never used with softgpu) ---
#ifndef CHIMERA_GUEST_VK
bool TranslateShader(std::string *dst, ShaderLanguage destLang, const ShaderLanguageDesc &desc, TranslatedShaderMetadata *destMetadata, std::string src, ShaderLanguage srcLang, ShaderStage stage, std::string *errorMessage) {
	if (errorMessage)
		*errorMessage = "shader translation is compiled out of this build";
	return false;
}
#endif

// --- websocket debugger ---
void HandleDebuggerRequest(const http::ServerRequest &request) {}
void StopAllDebuggers() {}
void WebSocketDebuggerTick() {}
bool WebSocketDebuggerHasClients() { return false; }
void WebSocketNotifyBreakpointHit(const BreakpointHit &hit) {}

// --- retro achievements ---
namespace Achievements {
bool HardcoreModeActive() { return false; }
bool WarnUserIfHardcoreModeActive(bool isSaveStateAction, std::string_view message) { return false; }
void ChangeUMD(const Path &path, FileLoader *fileLoader) {}
void DoState(PointerWrap &p) {}
}  // namespace Achievements
