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
#include "oxygen/helper/Logging.h"
#include "oxygen/rendering/sprite/PaletteSprite.h"
#include "oxygen/resources/PaletteCollection.h"

#if defined(PLATFORM_WIIU)
	#include <coreinit/cache.h>
	#include <gx2/mem.h>
	#include <gx2/surface.h>
	#include <gx2/texture.h>
	#include <gx2/utils.h>
	#include <gx2r/surface.h>

namespace gx2drawer
{
	BitmapSample sampleBitmap(const Bitmap& bitmap)
	{
		BitmapSample sample;
		if (bitmap.empty())
			return sample;

		sample.center = bitmap.getPixel(bitmap.getWidth() / 2, bitmap.getHeight() / 2);
		for (int y = 0; y < bitmap.getHeight(); y += std::max(1, bitmap.getHeight() / 8))
		{
			for (int x = 0; x < bitmap.getWidth(); x += std::max(1, bitmap.getWidth() / 8))
			{
				const uint32 pixel = bitmap.getPixel(x, y);
				sample.sampleXor ^= pixel;
				if ((pixel & 0x00ffffff) != 0)
				{
					++sample.nonBlackSamples;
					if ((pixel & 0xff000000) == 0)
					{
						++sample.rgbWithoutAlphaSamples;
					}
				}
				if ((pixel & 0xff000000) != 0)
				{
					++sample.alphaSamples;
				}
			}
		}
		return sample;
	}

	bool bitmapContainsTransparentPixels(const Bitmap& bitmap)
	{
		if (bitmap.empty())
			return false;

		const uint32* pixels = bitmap.getData();
		const int count = bitmap.getPixelCount();
		for (int i = 0; i < count; ++i)
		{
			if ((pixels[i] & 0xff000000) != 0xff000000)
				return true;
		}
		return false;
	}

	bool bitmapRegionContainsTransparentPixels(const Bitmap& bitmap, const Recti& inputRect)
	{
		if (bitmap.empty())
			return false;

		const Recti rect = Recti::getIntersection(inputRect, Recti(0, 0, bitmap.getWidth(), bitmap.getHeight()));
		if (rect.empty())
			return false;

		for (int y = 0; y < rect.height; ++y)
		{
			const uint32* pixels = bitmap.getPixelPointer(rect.x, rect.y + y);
			for (int x = 0; x < rect.width; ++x)
			{
				if ((pixels[x] & 0xff000000) != 0xff000000)
					return true;
			}
		}
		return false;
	}

	void logBitmapSample(const char* label, const Bitmap& bitmap)
	{
		const BitmapSample sample = sampleBitmap(bitmap);
		RMX_LOG_INFO(label << " size=" << bitmap.getWidth() << "x" << bitmap.getHeight()
			<< " nonBlack=" << sample.nonBlackSamples
			<< " alpha=" << sample.alphaSamples
			<< " rgbNoAlpha=" << sample.rgbWithoutAlphaSamples
			<< " xor=" << rmx::hexString(sample.sampleXor, 8)
			<< " center=" << rmx::hexString(sample.center, 8));
	}


	void logTextureSample(const char* label, const DrawerTexture* texture)
	{
		if (nullptr == texture)
		{
			RMX_LOG_INFO(label << " texture=null");
			return;
		}
		logBitmapSample(label, texture->getBitmap());
	}

	void destroyTextureStorage(GX2Texture& texture, bool ownsImage)
	{
		if (ownsImage && nullptr != texture.surface.image)
		{
			waitForGpuBeforeTeardown();
			GX2RDestroySurfaceEx(&texture.surface, texture.surface.resourceFlags);
		}
		memset(&texture, 0, sizeof(texture));
	}

	bool initializeTextureStorage(GX2Texture& texture, const Vec2i& size)
	{
		destroyTextureStorage(texture, true);
		if (size.x <= 0 || size.y <= 0)
			return false;

		memset(&texture, 0, sizeof(texture));
		texture.surface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
		texture.surface.width = (uint32)size.x;
		texture.surface.height = (uint32)size.y;
		texture.surface.depth = 1;
		texture.surface.mipLevels = 1;
		texture.surface.format = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
		texture.surface.aa = GX2_AA_MODE1X;
		texture.surface.use = GX2_SURFACE_USE_TEXTURE;
		texture.surface.tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
		GX2CalcSurfaceSizeAndAlignment(&texture.surface);
		texture.viewFirstMip = 0;
		texture.viewNumMips = 1;
		texture.viewFirstSlice = 0;
		texture.viewNumSlices = 1;
		texture.compMap = GX2_COMP_MAP(GX2_SQ_SEL_A, GX2_SQ_SEL_B, GX2_SQ_SEL_G, GX2_SQ_SEL_R);

		const GX2RResourceFlags flags = (GX2RResourceFlags)(
			GX2R_RESOURCE_BIND_TEXTURE |
			GX2R_RESOURCE_USAGE_CPU_WRITE |
			GX2R_RESOURCE_USAGE_GPU_READ |
			GX2R_RESOURCE_USAGE_FORCE_MEM2);
		if (!GX2RCreateSurface(&texture.surface, flags))
		{
			RMX_ERROR("GX2Drawer: GX2R texture allocation failed for " << size.x << "x" << size.y, return false);
		}
		GX2InitTextureRegs(&texture);

		void* pixels = GX2RLockSurfaceEx(&texture.surface, 0, GX2R_RESOURCE_USAGE_CPU_WRITE);
		if (nullptr != pixels)
		{
			memset(pixels, 0, texture.surface.imageSize);
			GX2RUnlockSurfaceEx(&texture.surface, 0, GX2R_RESOURCE_USAGE_CPU_WRITE);
			GX2RInvalidateSurface(&texture.surface, 0, cpuWriteToGpuReadFlags());
		}
		return true;
	}

	void invalidateCpuTextureRegion(const GX2Texture& texture, const Recti& rect, uint32 pitchBytes)
	{
		if (nullptr == texture.surface.image || rect.empty() || pitchBytes == 0)
			return;

		uint8* image = static_cast<uint8*>(texture.surface.image);
		const size_t rowBytes = (size_t)rect.width * sizeof(uint32);
		if (rowBytes == pitchBytes)
		{
			GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, image + (size_t)rect.y * pitchBytes, (uint32)((size_t)rect.height * pitchBytes));
			return;
		}

		for (int y = 0; y < rect.height; ++y)
		{
			uint8* row = image + (size_t)(rect.y + y) * pitchBytes + (size_t)rect.x * sizeof(uint32);
			GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, row, (uint32)rowBytes);
		}
	}

	void uploadBitmapRegionToTexture(GX2Texture& texture, const Bitmap& bitmap, const Recti& inputRect)
	{
		if (bitmap.empty() || nullptr == texture.surface.image)
			return;

		Recti rect = Recti::getIntersection(inputRect, Recti(0, 0, std::min<int>(bitmap.getWidth(), texture.surface.width), std::min<int>(bitmap.getHeight(), texture.surface.height)));
		if (rect.empty())
			return;

		uint8* dstBase = static_cast<uint8*>(GX2RLockSurfaceEx(&texture.surface, 0, GX2R_RESOURCE_USAGE_CPU_WRITE));
		if (nullptr == dstBase)
			return;

		const uint32 dstPitchBytes = texture.surface.pitch * 4;
		for (int y = 0; y < rect.height; ++y)
		{
			const uint32* src = bitmap.getPixelPointer(rect.x, rect.y + y);
			uint8* dst = dstBase + (size_t)(rect.y + y) * dstPitchBytes + (size_t)rect.x * sizeof(uint32);
			memcpy(dst, src, (size_t)rect.width * sizeof(uint32));
		}

		GX2RUnlockSurfaceEx(&texture.surface, 0, GX2R_RESOURCE_USAGE_CPU_WRITE);
		invalidateCpuTextureRegion(texture, rect, dstPitchBytes);
		GX2RInvalidateSurface(&texture.surface, 0, cpuWriteToGpuReadFlags());
		GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, texture.surface.image, texture.surface.imageSize);
	}

	void uploadBitmapRegionsToTexture(GX2Texture& texture, const Bitmap& bitmap, const std::vector<Recti>& inputRects)
	{
		if (bitmap.empty() || nullptr == texture.surface.image || inputRects.empty())
			return;

		const Recti bounds(0, 0, std::min<int>(bitmap.getWidth(), texture.surface.width), std::min<int>(bitmap.getHeight(), texture.surface.height));
		std::vector<Recti> rects;
		rects.reserve(inputRects.size());
		for (const Recti& inputRect : inputRects)
		{
			const Recti rect = Recti::getIntersection(inputRect, bounds);
			if (!rect.empty())
			{
				rects.push_back(rect);
			}
		}
		if (rects.empty())
			return;

		uint8* dstBase = static_cast<uint8*>(GX2RLockSurfaceEx(&texture.surface, 0, GX2R_RESOURCE_USAGE_CPU_WRITE));
		if (nullptr == dstBase)
			return;

		const uint32 dstPitchBytes = texture.surface.pitch * 4;
		for (const Recti& rect : rects)
		{
			for (int y = 0; y < rect.height; ++y)
			{
				const uint32* src = bitmap.getPixelPointer(rect.x, rect.y + y);
				uint8* dst = dstBase + (size_t)(rect.y + y) * dstPitchBytes + (size_t)rect.x * sizeof(uint32);
				memcpy(dst, src, (size_t)rect.width * sizeof(uint32));
			}
		}

		GX2RUnlockSurfaceEx(&texture.surface, 0, GX2R_RESOURCE_USAGE_CPU_WRITE);
		for (const Recti& rect : rects)
		{
			invalidateCpuTextureRegion(texture, rect, dstPitchBytes);
		}
		GX2RInvalidateSurface(&texture.surface, 0, cpuWriteToGpuReadFlags());
		GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, texture.surface.image, texture.surface.imageSize);
	}

	void uploadBitmapToTexture(GX2Texture& texture, const Bitmap& bitmap)
	{
		if (bitmap.empty() || nullptr == texture.surface.image)
			return;

		const Vec2i copySize(std::min<int>(bitmap.getWidth(), texture.surface.width), std::min<int>(bitmap.getHeight(), texture.surface.height));
		if (copySize.x <= 0 || copySize.y <= 0)
			return;

		uint8* dstBase = static_cast<uint8*>(GX2RLockSurfaceEx(&texture.surface, 0, GX2R_RESOURCE_USAGE_CPU_WRITE));
		if (nullptr == dstBase)
			return;

		const uint32 dstPitchBytes = texture.surface.pitch * 4;
		for (int y = 0; y < copySize.y; ++y)
		{
			const uint32* src = bitmap.getPixelPointer(0, y);
			uint8* dst = dstBase + (size_t)y * dstPitchBytes;
			memcpy(dst, src, (size_t)copySize.x * sizeof(uint32));
		}

		GX2RUnlockSurfaceEx(&texture.surface, 0, GX2R_RESOURCE_USAGE_CPU_WRITE);
		GX2RInvalidateSurface(&texture.surface, 0, cpuWriteToGpuReadFlags());
		GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, texture.surface.image, texture.surface.imageSize);
	}

	void invalidateSurfaceAfterColorWrite(const GX2Surface& surface)
	{
		if (nullptr != surface.image && surface.imageSize > 0)
		{
			GX2Invalidate((GX2InvalidateMode)(GX2_INVALIDATE_MODE_COLOR_BUFFER | GX2_INVALIDATE_MODE_TEXTURE), surface.image, surface.imageSize);
		}
		if (nullptr != surface.mipmaps && surface.mipmapSize > 0)
		{
			GX2Invalidate(GX2_INVALIDATE_MODE_TEXTURE, surface.mipmaps, surface.mipmapSize);
		}
	}

	bool initializeColorBuffer(GX2ColorBuffer& colorBuffer, const Vec2i& size, GX2SurfaceUse useFlags)
	{
		if (size.x <= 0 || size.y <= 0)
			return false;

		memset(&colorBuffer, 0, sizeof(colorBuffer));
		colorBuffer.surface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
		colorBuffer.surface.width = (uint32)size.x;
		colorBuffer.surface.height = (uint32)size.y;
		colorBuffer.surface.depth = 1;
		colorBuffer.surface.mipLevels = 1;
		colorBuffer.surface.format = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
		colorBuffer.surface.aa = GX2_AA_MODE1X;
		colorBuffer.surface.use = useFlags;
		colorBuffer.surface.tileMode = GX2_TILE_MODE_DEFAULT;
		colorBuffer.surface.swizzle = 0;
		GX2CalcSurfaceSizeAndAlignment(&colorBuffer.surface);
		colorBuffer.surface.image = gx2Alloc(colorBuffer.surface.imageSize, colorBuffer.surface.alignment);
		if (nullptr == colorBuffer.surface.image)
			return false;

		memset(colorBuffer.surface.image, 0, colorBuffer.surface.imageSize);
		GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, colorBuffer.surface.image, colorBuffer.surface.imageSize);
		colorBuffer.viewMip = 0;
		colorBuffer.viewFirstSlice = 0;
		colorBuffer.viewNumSlices = 1;
		colorBuffer.aaBuffer = nullptr;
		colorBuffer.aaSize = 0;
		GX2InitColorBufferRegs(&colorBuffer);
		return true;
	}

	bool initializeDepthBuffer(GX2DepthBuffer& depthBuffer, const Vec2i& size)
	{
		if (size.x <= 0 || size.y <= 0)
			return false;

		memset(&depthBuffer, 0, sizeof(depthBuffer));
		depthBuffer.surface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
		depthBuffer.surface.width = (uint32)size.x;
		depthBuffer.surface.height = (uint32)size.y;
		depthBuffer.surface.depth = 1;
		depthBuffer.surface.mipLevels = 1;
		depthBuffer.surface.format = GX2_SURFACE_FORMAT_FLOAT_D24_S8;
		depthBuffer.surface.aa = GX2_AA_MODE1X;
		depthBuffer.surface.use = GX2_SURFACE_USE_DEPTH_BUFFER;
		depthBuffer.surface.tileMode = GX2_TILE_MODE_DEFAULT;
		depthBuffer.surface.swizzle = 0;
		GX2CalcSurfaceSizeAndAlignment(&depthBuffer.surface);
		depthBuffer.surface.image = gx2Alloc(depthBuffer.surface.imageSize, depthBuffer.surface.alignment);
		if (nullptr == depthBuffer.surface.image)
			return false;

		memset(depthBuffer.surface.image, 0, depthBuffer.surface.imageSize);
		GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, depthBuffer.surface.image, depthBuffer.surface.imageSize);
		depthBuffer.viewMip = 0;
		depthBuffer.viewFirstSlice = 0;
		depthBuffer.viewNumSlices = 1;
		depthBuffer.hiZPtr = nullptr;
		depthBuffer.hiZSize = 0;
		depthBuffer.depthClear = 0.0f;
		depthBuffer.stencilClear = 0;
		GX2InitDepthBufferRegs(&depthBuffer);
		GX2InitDepthBufferHiZEnable(&depthBuffer, FALSE);
		return true;
	}

	void initializeTextureViewFromColorBuffer(GX2Texture& texture, const GX2ColorBuffer& colorBuffer)
	{
		memset(&texture, 0, sizeof(texture));
		texture.surface = colorBuffer.surface;
		texture.viewFirstMip = 0;
		texture.viewNumMips = 1;
		texture.viewFirstSlice = 0;
		texture.viewNumSlices = 1;
		texture.compMap = GX2_COMP_MAP(GX2_SQ_SEL_R, GX2_SQ_SEL_G, GX2_SQ_SEL_B, GX2_SQ_SEL_A);
		GX2InitTextureRegs(&texture);
	}

	void buildPaletteSpriteBitmap(Bitmap& output, const PaletteSprite& sprite, const PaletteBase& palette)
	{
		const PaletteBitmap& indexed = sprite.getBitmap();
		output.create(indexed.getSize());

		const uint32* colors = palette.getRawColors();
		const size_t colorCount = palette.getSize();
		uint32* dst = output.getData();
		for (int i = 0; i < indexed.getPixelCount(); ++i)
		{
			const uint8 index = indexed[i];
			dst[i] = (index < colorCount) ? colors[index] : 0;
		}
	}
}
#endif
#if defined(PLATFORM_WIIU)
using namespace gx2drawer;

void GX2DrawerResources::initializePixelUniformBlock()
{
	if (nullptr == mShaderGroup.pixelShader)
		return;

	int32 blockIndex = -1;
	if (mTintUniform.block >= 0)
		blockIndex = mTintUniform.block;
	else if (mAddedUniform.block >= 0)
		blockIndex = mAddedUniform.block;
	if (blockIndex < 0 || blockIndex >= (int32)mShaderGroup.pixelShader->uniformBlockCount)
		return;

	const GX2UniformBlock& block = mShaderGroup.pixelShader->uniformBlocks[blockIndex];
	mPixelUniformBlockLocation = block.offset;
	mPixelUniformBlockSize = std::max<uint32>(block.size, 0x20);
	mPixelUniformBlock = static_cast<uint8*>(gx2Alloc(mPixelUniformBlockSize, GX2_UNIFORM_BLOCK_ALIGNMENT));
	if (nullptr != mPixelUniformBlock)
	{
		memset(mPixelUniformBlock, 0, mPixelUniformBlockSize);
		if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
		{
			RMX_LOG_INFO("GX2Drawer: pixel uniform block location=" << mPixelUniformBlockLocation
				<< " size=" << mPixelUniformBlockSize
				<< " tintBlock=" << mTintUniform.block
				<< " tintOffset=" << mTintUniform.offset
				<< " addedBlock=" << mAddedUniform.block
				<< " addedOffset=" << mAddedUniform.offset);
		}
	}
}

void GX2DrawerResources::initializeSampler()
{
	for (int sampling = 0; sampling < 2; ++sampling)
	{
		for (int wrap = 0; wrap < 2; ++wrap)
		{
			const int index = sampling * 2 + wrap;
			const GX2TexClampMode clampMode = (wrap == 0) ? GX2_TEX_CLAMP_MODE_CLAMP : GX2_TEX_CLAMP_MODE_WRAP;
			const GX2TexXYFilterMode filterMode = (sampling == 0) ? GX2_TEX_XY_FILTER_MODE_POINT : GX2_TEX_XY_FILTER_MODE_LINEAR;
			GX2InitSampler(&mSamplers[index], clampMode, filterMode);
			GX2InitSamplerZMFilter(&mSamplers[index], GX2_TEX_Z_FILTER_MODE_NONE, GX2_TEX_MIP_FILTER_MODE_NONE);
		}
	}
}

void GX2DrawerResources::initializeVertexBuffer()
{
	mVertexBuffer = static_cast<PresentVertex*>(gx2Alloc(sizeof(PresentVertex) * PRESENT_VERTEX_COUNT, 0x40));
	if (nullptr == mVertexBuffer)
	{
		mSetupSuccessful = false;
		return;
	}

	const PresentVertex vertices[PRESENT_VERTEX_COUNT] =
	{
		makePresentVertex(-1.0f, -1.0f, 0.0f, 1.0f),
		makePresentVertex( 1.0f, -1.0f, 1.0f, 1.0f),
		makePresentVertex(-1.0f,  1.0f, 0.0f, 0.0f),
		makePresentVertex(-1.0f,  1.0f, 0.0f, 0.0f),
		makePresentVertex( 1.0f, -1.0f, 1.0f, 1.0f),
		makePresentVertex( 1.0f,  1.0f, 1.0f, 0.0f),
	};
	memcpy(mVertexBuffer, vertices, sizeof(vertices));
	DCFlushRange(mVertexBuffer, sizeof(vertices));
	GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, mVertexBuffer, sizeof(vertices));
}

GX2Sampler& GX2DrawerResources::getSampler(SamplingMode samplingMode, TextureWrapMode wrapMode)
{
	const int sampling = (samplingMode == SamplingMode::BILINEAR) ? 1 : 0;
	const int wrap = (wrapMode == TextureWrapMode::REPEAT) ? 1 : 0;
	return mSamplers[sampling * 2 + wrap];
}

bool GX2DrawerResources::ensureDynamicVertexBuffer(size_t requiredBytes)
{
	if (requiredBytes <= mDynamicVertexCapacity && nullptr != mDynamicVertexBuffer)
		return true;

	if (nullptr != mDynamicVertexBuffer)
	{
		GX2DrawDone();
		gx2Free(mDynamicVertexBuffer);
		mDynamicVertexBuffer = nullptr;
		mDynamicVertexCapacity = 0;
		mDynamicVertexWriteOffset = 0;
	}

	mDynamicVertexCapacity = std::max<size_t>(requiredBytes, NATIVE_GX2_VERTEX_BUFFER_MIN_SIZE);
	mDynamicVertexBuffer = static_cast<uint8*>(gx2Alloc((uint32)mDynamicVertexCapacity, 0x40));
	return nullptr != mDynamicVertexBuffer;
}

void GX2DrawerResources::writeUniformBlockColorBytes(uint8* uniformBlock, uint32 uniformBlockSize, const PixelUniformSlot& slot, const Color& color)
{
	if (nullptr == uniformBlock || slot.block < 0 || slot.offset + 16 > uniformBlockSize)
		return;

	const float data[4] = { color.r, color.g, color.b, color.a };
	uint8* dst = uniformBlock + slot.offset;
	for (int i = 0; i < 4; ++i)
	{
		uint32 bits;
		memcpy(&bits, &data[i], sizeof(bits));
		bits = toGpuLittleEndian32(bits);
		memcpy(dst + i * sizeof(uint32), &bits, sizeof(bits));
	}
}

void GX2DrawerResources::writeUniformBlockVec4Bytes(uint8* uniformBlock, uint32 uniformBlockSize, const PixelUniformSlot& slot, const Vec4f& value)
{
	if (nullptr == uniformBlock || slot.block < 0 || slot.offset + 16 > uniformBlockSize)
		return;

	const float data[4] = { value.x, value.y, value.z, value.w };
	uint8* dst = uniformBlock + slot.offset;
	for (int i = 0; i < 4; ++i)
	{
		uint32 bits;
		memcpy(&bits, &data[i], sizeof(bits));
		bits = toGpuLittleEndian32(bits);
		memcpy(dst + i * sizeof(uint32), &bits, sizeof(bits));
	}
}

void GX2DrawerResources::writeGpuFloat4(uint32* outData, const float* data)
{
	for (int i = 0; i < 4; ++i)
	{
		uint32 bits;
		memcpy(&bits, &data[i], sizeof(bits));
		outData[i] = toGpuLittleEndian32(bits);
	}
}

void GX2DrawerResources::setPixelUniformColor(const PixelUniformSlot& slot, const Color& color)
{
	if (slot.offset == UINT32_MAX)
		return;
	if (slot.block >= 0)
		return;
	const float data[4] = { color.r, color.g, color.b, color.a };
	uint32 gpuData[4];
	writeGpuFloat4(gpuData, data);
	GX2SetPixelUniformReg(slot.offset, 4, gpuData);
}

void GX2DrawerResources::setPixelUniformVec4(const PixelUniformSlot& slot, const Vec4f& value)
{
	if (slot.offset == UINT32_MAX || slot.block >= 0)
		return;
	const float data[4] = { value.x, value.y, value.z, value.w };
	uint32 gpuData[4];
	writeGpuFloat4(gpuData, data);
	GX2SetPixelUniformReg(slot.offset, 4, gpuData);
}

bool GX2DrawerResources::ensureDynamicUniformBuffer(size_t requiredBytes)
{
	if (requiredBytes <= mDynamicUniformCapacity && nullptr != mDynamicUniformBuffer)
		return true;

	if (nullptr != mDynamicUniformBuffer)
	{
		GX2DrawDone();
		gx2Free(mDynamicUniformBuffer);
		mDynamicUniformBuffer = nullptr;
		mDynamicUniformCapacity = 0;
		mDynamicUniformWriteOffset = 0;
	}

	mDynamicUniformCapacity = std::max<size_t>(requiredBytes, NATIVE_GX2_UNIFORM_BUFFER_MIN_SIZE);
	mDynamicUniformBuffer = static_cast<uint8*>(gx2Alloc((uint32)mDynamicUniformCapacity, GX2_UNIFORM_BLOCK_ALIGNMENT));
	return nullptr != mDynamicUniformBuffer;
}

uint8* GX2DrawerResources::allocateUniformBlock(uint32 size)
{
	if (size == 0)
		return nullptr;

	if (!ensureDynamicUniformBuffer(size))
		return nullptr;
	size_t alignedOffset = (mDynamicUniformWriteOffset + (GX2_UNIFORM_BLOCK_ALIGNMENT - 1)) & ~(size_t)(GX2_UNIFORM_BLOCK_ALIGNMENT - 1);
	if (alignedOffset + size > mDynamicUniformCapacity)
	{
		GX2Flush();
		GX2DrawDone();
		alignedOffset = 0;
		mDynamicUniformWriteOffset = 0;
	}
	uint8* uniformBlock = mDynamicUniformBuffer + alignedOffset;
	mDynamicUniformWriteOffset = alignedOffset + size;
	return uniformBlock;
}

