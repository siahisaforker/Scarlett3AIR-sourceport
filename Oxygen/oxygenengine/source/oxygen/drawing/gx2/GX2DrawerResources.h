/*
*	Part of the Oxygen Engine / Sonic 3 A.I.R. software distribution.
*	Copyright (C) 2026 by siahisaforker
*	Based on original Oxygen Engine work by Eukaryot.
*
*	Published under the GNU GPLv3 open source software license, see license.txt
*	or https://www.gnu.org/licenses/gpl-3.0.en.html
*/

#pragma once

#include "oxygen/drawing/gx2/GX2Drawer.h"
#include "oxygen/drawing/DrawerTexture.h"
#include "oxygen/drawing/gx2/GX2DrawerTexture.h"
#include "oxygen/drawing/gx2/GX2SpriteTextureManager.h"
#include "oxygen/application/Configuration.h"
#include "oxygen/drawing/DrawCollection.h"
#include "oxygen/drawing/DrawCommand.h"
#include "oxygen/rendering/gx2/GX2RenderResources.h"
#include "oxygen/rendering/parts/PlaneManager.h"
#include "oxygen/rendering/parts/RenderParts.h"
#include "oxygen/rendering/parts/ScrollOffsetsManager.h"
#include "oxygen/rendering/parts/palette/PaletteManager.h"
#include "oxygen/resources/PaletteCollection.h"
#include "oxygen/resources/SpriteCollection.h"

#if defined(PLATFORM_WIIU)
	#include <coreinit/cache.h>
	#include <coreinit/dynload.h>
	#include <coreinit/memdefaultheap.h>
	#include <coreinit/memheap.h>
	#include <gx2/clear.h>
	#include <gx2/context.h>
	#include <gx2/draw.h>
	#include <gx2/display.h>
	#include <gx2/event.h>
	#include <gx2/mem.h>
	#include <gx2/registers.h>
	#include <gx2/sampler.h>
	#include <gx2/shaders.h>
	#include <gx2/state.h>
	#include <gx2/surface.h>
	#include <gx2/swap.h>
	#include <gx2/texture.h>
	#include <gx2/utils.h>
	#include <gx2r/resource.h>
	#include <gx2r/surface.h>
	#include <proc_ui/procui.h>
	#include <whb/gfx.h>
	#include <whb/proc.h>

namespace gx2drawer
{
	struct PresentVertex
	{
		float x;
		float y;
		float z;
		float u;
		float v;
	};

	struct ColorVertex
	{
		float x;
		float y;
		float z;
		float r;
		float g;
		float b;
		float a;
	};

	struct PlaneVertex
	{
		float x;
		float y;
		float z;
		float localX;
		float localY;
	};

// added depth, hopefully this won't bite me later
	struct PaletteSpriteVertex
	{
		float x;
		float y;
		float depth;
		float localX;
		float localY;
		float screenX;
		float screenY;
	};

	struct VdpSpriteBatchVertex
	{
		float x;
		float y;
		float localX;
		float localY;
		float spriteX;
		float spriteY;
		float sizeX;
		float sizeY;
		float firstPattern;
		float splitY;
		float shadowHighlight;
		float configPadding;
		float tintR;
		float tintG;
		float tintB;
		float tintA;
		float addedR;
		float addedG;
		float addedB;
		float addedA;
	};

	struct PixelUniformSlot
	{
		uint32 offset = UINT32_MAX;
		int32 block = -1;
	};

	using CafeInitFn = void (*)();
	using CafeCompileVSFn = GX2VertexShader* (*)(const char*, char*, int, uint32);
	using CafeCompilePSFn = GX2PixelShader* (*)(const char*, char*, int, uint32);
	using CafeFreeVSFn = void (*)(GX2VertexShader*);
	using CafeFreePSFn = void (*)(GX2PixelShader*);
	using CafeDoneFn = void (*)();

	struct CafeCompiler
	{
		OSDynLoad_Module module = nullptr;
		CafeInitFn init = nullptr;
		CafeCompileVSFn compileVS = nullptr;
		CafeCompilePSFn compilePS = nullptr;
		CafeFreeVSFn freeVS = nullptr;
		CafeFreePSFn freePS = nullptr;
		CafeDoneFn done = nullptr;
		bool ready = false;
	};

