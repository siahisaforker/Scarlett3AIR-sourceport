/*
*	Part of the Oxygen Engine / Sonic 3 A.I.R. software distribution.
*	Copyright (C) 2026 by siahisaforker
*	Based on original Oxygen Engine work by Eukaryot.
*
*	Published under the GNU GPLv3 open source software license, see license.txt
*	or https://www.gnu.org/licenses/gpl-3.0.en.html
*/

#include "oxygen/pch.h"
#include "oxygen/rendering/gx2/GX2RenderResources.h"

#include "oxygen/rendering/parts/PatternManager.h"
#include "oxygen/rendering/parts/PlaneManager.h"
#include "oxygen/rendering/parts/RenderItem.h"
#include "oxygen/rendering/parts/RenderParts.h"
#include "oxygen/rendering/parts/ScrollOffsetsManager.h"
#include "oxygen/rendering/parts/palette/PaletteManager.h"
#include "oxygen/rendering/sprite/ComponentSprite.h"
#include "oxygen/rendering/sprite/PaletteSprite.h"


namespace
{
	const Vec2i PALETTE_TEXTURE_SIZE(256, (int)(PaletteManager::MAIN_PALETTE_SIZE / 256) * 2);
	const Vec2i PATTERN_CACHE_TEXTURE_SIZE(0x40, 0x800);
	const Vec2i PLANE_PATTERN_TEXTURE_SIZE(128, 128);
	const Vec2i H_SCROLL_TEXTURE_SIZE(0x100, 1);
	const Vec2i V_SCROLL_TEXTURE_SIZE(0x20, 1);
	const Vec2i PLANE_DATA_TEXTURE_SIZE(512, 1024);
	constexpr int PLANE_DATA_PATTERN_Y = 0;
	constexpr int PLANE_DATA_PALETTE_Y = 256;
	constexpr int PLANE_DATA_INDEX_Y = 384;
	constexpr int PLANE_DATA_HSCROLL_Y = 512;
	constexpr int PLANE_DATA_VSCROLL_Y = 520;

	uint32 packDataPixel(uint8 r, uint8 g = 0, uint8 b = 0, uint8 a = 0xff)
	{
		// Keep packed helper data in the same ABGR32 layout as normal Bitmap pixels.
		return (uint32)r | ((uint32)g << 8) | ((uint32)b << 16) | ((uint32)a << 24);
	}

	uint64 hashPointer(uint64 seed, const void* ptr)
	{
		const uint64 value = (uint64)(uintptr_t)ptr;
		return seed ^ (value + 0x9e3779b97f4a7c15ull + (seed << 6) + (seed >> 2));
	}

	void copyPaletteSpriteIndexRows(Bitmap& outBitmap, const PaletteBitmap& source)
	{
		const uint8* src = source.getData();
		for (int y = 0; y < source.getHeight(); ++y)
		{
			uint32* dst = outBitmap.getPixelPointer(0, y);
			for (int x = 0; x < source.getWidth(); ++x)
			{
				dst[x] = packDataPixel(src[x + y * source.getWidth()]);
			}
		}
	}

	void includeDirtyRect(Recti& dirtyRect, const Recti& rect)
	{
		if (rect.empty())
			return;

		if (dirtyRect.empty())
		{
			dirtyRect = rect;
			return;
		}

		const int minX = std::min(dirtyRect.x, rect.x);
		const int minY = std::min(dirtyRect.y, rect.y);
		const int maxX = std::max(dirtyRect.x + dirtyRect.width, rect.x + rect.width);
		const int maxY = std::max(dirtyRect.y + dirtyRect.height, rect.y + rect.height);
		dirtyRect.set(minX, minY, maxX - minX, maxY - minY);
	}

	void appendDirtyRegion(std::vector<Recti>& dirtyRegions, const Recti& rect)
	{
		if (rect.empty())
			return;

		if (!dirtyRegions.empty())
		{
			Recti& last = dirtyRegions.back();
			if (last.x == rect.x && last.width == rect.width && last.y + last.height == rect.y)
			{
				last.height += rect.height;
				return;
			}
			if (last.y == rect.y && last.height == rect.height && last.x + last.width == rect.x)
			{
				last.width += rect.width;
				return;
			}
		}
		dirtyRegions.push_back(rect);
	}

