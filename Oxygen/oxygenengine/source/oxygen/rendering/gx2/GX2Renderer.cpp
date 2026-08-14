/*
*	Part of the Oxygen Engine / Sonic 3 A.I.R. software distribution.
*	Copyright (C) 2026 by siahisaforker
*	Based on original Oxygen Engine work by Eukaryot.
*
*	Published under the GNU GPLv3 open source software license, see license.txt
*	or https://www.gnu.org/licenses/gpl-3.0.en.html
*/

#include "oxygen/pch.h"
#include "oxygen/rendering/gx2/GX2Renderer.h"

#include "oxygen/application/Configuration.h"
#include "oxygen/application/EngineMain.h"
#include "oxygen/drawing/Drawer.h"
#include "oxygen/helper/Logging.h"
#include "oxygen/rendering/parts/RenderItem.h"
#include "oxygen/rendering/parts/RenderParts.h"
#include "oxygen/rendering/sprite/ComponentSprite.h"
#include "oxygen/rendering/sprite/PaletteSprite.h"


namespace
{
	constexpr bool FORCE_WINDOW_OFFSCREEN = true;
	constexpr bool ENABLE_PRIORITY_DEPTH = true;

	bool usesBackgroundBlur(const std::vector<Geometry*>& geometries)
	{
		if (Configuration::instance().mBackgroundBlur <= 0)
			return false;

		for (const Geometry* geometry : geometries)
		{
			if (nullptr != geometry && geometry->getType() == Geometry::Type::EFFECT_BLUR)
				return true;
		}
		return false;
	}

#if defined(PLATFORM_WIIU)
	constexpr int WIIU_SAFE_GAME_WIDTH = 400;
	constexpr int WIIU_SAFE_GAME_HEIGHT = 224;

	void presentGameTexture(Drawer& drawer, const Recti& viewport, DrawerTexture& texture)
	{
		const Recti sourceRect(0, 0,
			std::min(WIIU_SAFE_GAME_WIDTH, texture.getWidth()),
			std::min(WIIU_SAFE_GAME_HEIGHT, texture.getHeight()));
		if (!sourceRect.empty())
		{
			drawer.drawRect(viewport, texture, sourceRect, Color::WHITE);
		}
	}
#else
	void presentGameTexture(Drawer& drawer, const Recti& viewport, DrawerTexture& texture)
	{
		drawer.drawRect(viewport, texture);
	}
#endif

	Vec4f calculateBlurKernel(float x)
	{
		const float y = 1.0f - 2.0f * x;
		return Vec4f(y * y, y * x, x * y, x * x);
	}

	const Vec4f& getBlurKernel(int blurValue)
	{
		static const Vec4f BLUR_KERNELS[] =
		{
			Vec4f(1.0f, 0.0f, 0.0f, 0.0f),
			calculateBlurKernel(16.0f / 256.0f),
			calculateBlurKernel(32.0f / 256.0f),
			calculateBlurKernel(48.0f / 256.0f),
			calculateBlurKernel(64.0f / 256.0f)
		};
		return BLUR_KERNELS[blurValue % 5];
	}

	bool isBlendModeSupported(BlendMode blendMode)
	{
		switch (blendMode)
		{
			case BlendMode::OPAQUE:
			case BlendMode::ALPHA:
			case BlendMode::ONE_BIT:
			case BlendMode::ADDITIVE:
			case BlendMode::SUBTRACTIVE:
			case BlendMode::MULTIPLICATIVE:
			case BlendMode::MINIMUM:
			case BlendMode::MAXIMUM:
				return true;

			default:
				return false;
		}
	}

	void appendSpriteQuad(std::vector<DrawerMeshVertex>& vertices, const renderitems::CustomSpriteInfoBase& spriteInfo)
	{
		const float width = (float)spriteInfo.mSize.x;
		const float height = (float)spriteInfo.mSize.y;
		const Vec2f pivot((float)spriteInfo.mPivotOffset.x, (float)spriteInfo.mPivotOffset.y);
		const Vec2f position((float)spriteInfo.mInterpolatedPosition.x, (float)spriteInfo.mInterpolatedPosition.y);
		const Vec2f localPositions[6] =
		{
			Vec2f(0.0f, 0.0f), Vec2f(0.0f, height), Vec2f(width, height),
			Vec2f(width, height), Vec2f(width, 0.0f), Vec2f(0.0f, 0.0f)
		};
		const Vec2f uvs[6] =
		{
			Vec2f(0.0f, 0.0f), Vec2f(0.0f, 1.0f), Vec2f(1.0f, 1.0f),
			Vec2f(1.0f, 1.0f), Vec2f(1.0f, 0.0f), Vec2f(0.0f, 0.0f)
		};

		vertices.resize(6);
		for (int i = 0; i < 6; ++i)
		{
			const Vec2f local = localPositions[i] + pivot;
			vertices[i].mPosition = spriteInfo.mTransformation.transformVector(local) + position;
			vertices[i].mTexcoords = uvs[i];
		}
	}