	static constexpr uint32 FALLBACK_TV_WIDTH = 1280;
	static constexpr uint32 FALLBACK_TV_HEIGHT = 720;
	static constexpr uint32 NATIVE_GAME_RENDER_WIDTH = 427;
	static constexpr uint32 NATIVE_GAME_RENDER_HEIGHT = 240;
	static constexpr uint32 DRC_SCANOUT_WIDTH = 854;
	static constexpr uint32 DRC_SCANOUT_HEIGHT = 480;
	static constexpr uint32 PRESENT_VERTEX_COUNT = 6;
	static constexpr uint32 SCRATCH_TEXTURE_RING_SIZE = 16;
	static constexpr uint32 DEPTH_BUFFER_CACHE_SIZE = 4;
	static constexpr size_t TEXT_TEXTURE_CACHE_LIMIT = 512;
	static constexpr uint32 TEXT_TEXTURE_CACHE_KEEP_FRAMES = 1800;
	static constexpr uint32 TEXT_TEXTURE_CACHE_CLEANUP_INTERVAL = 300;
	static constexpr bool USE_WHB_PRESENT = false;
	static constexpr bool USE_SOFTWARE_WINDOW_DRAWER = false;
	static constexpr bool USE_CPU_COLOR_PRESENT = false;
	static constexpr bool FORCE_CPU_PRESENT_PATTERN = false;
	static constexpr bool FORCE_GPU_PRESENT_CLEAR = false;
	static constexpr bool FORCE_TEXTURE_PRESENT_PATTERN = false;
	static constexpr bool FORCE_COLOR_SHADER_TEST_RECT = false;
	static constexpr bool SKIP_GX2_TEARDOWN_ON_EXIT = false;
	static constexpr bool WAIT_FOR_SCAN_FLIP = false;
	static constexpr bool WAIT_FOR_GPU_BEFORE_SCAN_COPY = false;
	static constexpr bool USE_DIRECT_NATIVE_SCANOUT = false;
	static constexpr bool USE_GX2_DEPTH_BUFFER = true;
	static constexpr bool COPY_DRC_SCANOUT = true;
	static constexpr bool USE_IDENTITY_DATA_TEXTURE_SWIZZLE = false;
	static constexpr bool FORCE_GENERAL_PLANE_SHADER = true;
	static constexpr bool PRESENT_LOGS = false;
	static constexpr uint32 PRESENT_LOG_LIMIT = 8;
	static constexpr bool ENABLE_GX2_DRAWER_DIAGNOSTICS = false;
	static constexpr bool ENABLE_GX2_PLANE_DRAW_DIAGNOSTICS = false;
	static constexpr bool ENABLE_GX2_TEXT_DIAGNOSTICS = false;
	static constexpr bool ENABLE_GX2_STARTUP_TELEMETRY_LOGS = false;
	static constexpr bool ENABLE_GX2_PERIODIC_TELEMETRY_LOGS = false;
	static constexpr bool ENABLE_GX2_HEAVY_TELEMETRY_LOGS = false;
	static constexpr bool ENABLE_GX2_MENU_COMMAND_TRACE = false;
	static constexpr bool ENABLE_GX2_PRESENT_MODE_LOGS = false;
	static constexpr bool ENABLE_GX2_GAME_PRESENT_DRAW_LOGS = false;
	static constexpr uint32 GX2_BLEND_MASK_NONE = 0x00;
	static constexpr uint32 GX2_BLEND_MASK_ALL_TARGETS = 0xff;
	// originally going to be called GX2_COMMAND_BUFFER_SIZE, but there was a naming collision. Oops
	static constexpr uint32 NATIVE_GX2_COMMAND_BUFFER_SIZE = 0x400000;
	static constexpr size_t NATIVE_GX2_VERTEX_BUFFER_MIN_SIZE = 0x400000;
	static constexpr size_t NATIVE_GX2_UNIFORM_BUFFER_MIN_SIZE = 0x80000;

	extern CafeCompiler gCafeCompiler;
	extern bool gSkipGX2TextureDestroy;
	extern bool gGX2TeardownCanWaitForGpu;
	extern GX2Drawer* gActiveProcUIDrawer;

	extern const char* const PRESENT_VS;
	extern const char* const PRESENT_PS;
	extern const char* const BLUR_PS;
	extern const char* const VDP_SPRITE_PS;
	extern const char* const VDP_SPRITE_BATCH_VS;
	extern const char* const VDP_SPRITE_BATCH_PS;
	extern const char* const PALETTE_SPRITE_VS;
	extern const char* const PALETTE_SPRITE_PS;
	extern const char* const COLOR_VS;
	extern const char* const COLOR_PS;
	extern const char* const PLANE_VS;
	extern const char* const PLANE_PS;

	struct NativeTVConfig
	{
		uint32 width = FALLBACK_TV_WIDTH;
		uint32 height = FALLBACK_TV_HEIGHT;
		GX2TVRenderMode renderMode = GX2_TV_RENDER_MODE_WIDE_720P;
	};

	struct BitmapSample
	{
		uint32 center = 0;
		uint32 sampleXor = 0;
		uint32 nonBlackSamples = 0;
		uint32 alphaSamples = 0;
		uint32 rgbWithoutAlphaSamples = 0;
	};