	void includePackedPatternRowRegions(std::vector<Recti>& dirtyRegions, const Bitmap& destination, const std::vector<uint16>& patternIndices)
	{
		const int patternsPerRow = std::max(1, destination.getWidth() / PATTERN_CACHE_TEXTURE_SIZE.x);
		constexpr int patternRowCount = PLANE_DATA_PALETTE_Y - PLANE_DATA_PATTERN_Y;
		std::array<uint32, patternRowCount> rowMasks = {};
		for (uint16 patternIndex : patternIndices)
		{
			const int packedPatternX = patternIndex % patternsPerRow;
			const int packedX = packedPatternX * PATTERN_CACHE_TEXTURE_SIZE.x;
			const int packedY = patternIndex / patternsPerRow;
			if (packedY >= patternRowCount || packedY >= destination.getHeight() || packedX + PATTERN_CACHE_TEXTURE_SIZE.x > destination.getWidth() || packedPatternX >= 32)
				continue;
			rowMasks[packedY] |= 1u << packedPatternX;
		}

		for (int y = 0; y < patternRowCount; ++y)
		{
			const uint32 mask = rowMasks[y];
			if (mask == 0)
				continue;

			int firstPatternX = 0;
			while (firstPatternX < patternsPerRow && (mask & (1u << firstPatternX)) == 0)
				++firstPatternX;
			int lastPatternX = patternsPerRow - 1;
			while (lastPatternX > firstPatternX && (mask & (1u << lastPatternX)) == 0)
				--lastPatternX;
			appendDirtyRegion(dirtyRegions, Recti(firstPatternX * PATTERN_CACHE_TEXTURE_SIZE.x, PLANE_DATA_PATTERN_Y + y, (lastPatternX - firstPatternX + 1) * PATTERN_CACHE_TEXTURE_SIZE.x, 1));
		}
	}

	void uploadBitmapRegions(DrawerTexture& texture, Bitmap& bitmap, const std::vector<Recti>& dirtyRects)
	{
		if (dirtyRects.empty())
			return;

		Bitmap& textureBitmap = texture.accessBitmap();
		if (!texture.isValid() || texture.getSize() != bitmap.getSize() || textureBitmap.getSize() != bitmap.getSize())
		{
			textureBitmap = bitmap;
			texture.bitmapUpdated();
			return;
		}

		const Recti bounds(0, 0, bitmap.getWidth(), bitmap.getHeight());
		std::vector<Recti> clampedRects;
		clampedRects.reserve(dirtyRects.size());
		for (const Recti& dirtyRect : dirtyRects)
		{
			const Recti rect = Recti::getIntersection(dirtyRect, bounds);
			if (rect.empty())
				continue;

			for (int y = 0; y < rect.height; ++y)
			{
				memcpy(textureBitmap.getPixelPointer(rect.x, rect.y + y), bitmap.getPixelPointer(rect.x, rect.y + y), (size_t)rect.width * sizeof(uint32));
			}
			clampedRects.push_back(rect);
		}

		if (!clampedRects.empty())
		{
			texture.bitmapRegionsUpdated(clampedRects);
		}
	}

	bool updatePaletteBitmap(const PaletteBase& palette, Bitmap& bitmap, int offsetY, uint16& changeCounter)
	{
		if (changeCounter == palette.getChangeCounter())
			return false;

		palette.dumpColors(bitmap.getPixelPointer(0, offsetY), palette.getSize());
		changeCounter = palette.getChangeCounter();
		return true;
	}

	void copyBitmap(Bitmap& destination, int dstX, int dstY, const Bitmap& source)
	{
		if (destination.empty() || source.empty())
			return;

		const int copyWidth = std::min(source.getWidth(), destination.getWidth() - dstX);
		const int copyHeight = std::min(source.getHeight(), destination.getHeight() - dstY);
		if (copyWidth <= 0 || copyHeight <= 0)
			return;

		for (int y = 0; y < copyHeight; ++y)
		{
			memcpy(destination.getPixelPointer(dstX, dstY + y), source.getPixelPointer(0, y), (size_t)copyWidth * sizeof(uint32));
		}
	}

