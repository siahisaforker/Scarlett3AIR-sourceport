/*
*	Part of the Oxygen Engine / Sonic 3 A.I.R. software distribution.
*	Copyright (C) 2026 by siahisaforker
*	Based on original Oxygen Engine work by Eukaryot.
*
*	Published under the GNU GPLv3 open source software license, see license.txt
*	or https://www.gnu.org/licenses/gpl-3.0.en.html
*/

#include "oxygen/pch.h"
#include "oxygen/drawing/gx2/GX2DrawerResources.h"

#if defined(PLATFORM_WIIU)
namespace gx2drawer
{
	const char* const PRESENT_VS = R"(
#version 330
in vec2 aPosition;
in float aDepth;
in vec2 aTexCoord;
out vec2 vTexCoord;
void main()
{
	vTexCoord = aTexCoord;
	gl_Position = vec4(aPosition, aDepth, 1.0);
}
)";

	const char* const PRESENT_PS = R"(
#version 330
in vec2 vTexCoord;
uniform sampler2D uTexture;
uniform PixelUniforms
{
	vec4 uTintColor;
	vec4 uAddedColor;
};
void main()
{
	vec4 color = texture(uTexture, vTexCoord);
	color = vec4(uAddedColor.rgb, 0.0) + color * uTintColor;
	gl_FragColor = color;
}
)";

	const char* const BLUR_PS = R"(
#version 330
in vec2 vTexCoord;
uniform sampler2D uTexture;
uniform BlurUniforms
{
	vec4 uTexelOffset;
	vec4 uKernel;
};
void main()
{
	vec2 texel = uTexelOffset.xy;
	vec3 color00 = texture(uTexture, vTexCoord + vec2(-texel.x, -texel.y)).rgb;
	vec3 color01 = texture(uTexture, vTexCoord + vec2(0.0, -texel.y)).rgb;
	vec3 color02 = texture(uTexture, vTexCoord + vec2(texel.x, -texel.y)).rgb;
	vec3 color10 = texture(uTexture, vTexCoord + vec2(-texel.x, 0.0)).rgb;
	vec3 color11 = texture(uTexture, vTexCoord).rgb;
	vec3 color12 = texture(uTexture, vTexCoord + vec2(texel.x, 0.0)).rgb;
	vec3 color20 = texture(uTexture, vTexCoord + vec2(-texel.x, texel.y)).rgb;
	vec3 color21 = texture(uTexture, vTexCoord + vec2(0.0, texel.y)).rgb;
	vec3 color22 = texture(uTexture, vTexCoord + vec2(texel.x, texel.y)).rgb;
	vec3 color = color00 * uKernel.w + color01 * uKernel.z + color02 * uKernel.w
			   + color10 * uKernel.y + color11 * uKernel.x + color12 * uKernel.y
			   + color20 * uKernel.w + color21 * uKernel.z + color22 * uKernel.w;
	gl_FragColor = vec4(color, 1.0);
}
)";

const char* const VDP_SPRITE_PS = R"(
#version 330
in vec2 vLocalOffset;
uniform sampler2D uPlaneDataTexture;
uniform VdpSpriteUniforms
{
	vec4 uConfig0;
	vec4 uConfig1;
	vec4 uTintColor;
	vec4 uAddedColor;
};

vec4 samplePlaneData(float x, float y)
{
	return texelFetch(uPlaneDataTexture, ivec2(int(x), int(y)), 0);
}

float decodeByte(float value)
{
	return floor(value * 255.5);
}

