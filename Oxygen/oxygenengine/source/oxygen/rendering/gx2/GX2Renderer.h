/*
*	Part of the Oxygen Engine / Sonic 3 A.I.R. software distribution.
*	Copyright (C) 2026 by siahisaforker
*	Based on original Oxygen Engine work by Eukaryot.
*
*	Published under the GNU GPLv3 open source software license, see license.txt
*	or https://www.gnu.org/licenses/gpl-3.0.en.html
*/

#pragma once

#include "oxygen/rendering/Renderer.h"
#include "oxygen/rendering/Geometry.h"
#include "oxygen/rendering/gx2/GX2RenderResources.h"
#include "oxygen/drawing/DrawerTexture.h"


class Drawer;

class GX2Renderer final : public Renderer
{
public:
	static constexpr int8 RENDERER_TYPE_ID = 0x50;

public:
	GX2Renderer(RenderParts& renderParts, DrawerTexture& outputTexture);

	void initialize() override;
	void reset() override;
	void setGameResolution(const Vec2i& gameResolution) override;
	void clearGameScreen() override;
	void renderGameScreen(const std::vector<Geometry*>& geometries) override;
	void renderDebugDraw(int debugDrawMode, const Recti& rect) override;
	void renderGameScreenToCurrentTarget(const std::vector<Geometry*>& geometries, const Recti& targetRect);
	bool canDrawPresentedGameScreenToCurrentTarget() const;
	bool drawPresentedGameScreenToCurrentTarget(const Recti& targetRect);

private:
	struct DrawState
	{
		BlendMode mBlendMode = BlendMode::OPAQUE;
		bool mBlendModeValid = false;
	};

	enum class BlurOutputTarget : uint8
	{
		GAME_TEXTURE,
		WINDOW
	};

	struct BlurPass
	{
		bool mActive = false;
		BlurOutputTarget mOutputTarget = BlurOutputTarget::GAME_TEXTURE;
		Recti mOutputViewport;
	};

	bool requiresOffscreenRendering(const std::vector<Geometry*>& geometries) const;
	void renderToGameTexture(const std::vector<Geometry*>& geometries);
	void ensureGameTexture();
	void invalidateGameTexture();
	void submitGeometryQueue(const std::vector<Geometry*>& geometries, const Recti& viewport);

	void ensureProcessingTexture();
	void copyGameTextureToProcessingTexture(const Recti& viewport);
	void resetBlurPass();
	void beginBlurPass(Drawer& drawer, BlurOutputTarget outputTarget, const Recti& outputViewport);
	void restoreBlurOutputTarget(Drawer& drawer);
	void submitBlur(const EffectBlurGeometry& geometry);

	void invalidateDrawState();
	void setBlendMode(Drawer& drawer, BlendMode blendMode);
	void submitGeometry(const Geometry& geometry, bool& scissorActive);
	void submitPlane(const PlaneGeometry& geometry);
	void submitSprite(const SpriteGeometry& geometry);
	void submitVdpSprite(const renderitems::VdpSpriteInfo& spriteInfo);
	void submitComponentSprite(const renderitems::ComponentSpriteInfo& spriteInfo);
	void submitPaletteSprite(const renderitems::PaletteSpriteInfo& spriteInfo);
	void submitSpriteMask(const renderitems::SpriteMaskInfo& spriteInfo);

private:
	GX2RenderResources mRenderResources;
	Vec2i mGameResolution;
	bool mGameTextureReady = false;
	bool mFramePresentedToCurrentTarget = false;
	DrawerTexture mProcessingTexture;
	DrawState mDrawState;
	BlurPass mBlurPass;
};
