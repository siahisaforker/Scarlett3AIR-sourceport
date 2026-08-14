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
#include "oxygen/resources/SpriteCollection.h"

class PaletteBase;


class GX2SpriteTextureManager
{
public:
	DrawerTexture* getComponentSpriteTexture(const SpriteCollection::Item& item);
	DrawerTexture* getPaletteSpriteTexture(const SpriteCollection::Item& item, const PaletteBase& palette);

private:
	struct CachedTexture
	{
		std::unique_ptr<DrawerTexture> mTexture;
		uint32 mSpriteChangeCounter = 0xffffffff;
		uint16 mPaletteChangeCounter = 0xffff;
		Vec2i mSourceSize;
	};

	std::unordered_map<uint64, CachedTexture> mComponentSpriteTextures;
	std::unordered_map<uint64, CachedTexture> mPaletteSpriteTextures;
};