void GX2DrawerResources::setPixelUniformColors(const Color& tintColor, const Color& addedColor)
{
	if (mPixelUniformBlockLocation != UINT32_MAX && mPixelUniformBlockSize > 0 && (mTintUniform.block >= 0 || mAddedUniform.block >= 0))
	{
		uint8* uniformBlock = allocateUniformBlock(mPixelUniformBlockSize);
		if (nullptr == uniformBlock)
			return;
		memset(uniformBlock, 0, mPixelUniformBlockSize);
		writeUniformBlockColorBytes(uniformBlock, mPixelUniformBlockSize, mTintUniform, tintColor);
		writeUniformBlockColorBytes(uniformBlock, mPixelUniformBlockSize, mAddedUniform, addedColor);
		GX2Invalidate((GX2InvalidateMode)(GX2_INVALIDATE_MODE_CPU | GX2_INVALIDATE_MODE_UNIFORM_BLOCK), uniformBlock, mPixelUniformBlockSize);
		GX2SetPixelUniformBlock(mPixelUniformBlockLocation, mPixelUniformBlockSize, uniformBlock);
		return;
	}

	setPixelUniformColor(mTintUniform, tintColor);
	setPixelUniformColor(mAddedUniform, addedColor);
}

void GX2DrawerResources::setFourVec4PixelUniforms(PixelUniformSlot* slots, uint32 blockLocation, uint32 blockSize, const Vec4f& config0, const Vec4f& config1, const Vec4f& config2, const Vec4f& config3)
{
	if (blockLocation != UINT32_MAX && blockSize >= 64)
	{
		uint8* uniformBlock = allocateUniformBlock(blockSize);
		if (nullptr == uniformBlock)
			return;
		memset(uniformBlock, 0, blockSize);
		writeUniformBlockVec4Bytes(uniformBlock, blockSize, slots[0], config0);
		writeUniformBlockVec4Bytes(uniformBlock, blockSize, slots[1], config1);
		writeUniformBlockVec4Bytes(uniformBlock, blockSize, slots[2], config2);
		writeUniformBlockVec4Bytes(uniformBlock, blockSize, slots[3], config3);
		GX2Invalidate((GX2InvalidateMode)(GX2_INVALIDATE_MODE_CPU | GX2_INVALIDATE_MODE_UNIFORM_BLOCK), uniformBlock, blockSize);
		GX2SetPixelUniformBlock(blockLocation, blockSize, uniformBlock);
		return;
	}

	setPixelUniformVec4(slots[0], config0);
	setPixelUniformVec4(slots[1], config1);
	setPixelUniformVec4(slots[2], config2);
	setPixelUniformVec4(slots[3], config3);
}

void GX2DrawerResources::setTwoVec4PixelUniforms(PixelUniformSlot* slots, uint32 blockLocation, uint32 blockSize, const Vec4f& config0, const Vec4f& config1)
{
	if (blockLocation != UINT32_MAX && blockSize >= 32)
	{
		uint8* uniformBlock = allocateUniformBlock(blockSize);
		if (nullptr == uniformBlock)
			return;
		memset(uniformBlock, 0, blockSize);
		writeUniformBlockVec4Bytes(uniformBlock, blockSize, slots[0], config0);
		writeUniformBlockVec4Bytes(uniformBlock, blockSize, slots[1], config1);
		GX2Invalidate((GX2InvalidateMode)(GX2_INVALIDATE_MODE_CPU | GX2_INVALIDATE_MODE_UNIFORM_BLOCK), uniformBlock, blockSize);
		GX2SetPixelUniformBlock(blockLocation, blockSize, uniformBlock);
		return;
	}

	setPixelUniformVec4(slots[0], config0);
	setPixelUniformVec4(slots[1], config1);
}

void GX2DrawerResources::setPlaneUniforms(PixelUniformSlot* configUniforms, uint32 uniformBlockLocation, uint32 uniformBlockSize, const Vec4f& config0, const Vec4f& config1, const Vec4f& config2, const Vec4f& config3)
{
	setFourVec4PixelUniforms(configUniforms, uniformBlockLocation, uniformBlockSize, config0, config1, config2, config3);
}

void GX2DrawerResources::setVdpSpriteUniforms(const Vec4f& config0, const Vec4f& config1, const Vec4f& tintColor, const Vec4f& addedColor)
{
	setFourVec4PixelUniforms(mVdpSpriteUniforms, mVdpSpriteUniformBlockLocation, mVdpSpriteUniformBlockSize, config0, config1, tintColor, addedColor);
}

void GX2DrawerResources::setPaletteSpriteUniforms(const Vec4f& config0, const Vec4f& config1, const Vec4f& tintColor, const Vec4f& addedColor)
{
	setFourVec4PixelUniforms(mPaletteSpriteUniforms, mPaletteSpriteUniformBlockLocation, mPaletteSpriteUniformBlockSize, config0, config1, tintColor, addedColor);
}

void GX2DrawerResources::setBlurUniforms(const Vec4f& texelOffset, const Vec4f& kernel)
{
	setTwoVec4PixelUniforms(mBlurUniforms, mBlurUniformBlockLocation, mBlurUniformBlockSize, texelOffset, kernel);
}

void GX2DrawerResources::setVertexUniformTransform(const PixelUniformSlot& slot, const Vec4f& transform)
{
	if (slot.offset == UINT32_MAX)
		return;
	if (slot.block >= 0)
		return;
	const float data[4] = { transform.x, transform.y, transform.z, transform.w };
	uint32 gpuData[4];
	writeGpuFloat4(gpuData, data);
	GX2SetVertexUniformReg(slot.offset, 4, gpuData);
}
#endif
#if defined(PLATFORM_WIIU)
using namespace gx2drawer;

GX2DrawerResources::GX2DrawerResources()
{
	if (!initializeNativeDisplay())
	{
		RMX_LOG_ERROR("GX2Drawer: native display setup failed");
		return;
	}

	if (!initializeShader())
	{
		RMX_LOG_ERROR("GX2Drawer: present shader setup failed");
		showStartupFailureColor(1.0f, 0.0f, 0.0f);
		return;
	}

	if (!initializeColorShader())
	{
		RMX_LOG_ERROR("GX2Drawer: color shader setup failed");
		showStartupFailureColor(1.0f, 0.0f, 1.0f);
		return;
	}

	if (!initializeBlurShader())
	{
		RMX_LOG_WARNING("GX2Drawer: blur shader setup failed; blur command will be skipped");
		freeCompiledShaderGroup(mBlurShaderGroup);
	}

	if (!initializePlaneShader())
	{
		RMX_LOG_ERROR("GX2Drawer: plane shader setup failed");
		showStartupFailureColor(1.0f, 1.0f, 0.0f);
		return;
	}

	if (!initializeVdpSpriteShader())
	{
		RMX_LOG_ERROR("GX2Drawer: VDP sprite shader setup failed");
		showStartupFailureColor(0.0f, 1.0f, 1.0f);
		return;
	}

	if (!initializeVdpSpriteBatchShader())
	{
		RMX_LOG_WARNING("GX2Drawer: VDP sprite batch shader setup failed; batching disabled");
	}

	if (!initializePaletteSpriteShader())
	{
		RMX_LOG_ERROR("GX2Drawer: palette sprite shader setup failed");
		showStartupFailureColor(0.2f, 1.0f, 0.2f);
		return;
	}

	initializeSampler();
	initializeVertexBuffer();
	if (nullptr == mVertexBuffer)
	{
		RMX_LOG_ERROR("GX2Drawer: vertex buffer setup failed");
		showStartupFailureColor(0.0f, 0.0f, 1.0f);
		return;
	}

	mSetupSuccessful = true;
	RMX_LOG_INFO("GX2Drawer: native GX2 presenter ready");
}

GX2DrawerResources::~GX2DrawerResources()
{
	RMX_LOG_INFO("GX2Drawer: shutdown begin");
	const bool appProcUIActive = nullptr != FTX::System && FTX::System->isWiiUProcUIInitialized();
	const bool appProcUIExiting = nullptr != FTX::System && FTX::System->isWiiUProcUIExitRequested();
	const bool appOwnsForeground = !appProcUIActive || !ProcUIIsRunning() || ProcUIInForeground();
	if (appProcUIExiting)
	{
		RMX_LOG_INFO("GX2Drawer: leaving GX2 resources for ProcUI process teardown");
		gSkipGX2TextureDestroy = true;
		return;
	}
	if constexpr (SKIP_GX2_TEARDOWN_ON_EXIT)
	{
		RMX_LOG_INFO("GX2Drawer: leaving GX2 resources for process teardown");
		gSkipGX2TextureDestroy = true;
		return;
	}
	const bool previousTeardownCanWaitForGpu = gGX2TeardownCanWaitForGpu;
	gGX2TeardownCanWaitForGpu = appOwnsForeground;
	if (!appOwnsForeground)
	{
		RMX_LOG_INFO("GX2Drawer: app no longer owns foreground; using background-safe GX2 teardown");
	}
	if (mFrameActive && appOwnsForeground)
	{
		RMX_LOG_INFO("GX2Drawer: finishing active frame during shutdown");
		GX2DrawDone();
		finishFrame();
	}
	else if (mFrameActive)
	{
		RMX_LOG_INFO("GX2Drawer: dropping active frame state during background teardown");
		finishFrame();
	}
	if (mCommandBuffer && appOwnsForeground && !appProcUIActive)
	{
		RMX_LOG_INFO("GX2Drawer: disabling scanout during shutdown");
		GX2SetTVEnable(FALSE);
		GX2SetDRCEnable(FALSE);
		GX2Flush();
		GX2DrawDone();
	}
	destroyCpuColorBuffer();
	destroyDepthBuffers();
	destroyScanoutColorBuffer(mNativeResolveColorBuffer, mNativeResolveColorBufferSize);
	memset(&mNativeColorTextureView, 0, sizeof(mNativeColorTextureView));
	destroyScanoutColorBuffer(mTvScanoutColorBuffer, mTvScanoutColorBufferSize);
	destroyScanoutColorBuffer(mDrcScanoutColorBuffer, mDrcScanoutColorBufferSize);
	destroyTexture();
	for (auto& pair : mTextTextures)
	{
		destroyCachedTextTexture(pair.second);
	}
	mTextTextures.clear();
	for (auto& pair : mGlyphTextures)
	{
		destroyCachedGlyphTexture(pair.second);
	}
	mGlyphTextures.clear();
	for (ScratchTextureSlot& slot : mScratchTextures)
	{
		destroyTextureStorage(slot.mTexture, true);
		slot.mSize.clear();
		slot.mUsedThisFrame = false;
	}
	if (nullptr != mDynamicVertexBuffer)
	{
		gx2Free(mDynamicVertexBuffer);
		mDynamicVertexBuffer = nullptr;
		mDynamicVertexCapacity = 0;
	}
	if (nullptr != mDynamicUniformBuffer)
	{
		gx2Free(mDynamicUniformBuffer);
		mDynamicUniformBuffer = nullptr;
		mDynamicUniformCapacity = 0;
	}
	if (nullptr != mVertexBuffer)
	{
		gx2Free(mVertexBuffer);
		mVertexBuffer = nullptr;
	}
	if (mShaderReady)
	{
		freeCompiledShaderGroup(mShaderGroup);
		mShaderReady = false;
	}
	if (mColorShaderReady)
	{
		freeCompiledShaderGroup(mColorShaderGroup);
		mColorShaderReady = false;
	}
	if (mBlurShaderReady)
	{
		freeCompiledShaderGroup(mBlurShaderGroup);
		mBlurShaderReady = false;
	}
	if (mPlaneShaderReady)
	{
		freeCompiledShaderGroup(mPlaneShaderGroup);
		mPlaneShaderReady = false;
	}
	if (mPlaneSimpleShaderReady)
	{
		freeCompiledShaderGroup(mPlaneSimpleShaderGroup);
		mPlaneSimpleShaderReady = false;
	}
	if (mPlaneHScrollShaderReady)
	{
		freeCompiledShaderGroup(mPlaneHScrollShaderGroup);
		mPlaneHScrollShaderReady = false;
	}
	if (mVdpSpriteShaderReady)
	{
		freeCompiledShaderGroup(mVdpSpriteShaderGroup);
		mVdpSpriteShaderReady = false;
	}
	if (mVdpSpriteBatchShaderReady)
	{
		freeCompiledShaderGroup(mVdpSpriteBatchShaderGroup);
		mVdpSpriteBatchShaderReady = false;
	}
	if (mPaletteSpriteShaderReady)
	{
		freeCompiledShaderGroup(mPaletteSpriteShaderGroup);
		mPaletteSpriteShaderReady = false;
	}
	if (nullptr != mPixelUniformBlock)
	{
		gx2Free(mPixelUniformBlock);
		mPixelUniformBlock = nullptr;
		mPixelUniformBlockSize = 0;
	}
	if (mOwnsGfx)
	{
		RMX_LOG_INFO("GX2Drawer: WHBGfxShutdown begin");
		WHBGfxShutdown();
		RMX_LOG_INFO("GX2Drawer: WHBGfxShutdown complete");
		mOwnsGfx = false;
	}
	if (mNativeContext)
	{
		gx2Free(mNativeContext);
		mNativeContext = nullptr;
	}
	if (mTvScanBuffer)
	{
		gx2Free(mTvScanBuffer);
		mTvScanBuffer = nullptr;
		mTvScanBufferSize = 0;
	}
	if (mDrcScanBuffer)
	{
		gx2Free(mDrcScanBuffer);
		mDrcScanBuffer = nullptr;
		mDrcScanBufferSize = 0;
	}
	if (mCommandBuffer)
	{
		RMX_LOG_INFO("GX2Drawer: GX2Shutdown begin");
		GX2Shutdown();
		RMX_LOG_INFO("GX2Drawer: GX2Shutdown complete");
		gx2Free(mCommandBuffer);
		mCommandBuffer = nullptr;
	}
	if (gCafeCompiler.ready)
	{
		RMX_LOG_INFO("GX2Drawer: leaving CafeGLSL compiler module for process teardown");
		gCafeCompiler = CafeCompiler();
	}
	gGX2TeardownCanWaitForGpu = previousTeardownCanWaitForGpu;
	RMX_LOG_INFO("GX2Drawer: shutdown complete");
}

bool GX2DrawerResources::initializeNativeDisplay()
{
	if (!ProcUIIsRunning())
	{
		RMX_LOG_WARNING("GX2Drawer: ProcUI was not initialized before GX2 setup");
	}

	if constexpr (USE_WHB_PRESENT)
	{
		if (!WHBGfxInit())
			return false;
		mOwnsGfx = true;

		GX2ColorBuffer* tvColorBuffer = WHBGfxGetTVColourBuffer();
		if (nullptr != tvColorBuffer && tvColorBuffer->surface.width > 0 && tvColorBuffer->surface.height > 0)
			mNativeDrawableSize = Vec2i((int)tvColorBuffer->surface.width, (int)tvColorBuffer->surface.height);
		else
			mNativeDrawableSize = Vec2i((int)FALLBACK_TV_WIDTH, (int)FALLBACK_TV_HEIGHT);

		RMX_LOG_INFO("GX2Drawer: initialized WHB GX2 display tv=" << mNativeDrawableSize.x << "x" << mNativeDrawableSize.y);
		return true;
	}

	mCommandBuffer = gx2Alloc(NATIVE_GX2_COMMAND_BUFFER_SIZE, GX2_COMMAND_BUFFER_ALIGNMENT);
	if (nullptr == mCommandBuffer)
		return false;

	uint32 initAttributes[] =
	{
		GX2_INIT_CMD_BUF_BASE, (uint32)(uintptr_t)mCommandBuffer,
		GX2_INIT_CMD_BUF_POOL_SIZE, NATIVE_GX2_COMMAND_BUFFER_SIZE,
		GX2_INIT_ARGC, 0,
		GX2_INIT_ARGV, 0,
		GX2_INIT_END
	};
	GX2Init(initAttributes);

	const NativeTVConfig tvConfig = queryNativeTVConfig();
	uint32 tvScanBufferSize = 0;
	uint32 tvUnknown = 0;
	GX2CalcTVSize(tvConfig.renderMode, GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8, GX2_BUFFERING_MODE_DOUBLE, &tvScanBufferSize, &tvUnknown);
	mTvScanBuffer = gx2Alloc(tvScanBufferSize, GX2_SCAN_BUFFER_ALIGNMENT);
	if (nullptr == mTvScanBuffer)
		return false;
	GX2Invalidate(GX2_INVALIDATE_MODE_CPU, mTvScanBuffer, tvScanBufferSize);
	GX2SetTVBuffer(mTvScanBuffer, tvScanBufferSize, tvConfig.renderMode, GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8, GX2_BUFFERING_MODE_DOUBLE);
	mTvScanBufferSize = tvScanBufferSize;
	mTvRenderMode = tvConfig.renderMode;
	mTvScanoutSize = Vec2i((int)tvConfig.width, (int)tvConfig.height);
	GX2SetTVScale(tvConfig.width, tvConfig.height);
	GX2SetTVEnable(TRUE);
	mNativeDrawableSize = mTvScanoutSize;

	uint32 drcScanBufferSize = 0;
	uint32 drcUnknown = 0;
	GX2CalcDRCSize(GX2_DRC_RENDER_MODE_SINGLE, GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8, GX2_BUFFERING_MODE_DOUBLE, &drcScanBufferSize, &drcUnknown);
	mDrcScanBuffer = gx2Alloc(drcScanBufferSize, GX2_SCAN_BUFFER_ALIGNMENT);
	if (nullptr != mDrcScanBuffer)
	{
		GX2Invalidate(GX2_INVALIDATE_MODE_CPU, mDrcScanBuffer, drcScanBufferSize);
		GX2SetDRCBuffer(mDrcScanBuffer, drcScanBufferSize, GX2_DRC_RENDER_MODE_SINGLE, GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8, GX2_BUFFERING_MODE_DOUBLE);
		mDrcScanBufferSize = drcScanBufferSize;
		GX2SetDRCScale(DRC_SCANOUT_WIDTH, DRC_SCANOUT_HEIGHT);
		GX2SetDRCEnable(TRUE);
		mDrcScanoutSize = Vec2i((int)DRC_SCANOUT_WIDTH, (int)DRC_SCANOUT_HEIGHT);
	}

	mNativeContext = static_cast<GX2ContextState*>(gx2Alloc(sizeof(GX2ContextState), GX2_CONTEXT_STATE_ALIGNMENT));
	if (nullptr == mNativeContext)
		return false;
	GX2SetupContextStateEx(mNativeContext, FALSE);
	GX2SetContextState(mNativeContext);
	GX2SetSwapInterval(0);
	RMX_LOG_INFO("GX2Drawer: swap interval set to 0");
	GX2SetViewport(0.0f, 0.0f, (float)mNativeDrawableSize.x, (float)mNativeDrawableSize.y, 0.0f, 1.0f);
	GX2SetScissor(0, 0, (uint32)mNativeDrawableSize.x, (uint32)mNativeDrawableSize.y);

	RMX_LOG_INFO("GX2Drawer: initialized owned GX2 display native=" << mNativeDrawableSize.x << "x" << mNativeDrawableSize.y
		<< " tv=" << mTvScanoutSize.x << "x" << mTvScanoutSize.y
		<< " drc=" << mDrcScanoutSize.x << "x" << mDrcScanoutSize.y
		<< " tvScanBytes=" << tvScanBufferSize
		<< " drcScanBytes=" << drcScanBufferSize);
	return true;
}

void GX2DrawerResources::restoreNativeDisplayState(const char* reason)
{
	if constexpr (USE_WHB_PRESENT)
		return;
	if (nullptr == mCommandBuffer)
		return;

	if (mFrameActive)
		finishFrame();
	mCurrentColorBuffer = nullptr;
	mDepthActiveForTarget = false;
	mWindowTargetBound = false;
	mWindowTargetCleared = false;
	mInvalidScissorRegion = false;
	mScissorStack.clear();

	static uint32 sRestoreLogCount = 0;
	if (sRestoreLogCount < 12)
	{
		RMX_LOG_INFO("GX2Drawer: restoring native display state (" << reason << ") tvScanBytes=" << mTvScanBufferSize
			<< " drcScanBytes=" << mDrcScanBufferSize);
		++sRestoreLogCount;
	}
	if (nullptr != mNativeContext)
		GX2SetContextState(mNativeContext);
	if (nullptr != mTvScanBuffer && mTvScanBufferSize != 0)
	{
		GX2SetTVBuffer(mTvScanBuffer, mTvScanBufferSize, mTvRenderMode, GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8, GX2_BUFFERING_MODE_DOUBLE);
		GX2SetTVScale((uint32)std::max(1, mTvScanoutSize.x), (uint32)std::max(1, mTvScanoutSize.y));
		GX2SetTVEnable(TRUE);
	}
	if (nullptr != mDrcScanBuffer && mDrcScanBufferSize != 0)
	{
		GX2SetDRCBuffer(mDrcScanBuffer, mDrcScanBufferSize, GX2_DRC_RENDER_MODE_SINGLE, GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8, GX2_BUFFERING_MODE_DOUBLE);
		GX2SetDRCScale(DRC_SCANOUT_WIDTH, DRC_SCANOUT_HEIGHT);
		GX2SetDRCEnable(TRUE);
	}
	GX2SetSwapInterval(0);
	GX2Flush();
	mProcUIForegroundReleased = false;
}

void GX2DrawerResources::syncProcUIForegroundState()
{
	if (nullptr == FTX::System)
		return;
	const uint32 foregroundGeneration = FTX::System->getWiiUProcUIForegroundGeneration();
	if (!mProcUIForegroundReleased && foregroundGeneration == mObservedProcUIForegroundGeneration)
		return;

	mObservedProcUIForegroundGeneration = foregroundGeneration;
	restoreNativeDisplayState("ProcUI foreground reacquire");
}

void GX2DrawerResources::showStartupFailureColor(float r, float g, float b)
{
	if (nullptr == mNativeContext)
		return;

	const Vec2i targetSize = (mNativeDrawableSize.x > 0 && mNativeDrawableSize.y > 0) ? mNativeDrawableSize : Vec2i((int)FALLBACK_TV_WIDTH, (int)FALLBACK_TV_HEIGHT);
	if (!ensureCpuColorBuffer(targetSize))
		return;

	GX2SetContextState(mNativeContext);
	GX2SetColorBuffer(&mCpuColorBuffer, GX2_RENDER_TARGET_0);
	GX2ClearColor(&mCpuColorBuffer, r, g, b, 1.0f);
	invalidateSurfaceAfterColorWrite(mCpuColorBuffer.surface);
	GX2SetTVScale(mCpuColorBuffer.surface.width, mCpuColorBuffer.surface.height);
	GX2Flush();
	GX2DrawDone();
	GX2CopyColorBufferToScanBuffer(&mCpuColorBuffer, GX2_SCAN_TARGET_TV);
	if (nullptr != mDrcScanBuffer)
	{
		GX2SetDRCScale(mCpuColorBuffer.surface.width, mCpuColorBuffer.surface.height);
		GX2CopyColorBufferToScanBuffer(&mCpuColorBuffer, GX2_SCAN_TARGET_DRC);
	}
	GX2Flush();
	GX2SwapScanBuffers();
	GX2SetTVEnable(TRUE);
	GX2SetDRCEnable(nullptr != mDrcScanBuffer);
	RMX_LOG_INFO("GX2Drawer: startup failure color shown r=" << r << " g=" << g << " b=" << b);
}

void GX2DrawerResources::destroyCpuColorBuffer()
{
	if (nullptr != mCpuColorBuffer.surface.image)
	{
		waitForGpuBeforeTeardown();
		if (mCpuColorBuffer.surface.resourceFlags != 0)
			GX2RDestroySurfaceEx(&mCpuColorBuffer.surface, mCpuColorBuffer.surface.resourceFlags);
		else
			gx2Free(mCpuColorBuffer.surface.image);
		memset(&mCpuColorBuffer, 0, sizeof(mCpuColorBuffer));
		mCpuColorBufferSize.clear();
	}
	memset(&mNativeColorTextureView, 0, sizeof(mNativeColorTextureView));
}

void GX2DrawerResources::destroyDepthBuffer(DepthBufferSlot& slot)
{
	if (nullptr != slot.mBuffer.surface.image)
	{
		waitForGpuBeforeTeardown();
		gx2Free(slot.mBuffer.surface.image);
		memset(&slot.mBuffer, 0, sizeof(slot.mBuffer));
		slot.mSize.clear();
		slot.mLastUsedFrame = 0;
	}
}

