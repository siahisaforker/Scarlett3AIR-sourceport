/*
*	Part of the Oxygen Engine / Sonic 3 A.I.R. software distribution.
*	Copyright (C) 2026 by siahisaforker
*	Based on original Oxygen Engine work by Eukaryot.
*
*	Published under the GNU GPLv3 open source software license, see license.txt
*	or https://www.gnu.org/licenses/gpl-3.0.en.html
*/

#include "oxygen/pch.h"
#include "oxygen/drawing/gx2/GX2DrawerTexture.h"
#include "oxygen/drawing/gx2/GX2DrawerResources.h"

#if defined(PLATFORM_WIIU)
namespace gx2drawer
{
	GX2DrawerTextureImplementation::GX2DrawerTextureImplementation(DrawerTexture& owner) : DrawerTextureImplementation(owner) {}

	GX2DrawerTextureImplementation::~GX2DrawerTextureImplementation()
	{
		destroy();
	}

	void GX2DrawerTextureImplementation::updateFromBitmap(const Bitmap& bitmap)
	{
		const Vec2i size = bitmap.getSize();
		if (mSize != size || nullptr == mTexture.surface.image || mRenderTarget)
		{
			destroy();
			if (!initializeTextureStorage(mTexture, size))
				return;
			mOwnsTextureImage = true;
			mRenderTarget = false;
			mSize = size;
		}
		uploadBitmapToTexture(mTexture, bitmap);
		mContainsTransparentPixels = mContentKnownOpaque ? false : bitmapContainsTransparentPixels(bitmap);
		++mChangeCounter;
	}

	void GX2DrawerTextureImplementation::updateFromBitmapRegion(const Bitmap& bitmap, const Recti& rect)
	{
		const Vec2i size = bitmap.getSize();
		if (mSize != size || nullptr == mTexture.surface.image || mRenderTarget)
		{
			updateFromBitmap(bitmap);
			return;
		}
		uploadBitmapRegionToTexture(mTexture, bitmap, rect);
		if (mContentKnownOpaque)
		{
			mContainsTransparentPixels = false;
		}
		else if (!mContainsTransparentPixels)
		{
			const Recti clampedRect = Recti::getIntersection(rect, Recti(0, 0, bitmap.getWidth(), bitmap.getHeight()));
			for (int y = 0; y < clampedRect.height && !mContainsTransparentPixels; ++y)
			{
				const uint32* src = bitmap.getPixelPointer(clampedRect.x, clampedRect.y + y);
				for (int x = 0; x < clampedRect.width; ++x)
				{
					if ((src[x] & 0xff000000u) != 0xff000000u)
					{
						mContainsTransparentPixels = true;
						break;
					}
				}
			}
		}
		++mChangeCounter;
	}

	void GX2DrawerTextureImplementation::updateFromBitmapRegions(const Bitmap& bitmap, const std::vector<Recti>& rects)
	{
		const Vec2i size = bitmap.getSize();
		if (mSize != size || nullptr == mTexture.surface.image || mRenderTarget)
		{
			updateFromBitmap(bitmap);
			return;
		}
		uploadBitmapRegionsToTexture(mTexture, bitmap, rects);
		if (mContentKnownOpaque)
		{
			mContainsTransparentPixels = false;
		}
		else if (!mContainsTransparentPixels)
		{
			for (const Recti& rect : rects)
			{
				if (bitmapRegionContainsTransparentPixels(bitmap, rect))
				{
					mContainsTransparentPixels = true;
					break;
				}
			}
		}
		++mChangeCounter;
	}

	void GX2DrawerTextureImplementation::setContentKnownOpaque(bool knownOpaque)
	{
		mContentKnownOpaque = knownOpaque;
		if (knownOpaque)
		{
			mContainsTransparentPixels = false;
		}
	}

	void GX2DrawerTextureImplementation::setupAsRenderTarget(const Vec2i& size)
	{
		mOwner.accessBitmap().create(size.x, size.y);
		if (mRenderTarget && mSize == size && nullptr != mColorBuffer.surface.image)
			return;

		destroy();
		const GX2SurfaceUse useFlags = (GX2SurfaceUse)(GX2_SURFACE_USE_TEXTURE | GX2_SURFACE_USE_COLOR_BUFFER);
		if (!initializeColorBuffer(mColorBuffer, size, useFlags))
			return;
		initializeTextureViewFromColorBuffer(mTexture, mColorBuffer);
		mOwnsTextureImage = false;
		mRenderTarget = true;
		mSize = size;
		mContainsTransparentPixels = false;
		++mChangeCounter;
	}

	void GX2DrawerTextureImplementation::writeContentToBitmap(Bitmap& outBitmap)
	{
		// Readback from a tiled GX2 render target is intentionally not on the hot path yet.
		// Keep the CPU-side owner bitmap alive for code that asks for a debug/snapshot copy.
		outBitmap = mOwner.accessBitmap();
	}

	void GX2DrawerTextureImplementation::refreshImplementation(bool setupRenderTarget, const Vec2i& size)
	{
		if (setupRenderTarget)
		{
			setupAsRenderTarget(size);
		}
		else if (!mOwner.accessBitmap().empty())
		{
			updateFromBitmap(mOwner.accessBitmap());
		}
	}

	void GX2DrawerTextureImplementation::destroy()
	{
		if (gSkipGX2TextureDestroy || isProcUITeardownActive())
		{
			gSkipGX2TextureDestroy = true;
			memset(&mColorBuffer, 0, sizeof(mColorBuffer));
			memset(&mTexture, 0, sizeof(mTexture));
			mOwnsTextureImage = false;
			mRenderTarget = false;
			mSize.clear();
			return;
		}
		if (nullptr != mColorBuffer.surface.image)
		{
			waitForGpuBeforeTeardown();
			gx2Free(mColorBuffer.surface.image);
			memset(&mColorBuffer, 0, sizeof(mColorBuffer));
		}
		destroyTextureStorage(mTexture, mOwnsTextureImage);
		mOwnsTextureImage = false;
		mRenderTarget = false;
		mSize.clear();
	}
}
#endif