	bool procUIAllowsRendering();
	bool isProcUITeardownActive();
	void registerProcUIForegroundReleaseHandler(GX2Drawer* drawer, const char* reason);
	uint32 toGpuLittleEndian32(uint32 value);
	uint64 hashCombine64(uint64 seed, uint64 value);
	uint64 hashStringReader(const StringReader& text);
	void* gx2Alloc(uint32 size, uint32 alignment);
	void gx2Free(void* ptr);
	void waitForGpuBeforeTeardown();
	GX2RResourceFlags cpuWriteToGpuReadFlags();
	void freeCompiledShaderGroup(WHBGfxShaderGroup& shaderGroup);
	bool compileShaderPair(WHBGfxShaderGroup& shaderGroup, const char* name, const char* vs, const char* ps);
	bool compilePixelShaderVariant(WHBGfxShaderGroup& shaderGroup, const char* name, const char* vs, const char* ps, const char* pixelDefines);
	void setCafeGLSLUniformBlockShaderMode(const WHBGfxShaderGroup& shaderGroup);
	BitmapSample sampleBitmap(const Bitmap& bitmap);
	uint32 toRGBA8(uint32 abgr);
	PresentVertex makePresentVertex(float x, float y, float u, float v, float depth = 0.0f);
	float spriteDepth(bool priorityFlag);
	NativeTVConfig queryNativeTVConfig();
	Vec2i getDrawableSize();
	Recti getLetterBoxRect(const Vec2i& sourceSize, const Vec2i& targetSize);
	Recti getIntegerLetterBoxRect(const Vec2i& sourceSize, const Vec2i& targetSize);
	Recti getIntegerFillRect(const Vec2i& sourceSize, const Vec2i& targetSize);
	Recti getScaleToFillRect(const Vec2i& sourceSize, const Vec2i& targetSize);
	Recti getConfiguredScanoutRect(const Vec2i& sourceSize, const Vec2i& targetSize);
	uint32 getSamplerLocation(const WHBGfxShaderGroup& shaderGroup);
	uint32 getSamplerLocation(const WHBGfxShaderGroup& shaderGroup, const char* name);
	PixelUniformSlot getPixelUniformSlot(const WHBGfxShaderGroup& shaderGroup, const char* name);
	PixelUniformSlot getVertexUniformSlot(const WHBGfxShaderGroup& shaderGroup, const char* name);
	bool getPixelUniformBlockIndex(const WHBGfxShaderGroup& shaderGroup, const char* name, uint32& outIndex);
	bool addAttrib(WHBGfxShaderGroup& shaderGroup, const char* name, uint32 buffer, uint32 offset, GX2AttribFormat format);
	bool makeFetchShader(WHBGfxShaderGroup& shaderGroup);
	void clearShaderGroup(WHBGfxShaderGroup& shaderGroup);
	bool bitmapContainsTransparentPixels(const Bitmap& bitmap);
	bool bitmapRegionContainsTransparentPixels(const Bitmap& bitmap, const Recti& inputRect);
	void logBitmapSample(const char* label, const Bitmap& bitmap);
	void logTextureSample(const char* label, const DrawerTexture* texture);
	void destroyTextureStorage(GX2Texture& texture, bool ownsImage);
	bool initializeTextureStorage(GX2Texture& texture, const Vec2i& size);
	void uploadBitmapRegionToTexture(GX2Texture& texture, const Bitmap& bitmap, const Recti& inputRect);
	void uploadBitmapRegionsToTexture(GX2Texture& texture, const Bitmap& bitmap, const std::vector<Recti>& inputRects);
	void uploadBitmapToTexture(GX2Texture& texture, const Bitmap& bitmap);
	void invalidateSurfaceAfterColorWrite(const GX2Surface& surface);
	bool initializeColorBuffer(GX2ColorBuffer& colorBuffer, const Vec2i& size, GX2SurfaceUse useFlags);
	bool initializeDepthBuffer(GX2DepthBuffer& depthBuffer, const Vec2i& size);
	void initializeTextureViewFromColorBuffer(GX2Texture& texture, const GX2ColorBuffer& colorBuffer);
	void buildPaletteSpriteBitmap(Bitmap& output, const PaletteSprite& sprite, const PaletteBase& palette);
}

class GX2DrawerResources
{
public:
	using ColorVertex = gx2drawer::ColorVertex;
	using GX2DrawerTextureImplementation = gx2drawer::GX2DrawerTextureImplementation;
	using PaletteSpriteVertex = gx2drawer::PaletteSpriteVertex;
	using PixelUniformSlot = gx2drawer::PixelUniformSlot;
	using PlaneVertex = gx2drawer::PlaneVertex;
	using PresentVertex = gx2drawer::PresentVertex;

	struct CachedTextKey
	{
		uintptr_t mFontPtr = 0;
		uint32 mFontChangeCounter = 0;
		uint64 mTextHash = 0;
		uint32 mTextLength = 0;
		int16 mSpacing = 0;
		bool mWideText = false;

		bool operator==(const CachedTextKey& other) const
		{
			return mFontPtr == other.mFontPtr
				&& mFontChangeCounter == other.mFontChangeCounter
				&& mTextHash == other.mTextHash
				&& mTextLength == other.mTextLength
				&& mSpacing == other.mSpacing
				&& mWideText == other.mWideText;
		}
	};

	struct CachedTextKeyHasher
	{
		size_t operator()(const CachedTextKey& key) const
		{
			uint64 hash = gx2drawer::hashCombine64((uint64)key.mFontPtr, key.mFontChangeCounter);
			hash = gx2drawer::hashCombine64(hash, key.mTextHash);
			hash = gx2drawer::hashCombine64(hash, key.mTextLength);
			hash = gx2drawer::hashCombine64(hash, (uint16)key.mSpacing);
			hash = gx2drawer::hashCombine64(hash, key.mWideText ? 1 : 0);
			return (size_t)hash;
		}
	};

	struct CachedTextTexture
	{
		GX2Texture mTexture = {};
		Vec2i mSize;
		Recti mInnerRect;
		bool mContainsTransparentPixels = false;
		uint32 mLastUsedFrame = 0;
	};