void GX2DrawerResources::destroyDepthBuffers()
{
	for (DepthBufferSlot& slot : mDepthBuffers)
	{
		destroyDepthBuffer(slot);
	}
	mCurrentDepthBuffer = nullptr;
}

GX2DepthBuffer* GX2DrawerResources::ensureDepthBuffer(const Vec2i& size)
{
	for (DepthBufferSlot& slot : mDepthBuffers)
	{
		if (slot.mSize == size && nullptr != slot.mBuffer.surface.image)
		{
			slot.mLastUsedFrame = mPresentCount;
			return &slot.mBuffer;
		}
	}

	DepthBufferSlot* selected = nullptr;
	for (DepthBufferSlot& slot : mDepthBuffers)
	{
		if (nullptr == slot.mBuffer.surface.image)
		{
			selected = &slot;
			break;
		}
		if (nullptr == selected || slot.mLastUsedFrame < selected->mLastUsedFrame)
		{
			selected = &slot;
		}
	}
	if (nullptr == selected)
		return nullptr;

	destroyDepthBuffer(*selected);
	if (!initializeDepthBuffer(selected->mBuffer, size))
	{
		RMX_LOG_ERROR("GX2Drawer: depth buffer allocation failed for " << size.x << "x" << size.y);
		return nullptr;
	}

	selected->mSize = size;
	selected->mLastUsedFrame = mPresentCount;
	if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
	{
		RMX_LOG_INFO("GX2Drawer: depth buffer " << size.x << " x " << size.y
			<< " pitch=" << selected->mBuffer.surface.pitch
			<< " bytes=" << selected->mBuffer.surface.imageSize);
	}
	return &selected->mBuffer;
}

bool GX2DrawerResources::bindDepthBufferForCurrentTarget()
{
	if constexpr (!USE_GX2_DEPTH_BUFFER)
		return false;
	if (nullptr == mCurrentColorBuffer)
		return false;
	const Vec2i size((int)mCurrentColorBuffer->surface.width, (int)mCurrentColorBuffer->surface.height);
	GX2DepthBuffer* depthBuffer = ensureDepthBuffer(size);
	if (nullptr == depthBuffer)
		return false;
	mCurrentDepthBuffer = depthBuffer;
	GX2SetDepthBuffer(depthBuffer);
	return true;
}

void GX2DrawerResources::clearCurrentDepthBuffer()
{
	if constexpr (!USE_GX2_DEPTH_BUFFER)
		return;
	if (!bindDepthBufferForCurrentTarget())
		return;
	mDepthActiveForTarget = drawDepthClearRect();
}

bool GX2DrawerResources::ensureCpuColorBuffer(const Vec2i& size)
{
	if (mCpuColorBufferSize == size && nullptr != mCpuColorBuffer.surface.image)
		return true;

	destroyCpuColorBuffer();

	memset(&mCpuColorBuffer, 0, sizeof(mCpuColorBuffer));
	mCpuColorBuffer.surface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
	mCpuColorBuffer.surface.width = (uint32)size.x;
	mCpuColorBuffer.surface.height = (uint32)size.y;
	mCpuColorBuffer.surface.depth = 1;
	mCpuColorBuffer.surface.mipLevels = 1;
	mCpuColorBuffer.surface.format = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
	mCpuColorBuffer.surface.aa = GX2_AA_MODE1X;
	mCpuColorBuffer.surface.use = GX2_SURFACE_USE_TEXTURE_COLOR_BUFFER_TV;
	mCpuColorBuffer.surface.tileMode = GX2_TILE_MODE_DEFAULT;
	mCpuColorBuffer.surface.swizzle = 0;
	const GX2RResourceFlags flags = (GX2RResourceFlags)(
		GX2R_RESOURCE_BIND_COLOR_BUFFER |
		GX2R_RESOURCE_USAGE_CPU_WRITE |
		GX2R_RESOURCE_USAGE_GPU_READ |
		GX2R_RESOURCE_USAGE_GPU_WRITE |
		GX2R_RESOURCE_USAGE_FORCE_MEM2);
	if (!GX2RCreateSurface(&mCpuColorBuffer.surface, flags))
		return false;

	mCpuColorBuffer.viewMip = 0;
	mCpuColorBuffer.viewFirstSlice = 0;
	mCpuColorBuffer.viewNumSlices = 1;
	mCpuColorBuffer.aaBuffer = nullptr;
	mCpuColorBuffer.aaSize = 0;
	GX2InitColorBufferRegs(&mCpuColorBuffer);

	mCpuColorBufferSize = size;
	if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
	{
		RMX_LOG_INFO("GX2Drawer: GPU-present color buffer " << size.x << " x " << size.y
			<< " pitch=" << mCpuColorBuffer.surface.pitch
			<< " bytes=" << mCpuColorBuffer.surface.imageSize);
	}
	return true;
}

void GX2DrawerResources::destroyScanoutColorBuffer(GX2ColorBuffer& colorBuffer, Vec2i& colorBufferSize)
{
	if (nullptr != colorBuffer.surface.image)
	{
		waitForGpuBeforeTeardown();
		gx2Free(colorBuffer.surface.image);
		memset(&colorBuffer, 0, sizeof(colorBuffer));
		colorBufferSize.clear();
	}
}

bool GX2DrawerResources::ensureScanoutColorBuffer(GX2ColorBuffer& colorBuffer, Vec2i& colorBufferSize, const Vec2i& size, const char* label)
{
	if (colorBufferSize == size && nullptr != colorBuffer.surface.image)
		return true;

	destroyScanoutColorBuffer(colorBuffer, colorBufferSize);
	if (!initializeColorBuffer(colorBuffer, size, GX2_SURFACE_USE_TEXTURE_COLOR_BUFFER_TV))
	{
		RMX_LOG_ERROR("GX2Drawer: " << label << " scanout color buffer allocation failed for " << size.x << "x" << size.y);
		return false;
	}

	colorBufferSize = size;
	if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
	{
		RMX_LOG_INFO("GX2Drawer: " << label << " scanout color buffer " << size.x << " x " << size.y
			<< " pitch=" << colorBuffer.surface.pitch
			<< " bytes=" << colorBuffer.surface.imageSize);
	}
	return true;
}

bool GX2DrawerResources::ensureNativeResolveColorBuffer(const Vec2i& size)
{
	if (mNativeResolveColorBufferSize == size && nullptr != mNativeResolveColorBuffer.surface.image)
		return true;

	destroyScanoutColorBuffer(mNativeResolveColorBuffer, mNativeResolveColorBufferSize);
	memset(&mNativeColorTextureView, 0, sizeof(mNativeColorTextureView));
	const GX2SurfaceUse useFlags = (GX2SurfaceUse)(GX2_SURFACE_USE_TEXTURE | GX2_SURFACE_USE_COLOR_BUFFER);
	if (!initializeColorBuffer(mNativeResolveColorBuffer, size, useFlags))
	{
		RMX_LOG_ERROR("GX2Drawer: native resolve color buffer allocation failed for " << size.x << "x" << size.y);
		return false;
	}

	mNativeResolveColorBufferSize = size;
	if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
	{
		RMX_LOG_INFO("GX2Drawer: native resolve color buffer " << size.x << " x " << size.y
			<< " pitch=" << mNativeResolveColorBuffer.surface.pitch
			<< " bytes=" << mNativeResolveColorBuffer.surface.imageSize);
	}
	return true;
}

bool GX2DrawerResources::beginFrame()
{
	if (!mSetupSuccessful)
		return false;
	if (mFrameActive)
		return true;

	syncProcUIForegroundState();
	mFrameActive = true;
	mCurrentBlendMode = BlendMode::OPAQUE;
	mCurrentSamplingMode = SamplingMode::POINT;
	mCurrentWrapMode = TextureWrapMode::CLAMP;
	mScissorStack.clear();
	mInvalidScissorRegion = false;
	mWindowTargetBound = false;
	mWindowTargetCleared = false;
	mCurrentColorBuffer = nullptr;
	mDepthActiveForTarget = false;
	mScratchTextureCursor = 0;
	for (ScratchTextureSlot& slot : mScratchTextures)
	{
		slot.mUsedThisFrame = false;
	}
	return true;
}

void GX2DrawerResources::finishFrame()
{
	cleanupTextTextureCache();
	mFrameActive = false;
	mCurrentColorBuffer = nullptr;
	mScissorStack.clear();
	mInvalidScissorRegion = false;
	mWindowTargetBound = false;
	mWindowTargetCleared = false;
	mDepthActiveForTarget = false;
	mScratchTextureCursor = 0;
	for (ScratchTextureSlot& slot : mScratchTextures)
	{
		slot.mUsedThisFrame = false;
	}
}

void GX2DrawerResources::cancelFrameForProcUI()
{
	if (!mFrameActive)
		return;

	GX2DrawDone();
	finishFrame();
}

void GX2DrawerResources::releaseForegroundForProcUI()
{
	if (!mSetupSuccessful || nullptr == mCommandBuffer)
		return;

	static uint32 sReleaseLogCount = 0;
	if (sReleaseLogCount < 8)
	{
		RMX_LOG_INFO("GX2Drawer: releasing GX2 foreground resources for ProcUI");
		++sReleaseLogCount;
	}

	if (mFrameActive)
	{
		cancelFrameForProcUI();
	}
	else
	{
		GX2DrawDone();
	}

	if (nullptr != mNativeContext)
		GX2SetContextState(mNativeContext);
	GX2Flush();
	GX2DrawDone();
	mProcUIForegroundReleased = true;
}
#endif
#if defined(PLATFORM_WIIU)
using namespace gx2drawer;