void main()
{
	float posX = uConfig0.x;
	float posY = uConfig0.y;
	float sizePatternsX = uConfig0.z;
	float sizePatternsY = uConfig0.w;
	float firstPattern = uConfig1.x;
	float splitY = uConfig1.y;
	float shadowHighlightMode = uConfig1.z;

	vec2 local = floor(vLocalOffset - vec2(posX, posY) + vec2(0.0001));
	float tileX = floor(local.x / 8.0);
	float tileY = floor(local.y / 8.0);
	float pixelX = local.x - tileX * 8.0;
	float pixelY = local.y - tileY * 8.0;

	if (mod(floor(firstPattern / 2048.0), 2.0) >= 1.0)
	{
		tileX = sizePatternsX - tileX - 1.0;
		pixelX = 7.0 - pixelX;
	}
	if (mod(floor(firstPattern / 4096.0), 2.0) >= 1.0)
	{
		tileY = sizePatternsY - tileY - 1.0;
		pixelY = 7.0 - pixelY;
	}

	float rawPattern = firstPattern + tileY + tileX * sizePatternsY;
	float patternNumber = mod(rawPattern, 2048.0);
	float patternPixelIndex = pixelX + pixelY * 8.0;
	vec4 patternColor = samplePlaneData(mod(patternNumber, 8.0) * 64.0 + patternPixelIndex, floor(patternNumber / 8.0));
	float paletteIndex = decodeByte(patternColor.r) + floor(mod(floor(rawPattern / 8192.0), 4.0)) * 16.0;
	if (mod(paletteIndex, 16.0) < 0.5)
		discard;

	if (shadowHighlightMode >= 0.5 && paletteIndex >= 62.0 && paletteIndex < 64.0)
	{
		float intensity = (paletteIndex >= 63.0) ? 1.0 : 0.0;
		gl_FragColor = vec4(intensity, intensity, intensity, 0.5);
		return;
	}

	float paletteX = mod(paletteIndex, 256.0);
	float paletteY = floor(paletteIndex / 256.0);
	float paletteOffset = (vLocalOffset.y < splitY) ? 0.0 : 2.0;
	vec4 color = samplePlaneData(paletteX, 256.0 + paletteY + paletteOffset);
	color = vec4(uAddedColor.rgb, 0.0) + color * uTintColor;
	if (color.a < 0.01)
		discard;
	gl_FragColor = color;
}
)";

	const char* const VDP_SPRITE_BATCH_VS = R"(
#version 330
in vec2 aPosition;
in vec2 aLocalOffset;
in vec4 aConfig0;
in vec4 aConfig1;
in vec4 aTintColor;
in vec4 aAddedColor;
out vec2 vLocalOffset;
out vec4 vConfig0;
out vec4 vConfig1;
out vec4 vTintColor;
out vec4 vAddedColor;
void main()
{
	vLocalOffset = aLocalOffset;
	vConfig0 = aConfig0;
	vConfig1 = aConfig1;
	vTintColor = aTintColor;
	vAddedColor = aAddedColor;
	gl_Position = vec4(aPosition, (aConfig1.w >= 0.5) ? 0.75 : 0.5, 1.0);
}
)";

	const char* const VDP_SPRITE_BATCH_PS = R"(
#version 330
in vec2 vLocalOffset;
in vec4 vConfig0;
in vec4 vConfig1;
in vec4 vTintColor;
in vec4 vAddedColor;
uniform sampler2D uPlaneDataTexture;

vec4 samplePlaneData(float x, float y)
{
	return texelFetch(uPlaneDataTexture, ivec2(int(x), int(y)), 0);
}

float decodeByte(float value)
{
	return floor(value * 255.5);
}

void main()
{
	float posX = vConfig0.x;
	float posY = vConfig0.y;
	float sizePatternsX = vConfig0.z;
	float sizePatternsY = vConfig0.w;
	float firstPattern = vConfig1.x;
	float splitY = vConfig1.y;
	float shadowHighlightMode = vConfig1.z;

	vec2 local = floor(vLocalOffset - vec2(posX, posY) + vec2(0.0001));
	float tileX = floor(local.x / 8.0);
	float tileY = floor(local.y / 8.0);
	float pixelX = local.x - tileX * 8.0;
	float pixelY = local.y - tileY * 8.0;

	if (mod(floor(firstPattern / 2048.0), 2.0) >= 1.0)
	{
		tileX = sizePatternsX - tileX - 1.0;
		pixelX = 7.0 - pixelX;
	}
	if (mod(floor(firstPattern / 4096.0), 2.0) >= 1.0)
	{
		tileY = sizePatternsY - tileY - 1.0;
		pixelY = 7.0 - pixelY;
	}

	float rawPattern = firstPattern + tileY + tileX * sizePatternsY;
	float patternNumber = mod(rawPattern, 2048.0);
	float patternPixelIndex = pixelX + pixelY * 8.0;
	vec4 patternColor = samplePlaneData(mod(patternNumber, 8.0) * 64.0 + patternPixelIndex, floor(patternNumber / 8.0));
	float paletteIndex = decodeByte(patternColor.r) + floor(mod(floor(rawPattern / 8192.0), 4.0)) * 16.0;
	if (mod(paletteIndex, 16.0) < 0.5)
		discard;

	if (shadowHighlightMode >= 0.5 && paletteIndex >= 62.0 && paletteIndex < 64.0)
	{
		float intensity = (paletteIndex >= 63.0) ? 1.0 : 0.0;
		gl_FragColor = vec4(intensity, intensity, intensity, 0.5);
		return;
	}

	float paletteX = mod(paletteIndex, 256.0);
	float paletteY = floor(paletteIndex / 256.0);
	float paletteOffset = (vLocalOffset.y < splitY) ? 0.0 : 2.0;
	vec4 color = samplePlaneData(paletteX, 256.0 + paletteY + paletteOffset);
	color = vec4(vAddedColor.rgb, 0.0) + color * vTintColor;
	if (color.a < 0.01)
		discard;
	gl_FragColor = color;
}
)";

	const char* const PALETTE_SPRITE_VS = R"(