	struct CachedGlyphKey
	{
		uintptr_t mFontPtr = 0;
		uint32 mFontChangeCounter = 0;
		uint32 mCharacter = 0;

		bool operator==(const CachedGlyphKey& other) const
		{
			return mFontPtr == other.mFontPtr
				&& mFontChangeCounter == other.mFontChangeCounter
				&& mCharacter == other.mCharacter;
		}
	};

	struct CachedGlyphKeyHasher
	{
		size_t operator()(const CachedGlyphKey& key) const
		{
			uint64 hash = gx2drawer::hashCombine64((uint64)key.mFontPtr, key.mFontChangeCounter);
			hash = gx2drawer::hashCombine64(hash, key.mCharacter);
			return (size_t)hash;
		}
	};

	struct CachedGlyphTexture
	{
		GX2Texture mTexture = {};
		Vec2i mSize;
		int mBorderLeft = 0;
		int mBorderTop = 0;
		bool mContainsTransparentPixels = false;
		uint32 mLastUsedFrame = 0;
	};

	struct ScratchTextureSlot
	{
		GX2Texture mTexture = {};
		Vec2i mSize;
		bool mUsedThisFrame = false;
	};

	struct DepthBufferSlot
	{
		GX2DepthBuffer mBuffer = {};
		Vec2i mSize;
		uint32 mLastUsedFrame = 0;
	};
	GX2DrawerResources();

	~GX2DrawerResources();

	bool initializeNativeDisplay();

	void restoreNativeDisplayState(const char* reason);

	void syncProcUIForegroundState();

	void showStartupFailureColor(float r, float g, float b);

	void destroyCpuColorBuffer();

	void destroyDepthBuffer(DepthBufferSlot& slot);

	void destroyDepthBuffers();

	GX2DepthBuffer* ensureDepthBuffer(const Vec2i& size);

	bool bindDepthBufferForCurrentTarget();

	void clearCurrentDepthBuffer();

	bool ensureCpuColorBuffer(const Vec2i& size);

	void destroyScanoutColorBuffer(GX2ColorBuffer& colorBuffer, Vec2i& colorBufferSize);

	bool ensureScanoutColorBuffer(GX2ColorBuffer& colorBuffer, Vec2i& colorBufferSize, const Vec2i& size, const char* label);

	bool ensureNativeResolveColorBuffer(const Vec2i& size);

	bool initializeShader();

	bool initializeColorShader();

	bool initializeBlurShader();

	bool initializePlaneShaderProgram(
		WHBGfxShaderGroup& shaderGroup,
		std::array<uint32, 5>& samplerLocations,
		PixelUniformSlot (&configUniforms)[4],
		uint32& uniformBlockLocation,
		uint32& uniformBlockSize,
		const char* name,
		const char* pixelShader,
		const char* pixelDefines = nullptr);

	bool initializePlaneShader();

	bool initializeVdpSpriteShader();

	bool initializeVdpSpriteBatchShader();

	bool initializePaletteSpriteShader();

	void initializePixelUniformBlock();

	void initializeSampler();

	void initializeVertexBuffer();

	GX2Sampler& getSampler(SamplingMode samplingMode, TextureWrapMode wrapMode);

	bool ensureDynamicVertexBuffer(size_t requiredBytes);

	template<typename VertexType>
	VertexType* allocateDynamicVertices(uint32 count)
	{
		const size_t bytes = (size_t)count * sizeof(VertexType);
		if (!ensureDynamicVertexBuffer(bytes))
			return nullptr;
		size_t alignedOffset = (mDynamicVertexWriteOffset + 0x3f) & ~(size_t)0x3f;
		if (alignedOffset + bytes > mDynamicVertexCapacity)
		{
			GX2Flush();
			GX2DrawDone();
			alignedOffset = 0;
			mDynamicVertexWriteOffset = 0;
		}
		VertexType* vertices = reinterpret_cast<VertexType*>(mDynamicVertexBuffer + alignedOffset);
		mDynamicVertexWriteOffset = alignedOffset + bytes;
		return vertices;
	}

	PresentVertex* allocateVertices(uint32 count);

	ColorVertex* allocateColorVertices(uint32 count);

	PlaneVertex* allocatePlaneVertices(uint32 count);

	float toClipX(float x) const;

	float toClipY(float y) const;

	void fillRectVertices(PresentVertex* vertices, const Recti& rect, const Vec2f& uv0, const Vec2f& uv1, float depth = 0.0f) const;

	void fillTargetRectVertices(PresentVertex* vertices, const Recti& rect, uint32 targetWidth, uint32 targetHeight) const;

	void fillColorRectVertices(ColorVertex* vertices, const Recti& rect, const Color& color, float depth = 0.5f) const;

	void fillPlaneVertices(PlaneVertex* vertices, const Recti& rect, float depth = 0.0f) const;

	void fillPaletteSpriteRectVertices(PaletteSpriteVertex* vertices, const Recti& rect, float depth = 0.0f) const;

	void fillPaletteSpriteMeshVertices(PaletteSpriteVertex* vertices, const std::vector<DrawerMeshVertex>& triangles, float depth = 0.0f) const;

	void setupViewport(const Recti& viewport, bool windowTarget);

	void applyScissor();

	void applyFullTargetScissor(uint32 width, uint32 height);