	void copyPackedPatternCache(Bitmap& destination, int dstX, int dstY, const Bitmap& source)
	{
		if (destination.empty() || source.empty())
			return;

		const int patternsPerRow = std::max(1, destination.getWidth() / PATTERN_CACHE_TEXTURE_SIZE.x);
		for (int patternIndex = 0; patternIndex < source.getHeight(); ++patternIndex)
		{
			const int packedX = dstX + (patternIndex % patternsPerRow) * PATTERN_CACHE_TEXTURE_SIZE.x;
			const int packedY = dstY + patternIndex / patternsPerRow;
			if (packedY >= destination.getHeight() || packedX + PATTERN_CACHE_TEXTURE_SIZE.x > destination.getWidth())
				break;
			memcpy(destination.getPixelPointer(packedX, packedY), source.getPixelPointer(0, patternIndex), (size_t)PATTERN_CACHE_TEXTURE_SIZE.x * sizeof(uint32));
		}
	}

	void copyPackedPatternRows(Bitmap& destination, int dstX, int dstY, const Bitmap& source, const std::vector<uint16>& patternIndices)
	{
		if (destination.empty() || source.empty())
			return;

		const int patternsPerRow = std::max(1, destination.getWidth() / PATTERN_CACHE_TEXTURE_SIZE.x);
		for (uint16 patternIndex : patternIndices)
		{
			if (patternIndex >= source.getHeight())
				continue;

			const int packedX = dstX + (patternIndex % patternsPerRow) * PATTERN_CACHE_TEXTURE_SIZE.x;
			const int packedY = dstY + patternIndex / patternsPerRow;
			if (packedY >= destination.getHeight() || packedX + PATTERN_CACHE_TEXTURE_SIZE.x > destination.getWidth())
				continue;
			memcpy(destination.getPixelPointer(packedX, packedY), source.getPixelPointer(0, patternIndex), (size_t)PATTERN_CACHE_TEXTURE_SIZE.x * sizeof(uint32));
		}
	}

	bool writePatternCacheRow(Bitmap& bitmap, int patternIndex, const PatternManager::CacheItem* patternCache)
	{
		uint32* dst = bitmap.getPixelPointer(0, patternIndex);
		const uint8* src = patternCache[patternIndex].mFlipVariation[0].mPixels;
		bool changed = false;
		for (int x = 0; x < 0x40; ++x)
		{
			const uint32 packed = packDataPixel(src[x]);
			changed |= (dst[x] != packed);
			dst[x] = packed;
		}
		return changed;
	}

	bool writePlanePatternEntry(Bitmap& bitmap, int x, int y, uint16 value)
	{
		uint32* dst = bitmap.getPixelPointer(x, y);
		const uint32 packed = packDataPixel((uint8)(value & 0xff), (uint8)(value >> 8));
		if (*dst == packed)
			return false;
		*dst = packed;
		return true;
	}

	bool writeScrollOffsetEntry(Bitmap& bitmap, int x, uint16 value)
	{
		uint32* dst = bitmap.getPixelPointer(x, 0);
		const uint32 packed = packDataPixel((uint8)(value & 0xff), (uint8)(value >> 8));
		if (*dst == packed)
			return false;
		*dst = packed;
		return true;
	}

	uint32 countPriorityPixels(const Bitmap& bitmap, int maxRows)
	{
		if (bitmap.empty())
			return 0;

		uint32 count = 0;
		const int rows = std::min(bitmap.getHeight(), maxRows);
		for (int y = 0; y < rows; ++y)
		{
			const uint32* src = bitmap.getPixelPointer(0, y);
			for (int x = 0; x < bitmap.getWidth(); ++x)
			{
				if ((src[x] & 0x00008000u) != 0)
					++count;
			}
		}
		return count;
	}

}


GX2RenderResources::GX2RenderResources(RenderParts& renderParts) :
	mRenderParts(renderParts)
{
}