#version 330
in vec2 aPosition;
in float aDepth;
in vec2 aLocalOffset;
in vec2 aScreenPosition;
out vec2 vLocalOffset;
out vec2 vScreenPosition;
void main()
{
	vLocalOffset = aLocalOffset;
	vScreenPosition = aScreenPosition;
	gl_Position = vec4(aPosition, aDepth, 1.0);
}
)";

	const char* const PALETTE_SPRITE_PS = R"(
#version 330
in vec2 vLocalOffset;
in vec2 vScreenPosition;
uniform sampler2D uSpriteDataTexture;
uniform PaletteSpriteUniforms
{
	vec4 uConfig0;
	vec4 uConfig1;
	vec4 uTintColor;
	vec4 uAddedColor;
};

float decodeByte(float value)
{
	return floor(value * 255.5);
}

vec4 sampleSpriteData(float x, float y)
{
	return texelFetch(uSpriteDataTexture, ivec2(int(x), int(y)), 0);
}

void main()
{
	vec2 rectPos = vec2(uConfig0.x, uConfig0.y);
	vec2 rectSize = vec2(uConfig0.z, uConfig0.w);
	vec2 local = floor(vLocalOffset - rectPos + vec2(0.0001));
	local = clamp(local, vec2(0.0), rectSize - vec2(1.0));
	float sourceIndex = decodeByte(sampleSpriteData(local.x, local.y).r);
	if (mod(sourceIndex, 16.0) < 0.5)
		discard;

	float paletteIndex = sourceIndex + uConfig1.y;
	float shadowHighlightMode = uConfig1.z;
	if (shadowHighlightMode >= 0.5 && paletteIndex >= 62.0 && paletteIndex < 64.0)
	{
		float intensity = (paletteIndex >= 63.0) ? 1.0 : 0.0;
		gl_FragColor = vec4(intensity, intensity, intensity, 0.5);
		return;
	}

	float paletteX = mod(paletteIndex, 256.0);
	float paletteY = floor(paletteIndex / 256.0);
	float paletteOffset = (vScreenPosition.y < uConfig1.x) ? 0.0 : 2.0;
	vec4 color = sampleSpriteData(paletteX, rectSize.y + paletteY + paletteOffset);
	color = vec4(uAddedColor.rgb, 0.0) + color * uTintColor;
	if (color.a < 0.01)
		discard;
	gl_FragColor = color;
}
)";

const char* const COLOR_VS = R"(
#version 330
in vec2 aPosition;
in float aDepth;
in vec4 aColor;
out vec4 vColor;
void main()
{
	vColor = aColor;
	gl_Position = vec4(aPosition, aDepth, 1.0);
}
)";

	const char* const COLOR_PS = R"(
#version 330
in vec4 vColor;
void main()
{
	gl_FragColor = vColor;
}
)";

	const char* const PLANE_VS = R"(
#version 330
in vec2 aPosition;
in vec2 aLocalOffset;
in float aDepth;
out vec2 vLocalOffset;
void main()
{
	vLocalOffset = aLocalOffset;
	gl_Position = vec4(aPosition, aDepth, 1.0);
}
)";

const char* const PLANE_PS = R"(
#version 330
#ifndef GX2_PLANE_HSCROLL_ONLY
#define GX2_PLANE_HSCROLL_ONLY 0
#endif
#ifndef GX2_PLANE_SIMPLE_ONLY
#define GX2_PLANE_SIMPLE_ONLY 0
#endif
#ifndef GX2_PLANE_TEXEL_FETCH
#define GX2_PLANE_TEXEL_FETCH 0
#endif
in vec2 vLocalOffset;
uniform sampler2D uPlaneDataTexture;
uniform PlaneUniforms
{
	vec4 uConfig0;
	vec4 uConfig1;
	vec4 uConfig2;
	vec4 uConfig3;
};