bool GX2DrawerResources::initializeShader()
{
	if (!compileShaderPair(mShaderGroup, "present", PRESENT_VS, PRESENT_PS))
		return false;
	if (!addAttrib(mShaderGroup, "aPosition", 0, offsetof(PresentVertex, x), GX2_ATTRIB_FORMAT_FLOAT_32_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize position", freeCompiledShaderGroup(mShaderGroup); return false);
	}
	if (!addAttrib(mShaderGroup, "aDepth", 0, offsetof(PresentVertex, z), GX2_ATTRIB_FORMAT_FLOAT_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize depth", freeCompiledShaderGroup(mShaderGroup); return false);
	}
	if (!addAttrib(mShaderGroup, "aTexCoord", 0, offsetof(PresentVertex, u), GX2_ATTRIB_FORMAT_FLOAT_32_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize texcoord", freeCompiledShaderGroup(mShaderGroup); return false);
	}
	if (!makeFetchShader(mShaderGroup))
	{
		RMX_ERROR("GX2Drawer: failed to initialize fetch shader", freeCompiledShaderGroup(mShaderGroup); return false);
	}
	mSamplerLocation = getSamplerLocation(mShaderGroup);
	mTintUniform = getPixelUniformSlot(mShaderGroup, "uTintColor");
	mAddedUniform = getPixelUniformSlot(mShaderGroup, "uAddedColor");
	if (mTintUniform.offset == UINT32_MAX || mAddedUniform.offset == UINT32_MAX)
	{
		uint32 blockIndex = 0;
		if (getPixelUniformBlockIndex(mShaderGroup, "PixelUniforms", blockIndex))
		{
			mTintUniform.offset = 0;
			mTintUniform.block = (int32)blockIndex;
			mAddedUniform.offset = 16;
			mAddedUniform.block = (int32)blockIndex;
		}
	}
	initializePixelUniformBlock();
	if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
	{
		RMX_LOG_INFO("GX2Drawer: texture shader samplers="
			<< (nullptr != mShaderGroup.pixelShader ? (uint32)mShaderGroup.pixelShader->samplerVarCount : 0)
			<< " samplerLocation=" << mSamplerLocation
			<< " tintOffset=" << mTintUniform.offset
			<< " tintBlock=" << mTintUniform.block
			<< " addedOffset=" << mAddedUniform.offset
			<< " addedBlock=" << mAddedUniform.block);
		if (nullptr != mShaderGroup.pixelShader)
		{
			for (uint32 i = 0; i < mShaderGroup.pixelShader->uniformBlockCount; ++i)
			{
				const GX2UniformBlock& block = mShaderGroup.pixelShader->uniformBlocks[i];
				RMX_LOG_INFO("GX2Drawer: pixel uniform block[" << i << "] name="
					<< (nullptr != block.name ? block.name : "(null)")
					<< " location=" << block.offset
					<< " size=" << block.size);
			}
			for (uint32 i = 0; i < mShaderGroup.pixelShader->uniformVarCount; ++i)
			{
				const GX2UniformVar& uniform = mShaderGroup.pixelShader->uniformVars[i];
				RMX_LOG_INFO("GX2Drawer: pixel uniform[" << i << "] name="
					<< (nullptr != uniform.name ? uniform.name : "(null)")
					<< " offset=" << uniform.offset
					<< " block=" << uniform.block);
			}
			for (uint32 i = 0; i < mShaderGroup.pixelShader->samplerVarCount; ++i)
			{
				const GX2SamplerVar& sampler = mShaderGroup.pixelShader->samplerVars[i];
				RMX_LOG_INFO("GX2Drawer: sampler[" << i << "] name="
					<< (nullptr != sampler.name ? sampler.name : "(null)")
					<< " location=" << sampler.location);
			}
		}
	}
	mShaderReady = true;
	return true;
}

bool GX2DrawerResources::initializeColorShader()
{
	if (!compileShaderPair(mColorShaderGroup, "color", COLOR_VS, COLOR_PS))
		return false;
	if (!addAttrib(mColorShaderGroup, "aPosition", 0, offsetof(ColorVertex, x), GX2_ATTRIB_FORMAT_FLOAT_32_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize color position", freeCompiledShaderGroup(mColorShaderGroup); return false);
	}
	if (!addAttrib(mColorShaderGroup, "aDepth", 0, offsetof(ColorVertex, z), GX2_ATTRIB_FORMAT_FLOAT_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize color depth", freeCompiledShaderGroup(mColorShaderGroup); return false);
	}
	if (!addAttrib(mColorShaderGroup, "aColor", 0, offsetof(ColorVertex, r), GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize color attribute", freeCompiledShaderGroup(mColorShaderGroup); return false);
	}
	if (!makeFetchShader(mColorShaderGroup))
	{
		RMX_ERROR("GX2Drawer: failed to initialize color fetch shader", freeCompiledShaderGroup(mColorShaderGroup); return false);
	}
	mColorShaderReady = true;
	return true;
}

bool GX2DrawerResources::initializeBlurShader()
{
	if (!compileShaderPair(mBlurShaderGroup, "blur", PRESENT_VS, BLUR_PS))
		return false;
	if (!addAttrib(mBlurShaderGroup, "aPosition", 0, offsetof(PresentVertex, x), GX2_ATTRIB_FORMAT_FLOAT_32_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize blur position", freeCompiledShaderGroup(mBlurShaderGroup); return false);
	}
	if (!addAttrib(mBlurShaderGroup, "aDepth", 0, offsetof(PresentVertex, z), GX2_ATTRIB_FORMAT_FLOAT_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize blur depth", freeCompiledShaderGroup(mBlurShaderGroup); return false);
	}
	if (!addAttrib(mBlurShaderGroup, "aTexCoord", 0, offsetof(PresentVertex, u), GX2_ATTRIB_FORMAT_FLOAT_32_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize blur texcoord", freeCompiledShaderGroup(mBlurShaderGroup); return false);
	}
	if (!makeFetchShader(mBlurShaderGroup))
	{
		RMX_ERROR("GX2Drawer: failed to initialize blur fetch shader", freeCompiledShaderGroup(mBlurShaderGroup); return false);
	}

	mBlurSamplerLocation = getSamplerLocation(mBlurShaderGroup, "uTexture");
	if (mBlurSamplerLocation == UINT32_MAX && nullptr != mBlurShaderGroup.pixelShader && mBlurShaderGroup.pixelShader->samplerVarCount >= 1)
	{
		mBlurSamplerLocation = mBlurShaderGroup.pixelShader->samplerVars[0].location;
		if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
			RMX_LOG_INFO("GX2Drawer: blur sampler name unavailable; using declaration-order location");
	}

	mBlurUniforms[0] = getPixelUniformSlot(mBlurShaderGroup, "uTexelOffset");
	mBlurUniforms[1] = getPixelUniformSlot(mBlurShaderGroup, "uKernel");
	mBlurUniformBlockLocation = UINT32_MAX;
	mBlurUniformBlockSize = 0;
	uint32 blurUniformBlockIndex = 0;
	if (getPixelUniformBlockIndex(mBlurShaderGroup, "BlurUniforms", blurUniformBlockIndex)
		&& nullptr != mBlurShaderGroup.pixelShader
		&& blurUniformBlockIndex < mBlurShaderGroup.pixelShader->uniformBlockCount)
	{
		const GX2UniformBlock& block = mBlurShaderGroup.pixelShader->uniformBlocks[blurUniformBlockIndex];
		mBlurUniformBlockLocation = block.offset;
		mBlurUniformBlockSize = std::max<uint32>(block.size, 32);
		mBlurUniforms[0].offset = 0;
		mBlurUniforms[0].block = (int32)blurUniformBlockIndex;
		mBlurUniforms[1].offset = 16;
		mBlurUniforms[1].block = (int32)blurUniformBlockIndex;
	}
	if ((mBlurUniforms[0].offset == UINT32_MAX || mBlurUniforms[1].offset == UINT32_MAX)
		&& nullptr != mBlurShaderGroup.pixelShader && mBlurShaderGroup.pixelShader->uniformVarCount >= 2)
	{
		for (uint32 index = 0; index < 2; ++index)
		{
			const GX2UniformVar& uniform = mBlurShaderGroup.pixelShader->uniformVars[index];
			mBlurUniforms[index].offset = uniform.offset;
			mBlurUniforms[index].block = uniform.block;
		}
		if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
			RMX_LOG_INFO("GX2Drawer: blur uniform names unavailable; using declaration-order locations");
	}

	mBlurShaderReady = (mBlurSamplerLocation != UINT32_MAX
		&& mBlurUniforms[0].offset != UINT32_MAX
		&& mBlurUniforms[1].offset != UINT32_MAX);
	if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
	{
		RMX_LOG_INFO("GX2Drawer: blur shader ready=" << (mBlurShaderReady ? 1 : 0)
			<< " sampler=" << mBlurSamplerLocation
			<< " texelOffset=" << mBlurUniforms[0].offset
			<< " texelBlock=" << mBlurUniforms[0].block
			<< " kernel=" << mBlurUniforms[1].offset
			<< " kernelBlock=" << mBlurUniforms[1].block
			<< " uniformBlockLocation=" << mBlurUniformBlockLocation
			<< " uniformBlockSize=" << mBlurUniformBlockSize);
	}
	return mBlurShaderReady;
}

bool GX2DrawerResources::initializePlaneShaderProgram(
	WHBGfxShaderGroup& shaderGroup,
	std::array<uint32, 5>& samplerLocations,
	PixelUniformSlot (&configUniforms)[4],
	uint32& uniformBlockLocation,
	uint32& uniformBlockSize,
	const char* name,
	const char* pixelShader,
	const char* pixelDefines)
{
	if (nullptr != pixelDefines && pixelDefines[0] != '\0')
	{
		if (!compilePixelShaderVariant(shaderGroup, name, PLANE_VS, pixelShader, pixelDefines))
			return false;
	}
	else if (!compileShaderPair(shaderGroup, name, PLANE_VS, pixelShader))
	{
		return false;
	}

	if (!addAttrib(shaderGroup, "aPosition", 0, offsetof(PlaneVertex, x), GX2_ATTRIB_FORMAT_FLOAT_32_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize " << name << " position", freeCompiledShaderGroup(shaderGroup); return false);
	}
	if (!addAttrib(shaderGroup, "aDepth", 0, offsetof(PlaneVertex, z), GX2_ATTRIB_FORMAT_FLOAT_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize " << name << " depth", freeCompiledShaderGroup(shaderGroup); return false);
	}
	if (!addAttrib(shaderGroup, "aLocalOffset", 0, offsetof(PlaneVertex, localX), GX2_ATTRIB_FORMAT_FLOAT_32_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize " << name << " local offset", freeCompiledShaderGroup(shaderGroup); return false);
	}
	if (!makeFetchShader(shaderGroup))
	{
		RMX_ERROR("GX2Drawer: failed to initialize " << name << " fetch shader", freeCompiledShaderGroup(shaderGroup); return false);
	}

	samplerLocations.fill(UINT32_MAX);
	samplerLocations[0] = getSamplerLocation(shaderGroup, "uPlaneDataTexture");
	if (samplerLocations[0] == UINT32_MAX && nullptr != shaderGroup.pixelShader && shaderGroup.pixelShader->samplerVarCount >= 1)
	{
		samplerLocations[0] = shaderGroup.pixelShader->samplerVars[0].location;
		if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
			RMX_LOG_INFO("GX2Drawer: " << name << " sampler name unavailable; using declaration-order location");
	}
	if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
		RMX_LOG_INFO("GX2Drawer: " << name << " sampler location data=" << samplerLocations[0]);
	configUniforms[0] = getPixelUniformSlot(shaderGroup, "uConfig0");
	configUniforms[1] = getPixelUniformSlot(shaderGroup, "uConfig1");
	configUniforms[2] = getPixelUniformSlot(shaderGroup, "uConfig2");
	configUniforms[3] = getPixelUniformSlot(shaderGroup, "uConfig3");
	uniformBlockLocation = UINT32_MAX;
	uniformBlockSize = 0;
	uint32 planeUniformBlockIndex = 0;
	if (getPixelUniformBlockIndex(shaderGroup, "PlaneUniforms", planeUniformBlockIndex)
		&& nullptr != shaderGroup.pixelShader
		&& planeUniformBlockIndex < shaderGroup.pixelShader->uniformBlockCount)
	{
		const GX2UniformBlock& block = shaderGroup.pixelShader->uniformBlocks[planeUniformBlockIndex];
		uniformBlockLocation = block.offset;
		uniformBlockSize = std::max<uint32>(block.size, 64);
		configUniforms[0].offset = 0;
		configUniforms[0].block = (int32)planeUniformBlockIndex;
		configUniforms[1].offset = 16;
		configUniforms[1].block = (int32)planeUniformBlockIndex;
		configUniforms[2].offset = 32;
		configUniforms[2].block = (int32)planeUniformBlockIndex;
		configUniforms[3].offset = 48;
		configUniforms[3].block = (int32)planeUniformBlockIndex;
	}
	bool missingNamedUniform = false;
	for (const PixelUniformSlot& uniform : configUniforms)
	{
		missingNamedUniform = missingNamedUniform || uniform.offset == UINT32_MAX;
	}
	if (missingNamedUniform && nullptr != shaderGroup.pixelShader && shaderGroup.pixelShader->uniformVarCount >= 4)
	{
		for (uint32 index = 0; index < 4; ++index)
		{
			const GX2UniformVar& uniform = shaderGroup.pixelShader->uniformVars[index];
			configUniforms[index].offset = uniform.offset;
			configUniforms[index].block = uniform.block;
		}
		if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
			RMX_LOG_INFO("GX2Drawer: " << name << " uniform names unavailable; using declaration-order locations");
	}
	if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
	{
		if (nullptr != shaderGroup.pixelShader)
		{
			for (uint32 i = 0; i < shaderGroup.pixelShader->uniformBlockCount; ++i)
			{
				const GX2UniformBlock& block = shaderGroup.pixelShader->uniformBlocks[i];
				RMX_LOG_INFO("GX2Drawer: " << name << " uniform block[" << i << "] name="
					<< (nullptr != block.name ? block.name : "(null)")
					<< " location=" << block.offset
					<< " size=" << block.size);
			}
			for (uint32 i = 0; i < shaderGroup.pixelShader->uniformVarCount; ++i)
			{
				const GX2UniformVar& uniform = shaderGroup.pixelShader->uniformVars[i];
				RMX_LOG_INFO("GX2Drawer: " << name << " uniform[" << i << "] name="
					<< (nullptr != uniform.name ? uniform.name : "(null)")
					<< " offset=" << uniform.offset
					<< " block=" << uniform.block);
			}
			for (uint32 i = 0; i < shaderGroup.pixelShader->samplerVarCount; ++i)
			{
				const GX2SamplerVar& sampler = shaderGroup.pixelShader->samplerVars[i];
				RMX_LOG_INFO("GX2Drawer: " << name << " sampler[" << i << "] name="
					<< (nullptr != sampler.name ? sampler.name : "(null)")
					<< " location=" << sampler.location);
			}
		}
	}
	if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
	{
		RMX_LOG_INFO("GX2Drawer: " << name << " uniform locations config0=" << configUniforms[0].offset
			<< " block0=" << configUniforms[0].block
			<< " config1=" << configUniforms[1].offset
			<< " block1=" << configUniforms[1].block
			<< " config2=" << configUniforms[2].offset
			<< " block2=" << configUniforms[2].block
			<< " config3=" << configUniforms[3].offset
			<< " block3=" << configUniforms[3].block
			<< " uniformBlockLocation=" << uniformBlockLocation
			<< " uniformBlockSize=" << uniformBlockSize);
	}
	return true;
}

bool GX2DrawerResources::initializePlaneShader()
{
	if (!initializePlaneShaderProgram(mPlaneShaderGroup, mPlaneSamplerLocations, mPlaneConfigUniforms, mPlaneUniformBlockLocation, mPlaneUniformBlockSize, "plane", PLANE_PS))
		return false;
	mPlaneShaderReady = true;
	if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
		RMX_LOG_INFO("GX2Drawer: plane shader ready sampler=" << mPlaneSamplerLocations[0]);

	if (initializePlaneShaderProgram(mPlaneSimpleShaderGroup, mPlaneSimpleSamplerLocations, mPlaneSimpleConfigUniforms, mPlaneSimpleUniformBlockLocation, mPlaneSimpleUniformBlockSize, "plane_simple", PLANE_PS, "#define GX2_PLANE_SIMPLE_ONLY 1\n#define GX2_PLANE_TEXEL_FETCH 1\n"))
	{
		mPlaneSimpleShaderReady = true;
		if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
			RMX_LOG_INFO("GX2Drawer: simple plane shader ready sampler=" << mPlaneSimpleSamplerLocations[0]);
	}
	else
	{
		RMX_LOG_WARNING("GX2Drawer: simple plane shader unavailable; using general plane shader");
		freeCompiledShaderGroup(mPlaneSimpleShaderGroup);
	}

	if (initializePlaneShaderProgram(mPlaneHScrollShaderGroup, mPlaneHScrollSamplerLocations, mPlaneHScrollConfigUniforms, mPlaneHScrollUniformBlockLocation, mPlaneHScrollUniformBlockSize, "plane_hscroll", PLANE_PS, "#define GX2_PLANE_HSCROLL_ONLY 1\n#define GX2_PLANE_TEXEL_FETCH 1\n"))
	{
		mPlaneHScrollShaderReady = true;
		if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
			RMX_LOG_INFO("GX2Drawer: hscroll plane shader ready sampler=" << mPlaneHScrollSamplerLocations[0]);
	}
	else
	{
		RMX_LOG_WARNING("GX2Drawer: hscroll plane shader unavailable; using general plane shader");
		freeCompiledShaderGroup(mPlaneHScrollShaderGroup);
	}
	return true;
}

bool GX2DrawerResources::initializeVdpSpriteShader()
{
	if (!compileShaderPair(mVdpSpriteShaderGroup, "vdp_sprite", PLANE_VS, VDP_SPRITE_PS))
		return false;
	if (!addAttrib(mVdpSpriteShaderGroup, "aPosition", 0, offsetof(PlaneVertex, x), GX2_ATTRIB_FORMAT_FLOAT_32_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize VDP sprite position", freeCompiledShaderGroup(mVdpSpriteShaderGroup); return false);
	}
	if (!addAttrib(mVdpSpriteShaderGroup, "aDepth", 0, offsetof(PlaneVertex, z), GX2_ATTRIB_FORMAT_FLOAT_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize VDP sprite depth", freeCompiledShaderGroup(mVdpSpriteShaderGroup); return false);
	}
	if (!addAttrib(mVdpSpriteShaderGroup, "aLocalOffset", 0, offsetof(PlaneVertex, localX), GX2_ATTRIB_FORMAT_FLOAT_32_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize VDP sprite local offset", freeCompiledShaderGroup(mVdpSpriteShaderGroup); return false);
	}
	if (!makeFetchShader(mVdpSpriteShaderGroup))
	{
		RMX_ERROR("GX2Drawer: failed to initialize VDP sprite fetch shader", freeCompiledShaderGroup(mVdpSpriteShaderGroup); return false);
	}

	mVdpSpriteSamplerLocations.fill(UINT32_MAX);
	mVdpSpriteSamplerLocations[0] = getSamplerLocation(mVdpSpriteShaderGroup, "uPlaneDataTexture");
	if (mVdpSpriteSamplerLocations[0] == UINT32_MAX && nullptr != mVdpSpriteShaderGroup.pixelShader && mVdpSpriteShaderGroup.pixelShader->samplerVarCount >= 1)
	{
		mVdpSpriteSamplerLocations[0] = mVdpSpriteShaderGroup.pixelShader->samplerVars[0].location;
		if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
			RMX_LOG_INFO("GX2Drawer: VDP sprite sampler name unavailable; using declaration-order location");
	}
	mVdpSpriteUniforms[0] = getPixelUniformSlot(mVdpSpriteShaderGroup, "uConfig0");
	mVdpSpriteUniforms[1] = getPixelUniformSlot(mVdpSpriteShaderGroup, "uConfig1");
	mVdpSpriteUniforms[2] = getPixelUniformSlot(mVdpSpriteShaderGroup, "uTintColor");
	mVdpSpriteUniforms[3] = getPixelUniformSlot(mVdpSpriteShaderGroup, "uAddedColor");
	mVdpSpriteUniformBlockLocation = UINT32_MAX;
	mVdpSpriteUniformBlockSize = 0;
	uint32 vdpUniformBlockIndex = 0;
	if (getPixelUniformBlockIndex(mVdpSpriteShaderGroup, "VdpSpriteUniforms", vdpUniformBlockIndex)
		&& nullptr != mVdpSpriteShaderGroup.pixelShader
		&& vdpUniformBlockIndex < mVdpSpriteShaderGroup.pixelShader->uniformBlockCount)
	{
		const GX2UniformBlock& block = mVdpSpriteShaderGroup.pixelShader->uniformBlocks[vdpUniformBlockIndex];
		mVdpSpriteUniformBlockLocation = block.offset;
		mVdpSpriteUniformBlockSize = std::max<uint32>(block.size, 64);
		for (uint32 index = 0; index < 4; ++index)
		{
			mVdpSpriteUniforms[index].offset = index * 16;
			mVdpSpriteUniforms[index].block = (int32)vdpUniformBlockIndex;
		}
	}
	mVdpSpriteShaderReady = true;
	if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
	{
		RMX_LOG_INFO("GX2Drawer: VDP sprite shader ready sampler=" << mVdpSpriteSamplerLocations[0]
			<< " config0=" << mVdpSpriteUniforms[0].offset
			<< " config1=" << mVdpSpriteUniforms[1].offset
			<< " tint=" << mVdpSpriteUniforms[2].offset
			<< " added=" << mVdpSpriteUniforms[3].offset
			<< " uniformBlockLocation=" << mVdpSpriteUniformBlockLocation
			<< " uniformBlockSize=" << mVdpSpriteUniformBlockSize);
	}
	return true;
}

bool GX2DrawerResources::initializeVdpSpriteBatchShader()
{
	if (!compileShaderPair(mVdpSpriteBatchShaderGroup, "vdp_sprite_batch", VDP_SPRITE_BATCH_VS, VDP_SPRITE_BATCH_PS))
		return false;
	if (!addAttrib(mVdpSpriteBatchShaderGroup, "aPosition", 0, offsetof(VdpSpriteBatchVertex, x), GX2_ATTRIB_FORMAT_FLOAT_32_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize VDP batch position", freeCompiledShaderGroup(mVdpSpriteBatchShaderGroup); return false);
	}
	if (!addAttrib(mVdpSpriteBatchShaderGroup, "aLocalOffset", 0, offsetof(VdpSpriteBatchVertex, localX), GX2_ATTRIB_FORMAT_FLOAT_32_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize VDP batch local offset", freeCompiledShaderGroup(mVdpSpriteBatchShaderGroup); return false);
	}
	if (!addAttrib(mVdpSpriteBatchShaderGroup, "aConfig0", 0, offsetof(VdpSpriteBatchVertex, spriteX), GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize VDP batch config0", freeCompiledShaderGroup(mVdpSpriteBatchShaderGroup); return false);
	}
	if (!addAttrib(mVdpSpriteBatchShaderGroup, "aConfig1", 0, offsetof(VdpSpriteBatchVertex, firstPattern), GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize VDP batch config1", freeCompiledShaderGroup(mVdpSpriteBatchShaderGroup); return false);
	}
	if (!addAttrib(mVdpSpriteBatchShaderGroup, "aTintColor", 0, offsetof(VdpSpriteBatchVertex, tintR), GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize VDP batch tint", freeCompiledShaderGroup(mVdpSpriteBatchShaderGroup); return false);
	}
	if (!addAttrib(mVdpSpriteBatchShaderGroup, "aAddedColor", 0, offsetof(VdpSpriteBatchVertex, addedR), GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize VDP batch added", freeCompiledShaderGroup(mVdpSpriteBatchShaderGroup); return false);
	}
	if (!makeFetchShader(mVdpSpriteBatchShaderGroup))
	{
		RMX_ERROR("GX2Drawer: failed to initialize VDP batch fetch shader", freeCompiledShaderGroup(mVdpSpriteBatchShaderGroup); return false);
	}

	mVdpSpriteBatchSamplerLocations.fill(UINT32_MAX);
	mVdpSpriteBatchSamplerLocations[0] = getSamplerLocation(mVdpSpriteBatchShaderGroup, "uPlaneDataTexture");
	if (mVdpSpriteBatchSamplerLocations[0] == UINT32_MAX && nullptr != mVdpSpriteBatchShaderGroup.pixelShader && mVdpSpriteBatchShaderGroup.pixelShader->samplerVarCount >= 1)
	{
		mVdpSpriteBatchSamplerLocations[0] = mVdpSpriteBatchShaderGroup.pixelShader->samplerVars[0].location;
		if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
			RMX_LOG_INFO("GX2Drawer: VDP batch sampler name unavailable; using declaration-order location");
	}
	mVdpSpriteBatchShaderReady = true;
	if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
		RMX_LOG_INFO("GX2Drawer: VDP sprite batch shader ready sampler=" << mVdpSpriteBatchSamplerLocations[0]);
	return true;
}

bool GX2DrawerResources::initializePaletteSpriteShader()
{
	if (!compileShaderPair(mPaletteSpriteShaderGroup, "palette_sprite", PALETTE_SPRITE_VS, PALETTE_SPRITE_PS))
		return false;
	if (!addAttrib(mPaletteSpriteShaderGroup, "aPosition", 0, offsetof(PaletteSpriteVertex, x), GX2_ATTRIB_FORMAT_FLOAT_32_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize palette sprite position", freeCompiledShaderGroup(mPaletteSpriteShaderGroup); return false);
	}
	if (!addAttrib(mPaletteSpriteShaderGroup, "aDepth", 0, offsetof(PaletteSpriteVertex, depth), GX2_ATTRIB_FORMAT_FLOAT_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize palette sprite depth", freeCompiledShaderGroup(mPaletteSpriteShaderGroup); return false);
	}
	if (!addAttrib(mPaletteSpriteShaderGroup, "aLocalOffset", 0, offsetof(PaletteSpriteVertex, localX), GX2_ATTRIB_FORMAT_FLOAT_32_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize palette sprite local offset", freeCompiledShaderGroup(mPaletteSpriteShaderGroup); return false);
	}
	if (!addAttrib(mPaletteSpriteShaderGroup, "aScreenPosition", 0, offsetof(PaletteSpriteVertex, screenX), GX2_ATTRIB_FORMAT_FLOAT_32_32))
	{
		RMX_ERROR("GX2Drawer: failed to initialize palette sprite screen position", freeCompiledShaderGroup(mPaletteSpriteShaderGroup); return false);
	}
	if (!makeFetchShader(mPaletteSpriteShaderGroup))
	{
		RMX_ERROR("GX2Drawer: failed to initialize palette sprite fetch shader", freeCompiledShaderGroup(mPaletteSpriteShaderGroup); return false);
	}

	mPaletteSpriteSamplerLocations[0] = getSamplerLocation(mPaletteSpriteShaderGroup, "uSpriteDataTexture");
	if (mPaletteSpriteSamplerLocations[0] == UINT32_MAX
		&& nullptr != mPaletteSpriteShaderGroup.pixelShader && mPaletteSpriteShaderGroup.pixelShader->samplerVarCount >= 1)
	{
		mPaletteSpriteSamplerLocations[0] = mPaletteSpriteShaderGroup.pixelShader->samplerVars[0].location;
		if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
			RMX_LOG_INFO("GX2Drawer: palette sprite sampler names unavailable; using declaration-order locations");
	}
	mPaletteSpriteUniforms[0] = getPixelUniformSlot(mPaletteSpriteShaderGroup, "uConfig0");
	mPaletteSpriteUniforms[1] = getPixelUniformSlot(mPaletteSpriteShaderGroup, "uConfig1");
	mPaletteSpriteUniforms[2] = getPixelUniformSlot(mPaletteSpriteShaderGroup, "uTintColor");
	mPaletteSpriteUniforms[3] = getPixelUniformSlot(mPaletteSpriteShaderGroup, "uAddedColor");
	mPaletteSpriteUniformBlockLocation = UINT32_MAX;
	mPaletteSpriteUniformBlockSize = 0;
	uint32 paletteUniformBlockIndex = 0;
	if (getPixelUniformBlockIndex(mPaletteSpriteShaderGroup, "PaletteSpriteUniforms", paletteUniformBlockIndex)
		&& nullptr != mPaletteSpriteShaderGroup.pixelShader
		&& paletteUniformBlockIndex < mPaletteSpriteShaderGroup.pixelShader->uniformBlockCount)
	{
		const GX2UniformBlock& block = mPaletteSpriteShaderGroup.pixelShader->uniformBlocks[paletteUniformBlockIndex];
		mPaletteSpriteUniformBlockLocation = block.offset;
		mPaletteSpriteUniformBlockSize = std::max<uint32>(block.size, 64);
		for (uint32 index = 0; index < 4; ++index)
		{
			mPaletteSpriteUniforms[index].offset = index * 16;
			mPaletteSpriteUniforms[index].block = (int32)paletteUniformBlockIndex;
		}
	}
	mPaletteSpriteShaderReady = true;
	if constexpr (ENABLE_GX2_STARTUP_TELEMETRY_LOGS)
	{
		RMX_LOG_INFO("GX2Drawer: palette sprite shader ready dataSampler=" << mPaletteSpriteSamplerLocations[0]
			<< " config0=" << mPaletteSpriteUniforms[0].offset
			<< " config1=" << mPaletteSpriteUniforms[1].offset
			<< " tint=" << mPaletteSpriteUniforms[2].offset
			<< " added=" << mPaletteSpriteUniforms[3].offset
			<< " uniformBlockLocation=" << mPaletteSpriteUniformBlockLocation
			<< " uniformBlockSize=" << mPaletteSpriteUniformBlockSize);
	}
	return true;
}

#endif
#if defined(PLATFORM_WIIU)
using namespace gx2drawer;

GX2Texture& GX2DrawerResources::getDataAtlasTextureView(GX2Texture& texture)
{
	if constexpr (USE_IDENTITY_DATA_TEXTURE_SWIZZLE)
	{
		mDataAtlasTextureView = texture;
		mDataAtlasTextureView.compMap = GX2_COMP_MAP(GX2_SQ_SEL_R, GX2_SQ_SEL_G, GX2_SQ_SEL_B, GX2_SQ_SEL_A);
		GX2InitTextureRegs(&mDataAtlasTextureView);
		return mDataAtlasTextureView;
	}
	return texture;
}

void GX2DrawerResources::bindPlaneState(uint32 targetWidth, uint32 targetHeight, GX2Texture& planeDataTexture, WHBGfxShaderGroup& shaderGroup, const std::array<uint32, 5>& samplerLocations)
{
	if (nullptr != mCurrentColorBuffer)
		GX2SetColorBuffer(mCurrentColorBuffer, GX2_RENDER_TARGET_0);
	GX2SetFetchShader(&shaderGroup.fetchShader);
	GX2SetVertexShader(shaderGroup.vertexShader);
	GX2SetPixelShader(shaderGroup.pixelShader);
	setCafeGLSLUniformBlockShaderMode(shaderGroup);
	GX2SetStreamOutEnable(FALSE);

	GX2SetViewport(0.0f, 0.0f, (float)targetWidth, (float)targetHeight, 0.0f, 1.0f);
	GX2SetTargetChannelMasks(
		GX2_CHANNEL_MASK_RGBA,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0);
	GX2SetDepthOnlyControl(FALSE, FALSE, GX2_COMPARE_FUNC_ALWAYS);
	GX2SetCullOnlyControl(GX2_FRONT_FACE_CCW, FALSE, FALSE);
	GX2SetAlphaTest(FALSE, GX2_COMPARE_FUNC_ALWAYS, 0.0f);

	GX2Sampler& sampler = getSampler(SamplingMode::POINT, TextureWrapMode::CLAMP);
	const uint32 location = samplerLocations[0];
	if (location != UINT32_MAX)
	{
		GX2SetPixelTexture(&getDataAtlasTextureView(planeDataTexture), location);
		GX2SetPixelSampler(&sampler, location);
	}
}

bool GX2DrawerResources::submitGX2PlaneRect(const GX2PlaneDrawCommand& dc, const Recti& rect, float paletteOffset)
{
	if (rect.empty() || nullptr == dc.mResources || !mayRenderAnything() || !mPlaneShaderReady)
		return false;

	RenderParts& renderParts = dc.mResources->getRenderParts();
	const PlaneManager& planeManager = renderParts.getPlaneManager();
	const ScrollOffsetsManager& scrollOffsetsManager = renderParts.getScrollOffsetsManager();
	const Vec4i playfieldSize = (dc.mPlaneIndex <= PlaneManager::PLANE_A) ? planeManager.getPlayfieldSizeForShaders() : Vec4i(512, 256, 64, 32);

	int useHorizontalScrolling = (dc.mPlaneIndex != PlaneManager::PLANE_W) ? 1 : 0;
	int useVerticalScrolling = (dc.mPlaneIndex != PlaneManager::PLANE_W && scrollOffsetsManager.getVerticalScrolling()) ? 1 : 0;
	int scrollOffsetX = 0;
	int scrollOffsetY = 0;
	if (dc.mPlaneIndex == PlaneManager::PLANE_W)
	{
		const Vec2i& wScroll = scrollOffsetsManager.getPlaneWScrollOffset();
		scrollOffsetX = wScroll.x;
		scrollOffsetY = wScroll.y;
		useHorizontalScrolling = 0;
		useVerticalScrolling = 0;
	}
	else
	{
		scrollOffsetX = scrollOffsetsManager.getScrollOffsetsH(dc.mScrollOffsets)[0];
		scrollOffsetY = scrollOffsetsManager.getScrollOffsetsV(dc.mScrollOffsets)[0];
	}
	const bool noRepeat = scrollOffsetsManager.getHorizontalScrollNoRepeat(dc.mScrollOffsets);
	const bool useSimpleFastShader = !FORCE_GENERAL_PLANE_SHADER && mPlaneSimpleShaderReady && useHorizontalScrolling == 0 && useVerticalScrolling == 0;
	const bool useHScrollFastShader = !FORCE_GENERAL_PLANE_SHADER && !useSimpleFastShader && mPlaneHScrollShaderReady && useHorizontalScrolling != 0 && useVerticalScrolling == 0 && !noRepeat;
	WHBGfxShaderGroup& planeShaderGroup = useSimpleFastShader ? mPlaneSimpleShaderGroup : (useHScrollFastShader ? mPlaneHScrollShaderGroup : mPlaneShaderGroup);
	const std::array<uint32, 5>& planeSamplerLocations = useSimpleFastShader ? mPlaneSimpleSamplerLocations : (useHScrollFastShader ? mPlaneHScrollSamplerLocations : mPlaneSamplerLocations);
	PixelUniformSlot* planeConfigUniforms = useSimpleFastShader ? mPlaneSimpleConfigUniforms : (useHScrollFastShader ? mPlaneHScrollConfigUniforms : mPlaneConfigUniforms);
	const uint32 planeUniformBlockLocation = useSimpleFastShader ? mPlaneSimpleUniformBlockLocation : (useHScrollFastShader ? mPlaneHScrollUniformBlockLocation : mPlaneUniformBlockLocation);
	const uint32 planeUniformBlockSize = useSimpleFastShader ? mPlaneSimpleUniformBlockSize : (useHScrollFastShader ? mPlaneHScrollUniformBlockSize : mPlaneUniformBlockSize);
	if constexpr (ENABLE_GX2_PLANE_DRAW_DIAGNOSTICS)
	{
		static uint32 sPlaneDrawLogCount = 0;
		static uint32 sNonEmptyPlaneDrawLogCount = 0;
		const bool logLateFrame = (sPlaneDrawLogCount >= 1200 && sPlaneDrawLogCount < 1224)
			|| (sPlaneDrawLogCount >= 2400 && sPlaneDrawLogCount < 2424)
			|| (sPlaneDrawLogCount >= 3600 && sPlaneDrawLogCount < 3624);
		++sPlaneDrawLogCount;
		if (sPlaneDrawLogCount < 8 || sNonEmptyPlaneDrawLogCount < 80 || logLateFrame)
		{
			const uint16* planeBuffer = planeManager.getPlanePatternsBuffer((uint8)clamp(dc.mPlaneIndex, 0, 3));
			const int sampleScreenX = rect.x + rect.width / 2;
			const int sampleScreenY = rect.y + rect.height / 2;
			int sampleScrollX = scrollOffsetX;
			int sampleScrollY = scrollOffsetY;
			if (useHorizontalScrolling != 0 && dc.mScrollOffsets != 0xff)
				sampleScrollX = scrollOffsetsManager.getScrollOffsetsH(dc.mScrollOffsets)[sampleScreenY & 0xff];
			if (useVerticalScrolling != 0 && dc.mScrollOffsets != 0xff)
			{
				int sampleVx = sampleScreenX - scrollOffsetsManager.getVerticalScrollOffsetBias();
				sampleVx = (sampleVx & 0x1f0) >> 4;
				sampleScrollY = scrollOffsetsManager.getScrollOffsetsV(dc.mScrollOffsets)[sampleVx];
			}
			int samplePixelX = (sampleScreenX + sampleScrollX) & 0x0fff;
			int samplePixelY = (sampleScreenY + sampleScrollY) & (playfieldSize.y - 1);
			if (!scrollOffsetsManager.getHorizontalScrollNoRepeat(dc.mScrollOffsets))
				samplePixelX &= (playfieldSize.x - 1);
			const int sampleX = clamp(samplePixelX / 8, 0, std::max(0, playfieldSize.z - 1));
			const int sampleY = clamp(samplePixelY / 8, 0, std::max(0, playfieldSize.w - 1));
			const uint16 sampleEntry = (nullptr != planeBuffer) ? planeBuffer[sampleX + sampleY * playfieldSize.z] : 0;
			int sampleLocalX = samplePixelX & 7;
			int sampleLocalY = samplePixelY & 7;
			if ((sampleEntry & 0x0800) != 0)
				sampleLocalX = 7 - sampleLocalX;
			if ((sampleEntry & 0x1000) != 0)
				sampleLocalY = 7 - sampleLocalY;
			const int samplePattern = sampleEntry & 0x07ff;
			const int samplePatternAtlasX = (samplePattern & 7) * 64 + sampleLocalX + sampleLocalY * 8;
			const int samplePatternAtlasY = samplePattern >> 3;
			uint32 samplePatternPixel = 0;
			const Bitmap& planeDataBitmap = dc.mResources->getPlaneDataTexture().getBitmap();
			if (!planeDataBitmap.empty()
				&& samplePatternAtlasX >= 0 && samplePatternAtlasX < planeDataBitmap.getWidth()
				&& samplePatternAtlasY >= 0 && samplePatternAtlasY < planeDataBitmap.getHeight())
			{
				samplePatternPixel = planeDataBitmap.getPixel(samplePatternAtlasX, samplePatternAtlasY);
			}
			uint32 nonZeroEntries = 0;
			if (nullptr != planeBuffer)
			{
				const int maxEntries = std::min(playfieldSize.z * playfieldSize.w, 2048);
				for (int index = 0; index < maxEntries; ++index)
				{
					if (planeBuffer[index] != 0)
						++nonZeroEntries;
				}
			}
			const bool shouldLogPlane = logLateFrame || (sPlaneDrawLogCount < 8) || (nonZeroEntries > 0 && sNonEmptyPlaneDrawLogCount < 80);
			if (shouldLogPlane)
			{
				RMX_LOG_INFO("GX2Drawer: plane draw " << sPlaneDrawLogCount
					<< " nonEmpty=" << sNonEmptyPlaneDrawLogCount
					<< " plane=" << dc.mPlaneIndex
					<< " prio=" << (dc.mPriorityFlag ? 1 : 0)
					<< " rect=" << rect.x << "," << rect.y << " " << rect.width << "x" << rect.height
					<< " scrollId=" << (int)dc.mScrollOffsets
					<< " scroll=" << scrollOffsetX << "," << scrollOffsetY
					<< " centerScroll=" << sampleScrollX << "," << sampleScrollY
					<< " useHV=" << useHorizontalScrolling << "," << useVerticalScrolling
					<< " playfield=" << playfieldSize.x << "x" << playfieldSize.y
					<< " patterns=" << playfieldSize.z << "x" << playfieldSize.w
					<< " sampleXY=" << sampleX << "," << sampleY
					<< " sample=" << rmx::hexString(sampleEntry, 4)
					<< " patternXY=" << samplePatternAtlasX << "," << samplePatternAtlasY
					<< " patternPixel=" << rmx::hexString(samplePatternPixel, 8)
					<< " nonZero=" << nonZeroEntries);
				if (nonZeroEntries > 0)
					++sNonEmptyPlaneDrawLogCount;
			}
		}
	}

	const int scrollTextureIndex = (dc.mScrollOffsets == 0xff) ? 4 : clamp((int)dc.mScrollOffsets, 0, 3);
	GX2Texture* planeDataTexture = getNativeTexture(dc.mResources->getPlaneDataTexture());
	if (nullptr == planeDataTexture)
		return false;

	PlaneVertex* vertices = allocatePlaneVertices(PRESENT_VERTEX_COUNT);
	if (nullptr == vertices)
		return false;
	fillPlaneVertices(vertices, rect, dc.mPriorityFlag ? 0.75f : 0.0f);
	const uint32 vertexDataSize = sizeof(PlaneVertex) * PRESENT_VERTEX_COUNT;
	DCFlushRange(vertices, vertexDataSize);
	GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, vertices, vertexDataSize);

	const BlendMode previousBlendMode = mCurrentBlendMode;
	mCurrentBlendMode = BlendMode::ONE_BIT;
	bindPlaneState(mCurrentColorBuffer->surface.width, mCurrentColorBuffer->surface.height, *planeDataTexture, planeShaderGroup, planeSamplerLocations);
	setPlaneUniforms(
		planeConfigUniforms,
		planeUniformBlockLocation,
		planeUniformBlockSize,
		Vec4f((float)playfieldSize.x, (float)playfieldSize.y, (float)playfieldSize.z, (float)playfieldSize.w),
		Vec4f(dc.mPriorityFlag ? 1.0f : 0.0f, paletteOffset, (float)scrollOffsetsManager.getVerticalScrollOffsetBias(), noRepeat ? 1.0f : 0.0f),
		Vec4f((float)scrollOffsetX, (float)scrollOffsetY, (float)useHorizontalScrolling, (float)useVerticalScrolling),
		Vec4f((float)dc.mPlaneIndex, (float)scrollTextureIndex, 0.0f, 0.0f));
	if (dc.mPriorityFlag)
		applyPriorityPlaneDepthWrite();
	else
		applyDepthDisabled();
	applyBlendMode();
	applyScissor();
	GX2SetAttribBuffer(0, vertexDataSize, sizeof(PlaneVertex), vertices);
	GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, PRESENT_VERTEX_COUNT, 0, 1);
	mCurrentBlendMode = previousBlendMode;
	return true;
}

bool GX2DrawerResources::drawGX2Plane(const GX2PlaneDrawCommand& dc)
{
	if (nullptr == dc.mResources || !PlaneManager::isRenderablePlaneIndex(dc.mPlaneIndex))
		return false;

	RenderParts& renderParts = dc.mResources->getRenderParts();
	const int splitY = renderParts.getPaletteManager().mSplitPositionY;
	if (splitY > dc.mActiveRect.y && splitY < dc.mActiveRect.y + dc.mActiveRect.height)
	{
		const Recti upperRect(dc.mActiveRect.x, dc.mActiveRect.y, dc.mActiveRect.width, splitY - dc.mActiveRect.y);
		const Recti lowerRect(dc.mActiveRect.x, splitY, dc.mActiveRect.width, dc.mActiveRect.y + dc.mActiveRect.height - splitY);
		bool ok = submitGX2PlaneRect(dc, upperRect, 0.0f);
		ok = submitGX2PlaneRect(dc, lowerRect, 0.5f) || ok;
		return ok;
	}
	const float paletteOffset = (dc.mActiveRect.y >= splitY) ? 0.5f : 0.0f;
	return submitGX2PlaneRect(dc, dc.mActiveRect, paletteOffset);
}

void GX2DrawerResources::bindVdpSpriteState(uint32 targetWidth, uint32 targetHeight, GX2Texture& planeDataTexture)
{
	if (nullptr != mCurrentColorBuffer)
		GX2SetColorBuffer(mCurrentColorBuffer, GX2_RENDER_TARGET_0);
	GX2SetFetchShader(&mVdpSpriteShaderGroup.fetchShader);
	GX2SetVertexShader(mVdpSpriteShaderGroup.vertexShader);
	GX2SetPixelShader(mVdpSpriteShaderGroup.pixelShader);
	setCafeGLSLUniformBlockShaderMode(mVdpSpriteShaderGroup);
	GX2SetStreamOutEnable(FALSE);

	GX2SetViewport(0.0f, 0.0f, (float)targetWidth, (float)targetHeight, 0.0f, 1.0f);
	GX2SetTargetChannelMasks(
		GX2_CHANNEL_MASK_RGBA,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0);
	GX2SetDepthOnlyControl(FALSE, FALSE, GX2_COMPARE_FUNC_ALWAYS);
	GX2SetCullOnlyControl(GX2_FRONT_FACE_CCW, FALSE, FALSE);
	GX2SetAlphaTest(FALSE, GX2_COMPARE_FUNC_ALWAYS, 0.0f);

	const uint32 location = mVdpSpriteSamplerLocations[0];
	if (location != UINT32_MAX)
	{
		GX2Sampler& sampler = getSampler(SamplingMode::POINT, TextureWrapMode::CLAMP);
		GX2SetPixelTexture(&getDataAtlasTextureView(planeDataTexture), location);
		GX2SetPixelSampler(&sampler, location);
	}
}

bool GX2DrawerResources::drawGX2VdpSprite(const GX2VdpSpriteDrawCommand& dc)
{
	if (nullptr == dc.mResources || dc.mRect.empty() || !mayRenderAnything() || !mVdpSpriteShaderReady)
		return false;

	GX2Texture* planeDataTexture = getNativeTexture(dc.mResources->getPlaneDataTexture());
	if (nullptr == planeDataTexture)
		return false;

	PlaneVertex* vertices = allocatePlaneVertices(PRESENT_VERTEX_COUNT);
	if (nullptr == vertices)
		return false;
	fillPlaneVertices(vertices, dc.mRect, spriteDepth(dc.mPriorityFlag));
	const uint32 vertexDataSize = sizeof(PlaneVertex) * PRESENT_VERTEX_COUNT;
	DCFlushRange(vertices, vertexDataSize);
	GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, vertices, vertexDataSize);

	bindVdpSpriteState(mCurrentColorBuffer->surface.width, mCurrentColorBuffer->surface.height, *planeDataTexture);
	setVdpSpriteUniforms(
		Vec4f((float)dc.mRect.x, (float)dc.mRect.y, (float)dc.mSizeInPatterns.x, (float)dc.mSizeInPatterns.y),
		Vec4f((float)dc.mFirstPattern, (float)dc.mSplitY, dc.mShadowHighlightMode ? 1.0f : 0.0f, dc.mPriorityFlag ? 1.0f : 0.0f),
		Vec4f(dc.mTintColor.r, dc.mTintColor.g, dc.mTintColor.b, dc.mTintColor.a),
		Vec4f(dc.mAddedColor.r, dc.mAddedColor.g, dc.mAddedColor.b, dc.mAddedColor.a));
	applySpriteDepthTest();
	applyBlendMode();
	applyScissor();
	GX2SetAttribBuffer(0, vertexDataSize, sizeof(PlaneVertex), vertices);
	GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, PRESENT_VERTEX_COUNT, 0, 1);
	return true;
}

void GX2DrawerResources::bindVdpSpriteBatchState(uint32 targetWidth, uint32 targetHeight, GX2Texture& planeDataTexture)
{
	if (nullptr != mCurrentColorBuffer)
		GX2SetColorBuffer(mCurrentColorBuffer, GX2_RENDER_TARGET_0);
	GX2SetFetchShader(&mVdpSpriteBatchShaderGroup.fetchShader);
	GX2SetVertexShader(mVdpSpriteBatchShaderGroup.vertexShader);
	GX2SetPixelShader(mVdpSpriteBatchShaderGroup.pixelShader);
	setCafeGLSLUniformBlockShaderMode(mVdpSpriteBatchShaderGroup);
	GX2SetStreamOutEnable(FALSE);

	GX2SetViewport(0.0f, 0.0f, (float)targetWidth, (float)targetHeight, 0.0f, 1.0f);
	GX2SetTargetChannelMasks(
		GX2_CHANNEL_MASK_RGBA,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0);
	GX2SetDepthOnlyControl(FALSE, FALSE, GX2_COMPARE_FUNC_ALWAYS);
	GX2SetCullOnlyControl(GX2_FRONT_FACE_CCW, FALSE, FALSE);
	GX2SetAlphaTest(FALSE, GX2_COMPARE_FUNC_ALWAYS, 0.0f);

	const uint32 location = mVdpSpriteBatchSamplerLocations[0];
	if (location != UINT32_MAX)
	{
		GX2Sampler& sampler = getSampler(SamplingMode::POINT, TextureWrapMode::CLAMP);
		GX2SetPixelTexture(&getDataAtlasTextureView(planeDataTexture), location);
		GX2SetPixelSampler(&sampler, location);
	}
}

bool GX2DrawerResources::drawGX2VdpSpriteBatch(const std::vector<const GX2VdpSpriteDrawCommand*>& commands)
{
	if (commands.empty())
		return true;
	if (!mVdpSpriteBatchShaderReady)
	{
		bool ok = false;
		for (const GX2VdpSpriteDrawCommand* command : commands)
		{
			if (nullptr != command)
				ok = drawGX2VdpSprite(*command) || ok;
		}
		return ok;
	}

	const GX2VdpSpriteDrawCommand* firstCommand = commands.front();
	if (nullptr == firstCommand || nullptr == firstCommand->mResources || !mayRenderAnything())
		return false;

	GX2Texture* planeDataTexture = getNativeTexture(firstCommand->mResources->getPlaneDataTexture());
	if (nullptr == planeDataTexture)
		return false;

	const uint32 vertexCount = (uint32)(commands.size() * PRESENT_VERTEX_COUNT);
	VdpSpriteBatchVertex* vertices = allocateDynamicVertices<VdpSpriteBatchVertex>(vertexCount);
	if (nullptr == vertices)
		return false;

	uint32 vertexIndex = 0;
	for (const GX2VdpSpriteDrawCommand* command : commands)
	{
		if (nullptr == command)
			continue;

		const Recti& rect = command->mRect;
		const float x0 = toClipX((float)rect.x);
		const float x1 = toClipX((float)(rect.x + rect.width));
		const float y0 = toClipY((float)rect.y);
		const float y1 = toClipY((float)(rect.y + rect.height));
		const float lx0 = (float)rect.x;
		const float lx1 = (float)(rect.x + rect.width);
		const float ly0 = (float)rect.y;
		const float ly1 = (float)(rect.y + rect.height);
		const float config0[4] = { (float)rect.x, (float)rect.y, (float)command->mSizeInPatterns.x, (float)command->mSizeInPatterns.y };
		const float config1[4] = { (float)command->mFirstPattern, (float)command->mSplitY, command->mShadowHighlightMode ? 1.0f : 0.0f, command->mPriorityFlag ? 1.0f : 0.0f };
		const float tint[4] = { command->mTintColor.r, command->mTintColor.g, command->mTintColor.b, command->mTintColor.a };
		const float added[4] = { command->mAddedColor.r, command->mAddedColor.g, command->mAddedColor.b, command->mAddedColor.a };
		const float positions[6][4] =
		{
			{ x0, y0, lx0, ly0 },
			{ x0, y1, lx0, ly1 },
			{ x1, y1, lx1, ly1 },
			{ x1, y1, lx1, ly1 },
			{ x1, y0, lx1, ly0 },
			{ x0, y0, lx0, ly0 },
		};
		for (int i = 0; i < 6; ++i)
		{
			VdpSpriteBatchVertex& vertex = vertices[vertexIndex++];
			vertex.x = positions[i][0];
			vertex.y = positions[i][1];
			vertex.localX = positions[i][2];
			vertex.localY = positions[i][3];
			vertex.spriteX = config0[0];
			vertex.spriteY = config0[1];
			vertex.sizeX = config0[2];
			vertex.sizeY = config0[3];
			vertex.firstPattern = config1[0];
			vertex.splitY = config1[1];
			vertex.shadowHighlight = config1[2];
			vertex.configPadding = config1[3];
			vertex.tintR = tint[0];
			vertex.tintG = tint[1];
			vertex.tintB = tint[2];
			vertex.tintA = tint[3];
			vertex.addedR = added[0];
			vertex.addedG = added[1];
			vertex.addedB = added[2];
			vertex.addedA = added[3];
		}
	}

	const uint32 vertexDataSize = (uint32)((size_t)vertexIndex * sizeof(VdpSpriteBatchVertex));
	DCFlushRange(vertices, vertexDataSize);
	GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, vertices, vertexDataSize);

	bindVdpSpriteBatchState(mCurrentColorBuffer->surface.width, mCurrentColorBuffer->surface.height, *planeDataTexture);
	applySpriteDepthTest();
	applyBlendMode();
	applyScissor();
	GX2SetAttribBuffer(0, vertexDataSize, sizeof(VdpSpriteBatchVertex), vertices);
	GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, vertexIndex, 0, 1);
	if constexpr (ENABLE_GX2_DRAWER_DIAGNOSTICS)
	{
		static uint32 sVdpBatchLogCount = 0;
		if (sVdpBatchLogCount < 6)
		{
			RMX_LOG_INFO("GX2Drawer: VDP sprite batch submitted sprites=" << (uint32)commands.size()
				<< " vertices=" << vertexIndex
				<< " blend=" << (int)mCurrentBlendMode);
			++sVdpBatchLogCount;
		}
	}
	return true;
}

void GX2DrawerResources::bindPaletteSpriteState(uint32 targetWidth, uint32 targetHeight, GX2Texture& dataTexture)
{
	if (nullptr != mCurrentColorBuffer)
		GX2SetColorBuffer(mCurrentColorBuffer, GX2_RENDER_TARGET_0);
	GX2SetFetchShader(&mPaletteSpriteShaderGroup.fetchShader);
	GX2SetVertexShader(mPaletteSpriteShaderGroup.vertexShader);
	GX2SetPixelShader(mPaletteSpriteShaderGroup.pixelShader);
	setCafeGLSLUniformBlockShaderMode(mPaletteSpriteShaderGroup);
	GX2SetStreamOutEnable(FALSE);

	GX2SetViewport(0.0f, 0.0f, (float)targetWidth, (float)targetHeight, 0.0f, 1.0f);
	GX2SetTargetChannelMasks(
		GX2_CHANNEL_MASK_RGBA,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0);
	GX2SetDepthOnlyControl(FALSE, FALSE, GX2_COMPARE_FUNC_ALWAYS);
	GX2SetCullOnlyControl(GX2_FRONT_FACE_CCW, FALSE, FALSE);
	GX2SetAlphaTest(FALSE, GX2_COMPARE_FUNC_ALWAYS, 0.0f);

	GX2Sampler& sampler = getSampler(SamplingMode::POINT, TextureWrapMode::CLAMP);
	if (mPaletteSpriteSamplerLocations[0] != UINT32_MAX)
	{
		GX2SetPixelTexture(&getDataAtlasTextureView(dataTexture), mPaletteSpriteSamplerLocations[0]);
		GX2SetPixelSampler(&sampler, mPaletteSpriteSamplerLocations[0]);
	}
}

bool GX2DrawerResources::drawGX2PaletteSprite(const GX2PaletteSpriteDrawCommand& dc)
{
	if (nullptr == dc.mDataTexture || !mayRenderAnything() || !mPaletteSpriteShaderReady)
		return false;
	if (dc.mUseMesh)
	{
		if (dc.mTriangles.empty() || dc.mSourceSize.x <= 0 || dc.mSourceSize.y <= 0)
			return false;
	}
	else if (dc.mRect.empty())
	{
		return false;
	}

	GX2Texture* dataTexture = getNativeTexture(*dc.mDataTexture);
	if (nullptr == dataTexture)
		return false;

	const uint32 vertexCount = dc.mUseMesh ? (uint32)dc.mTriangles.size() : PRESENT_VERTEX_COUNT;
	PaletteSpriteVertex* vertices = allocateDynamicVertices<PaletteSpriteVertex>(vertexCount);
	if (nullptr == vertices)
		return false;
	const Recti configRect = dc.mUseMesh ? Recti(0, 0, dc.mSourceSize.x, dc.mSourceSize.y) : dc.mRect;
	if constexpr (ENABLE_GX2_DRAWER_DIAGNOSTICS)
	{
		static uint32 sPaletteSpriteDrawLogCount = 0;
		if (sPaletteSpriteDrawLogCount < 16)
		{
			RMX_LOG_INFO("GX2Drawer: palette sprite draw " << sPaletteSpriteDrawLogCount
				<< " mesh=" << (dc.mUseMesh ? 1 : 0)
				<< " rect=" << dc.mRect.x << "," << dc.mRect.y << " " << dc.mRect.width << "x" << dc.mRect.height
				<< " source=" << dc.mSourceSize.x << "x" << dc.mSourceSize.y
				<< " config=" << configRect.x << "," << configRect.y << " " << configRect.width << "x" << configRect.height
				<< " split=" << dc.mSplitY
				<< " atex=" << dc.mAtex
				<< " priority=" << (dc.mPriorityFlag ? 1 : 0)
				<< " tintA=" << dc.mTintColor.a
				<< " addedA=" << dc.mAddedColor.a);
			++sPaletteSpriteDrawLogCount;
		}
	}
	const float depth = spriteDepth(dc.mPriorityFlag);
	if (dc.mUseMesh)
		fillPaletteSpriteMeshVertices(vertices, dc.mTriangles, depth);
	else
		fillPaletteSpriteRectVertices(vertices, dc.mRect, depth);
	const uint32 vertexDataSize = (uint32)((size_t)vertexCount * sizeof(PaletteSpriteVertex));
	DCFlushRange(vertices, vertexDataSize);
	GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, vertices, vertexDataSize);

	bindPaletteSpriteState(mCurrentColorBuffer->surface.width, mCurrentColorBuffer->surface.height, *dataTexture);
	setPaletteSpriteUniforms(
		Vec4f((float)configRect.x, (float)configRect.y, (float)configRect.width, (float)configRect.height),
		Vec4f((float)dc.mSplitY, (float)dc.mAtex, dc.mShadowHighlightMode ? 1.0f : 0.0f, dc.mPriorityFlag ? 1.0f : 0.0f),
		Vec4f(dc.mTintColor.r, dc.mTintColor.g, dc.mTintColor.b, dc.mTintColor.a),
		Vec4f(dc.mAddedColor.r, dc.mAddedColor.g, dc.mAddedColor.b, dc.mAddedColor.a));
	applySpriteDepthTest();
	applyBlendMode();
	applyScissor();
	GX2SetAttribBuffer(0, vertexDataSize, sizeof(PaletteSpriteVertex), vertices);
	GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, vertexCount, 0, 1);
	return true;
}
#endif
#if defined(PLATFORM_WIIU)
using namespace gx2drawer;

void GX2DrawerResources::ensureScreenBitmap()
{
	const Vec2i size = getDrawableSize();
	if (mScreenBitmap.getSize() != size)
	{
		mScreenBitmap.createReusingMemory(size, mScreenBitmapReservedSize, 0xff000000);
		mScreenDirty = true;
		RMX_LOG_INFO("GX2Drawer: software command target " << size.x << " x " << size.y);
	}
}

void GX2DrawerResources::destroyTexture()
{
	if (nullptr != mPresentTexture.surface.image)
	{
		destroyTextureStorage(mPresentTexture, true);
		mPresentTextureSize.clear();
	}
}

bool GX2DrawerResources::ensureTexture(const Vec2i& size)
{
	if (mPresentTextureSize == size && nullptr != mPresentTexture.surface.image)
		return true;

	destroyTexture();

	if (!initializeTextureStorage(mPresentTexture, size))
		return false;

	mPresentTextureSize = size;
	if (mPresentTextureCreateLogCount < PRESENT_LOG_LIMIT)
	{
		RMX_LOG_INFO("GX2Drawer: present texture " << size.x << " x " << size.y
			<< " pitch=" << mPresentTexture.surface.pitch
			<< " bytes=" << mPresentTexture.surface.imageSize);
		++mPresentTextureCreateLogCount;
	}
	return true;
}

void GX2DrawerResources::uploadScreenTexture()
{
	if (mScreenBitmap.empty())
		return;
	destroyTexture();
	if (!ensureTexture(mScreenBitmap.getSize()))
		return;

	if constexpr (PRESENT_LOGS)
	{
		if (mTexturePresentLogCount < PRESENT_LOG_LIMIT)
		{
			const BitmapSample sample = sampleBitmap(mScreenBitmap);
			RMX_LOG_INFO("GX2Drawer: texture present upload frame=" << mPresentCount
				<< " screen=" << mScreenBitmap.getWidth() << "x" << mScreenBitmap.getHeight()
				<< " nonBlack=" << sample.nonBlackSamples
				<< " alpha=" << sample.alphaSamples
				<< " rgbNoAlpha=" << sample.rgbWithoutAlphaSamples
				<< " xor=" << rmx::hexString(sample.sampleXor, 8)
				<< " center=" << rmx::hexString(sample.center, 8));
			++mTexturePresentLogCount;
		}
	}

	uint8* dstBase = static_cast<uint8*>(GX2RLockSurfaceEx(&mPresentTexture.surface, 0, cpuWriteToGpuReadFlags()));
	if (nullptr == dstBase)
	{
		RMX_ERROR("GX2Drawer: failed to lock present texture upload surface", return);
	}
	const uint32 dstPitchBytes = mPresentTexture.surface.pitch * 4;
	const int width = mScreenBitmap.getWidth();
	const int height = mScreenBitmap.getHeight();

	for (int y = 0; y < height; ++y)
	{
		const uint32* src = mScreenBitmap.getPixelPointer(0, y);
		uint8* dst = dstBase + (size_t)y * dstPitchBytes;
		if (FORCE_TEXTURE_PRESENT_PATTERN)
		{
			for (int x = 0; x < width; ++x)
			{
				dst[x * 4 + 0] = (uint8)((x * 255) / std::max(1, width - 1));
				dst[x * 4 + 1] = (uint8)((y * 255) / std::max(1, height - 1));
				dst[x * 4 + 2] = (uint8)(((x / 32) ^ (y / 32)) & 1 ? 0x20 : 0xff);
				dst[x * 4 + 3] = 0xff;
			}
		}
		else
		{
			memcpy(dst, src, (size_t)width * sizeof(uint32));
		}
	}

	GX2RUnlockSurfaceEx(&mPresentTexture.surface, 0, cpuWriteToGpuReadFlags());
	GX2RInvalidateSurface(&mPresentTexture.surface, 0, cpuWriteToGpuReadFlags());
	GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, mPresentTexture.surface.image, mPresentTexture.surface.imageSize);
	mScreenDirty = false;
}

bool GX2DrawerResources::uploadScreenToCpuColorBuffer()
{
	if (mScreenBitmap.empty())
		return false;

	const Vec2i targetSize = getDrawableSize();
	if (!ensureCpuColorBuffer(targetSize))
		return false;

	GX2DrawDone();
	uint32* dstBase = static_cast<uint32*>(GX2RLockSurfaceEx(&mCpuColorBuffer.surface, 0, GX2R_RESOURCE_USAGE_CPU_WRITE));
	if (nullptr == dstBase)
	{
		RMX_ERROR("GX2Drawer: failed to lock CPU-present color buffer", return false);
	}

	const uint32 pitch = mCpuColorBuffer.surface.pitch;
	const int srcWidth = mScreenBitmap.getWidth();
	const int srcHeight = mScreenBitmap.getHeight();
	const int dstWidth = targetSize.x;
	const int dstHeight = targetSize.y;

	if constexpr (PRESENT_LOGS)
	{
		if (mCpuPresentLogCount < PRESENT_LOG_LIMIT)
		{
			const BitmapSample sample = sampleBitmap(mScreenBitmap);
			RMX_LOG_INFO("GX2Drawer: CPU present upload frame=" << mPresentCount
				<< " screen=" << srcWidth << "x" << srcHeight
				<< " target=" << dstWidth << "x" << dstHeight
				<< " nonBlack=" << sample.nonBlackSamples
				<< " alpha=" << sample.alphaSamples
				<< " rgbNoAlpha=" << sample.rgbWithoutAlphaSamples
				<< " xor=" << rmx::hexString(sample.sampleXor, 8)
				<< " center=" << rmx::hexString(sample.center, 8));
			++mCpuPresentLogCount;
		}
	}

	for (int y = 0; y < dstHeight; ++y)
	{
		uint32* dst = dstBase + (size_t)y * pitch;
		if (FORCE_CPU_PRESENT_PATTERN)
		{
			for (int x = 0; x < dstWidth; ++x)
			{
				const uint32 r = (uint32)((x * 255) / std::max(1, dstWidth - 1));
				const uint32 g = (uint32)((y * 255) / std::max(1, dstHeight - 1));
				const uint32 b = (((x / 48) ^ (y / 48)) & 1) ? 0x20 : 0xff;
				dst[x] = (r << 24) | (g << 16) | (b << 8) | 0xff;
			}
			continue;
		}

		const int srcY = (srcHeight > 0) ? (int)(((uint64)y * (uint64)srcHeight) / (uint64)dstHeight) : 0;
		const uint32* src = mScreenBitmap.getPixelPointer(0, std::min(srcY, srcHeight - 1));
		for (int x = 0; x < dstWidth; ++x)
		{
			const int srcX = (srcWidth > 0) ? (int)(((uint64)x * (uint64)srcWidth) / (uint64)dstWidth) : 0;
			dst[x] = toRGBA8(src[std::min(srcX, srcWidth - 1)]);
		}
	}

	GX2RUnlockSurfaceEx(&mCpuColorBuffer.surface, 0, GX2R_RESOURCE_USAGE_CPU_WRITE);
	GX2RInvalidateSurface(&mCpuColorBuffer.surface, 0, GX2R_RESOURCE_USAGE_CPU_WRITE);
	mScreenDirty = false;
	return true;
}

void GX2DrawerResources::bindState(uint32 targetWidth, uint32 targetHeight, GX2Texture& texture, GX2Sampler& sampler)
{
	if (nullptr != mCurrentColorBuffer)
		GX2SetColorBuffer(mCurrentColorBuffer, GX2_RENDER_TARGET_0);
	GX2SetFetchShader(&mShaderGroup.fetchShader);
	GX2SetVertexShader(mShaderGroup.vertexShader);
	GX2SetPixelShader(mShaderGroup.pixelShader);
	setCafeGLSLUniformBlockShaderMode(mShaderGroup);
	GX2SetStreamOutEnable(FALSE);

	GX2SetViewport(0.0f, 0.0f, (float)targetWidth, (float)targetHeight, 0.0f, 1.0f);
	GX2SetTargetChannelMasks(
		GX2_CHANNEL_MASK_RGBA,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0);
	GX2SetDepthOnlyControl(FALSE, FALSE, GX2_COMPARE_FUNC_ALWAYS);
	GX2SetCullOnlyControl(GX2_FRONT_FACE_CCW, FALSE, FALSE);
	GX2SetAlphaTest(FALSE, GX2_COMPARE_FUNC_ALWAYS, 0.0f);

	GX2SetPixelTexture(&texture, mSamplerLocation);
	GX2SetPixelSampler(&sampler, mSamplerLocation);
	setPixelUniformColors(Color::WHITE, Color::TRANSPARENT);
}

void GX2DrawerResources::bindColorState(uint32 targetWidth, uint32 targetHeight)
{
	if (nullptr != mCurrentColorBuffer)
		GX2SetColorBuffer(mCurrentColorBuffer, GX2_RENDER_TARGET_0);
	GX2SetFetchShader(&mColorShaderGroup.fetchShader);
	GX2SetVertexShader(mColorShaderGroup.vertexShader);
	GX2SetPixelShader(mColorShaderGroup.pixelShader);
	setCafeGLSLUniformBlockShaderMode(mColorShaderGroup);
	GX2SetStreamOutEnable(FALSE);

	GX2SetViewport(0.0f, 0.0f, (float)targetWidth, (float)targetHeight, 0.0f, 1.0f);
	GX2SetTargetChannelMasks(
		GX2_CHANNEL_MASK_RGBA,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0);
	GX2SetDepthOnlyControl(FALSE, FALSE, GX2_COMPARE_FUNC_ALWAYS);
	GX2SetCullOnlyControl(GX2_FRONT_FACE_CCW, FALSE, FALSE);
	GX2SetAlphaTest(FALSE, GX2_COMPARE_FUNC_ALWAYS, 0.0f);
}

void GX2DrawerResources::drawTextureToCurrentTarget(GX2Texture& texture, uint32 targetWidth, uint32 targetHeight, const Recti* targetRect)
{
	if (!mShaderReady || nullptr == mVertexBuffer || nullptr == texture.surface.image)
		return;

	bindState(targetWidth, targetHeight, texture, getSampler(SamplingMode::POINT, TextureWrapMode::CLAMP));
	setPixelUniformColors(Color::WHITE, Color::TRANSPARENT);
	mCurrentBlendMode = BlendMode::OPAQUE;
	applyBlendMode();
	applyFullTargetScissor(targetWidth, targetHeight);

	PresentVertex* vertices = mVertexBuffer;
	if (nullptr != targetRect)
	{
		vertices = allocateVertices(PRESENT_VERTEX_COUNT);
		if (nullptr == vertices)
			return;
		fillTargetRectVertices(vertices, *targetRect, targetWidth, targetHeight);
		DCFlushRange(vertices, sizeof(PresentVertex) * PRESENT_VERTEX_COUNT);
		GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, vertices, sizeof(PresentVertex) * PRESENT_VERTEX_COUNT);
	}

	GX2SetAttribBuffer(0, sizeof(PresentVertex) * PRESENT_VERTEX_COUNT, sizeof(PresentVertex), vertices);
	GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, PRESENT_VERTEX_COUNT, 0, 1);
}

void GX2DrawerResources::drawToCurrentTarget(uint32 targetWidth, uint32 targetHeight)
{
	drawTextureToCurrentTarget(mPresentTexture, targetWidth, targetHeight);
}

bool GX2DrawerResources::drawNativeTargetToScanout(GX2ColorBuffer& scanoutColorBuffer, Vec2i& scanoutColorBufferSize, const Vec2i& scanoutSize, const char* label)
{
	if (scanoutSize.x <= 0 || scanoutSize.y <= 0 || nullptr == mCpuColorBuffer.surface.image)
		return false;
	if (!ensureScanoutColorBuffer(scanoutColorBuffer, scanoutColorBufferSize, scanoutSize, label))
		return false;
	const Vec2i nativeSize((int)mCpuColorBuffer.surface.width, (int)mCpuColorBuffer.surface.height);
	if (!ensureNativeResolveColorBuffer(nativeSize))
		return false;

	GX2CopySurface(&mCpuColorBuffer.surface, 0, 0, &mNativeResolveColorBuffer.surface, 0, 0);
	GX2Flush();
	GX2DrawDone();
	invalidateSurfaceAfterColorWrite(mNativeResolveColorBuffer.surface);
	if (mResolvePresentLogCount < 4)
	{
		RMX_LOG_INFO("GX2Drawer: resolved native target for " << label << " upscale source "
			<< nativeSize.x << "x" << nativeSize.y << " -> " << scanoutSize.x << "x" << scanoutSize.y);
		++mResolvePresentLogCount;
	}
	initializeTextureViewFromColorBuffer(mNativeColorTextureView, mNativeResolveColorBuffer);
	mCurrentColorBuffer = &scanoutColorBuffer;
	GX2SetColorBuffer(&scanoutColorBuffer, GX2_RENDER_TARGET_0);
	GX2ClearColor(&scanoutColorBuffer, 0.0f, 0.0f, 0.0f, 1.0f);
	const Recti presentRect = getConfiguredScanoutRect(mNativeDrawableSize, scanoutSize);
	drawTextureToCurrentTarget(mNativeColorTextureView, scanoutColorBuffer.surface.width, scanoutColorBuffer.surface.height, &presentRect);
	GX2Flush();
	invalidateSurfaceAfterColorWrite(scanoutColorBuffer.surface);
	return true;
}

void GX2DrawerResources::present()
{
	if (!mSetupSuccessful)
		return;

	syncProcUIForegroundState();

	if (!mWindowTargetBound)
	{
		if (mScreenBitmap.empty())
		{
			finishFrame();
			return;
		}
		uploadScreenTexture();

		if constexpr (!USE_WHB_PRESENT)
		{
			const Vec2i targetSize = getDrawableSize();
			if (!ensureCpuColorBuffer(targetSize))
			{
				finishFrame();
				return;
			}
		}
	}

	GX2ColorBuffer* drcColorBuffer = nullptr;
	GX2ColorBuffer* tvColorBuffer = nullptr;
	if constexpr (USE_WHB_PRESENT)
	{
		drcColorBuffer = WHBGfxGetDRCColourBuffer();
		tvColorBuffer = WHBGfxGetTVColourBuffer();
	}
	if constexpr (ENABLE_GX2_DRAWER_DIAGNOSTICS)
	{
		if (mPresentCount < 8)
		{
			RMX_LOG_INFO("GX2Drawer: present buffers native="
				<< mNativeDrawableSize.x << "x" << mNativeDrawableSize.y
				<< " whb-tv="
				<< (nullptr != tvColorBuffer ? (int)tvColorBuffer->surface.width : 0)
				<< "x" << (nullptr != tvColorBuffer ? (int)tvColorBuffer->surface.height : 0)
				<< " whb-drc=" << (nullptr != drcColorBuffer ? (int)drcColorBuffer->surface.width : 0)
				<< "x" << (nullptr != drcColorBuffer ? (int)drcColorBuffer->surface.height : 0));
		}
	}

	if constexpr (!USE_WHB_PRESENT)
	{
		if (mCpuColorBuffer.surface.width > 0 && mCpuColorBuffer.surface.height > 0)
		{
			const bool cpuPresent = (!mWindowTargetBound && (USE_CPU_COLOR_PRESENT || FORCE_CPU_PRESENT_PATTERN));
			if (nullptr != mNativeContext && !mWindowTargetBound)
			{
				GX2SetContextState(mNativeContext);
			}
			if (cpuPresent)
			{
				if (!uploadScreenToCpuColorBuffer())
				{
					RMX_LOG_WARNING("GX2Drawer: CPU present upload failed");
					finishFrame();
					return;
				}
			}
			else if (!mWindowTargetBound)
			{
				GX2SetColorBuffer(&mCpuColorBuffer, GX2_RENDER_TARGET_0);
				GX2ClearColor(&mCpuColorBuffer, 0.0f, 0.0f, 0.0f, 1.0f);
				if (!FORCE_GPU_PRESENT_CLEAR)
				{
					drawToCurrentTarget(mCpuColorBuffer.surface.width, mCpuColorBuffer.surface.height);
				}
			}
			else if (FORCE_GPU_PRESENT_CLEAR)
			{
				GX2SetColorBuffer(&mCpuColorBuffer, GX2_RENDER_TARGET_0);
				GX2ClearColor(&mCpuColorBuffer, 0.0f, 1.0f, 0.0f, 1.0f);
			}
			if (!cpuPresent)
			{
				GX2Flush();
				if constexpr (WAIT_FOR_GPU_BEFORE_SCAN_COPY)
				{
					GX2DrawDone();
				}
				invalidateSurfaceAfterColorWrite(mCpuColorBuffer.surface);
			}
			const bool tvScanoutReady = (mTvScanoutSize.x > 0 && mTvScanoutSize.y > 0);
			const bool drcScanoutReady = COPY_DRC_SCANOUT && (nullptr != mDrcScanBuffer && mDrcScanoutSize.x > 0 && mDrcScanoutSize.y > 0);
			if constexpr (ENABLE_GX2_PRESENT_MODE_LOGS)
			{
				if (mPresentModeLogCount < 6)
				{
					RMX_LOG_INFO("GX2Drawer: present mode frame=" << mPresentCount
						<< " directNative=" << (USE_DIRECT_NATIVE_SCANOUT ? 1 : 0)
						<< " cpuPresent=" << (cpuPresent ? 1 : 0)
						<< " tvReady=" << (tvScanoutReady ? 1 : 0)
						<< " drcReady=" << (drcScanoutReady ? 1 : 0)
						<< " native=" << mCpuColorBuffer.surface.width << "x" << mCpuColorBuffer.surface.height
						<< " tv=" << mTvScanoutSize.x << "x" << mTvScanoutSize.y
						<< " drc=" << mDrcScanoutSize.x << "x" << mDrcScanoutSize.y);
					++mPresentModeLogCount;
				}
			}
			if constexpr (PRESENT_LOGS)
			{
				if (mPresentLogCount < PRESENT_LOG_LIMIT)
				{
					RMX_LOG_INFO("GX2Drawer: present frame=" << mPresentCount
						<< " cpuPresent=" << cpuPresent
						<< " windowTarget=" << mWindowTargetBound
						<< " colorBuffer=" << mCpuColorBuffer.surface.width << "x" << mCpuColorBuffer.surface.height
						<< " tvScanout=" << tvScanoutReady
						<< " drcScanout=" << drcScanoutReady
						<< " pitch=" << mCpuColorBuffer.surface.pitch
						<< " tvScan=" << (nullptr != mTvScanBuffer)
						<< " drcScan=" << (nullptr != mDrcScanBuffer));
					++mPresentLogCount;
				}
			}
			GX2ColorBuffer* tvSourceBuffer = &mCpuColorBuffer;
			if constexpr (USE_DIRECT_NATIVE_SCANOUT)
			{
				if (!cpuPresent && mWindowTargetBound && tvScanoutReady)
				{
					if (drawNativeTargetToScanout(mTvScanoutColorBuffer, mTvScanoutColorBufferSize, mTvScanoutSize, "tv"))
					{
						tvSourceBuffer = &mTvScanoutColorBuffer;
					}
				}
			}
			GX2SetTVScale(tvSourceBuffer->surface.width, tvSourceBuffer->surface.height);
			GX2CopyColorBufferToScanBuffer(tvSourceBuffer, GX2_SCAN_TARGET_TV);
			if (drcScanoutReady)
			{
				GX2ColorBuffer* drcSourceBuffer = &mCpuColorBuffer;
				if constexpr (USE_DIRECT_NATIVE_SCANOUT)
				{
					if (!cpuPresent && mWindowTargetBound)
					{
						if (drawNativeTargetToScanout(mDrcScanoutColorBuffer, mDrcScanoutColorBufferSize, mDrcScanoutSize, "drc"))
						{
							drcSourceBuffer = &mDrcScanoutColorBuffer;
						}
					}
				}
				GX2SetDRCScale(drcSourceBuffer->surface.width, drcSourceBuffer->surface.height);
				GX2CopyColorBufferToScanBuffer(drcSourceBuffer, GX2_SCAN_TARGET_DRC);
			}
			GX2Flush();
			GX2SwapScanBuffers();
			GX2SetTVEnable(TRUE);
			if (drcScanoutReady)
			{
				GX2SetDRCEnable(TRUE);
			}
			if constexpr (WAIT_FOR_SCAN_FLIP)
			{
				GX2WaitForFlip();
			}
			++mPresentCount;
			finishFrame();
			return;
		}
	}

	if (nullptr != tvColorBuffer)
	{
		GX2SetTVScale(tvColorBuffer->surface.width, tvColorBuffer->surface.height);
	}
	if (nullptr != drcColorBuffer)
	{
		GX2SetDRCScale(drcColorBuffer->surface.width, drcColorBuffer->surface.height);
	}

	WHBGfxBeginRender();
	if (nullptr != drcColorBuffer)
	{
		WHBGfxBeginRenderDRC();
		WHBGfxClearColor(0.0f, 0.0f, 0.0f, 1.0f);
		drawToCurrentTarget(drcColorBuffer->surface.width, drcColorBuffer->surface.height);
		WHBGfxFinishRenderDRC();
	}
	if (nullptr != tvColorBuffer)
	{
		WHBGfxBeginRenderTV();
		WHBGfxClearColor(0.0f, 0.0f, 0.0f, 1.0f);
		drawToCurrentTarget(tvColorBuffer->surface.width, tvColorBuffer->surface.height);
		WHBGfxFinishRenderTV();
	}
	WHBGfxFinishRender();
	++mPresentCount;
	finishFrame();
}
#endif
#if defined(PLATFORM_WIIU)
using namespace gx2drawer;

bool GX2DrawerResources::submitTextureVertices(GX2Texture& texture, PresentVertex* gpuVertices, uint32 vertexCount, SamplingMode samplingMode, TextureWrapMode wrapMode, const Color& tintColor, const Color& addedColor, bool useSpriteDepth)
{
	if (!mayRenderAnything() || !mShaderReady || nullptr == texture.surface.image || nullptr == gpuVertices || vertexCount == 0)
		return false;

	const uint32 vertexDataSize = (uint32)((size_t)vertexCount * sizeof(PresentVertex));
	DCFlushRange(gpuVertices, vertexDataSize);
	GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, gpuVertices, vertexDataSize);

	bindState(mCurrentColorBuffer->surface.width, mCurrentColorBuffer->surface.height, texture, getSampler(samplingMode, wrapMode));
	setPixelUniformColors(tintColor, addedColor);
	if (useSpriteDepth)
		applySpriteDepthTest();
	applyBlendMode();
	applyScissor();
	GX2SetAttribBuffer(0, vertexDataSize, sizeof(PresentVertex), gpuVertices);
	GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, vertexCount, 0, 1);
	return true;
}

bool GX2DrawerResources::shouldUseAlphaBlendForTexture(bool textureContainsTransparentPixels, const Color& tintColor, const Color& addedColor) const
{
	return textureContainsTransparentPixels || tintColor.a < 0.999f || addedColor.a > 0.001f;
}

bool GX2DrawerResources::drawTextureVertices(GX2Texture& texture, const PresentVertex* cpuVertices, uint32 vertexCount, SamplingMode samplingMode, TextureWrapMode wrapMode, const Color& tintColor, const Color& addedColor, bool useSpriteDepth)
{
	if (nullptr == cpuVertices || vertexCount == 0)
		return false;

	PresentVertex* gpuVertices = allocateVertices(vertexCount);
	if (nullptr == gpuVertices)
		return false;

	memcpy(gpuVertices, cpuVertices, (size_t)vertexCount * sizeof(PresentVertex));
	return submitTextureVertices(texture, gpuVertices, vertexCount, samplingMode, wrapMode, tintColor, addedColor, useSpriteDepth);
}

bool GX2DrawerResources::drawTexturedRect(const Recti& rect, GX2Texture& texture, const Vec2f& uv0, const Vec2f& uv1, SamplingMode samplingMode, TextureWrapMode wrapMode, const Color& tintColor, const Color& addedColor, bool useSpriteDepth, float depth)
{
	PresentVertex vertices[PRESENT_VERTEX_COUNT];
	fillRectVertices(vertices, rect, uv0, uv1, depth);
	return drawTextureVertices(texture, vertices, PRESENT_VERTEX_COUNT, samplingMode, wrapMode, tintColor, addedColor, useSpriteDepth);
}

void GX2DrawerResources::prepareRenderTargetTextureForRead(GX2DrawerTextureImplementation& implementation)
{
	GX2Flush();
	GX2DrawDone();
	invalidateSurfaceAfterColorWrite(implementation.mColorBuffer.surface);
}

GX2Texture* GX2DrawerResources::uploadScratchBitmap(const Bitmap& bitmap)
{
	if (bitmap.empty())
		return nullptr;

	ScratchTextureSlot& slot = mScratchTextures[mScratchTextureCursor % SCRATCH_TEXTURE_RING_SIZE];
	mScratchTextureCursor = (mScratchTextureCursor + 1) % SCRATCH_TEXTURE_RING_SIZE;
	if (slot.mUsedThisFrame)
	{
		GX2DrawDone();
		slot.mUsedThisFrame = false;
	}
	if (slot.mSize != bitmap.getSize() || nullptr == slot.mTexture.surface.image)
	{
		destroyTextureStorage(slot.mTexture, true);
		if (!initializeTextureStorage(slot.mTexture, bitmap.getSize()))
			return nullptr;
		slot.mSize = bitmap.getSize();
	}
	uploadBitmapToTexture(slot.mTexture, bitmap);
	slot.mUsedThisFrame = true;
	return &slot.mTexture;
}

bool GX2DrawerResources::drawScratchBitmap(const Recti& rect, const Bitmap& bitmap, SamplingMode samplingMode, TextureWrapMode wrapMode, const Color& tintColor, const Color& addedColor)
{
	GX2Texture* scratchTexture = uploadScratchBitmap(bitmap);
	if (nullptr == scratchTexture)
		return false;
	const bool containsTransparentPixels = bitmapContainsTransparentPixels(bitmap);
	if constexpr (ENABLE_GX2_DRAWER_DIAGNOSTICS)
	{
		if (mScratchDebugLogCount < 24 || ((mPresentCount % 300) == 0 && mScratchDebugLogCount < 96))
		{
			RMX_LOG_INFO("GX2Drawer: scratch draw rect=" << rect.x << "," << rect.y << " " << rect.width << "x" << rect.height
				<< " blend=" << (int)mCurrentBlendMode
				<< " transparent=" << containsTransparentPixels
				<< " tintA=" << tintColor.a);
			logBitmapSample("GX2Drawer:   scratch bitmap", bitmap);
			++mScratchDebugLogCount;
		}
	}
	const bool result = drawWithTextureAlphaMode(shouldUseAlphaBlendForTexture(containsTransparentPixels, tintColor, addedColor), [&]()
	{
		return drawTexturedRect(rect, *scratchTexture, Vec2f(0.0f, 0.0f), Vec2f(1.0f, 1.0f), samplingMode, wrapMode, tintColor, addedColor);
	});
	return result;
}

bool GX2DrawerResources::drawColoredRect(const Recti& rect, const Color& color)
{
	if (!mayRenderAnything() || !mColorShaderReady)
		return false;

	ColorVertex* gpuVertices = allocateColorVertices(PRESENT_VERTEX_COUNT);
	if (nullptr == gpuVertices)
		return false;

	fillColorRectVertices(gpuVertices, rect, color);
	const uint32 vertexDataSize = sizeof(ColorVertex) * PRESENT_VERTEX_COUNT;
	DCFlushRange(gpuVertices, vertexDataSize);
	GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, gpuVertices, vertexDataSize);

	const BlendMode previousBlendMode = mCurrentBlendMode;
	if (color.a < 0.999f && mCurrentBlendMode == BlendMode::OPAQUE)
	{
		mCurrentBlendMode = BlendMode::ALPHA;
	}

	bindColorState(mCurrentColorBuffer->surface.width, mCurrentColorBuffer->surface.height);
	applyBlendMode();
	applyScissor();
	GX2SetAttribBuffer(0, sizeof(ColorVertex) * PRESENT_VERTEX_COUNT, sizeof(ColorVertex), gpuVertices);
	GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, PRESENT_VERTEX_COUNT, 0, 1);
	mCurrentBlendMode = previousBlendMode;
	return true;
}

bool GX2DrawerResources::drawDrawerTextureRect(const Recti& rect, DrawerTexture& texture, const Color& tintColor, const Color& addedColor, const Vec2f& uv0, const Vec2f& uv1, bool useSpriteDepth, float depth, bool allowOpaqueAlphaPromotion)
{
	GX2DrawerTextureImplementation* implementation = texture.getImplementation<GX2DrawerTextureImplementation>();
	if (nullptr == implementation)
		return false;

	const bool logGamePresentDraw = texture.getWidth() == (int)NATIVE_GAME_RENDER_WIDTH
		&& texture.getHeight() == (int)NATIVE_GAME_RENDER_HEIGHT
		&& rect.x == 0 && rect.y == 0
		&& rect.width == (int)NATIVE_GAME_RENDER_WIDTH
		&& rect.height == (int)NATIVE_GAME_RENDER_HEIGHT;
	static uint32 sGamePresentDrawLogCount = 0;
	const bool shouldLogGamePresentDraw = ENABLE_GX2_GAME_PRESENT_DRAW_LOGS && logGamePresentDraw && sGamePresentDrawLogCount < 16;

	if (implementation->mRenderTarget)
	{
		prepareRenderTargetTextureForRead(*implementation);
		const auto drawFunc = [&]()
		{
			return drawTexturedRect(rect, implementation->mTexture, uv0, uv1, mCurrentSamplingMode, mCurrentWrapMode, tintColor, addedColor, useSpriteDepth, depth);
		};
		const bool result = allowOpaqueAlphaPromotion
			? drawWithTextureAlphaMode(shouldUseAlphaBlendForTexture(implementation->mContainsTransparentPixels, tintColor, addedColor), drawFunc)
			: drawFunc();
		if (shouldLogGamePresentDraw)
		{
			RMX_LOG_INFO("GX2Drawer: game present render-target draw"
				<< " result=" << (result ? 1 : 0)
				<< " change=" << implementation->mChangeCounter
				<< " transparent=" << (implementation->mContainsTransparentPixels ? 1 : 0)
				<< " blend=" << (int)mCurrentBlendMode
				<< " depth=" << (useSpriteDepth ? 1 : 0)
				<< " viewport=" << mCurrentViewport.x << "," << mCurrentViewport.y << " " << mCurrentViewport.width << "x" << mCurrentViewport.height
				<< " mapped=" << mCurrentViewportTargetRect.x << "," << mCurrentViewportTargetRect.y << " " << mCurrentViewportTargetRect.width << "x" << mCurrentViewportTargetRect.height
				<< " scissorInvalid=" << (mInvalidScissorRegion ? 1 : 0));
			++sGamePresentDrawLogCount;
		}
		return result;
	}

	if (nullptr == implementation->mTexture.surface.image && !texture.getBitmap().empty())
	{
		implementation->updateFromBitmap(texture.getBitmap());
	}
	if (nullptr == implementation->mTexture.surface.image)
		return false;

	const auto drawFunc = [&]()
	{
		return drawTexturedRect(rect, implementation->mTexture, uv0, uv1, mCurrentSamplingMode, mCurrentWrapMode, tintColor, addedColor, useSpriteDepth, depth);
	};
	const bool result = allowOpaqueAlphaPromotion
		? drawWithTextureAlphaMode(shouldUseAlphaBlendForTexture(implementation->mContainsTransparentPixels, tintColor, addedColor), drawFunc)
		: drawFunc();
	if (shouldLogGamePresentDraw)
	{
		RMX_LOG_INFO("GX2Drawer: game present bitmap draw"
			<< " result=" << (result ? 1 : 0)
			<< " image=" << (nullptr != implementation->mTexture.surface.image ? 1 : 0)
			<< " pitch=" << implementation->mTexture.surface.pitch
			<< " bytes=" << implementation->mTexture.surface.imageSize
			<< " change=" << implementation->mChangeCounter
			<< " transparent=" << (implementation->mContainsTransparentPixels ? 1 : 0)
			<< " blend=" << (int)mCurrentBlendMode
			<< " depth=" << (useSpriteDepth ? 1 : 0)
			<< " viewport=" << mCurrentViewport.x << "," << mCurrentViewport.y << " " << mCurrentViewport.width << "x" << mCurrentViewport.height
			<< " mapped=" << mCurrentViewportTargetRect.x << "," << mCurrentViewportTargetRect.y << " " << mCurrentViewportTargetRect.width << "x" << mCurrentViewportTargetRect.height
			<< " scissorInvalid=" << (mInvalidScissorRegion ? 1 : 0));
		++sGamePresentDrawLogCount;
	}
	return result;
}

bool GX2DrawerResources::drawMesh(const MeshDrawCommand& dc)
{
	if (dc.mTriangles.empty() || nullptr == dc.mTexture)
		return false;
	GX2DrawerTextureImplementation* implementation = dc.mTexture->getImplementation<GX2DrawerTextureImplementation>();
	if (nullptr == implementation || nullptr == implementation->mTexture.surface.image)
		return false;

	if (implementation->mRenderTarget)
	{
		prepareRenderTargetTextureForRead(*implementation);
	}

	PresentVertex* vertices = allocateVertices((uint32)dc.mTriangles.size());
	if (nullptr == vertices)
		return false;

	for (size_t i = 0; i < dc.mTriangles.size(); ++i)
	{
		const DrawerMeshVertex& src = dc.mTriangles[i];
		vertices[i] = makePresentVertex(toClipX(src.mPosition.x), toClipY(src.mPosition.y), src.mTexcoords.x, src.mTexcoords.y);
	}
	return drawWithTextureAlphaMode(shouldUseAlphaBlendForTexture(implementation->mContainsTransparentPixels, dc.mTintColor, dc.mAddedColor), [&]()
	{
		return submitTextureVertices(implementation->mTexture, vertices, (uint32)dc.mTriangles.size(), mCurrentSamplingMode, mCurrentWrapMode, dc.mTintColor, dc.mAddedColor);
	});
}

bool GX2DrawerResources::drawGX2TextureSprite(const GX2TextureSpriteDrawCommand& dc)
{
	if (nullptr == dc.mTexture)
		return false;

	if (!dc.mUseMesh)
	{
		if (dc.mRect.empty())
			return false;
		return drawDrawerTextureRect(dc.mRect, *dc.mTexture, dc.mTintColor, dc.mAddedColor, Vec2f(0.0f, 0.0f), Vec2f(1.0f, 1.0f), true, spriteDepth(dc.mPriorityFlag), false);
	}

	if (dc.mTriangles.empty())
		return false;

	GX2DrawerTextureImplementation* implementation = dc.mTexture->getImplementation<GX2DrawerTextureImplementation>();
	if (nullptr == implementation)
	{
		dc.mTexture->ensureValidity();
		implementation = dc.mTexture->getImplementation<GX2DrawerTextureImplementation>();
	}
	if (nullptr == implementation)
		return false;

	if (implementation->mRenderTarget)
	{
		prepareRenderTargetTextureForRead(*implementation);
	}
	else if (nullptr == implementation->mTexture.surface.image && !dc.mTexture->getBitmap().empty())
	{
		implementation->updateFromBitmap(dc.mTexture->getBitmap());
	}
	if (nullptr == implementation->mTexture.surface.image)
		return false;

	PresentVertex* vertices = allocateVertices((uint32)dc.mTriangles.size());
	if (nullptr == vertices)
		return false;

	for (size_t i = 0; i < dc.mTriangles.size(); ++i)
	{
		const DrawerMeshVertex& src = dc.mTriangles[i];
		vertices[i] = makePresentVertex(toClipX(src.mPosition.x), toClipY(src.mPosition.y), src.mTexcoords.x, src.mTexcoords.y, spriteDepth(dc.mPriorityFlag));
	}

	return submitTextureVertices(implementation->mTexture, vertices, (uint32)dc.mTriangles.size(), mCurrentSamplingMode, mCurrentWrapMode, dc.mTintColor, dc.mAddedColor, true);
}

bool GX2DrawerResources::drawMeshVertexColor(const MeshVertexColorDrawCommand& dc)
{
	if (dc.mTriangles.empty() || !mayRenderAnything() || !mColorShaderReady)
		return false;

	ColorVertex* gpuVertices = allocateColorVertices((uint32)dc.mTriangles.size());
	if (nullptr == gpuVertices)
		return false;

	for (size_t i = 0; i < dc.mTriangles.size(); ++i)
	{
		const DrawerMeshVertex_P2_C4& src = dc.mTriangles[i];
		gpuVertices[i] =
		{
			toClipX(src.mPosition.x),
			toClipY(src.mPosition.y),
			0.5f,
			src.mColor.r,
			src.mColor.g,
			src.mColor.b,
			src.mColor.a
		};
	}
	const uint32 vertexDataSize = (uint32)((size_t)dc.mTriangles.size() * sizeof(ColorVertex));
	DCFlushRange(gpuVertices, vertexDataSize);
	GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, gpuVertices, vertexDataSize);

	bindColorState(mCurrentColorBuffer->surface.width, mCurrentColorBuffer->surface.height);
	applyBlendMode();
	applyScissor();
	GX2SetAttribBuffer(0, vertexDataSize, sizeof(ColorVertex), gpuVertices);
	GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, (uint32)dc.mTriangles.size(), 0, 1);
	return true;
}

GX2Texture* GX2DrawerResources::getNativeTexture(DrawerTexture& texture)
{
	GX2DrawerTextureImplementation* implementation = texture.getImplementation<GX2DrawerTextureImplementation>();
	if (nullptr == implementation)
	{
		texture.ensureValidity();
		implementation = texture.getImplementation<GX2DrawerTextureImplementation>();
	}
	if (nullptr == implementation)
		return nullptr;
	if (nullptr == implementation->mTexture.surface.image && !texture.getBitmap().empty())
	{
		implementation->updateFromBitmap(texture.getBitmap());
	}
	return (nullptr != implementation->mTexture.surface.image) ? &implementation->mTexture : nullptr;
}

void GX2DrawerResources::bindBlurState(uint32 targetWidth, uint32 targetHeight, GX2Texture& texture)
{
	if (nullptr != mCurrentColorBuffer)
		GX2SetColorBuffer(mCurrentColorBuffer, GX2_RENDER_TARGET_0);
	GX2SetFetchShader(&mBlurShaderGroup.fetchShader);
	GX2SetVertexShader(mBlurShaderGroup.vertexShader);
	GX2SetPixelShader(mBlurShaderGroup.pixelShader);
	setCafeGLSLUniformBlockShaderMode(mBlurShaderGroup);
	GX2SetStreamOutEnable(FALSE);

	GX2SetViewport(0.0f, 0.0f, (float)targetWidth, (float)targetHeight, 0.0f, 1.0f);
	GX2SetTargetChannelMasks(
		GX2_CHANNEL_MASK_RGBA,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0);
	applyDepthDisabled();
	GX2SetCullOnlyControl(GX2_FRONT_FACE_CCW, FALSE, FALSE);
	GX2SetAlphaTest(FALSE, GX2_COMPARE_FUNC_ALWAYS, 0.0f);

	GX2Sampler& sampler = getSampler(SamplingMode::POINT, TextureWrapMode::CLAMP);
	GX2SetPixelTexture(&texture, mBlurSamplerLocation);
	GX2SetPixelSampler(&sampler, mBlurSamplerLocation);
}

bool GX2DrawerResources::drawGX2Blur(const GX2BlurDrawCommand& dc)
{
	if (nullptr == dc.mProcessingTexture || !mayRenderAnything() || !mBlurShaderReady || nullptr == mVertexBuffer)
		return false;

	GX2DrawerTextureImplementation* implementation = dc.mProcessingTexture->getImplementation<GX2DrawerTextureImplementation>();
	if (nullptr != implementation && implementation->mRenderTarget)
	{
		prepareRenderTargetTextureForRead(*implementation);
	}

	GX2Texture* texture = getNativeTexture(*dc.mProcessingTexture);
	if (nullptr == texture || nullptr == texture->surface.image || dc.mResolution.x <= 0 || dc.mResolution.y <= 0)
		return false;

	bindBlurState(mCurrentColorBuffer->surface.width, mCurrentColorBuffer->surface.height, *texture);
	setBlurUniforms(
		Vec4f(1.0f / (float)dc.mResolution.x, 1.0f / (float)dc.mResolution.y, 0.0f, 0.0f),
		dc.mKernel);
	const BlendMode previousBlendMode = mCurrentBlendMode;
	mCurrentBlendMode = BlendMode::OPAQUE;
	applyBlendMode();
	applyScissor();
	GX2SetAttribBuffer(0, sizeof(PresentVertex) * PRESENT_VERTEX_COUNT, sizeof(PresentVertex), mVertexBuffer);
	GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, PRESENT_VERTEX_COUNT, 0, 1);
	mCurrentBlendMode = previousBlendMode;
	invalidateSurfaceAfterColorWrite(mCurrentColorBuffer->surface);
	return true;
}
#endif
#if defined(PLATFORM_WIIU)
using namespace gx2drawer;

bool GX2DrawerResources::drawComponentSpriteRect(const Recti& rect, const SpriteCollection::Item& item, const Color& tintColor)
{
	DrawerTexture* texture = mSpriteTextureManager.getComponentSpriteTexture(item);
	if (nullptr == texture)
		return false;
	return drawDrawerTextureRect(rect, *texture, tintColor, Color::TRANSPARENT, Vec2f(0.0f, 0.0f), Vec2f(1.0f, 1.0f));
}

bool GX2DrawerResources::drawPaletteSpriteRect(const Recti& rect, const SpriteCollection::Item& item, const PaletteBase& palette, const Color& tintColor)
{
	DrawerTexture* texture = mSpriteTextureManager.getPaletteSpriteTexture(item, palette);
	if (nullptr == texture)
		return false;
	return drawDrawerTextureRect(rect, *texture, tintColor, Color::TRANSPARENT, Vec2f(0.0f, 0.0f), Vec2f(1.0f, 1.0f));
}

void GX2DrawerResources::destroyCachedTextTexture(CachedTextTexture& cached)
{
	destroyTextureStorage(cached.mTexture, true);
	cached.mSize.clear();
	cached.mInnerRect = Recti();
	cached.mContainsTransparentPixels = false;
}

GX2DrawerResources::CachedGlyphTexture* GX2DrawerResources::getCachedGlyphTexture(Font& font, const Font::TypeInfo& typeInfo)
{
	if (nullptr == typeInfo.mBitmap)
		return nullptr;

	CachedGlyphKey key;
	key.mFontPtr = (uintptr_t)&font;
	key.mFontChangeCounter = font.getChangeCounter();
	key.mCharacter = typeInfo.mUnicode;

	auto it = mGlyphTextures.find(key);
	if (it == mGlyphTextures.end())
	{
		it = mGlyphTextures.emplace(std::piecewise_construct, std::forward_as_tuple(key), std::forward_as_tuple()).first;
		CachedGlyphTexture& cached = it->second;
		Font::CharacterInfo& characterInfo = font.applyEffects(typeInfo);
		if (characterInfo.mCachedBitmap.empty() || !initializeTextureStorage(cached.mTexture, characterInfo.mCachedBitmap.getSize()))
		{
			mGlyphTextures.erase(it);
			return nullptr;
		}
		uploadBitmapToTexture(cached.mTexture, characterInfo.mCachedBitmap);
		cached.mSize = characterInfo.mCachedBitmap.getSize();
		cached.mBorderLeft = characterInfo.mBorderLeft;
		cached.mBorderTop = characterInfo.mBorderTop;
		cached.mContainsTransparentPixels = bitmapContainsTransparentPixels(characterInfo.mCachedBitmap);
	}

	CachedGlyphTexture& cached = it->second;
	cached.mLastUsedFrame = mPresentCount;
	return &cached;
}

void GX2DrawerResources::destroyCachedGlyphTexture(CachedGlyphTexture& cached)
{
	destroyTextureStorage(cached.mTexture, true);
	cached.mSize.clear();
	cached.mBorderLeft = 0;
	cached.mBorderTop = 0;
	cached.mContainsTransparentPixels = false;
}

void GX2DrawerResources::cleanupTextTextureCache()
{
	if ((int32)(mPresentCount - mNextTextCacheCleanupFrame) < 0 && mTextTextures.size() <= TEXT_TEXTURE_CACHE_LIMIT && mGlyphTextures.size() <= TEXT_TEXTURE_CACHE_LIMIT)
		return;

	for (auto it = mTextTextures.begin(); it != mTextTextures.end(); )
	{
		if ((uint32)(mPresentCount - it->second.mLastUsedFrame) > TEXT_TEXTURE_CACHE_KEEP_FRAMES)
		{
			destroyCachedTextTexture(it->second);
			it = mTextTextures.erase(it);
		}
		else
		{
			++it;
		}
	}

	while (mTextTextures.size() > TEXT_TEXTURE_CACHE_LIMIT)
	{
		auto oldest = mTextTextures.begin();
		for (auto it = std::next(mTextTextures.begin()); it != mTextTextures.end(); ++it)
		{
			if ((uint32)(mPresentCount - it->second.mLastUsedFrame) > (uint32)(mPresentCount - oldest->second.mLastUsedFrame))
				oldest = it;
		}
		destroyCachedTextTexture(oldest->second);
		mTextTextures.erase(oldest);
	}

	for (auto it = mGlyphTextures.begin(); it != mGlyphTextures.end(); )
	{
		if ((uint32)(mPresentCount - it->second.mLastUsedFrame) > TEXT_TEXTURE_CACHE_KEEP_FRAMES)
		{
			destroyCachedGlyphTexture(it->second);
			it = mGlyphTextures.erase(it);
		}
		else
		{
			++it;
		}
	}

	while (mGlyphTextures.size() > TEXT_TEXTURE_CACHE_LIMIT)
	{
		auto oldest = mGlyphTextures.begin();
		for (auto it = std::next(mGlyphTextures.begin()); it != mGlyphTextures.end(); ++it)
		{
			if ((uint32)(mPresentCount - it->second.mLastUsedFrame) > (uint32)(mPresentCount - oldest->second.mLastUsedFrame))
				oldest = it;
		}
		destroyCachedGlyphTexture(oldest->second);
		mGlyphTextures.erase(oldest);
	}

	mNextTextCacheCleanupFrame = mPresentCount + TEXT_TEXTURE_CACHE_CLEANUP_INTERVAL;
}

bool GX2DrawerResources::drawSprite(const SpriteDrawCommand& sc)
{
	const SpriteCollection::Item* item = SpriteCollection::instance().getSprite(sc.mSpriteKey);
	if (nullptr == item || nullptr == item->mSprite)
		return false;

	SpriteBase& sprite = *item->mSprite;
	Vec2i offset = sprite.mOffset;
	Vec2i size = sprite.getSize();
	if (sc.mScale.x != 1.0f || sc.mScale.y != 1.0f)
	{
		offset.x = roundToInt((float)offset.x * sc.mScale.x);
		offset.y = roundToInt((float)offset.y * sc.mScale.y);
		size.x = roundToInt((float)size.x * sc.mScale.x);
		size.y = roundToInt((float)size.y * sc.mScale.y);
	}
	const Recti targetRect(sc.mPosition + offset, size);

	if (item->mUsesComponentSprite)
	{
		return drawComponentSpriteRect(targetRect, *item, sc.mTintColor);
	}

	const PaletteBase* palette = PaletteCollection::instance().getPalette(sc.mPaletteKey, 0);
	return (nullptr != palette) ? drawPaletteSpriteRect(targetRect, *item, *palette, sc.mTintColor) : false;
}

bool GX2DrawerResources::drawSpriteRect(const SpriteRectDrawCommand& sc)
{
	const SpriteCollection::Item* item = SpriteCollection::instance().getSprite(sc.mSpriteKey);
	if (nullptr == item || nullptr == item->mSprite || !item->mUsesComponentSprite)
		return false;
	return drawComponentSpriteRect(sc.mRect, *item, sc.mTintColor);
}
#endif
#if defined(PLATFORM_WIIU)
using namespace gx2drawer;

PresentVertex* GX2DrawerResources::allocateVertices(uint32 count)
{
	return allocateDynamicVertices<PresentVertex>(count);
}

ColorVertex* GX2DrawerResources::allocateColorVertices(uint32 count)
{
	return allocateDynamicVertices<ColorVertex>(count);
}

PlaneVertex* GX2DrawerResources::allocatePlaneVertices(uint32 count)
{
	return allocateDynamicVertices<PlaneVertex>(count);
}

float GX2DrawerResources::toClipX(float x) const
{
	return mPixelToViewSpaceTransform.x + x * mPixelToViewSpaceTransform.z;
}

float GX2DrawerResources::toClipY(float y) const
{
	return mPixelToViewSpaceTransform.y + y * mPixelToViewSpaceTransform.w;
}

void GX2DrawerResources::fillRectVertices(PresentVertex* vertices, const Recti& rect, const Vec2f& uv0, const Vec2f& uv1, float depth) const
{
	const float x0 = toClipX((float)rect.x);
	const float x1 = toClipX((float)(rect.x + rect.width));
	const float y0 = toClipY((float)rect.y);
	const float y1 = toClipY((float)(rect.y + rect.height));

	vertices[0] = makePresentVertex(x0, y0, uv0.x, uv0.y, depth);
	vertices[1] = makePresentVertex(x0, y1, uv0.x, uv1.y, depth);
	vertices[2] = makePresentVertex(x1, y1, uv1.x, uv1.y, depth);
	vertices[3] = makePresentVertex(x1, y1, uv1.x, uv1.y, depth);
	vertices[4] = makePresentVertex(x1, y0, uv1.x, uv0.y, depth);
	vertices[5] = makePresentVertex(x0, y0, uv0.x, uv0.y, depth);
}

void GX2DrawerResources::fillTargetRectVertices(PresentVertex* vertices, const Recti& rect, uint32 targetWidth, uint32 targetHeight) const
{
	const float invWidth = 1.0f / (float)std::max<uint32>(1, targetWidth);
	const float invHeight = 1.0f / (float)std::max<uint32>(1, targetHeight);
	const float x0 = -1.0f + 2.0f * (float)rect.x * invWidth;
	const float x1 = -1.0f + 2.0f * (float)(rect.x + rect.width) * invWidth;
	const float y0 = 1.0f - 2.0f * (float)rect.y * invHeight;
	const float y1 = 1.0f - 2.0f * (float)(rect.y + rect.height) * invHeight;

	vertices[0] = makePresentVertex(x0, y1, 0.0f, 1.0f);
	vertices[1] = makePresentVertex(x1, y1, 1.0f, 1.0f);
	vertices[2] = makePresentVertex(x0, y0, 0.0f, 0.0f);
	vertices[3] = makePresentVertex(x0, y0, 0.0f, 0.0f);
	vertices[4] = makePresentVertex(x1, y1, 1.0f, 1.0f);
	vertices[5] = makePresentVertex(x1, y0, 1.0f, 0.0f);
}

void GX2DrawerResources::fillColorRectVertices(ColorVertex* vertices, const Recti& rect, const Color& color, float depth) const
{
	const float x0 = toClipX((float)rect.x);
	const float x1 = toClipX((float)(rect.x + rect.width));
	const float y0 = toClipY((float)rect.y);
	const float y1 = toClipY((float)(rect.y + rect.height));
	const ColorVertex v0 = { x0, y0, depth, color.r, color.g, color.b, color.a };
	const ColorVertex v1 = { x0, y1, depth, color.r, color.g, color.b, color.a };
	const ColorVertex v2 = { x1, y1, depth, color.r, color.g, color.b, color.a };
	const ColorVertex v3 = { x1, y0, depth, color.r, color.g, color.b, color.a };
	vertices[0] = v0;
	vertices[1] = v1;
	vertices[2] = v2;
	vertices[3] = v2;
	vertices[4] = v3;
	vertices[5] = v0;
}

void GX2DrawerResources::fillPlaneVertices(PlaneVertex* vertices, const Recti& rect, float depth) const
{
	const float x0 = toClipX((float)rect.x);
	const float x1 = toClipX((float)(rect.x + rect.width));
	const float y0 = toClipY((float)rect.y);
	const float y1 = toClipY((float)(rect.y + rect.height));
	const float lx0 = (float)rect.x;
	const float lx1 = (float)(rect.x + rect.width);
	const float ly0 = (float)rect.y;
	const float ly1 = (float)(rect.y + rect.height);

	vertices[0] = { x0, y0, depth, lx0, ly0 };
	vertices[1] = { x0, y1, depth, lx0, ly1 };
	vertices[2] = { x1, y1, depth, lx1, ly1 };
	vertices[3] = { x1, y1, depth, lx1, ly1 };
	vertices[4] = { x1, y0, depth, lx1, ly0 };
	vertices[5] = { x0, y0, depth, lx0, ly0 };
}

void GX2DrawerResources::fillPaletteSpriteRectVertices(PaletteSpriteVertex* vertices, const Recti& rect, float depth) const
{
	const float x0 = toClipX((float)rect.x);
	const float x1 = toClipX((float)(rect.x + rect.width));
	const float y0 = toClipY((float)rect.y);
	const float y1 = toClipY((float)(rect.y + rect.height));
	const float sx0 = (float)rect.x;
	const float sx1 = (float)(rect.x + rect.width);
	const float sy0 = (float)rect.y;
	const float sy1 = (float)(rect.y + rect.height);

	vertices[0] = { x0, y0, depth, sx0, sy0, sx0, sy0 };
	vertices[1] = { x0, y1, depth, sx0, sy1, sx0, sy1 };
	vertices[2] = { x1, y1, depth, sx1, sy1, sx1, sy1 };
	vertices[3] = { x1, y1, depth, sx1, sy1, sx1, sy1 };
	vertices[4] = { x1, y0, depth, sx1, sy0, sx1, sy0 };
	vertices[5] = { x0, y0, depth, sx0, sy0, sx0, sy0 };
}

void GX2DrawerResources::fillPaletteSpriteMeshVertices(PaletteSpriteVertex* vertices, const std::vector<DrawerMeshVertex>& triangles, float depth) const
{
	for (size_t i = 0; i < triangles.size(); ++i)
	{
		const DrawerMeshVertex& src = triangles[i];
		vertices[i] =
		{
			toClipX(src.mPosition.x),
			toClipY(src.mPosition.y),
			depth,
			src.mTexcoords.x,
			src.mTexcoords.y,
			src.mPosition.x,
			src.mPosition.y
		};
	}
}

void GX2DrawerResources::setupViewport(const Recti& viewport, bool windowTarget)
{
	mCurrentViewport = viewport;
	const int targetWidth = (nullptr != mCurrentColorBuffer) ? (int)mCurrentColorBuffer->surface.width : viewport.width;
	const int targetHeight = (nullptr != mCurrentColorBuffer) ? (int)mCurrentColorBuffer->surface.height : viewport.height;
	mCurrentViewportTargetRect = Recti(0, 0, targetWidth, targetHeight);
	if (windowTarget && viewport.width > 0 && viewport.height > 0)
	{
#if defined(PLATFORM_WIIU)
		mCurrentViewportTargetRect = Recti(0, 0, targetWidth, targetHeight);
#else
		mCurrentViewportTargetRect = getIntegerFillRect(viewport.getSize(), Vec2i(targetWidth, targetHeight));
#endif
	}

	const float scaleX = (float)mCurrentViewportTargetRect.width / (float)std::max(1, viewport.width);
	const float scaleY = (float)mCurrentViewportTargetRect.height / (float)std::max(1, viewport.height);
	mPixelToViewSpaceTransform.x = -1.0f + 2.0f * ((float)mCurrentViewportTargetRect.x - (float)viewport.x * scaleX) / (float)std::max(1, targetWidth);
	mPixelToViewSpaceTransform.y = 1.0f - 2.0f * ((float)mCurrentViewportTargetRect.y - (float)viewport.y * scaleY) / (float)std::max(1, targetHeight);
	mPixelToViewSpaceTransform.z = 2.0f * scaleX / (float)std::max(1, targetWidth);
	mPixelToViewSpaceTransform.w = -2.0f * scaleY / (float)std::max(1, targetHeight);
}

void GX2DrawerResources::applyScissor()
{
	if (nullptr == mCurrentColorBuffer)
		return;

	Recti scissorRect = mCurrentViewport;
	if (!mScissorStack.empty())
	{
		scissorRect.intersect(mScissorStack.back());
	}
	mInvalidScissorRegion = scissorRect.empty();
	if (mInvalidScissorRegion)
	{
		GX2SetScissor(0, 0, 0, 0);
		return;
	}

	const float scaleX = (float)mCurrentViewportTargetRect.width / (float)std::max(1, mCurrentViewport.width);
	const float scaleY = (float)mCurrentViewportTargetRect.height / (float)std::max(1, mCurrentViewport.height);
	const int x0 = mCurrentViewportTargetRect.x + roundToInt((float)(scissorRect.x - mCurrentViewport.x) * scaleX);
	const int y0 = mCurrentViewportTargetRect.y + roundToInt((float)(scissorRect.y - mCurrentViewport.y) * scaleY);
	const int x1 = mCurrentViewportTargetRect.x + roundToInt((float)(scissorRect.x + scissorRect.width - mCurrentViewport.x) * scaleX);
	const int y1 = mCurrentViewportTargetRect.y + roundToInt((float)(scissorRect.y + scissorRect.height - mCurrentViewport.y) * scaleY);
	const int targetWidth = (int)mCurrentColorBuffer->surface.width;
	const int targetHeight = (int)mCurrentColorBuffer->surface.height;
	const int clippedX0 = clamp(x0, 0, targetWidth);
	const int clippedY0 = clamp(y0, 0, targetHeight);
	const int clippedX1 = clamp(x1, clippedX0, targetWidth);
	const int clippedY1 = clamp(y1, clippedY0, targetHeight);
	GX2SetScissor((uint32)clippedX0, (uint32)clippedY0, (uint32)(clippedX1 - clippedX0), (uint32)(clippedY1 - clippedY0));
}

void GX2DrawerResources::applyFullTargetScissor(uint32 width, uint32 height)
{
	mInvalidScissorRegion = false;
	GX2SetScissor(0, 0, width, height);
}

void GX2DrawerResources::setTargetChannelMask(GX2ChannelMask mask)
{
	GX2SetTargetChannelMasks(
		mask,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0,
		(GX2ChannelMask)0);
}

void GX2DrawerResources::applyDepthDisabled()
{
	GX2SetDepthOnlyControl(FALSE, FALSE, GX2_COMPARE_FUNC_ALWAYS);
}

bool GX2DrawerResources::drawDepthClearRect()
{
	if (nullptr == mCurrentColorBuffer || nullptr == mCurrentDepthBuffer || !mColorShaderReady)
		return false;

	const uint32 width = mCurrentColorBuffer->surface.width;
	const uint32 height = mCurrentColorBuffer->surface.height;
	ColorVertex* gpuVertices = allocateColorVertices(PRESENT_VERTEX_COUNT);
	if (nullptr == gpuVertices)
		return false;

	fillColorRectVertices(gpuVertices, Recti(0, 0, (int)width, (int)height), Color::TRANSPARENT, 0.0f);
	const uint32 vertexDataSize = sizeof(ColorVertex) * PRESENT_VERTEX_COUNT;
	DCFlushRange(gpuVertices, vertexDataSize);
	GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, gpuVertices, vertexDataSize);

	bindColorState(width, height);
	GX2SetDepthBuffer(mCurrentDepthBuffer);
	setTargetChannelMask((GX2ChannelMask)0);
	GX2SetDepthOnlyControl(TRUE, TRUE, GX2_COMPARE_FUNC_ALWAYS);
	applyFullTargetScissor(width, height);
	GX2SetAttribBuffer(0, vertexDataSize, sizeof(ColorVertex), gpuVertices);
	GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, PRESENT_VERTEX_COUNT, 0, 1);

	setTargetChannelMask(GX2_CHANNEL_MASK_RGBA);
	applyDepthDisabled();
	applyScissor();
	applyBlendMode();
	return true;
}

void GX2DrawerResources::applyPriorityPlaneDepthWrite()
{
	if constexpr (!USE_GX2_DEPTH_BUFFER)
	{
		applyDepthDisabled();
		return;
	}
	if (mDepthActiveForTarget && bindDepthBufferForCurrentTarget())
		GX2SetDepthOnlyControl(TRUE, TRUE, GX2_COMPARE_FUNC_ALWAYS);
	else
		applyDepthDisabled();
}

void GX2DrawerResources::applySpriteDepthTest()
{
	if constexpr (!USE_GX2_DEPTH_BUFFER)
	{
		applyDepthDisabled();
		return;
	}
	if (mDepthActiveForTarget && bindDepthBufferForCurrentTarget())
		GX2SetDepthOnlyControl(TRUE, FALSE, GX2_COMPARE_FUNC_GEQUAL);
	else
		applyDepthDisabled();
}

void GX2DrawerResources::applyBlendMode()
{
	switch (mCurrentBlendMode)
	{
		case BlendMode::OPAQUE:
		{
			GX2SetAlphaTest(FALSE, GX2_COMPARE_FUNC_ALWAYS, 0.0f);
			GX2SetColorControl(GX2_LOGIC_OP_COPY, GX2_BLEND_MASK_ALL_TARGETS, FALSE, TRUE);
			GX2SetBlendControl(GX2_RENDER_TARGET_0, GX2_BLEND_MODE_ONE, GX2_BLEND_MODE_ZERO, GX2_BLEND_COMBINE_MODE_ADD, GX2_DISABLE,
				GX2_BLEND_MODE_ONE, GX2_BLEND_MODE_ZERO, GX2_BLEND_COMBINE_MODE_ADD);
			break;
		}
		case BlendMode::ADDITIVE:
		{
			GX2SetAlphaTest(TRUE, GX2_COMPARE_FUNC_GREATER, 0.0f);
			GX2SetColorControl(GX2_LOGIC_OP_COPY, GX2_BLEND_MASK_ALL_TARGETS, FALSE, TRUE);
			GX2SetBlendControl(GX2_RENDER_TARGET_0, GX2_BLEND_MODE_SRC_ALPHA, GX2_BLEND_MODE_ONE, GX2_BLEND_COMBINE_MODE_ADD, TRUE,
				GX2_BLEND_MODE_ONE, GX2_BLEND_MODE_ZERO, GX2_BLEND_COMBINE_MODE_ADD);
			break;
		}
		case BlendMode::SUBTRACTIVE:
		{
			GX2SetAlphaTest(TRUE, GX2_COMPARE_FUNC_GREATER, 0.0f);
			GX2SetColorControl(GX2_LOGIC_OP_COPY, GX2_BLEND_MASK_ALL_TARGETS, FALSE, TRUE);
			GX2SetBlendControl(GX2_RENDER_TARGET_0, GX2_BLEND_MODE_SRC_ALPHA, GX2_BLEND_MODE_ONE, GX2_BLEND_COMBINE_MODE_REV_SUB, TRUE,
				GX2_BLEND_MODE_ONE, GX2_BLEND_MODE_ZERO, GX2_BLEND_COMBINE_MODE_ADD);
			break;
		}
		case BlendMode::MINIMUM:
		{
			GX2SetAlphaTest(TRUE, GX2_COMPARE_FUNC_GREATER, 0.0f);
			GX2SetColorControl(GX2_LOGIC_OP_COPY, GX2_BLEND_MASK_ALL_TARGETS, FALSE, TRUE);
			GX2SetBlendControl(GX2_RENDER_TARGET_0, GX2_BLEND_MODE_ONE, GX2_BLEND_MODE_ONE, GX2_BLEND_COMBINE_MODE_MIN, TRUE,
				GX2_BLEND_MODE_ONE, GX2_BLEND_MODE_ZERO, GX2_BLEND_COMBINE_MODE_ADD);
			break;
		}
		case BlendMode::MAXIMUM:
		{
			GX2SetAlphaTest(TRUE, GX2_COMPARE_FUNC_GREATER, 0.0f);
			GX2SetColorControl(GX2_LOGIC_OP_COPY, GX2_BLEND_MASK_ALL_TARGETS, FALSE, TRUE);
			GX2SetBlendControl(GX2_RENDER_TARGET_0, GX2_BLEND_MODE_ONE, GX2_BLEND_MODE_ONE, GX2_BLEND_COMBINE_MODE_MAX, TRUE,
				GX2_BLEND_MODE_ONE, GX2_BLEND_MODE_ZERO, GX2_BLEND_COMBINE_MODE_ADD);
			break;
		}
		case BlendMode::MULTIPLICATIVE:
		{
			GX2SetAlphaTest(TRUE, GX2_COMPARE_FUNC_GREATER, 0.0f);
			GX2SetColorControl(GX2_LOGIC_OP_COPY, GX2_BLEND_MASK_ALL_TARGETS, FALSE, TRUE);
			GX2SetBlendControl(GX2_RENDER_TARGET_0, GX2_BLEND_MODE_DST_COLOR, GX2_BLEND_MODE_ZERO, GX2_BLEND_COMBINE_MODE_ADD, TRUE,
				GX2_BLEND_MODE_ONE, GX2_BLEND_MODE_ZERO, GX2_BLEND_COMBINE_MODE_ADD);
			break;
		}
		case BlendMode::ONE_BIT:
		{
			GX2SetAlphaTest(TRUE, GX2_COMPARE_FUNC_GREATER, 0.0f);
			GX2SetColorControl(GX2_LOGIC_OP_COPY, GX2_BLEND_MASK_ALL_TARGETS, FALSE, TRUE);
			GX2SetBlendControl(GX2_RENDER_TARGET_0, GX2_BLEND_MODE_ONE, GX2_BLEND_MODE_ZERO, GX2_BLEND_COMBINE_MODE_ADD, GX2_DISABLE,
				GX2_BLEND_MODE_ONE, GX2_BLEND_MODE_ZERO, GX2_BLEND_COMBINE_MODE_ADD);
			break;
		}
		case BlendMode::ALPHA:
		default:
		{
			GX2SetAlphaTest(TRUE, GX2_COMPARE_FUNC_GREATER, 0.0f);
			GX2SetColorControl(GX2_LOGIC_OP_COPY, GX2_BLEND_MASK_ALL_TARGETS, FALSE, TRUE);
			GX2SetBlendControl(GX2_RENDER_TARGET_0, GX2_BLEND_MODE_SRC_ALPHA, GX2_BLEND_MODE_INV_SRC_ALPHA, GX2_BLEND_COMBINE_MODE_ADD, TRUE,
				GX2_BLEND_MODE_SRC_ALPHA, GX2_BLEND_MODE_INV_SRC_ALPHA, GX2_BLEND_COMBINE_MODE_ADD);
			break;
		}
	}
}

bool GX2DrawerResources::bindColorBuffer(GX2ColorBuffer& colorBuffer, const Recti& viewport, bool windowTarget)
{
	if (nullptr == colorBuffer.surface.image)
		return false;
	if (nullptr != mNativeContext)
	{
		GX2SetContextState(mNativeContext);
	}
	mCurrentColorBuffer = &colorBuffer;
	mDepthActiveForTarget = false;
	GX2SetColorBuffer(&colorBuffer, GX2_RENDER_TARGET_0);
	GX2SetViewport(0.0f, 0.0f, (float)colorBuffer.surface.width, (float)colorBuffer.surface.height, 0.0f, 1.0f);
	setupViewport(viewport, windowTarget);
	mScissorStack.clear();
	applyScissor();
	applyDepthDisabled();
	applyBlendMode();
	return true;
}

bool GX2DrawerResources::bindWindowTarget(const Recti& viewport)
{
	const Vec2i size = mNativeDrawableSize;
	if (!ensureCpuColorBuffer(size))
		return false;
	if (!bindColorBuffer(mCpuColorBuffer, viewport, true))
		return false;
	if (!mWindowTargetCleared)
	{
		GX2ClearColor(&mCpuColorBuffer, 0.0f, 0.0f, 0.0f, 1.0f);
		mWindowTargetCleared = true;
	}
	mWindowTargetBound = true;
	if (FORCE_COLOR_SHADER_TEST_RECT)
	{
		drawColoredRect(Recti(16, 16, 96, 64), Color(1.0f, 0.0f, 0.0f, 1.0f));
	}
	return true;
}

bool GX2DrawerResources::bindRenderTarget(DrawerTexture& texture, const Recti& viewport)
{
	GX2DrawerTextureImplementation* implementation = texture.getImplementation<GX2DrawerTextureImplementation>();
	if (nullptr == implementation)
		return false;
	if (!implementation->mRenderTarget)
	{
		implementation->setupAsRenderTarget(texture.getSize());
	}
	if (nullptr == implementation->mColorBuffer.surface.image)
		return false;
	return bindColorBuffer(implementation->mColorBuffer, viewport, false);
}

bool GX2DrawerResources::mayRenderAnything() const
{
	return nullptr != mCurrentColorBuffer && !mInvalidScissorRegion;
}
#endif
#if defined(PLATFORM_WIIU)
	#include <coreinit/memdefaultheap.h>
	#include <gx2/display.h>
	#include <gx2/event.h>
	#include <proc_ui/procui.h>

namespace gx2drawer
{
	CafeCompiler gCafeCompiler;
	bool gSkipGX2TextureDestroy = false;
	bool gGX2TeardownCanWaitForGpu = true;
	GX2Drawer* gActiveProcUIDrawer = nullptr;

	bool procUIAllowsRendering()
	{
		if (ProcUIIsRunning() && (ProcUIInShutdown() || !ProcUIInForeground()))
			return false;
		return nullptr == FTX::System || FTX::System->isWiiUProcUIRenderAllowed();
	}

	bool isProcUITeardownActive()
	{
		const bool appProcUIActive = nullptr != FTX::System && FTX::System->isWiiUProcUIInitialized();
		const bool appProcUIExiting = nullptr != FTX::System && FTX::System->isWiiUProcUIExitRequested();
		if (appProcUIExiting)
			return false;
		if (appProcUIActive && ProcUIIsRunning() && (ProcUIInShutdown() || !ProcUIInForeground()))
			return true;
		return appProcUIActive && !FTX::System->isWiiUProcUIRenderAllowed();
	}

	void registerProcUIForegroundReleaseHandler(GX2Drawer* drawer, const char* reason)
	{
		if (nullptr == drawer)
			return;

		gActiveProcUIDrawer = drawer;
		if (nullptr != FTX::System)
		{
			const bool changed = FTX::System->setWiiUProcUIForegroundReleaseHandler(&GX2Drawer::releaseForegroundForProcUI);
			static uint32 sRegistrationLogCount = 0;
			if (changed && sRegistrationLogCount < 8)
			{
				RMX_LOG_INFO("GX2Drawer: ProcUI foreground release handler registered (" << reason << ")");
				++sRegistrationLogCount;
			}
		}
	}

	uint32 toGpuLittleEndian32(uint32 value)
	{
		return ((value & 0x000000ffu) << 24)
			| ((value & 0x0000ff00u) << 8)
			| ((value & 0x00ff0000u) >> 8)
			| ((value & 0xff000000u) >> 24);
	}

	uint64 hashCombine64(uint64 seed, uint64 value)
	{
		return seed ^ (value + 0x9e3779b97f4a7c15ull + (seed << 6) + (seed >> 2));
	}

	uint64 hashStringReader(const StringReader& text)
	{
		if (text.mLength == 0)
			return 0;
		if (nullptr != text.mString)
			return rmx::getMurmur2_64((const uint8*)text.mString, text.mLength * sizeof(char));
		return rmx::getMurmur2_64(std::wstring_view(text.mWString, text.mLength));
	}

	void* gx2Alloc(uint32 size, uint32 alignment)
	{
		void* ptr = MEMAllocFromDefaultHeapEx(size, (int32)alignment);
		RMX_CHECK(nullptr != ptr, "GX2Drawer: GPU allocation failed for " << size << " bytes", return nullptr);
		return ptr;
	}

	void gx2Free(void* ptr)
	{
		if (nullptr != ptr)
		{
			MEMFreeToDefaultHeap(ptr);
		}
	}

	void waitForGpuBeforeTeardown()
	{
		if (gGX2TeardownCanWaitForGpu)
		{
			GX2DrawDone();
		}
	}

	GX2RResourceFlags cpuWriteToGpuReadFlags()
	{
		return (GX2RResourceFlags)(GX2R_RESOURCE_USAGE_CPU_WRITE | GX2R_RESOURCE_USAGE_GPU_READ);
	}


	uint32 toRGBA8(uint32 abgr)
	{
		const uint32 r = abgr & 0xff;
		const uint32 g = (abgr >> 8) & 0xff;
		const uint32 b = (abgr >> 16) & 0xff;
		const uint32 a = (abgr >> 24) & 0xff;
		return (r << 24) | (g << 16) | (b << 8) | a;
	}

	PresentVertex makePresentVertex(float x, float y, float u, float v, float depth)
	{
		return { x, y, depth, u, v };
	}

	float spriteDepth(bool priorityFlag)
	{
		return priorityFlag ? 0.75f : 0.5f;
	}

	NativeTVConfig queryNativeTVConfig()
	{
		NativeTVConfig config;
		const GX2TVScanMode scanMode = GX2GetSystemTVScanMode();
		const GX2AspectRatio aspectRatio = GX2GetSystemTVAspectRatio();
		switch (scanMode)
		{
			case GX2_TV_SCAN_MODE_480I:
			case GX2_TV_SCAN_MODE_480P:
			case GX2_TV_SCAN_MODE_576I:
				if (aspectRatio == GX2_ASPECT_RATIO_4_3)
				{
					config.width = 640;
					config.height = 480;
					config.renderMode = GX2_TV_RENDER_MODE_STANDARD_480P;
				}
				else
				{
					config.width = 854;
					config.height = 480;
					config.renderMode = GX2_TV_RENDER_MODE_WIDE_480P;
				}
				break;

			case GX2_TV_SCAN_MODE_720P:
			case GX2_TV_SCAN_MODE_1080I:
			case GX2_TV_SCAN_MODE_1080P:
			default:
				config.width = FALLBACK_TV_WIDTH;
				config.height = FALLBACK_TV_HEIGHT;
				config.renderMode = GX2_TV_RENDER_MODE_WIDE_720P;
				break;
		}
		return config;
	}

	Vec2i getDrawableSize()
	{
		if constexpr (USE_WHB_PRESENT)
		{
			if (FTX::Video.valid() && FTX::Video->getScreenWidth() > 0 && FTX::Video->getScreenHeight() > 0)
			{
				return Vec2i((int)FTX::Video->getScreenWidth(), (int)FTX::Video->getScreenHeight());
			}
		}

		GX2ColorBuffer* tvColorBuffer = WHBGfxGetTVColourBuffer();
		if (nullptr != tvColorBuffer && tvColorBuffer->surface.width > 0 && tvColorBuffer->surface.height > 0)
		{
			return Vec2i((int)tvColorBuffer->surface.width, (int)tvColorBuffer->surface.height);
		}

		if (FTX::Video.valid() && FTX::Video->getScreenWidth() > 0 && FTX::Video->getScreenHeight() > 0)
		{
			return Vec2i((int)FTX::Video->getScreenWidth(), (int)FTX::Video->getScreenHeight());
		}

		return Vec2i((int)FALLBACK_TV_WIDTH, (int)FALLBACK_TV_HEIGHT);
	}

	Recti getLetterBoxRect(const Vec2i& sourceSize, const Vec2i& targetSize)
	{
		if (sourceSize.x <= 0 || sourceSize.y <= 0 || targetSize.x <= 0 || targetSize.y <= 0)
			return Recti(0, 0, targetSize.x, targetSize.y);

		Recti rect(0, 0, targetSize.x, targetSize.y);
		const float sourceAspect = (float)sourceSize.x / (float)sourceSize.y;
		const float targetAspect = (float)targetSize.x / (float)targetSize.y;
		if (targetAspect < sourceAspect)
		{
			const int newHeight = roundToInt((float)targetSize.x / sourceAspect);
			rect.y = (targetSize.y - newHeight) / 2;
			rect.height = newHeight;
		}
		else
		{
			const int newWidth = roundToInt((float)targetSize.y * sourceAspect);
			rect.x = (targetSize.x - newWidth) / 2;
			rect.width = newWidth;
		}
		return rect;
	}

	Recti getIntegerLetterBoxRect(const Vec2i& sourceSize, const Vec2i& targetSize)
	{
		if (sourceSize.x <= 0 || sourceSize.y <= 0 || targetSize.x <= 0 || targetSize.y <= 0)
			return Recti(0, 0, targetSize.x, targetSize.y);

		const int scale = std::min(targetSize.x / sourceSize.x, targetSize.y / sourceSize.y);
		if (scale < 1)
			return getLetterBoxRect(sourceSize, targetSize);

		Recti rect(0, 0, sourceSize.x * scale, sourceSize.y * scale);
		rect.x = (targetSize.x - rect.width) / 2;
		rect.y = (targetSize.y - rect.height) / 2;
		return rect;
	}

	Recti getIntegerFillRect(const Vec2i& sourceSize, const Vec2i& targetSize)
	{
		if (sourceSize.x <= 0 || sourceSize.y <= 0 || targetSize.x <= 0 || targetSize.y <= 0)
			return Recti(0, 0, targetSize.x, targetSize.y);

		const int scaleX = (targetSize.x + sourceSize.x - 1) / sourceSize.x;
		const int scaleY = (targetSize.y + sourceSize.y - 1) / sourceSize.y;
		const int scale = std::max(1, std::max(scaleX, scaleY));

		Recti rect(0, 0, sourceSize.x * scale, sourceSize.y * scale);
		rect.x = (targetSize.x - rect.width) / 2;
		rect.y = (targetSize.y - rect.height) / 2;
		return rect;
	}

	Recti getScaleToFillRect(const Vec2i& sourceSize, const Vec2i& targetSize)
	{
		if (sourceSize.x <= 0 || sourceSize.y <= 0 || targetSize.x <= 0 || targetSize.y <= 0)
			return Recti(0, 0, targetSize.x, targetSize.y);

		Recti rect(0, 0, targetSize.x, targetSize.y);
		const float sourceAspect = (float)sourceSize.x / (float)sourceSize.y;
		const float targetAspect = (float)targetSize.x / (float)targetSize.y;
		if (targetAspect > sourceAspect)
		{
			const int newHeight = roundToInt((float)targetSize.x / sourceAspect);
			rect.y = (targetSize.y - newHeight) / 2;
			rect.height = newHeight;
		}
		else
		{
			const int newWidth = roundToInt((float)targetSize.y * sourceAspect);
			rect.x = (targetSize.x - newWidth) / 2;
			rect.width = newWidth;
		}
		return rect;
	}

	Recti getConfiguredScanoutRect(const Vec2i& sourceSize, const Vec2i& targetSize)
	{
#if defined(PLATFORM_WIIU)
		return getIntegerFillRect(sourceSize, targetSize);
#else
		switch (Configuration::instance().mUpscaling)
		{
			case 1:
				return getIntegerLetterBoxRect(sourceSize, targetSize);
			case 2:
			{
				const Recti fitted = getLetterBoxRect(sourceSize, targetSize);
				return Recti(
					(fitted.x + 0) / 2,
					(fitted.y + 0) / 2,
					(fitted.width + targetSize.x) / 2,
					(fitted.height + targetSize.y) / 2);
			}
			case 3:
				return Recti(0, 0, targetSize.x, targetSize.y);
			case 4:
				return getScaleToFillRect(sourceSize, targetSize);
			case 0:
			default:
				return getLetterBoxRect(sourceSize, targetSize);
		}
#endif
	}
}
#endif