	void setTargetChannelMask(GX2ChannelMask mask);

	void applyDepthDisabled();

	bool drawDepthClearRect();

	void applyPriorityPlaneDepthWrite();

	void applySpriteDepthTest();

	void applyBlendMode();

	bool bindColorBuffer(GX2ColorBuffer& colorBuffer, const Recti& viewport, bool windowTarget);

	bool beginFrame();

	void finishFrame();

	void cancelFrameForProcUI();

	void releaseForegroundForProcUI();

	bool bindWindowTarget(const Recti& viewport);

	bool bindRenderTarget(DrawerTexture& texture, const Recti& viewport);

	bool mayRenderAnything() const;

	void writeUniformBlockColorBytes(uint8* uniformBlock, uint32 uniformBlockSize, const PixelUniformSlot& slot, const Color& color);

	void writeUniformBlockVec4Bytes(uint8* uniformBlock, uint32 uniformBlockSize, const PixelUniformSlot& slot, const Vec4f& value);

	void writeGpuFloat4(uint32* outData, const float* data);

	void setPixelUniformColor(const PixelUniformSlot& slot, const Color& color);

	void setPixelUniformVec4(const PixelUniformSlot& slot, const Vec4f& value);

	bool ensureDynamicUniformBuffer(size_t requiredBytes);

	uint8* allocateUniformBlock(uint32 size);

	void setPixelUniformColors(const Color& tintColor, const Color& addedColor);

	void setFourVec4PixelUniforms(PixelUniformSlot* slots, uint32 blockLocation, uint32 blockSize, const Vec4f& config0, const Vec4f& config1, const Vec4f& config2, const Vec4f& config3);

	void setTwoVec4PixelUniforms(PixelUniformSlot* slots, uint32 blockLocation, uint32 blockSize, const Vec4f& config0, const Vec4f& config1);

	void setPlaneUniforms(PixelUniformSlot* configUniforms, uint32 uniformBlockLocation, uint32 uniformBlockSize, const Vec4f& config0, const Vec4f& config1, const Vec4f& config2, const Vec4f& config3);

	void setVdpSpriteUniforms(const Vec4f& config0, const Vec4f& config1, const Vec4f& tintColor, const Vec4f& addedColor);

	void setPaletteSpriteUniforms(const Vec4f& config0, const Vec4f& config1, const Vec4f& tintColor, const Vec4f& addedColor);

	void setBlurUniforms(const Vec4f& texelOffset, const Vec4f& kernel);

	void setVertexUniformTransform(const PixelUniformSlot& slot, const Vec4f& transform);

	bool submitTextureVertices(GX2Texture& texture, PresentVertex* gpuVertices, uint32 vertexCount, SamplingMode samplingMode, TextureWrapMode wrapMode, const Color& tintColor = Color::WHITE, const Color& addedColor = Color::TRANSPARENT, bool useSpriteDepth = false);

	bool shouldUseAlphaBlendForTexture(bool textureContainsTransparentPixels, const Color& tintColor, const Color& addedColor) const;

	template<typename DrawFunc>
	bool drawWithTextureAlphaMode(bool useAlphaBlend, DrawFunc&& drawFunc)
	{
		if (!useAlphaBlend || mCurrentBlendMode != BlendMode::OPAQUE)
			return drawFunc();

		const BlendMode previousBlendMode = mCurrentBlendMode;
		mCurrentBlendMode = BlendMode::ALPHA;
		const bool result = drawFunc();
		mCurrentBlendMode = previousBlendMode;
		return result;
	}

	bool drawTextureVertices(GX2Texture& texture, const PresentVertex* cpuVertices, uint32 vertexCount, SamplingMode samplingMode, TextureWrapMode wrapMode, const Color& tintColor = Color::WHITE, const Color& addedColor = Color::TRANSPARENT, bool useSpriteDepth = false);

	bool drawTexturedRect(const Recti& rect, GX2Texture& texture, const Vec2f& uv0, const Vec2f& uv1, SamplingMode samplingMode, TextureWrapMode wrapMode, const Color& tintColor = Color::WHITE, const Color& addedColor = Color::TRANSPARENT, bool useSpriteDepth = false, float depth = 0.0f);

	void prepareRenderTargetTextureForRead(GX2DrawerTextureImplementation& implementation);

	GX2Texture* uploadScratchBitmap(const Bitmap& bitmap);

	bool drawScratchBitmap(const Recti& rect, const Bitmap& bitmap, SamplingMode samplingMode = SamplingMode::POINT, TextureWrapMode wrapMode = TextureWrapMode::CLAMP, const Color& tintColor = Color::WHITE, const Color& addedColor = Color::TRANSPARENT);

	bool drawColoredRect(const Recti& rect, const Color& color);

	bool drawDrawerTextureRect(const Recti& rect, DrawerTexture& texture, const Color& tintColor, const Color& addedColor, const Vec2f& uv0, const Vec2f& uv1, bool useSpriteDepth = false, float depth = 0.0f, bool allowOpaqueAlphaPromotion = true);

	bool drawMesh(const MeshDrawCommand& dc);

	bool drawGX2TextureSprite(const GX2TextureSpriteDrawCommand& dc);

	bool drawMeshVertexColor(const MeshVertexColorDrawCommand& dc);

