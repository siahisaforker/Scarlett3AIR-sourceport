/*
*	Part of the Oxygen Engine / Sonic 3 A.I.R. software distribution.
*	Copyright (C) 2026 by siahisaforker
*	Based on original Oxygen Engine work by Eukaryot.
*
*	Published under the GNU GPLv3 open source software license, see license.txt
*	or https://www.gnu.org/licenses/gpl-3.0.en.html
*/

#pragma once

#include "oxygen/drawing/DrawerTexture.h"

class PaletteBase;
class RenderParts;

namespace renderitems
{
	struct ComponentSpriteInfo;
	struct PaletteSpriteInfo;
}


class GX2RenderResources
{
public:
	explicit GX2RenderResources(RenderParts& renderParts);

	void initialize();
	void refresh();
	void clearAllCaches();

	inline RenderParts& getRenderParts() const  { return mRenderParts; }
	DrawerTexture& getPlaneDataTexture();
	bool hasPriorityPlanePatterns(int planeIndex) const;

	DrawerTexture& getComponentSpriteTexture(const renderitems::ComponentSpriteInfo& spriteInfo);
	DrawerTexture& getPaletteSpriteDataTexture(const renderitems::PaletteSpriteInfo& spriteInfo, const PaletteBase& primaryPalette, const PaletteBase& secondaryPalette);

private:
	struct CachedSpriteTexture
	{
		std::unique_ptr<DrawerTexture> mTexture;
		uint32 mSpriteChangeCounter = 0xffffffff;
		uint16 mPaletteChangeCounter = 0xffff;
		uint16 mSecondaryPaletteChangeCounter = 0xffff;
		Vec2i mSourceSize;
	};

	struct PlaneCache
	{
		Bitmap mBitmap;
		std::vector<uint16> mSource;
		uint32 mChangeCounter = 0xffffffff;
		uint32 mPriorityCount = 0;
		bool mInitialized = false;
		bool mUsed = false;
		bool mSourceInitialized = false;
		bool mAtlasDirty = true;
	};

	struct ScrollCache
	{
		Bitmap mHorizontalBitmap;
		Bitmap mVerticalBitmap;
		uint32 mChangeCounter = 0xffffffff;
		bool mInitialized = false;
		bool mAtlasDirty = true;
	};

private:
	void refreshPaletteData();
	void refreshPatternData();
	void refreshPlaneIndexData();
	void refreshScrollData();
	void uploadPlaneData();

private:
	RenderParts& mRenderParts;
	Bitmap mMainPaletteBitmap;
	uint16 mMainPaletteChangeCounters[2] = { 0xffff, 0xffff };
	bool mPaletteAtlasDirty = true;

	Bitmap mPatternCacheBitmap;
	bool mPatternCacheInitialized = false;
	bool mPatternAtlasFullDirty = true;
	bool mPatternAtlasDirty = true;
	std::vector<uint16> mChangedPatternIndices;

	Vec2i mPlanePlayfieldSize;
	std::array<PlaneCache, 4> mPlaneCaches;
	std::array<ScrollCache, 5> mScrollCaches;

	Bitmap mPlaneDataBitmap;
	DrawerTexture mPlaneDataTexture;
	bool mPlaneDataInitialized = false;

	std::unordered_map<uint64, CachedSpriteTexture> mComponentSpriteTextures;
	std::unordered_map<uint64, CachedSpriteTexture> mPaletteSpriteIndexTextures;
};