	void appendPaletteSpriteQuad(std::vector<DrawerMeshVertex>& vertices, const renderitems::CustomSpriteInfoBase& spriteInfo)
	{
		const float width = (float)spriteInfo.mSize.x;
		const float height = (float)spriteInfo.mSize.y;
		const Vec2f pivot((float)spriteInfo.mPivotOffset.x, (float)spriteInfo.mPivotOffset.y);
		const Vec2f position((float)spriteInfo.mInterpolatedPosition.x, (float)spriteInfo.mInterpolatedPosition.y);
		const Vec2f localPositions[6] =
		{
			Vec2f(0.0f, 0.0f), Vec2f(0.0f, height), Vec2f(width, height),
			Vec2f(width, height), Vec2f(width, 0.0f), Vec2f(0.0f, 0.0f)
		};

		vertices.resize(6);
		for (int i = 0; i < 6; ++i)
		{
			vertices[i].mPosition = spriteInfo.mTransformation.transformVector(localPositions[i] + pivot) + position;
			vertices[i].mTexcoords = localPositions[i];
		}
	}

	void applySpriteTint(const renderitems::SpriteInfo& spriteInfo, Color& tintColor, Color& addedColor)
	{
		tintColor = spriteInfo.mTintColor;
		addedColor = spriteInfo.mAddedColor;
		if (spriteInfo.mUseGlobalComponentTint)
		{
			RenderParts::instance().getPaletteManager().applyGlobalComponentTint(tintColor, addedColor);
		}
	}
}


GX2Renderer::GX2Renderer(RenderParts& renderParts, DrawerTexture& outputTexture) :
	Renderer(RENDERER_TYPE_ID, renderParts, outputTexture),
	mRenderResources(renderParts)
{
}

void GX2Renderer::initialize()
{
	mGameResolution = Configuration::instance().mGameScreen;
	mRenderResources.initialize();
	invalidateGameTexture();
	RMX_LOG_INFO("GX2Renderer: native GX2 game renderer enabled");
}

void GX2Renderer::reset()
{
	invalidateGameTexture();
	mRenderResources.clearAllCaches();
}

void GX2Renderer::setGameResolution(const Vec2i& gameResolution)
{
	if (mGameResolution == gameResolution)
		return;

	mGameResolution = gameResolution;
	invalidateGameTexture();
	mRenderResources.clearAllCaches();
}

void GX2Renderer::clearGameScreen()
{
	renderToGameTexture({});
}

void GX2Renderer::renderGameScreen(const std::vector<Geometry*>& geometries)
{
	resetBlurPass();
	mRenderResources.refresh();
	renderToGameTexture(geometries);
}

void GX2Renderer::renderGameScreenToCurrentTarget(const std::vector<Geometry*>& geometries, const Recti& targetRect)
{
	resetBlurPass();
	static bool sLoggedDirectWindow = false;
	if (!sLoggedDirectWindow)
	{
		sLoggedDirectWindow = true;
		RMX_LOG_INFO("GX2Renderer: preparing game screen for current GX2 target");
	}

	Drawer& drawer = EngineMain::instance().getDrawer();
	const Recti viewport = targetRect.empty() ? Recti(0, 0, mGameResolution.x, mGameResolution.y) : targetRect;
	mFramePresentedToCurrentTarget = false;
	mRenderResources.refresh();

	if (requiresOffscreenRendering(geometries))
	{
		static bool sLoggedOffscreenWindowPath = false;
		if (!sLoggedOffscreenWindowPath)
		{
			sLoggedOffscreenWindowPath = true;
			RMX_LOG_INFO("GX2Renderer: native window path uses logical render target before pixel-perfect TV presentation");
		}

		renderToGameTexture(geometries);
		drawer.setWindowRenderTarget(viewport);
		invalidateDrawState();
		setBlendMode(drawer, BlendMode::OPAQUE);
		drawer.setSamplingMode(SamplingMode::POINT);
		drawer.setWrapMode(TextureWrapMode::CLAMP);
		presentGameTexture(drawer, viewport, mGameScreenTexture);
		mFramePresentedToCurrentTarget = true;
		return;
	}

	invalidateGameTexture();
	drawer.setWindowRenderTarget(viewport);
	invalidateDrawState();
	setBlendMode(drawer, BlendMode::OPAQUE);
	drawer.setSamplingMode(SamplingMode::POINT);
	drawer.setWrapMode(TextureWrapMode::CLAMP);
	Color backdropColor = mRenderParts.getPaletteManager().getBackdropColor();
	backdropColor.a = 1.0f;
	drawer.drawRect(viewport, backdropColor);

	if (usesBackgroundBlur(geometries))
	{
		beginBlurPass(drawer, BlurOutputTarget::WINDOW, viewport);
	}

	submitGeometryQueue(geometries, viewport);
	mFramePresentedToCurrentTarget = true;
}