void GX2RenderResources::initialize()
{
	mMainPaletteBitmap.create(PALETTE_TEXTURE_SIZE);
	mPatternCacheBitmap.create(PATTERN_CACHE_TEXTURE_SIZE);
	mPlaneDataBitmap.create(PLANE_DATA_TEXTURE_SIZE);
	mPlaneDataBitmap.clear(0);
	mPlaneDataTexture.setContentKnownOpaque(true);
	for (PlaneCache& plane : mPlaneCaches)
	{
		plane.mBitmap.create(PLANE_PATTERN_TEXTURE_SIZE);
		plane.mChangeCounter = 0xffffffff;
		plane.mPriorityCount = 0;
		plane.mInitialized = false;
		plane.mUsed = false;
		plane.mSourceInitialized = false;
		plane.mAtlasDirty = true;
		plane.mSource.clear();
	}
	for (ScrollCache& scroll : mScrollCaches)
	{
		scroll.mHorizontalBitmap.create(H_SCROLL_TEXTURE_SIZE);
		scroll.mVerticalBitmap.create(V_SCROLL_TEXTURE_SIZE);
		scroll.mChangeCounter = 0xffffffff;
		scroll.mInitialized = false;
		scroll.mAtlasDirty = true;
	}
	mScrollCaches[4].mHorizontalBitmap.clear(packDataPixel(0, 0));
	mScrollCaches[4].mVerticalBitmap.clear(packDataPixel(0, 0));
	mPatternCacheInitialized = false;
	mPlanePlayfieldSize.clear();
	mPlaneDataInitialized = false;
	mPatternAtlasFullDirty = true;
	mPatternAtlasDirty = true;
	mPaletteAtlasDirty = true;
	mChangedPatternIndices.clear();
}

void GX2RenderResources::refresh()
{
	refreshPaletteData();
	refreshPatternData();
	refreshPlaneIndexData();
	refreshScrollData();
	uploadPlaneData();
}

void GX2RenderResources::clearAllCaches()
{
	mComponentSpriteTextures.clear();
	mPaletteSpriteIndexTextures.clear();
	for (uint16& counter : mMainPaletteChangeCounters)
	{
		--counter;
	}
	mPaletteAtlasDirty = true;
	mPatternCacheInitialized = false;
	mPatternAtlasFullDirty = true;
	mPatternAtlasDirty = true;
	mChangedPatternIndices.clear();
	mPlanePlayfieldSize.clear();
	for (PlaneCache& plane : mPlaneCaches)
	{
		plane.mChangeCounter = 0xffffffff;
		plane.mPriorityCount = 0;
		plane.mInitialized = false;
		plane.mUsed = false;
		plane.mSourceInitialized = false;
		plane.mAtlasDirty = true;
		plane.mSource.clear();
	}
	for (ScrollCache& scroll : mScrollCaches)
	{
		scroll.mChangeCounter = 0xffffffff;
		scroll.mInitialized = false;
		scroll.mAtlasDirty = true;
	}
	mPlaneDataInitialized = false;
}

DrawerTexture& GX2RenderResources::getPlaneDataTexture()
{
	return mPlaneDataTexture;
}

bool GX2RenderResources::hasPriorityPlanePatterns(int planeIndex) const
{
	return (planeIndex >= 0 && planeIndex < 4) && mPlaneCaches[planeIndex].mPriorityCount > 0;
}

DrawerTexture& GX2RenderResources::getComponentSpriteTexture(const renderitems::ComponentSpriteInfo& spriteInfo)
{
	CachedSpriteTexture& cached = mComponentSpriteTextures[spriteInfo.mKey];
	if (!cached.mTexture)
	{
		cached.mTexture.reset(new DrawerTexture());
	}

	const ComponentSprite& sprite = *static_cast<ComponentSprite*>(spriteInfo.mCacheItem->mSprite);
	const Bitmap& source = sprite.getBitmap();
	const uint32 spriteChangeCounter = spriteInfo.mCacheItem->mChangeCounter;
	if (cached.mSourceSize != source.getSize() || cached.mSpriteChangeCounter != spriteChangeCounter)
	{
		cached.mTexture->accessBitmap() = source;
		cached.mTexture->bitmapUpdated();
		cached.mSourceSize = source.getSize();
		cached.mSpriteChangeCounter = spriteChangeCounter;
	}
	return *cached.mTexture;
}