vec4 samplePlaneData(float x, float y)
{
#if GX2_PLANE_TEXEL_FETCH
	return texelFetch(uPlaneDataTexture, ivec2(int(x), int(y)), 0);
#else
	return texture(uPlaneDataTexture, vec2((x + 0.5) / 512.0, (y + 0.5) / 1024.0));
#endif
}

float decodeByte(float value)
{
	return floor(value * 255.5);
}

float decodeWord(vec4 value)
{
	return decodeByte(value.r) + decodeByte(value.g) * 256.0;
}

float decodeSignedWord(vec4 value)
{
	float word = decodeWord(value);
	return (word >= 32768.0) ? (word - 65536.0) : word;
}

vec4 getPaletteColor(float paletteIndex, float paletteOffsetY)
{
	float paletteX = mod(paletteIndex, 256.0);
	float paletteY = floor(paletteIndex / 256.0);
	return samplePlaneData(paletteX, 256.0 + paletteY + paletteOffsetY * 4.0);
}

void main()
{
	float playfieldPixelsX = uConfig0.x;
	float playfieldPixelsY = uConfig0.y;
	float playfieldPatternsX = uConfig0.z;
	float priorityFlag = uConfig1.x;
	float paletteOffset = uConfig1.y;
	float vScrollOffsetBias = uConfig1.z;
	float noRepeat = uConfig1.w;
	float scrollOffsetX = uConfig2.x;
	float scrollOffsetY = uConfig2.y;
	float useHorizontalScrolling = uConfig2.z;
	float useVerticalScrolling = uConfig2.w;
	float planeIndex = uConfig3.x;
	float scrollIndex = uConfig3.y;

	float ix = floor(vLocalOffset.x + 0.0001);
	float iy = floor(vLocalOffset.y + 0.0001);
	float scrollOffsetLookupX = scrollOffsetX;
#if GX2_PLANE_SIMPLE_ONLY
#elif GX2_PLANE_HSCROLL_ONLY
	scrollOffsetLookupX = decodeSignedWord(samplePlaneData(mod(iy, 256.0), 512.0 + scrollIndex));
#else
	if (useHorizontalScrolling >= 0.5)
	{
		scrollOffsetLookupX = decodeSignedWord(samplePlaneData(mod(iy, 256.0), 512.0 + scrollIndex));
	}
#endif
	float scrollOffsetLookupY = scrollOffsetY;
#if !GX2_PLANE_SIMPLE_ONLY && !GX2_PLANE_HSCROLL_ONLY
	if (useVerticalScrolling >= 0.5)
	{
		float vx = ix - vScrollOffsetBias;
		vx = floor(mod(vx, 512.0) / 16.0);
		scrollOffsetLookupY = decodeSignedWord(samplePlaneData(vx, 520.0 + scrollIndex));
	}
#endif

	ix = mod(ix + scrollOffsetLookupX, 4096.0);
	iy = mod(iy + scrollOffsetLookupY, playfieldPixelsY);
#if GX2_PLANE_SIMPLE_ONLY || GX2_PLANE_HSCROLL_ONLY
	ix = mod(ix, playfieldPixelsX);
#else
	if (noRepeat >= 0.5)
	{
		if (ix >= playfieldPixelsX)
			discard;
	}
	else
	{
		ix = mod(ix, playfieldPixelsX);
	}
#endif

	float patternX = floor(ix / 8.0);
	float patternY = floor(iy / 8.0);
	float localX = ix - patternX * 8.0;
	float localY = iy - patternY * 8.0;
	float patternIndex = decodeWord(samplePlaneData(planeIndex * 128.0 + patternX, 384.0 + patternY));
	if ((patternIndex >= 32768.0) != (priorityFlag >= 0.5))
		discard;

	float atex = floor(mod(floor(patternIndex / 8192.0), 4.0)) * 16.0;
	if (mod(floor(patternIndex / 2048.0), 2.0) >= 1.0)
		localX = 7.0 - localX;
	if (mod(floor(patternIndex / 4096.0), 2.0) >= 1.0)
		localY = 7.0 - localY;
	float patternNumber = mod(patternIndex, 2048.0);
	float patternPixelIndex = localX + localY * 8.0;
	vec4 patternColor = samplePlaneData(mod(patternNumber, 8.0) * 64.0 + patternPixelIndex, floor(patternNumber / 8.0));
	float paletteIndex = decodeByte(patternColor.r) + atex;
	if (mod(paletteIndex, 16.0) < 0.5)
		discard;
	vec4 color = getPaletteColor(paletteIndex, paletteOffset);
	if (color.a < 0.01)
		discard;
	gl_FragColor = color;
}
)";
}
#endif
#if defined(PLATFORM_WIIU)
	#include <coreinit/cache.h>
	#include <coreinit/dynload.h>
	#include <gx2/mem.h>
	#include <gx2/registers.h>
	#include <gx2/shaders.h>
	#include <gx2/texture.h>
	#include <gx2/utils.h>