bool GX2Renderer::canDrawPresentedGameScreenToCurrentTarget() const
{
	return mFramePresentedToCurrentTarget || mGameTextureReady;
}

bool GX2Renderer::drawPresentedGameScreenToCurrentTarget(const Recti& targetRect)
{
	if (mFramePresentedToCurrentTarget)
	{
		mFramePresentedToCurrentTarget = false;
		return true;
	}

	if (!mGameTextureReady)
		return false;

	static bool sLoggedLateGameDraw = false;
	if (!sLoggedLateGameDraw)
	{
		sLoggedLateGameDraw = true;
		RMX_LOG_INFO("GX2Renderer: drawing presented game screen after logical target bind");
	}

	Drawer& drawer = EngineMain::instance().getDrawer();
	const Recti viewport = targetRect.empty() ? Recti(0, 0, mGameResolution.x, mGameResolution.y) : targetRect;
	invalidateDrawState();
	setBlendMode(drawer, BlendMode::OPAQUE);
	drawer.setSamplingMode(SamplingMode::POINT);
	drawer.setWrapMode(TextureWrapMode::CLAMP);
	presentGameTexture(drawer, viewport, mGameScreenTexture);
	return true;
}

void GX2Renderer::renderDebugDraw(int debugDrawMode, const Recti& rect)
{
	(void)debugDrawMode;
	(void)rect;
	static bool sLoggedDebugDrawDisabled = false;
	if (!sLoggedDebugDrawDisabled)
	{
		sLoggedDebugDrawDisabled = true;
		RMX_LOG_INFO("GX2Renderer: debug draw skipped on pure native GX2");
	}
}

bool GX2Renderer::requiresOffscreenRendering(const std::vector<Geometry*>& geometries) const
{
#if defined(PLATFORM_WIIU)
	if constexpr (FORCE_WINDOW_OFFSCREEN)
		return true;
#endif
	return isUsingSpriteMask(geometries);
}

void GX2Renderer::renderToGameTexture(const std::vector<Geometry*>& geometries)
{
	resetBlurPass();
	mFramePresentedToCurrentTarget = false;
	ensureGameTexture();

	Drawer& drawer = EngineMain::instance().getDrawer();
	const Recti viewport(0, 0, mGameResolution.x, mGameResolution.y);
	drawer.setRenderTarget(mGameScreenTexture, viewport);
	invalidateDrawState();
	setBlendMode(drawer, BlendMode::OPAQUE);
	drawer.setSamplingMode(SamplingMode::POINT);
	drawer.setWrapMode(TextureWrapMode::CLAMP);
	if constexpr (ENABLE_PRIORITY_DEPTH)
	{
		drawer.clearGX2Depth();
	}

	Color backdropColor = mRenderParts.getPaletteManager().getBackdropColor();
	backdropColor.a = 1.0f;
	drawer.drawRect(viewport, backdropColor);

	if (usesBackgroundBlur(geometries))
	{
		beginBlurPass(drawer, BlurOutputTarget::GAME_TEXTURE, viewport);
	}

	submitGeometryQueue(geometries, viewport);
}