DrawerTexture& GX2RenderResources::getPaletteSpriteDataTexture(const renderitems::PaletteSpriteInfo& spriteInfo, const PaletteBase& primaryPalette, const PaletteBase& secondaryPalette)
{
	uint64 cacheKey = spriteInfo.mKey;
	if (spriteInfo.mUseUpscaledSprite)
		cacheKey ^= 0x8000000000000000ull;
	cacheKey = hashPointer(cacheKey, &primaryPalette);
	cacheKey = hashPointer(cacheKey, &secondaryPalette);

	CachedSpriteTexture& cached = mPaletteSpriteIndexTextures[cacheKey];
	if (!cached.mTexture)
	{
		cached.mTexture.reset(new DrawerTexture());
		cached.mTexture->setContentKnownOpaque(true);
	}

	const PaletteSprite& sprite = *static_cast<PaletteSprite*>(spriteInfo.mCacheItem->mSprite);
	const PaletteBitmap& source = spriteInfo.mUseUpscaledSprite ? sprite.getUpscaledBitmap() : sprite.getBitmap();
	const uint32 spriteChangeCounter = spriteInfo.mCacheItem->mChangeCounter;
	const Vec2i dataSize(std::max(source.getWidth(), PALETTE_TEXTURE_SIZE.x), source.getHeight() + PALETTE_TEXTURE_SIZE.y);
	bool changed = false;
	bool forceFullUpload = false;
	Recti dirtyRect;
	if (cached.mSourceSize != source.getSize() || cached.mTexture->getBitmap().getSize() != dataSize)
	{
		cached.mTexture->accessBitmap().create(dataSize);
		cached.mTexture->accessBitmap().clear(0);
		cached.mSourceSize = source.getSize();
		cached.mSpriteChangeCounter = 0xffffffff;
		cached.mPaletteChangeCounter = 0xffff;
		cached.mSecondaryPaletteChangeCounter = 0xffff;
		changed = true;
		forceFullUpload = true;
	}
	if (cached.mSpriteChangeCounter != spriteChangeCounter)
	{
		copyPaletteSpriteIndexRows(cached.mTexture->accessBitmap(), source);
		cached.mSpriteChangeCounter = spriteChangeCounter;
		changed = true;
		includeDirtyRect(dirtyRect, Recti(0, 0, source.getWidth(), source.getHeight()));
	}
	if (updatePaletteBitmap(primaryPalette, cached.mTexture->accessBitmap(), source.getHeight(), cached.mPaletteChangeCounter))
	{
		changed = true;
		includeDirtyRect(dirtyRect, Recti(0, source.getHeight(), PALETTE_TEXTURE_SIZE.x, PALETTE_TEXTURE_SIZE.y / 2));
	}
	if (updatePaletteBitmap(secondaryPalette, cached.mTexture->accessBitmap(), source.getHeight() + 2, cached.mSecondaryPaletteChangeCounter))
	{
		changed = true;
		includeDirtyRect(dirtyRect, Recti(0, source.getHeight() + PALETTE_TEXTURE_SIZE.y / 2, PALETTE_TEXTURE_SIZE.x, PALETTE_TEXTURE_SIZE.y / 2));
	}
	if (changed)
	{
		if (forceFullUpload || dirtyRect.empty())
		{
			cached.mTexture->bitmapUpdated();
		}
		else
		{
			cached.mTexture->bitmapRegionUpdated(dirtyRect);
		}
	}
	return *cached.mTexture;
}