namespace gx2drawer
{
	const char* dynLoadErrorName(OSDynLoad_Error error)
	{
		switch (error)
		{
			case OS_DYNLOAD_OK:					   return "OK";
			case OS_DYNLOAD_OUT_OF_MEMORY:		   return "OUT_OF_MEMORY";
			case OS_DYNLOAD_INVALID_NOTIFY_PTR:	   return "INVALID_NOTIFY_PTR";
			case OS_DYNLOAD_INVALID_MODULE_NAME_PTR: return "INVALID_MODULE_NAME_PTR";
			case OS_DYNLOAD_INVALID_MODULE_NAME:	   return "INVALID_MODULE_NAME";
			case OS_DYNLOAD_INVALID_ACQUIRE_PTR:	   return "INVALID_ACQUIRE_PTR";
			case OS_DYNLOAD_EMPTY_MODULE_NAME:	   return "EMPTY_MODULE_NAME";
			case OS_DYNLOAD_INVALID_ALLOCATOR_PTR:  return "INVALID_ALLOCATOR_PTR";
			case OS_DYNLOAD_OUT_OF_SYSTEM_MEMORY:   return "OUT_OF_SYSTEM_MEMORY";
			case OS_DYNLOAD_TLS_ALLOCATOR_LOCKED:   return "TLS_ALLOCATOR_LOCKED";
			case OS_DYNLOAD_MODULE_NOT_FOUND:	   return "MODULE_NOT_FOUND";
			default:							   return "UNKNOWN";
		}
	}

	bool loadCafeExport(OSDynLoad_Module module, const char* name, void** out)
	{
		*out = nullptr;
		const OSDynLoad_Error result = OSDynLoad_FindExport(module, OS_DYNLOAD_EXPORT_FUNC, name, out);
		if (result != OS_DYNLOAD_OK)
		{
			if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
			{
				RMX_LOG_WARNING("CafeGLSL: missing export " << name
					<< " result=" << rmx::hexString((uint32)result, 8)
					<< " " << dynLoadErrorName(result));
			}
			return false;
		}
		if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
			RMX_LOG_INFO("CafeGLSL: resolved export " << name << " at " << *out);
		return true;
	}

	bool loadCafeExports(OSDynLoad_Module module)
	{
		return loadCafeExport(module, "InitGLSLCompiler", (void**)&gCafeCompiler.init)
			&& loadCafeExport(module, "CompileVertexShader", (void**)&gCafeCompiler.compileVS)
			&& loadCafeExport(module, "CompilePixelShader", (void**)&gCafeCompiler.compilePS)
			&& loadCafeExport(module, "FreeVertexShader", (void**)&gCafeCompiler.freeVS)
			&& loadCafeExport(module, "FreePixelShader", (void**)&gCafeCompiler.freePS)
			&& loadCafeExport(module, "DestroyGLSLCompiler", (void**)&gCafeCompiler.done);
	}

