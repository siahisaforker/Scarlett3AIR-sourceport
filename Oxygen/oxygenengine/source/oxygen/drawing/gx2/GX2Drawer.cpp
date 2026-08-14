/*
*	Part of the Oxygen Engine / Sonic 3 A.I.R. software distribution.
*	Copyright (C) 2026 by siahisaforker
*	Based on original Oxygen Engine work by Eukaryot.
*
*	Published under the GNU GPLv3 open source software license, see license.txt
*	or https://www.gnu.org/licenses/gpl-3.0.en.html
*/
// this drawer file literally contains everything, eventually ill split it up but too lazy
#include "oxygen/pch.h"
#include "oxygen/drawing/gx2/GX2Drawer.h"
#include "oxygen/drawing/gx2/GX2DrawerResources.h"
#include "oxygen/helper/Logging.h"


#if defined(PLATFORM_WIIU)
using namespace gx2drawer;
#endif


GX2Drawer::GX2Drawer() :
	mResources(*new GX2DrawerResources())
{
#if defined(PLATFORM_WIIU)
	registerProcUIForegroundReleaseHandler(this, "constructor");
#endif
}

GX2Drawer::~GX2Drawer()
{
#if defined(PLATFORM_WIIU)
	const bool procUIExit = nullptr != FTX::System && FTX::System->isWiiUProcUIExitRequested();
	if (procUIExit)
	{
		RMX_LOG_INFO("GX2Drawer: leaving drawer object internals for ProcUI process teardown");
		if (gActiveProcUIDrawer == this)
		{
			gActiveProcUIDrawer = nullptr;
		}
		gSkipGX2TextureDestroy = true;
		return;
	}
	if (gActiveProcUIDrawer == this)
	{
		if (nullptr != FTX::System)
			FTX::System->setWiiUProcUIForegroundReleaseHandler(nullptr);
		gActiveProcUIDrawer = nullptr;
	}
#endif
	mSoftwareDrawer.clearExternalOutputBitmap();
	delete &mResources;
}

void GX2Drawer::releaseForegroundForProcUI()
{
#if defined(PLATFORM_WIIU)
	if (nullptr != gActiveProcUIDrawer)
	{
		gActiveProcUIDrawer->mResources.releaseForegroundForProcUI();
	}
	else
	{
		static uint32 sMissingDrawerLogCount = 0;
		if (sMissingDrawerLogCount < 8)
		{
			RMX_LOG_WARNING("GX2Drawer: ProcUI foreground release requested without active drawer");
			++sMissingDrawerLogCount;
		}
	}
#endif
}

Drawer::Type GX2Drawer::getType()
{
	return Drawer::Type::GX2;
}

bool GX2Drawer::wasSetupSuccessful()
{
	return mResources.mSetupSuccessful;
}

void GX2Drawer::createTexture(DrawerTexture& outTexture)
{
#if defined(PLATFORM_WIIU)
	outTexture.setImplementation(new GX2DrawerTextureImplementation(outTexture));
#else
	mSoftwareDrawer.createTexture(outTexture);
#endif
}

void GX2Drawer::refreshTexture(DrawerTexture& texture)
{
#if defined(PLATFORM_WIIU)
	texture.setImplementation(new GX2DrawerTextureImplementation(texture));
#else
	mSoftwareDrawer.refreshTexture(texture);
#endif
}

void GX2Drawer::setupRenderWindow(SDL_Window* window)
{
	(void)window;
#if defined(PLATFORM_WIIU)
	registerProcUIForegroundReleaseHandler(this, "setupRenderWindow");
	mResources.ensureScreenBitmap();
	mSoftwareDrawer.setExternalOutputBitmap(&mResources.mScreenBitmap);
#endif
	mSoftwareDrawer.setupRenderWindow(nullptr);
}


void GX2Drawer::presentScreen()
{
#if defined(PLATFORM_WIIU)
	registerProcUIForegroundReleaseHandler(this, "presentScreen");
	if (!procUIAllowsRendering())
	{
		mResources.cancelFrameForProcUI();
		return;
	}
	mResources.present();
#endif
}