void GX2RenderResources::refreshPaletteData()
{
	PaletteManager& paletteManager = mRenderParts.getPaletteManager();
	Palette& primaryPalette = paletteManager.getMainPalette(0);
	Palette& secondaryPalette = paletteManager.getMainPalette(1);
	if (mMainPaletteBitmap.empty())
		mMainPaletteBitmap.create(PALETTE_TEXTURE_SIZE);
	if (mMainPaletteChangeCounters[0] == primaryPalette.getChangeCounter()
		&& mMainPaletteChangeCounters[1] == secondaryPalette.getChangeCounter())
	{
		return;
	}

	primaryPalette.dumpColors(mMainPaletteBitmap.getPixelPointer(0, 0), primaryPalette.getSize());
	secondaryPalette.dumpColors(mMainPaletteBitmap.getPixelPointer(0, 2), secondaryPalette.getSize());
	mMainPaletteChangeCounters[0] = primaryPalette.getChangeCounter();
	mMainPaletteChangeCounters[1] = secondaryPalette.getChangeCounter();
	mPaletteAtlasDirty = true;
}

void GX2RenderResources::refreshPatternData()
{
	if (mPatternCacheBitmap.empty())
		mPatternCacheBitmap.create(PATTERN_CACHE_TEXTURE_SIZE);

	mChangedPatternIndices.clear();
	const PatternManager::CacheItem* patternCache = mRenderParts.getPatternManager().getPatternCache();
	if (!mPatternCacheInitialized)
	{
		for (int patternIndex = 0; patternIndex < 0x800; ++patternIndex)
		{
			writePatternCacheRow(mPatternCacheBitmap, patternIndex, patternCache);
		}
		mPatternCacheInitialized = true;
		mPatternAtlasFullDirty = true;
		mPatternAtlasDirty = true;
		return;
	}

	const BitArray<0x800>& changeBits = mRenderParts.getPatternManager().getChangeBits();
	for (int bitSetChunkIndex = 0; bitSetChunkIndex < 32; ++bitSetChunkIndex)
	{
		if (!changeBits.anyBitSetInChunk(bitSetChunkIndex))
			continue;

		for (int bitIndex = 0; bitIndex < 64; ++bitIndex)
		{
			const int patternIndex = (bitSetChunkIndex << 6) + bitIndex;
			if (changeBits.isBitSet(patternIndex) && writePatternCacheRow(mPatternCacheBitmap, patternIndex, patternCache))
			{
				mChangedPatternIndices.push_back((uint16)patternIndex);
			}
		}
	}
	if (!mChangedPatternIndices.empty())
	{
		mPatternAtlasDirty = true;
	}
}

void GX2RenderResources::refreshPlaneIndexData()
{
	PlaneManager& planeManager = mRenderParts.getPlaneManager();
	const Vec2i playfieldSize = planeManager.getPlayfieldSizeInPatterns();
	const bool playfieldSizeChanged = (mPlanePlayfieldSize != playfieldSize);
	if (playfieldSizeChanged)
	{
		mPlanePlayfieldSize = playfieldSize;
	}
	for (int index = 0; index < 4; ++index)
	{
		PlaneCache& plane = mPlaneCaches[index];
		if (plane.mBitmap.empty())
			plane.mBitmap.create(PLANE_PATTERN_TEXTURE_SIZE);

		const bool planeUsed = planeManager.isPlaneUsed(index);
		if (!plane.mInitialized || playfieldSizeChanged || plane.mUsed != planeUsed)
		{
			plane.mBitmap.clear(packDataPixel(0, 0));
			plane.mInitialized = true;
			plane.mUsed = planeUsed;
			plane.mSourceInitialized = false;
			plane.mChangeCounter = 0xffffffff;
			plane.mPriorityCount = 0;
			plane.mAtlasDirty = true;
		}

		if (!planeUsed)
		{
			plane.mSource.clear();
			plane.mChangeCounter = 0xffffffff;
			plane.mPriorityCount = 0;
			continue;
		}

		const uint32 planeChangeCounter = planeManager.getPlanePatternsChangeCounter((uint8)index);
		if (plane.mChangeCounter == planeChangeCounter)
			continue;
		plane.mChangeCounter = planeChangeCounter;

		const uint16* source = planeManager.getPlanePatternsBuffer((uint8)index);
		const int copyWidth = std::min(playfieldSize.x, PLANE_PATTERN_TEXTURE_SIZE.x);
		const int copyHeight = std::min(playfieldSize.y, PLANE_PATTERN_TEXTURE_SIZE.y);
		const size_t sourceCacheSize = (size_t)copyWidth * (size_t)copyHeight;
		if (plane.mSource.size() != sourceCacheSize)
		{
			plane.mSource.resize(sourceCacheSize);
			plane.mSourceInitialized = false;
		}

		bool changed = false;
		for (int y = 0; y < copyHeight; ++y)
		{
			const uint16* src = source + (size_t)y * (size_t)playfieldSize.x;
			uint16* cached = &plane.mSource[(size_t)y * (size_t)copyWidth];
			const bool rowChanged = !plane.mSourceInitialized
				|| memcmp(cached, src, (size_t)copyWidth * sizeof(uint16)) != 0;
			if (!rowChanged)
				continue;

			memcpy(cached, src, (size_t)copyWidth * sizeof(uint16));
			for (int x = 0; x < copyWidth; ++x)
			{
				changed |= writePlanePatternEntry(plane.mBitmap, x, y, src[x]);
			}
		}
		plane.mSourceInitialized = true;
		if (changed)
		{
			plane.mPriorityCount = countPriorityPixels(plane.mBitmap, PLANE_PATTERN_TEXTURE_SIZE.y);
		}
		plane.mAtlasDirty |= changed;
	}
}