	GX2Texture* getNativeTexture(DrawerTexture& texture);

	void bindBlurState(uint32 targetWidth, uint32 targetHeight, GX2Texture& texture);

	bool drawGX2Blur(const GX2BlurDrawCommand& dc);

	GX2Texture& getDataAtlasTextureView(GX2Texture& texture);

	void bindPlaneState(uint32 targetWidth, uint32 targetHeight, GX2Texture& planeDataTexture, WHBGfxShaderGroup& shaderGroup, const std::array<uint32, 5>& samplerLocations);

	bool submitGX2PlaneRect(const GX2PlaneDrawCommand& dc, const Recti& rect, float paletteOffset);

	bool drawGX2Plane(const GX2PlaneDrawCommand& dc);

	void bindVdpSpriteState(uint32 targetWidth, uint32 targetHeight, GX2Texture& planeDataTexture);

	bool drawGX2VdpSprite(const GX2VdpSpriteDrawCommand& dc);

	void bindVdpSpriteBatchState(uint32 targetWidth, uint32 targetHeight, GX2Texture& planeDataTexture);

	bool drawGX2VdpSpriteBatch(const std::vector<const GX2VdpSpriteDrawCommand*>& commands);

	void bindPaletteSpriteState(uint32 targetWidth, uint32 targetHeight, GX2Texture& dataTexture);

	bool drawGX2PaletteSprite(const GX2PaletteSpriteDrawCommand& dc);

	bool drawComponentSpriteRect(const Recti& rect, const SpriteCollection::Item& item, const Color& tintColor);

	bool drawPaletteSpriteRect(const Recti& rect, const SpriteCollection::Item& item, const PaletteBase& palette, const Color& tintColor);

	template<typename T>
	CachedTextTexture* getCachedTextTexture(Font& font, const T& text, int spacing)
	{
		const StringReader reader(text);
		if (reader.mLength == 0)
			return nullptr;

		CachedTextKey key;
		key.mFontPtr = (uintptr_t)&font;
		key.mFontChangeCounter = font.getChangeCounter();
		key.mTextHash = gx2drawer::hashStringReader(reader);
		key.mTextLength = (uint32)reader.mLength;
		key.mSpacing = (int16)spacing;
		key.mWideText = (nullptr != reader.mWString);

		auto it = mTextTextures.find(key);
		if (it == mTextTextures.end())
		{
			it = mTextTextures.emplace(std::piecewise_construct, std::forward_as_tuple(key), std::forward_as_tuple()).first;
			CachedTextTexture& cached = it->second;
			font.printBitmap(mTempTextBitmap, cached.mInnerRect, reader, spacing, &mTempTextReservedSize);
			if (mTempTextBitmap.empty() || !gx2drawer::initializeTextureStorage(cached.mTexture, mTempTextBitmap.getSize()))
			{
				mTextTextures.erase(it);
				return nullptr;
			}
			gx2drawer::uploadBitmapToTexture(cached.mTexture, mTempTextBitmap);
			cached.mSize = mTempTextBitmap.getSize();
			cached.mContainsTransparentPixels = gx2drawer::bitmapContainsTransparentPixels(mTempTextBitmap);
		}

		CachedTextTexture& cached = it->second;
		cached.mLastUsedFrame = mPresentCount;
		return &cached;
	}

	void destroyCachedTextTexture(CachedTextTexture& cached);

	CachedGlyphTexture* getCachedGlyphTexture(Font& font, const Font::TypeInfo& typeInfo);

	void destroyCachedGlyphTexture(CachedGlyphTexture& cached);

	void cleanupTextTextureCache();

	bool drawSprite(const SpriteDrawCommand& sc);

	bool drawSpriteRect(const SpriteRectDrawCommand& sc);

	template<typename T>
	void printText(Font& font, const T& text, const Recti& rect, const DrawerPrintOptions& printOptions)
	{
		const StringReader reader(text);
		if (reader.mLength == 0)
			return;

		const Vec2i textPosition = font.alignText(rect, reader, printOptions.mAlignment);
		mTempTextTypeInfos.clear();
		font.getTypeInfos(mTempTextTypeInfos, textPosition, reader, printOptions.mSpacing);
		if (mTempTextTypeInfos.empty())
			return;

		const BlendMode previousBlendMode = mCurrentBlendMode;
		const SamplingMode previousSamplingMode = mCurrentSamplingMode;
		const TextureWrapMode previousWrapMode = mCurrentWrapMode;
		// Match OpenGL text composition: draw each processed glyph separately so
		// outlines and shadows are blended in the same order as the PC renderer.
		mCurrentBlendMode = BlendMode::ALPHA;
		mCurrentSamplingMode = SamplingMode::POINT;
		mCurrentWrapMode = TextureWrapMode::CLAMP;
		if constexpr (gx2drawer::ENABLE_GX2_DRAWER_DIAGNOSTICS || gx2drawer::ENABLE_GX2_TEXT_DIAGNOSTICS)
		{
			if (mTextDebugLogCount < 16 || ((mPresentCount % 300) == 0 && mTextDebugLogCount < 64))
			{
				RMX_LOG_INFO("GX2Drawer: text draw rect=" << rect.x << "," << rect.y << " " << rect.width << "x" << rect.height
					<< " glyphs=" << mTempTextTypeInfos.size()
					<< " align=" << printOptions.mAlignment
					<< " tintA=" << printOptions.mTintColor.a);
				++mTextDebugLogCount;
			}
		}

		for (const Font::TypeInfo& typeInfo : mTempTextTypeInfos)
		{
			CachedGlyphTexture* cachedGlyph = getCachedGlyphTexture(font, typeInfo);
			if (nullptr == cachedGlyph || nullptr == cachedGlyph->mTexture.surface.image || cachedGlyph->mSize.x <= 0 || cachedGlyph->mSize.y <= 0)
				continue;

			const Vec2i drawPosition = typeInfo.mPosition - Vec2i(cachedGlyph->mBorderLeft, cachedGlyph->mBorderTop);
			drawTexturedRect(Recti(drawPosition, cachedGlyph->mSize), cachedGlyph->mTexture, Vec2f(0.0f, 0.0f), Vec2f(1.0f, 1.0f), SamplingMode::POINT, TextureWrapMode::CLAMP, printOptions.mTintColor, Color::TRANSPARENT);
		}

		mCurrentWrapMode = previousWrapMode;
		mCurrentSamplingMode = previousSamplingMode;
		mCurrentBlendMode = previousBlendMode;
	}