GX2DrawerResources& GX2Drawer::getResources()
{
	return mResources;
}
void GX2Drawer::performRendering(const DrawCollection& drawCollection)
{
#if defined(PLATFORM_WIIU)
	const std::vector<DrawCommand*>& drawCommands = drawCollection.getDrawCommands();
	if (drawCommands.empty())
		return;
	if (!procUIAllowsRendering())
		return;

	if (!mResources.beginFrame())
		return;

#if defined(PLATFORM_WIIU)
	{
		static uint32 sTelemetryFrame = 0;
		static uint32 sHeavyTelemetryLogCount = 0;
		const bool heavyTelemetry = ENABLE_GX2_HEAVY_TELEMETRY_LOGS && drawCommands.size() >= 64 && sHeavyTelemetryLogCount < 96;
		const bool startupTelemetry = ENABLE_GX2_STARTUP_TELEMETRY_LOGS && sTelemetryFrame < 4;
		const bool periodicTelemetry = ENABLE_GX2_PERIODIC_TELEMETRY_LOGS && (sTelemetryFrame % 120) == 0 && sTelemetryFrame < 3600;
		const bool logTelemetry = heavyTelemetry || startupTelemetry || periodicTelemetry;
		if (logTelemetry)
		{
			uint32 gx2PlaneCount = 0;
			uint32 gx2VdpSpriteCount = 0;
			uint32 gx2PaletteSpriteCount = 0;
			uint32 gx2TextureSpriteCount = 0;
			uint32 gx2BlurCount = 0;
			uint32 rectCount = 0;
			uint32 upscaledRectCount = 0;
			uint32 meshCount = 0;
			uint32 textCount = 0;
			uint32 scissorCount = 0;
			uint32 renderTargetCount = 0;
			uint32 depthClearCount = 0;
			uint32 blendChangeCount = 0;
			uint32 simulatedVdpBatches = 0;
			uint32 simulatedVdpBatchSprites = 0;
			uint32 simulatedMaxVdpBatch = 0;
			uint32 pendingVdpBatch = 0;
			uint32 flushByTarget = 0;
			uint32 flushByRect = 0;
			uint32 flushByMesh = 0;
			uint32 flushByPlane = 0;
			uint32 flushByPalette = 0;
			uint32 flushByTextureSprite = 0;
			uint32 flushByBlur = 0;
			uint32 flushByDepth = 0;
			uint32 flushByBlend = 0;
			uint32 flushByText = 0;
			uint32 flushByScissor = 0;
			uint32 flushByResource = 0;
			uint32 flushByOther = 0;
			BlendMode simulatedBlendMode = mResources.mCurrentBlendMode;
			GX2RenderResources* simulatedVdpResources = nullptr;
			auto flushSimulatedVdpBatch = [&](uint32* flushReason)
			{
				if (pendingVdpBatch == 0)
					return;
				++simulatedVdpBatches;
				simulatedVdpBatchSprites += pendingVdpBatch;
				simulatedMaxVdpBatch = std::max(simulatedMaxVdpBatch, pendingVdpBatch);
				if (nullptr != flushReason)
					++(*flushReason);
				pendingVdpBatch = 0;
				simulatedVdpResources = nullptr;
			};

			for (DrawCommand* command : drawCommands)
			{
				switch (command->getType())
				{
					case DrawCommand::Type::SET_WINDOW_RENDER_TARGET:
					case DrawCommand::Type::SET_RENDER_TARGET:
						flushSimulatedVdpBatch(&flushByTarget);
						++renderTargetCount;
						break;

					case DrawCommand::Type::RECT:
						flushSimulatedVdpBatch(&flushByRect);
						++rectCount;
						break;

					case DrawCommand::Type::UPSCALED_RECT:
						flushSimulatedVdpBatch(&flushByRect);
						++upscaledRectCount;
						break;

					case DrawCommand::Type::SPRITE:
					case DrawCommand::Type::SPRITE_RECT:
					case DrawCommand::Type::MESH:
					case DrawCommand::Type::MESH_VERTEX_COLOR:
						flushSimulatedVdpBatch(&flushByMesh);
						++meshCount;
						break;

					case DrawCommand::Type::GX2_PLANE:
						flushSimulatedVdpBatch(&flushByPlane);
						++gx2PlaneCount;
						break;

					case DrawCommand::Type::GX2_VDP_SPRITE:
					{
						GX2VdpSpriteDrawCommand& dc = command->as<GX2VdpSpriteDrawCommand>();
						if (!dc.mRect.empty())
						{
							if (pendingVdpBatch != 0 && simulatedVdpResources != dc.mResources)
								flushSimulatedVdpBatch(&flushByResource);
							simulatedVdpResources = dc.mResources;
							++pendingVdpBatch;
							++gx2VdpSpriteCount;
						}
						break;
					}

					case DrawCommand::Type::GX2_PALETTE_SPRITE:
						flushSimulatedVdpBatch(&flushByPalette);
						++gx2PaletteSpriteCount;
						break;

					case DrawCommand::Type::GX2_TEXTURE_SPRITE:
						flushSimulatedVdpBatch(&flushByTextureSprite);
						++gx2TextureSpriteCount;
						break;

					case DrawCommand::Type::GX2_BLUR:
						flushSimulatedVdpBatch(&flushByBlur);
						++gx2BlurCount;
						break;

					case DrawCommand::Type::GX2_CLEAR_DEPTH:
						flushSimulatedVdpBatch(&flushByDepth);
						++depthClearCount;
						break;

					case DrawCommand::Type::SET_BLEND_MODE:
					{
						const BlendMode blendMode = command->as<SetBlendModeDrawCommand>().mBlendMode;
						if (pendingVdpBatch != 0 && simulatedBlendMode != blendMode)
							flushSimulatedVdpBatch(&flushByBlend);
						simulatedBlendMode = blendMode;
						++blendChangeCount;
						break;
					}

					case DrawCommand::Type::PRINT_TEXT:
					case DrawCommand::Type::PRINT_TEXT_W:
						flushSimulatedVdpBatch(&flushByText);
						++textCount;
						break;

					case DrawCommand::Type::PUSH_SCISSOR:
					case DrawCommand::Type::POP_SCISSOR:
						flushSimulatedVdpBatch(&flushByScissor);
						++scissorCount;
						break;

					default:
						flushSimulatedVdpBatch(&flushByOther);
						break;
				}
			}
			flushSimulatedVdpBatch(nullptr);

			RMX_LOG_INFO("GX2Drawer: telemetry frame=" << sTelemetryFrame
				<< " present=" << mResources.mPresentCount
				<< " commands=" << drawCommands.size()
				<< " planes=" << gx2PlaneCount
				<< " vdp=" << gx2VdpSpriteCount
				<< " vdpBatches=" << simulatedVdpBatches
				<< " vdpBatchSprites=" << simulatedVdpBatchSprites
				<< " maxVdpBatch=" << simulatedMaxVdpBatch
				<< " palette=" << gx2PaletteSpriteCount
				<< " textureSprites=" << gx2TextureSpriteCount
				<< " blur=" << gx2BlurCount
				<< " rects=" << rectCount
				<< " upscaled=" << upscaledRectCount
				<< " meshes=" << meshCount
				<< " text=" << textCount
				<< " scissor=" << scissorCount
				<< " targets=" << renderTargetCount
				<< " depthClears=" << depthClearCount
				<< " blends=" << blendChangeCount
				<< " vdpFlushTarget=" << flushByTarget
				<< " vdpFlushRect=" << flushByRect
				<< " vdpFlushMesh=" << flushByMesh
				<< " vdpFlushPlane=" << flushByPlane
				<< " vdpFlushPalette=" << flushByPalette
				<< " vdpFlushTexture=" << flushByTextureSprite
				<< " vdpFlushBlur=" << flushByBlur
				<< " vdpFlushDepth=" << flushByDepth
				<< " vdpFlushBlend=" << flushByBlend
				<< " vdpFlushText=" << flushByText
				<< " vdpFlushScissor=" << flushByScissor
				<< " vdpFlushResource=" << flushByResource
				<< " vdpFlushOther=" << flushByOther);
			if (heavyTelemetry)
				++sHeavyTelemetryLogCount;
		}
		++sTelemetryFrame;
	}
#endif

	if constexpr (ENABLE_GX2_DRAWER_DIAGNOSTICS)
	{
		if (mResources.mPresentCount < 8 || (mResources.mPresentCount % 300) == 0)
		{
			uint32 gx2PlaneCount = 0;
			uint32 gx2VdpSpriteCount = 0;
			uint32 gx2PaletteSpriteCount = 0;
			uint32 gx2TextureSpriteCount = 0;
			uint32 gx2BlurCount = 0;
			for (DrawCommand* command : drawCommands)
			{
				switch (command->getType())
				{
					case DrawCommand::Type::GX2_PLANE:			++gx2PlaneCount; break;
					case DrawCommand::Type::GX2_VDP_SPRITE:		++gx2VdpSpriteCount; break;
					case DrawCommand::Type::GX2_PALETTE_SPRITE:	++gx2PaletteSpriteCount; break;
					case DrawCommand::Type::GX2_TEXTURE_SPRITE:	++gx2TextureSpriteCount; break;
					case DrawCommand::Type::GX2_BLUR:			++gx2BlurCount; break;
					default: break;
				}
			}
			RMX_LOG_INFO("GX2Drawer: performRendering commands=" << drawCommands.size()
				<< " presentCount=" << mResources.mPresentCount
				<< " gx2Planes=" << gx2PlaneCount
				<< " gx2VdpSprites=" << gx2VdpSpriteCount
				<< " gx2PaletteSprites=" << gx2PaletteSpriteCount
				<< " gx2TextureSprites=" << gx2TextureSpriteCount
				<< " gx2Blur=" << gx2BlurCount);
			int commandIndex = 0;
			for (DrawCommand* command : drawCommands)
			{
				switch (command->getType())
				{
					case DrawCommand::Type::SET_WINDOW_RENDER_TARGET:
					{
						SetWindowRenderTargetDrawCommand& dc = command->as<SetWindowRenderTargetDrawCommand>();
						RMX_LOG_INFO("GX2Drawer: cmd[" << commandIndex << "] SET_WINDOW viewport=" << dc.mViewport.x << "," << dc.mViewport.y << " " << dc.mViewport.width << "x" << dc.mViewport.height);
						break;
					}
					case DrawCommand::Type::SET_RENDER_TARGET:
					{
						SetRenderTargetDrawCommand& dc = command->as<SetRenderTargetDrawCommand>();
						RMX_LOG_INFO("GX2Drawer: cmd[" << commandIndex << "] SET_TARGET viewport=" << dc.mViewport.x << "," << dc.mViewport.y << " " << dc.mViewport.width << "x" << dc.mViewport.height
							<< " texSize=" << (nullptr != dc.mTexture ? dc.mTexture->getWidth() : 0) << "x" << (nullptr != dc.mTexture ? dc.mTexture->getHeight() : 0));
						break;
					}
					case DrawCommand::Type::RECT:
					{
						RectDrawCommand& dc = command->as<RectDrawCommand>();
						RMX_LOG_INFO("GX2Drawer: cmd[" << commandIndex << "] RECT rect=" << dc.mRect.x << "," << dc.mRect.y << " " << dc.mRect.width << "x" << dc.mRect.height
							<< " texSize=" << (nullptr != dc.mTexture ? dc.mTexture->getWidth() : 0) << "x" << (nullptr != dc.mTexture ? dc.mTexture->getHeight() : 0)
							<< " colorA=" << dc.mColor.a);
						if (nullptr != dc.mTexture)
						{
							logTextureSample("GX2Drawer:   rect texture", dc.mTexture);
						}
						break;
					}
					case DrawCommand::Type::UPSCALED_RECT:
					{
						UpscaledRectDrawCommand& dc = command->as<UpscaledRectDrawCommand>();
						RMX_LOG_INFO("GX2Drawer: cmd[" << commandIndex << "] UPSCALED rect=" << dc.mRect.x << "," << dc.mRect.y << " " << dc.mRect.width << "x" << dc.mRect.height
							<< " texSize=" << (nullptr != dc.mTexture ? dc.mTexture->getWidth() : 0) << "x" << (nullptr != dc.mTexture ? dc.mTexture->getHeight() : 0));
						logTextureSample("GX2Drawer:   upscaled texture", dc.mTexture);
						break;
					}
					case DrawCommand::Type::SET_BLEND_MODE:
					{
						SetBlendModeDrawCommand& dc = command->as<SetBlendModeDrawCommand>();
						RMX_LOG_INFO("GX2Drawer: cmd[" << commandIndex << "] BLEND mode=" << (int)dc.mBlendMode);
						break;
					}
					case DrawCommand::Type::GX2_PLANE:
					{
						GX2PlaneDrawCommand& dc = command->as<GX2PlaneDrawCommand>();
						RMX_LOG_INFO("GX2Drawer: cmd[" << commandIndex << "] GX2_PLANE rect=" << dc.mActiveRect.x << "," << dc.mActiveRect.y << " " << dc.mActiveRect.width << "x" << dc.mActiveRect.height
							<< " plane=" << dc.mPlaneIndex << " priority=" << dc.mPriorityFlag);
						break;
					}
					case DrawCommand::Type::GX2_VDP_SPRITE:
					{
						GX2VdpSpriteDrawCommand& dc = command->as<GX2VdpSpriteDrawCommand>();
						RMX_LOG_INFO("GX2Drawer: cmd[" << commandIndex << "] GX2_VDP rect=" << dc.mRect.x << "," << dc.mRect.y << " " << dc.mRect.width << "x" << dc.mRect.height
							<< " patterns=" << dc.mSizeInPatterns.x << "x" << dc.mSizeInPatterns.y
							<< " first=" << dc.mFirstPattern << " blend=" << (int)mResources.mCurrentBlendMode);
						break;
					}
					case DrawCommand::Type::GX2_PALETTE_SPRITE:
					{
						GX2PaletteSpriteDrawCommand& dc = command->as<GX2PaletteSpriteDrawCommand>();
						RMX_LOG_INFO("GX2Drawer: cmd[" << commandIndex << "] GX2_PALETTE rect=" << dc.mRect.x << "," << dc.mRect.y << " " << dc.mRect.width << "x" << dc.mRect.height
							<< " source=" << dc.mSourceSize.x << "x" << dc.mSourceSize.y
							<< " mesh=" << dc.mUseMesh
							<< " dataTex=" << (nullptr != dc.mDataTexture ? dc.mDataTexture->getWidth() : 0) << "x" << (nullptr != dc.mDataTexture ? dc.mDataTexture->getHeight() : 0)
							<< " atex=" << dc.mAtex);
						break;
					}
					case DrawCommand::Type::GX2_TEXTURE_SPRITE:
					{
						GX2TextureSpriteDrawCommand& dc = command->as<GX2TextureSpriteDrawCommand>();
						RMX_LOG_INFO("GX2Drawer: cmd[" << commandIndex << "] GX2_TEXTURE rect=" << dc.mRect.x << "," << dc.mRect.y << " " << dc.mRect.width << "x" << dc.mRect.height
							<< " mesh=" << dc.mUseMesh
							<< " triangles=" << dc.mTriangles.size()
							<< " tex=" << (nullptr != dc.mTexture ? dc.mTexture->getWidth() : 0) << "x" << (nullptr != dc.mTexture ? dc.mTexture->getHeight() : 0)
							<< " tintA=" << dc.mTintColor.a
							<< " addedA=" << dc.mAddedColor.a);
						break;
					}
					case DrawCommand::Type::GX2_BLUR:
					{
						GX2BlurDrawCommand& dc = command->as<GX2BlurDrawCommand>();
						RMX_LOG_INFO("GX2Drawer: cmd[" << commandIndex << "] GX2_BLUR texture="
							<< (nullptr != dc.mProcessingTexture ? dc.mProcessingTexture->getWidth() : 0)
							<< "x" << (nullptr != dc.mProcessingTexture ? dc.mProcessingTexture->getHeight() : 0)
							<< " resolution=" << dc.mResolution.x << "x" << dc.mResolution.y
							<< " kernel=" << dc.mKernel.x << "," << dc.mKernel.y << "," << dc.mKernel.z << "," << dc.mKernel.w);
						break;
					}
					default:
					{
						RMX_LOG_INFO("GX2Drawer: cmd[" << commandIndex << "] type=" << (int)command->getType());
						break;
					}
				}
				++commandIndex;
			}
		}
	}
	if constexpr (ENABLE_GX2_MENU_COMMAND_TRACE)
	{
		static uint32 sMenuCommandTraceCount = 0;
		if (sMenuCommandTraceCount < 6 && mResources.mPresentCount > 180 && drawCommands.size() >= 16)
		{
			bool hasMenuText = false;
			for (DrawCommand* command : drawCommands)
			{
				if (command->getType() == DrawCommand::Type::PRINT_TEXT || command->getType() == DrawCommand::Type::PRINT_TEXT_W)
				{
					hasMenuText = true;
					break;
				}
			}
			if (hasMenuText)
			{
				++sMenuCommandTraceCount;
				RMX_LOG_INFO("GX2Drawer menu trace: commands=" << drawCommands.size()
					<< " presentCount=" << mResources.mPresentCount);
				int commandIndex = 0;
				for (DrawCommand* command : drawCommands)
				{
					switch (command->getType())
					{
						case DrawCommand::Type::SET_WINDOW_RENDER_TARGET:
						{
							SetWindowRenderTargetDrawCommand& dc = command->as<SetWindowRenderTargetDrawCommand>();
							RMX_LOG_INFO("GX2Drawer menu trace: [" << commandIndex << "] SET_WINDOW viewport="
								<< dc.mViewport.x << "," << dc.mViewport.y << " " << dc.mViewport.width << "x" << dc.mViewport.height);
							break;
						}
						case DrawCommand::Type::SET_RENDER_TARGET:
						{
							SetRenderTargetDrawCommand& dc = command->as<SetRenderTargetDrawCommand>();
							RMX_LOG_INFO("GX2Drawer menu trace: [" << commandIndex << "] SET_TARGET viewport="
								<< dc.mViewport.x << "," << dc.mViewport.y << " " << dc.mViewport.width << "x" << dc.mViewport.height
								<< " tex=" << (nullptr != dc.mTexture ? dc.mTexture->getWidth() : 0) << "x" << (nullptr != dc.mTexture ? dc.mTexture->getHeight() : 0));
							break;
						}
						case DrawCommand::Type::RECT:
						{
							RectDrawCommand& dc = command->as<RectDrawCommand>();
							RMX_LOG_INFO("GX2Drawer menu trace: [" << commandIndex << "] RECT rect="
								<< dc.mRect.x << "," << dc.mRect.y << " " << dc.mRect.width << "x" << dc.mRect.height
								<< " tex=" << (nullptr != dc.mTexture ? dc.mTexture->getWidth() : 0) << "x" << (nullptr != dc.mTexture ? dc.mTexture->getHeight() : 0)
								<< " color=" << dc.mColor.r << "," << dc.mColor.g << "," << dc.mColor.b << "," << dc.mColor.a
								<< " addA=" << dc.mAddedColor.a);
							break;
						}
						case DrawCommand::Type::SPRITE:
						{
							SpriteDrawCommand& dc = command->as<SpriteDrawCommand>();
							RMX_LOG_INFO("GX2Drawer menu trace: [" << commandIndex << "] SPRITE pos="
								<< dc.mPosition.x << "," << dc.mPosition.y << " scale=" << dc.mScale.x << "," << dc.mScale.y
								<< " tintA=" << dc.mTintColor.a);
							break;
						}
						case DrawCommand::Type::SPRITE_RECT:
						{
							SpriteRectDrawCommand& dc = command->as<SpriteRectDrawCommand>();
							RMX_LOG_INFO("GX2Drawer menu trace: [" << commandIndex << "] SPRITE_RECT rect="
								<< dc.mRect.x << "," << dc.mRect.y << " " << dc.mRect.width << "x" << dc.mRect.height
								<< " tintA=" << dc.mTintColor.a);
							break;
						}
						case DrawCommand::Type::MESH:
						{
							MeshDrawCommand& dc = command->as<MeshDrawCommand>();
							float minX = 0.0f;
							float minY = 0.0f;
							float maxX = 0.0f;
							float maxY = 0.0f;
							float minU = 0.0f;
							float minV = 0.0f;
							float maxU = 0.0f;
							float maxV = 0.0f;
							if (!dc.mTriangles.empty())
							{
								minX = maxX = dc.mTriangles[0].mPosition.x;
								minY = maxY = dc.mTriangles[0].mPosition.y;
								minU = maxU = dc.mTriangles[0].mTexcoords.x;
								minV = maxV = dc.mTriangles[0].mTexcoords.y;
								for (const DrawerMeshVertex& vertex : dc.mTriangles)
								{
									minX = std::min(minX, vertex.mPosition.x);
									minY = std::min(minY, vertex.mPosition.y);
									maxX = std::max(maxX, vertex.mPosition.x);
									maxY = std::max(maxY, vertex.mPosition.y);
									minU = std::min(minU, vertex.mTexcoords.x);
									minV = std::min(minV, vertex.mTexcoords.y);
									maxU = std::max(maxU, vertex.mTexcoords.x);
									maxV = std::max(maxV, vertex.mTexcoords.y);
								}
							}
							RMX_LOG_INFO("GX2Drawer menu trace: [" << commandIndex << "] MESH tris=" << dc.mTriangles.size()
								<< " bounds=" << minX << "," << minY << ".." << maxX << "," << maxY
								<< " uv=" << minU << "," << minV << ".." << maxU << "," << maxV
								<< " tex=" << (nullptr != dc.mTexture ? dc.mTexture->getWidth() : 0) << "x" << (nullptr != dc.mTexture ? dc.mTexture->getHeight() : 0)
								<< " tint=" << dc.mTintColor.r << "," << dc.mTintColor.g << "," << dc.mTintColor.b << "," << dc.mTintColor.a
								<< " add=" << dc.mAddedColor.r << "," << dc.mAddedColor.g << "," << dc.mAddedColor.b << "," << dc.mAddedColor.a);
							break;
						}
						case DrawCommand::Type::MESH_VERTEX_COLOR:
						{
							MeshVertexColorDrawCommand& dc = command->as<MeshVertexColorDrawCommand>();
							float minX = 0.0f;
							float minY = 0.0f;
							float maxX = 0.0f;
							float maxY = 0.0f;
							float minA = 0.0f;
							float maxA = 0.0f;
							if (!dc.mTriangles.empty())
							{
								minX = maxX = dc.mTriangles[0].mPosition.x;
								minY = maxY = dc.mTriangles[0].mPosition.y;
								minA = maxA = dc.mTriangles[0].mColor.a;
								for (const DrawerMeshVertex_P2_C4& vertex : dc.mTriangles)
								{
									minX = std::min(minX, vertex.mPosition.x);
									minY = std::min(minY, vertex.mPosition.y);
									maxX = std::max(maxX, vertex.mPosition.x);
									maxY = std::max(maxY, vertex.mPosition.y);
									minA = std::min(minA, vertex.mColor.a);
									maxA = std::max(maxA, vertex.mColor.a);
								}
							}
							RMX_LOG_INFO("GX2Drawer menu trace: [" << commandIndex << "] MESH_VERTEX_COLOR tris=" << dc.mTriangles.size()
								<< " bounds=" << minX << "," << minY << ".." << maxX << "," << maxY
								<< " alpha=" << minA << ".." << maxA);
							break;
						}
						case DrawCommand::Type::PRINT_TEXT:
						{
							PrintTextDrawCommand& dc = command->as<PrintTextDrawCommand>();
							RMX_LOG_INFO("GX2Drawer menu trace: [" << commandIndex << "] TEXT rect="
								<< dc.mRect.x << "," << dc.mRect.y << " " << dc.mRect.width << "x" << dc.mRect.height
								<< " tintA=" << dc.mPrintOptions.mTintColor.a);
							break;
						}
						case DrawCommand::Type::PRINT_TEXT_W:
						{
							PrintTextWDrawCommand& dc = command->as<PrintTextWDrawCommand>();
							RMX_LOG_INFO("GX2Drawer menu trace: [" << commandIndex << "] TEXT_W rect="
								<< dc.mRect.x << "," << dc.mRect.y << " " << dc.mRect.width << "x" << dc.mRect.height
								<< " tintA=" << dc.mPrintOptions.mTintColor.a);
							break;
						}
						case DrawCommand::Type::SET_BLEND_MODE:
						{
							SetBlendModeDrawCommand& dc = command->as<SetBlendModeDrawCommand>();
							RMX_LOG_INFO("GX2Drawer menu trace: [" << commandIndex << "] BLEND mode=" << (int)dc.mBlendMode);
							break;
						}
						case DrawCommand::Type::SET_SAMPLING_MODE:
						{
							SetSamplingModeDrawCommand& dc = command->as<SetSamplingModeDrawCommand>();
							RMX_LOG_INFO("GX2Drawer menu trace: [" << commandIndex << "] SAMPLING mode=" << (int)dc.mSamplingMode);
							break;
						}
						case DrawCommand::Type::SET_WRAP_MODE:
						{
							SetWrapModeDrawCommand& dc = command->as<SetWrapModeDrawCommand>();
							RMX_LOG_INFO("GX2Drawer menu trace: [" << commandIndex << "] WRAP mode=" << (int)dc.mWrapMode);
							break;
						}
						case DrawCommand::Type::PUSH_SCISSOR:
						{
							PushScissorDrawCommand& dc = command->as<PushScissorDrawCommand>();
							RMX_LOG_INFO("GX2Drawer menu trace: [" << commandIndex << "] PUSH_SCISSOR rect="
								<< dc.mRect.x << "," << dc.mRect.y << " " << dc.mRect.width << "x" << dc.mRect.height);
							break;
						}
						case DrawCommand::Type::POP_SCISSOR:
						{
							RMX_LOG_INFO("GX2Drawer menu trace: [" << commandIndex << "] POP_SCISSOR");
							break;
						}
						case DrawCommand::Type::GX2_PALETTE_SPRITE:
						{
							GX2PaletteSpriteDrawCommand& dc = command->as<GX2PaletteSpriteDrawCommand>();
							float minX = 0.0f;
							float minY = 0.0f;
							float maxX = 0.0f;
							float maxY = 0.0f;
							if (!dc.mTriangles.empty())
							{
								minX = maxX = dc.mTriangles[0].mPosition.x;
								minY = maxY = dc.mTriangles[0].mPosition.y;
								for (const DrawerMeshVertex& vertex : dc.mTriangles)
								{
									minX = std::min(minX, vertex.mPosition.x);
									minY = std::min(minY, vertex.mPosition.y);
									maxX = std::max(maxX, vertex.mPosition.x);
									maxY = std::max(maxY, vertex.mPosition.y);
								}
							}
							RMX_LOG_INFO("GX2Drawer menu trace: [" << commandIndex << "] GX2_PALETTE rect="
								<< dc.mRect.x << "," << dc.mRect.y << " " << dc.mRect.width << "x" << dc.mRect.height
								<< " mesh=" << dc.mUseMesh
								<< " tris=" << dc.mTriangles.size()
								<< " bounds=" << minX << "," << minY << ".." << maxX << "," << maxY
								<< " source=" << dc.mSourceSize.x << "x" << dc.mSourceSize.y
								<< " tintA=" << dc.mTintColor.a
								<< " addA=" << dc.mAddedColor.a
								<< " atex=" << dc.mAtex);
							break;
						}
						case DrawCommand::Type::GX2_TEXTURE_SPRITE:
						{
							GX2TextureSpriteDrawCommand& dc = command->as<GX2TextureSpriteDrawCommand>();
							float minX = 0.0f;
							float minY = 0.0f;
							float maxX = 0.0f;
							float maxY = 0.0f;
							if (!dc.mTriangles.empty())
							{
								minX = maxX = dc.mTriangles[0].mPosition.x;
								minY = maxY = dc.mTriangles[0].mPosition.y;
								for (const DrawerMeshVertex& vertex : dc.mTriangles)
								{
									minX = std::min(minX, vertex.mPosition.x);
									minY = std::min(minY, vertex.mPosition.y);
									maxX = std::max(maxX, vertex.mPosition.x);
									maxY = std::max(maxY, vertex.mPosition.y);
								}
							}
							RMX_LOG_INFO("GX2Drawer menu trace: [" << commandIndex << "] GX2_TEXTURE rect="
								<< dc.mRect.x << "," << dc.mRect.y << " " << dc.mRect.width << "x" << dc.mRect.height
								<< " mesh=" << dc.mUseMesh
								<< " tris=" << dc.mTriangles.size()
								<< " bounds=" << minX << "," << minY << ".." << maxX << "," << maxY
								<< " tex=" << (nullptr != dc.mTexture ? dc.mTexture->getWidth() : 0) << "x" << (nullptr != dc.mTexture ? dc.mTexture->getHeight() : 0)
								<< " tintA=" << dc.mTintColor.a
								<< " addA=" << dc.mAddedColor.a);
							break;
						}
						default:
						{
							RMX_LOG_INFO("GX2Drawer menu trace: [" << commandIndex << "] type=" << (int)command->getType());
							break;
						}
					}
					++commandIndex;
				}
			}
		}
	}
	if constexpr (ENABLE_GX2_MENU_COMMAND_TRACE)
	{
		static uint32 sStableBatchTraceCount = 0;
		if (mResources.mPresentCount >= 360 && sStableBatchTraceCount < 36)
		{
			uint32 setWindowCount = 0;
			uint32 setTargetCount = 0;
			uint32 rectCount = 0;
			uint32 texturedRectCount = 0;
			uint32 meshCount = 0;
			uint32 textCount = 0;
			uint32 blendCount = 0;
			uint32 depthClearCount = 0;
			uint32 scissorCount = 0;
			Recti firstWindowViewport;
			bool hasFirstWindowViewport = false;
			bool hasGamePresentRect = false;
			bool hasOpaqueBlackLeftRect = false;
			bool hasLeftMesh = false;
			float leftMeshMinX = 0.0f;
			float leftMeshMaxX = 0.0f;
			float leftMeshMinY = 0.0f;
			float leftMeshMaxY = 0.0f;

			for (DrawCommand* command : drawCommands)
			{
				switch (command->getType())
				{
					case DrawCommand::Type::SET_WINDOW_RENDER_TARGET:
					{
						++setWindowCount;
						SetWindowRenderTargetDrawCommand& dc = command->as<SetWindowRenderTargetDrawCommand>();
						if (!hasFirstWindowViewport)
						{
							firstWindowViewport = dc.mViewport;
							hasFirstWindowViewport = true;
						}
						break;
					}
					case DrawCommand::Type::SET_RENDER_TARGET:
						++setTargetCount;
						break;
					case DrawCommand::Type::RECT:
					{
						++rectCount;
						RectDrawCommand& dc = command->as<RectDrawCommand>();
						if (nullptr != dc.mTexture)
						{
							++texturedRectCount;
							hasGamePresentRect = hasGamePresentRect
								|| (dc.mTexture->getWidth() == (int)NATIVE_GAME_RENDER_WIDTH
									&& dc.mTexture->getHeight() == (int)NATIVE_GAME_RENDER_HEIGHT
									&& dc.mRect.x == 0 && dc.mRect.y == 0
									&& dc.mRect.width == (int)NATIVE_GAME_RENDER_WIDTH
									&& dc.mRect.height == (int)NATIVE_GAME_RENDER_HEIGHT);
						}
						else
						{
							hasOpaqueBlackLeftRect = hasOpaqueBlackLeftRect
								|| (dc.mRect.x <= 0 && dc.mRect.y <= 0 && dc.mRect.width >= 160 && dc.mRect.height >= (int)NATIVE_GAME_RENDER_HEIGHT
									&& dc.mColor.r < 0.01f && dc.mColor.g < 0.01f && dc.mColor.b < 0.01f && dc.mColor.a > 0.9f);
						}
						break;
					}
					case DrawCommand::Type::MESH:
					{
						++meshCount;
						MeshDrawCommand& dc = command->as<MeshDrawCommand>();
						if (!dc.mTriangles.empty())
						{
							float minX = dc.mTriangles[0].mPosition.x;
							float minY = dc.mTriangles[0].mPosition.y;
							float maxX = minX;
							float maxY = minY;
							for (const DrawerMeshVertex& vertex : dc.mTriangles)
							{
								minX = std::min(minX, vertex.mPosition.x);
								minY = std::min(minY, vertex.mPosition.y);
								maxX = std::max(maxX, vertex.mPosition.x);
								maxY = std::max(maxY, vertex.mPosition.y);
							}
							if (!hasLeftMesh && minX < 180.0f && maxX > 0.0f)
							{
								hasLeftMesh = true;
								leftMeshMinX = minX;
								leftMeshMaxX = maxX;
								leftMeshMinY = minY;
								leftMeshMaxY = maxY;
							}
						}
						break;
					}
					case DrawCommand::Type::PRINT_TEXT:
					case DrawCommand::Type::PRINT_TEXT_W:
						++textCount;
						break;
					case DrawCommand::Type::SET_BLEND_MODE:
						++blendCount;
						break;
					case DrawCommand::Type::GX2_CLEAR_DEPTH:
						++depthClearCount;
						break;
					case DrawCommand::Type::PUSH_SCISSOR:
					case DrawCommand::Type::POP_SCISSOR:
						++scissorCount;
						break;
					default:
						break;
				}
			}

			RMX_LOG_INFO("GX2Drawer stable batch trace: index=" << sStableBatchTraceCount
				<< " present=" << mResources.mPresentCount
				<< " commands=" << drawCommands.size()
				<< " window=" << setWindowCount
				<< " firstWindow=" << (hasFirstWindowViewport ? firstWindowViewport.x : 0) << "," << (hasFirstWindowViewport ? firstWindowViewport.y : 0)
					<< " " << (hasFirstWindowViewport ? firstWindowViewport.width : 0) << "x" << (hasFirstWindowViewport ? firstWindowViewport.height : 0)
				<< " target=" << setTargetCount
				<< " rects=" << rectCount
				<< " texRects=" << texturedRectCount
				<< " meshes=" << meshCount
				<< " text=" << textCount
				<< " blends=" << blendCount
				<< " depthClears=" << depthClearCount
				<< " scissors=" << scissorCount
				<< " gameRect=" << (hasGamePresentRect ? 1 : 0)
				<< " blackLeft=" << (hasOpaqueBlackLeftRect ? 1 : 0)
				<< " leftMesh=" << (hasLeftMesh ? 1 : 0)
				<< " leftMeshBounds=" << leftMeshMinX << "," << leftMeshMinY << ".." << leftMeshMaxX << "," << leftMeshMaxY
				<< " frameActive=" << (mResources.mFrameActive ? 1 : 0)
				<< " windowCleared=" << (mResources.mWindowTargetCleared ? 1 : 0)
				<< " windowBound=" << (mResources.mWindowTargetBound ? 1 : 0));
			++sStableBatchTraceCount;
		}
	}

	if constexpr (USE_SOFTWARE_WINDOW_DRAWER)
	{
		mResources.ensureScreenBitmap();
		bool targetsWindow = true;
		for (DrawCommand* command : drawCommands)
		{
			if (command->getType() == DrawCommand::Type::SET_RENDER_TARGET)
			{
				targetsWindow = false;
				break;
			}
			if (command->getType() == DrawCommand::Type::SET_WINDOW_RENDER_TARGET)
			{
				targetsWindow = true;
				break;
			}
		}
		if (targetsWindow && !mResources.mScreenDirty)
		{
			mResources.mScreenBitmap.clear(0xff000000);
			mResources.mScreenDirty = true;
		}
		if constexpr (PRESENT_LOGS)
		{
			if (!mResources.mSoftwarePresentLogged)
			{
				RMX_LOG_INFO("GX2Drawer: using software window present");
				mResources.mSoftwarePresentLogged = true;
			}
		}
		mSoftwareDrawer.setExternalOutputBitmap(&mResources.mScreenBitmap);
		mSoftwareDrawer.performRendering(drawCollection);
		return;
	}

	std::vector<const GX2VdpSpriteDrawCommand*> pendingVdpSprites;
	BlendMode pendingVdpBlendMode = BlendMode::OPAQUE;
	GX2RenderResources* pendingVdpResources = nullptr;
	auto flushPendingVdpSprites = [&]()
	{
		if (pendingVdpSprites.empty())
			return;

		const BlendMode previousBlendMode = mResources.mCurrentBlendMode;
		mResources.mCurrentBlendMode = pendingVdpBlendMode;
		mResources.drawGX2VdpSpriteBatch(pendingVdpSprites);
		mResources.mCurrentBlendMode = previousBlendMode;
		pendingVdpSprites.clear();
		pendingVdpResources = nullptr;
	};

	for (DrawCommand* drawCommand : drawCommands)
	{
		if (!procUIAllowsRendering())
		{
			static uint32 sMidRenderProcUIAbortLogCount = 0;
			if (sMidRenderProcUIAbortLogCount < 8)
			{
				RMX_LOG_INFO("GX2Drawer: aborting render command list for ProcUI foreground release");
				++sMidRenderProcUIAbortLogCount;
			}
			mResources.cancelFrameForProcUI();
			return;
		}

		switch (drawCommand->getType())
		{
			case DrawCommand::Type::UNDEFINED:
				flushPendingVdpSprites();
				RMX_ERROR("Got invalid draw command", );
				break;

			case DrawCommand::Type::SET_WINDOW_RENDER_TARGET:
			{
				flushPendingVdpSprites();
				SetWindowRenderTargetDrawCommand& dc = drawCommand->as<SetWindowRenderTargetDrawCommand>();
				mResources.bindWindowTarget(dc.mViewport);
				break;
			}

			case DrawCommand::Type::SET_RENDER_TARGET:
			{
				flushPendingVdpSprites();
				SetRenderTargetDrawCommand& dc = drawCommand->as<SetRenderTargetDrawCommand>();
				if (nullptr != dc.mTexture)
				{
					mResources.bindRenderTarget(*dc.mTexture, dc.mViewport);
				}
				break;
			}

			case DrawCommand::Type::RECT:
			{
				flushPendingVdpSprites();
				if (!mResources.mayRenderAnything())
					break;

				RectDrawCommand& dc = drawCommand->as<RectDrawCommand>();
				if (nullptr == dc.mTexture)
				{
					mResources.drawColoredRect(dc.mRect, dc.mColor);
				}
				else
				{
					mResources.drawDrawerTextureRect(dc.mRect, *dc.mTexture, dc.mColor, dc.mAddedColor, dc.mUV0, dc.mUV1);
				}
				break;
			}

			case DrawCommand::Type::UPSCALED_RECT:
			{
				flushPendingVdpSprites();
				if (!mResources.mayRenderAnything())
					break;

				UpscaledRectDrawCommand& dc = drawCommand->as<UpscaledRectDrawCommand>();
				if (nullptr != dc.mTexture)
				{
					const BlendMode previousBlendMode = mResources.mCurrentBlendMode;
					const SamplingMode previousSamplingMode = mResources.mCurrentSamplingMode;
					const TextureWrapMode previousWrapMode = mResources.mCurrentWrapMode;
					mResources.mCurrentBlendMode = BlendMode::OPAQUE;
					mResources.mCurrentSamplingMode = SamplingMode::POINT;
					mResources.mCurrentWrapMode = TextureWrapMode::CLAMP;
					mResources.drawDrawerTextureRect(dc.mRect, *dc.mTexture, Color::WHITE, Color::TRANSPARENT, Vec2f(0.0f, 0.0f), Vec2f(1.0f, 1.0f));
					mResources.mCurrentBlendMode = previousBlendMode;
					mResources.mCurrentSamplingMode = previousSamplingMode;
					mResources.mCurrentWrapMode = previousWrapMode;
				}
				break;
			}

			case DrawCommand::Type::SPRITE:
			{
				flushPendingVdpSprites();
				if (!mResources.mayRenderAnything())
					break;
				mResources.drawSprite(drawCommand->as<SpriteDrawCommand>());
				break;
			}

			case DrawCommand::Type::SPRITE_RECT:
			{
				flushPendingVdpSprites();
				if (!mResources.mayRenderAnything())
					break;
				mResources.drawSpriteRect(drawCommand->as<SpriteRectDrawCommand>());
				break;
			}

			case DrawCommand::Type::MESH:
			{
				flushPendingVdpSprites();
				if (!mResources.mayRenderAnything())
					break;
				mResources.drawMesh(drawCommand->as<MeshDrawCommand>());
				break;
			}

			case DrawCommand::Type::MESH_VERTEX_COLOR:
			{
				flushPendingVdpSprites();
				if (!mResources.mayRenderAnything())
					break;
				mResources.drawMeshVertexColor(drawCommand->as<MeshVertexColorDrawCommand>());
				break;
			}

			case DrawCommand::Type::GX2_PLANE:
			{
				flushPendingVdpSprites();
				if (!mResources.mayRenderAnything())
					break;
				mResources.drawGX2Plane(drawCommand->as<GX2PlaneDrawCommand>());
				break;
			}

			case DrawCommand::Type::GX2_VDP_SPRITE:
			{
				if (!mResources.mayRenderAnything())
					break;
				GX2VdpSpriteDrawCommand& dc = drawCommand->as<GX2VdpSpriteDrawCommand>();
				if (!pendingVdpSprites.empty()
					&& (pendingVdpBlendMode != mResources.mCurrentBlendMode || pendingVdpResources != dc.mResources))
				{
					flushPendingVdpSprites();
				}
				if (pendingVdpSprites.empty())
				{
					pendingVdpBlendMode = mResources.mCurrentBlendMode;
					pendingVdpResources = dc.mResources;
				}
				if (!dc.mRect.empty())
				{
					pendingVdpSprites.push_back(&dc);
				}
				break;
			}

			case DrawCommand::Type::GX2_PALETTE_SPRITE:
			{
				flushPendingVdpSprites();
				if (!mResources.mayRenderAnything())
					break;
				mResources.drawGX2PaletteSprite(drawCommand->as<GX2PaletteSpriteDrawCommand>());
				break;
			}

			case DrawCommand::Type::GX2_TEXTURE_SPRITE:
			{
				flushPendingVdpSprites();
				if (!mResources.mayRenderAnything())
					break;
				mResources.drawGX2TextureSprite(drawCommand->as<GX2TextureSpriteDrawCommand>());
				break;
			}

			case DrawCommand::Type::GX2_BLUR:
			{
				flushPendingVdpSprites();
				if (!mResources.mayRenderAnything())
					break;
				mResources.drawGX2Blur(drawCommand->as<GX2BlurDrawCommand>());
				break;
			}

			case DrawCommand::Type::GX2_CLEAR_DEPTH:
			{
				flushPendingVdpSprites();
				mResources.clearCurrentDepthBuffer();
				break;
			}

			case DrawCommand::Type::SET_BLEND_MODE:
			{
				const BlendMode blendMode = drawCommand->as<SetBlendModeDrawCommand>().mBlendMode;
				if (!pendingVdpSprites.empty() && pendingVdpBlendMode != blendMode)
				{
					flushPendingVdpSprites();
				}
				mResources.mCurrentBlendMode = blendMode;
				break;
			}

			case DrawCommand::Type::SET_SAMPLING_MODE:
				mResources.mCurrentSamplingMode = drawCommand->as<SetSamplingModeDrawCommand>().mSamplingMode;
				break;

			case DrawCommand::Type::SET_WRAP_MODE:
				mResources.mCurrentWrapMode = drawCommand->as<SetWrapModeDrawCommand>().mWrapMode;
				break;

			case DrawCommand::Type::PRINT_TEXT:
			{
				flushPendingVdpSprites();
				if (!mResources.mayRenderAnything())
					break;
				PrintTextDrawCommand& dc = drawCommand->as<PrintTextDrawCommand>();
				mResources.printText(*dc.mFont, dc.mText, dc.mRect, dc.mPrintOptions);
				break;
			}

			case DrawCommand::Type::PRINT_TEXT_W:
			{
				flushPendingVdpSprites();
				if (!mResources.mayRenderAnything())
					break;
				PrintTextWDrawCommand& dc = drawCommand->as<PrintTextWDrawCommand>();
				mResources.printText(*dc.mFont, dc.mText, dc.mRect, dc.mPrintOptions);
				break;
			}

			case DrawCommand::Type::PUSH_SCISSOR:
			{
				flushPendingVdpSprites();
				Recti scissorRect = drawCommand->as<PushScissorDrawCommand>().mRect;
				if (!mResources.mScissorStack.empty())
				{
					scissorRect.intersect(mResources.mScissorStack.back());
				}
				mResources.mScissorStack.emplace_back(scissorRect);
				mResources.applyScissor();
				break;
			}

			case DrawCommand::Type::POP_SCISSOR:
			{
				flushPendingVdpSprites();
				if (!mResources.mScissorStack.empty())
				{
					mResources.mScissorStack.pop_back();
				}
				mResources.applyScissor();
				break;
			}
		}
	}
	flushPendingVdpSprites();
#else
	mSoftwareDrawer.performRendering(drawCollection);
#endif
}