void GX2RenderResources::refreshScrollData()
{
	const ScrollOffsetsManager& scrollOffsetsManager = mRenderParts.getScrollOffsetsManager();
	for (int index = 0; index < 4; ++index)
	{
		ScrollCache& scroll = mScrollCaches[index];
		if (scroll.mHorizontalBitmap.empty())
			scroll.mHorizontalBitmap.create(H_SCROLL_TEXTURE_SIZE);
		if (scroll.mVerticalBitmap.empty())
			scroll.mVerticalBitmap.create(V_SCROLL_TEXTURE_SIZE);
		if (!scroll.mInitialized)
		{
			scroll.mHorizontalBitmap.clear(packDataPixel(0, 0));
			scroll.mVerticalBitmap.clear(packDataPixel(0, 0));
			scroll.mInitialized = true;
			scroll.mChangeCounter = 0xffffffff;
			scroll.mAtlasDirty = true;
		}

		const uint32 scrollChangeCounter = scrollOffsetsManager.getScrollOffsetsChangeCounter(index);
		if (scroll.mChangeCounter == scrollChangeCounter)
			continue;
		scroll.mChangeCounter = scrollChangeCounter;

		const uint16* hSource = scrollOffsetsManager.getScrollOffsetsH(index);
		bool changed = false;
		for (int x = 0; x < H_SCROLL_TEXTURE_SIZE.x; ++x)
		{
			changed |= writeScrollOffsetEntry(scroll.mHorizontalBitmap, x, hSource[x]);
		}

		const uint16* vSource = scrollOffsetsManager.getScrollOffsetsV(index);
		for (int x = 0; x < V_SCROLL_TEXTURE_SIZE.x; ++x)
		{
			changed |= writeScrollOffsetEntry(scroll.mVerticalBitmap, x, vSource[x]);
		}
		scroll.mAtlasDirty |= changed;
	}

	ScrollCache& emptyScroll = mScrollCaches[4];
	if (!emptyScroll.mInitialized)
	{
		if (emptyScroll.mHorizontalBitmap.empty())
			emptyScroll.mHorizontalBitmap.create(H_SCROLL_TEXTURE_SIZE);
		if (emptyScroll.mVerticalBitmap.empty())
			emptyScroll.mVerticalBitmap.create(V_SCROLL_TEXTURE_SIZE);
		emptyScroll.mHorizontalBitmap.clear(packDataPixel(0, 0));
		emptyScroll.mVerticalBitmap.clear(packDataPixel(0, 0));
		emptyScroll.mInitialized = true;
		emptyScroll.mAtlasDirty = true;
	}
}