void GX2Renderer::submitGeometryQueue(const std::vector<Geometry*>& geometries, const Recti& viewport)
{
	Drawer& drawer = EngineMain::instance().getDrawer();
	const bool usingSpriteMask = isUsingSpriteMask(geometries);
	bool scissorActive = false;
	uint16 lastRenderQueue = 0xffff;

	for (const Geometry* geometry : geometries)
	{
		if (nullptr == geometry)
			continue;

		const uint16 renderQueue = geometry->mRenderQueue;
		if (usingSpriteMask && lastRenderQueue < 0x8000 && renderQueue >= 0x8000)
		{
			if (scissorActive)
			{
				drawer.popScissor();
				scissorActive = false;
			}
			drawer.performRendering();
			invalidateDrawState();
			copyGameTextureToProcessingTexture(viewport);
		}

		submitGeometry(*geometry, scissorActive);
		lastRenderQueue = renderQueue;
	}

	if (scissorActive)
	{
		drawer.popScissor();
	}
	drawer.performRendering();
	invalidateDrawState();
}

void GX2Renderer::ensureGameTexture()
{
	if (mGameTextureReady && mGameScreenTexture.getSize() == mGameResolution)
		return;

	mGameScreenTexture.invalidate();
	mGameScreenTexture.ensureValidity();
	mGameScreenTexture.setContentKnownOpaque(true);
	mGameScreenTexture.setupAsRenderTarget(mGameResolution);
	mGameTextureReady = true;
}

void GX2Renderer::invalidateDrawState()
{
	mDrawState.mBlendModeValid = false;
}

void GX2Renderer::setBlendMode(Drawer& drawer, BlendMode blendMode)
{
	if (!mDrawState.mBlendModeValid || mDrawState.mBlendMode != blendMode)
	{
		drawer.setBlendMode(blendMode);
		mDrawState.mBlendMode = blendMode;
		mDrawState.mBlendModeValid = true;
	}
}

void GX2Renderer::invalidateGameTexture()
{
	mGameTextureReady = false;
	mFramePresentedToCurrentTarget = false;
}

void GX2Renderer::ensureProcessingTexture()
{
	if (mProcessingTexture.getSize() == mGameResolution && mProcessingTexture.isRenderTarget())
		return;

	mProcessingTexture.invalidate();
	mProcessingTexture.ensureValidity();
	mProcessingTexture.setupAsRenderTarget(mGameResolution);
}

void GX2Renderer::copyGameTextureToProcessingTexture(const Recti& viewport)
{
	ensureProcessingTexture();

	Drawer& drawer = EngineMain::instance().getDrawer();
	drawer.setRenderTarget(mProcessingTexture, viewport);
	invalidateDrawState();
	setBlendMode(drawer, BlendMode::OPAQUE);
	drawer.setSamplingMode(SamplingMode::POINT);
	drawer.setWrapMode(TextureWrapMode::CLAMP);
	drawer.drawRect(viewport, mGameScreenTexture);
	drawer.performRendering();
	invalidateDrawState();
	drawer.setRenderTarget(mGameScreenTexture, viewport);
	invalidateDrawState();
}

void GX2Renderer::resetBlurPass()
{
	mBlurPass.mActive = false;
	mBlurPass.mOutputTarget = BlurOutputTarget::GAME_TEXTURE;
	mBlurPass.mOutputViewport = Recti();
}

void GX2Renderer::beginBlurPass(Drawer& drawer, BlurOutputTarget outputTarget, const Recti& outputViewport)
{
	ensureProcessingTexture();

	mBlurPass.mActive = true;
	mBlurPass.mOutputTarget = outputTarget;
	mBlurPass.mOutputViewport = outputViewport;

	const Recti processingViewport(0, 0, mGameResolution.x, mGameResolution.y);
	drawer.setRenderTarget(mProcessingTexture, processingViewport);
	invalidateDrawState();
	setBlendMode(drawer, BlendMode::OPAQUE);
	drawer.setSamplingMode(SamplingMode::POINT);
	drawer.setWrapMode(TextureWrapMode::CLAMP);
	Color backdropColor = mRenderParts.getPaletteManager().getBackdropColor();
	backdropColor.a = 1.0f;
	drawer.drawRect(processingViewport, backdropColor);
}

void GX2Renderer::restoreBlurOutputTarget(Drawer& drawer)
{
	if (mBlurPass.mOutputTarget == BlurOutputTarget::WINDOW)
	{
		drawer.setWindowRenderTarget(mBlurPass.mOutputViewport);
	}
	else
	{
		drawer.setRenderTarget(mGameScreenTexture, mBlurPass.mOutputViewport);
	}
	invalidateDrawState();
}