	void ensureScreenBitmap();

	void destroyTexture();

	bool ensureTexture(const Vec2i& size);

	void uploadScreenTexture();

	bool uploadScreenToCpuColorBuffer();

	void bindState(uint32 targetWidth, uint32 targetHeight, GX2Texture& texture, GX2Sampler& sampler);

	void bindColorState(uint32 targetWidth, uint32 targetHeight);

	void drawTextureToCurrentTarget(GX2Texture& texture, uint32 targetWidth, uint32 targetHeight, const Recti* targetRect = nullptr);

	void drawToCurrentTarget(uint32 targetWidth, uint32 targetHeight);

	bool drawNativeTargetToScanout(GX2ColorBuffer& scanoutColorBuffer, Vec2i& scanoutColorBufferSize, const Vec2i& scanoutSize, const char* label);

	void present();

public:
	Bitmap mScreenBitmap;
	int mScreenBitmapReservedSize = 0;
	bool mScreenDirty = false;
	bool mSetupSuccessful = false;
	bool mShaderReady = false;
	bool mColorShaderReady = false;
	bool mBlurShaderReady = false;
	bool mPlaneShaderReady = false;
	bool mPlaneSimpleShaderReady = false;
	bool mPlaneHScrollShaderReady = false;
	bool mVdpSpriteShaderReady = false;
	bool mVdpSpriteBatchShaderReady = false;
	bool mPaletteSpriteShaderReady = false;
	bool mOwnsGfx = false;
	bool mOwnsProc = false;
	void* mCommandBuffer = nullptr;
	void* mTvScanBuffer = nullptr;
	void* mDrcScanBuffer = nullptr;
	uint32 mTvScanBufferSize = 0;
	uint32 mDrcScanBufferSize = 0;
	GX2TVRenderMode mTvRenderMode = GX2_TV_RENDER_MODE_WIDE_720P;
	GX2ContextState* mNativeContext = nullptr;
	Vec2i mNativeDrawableSize = Vec2i((int)gx2drawer::FALLBACK_TV_WIDTH, (int)gx2drawer::FALLBACK_TV_HEIGHT);
	Vec2i mTvScanoutSize = Vec2i((int)gx2drawer::FALLBACK_TV_WIDTH, (int)gx2drawer::FALLBACK_TV_HEIGHT);
	Vec2i mDrcScanoutSize = Vec2i((int)gx2drawer::DRC_SCANOUT_WIDTH, (int)gx2drawer::DRC_SCANOUT_HEIGHT);
	WHBGfxShaderGroup mShaderGroup = {};
	WHBGfxShaderGroup mColorShaderGroup = {};
	WHBGfxShaderGroup mBlurShaderGroup = {};
	WHBGfxShaderGroup mPlaneShaderGroup = {};
	WHBGfxShaderGroup mPlaneSimpleShaderGroup = {};
	WHBGfxShaderGroup mPlaneHScrollShaderGroup = {};
	WHBGfxShaderGroup mVdpSpriteShaderGroup = {};
	WHBGfxShaderGroup mVdpSpriteBatchShaderGroup = {};
	WHBGfxShaderGroup mPaletteSpriteShaderGroup = {};
	std::array<GX2Sampler, 4> mSamplers = {};
	uint32 mSamplerLocation = 0;
	std::array<uint32, 5> mPlaneSamplerLocations = {};
	std::array<uint32, 5> mPlaneSimpleSamplerLocations = {};
	std::array<uint32, 5> mPlaneHScrollSamplerLocations = {};
	uint32 mBlurSamplerLocation = UINT32_MAX;
	GX2Texture mDataAtlasTextureView = {};
	std::array<uint32, 2> mVdpSpriteSamplerLocations = {};
	std::array<uint32, 2> mVdpSpriteBatchSamplerLocations = {};
	std::array<uint32, 2> mPaletteSpriteSamplerLocations = {};
	PixelUniformSlot mTintUniform;
	PixelUniformSlot mAddedUniform;
	PixelUniformSlot mPlaneConfigUniforms[4];
	PixelUniformSlot mPlaneSimpleConfigUniforms[4];
	PixelUniformSlot mPlaneHScrollConfigUniforms[4];
	PixelUniformSlot mVdpSpriteUniforms[4];
	PixelUniformSlot mPaletteSpriteUniforms[4];
	PixelUniformSlot mBlurUniforms[2];
	uint8* mPixelUniformBlock = nullptr;
	uint32 mPixelUniformBlockLocation = UINT32_MAX;
	uint32 mPixelUniformBlockSize = 0;
	uint32 mPlaneUniformBlockLocation = UINT32_MAX;
	uint32 mPlaneUniformBlockSize = 0;
	uint32 mPlaneSimpleUniformBlockLocation = UINT32_MAX;
	uint32 mPlaneSimpleUniformBlockSize = 0;
	uint32 mPlaneHScrollUniformBlockLocation = UINT32_MAX;
	uint32 mPlaneHScrollUniformBlockSize = 0;
	uint32 mVdpSpriteUniformBlockLocation = UINT32_MAX;
	uint32 mVdpSpriteUniformBlockSize = 0;
	uint32 mPaletteSpriteUniformBlockLocation = UINT32_MAX;
	uint32 mPaletteSpriteUniformBlockSize = 0;
	uint32 mBlurUniformBlockLocation = UINT32_MAX;
	uint32 mBlurUniformBlockSize = 0;
	uint32 mUploadLogCount = 0;
	uint32 mTexturePresentLogCount = 0;
	uint32 mPresentTextureCreateLogCount = 0;
	uint32 mCpuPresentLogCount = 0;
	uint32 mPresentLogCount = 0;
	uint32 mPresentModeLogCount = 0;
	uint32 mResolvePresentLogCount = 0;
	uint32 mPresentCount = 0;
	uint32 mObservedProcUIForegroundGeneration = 0;
	GX2ColorBuffer mCpuColorBuffer = {};
	Vec2i mCpuColorBufferSize;
	std::array<DepthBufferSlot, gx2drawer::DEPTH_BUFFER_CACHE_SIZE> mDepthBuffers;
	GX2DepthBuffer* mCurrentDepthBuffer = nullptr;
	GX2ColorBuffer mNativeResolveColorBuffer = {};
	Vec2i mNativeResolveColorBufferSize;
	GX2ColorBuffer mTvScanoutColorBuffer = {};
	Vec2i mTvScanoutColorBufferSize;
	GX2ColorBuffer mDrcScanoutColorBuffer = {};
	Vec2i mDrcScanoutColorBufferSize;
	GX2Texture mNativeColorTextureView = {};
	GX2Texture mPresentTexture = {};
	Vec2i mPresentTextureSize;
	PresentVertex* mVertexBuffer = nullptr;
	uint8* mDynamicVertexBuffer = nullptr;
	size_t mDynamicVertexCapacity = 0;
	size_t mDynamicVertexWriteOffset = 0;
	uint8* mDynamicUniformBuffer = nullptr;
	size_t mDynamicUniformCapacity = 0;
	size_t mDynamicUniformWriteOffset = 0;
	GX2ColorBuffer* mCurrentColorBuffer = nullptr;
	Recti mCurrentViewport;
	Recti mCurrentViewportTargetRect;
	Vec4f mPixelToViewSpaceTransform;
	std::vector<Recti> mScissorStack;
	bool mInvalidScissorRegion = false;
	bool mFrameActive = false;
	bool mWindowTargetBound = false;
	bool mWindowTargetCleared = false;
	bool mDepthActiveForTarget = false;
	bool mProcUIForegroundReleased = false;
	BlendMode mCurrentBlendMode = BlendMode::OPAQUE;
	SamplingMode mCurrentSamplingMode = SamplingMode::POINT;
	TextureWrapMode mCurrentWrapMode = TextureWrapMode::CLAMP;
	std::array<ScratchTextureSlot, gx2drawer::SCRATCH_TEXTURE_RING_SIZE> mScratchTextures;
	uint32 mScratchTextureCursor = 0;
	uint32 mScratchDebugLogCount = 0;
	uint32 mSpriteDebugLogCount = 0;
	uint32 mTextDebugLogCount = 0;
	bool mMenuCommandTraceDone = false;
	bool mSoftwarePresentLogged = false;
	GX2SpriteTextureManager mSpriteTextureManager;
	std::unordered_map<CachedTextKey, CachedTextTexture, CachedTextKeyHasher> mTextTextures;
	std::unordered_map<CachedGlyphKey, CachedGlyphTexture, CachedGlyphKeyHasher> mGlyphTextures;
	uint32 mNextTextCacheCleanupFrame = 0;
	Bitmap mScratchBitmap;
	int mScratchBitmapReservedSize = 0;
	Bitmap mSolidBitmap;
	int mSolidBitmapReservedSize = 0;
	Bitmap mTempTextBitmap;
	int mTempTextReservedSize = 0;
	std::vector<Font::TypeInfo> mTempTextTypeInfos;
};
#else
class GX2DrawerResources
{
public:
	bool mSetupSuccessful = false;
	Bitmap mScreenBitmap;
};
#endif