	bool initCafe()
	{
		if (gCafeCompiler.ready)
			return true;

		static const char* paths[] =
		{
			"~/wiiu/libs/glslcompiler.rpl",
			"/vol/external01/wiiu/libs/glslcompiler.rpl",
			"/vol/external01/wiiu/libs/glslcompiler",
			"/vol/content/glslcompiler.rpl",
			"/vol/content/wuhb-content/glslcompiler.rpl",
			"./content/glslcompiler.rpl",
			"./wuhb-content/glslcompiler.rpl",
			"/vol/code/glslcompiler.rpl",
			"./glslcompiler.rpl",
			"glslcompiler.rpl",
			"glslcompiler",
			"/vol/external01/glslcompiler.rpl",
		};

		if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
			RMX_LOG_INFO("CafeGLSL: runtime compiler lookup begin, candidates=" << (uint32)(sizeof(paths) / sizeof(paths[0])));
		for (const char* path : paths)
		{
			OSDynLoad_Module module = nullptr;
			const OSDynLoad_Error result = OSDynLoad_Acquire(path, &module);
			if (result != OS_DYNLOAD_OK)
			{
				if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
				{
					RMX_LOG_WARNING("CafeGLSL: acquire failed path='" << path
						<< "' result=" << rmx::hexString((uint32)result, 8)
						<< " " << dynLoadErrorName(result));
				}
				continue;
			}

			if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
				RMX_LOG_INFO("CafeGLSL: acquired path='" << path << "' module=" << module);
			if (loadCafeExports(module))
			{
				gCafeCompiler.module = module;
				if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
					RMX_LOG_INFO("CafeGLSL: calling InitGLSLCompiler for path='" << path << "'");
				gCafeCompiler.init();
				gCafeCompiler.ready = true;
				if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
					RMX_LOG_INFO("CafeGLSL: initialized runtime compiler from path='" << path << "'");
				return true;
			}

			OSDynLoad_Release(module);
			if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
				RMX_LOG_WARNING("CafeGLSL: released path='" << path << "' because required exports were missing");
		}

		RMX_ERROR("CafeGLSL: glslcompiler.rpl was not found", return false);
	}

	void shutdownCafe()
	{
		if (!gCafeCompiler.ready)
			return;
		if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
			RMX_LOG_INFO("CafeGLSL: shutting down runtime compiler");
		gCafeCompiler.done();
		if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
			RMX_LOG_INFO("CafeGLSL: runtime compiler destroyed");
		OSDynLoad_Release(gCafeCompiler.module);
		if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
			RMX_LOG_INFO("CafeGLSL: runtime compiler module released");
		gCafeCompiler = CafeCompiler();
	}

	uint32 hashShaderSource(const char* text)
	{
		uint32 hash = 2166136261u;
		for (const char* it = text; nullptr != it && *it != '\0'; ++it)
		{
			hash ^= (uint8)*it;
			hash *= 16777619u;
		}
		return hash;
	}

	const char* cafeLogText(const char* log)
	{
		return (nullptr != log && log[0] != '\0') ? log : "<empty>";
	}

	void logVertexShaderInfo(const char* name, const GX2VertexShader* shader)
	{
		if (nullptr == shader)
			return;
		RMX_LOG_INFO("CafeGLSL: vertex shader '" << name
			<< "' ptr=" << shader
			<< " program=" << shader->program
			<< " size=" << shader->size
			<< " mode=" << (uint32)shader->mode
			<< " attribs=" << shader->attribVarCount
			<< " uniformBlocks=" << shader->uniformBlockCount
			<< " uniforms=" << shader->uniformVarCount
			<< " samplers=" << shader->samplerVarCount);
	}

	void logPixelShaderInfo(const char* name, const GX2PixelShader* shader)
	{
		if (nullptr == shader)
			return;
		RMX_LOG_INFO("CafeGLSL: pixel shader '" << name
			<< "' ptr=" << shader
			<< " program=" << shader->program
			<< " size=" << shader->size
			<< " mode=" << (uint32)shader->mode
			<< " uniformBlocks=" << shader->uniformBlockCount
			<< " uniforms=" << shader->uniformVarCount
			<< " samplers=" << shader->samplerVarCount);
	}


	uint32 getSamplerLocation(const WHBGfxShaderGroup& shaderGroup)
	{
		if (nullptr != shaderGroup.pixelShader && shaderGroup.pixelShader->samplerVarCount > 0)
		{
			return shaderGroup.pixelShader->samplerVars[0].location;
		}
		return 0;
	}

	uint32 getSamplerLocation(const WHBGfxShaderGroup& shaderGroup, const char* name)
	{
		if (nullptr != shaderGroup.pixelShader)
		{
			for (uint32 i = 0; i < shaderGroup.pixelShader->samplerVarCount; ++i)
			{
				const GX2SamplerVar& sampler = shaderGroup.pixelShader->samplerVars[i];
				if (nullptr != sampler.name && strcmp(sampler.name, name) == 0)
				{
					return sampler.location;
				}
			}
		}
		if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
			RMX_LOG_WARNING("GX2Drawer: sampler '" << name << "' not found");
		return UINT32_MAX;
	}

	PixelUniformSlot getPixelUniformSlot(const WHBGfxShaderGroup& shaderGroup, const char* name)
	{
		PixelUniformSlot slot;
		if (nullptr == shaderGroup.pixelShader)
			return slot;
		const GX2UniformVar* uniform = GX2GetPixelUniformVar(shaderGroup.pixelShader, name);
		if (nullptr != uniform)
		{
			slot.offset = uniform->offset;
			slot.block = uniform->block;
		}
		return slot;
	}