void GX2Renderer::submitBlur(const EffectBlurGeometry& geometry)
{
	ensureProcessingTexture();
	Drawer& drawer = EngineMain::instance().getDrawer();
	if (mBlurPass.mActive)
	{
		drawer.performRendering();
		invalidateDrawState();
		restoreBlurOutputTarget(drawer);
		mBlurPass.mActive = false;
	}
	setBlendMode(drawer, BlendMode::OPAQUE);
	drawer.setSamplingMode(SamplingMode::POINT);
	drawer.setWrapMode(TextureWrapMode::CLAMP);
	drawer.drawGX2Blur(mProcessingTexture, mGameResolution, getBlurKernel(geometry.mBlurValue));
}

void GX2Renderer::submitGeometry(const Geometry& geometry, bool& scissorActive)
{
	Drawer& drawer = EngineMain::instance().getDrawer();
	switch (geometry.getType())
	{
		case Geometry::Type::RECT:
		{
			const RectGeometry& rect = geometry.as<RectGeometry>();
			setBlendMode(drawer, BlendMode::ALPHA);
			drawer.drawRect(rect.mRect, rect.mColor);
			break;
		}

		case Geometry::Type::TEXTURED_RECT:
		{
			const TexturedRectGeometry& rect = geometry.as<TexturedRectGeometry>();
			setBlendMode(drawer, BlendMode::ALPHA);
			drawer.setSamplingMode(SamplingMode::POINT);
			drawer.setWrapMode(TextureWrapMode::CLAMP);
			drawer.drawRect(rect.mRect, rect.mDrawerTexture, rect.mTintColor, rect.mAddedColor);
			break;
		}

		case Geometry::Type::SPRITE:
			submitSprite(geometry.as<SpriteGeometry>());
			break;

		case Geometry::Type::PLANE:
			submitPlane(geometry.as<PlaneGeometry>());
			break;

		case Geometry::Type::EFFECT_BLUR:
			if (scissorActive)
			{
				drawer.popScissor();
				scissorActive = false;
			}
			submitBlur(geometry.as<EffectBlurGeometry>());
			break;

		case Geometry::Type::VIEWPORT:
			if (scissorActive)
			{
				drawer.popScissor();
			}
			drawer.pushScissor(geometry.as<ViewportGeometry>().mRect);
			scissorActive = true;
			break;

		default:
			break;
	}
}

void GX2Renderer::submitPlane(const PlaneGeometry& geometry)
{
	EngineMain::instance().getDrawer().drawGX2Plane(geometry, mGameResolution, mRenderResources);
}

void GX2Renderer::submitSprite(const SpriteGeometry& geometry)
{
	switch (geometry.mSpriteInfo.getType())
	{
		case RenderItem::Type::VDP_SPRITE:
			submitVdpSprite(static_cast<const renderitems::VdpSpriteInfo&>(geometry.mSpriteInfo));
			break;

		case RenderItem::Type::COMPONENT_SPRITE:
			submitComponentSprite(static_cast<const renderitems::ComponentSpriteInfo&>(geometry.mSpriteInfo));
			break;

		case RenderItem::Type::PALETTE_SPRITE:
			submitPaletteSprite(static_cast<const renderitems::PaletteSpriteInfo&>(geometry.mSpriteInfo));
			break;

		case RenderItem::Type::SPRITE_MASK:
			submitSpriteMask(static_cast<const renderitems::SpriteMaskInfo&>(geometry.mSpriteInfo));
			break;

		default:
			break;
	}
}

void GX2Renderer::submitVdpSprite(const renderitems::VdpSpriteInfo& spriteInfo)
{
	if (!isBlendModeSupported(spriteInfo.mBlendMode))
		return;

	Drawer& drawer = EngineMain::instance().getDrawer();
	Color tintColor;
	Color addedColor;
	applySpriteTint(spriteInfo, tintColor, addedColor);

	setBlendMode(drawer, spriteInfo.mBlendMode);
	const Recti rect(spriteInfo.mInterpolatedPosition, Vec2i(spriteInfo.mSize.x * 8, spriteInfo.mSize.y * 8));
	const PaletteManager& paletteManager = RenderParts::instance().getPaletteManager();
	const bool shadowHighlightMode = paletteManager.useShadowHighlightMode();
	drawer.drawGX2VdpSprite(rect, spriteInfo.mSize, spriteInfo.mFirstPattern, paletteManager.mSplitPositionY, tintColor, addedColor, spriteInfo.mPriorityFlag, shadowHighlightMode, mRenderResources);
}

