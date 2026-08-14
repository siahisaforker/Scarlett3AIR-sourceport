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

#if defined(PLATFORM_WIIU)
	#include <gx2/surface.h>
	#include <gx2/texture.h>

namespace gx2drawer
{
	class GX2DrawerTextureImplementation final : public DrawerTextureImplementation
	{
	public:
		explicit GX2DrawerTextureImplementation(DrawerTexture& owner);
		~GX2DrawerTextureImplementation() override;

		void updateFromBitmap(const Bitmap& bitmap) override;
		void updateFromBitmapRegion(const Bitmap& bitmap, const Recti& rect) override;
		void updateFromBitmapRegions(const Bitmap& bitmap, const std::vector<Recti>& rects) override;
		void setContentKnownOpaque(bool knownOpaque) override;
		void setupAsRenderTarget(const Vec2i& size) override;
		void writeContentToBitmap(Bitmap& outBitmap) override;
		void refreshImplementation(bool setupRenderTarget, const Vec2i& size) override;
		void destroy();

		GX2Texture mTexture = {};
		GX2ColorBuffer mColorBuffer = {};
		Vec2i mSize;
		bool mRenderTarget = false;
		bool mOwnsTextureImage = false;
		bool mContainsTransparentPixels = false;
		bool mContentKnownOpaque = false;
		SamplingMode mSamplingMode = SamplingMode::POINT;
		TextureWrapMode mWrapMode = TextureWrapMode::CLAMP;
		uint32 mChangeCounter = 0;
	};
}
#endif