void GX2RenderResources::uploadPlaneData()
{
	if (mPlaneDataBitmap.empty())
		mPlaneDataBitmap.create(PLANE_DATA_TEXTURE_SIZE);

	if (!mPlaneDataInitialized)
	{
		mPlaneDataBitmap.clear(0);
		mPatternAtlasFullDirty = true;
		mPatternAtlasDirty = true;
		mPaletteAtlasDirty = true;
		for (PlaneCache& plane : mPlaneCaches)
		{
			plane.mAtlasDirty = true;
		}
		for (ScrollCache& scroll : mScrollCaches)
		{
			scroll.mAtlasDirty = true;
		}
		mPlaneDataInitialized = true;
	}

	bool dirty = mPatternAtlasDirty || mPaletteAtlasDirty;
	for (const PlaneCache& plane : mPlaneCaches)
	{
		dirty |= plane.mAtlasDirty;
	}
	for (const ScrollCache& scroll : mScrollCaches)
	{
		dirty |= scroll.mAtlasDirty;
	}
	if (!dirty)
		return;

	std::vector<Recti> dirtyRegions;
	dirtyRegions.reserve(24);
	if (mPatternAtlasDirty)
	{
		if (mPatternAtlasFullDirty || mChangedPatternIndices.size() > 128)
		{
			copyPackedPatternCache(mPlaneDataBitmap, 0, PLANE_DATA_PATTERN_Y, mPatternCacheBitmap);
			appendDirtyRegion(dirtyRegions, Recti(0, PLANE_DATA_PATTERN_Y, mPlaneDataBitmap.getWidth(), PLANE_DATA_PALETTE_Y - PLANE_DATA_PATTERN_Y));
		}
		else
		{
			copyPackedPatternRows(mPlaneDataBitmap, 0, PLANE_DATA_PATTERN_Y, mPatternCacheBitmap, mChangedPatternIndices);
			includePackedPatternRowRegions(dirtyRegions, mPlaneDataBitmap, mChangedPatternIndices);
		}
	}
	if (mPaletteAtlasDirty)
	{
		copyBitmap(mPlaneDataBitmap, 0, PLANE_DATA_PALETTE_Y, mMainPaletteBitmap);
		appendDirtyRegion(dirtyRegions, Recti(0, PLANE_DATA_PALETTE_Y, PALETTE_TEXTURE_SIZE.x, PALETTE_TEXTURE_SIZE.y));
	}
	for (int index = 0; index < 4; ++index)
	{
		const PlaneCache& plane = mPlaneCaches[index];
		if (plane.mAtlasDirty)
		{
			const int planeX = index * PLANE_PATTERN_TEXTURE_SIZE.x;
			copyBitmap(mPlaneDataBitmap, planeX, PLANE_DATA_INDEX_Y, plane.mBitmap);
			appendDirtyRegion(dirtyRegions, Recti(planeX, PLANE_DATA_INDEX_Y, PLANE_PATTERN_TEXTURE_SIZE.x, PLANE_PATTERN_TEXTURE_SIZE.y));
		}
	}
	for (int index = 0; index < 5; ++index)
	{
		const ScrollCache& scroll = mScrollCaches[index];
		if (scroll.mAtlasDirty)
		{
			copyBitmap(mPlaneDataBitmap, 0, PLANE_DATA_HSCROLL_Y + index, scroll.mHorizontalBitmap);
			copyBitmap(mPlaneDataBitmap, 0, PLANE_DATA_VSCROLL_Y + index, scroll.mVerticalBitmap);
			appendDirtyRegion(dirtyRegions, Recti(0, PLANE_DATA_HSCROLL_Y + index, H_SCROLL_TEXTURE_SIZE.x, H_SCROLL_TEXTURE_SIZE.y));
			appendDirtyRegion(dirtyRegions, Recti(0, PLANE_DATA_VSCROLL_Y + index, V_SCROLL_TEXTURE_SIZE.x, V_SCROLL_TEXTURE_SIZE.y));
		}
	}

	if (!dirtyRegions.empty())
	{
		uploadBitmapRegions(mPlaneDataTexture, mPlaneDataBitmap, dirtyRegions);
	}
	mPatternAtlasFullDirty = false;
	mPatternAtlasDirty = false;
	mPaletteAtlasDirty = false;
	for (PlaneCache& plane : mPlaneCaches)
		plane.mAtlasDirty = false;
	for (ScrollCache& scroll : mScrollCaches)
		scroll.mAtlasDirty = false;
}