void GX2Renderer::submitComponentSprite(const renderitems::ComponentSpriteInfo& spriteInfo)
{
	if (spriteInfo.mSize.x <= 0 || spriteInfo.mSize.y <= 0 || nullptr == spriteInfo.mCacheItem || nullptr == spriteInfo.mCacheItem->mSprite || !isBlendModeSupported(spriteInfo.mBlendMode))
		return;

	Drawer& drawer = EngineMain::instance().getDrawer();
	Color tintColor;
	Color addedColor;
	applySpriteTint(spriteInfo, tintColor, addedColor);

	DrawerTexture& texture = mRenderResources.getComponentSpriteTexture(spriteInfo);
	setBlendMode(drawer, spriteInfo.mBlendMode);
	if (spriteInfo.mTransformation.isIdentity())
	{
		drawer.drawGX2TextureSprite(Recti(spriteInfo.mInterpolatedPosition + spriteInfo.mPivotOffset, spriteInfo.mSize), texture, tintColor, addedColor, spriteInfo.mPriorityFlag);
	}
	else
	{
		std::vector<DrawerMeshVertex> vertices;
		appendSpriteQuad(vertices, spriteInfo);
		drawer.drawGX2TextureSprite(vertices, texture, tintColor, addedColor, spriteInfo.mPriorityFlag);
	}
}

void GX2Renderer::submitPaletteSprite(const renderitems::PaletteSpriteInfo& spriteInfo)
{
	if (spriteInfo.mSize.x <= 0 || spriteInfo.mSize.y <= 0 || nullptr == spriteInfo.mCacheItem || nullptr == spriteInfo.mCacheItem->mSprite || !isBlendModeSupported(spriteInfo.mBlendMode))
		return;

	Drawer& drawer = EngineMain::instance().getDrawer();
	Color tintColor;
	Color addedColor;
	applySpriteTint(spriteInfo, tintColor, addedColor);

	const PaletteManager& paletteManager = RenderParts::instance().getPaletteManager();
	const PaletteBase& primaryPalette = (nullptr == spriteInfo.mPrimaryPalette) ? paletteManager.getMainPalette(0) : *spriteInfo.mPrimaryPalette;
	const PaletteBase& secondaryPalette = (nullptr == spriteInfo.mSecondaryPalette) ? paletteManager.getMainPalette(1) : *spriteInfo.mSecondaryPalette;
	setBlendMode(drawer, spriteInfo.mBlendMode);
	DrawerTexture& dataTexture = mRenderResources.getPaletteSpriteDataTexture(spriteInfo, primaryPalette, secondaryPalette);
	const bool shadowHighlightMode = paletteManager.useShadowHighlightMode();
	if (spriteInfo.mTransformation.isIdentity())
	{
		const Recti rect(spriteInfo.mInterpolatedPosition + spriteInfo.mPivotOffset, spriteInfo.mSize);
		drawer.drawGX2PaletteSprite(rect, dataTexture, paletteManager.mSplitPositionY, spriteInfo.mAtex, tintColor, addedColor, spriteInfo.mPriorityFlag, shadowHighlightMode);
	}
	else
	{
		std::vector<DrawerMeshVertex> vertices;
		appendPaletteSpriteQuad(vertices, spriteInfo);
		drawer.drawGX2PaletteSprite(vertices, spriteInfo.mSize, dataTexture, paletteManager.mSplitPositionY, spriteInfo.mAtex, tintColor, addedColor, spriteInfo.mPriorityFlag, shadowHighlightMode);
	}
}

void GX2Renderer::submitSpriteMask(const renderitems::SpriteMaskInfo& spriteInfo)
{
	if (!mProcessingTexture.isValid() || !mProcessingTexture.isRenderTarget())
		return;

	Recti rect(spriteInfo.mInterpolatedPosition, spriteInfo.mSize);
	rect.intersect(Recti(0, 0, mGameResolution.x, mGameResolution.y));
	if (rect.empty())
		return;

	Drawer& drawer = EngineMain::instance().getDrawer();
	setBlendMode(drawer, BlendMode::OPAQUE);
	drawer.setSamplingMode(SamplingMode::POINT);
	drawer.setWrapMode(TextureWrapMode::CLAMP);
	drawer.drawRect(rect, mProcessingTexture, rect, Color::WHITE);
}
