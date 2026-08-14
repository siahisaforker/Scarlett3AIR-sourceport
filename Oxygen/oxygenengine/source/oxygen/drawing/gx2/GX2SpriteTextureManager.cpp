/*
*	Part of the Oxygen Engine / Sonic 3 A.I.R. software distribution.
*	Copyright (C) 2026 by siahisaforker
*	Based on original Oxygen Engine work by Eukaryot.
*
*	Published under the GNU GPLv3 open source software license, see license.txt
*	or https://www.gnu.org/licenses/gpl-3.0.en.html
*/

#include "oxygen/pch.h"
#include "oxygen/drawing/gx2/GX2SpriteTextureManager.h"
#include "oxygen/drawing/gx2/GX2DrawerResources.h"
#include "oxygen/rendering/parts/palette/Palette.h"
#include "oxygen/rendering/sprite/PaletteSprite.h"


DrawerTexture* GX2SpriteTextureManager::getComponentSpriteTexture(const SpriteCollection::Item& item)
{
	if (nullptr == item.mSprite || !item.mUsesComponentSprite)
		return nullptr;

	const ComponentSprite& sprite = static_cast<const ComponentSprite&>(*item.mSprite);
	const Bitmap& source = sprite.getBitmap();
	CachedTexture& cached = mComponentSpriteTextures[item.mKey];
	if (!cached.mTexture)
	{
		cached.mTexture.reset(new DrawerTexture());
	}
	if (cached.mSourceSize != source.getSize() || cached.mSpriteChangeCounter != item.mChangeCounter)
	{
		cached.mTexture->accessBitmap() = source;
		cached.mTexture->bitmapUpdated();
		cached.mSourceSize = source.getSize();
		cached.mSpriteChangeCounter = item.mChangeCounter;
	}
	return cached.mTexture.get();
}

DrawerTexture* GX2SpriteTextureManager::getPaletteSpriteTexture(const SpriteCollection::Item& item, const PaletteBase& palette)
{
	if (nullptr == item.mSprite || item.mUsesComponentSprite)
		return nullptr;

	const PaletteSprite& sprite = static_cast<const PaletteSprite&>(*item.mSprite);
	const PaletteBitmap& indexed = sprite.getBitmap();
	const uint64 cacheKey = item.mKey ^ (palette.getKey() + 0x9e3779b97f4a7c15ull + (item.mKey << 6) + (item.mKey >> 2));
	CachedTexture& cached = mPaletteSpriteTextures[cacheKey];
	if (!cached.mTexture)
	{
		cached.mTexture.reset(new DrawerTexture());
	}
	if (cached.mSourceSize != indexed.getSize()
		|| cached.mSpriteChangeCounter != item.mChangeCounter
		|| cached.mPaletteChangeCounter != palette.getChangeCounter())
	{
		Bitmap bitmap;
		gx2drawer::buildPaletteSpriteBitmap(bitmap, sprite, palette);
		cached.mTexture->accessBitmap().swap(bitmap);
		cached.mTexture->bitmapUpdated();
		cached.mSourceSize = indexed.getSize();
		cached.mSpriteChangeCounter = item.mChangeCounter;
		cached.mPaletteChangeCounter = palette.getChangeCounter();
	}
	return cached.mTexture.get();
}