	PixelUniformSlot getVertexUniformSlot(const WHBGfxShaderGroup& shaderGroup, const char* name)
	{
		PixelUniformSlot slot;
		if (nullptr == shaderGroup.vertexShader)
			return slot;
		const GX2UniformVar* uniform = GX2GetVertexUniformVar(shaderGroup.vertexShader, name);
		if (nullptr != uniform)
		{
			slot.offset = uniform->offset;
			slot.block = uniform->block;
		}
		return slot;
	}

	bool getPixelUniformBlockIndex(const WHBGfxShaderGroup& shaderGroup, const char* name, uint32& outIndex)
	{
		if (nullptr == shaderGroup.pixelShader)
			return false;
		for (uint32 i = 0; i < shaderGroup.pixelShader->uniformBlockCount; ++i)
		{
			if (0 == strcmp(name, shaderGroup.pixelShader->uniformBlocks[i].name))
			{
				outIndex = i;
				return true;
			}
		}
		return false;
	}

	uint32 attribMaskForFormat(GX2AttribFormat format)
	{
		switch (format)
		{
			case GX2_ATTRIB_FORMAT_FLOAT_32_32:
				return GX2_COMP_MAP(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_0, GX2_SQ_SEL_1);
			case GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32:
				return GX2_COMP_MAP(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_W);
			default:
				return GX2_COMP_MAP(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_W);
		}
	}

	bool addAttrib(WHBGfxShaderGroup& shaderGroup, const char* name, uint32 buffer, uint32 offset, GX2AttribFormat format)
	{
		if (nullptr == shaderGroup.vertexShader || shaderGroup.numAttributes >= 16)
			return false;

		for (uint32 i = 0; i < shaderGroup.vertexShader->attribVarCount; ++i)
		{
			const GX2AttribVar& var = shaderGroup.vertexShader->attribVars[i];
			if (nullptr != var.name && strcmp(var.name, name) == 0)
			{
				GX2AttribStream& attrib = shaderGroup.attributes[shaderGroup.numAttributes++];
				memset(&attrib, 0, sizeof(attrib));
				attrib.location = var.location;
				attrib.buffer = buffer;
				attrib.offset = offset;
				attrib.format = format;
				attrib.type = GX2_ATTRIB_INDEX_PER_VERTEX;
				attrib.mask = attribMaskForFormat(format);
				attrib.endianSwap = GX2_ENDIAN_SWAP_DEFAULT;
				if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
				{
					RMX_LOG_INFO("GX2Drawer: bound attrib '" << name
						<< "' location=" << attrib.location
						<< " buffer=" << attrib.buffer
						<< " offset=" << attrib.offset
						<< " format=" << rmx::hexString((uint32)attrib.format, 8)
						<< " mask=" << rmx::hexString(attrib.mask, 8));
				}
				return true;
			}
		}
		RMX_LOG_WARNING("GX2Drawer: attrib '" << name << "' not found; shader attribs="
			<< shaderGroup.vertexShader->attribVarCount);
		for (uint32 i = 0; i < shaderGroup.vertexShader->attribVarCount; ++i)
		{
			const GX2AttribVar& var = shaderGroup.vertexShader->attribVars[i];
			RMX_LOG_WARNING("GX2Drawer: vertex attrib[" << i << "] name="
				<< (nullptr != var.name ? var.name : "(null)")
				<< " location=" << var.location);
		}
		return false;
	}

	bool makeFetchShader(WHBGfxShaderGroup& shaderGroup)
	{
		const uint32 size = GX2CalcFetchShaderSizeEx(shaderGroup.numAttributes, GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
		shaderGroup.fetchShaderProgram = gx2Alloc(size, GX2_SHADER_PROGRAM_ALIGNMENT);
		if (nullptr == shaderGroup.fetchShaderProgram)
			return false;

		GX2InitFetchShaderEx(&shaderGroup.fetchShader, static_cast<uint8*>(shaderGroup.fetchShaderProgram), shaderGroup.numAttributes, shaderGroup.attributes, GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
		// Wii U cache stuff, do not remove unless you enjoy invisible bugs.
		DCFlushRange(shaderGroup.fetchShaderProgram, size);
		GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, shaderGroup.fetchShaderProgram, size);
		if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
		{
			RMX_LOG_INFO("GX2Drawer: fetch shader ready attribs=" << shaderGroup.numAttributes
				<< " size=" << size
				<< " program=" << shaderGroup.fetchShaderProgram);
		}
		return true;
	}

	void clearShaderGroup(WHBGfxShaderGroup& shaderGroup)
	{
		if (nullptr != shaderGroup.fetchShaderProgram)
		{
			gx2Free(shaderGroup.fetchShaderProgram);
		}
		memset(&shaderGroup, 0, sizeof(shaderGroup));
	}

	void freeCompiledShaderGroup(WHBGfxShaderGroup& shaderGroup)
	{
		if (nullptr != shaderGroup.vertexShader && nullptr != gCafeCompiler.freeVS)
		{
			gCafeCompiler.freeVS(shaderGroup.vertexShader);
		}
		if (nullptr != shaderGroup.pixelShader && nullptr != gCafeCompiler.freePS)
		{
			gCafeCompiler.freePS(shaderGroup.pixelShader);
		}
		clearShaderGroup(shaderGroup);
	}

	bool compileShaderPair(WHBGfxShaderGroup& shaderGroup, const char* name, const char* vs, const char* ps)
	{
		memset(&shaderGroup, 0, sizeof(shaderGroup));
		if (!initCafe())
			return false;

		char log[2048] = {};
		if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
		{
			RMX_LOG_INFO("CafeGLSL: compiling '" << name
				<< "' vsBytes=" << strlen(vs)
				<< " vsHash=" << rmx::hexString(hashShaderSource(vs), 8)
				<< " psBytes=" << strlen(ps)
				<< " psHash=" << rmx::hexString(hashShaderSource(ps), 8)
				<< " flags=0");
		}
		shaderGroup.vertexShader = gCafeCompiler.compileVS(vs, log, sizeof(log), 0);
		if (nullptr == shaderGroup.vertexShader)
		{
			RMX_ERROR("CafeGLSL: vertex compile failed for '" << name << "': " << cafeLogText(log), return false);
		}
		if (log[0] != '\0')
			RMX_LOG_INFO("CafeGLSL: vertex compiler log for '" << name << "': " << log);
		if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
		{
			logVertexShaderInfo(name, shaderGroup.vertexShader);
		}

		memset(log, 0, sizeof(log));
		shaderGroup.pixelShader = gCafeCompiler.compilePS(ps, log, sizeof(log), 0);
		if (nullptr == shaderGroup.pixelShader)
		{
			RMX_ERROR("CafeGLSL: pixel compile failed for '" << name << "': " << cafeLogText(log), freeCompiledShaderGroup(shaderGroup); return false);
		}
		if (log[0] != '\0')
			RMX_LOG_INFO("CafeGLSL: pixel compiler log for '" << name << "': " << log);
		if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
		{
			logPixelShaderInfo(name, shaderGroup.pixelShader);
		}

		if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
		{
			RMX_LOG_INFO("CafeGLSL: compiled '" << name << "'");
		}
		return true;
	}

	std::string insertShaderDefines(const char* source, const char* defines)
	{
		std::string result(source);
		const char marker[] = "#version 330\n";
		const size_t markerPos = result.find(marker);
		const size_t insertPos = (markerPos == std::string::npos) ? 0 : markerPos + strlen(marker);
		result.insert(insertPos, defines);
		return result;
	}

	bool compilePixelShaderVariant(WHBGfxShaderGroup& shaderGroup, const char* name, const char* vs, const char* ps, const char* pixelDefines)
	{
		const std::string variantSource = insertShaderDefines(ps, pixelDefines);
		return compileShaderPair(shaderGroup, name, vs, variantSource.c_str());
	}
// CafeGLSL needs this
	void setCafeGLSLUniformBlockShaderMode(const WHBGfxShaderGroup& shaderGroup)
	{
		GX2ShaderMode mode = GX2_SHADER_MODE_UNIFORM_REGISTER;
		if (nullptr != shaderGroup.vertexShader)
			mode = shaderGroup.vertexShader->mode;
		else if (nullptr != shaderGroup.pixelShader)
			mode = shaderGroup.pixelShader->mode;
		if (nullptr != shaderGroup.pixelShader
			&& shaderGroup.pixelShader->uniformVarCount > 0
			&& shaderGroup.pixelShader->uniformBlockCount == 0)
		{
			mode = GX2_SHADER_MODE_UNIFORM_REGISTER;
		}
		GX2SetShaderMode(mode);
	}

}
#endif
