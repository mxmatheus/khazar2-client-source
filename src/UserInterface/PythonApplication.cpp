#include "StdAfx.h"
#include "eterBase/Error.h"
#include "eterlib/Camera.h"
#include "eterlib/AttributeInstance.h"
#include "gamelib/AreaTerrain.h"
#include "EterGrnLib/Material.h"

#include "resource.h"
#include "PythonApplication.h"
#ifdef ENABLE_NEXTGEN_GRAPHICS
#include "EterLib/PostProcessManager.h"
#endif
#include "PythonCharacterManager.h"

#include "ProcessScanner.h"

#include <utf8.h>

extern void GrannyCreateSharedDeformBuffer();
extern void GrannyDestroySharedDeformBuffer();

float MIN_FOG = 2400.0f;
double g_specularSpd=0.007f;

CPythonApplication * CPythonApplication::ms_pInstance;

float c_fDefaultCameraRotateSpeed = 1.5f;
float c_fDefaultCameraPitchSpeed = 1.5f;
float c_fDefaultCameraZoomSpeed = 0.05f;

CPythonApplication::CPythonApplication() :
m_bCursorVisible(TRUE),
m_bLiarCursorOn(false),
m_iCursorMode(CURSOR_MODE_HARDWARE),
m_isWindowed(false),
m_isFrameSkipDisable(false),
m_poMouseHandler(NULL),
m_dwUpdateFPS(0),
m_dwRenderFPS(0),
m_fAveRenderTime(0.0f),
m_dwFaceCount(0),
m_fGlobalTime(0.0f),
m_fGlobalElapsedTime(0.0f),
m_dwLButtonDownTime(0),
m_dwLastIdleTime(0),
m_IsMovingMainWindow(false)
{
#ifndef _DEBUG
	SetEterExceptionHandler();
#endif

	// Real-time QPC timer enabled (UseCustomTime removed for true FPS independence)
	m_dwWidth = 800;
	m_dwHeight = 600;

	ms_pInstance = this;
	m_isWindowFullScreenEnable = FALSE;

	m_v3CenterPosition = D3DXVECTOR3(0.0f, 0.0f, 0.0f);
	m_dwStartLocalTime = ELTimer_GetMSec();
	m_tServerTime = 0;
	m_tLocalStartTime = 0;

	m_iPort = 0;
	m_iFPS = m_pySystem.GetFPSLimit();

	m_isActivateWnd = false;
	m_isMinimizedWnd = true;

	m_fRotationSpeed = 0.0f;
	m_fPitchSpeed = 0.0f;
	m_fZoomSpeed = 0.0f;

	m_fFaceSpd=0.0f;

	m_dwFaceAccCount=0;
	m_dwFaceAccTime=0;

	m_dwFaceSpdSum=0;
	m_dwFaceSpdCount=0;

	m_FlyingManager.SetMapManagerPtr(&m_pyBackground);

	m_iCursorNum = CURSOR_SHAPE_NORMAL;
	m_iContinuousCursorNum = CURSOR_SHAPE_NORMAL;

	m_isSpecialCameraMode = FALSE;
	m_fCameraRotateSpeed = c_fDefaultCameraRotateSpeed;
	m_fCameraPitchSpeed = c_fDefaultCameraPitchSpeed;
	m_fCameraZoomSpeed = c_fDefaultCameraZoomSpeed;

	m_iCameraMode = CAMERA_MODE_NORMAL;
	m_fBlendCameraStartTime = 0.0f;
	m_fBlendCameraBlendTime = 0.0f;

	m_iForceSightRange = -1;

	CCameraManager::Instance().AddCamera(EVENT_CAMERA_NUMBER);

	m_InitialMouseMovingPoint = {};
}

CPythonApplication::~CPythonApplication()
{
}

void CPythonApplication::GetMousePosition(POINT* ppt)
{
	CMSApplication::GetMousePosition(ppt);
}

void CPythonApplication::SetMinFog(float fMinFog)
{
	MIN_FOG = fMinFog;
}

void CPythonApplication::SetFrameSkip(bool isEnable)
{
	if (isEnable)
		m_isFrameSkipDisable=false;
	else
		m_isFrameSkipDisable=true;
}

void CPythonApplication::NotifyHack(const char* c_szFormat, ...)
{
	char szBuf[1024];

	va_list args;
	va_start(args, c_szFormat);	
	_vsnprintf(szBuf, sizeof(szBuf), c_szFormat, args);
	va_end(args);
	m_pyNetworkStream.NotifyHack(szBuf);
}

void CPythonApplication::GetInfo(UINT eInfo, std::string* pstInfo)
{
	switch (eInfo)
	{
	case INFO_ACTOR:
		m_kChrMgr.GetInfo(pstInfo);
		break;
	case INFO_EFFECT:
		m_kEftMgr.GetInfo(pstInfo);			
		break;
	case INFO_ITEM:
		m_pyItem.GetInfo(pstInfo);
		break;
	case INFO_TEXTTAIL:
		m_pyTextTail.GetInfo(pstInfo);
		break;
	}
}

void CPythonApplication::Abort()
{
	TraceError("============================================================================================================");
	TraceError("Abort!!!!\n\n");

	PostQuitMessage(0);
}

void CPythonApplication::Exit()
{
	PostQuitMessage(0);
}

void CPythonApplication::RenderGame()
{
#if defined(__BL_RENDER_TARGET__)
	CPythonIllustratedManager::Instance().RenderBackground();
	CPythonMyShopDecoManager::Instance().RenderBackground();
	CPythonItemPreviewManager::Instance().RenderBackground();
#endif
	float fAspect = m_kWndMgr.GetAspect();
#ifdef ENABLE_NEXTGEN_GRAPHICS
	float fFarClip = m_pyBackground.GetFarClip();
	{
		const int iViewDist = CPythonSystem::Instance().GetGfxViewDistance();
		if (iViewDist == 0) fFarClip = 18000.0f;
		else if (iViewDist == 1) fFarClip = 26000.0f;
		else fFarClip = 45000.0f;

		const int iShadowQ = CPythonSystem::Instance().GetGfxShadowQuality();
		static int s_iLastShadowQ = -1;
		if (iShadowQ != s_iLastShadowQ)
		{
			s_iLastShadowQ = iShadowQ;
			const int eMapped = (iShadowQ >= 3) ? CPythonBackground::SHADOW_ALL_MAX
							  : (iShadowQ == 2) ? CPythonBackground::SHADOW_ALL_HIGH
							  : iShadowQ;
			m_pyBackground.SetShadowLevel(eMapped);
		}
	}
#else
	float fFarClip = m_pyBackground.GetFarClip();
#endif

#ifdef ENABLE_FOV_OPTION
	m_pyGraphic.SetPerspective(CPythonSystem::Instance().GetFOV(), fAspect, 100.0, fFarClip);
#else
	m_pyGraphic.SetPerspective(30.0f, fAspect, 100.0, fFarClip);
#endif

	CCullingManager::Instance().Process();

	m_kChrMgr.Deform();
#if defined(__BL_RENDER_TARGET__)
	CPythonIllustratedManager::Instance().DeformModel();
	CPythonMyShopDecoManager::Instance().DeformModel();
	CPythonYutnoriManager::Instance().DeformModel();
	CPythonItemPreviewManager::Instance().DeformModel();
#endif

#ifdef ENABLE_NEXTGEN_GRAPHICS
	{
		// Sync sky mode, sun/moon vector & rain intensity BEFORE shadow map rendering (zero 1-frame lag)
		auto& sysPre = CPythonSystem::Instance();
		const int iSkyPre = sysPre.GetGfxSky();
		D3DXVECTOR3 vSunPre(0.35f, 0.65f, 0.62f);
		if (iSkyPre == 2) vSunPre = D3DXVECTOR3(0.45f, 0.85f, 0.24f);
		else if (iSkyPre == 3) vSunPre = D3DXVECTOR3(-0.35f, 0.72f, 0.58f);
		D3DXVec3Normalize(&vSunPre, &vSunPre);
		const int iShadowQPre = sysPre.GetGfxShadowQuality();
		const bool bDynEnvShadows = (iSkyPre > 0 && iShadowQPre >= 2);
		CPostProcessManager::Instance().SetSunContext(iSkyPre, vSunPre, bDynEnvShadows);
		CPostProcessManager::Instance().UpdateRainIntensity(sysPre.GetGfxWeather(), static_cast<float>(CTimer::Instance().GetCurrentSecond()));
	}
#endif
	m_pyBackground.RenderCharacterShadowToTexture();

	m_pyGraphic.SetGameRenderState();
	m_pyGraphic.PushState();

	{
		long lx, ly;
		m_kWndMgr.GetMousePosition(lx, ly);
		m_pyGraphic.SetCursorPosition(lx, ly);
	}

#ifdef ENABLE_NEXTGEN_GRAPHICS
	{
		auto& sys = CPythonSystem::Instance();
		LPDIRECT3DDEVICE9EX pDev = CGraphicBase::GetD3DDevice();
		const int iSkyMode = sys.GetGfxSky();
		const float fTime = static_cast<float>(CTimer::Instance().GetCurrentSecond());

		// 3D sun/moon direction per sky mode
		D3DXVECTOR3 vSunDir(0.35f, 0.65f, 0.62f);
		if (iSkyMode == 2) vSunDir = D3DXVECTOR3(0.45f, 0.85f, 0.24f);      // sunset low
		else if (iSkyMode == 3) vSunDir = D3DXVECTOR3(-0.35f, 0.72f, 0.58f); // moon high
		D3DXVec3Normalize(&vSunDir, &vSunDir);

		// World-to-screen sun projection for volumetric Godrays
		CCamera* pCam = CCameraManager::Instance().GetCurrentCamera();
		D3DXVECTOR3 vCamPos = pCam ? pCam->GetEye() : D3DXVECTOR3(0, 0, 0);
		float fSunX = 0.5f, fSunY = 0.2f, fSunVis = 0.0f;
		if (pDev && pCam)
		{
			D3DXMATRIX matView, matProj, matVP;
			pDev->GetTransform(D3DTS_VIEW, &matView);
			pDev->GetTransform(D3DTS_PROJECTION, &matProj);
			D3DXMatrixMultiply(&matVP, &matView, &matProj);
			D3DXVECTOR3 vSunWorld = vCamPos + vSunDir * 40000.0f;
			D3DXVECTOR4 vClip;
			D3DXVec3Transform(&vClip, &vSunWorld, &matVP);
			if (vClip.w > 0.001f)
			{
				const float ndcX = vClip.x / vClip.w;
				const float ndcY = vClip.y / vClip.w;
				fSunX = ndcX * 0.5f + 0.5f;
				fSunY = -ndcY * 0.5f + 0.5f;
				const float off = std::max(fabsf(fSunX - 0.5f), fabsf(fSunY - 0.5f));
				fSunVis = (off < 1.15f) ? std::max(0.0f, 1.0f - std::max(0.0f, off - 0.45f) / 0.70f) : 0.0f;
			}
		}

		// Smooth rain intensity ramp already updated before shadow pass; keep consistent with fTime
		// (SetFogOverride horizon color synced exactly with s_szPSSkydome horizonBase)

		CPostProcessManager::Settings pp{};
		pp.iGodrays      = sys.GetGfxGodrays();
		pp.iBloom        = sys.GetGfxBloom();
		pp.iColorGrading = sys.GetGfxColorGrading();
		pp.iSharpen      = sys.GetGfxSharpen();
		pp.iDoF          = sys.GetGfxDoF();
		pp.iSkyMode      = iSkyMode;
		pp.iAniso        = sys.GetGfxAniso();
		pp.iWater        = sys.GetGfxWater();
		pp.bRimLight     = sys.IsGfxRimLight();
		pp.bWind         = sys.IsGfxWind();
		pp.iWeather      = sys.GetGfxWeather();
		pp.bHeightFog    = sys.IsGfxHeightFog();
		pp.bFXAA         = sys.IsGfxFXAA();
		pp.bSSAO         = sys.IsGfxSSAO();
		pp.bPointLights  = sys.IsGfxPointLights();
		pp.fSunScreenX   = fSunX;
		pp.fSunScreenY   = fSunY;
		pp.fSunVisible   = fSunVis;
		pp.fTime         = fTime;
		CPostProcessManager::Instance().SetSettings(pp);
		CPostProcessManager::Instance().BeginScene3D(pDev);
		CPostProcessManager::Instance().ApplyAnisotropicFiltering(pDev, pp.iAniso);

		if (iSkyMode > 0)
		{
			CPostProcessManager::Instance().RenderSkydome(pDev, vCamPos, vSunDir, iSkyMode, fTime, CPostProcessManager::Instance().GetRainIntensity());
		}
		else
		{
			m_pyBackground.RenderSky();
			if (sys.GetGfxGodrays() == 0 && sys.GetGfxProfile() != CPythonSystem::GFX_PROFILE_NEXTGEN)
				m_pyBackground.RenderBeforeLensFlare();
			m_pyBackground.RenderCloud();
		}

		// Set hard StateManager fog override BEFORE BeginEnvironment() so nothing can revert it!
		{
			const int iViewDist = sys.GetGfxViewDistance();
			float fFogStart = (iViewDist == 0) ? 5000.0f : (iViewDist == 1 ? 9000.0f : 15000.0f);
			float fFogEnd   = (iViewDist == 0) ? 13500.0f : (iViewDist == 1 ? 22000.0f : 34000.0f);
			const float fRInt = CPostProcessManager::Instance().GetRainIntensity();
			int fr = 178, fg = 217, fb = 250;
			if (iSkyMode == 2) { fr = 217; fg = 128; fb = 82; }
			else if (iSkyMode == 3) { fr = 15; fg = 28; fb = 60; }
			if (fRInt > 0.005f)
			{
				const int sr = (iSkyMode == 3) ? 16 : 68;
				const int sg = (iSkyMode == 3) ? 22 : 78;
				const int sb = (iSkyMode == 3) ? 38 : 96;
				fr = static_cast<int>(fr + (sr - fr) * fRInt * 0.80f);
				fg = static_cast<int>(fg + (sg - fg) * fRInt * 0.80f);
				fb = static_cast<int>(fb + (sb - fb) * fRInt * 0.80f);
			}
			DWORD dwFogCol = D3DCOLOR_XRGB(fr, fg, fb);

			CPostProcessManager::Instance().SetFogOverride(
				sys.IsGfxSkyFog() && iSkyMode > 0,
				dwFogCol,
				true,
				fFogStart,
				fFogEnd);
		}

		m_pyBackground.BeginEnvironment();

		// Sky-synced directional & ambient light
		if (pDev && (iSkyMode > 0 || sys.IsGfxSkyFog()))
		{
			D3DLIGHT9 light{};
			light.Type = D3DLIGHT_DIRECTIONAL;
			light.Direction = D3DXVECTOR3(-vSunDir.x, -vSunDir.y, -vSunDir.z);
			DWORD dwAmbient = D3DCOLOR_XRGB(98, 108, 124);

			if (iSkyMode == 2) // Sunset (natural golden hour)
			{
				light.Diffuse = D3DXCOLOR(1.08f, 0.74f, 0.48f, 1.0f);
				light.Specular = D3DXCOLOR(1.0f, 0.74f, 0.46f, 1.0f);
				dwAmbient = D3DCOLOR_XRGB(92, 72, 78);
			}
			else if (iSkyMode == 3) // Night
			{
				light.Diffuse = D3DXCOLOR(0.32f, 0.42f, 0.68f, 1.0f);
				light.Specular = D3DXCOLOR(0.45f, 0.60f, 0.90f, 1.0f);
				dwAmbient = D3DCOLOR_XRGB(32, 42, 68);
			}
			else // Day (balanced, prevents blown-out grass)
			{
				light.Diffuse = D3DXCOLOR(1.00f, 0.98f, 0.93f, 1.0f);
				light.Specular = D3DXCOLOR(0.95f, 0.92f, 0.85f, 1.0f);
				dwAmbient = D3DCOLOR_XRGB(104, 112, 124);
			}
			if (iSkyMode > 0)
			{
				pDev->SetLight(0, &light);
				pDev->LightEnable(0, TRUE);
				pDev->SetRenderState(D3DRS_AMBIENT, dwAmbient);
			}
		}

		// Never apply hardware specular to terrain/environment (prevents plastic grass/ground)
		if (pDev)
			pDev->SetRenderState(D3DRS_SPECULARENABLE, FALSE);

		// Faz 4B: Dynamic Point Lights (OFF in Day, subtle in Sunset, warm torch at Night)
		if (pDev)
		{
			if (sys.IsGfxPointLights() && (iSkyMode == 2 || iSkyMode == 3))
			{
				CCamera* pCamPL = CCameraManager::Instance().GetCurrentCamera();
				D3DXVECTOR3 vFocusPL = pCamPL ? pCamPL->GetTarget() : D3DXVECTOR3(0, 0, 0);
				float fFlicker = 0.92f + 0.08f * sinf(fTime * 7.5f) + 0.04f * sinf(fTime * 15.3f);
				D3DLIGHT9 pl{};
				pl.Type = D3DLIGHT_POINT;
				pl.Position = D3DXVECTOR3(vFocusPL.x + sinf(fTime * 0.35f) * 90.0f, vFocusPL.y + cosf(fTime * 0.28f) * 90.0f, vFocusPL.z + 180.0f);
				pl.Range = (iSkyMode == 3) ? 1450.0f : 900.0f;
				float pStr = (iSkyMode == 3) ? (0.85f * fFlicker) : (0.15f * fFlicker);
				pl.Diffuse = D3DXCOLOR(1.0f * pStr, 0.68f * pStr, 0.34f * pStr, 1.0f);
				pl.Specular = D3DXCOLOR(0.8f * pStr, 0.56f * pStr, 0.28f * pStr, 1.0f);
				pl.Attenuation0 = 0.25f;
				pl.Attenuation1 = 0.0012f;
				pl.Attenuation2 = 0.0000025f;
				pDev->SetLight(1, &pl);
				pDev->LightEnable(1, TRUE);
			}
			else
			{
				pDev->LightEnable(1, FALSE);
			}
		}
	}
#else
	m_pyBackground.RenderSky();

	m_pyBackground.RenderBeforeLensFlare();

	m_pyBackground.RenderCloud();

	m_pyBackground.BeginEnvironment();
#endif
	m_pyBackground.Render();

	m_pyBackground.SetCharacterDirLight();
#ifdef ENABLE_NEXTGEN_GRAPHICS
	if (LPDIRECT3DDEVICE9EX pDev = CGraphicBase::GetD3DDevice())
	{
		const int sm = CPythonSystem::Instance().GetGfxSky();
		if (sm > 0 || CPythonSystem::Instance().IsGfxRimLight())
		{
			if (sm > 0)
			{
				DWORD dwAmb = (sm == 3) ? D3DCOLOR_XRGB(34, 46, 74) : (sm == 2 ? D3DCOLOR_XRGB(92, 64, 72) : D3DCOLOR_XRGB(102, 112, 128));
				pDev->SetRenderState(D3DRS_AMBIENT, dwAmb);
				// Sky-synced armor/weapon specular tint
				D3DLIGHT9 cLight{};
				if (SUCCEEDED(pDev->GetLight(0, &cLight)))
				{
					if (sm == 3) cLight.Specular = D3DXCOLOR(0.62f, 0.78f, 1.00f, 1.0f);
					else if (sm == 2) cLight.Specular = D3DXCOLOR(1.00f, 0.66f, 0.32f, 1.0f);
					else cLight.Specular = D3DXCOLOR(0.88f, 0.94f, 1.00f, 1.0f);
					pDev->SetLight(0, &cLight);
				}
			}
			if (CPythonSystem::Instance().IsGfxRimLight())
				pDev->SetRenderState(D3DRS_SPECULARENABLE, TRUE);
		}
	}
#endif
#if defined(__BL_RENDER_TARGET__)
	CPythonIllustratedManager::Instance().RenderModel();
	CPythonMyShopDecoManager::Instance().RenderModel();
	CPythonYutnoriManager::Instance().RenderModel();
	CPythonItemPreviewManager::Instance().RenderModel();
#endif
	m_kChrMgr.Render();
#ifdef ENABLE_NEXTGEN_GRAPHICS
	if (LPDIRECT3DDEVICE9EX pDev = CGraphicBase::GetD3DDevice())
		pDev->SetRenderState(D3DRS_SPECULARENABLE, FALSE);
#endif

	m_pyBackground.SetBackgroundDirLight();
#ifdef ENABLE_NEXTGEN_GRAPHICS
	if (LPDIRECT3DDEVICE9EX pDev = CGraphicBase::GetD3DDevice())
	{
		auto& sys = CPythonSystem::Instance();
		const int sm = sys.GetGfxSky();
		if (sm > 0)
		{
			DWORD dwAmb = (sm == 3) ? D3DCOLOR_XRGB(30, 40, 66) : (sm == 2 ? D3DCOLOR_XRGB(88, 60, 68) : D3DCOLOR_XRGB(96, 108, 124));
			pDev->SetRenderState(D3DRS_AMBIENT, dwAmb);
		}
		if (sys.GetGfxWater() == 1)
		{
			D3DXVECTOR3 vSunW(0.35f, 0.65f, 0.62f);
			if (sm == 2) vSunW = D3DXVECTOR3(0.45f, 0.85f, 0.24f);
			else if (sm == 3) vSunW = D3DXVECTOR3(-0.35f, 0.72f, 0.58f);
			D3DXVec3Normalize(&vSunW, &vSunW);
			const float fWt = static_cast<float>(CTimer::Instance().GetCurrentSecond());
			struct CWaterPassGuard
			{
				LPDIRECT3DDEVICE9EX dev;
				CWaterPassGuard(LPDIRECT3DDEVICE9EX d, const D3DXVECTOR3& s, int m, float t) : dev(d)
				{
					CPostProcessManager::Instance().BeginWaterPass(dev, s, m, t);
				}
				~CWaterPassGuard()
				{
					CPostProcessManager::Instance().EndWaterPass(dev);
				}
			} waterGuard(pDev, vSunW, sm, fWt);
			m_pyBackground.RenderWater();
		}
		else
		{
			m_pyBackground.RenderWater();
		}
	}
	else
	{
		m_pyBackground.RenderWater();
	}
#else
	m_pyBackground.RenderWater();
#endif
	m_pyBackground.RenderSnow();
	m_pyBackground.RenderEffect();

	m_pyBackground.EndEnvironment();

	m_kEftMgr.Render();
#ifdef ENABLE_IKASHOP_RENEWAL
	m_pyOfflineshop.RenderEntities();
#endif
	m_pyItem.Render();
	m_FlyingManager.Render();

	m_pyBackground.BeginEnvironment();
	m_pyBackground.RenderPCBlocker();
	m_pyBackground.EndEnvironment();

#ifdef ENABLE_NEXTGEN_GRAPHICS
	if (LPDIRECT3DDEVICE9EX pDev = CGraphicBase::GetD3DDevice())
	{
		auto& sys = CPythonSystem::Instance();
		CCamera* pCamFx = CCameraManager::Instance().GetCurrentCamera();
		D3DXVECTOR3 vFocusFx = pCamFx ? pCamFx->GetTarget() : D3DXVECTOR3(0, 0, 0);
		const float fFxTime = static_cast<float>(CTimer::Instance().GetCurrentSecond());
		const int iSkyFx = sys.GetGfxSky();
		const int iWeatherFx = sys.GetGfxWeather();
		const float fRainInt = CPostProcessManager::Instance().GetRainIntensity();
		const float fWetness = CPostProcessManager::Instance().GetWetness();

		D3DXVECTOR3 vSunW(0.35f, 0.65f, 0.62f);
		if (iSkyFx == 2) vSunW = D3DXVECTOR3(0.45f, 0.85f, 0.24f);
		else if (iSkyFx == 3) vSunW = D3DXVECTOR3(-0.35f, 0.72f, 0.58f);
		D3DXVec3Normalize(&vSunW, &vSunW);

		if (fWetness > 0.01f || fRainInt > 0.01f)
			CPostProcessManager::Instance().CaptureSceneForSSR(pDev);

		if (fWetness > 0.01f || fRainInt > 0.01f || iSkyFx == 1 || iSkyFx == 2)
		{
			auto fnH = [](float x, float y, void* pUser) -> float {
				return static_cast<CPythonBackground*>(pUser)->GetHeight(x, y);
			};
			CPostProcessManager::Instance().RenderWeatherTerrain(pDev, vFocusFx, vSunW, iWeatherFx, iSkyFx, fFxTime, fnH, &m_pyBackground);
		}
		if (fRainInt > 0.01f)
			CPostProcessManager::Instance().RenderWeather(pDev, vFocusFx, iWeatherFx, iSkyFx, fFxTime);
		if (sys.IsGfxHeightFog())
		{
			// Fixed world-space valley Z (sampled from terrain below player, NEVER camera pitch!)
			float fMinZ = m_pyBackground.GetHeight(vFocusFx.x, vFocusFx.y);
			for (int dy = -1; dy <= 1; ++dy)
			{
				for (int dx = -1; dx <= 1; ++dx)
				{
					float hz = m_pyBackground.GetHeight(vFocusFx.x + dx * 2200.0f, vFocusFx.y + dy * 2200.0f);
					if (hz < fMinZ) fMinZ = hz;
				}
			}
			CPostProcessManager::Instance().RenderHeightFog(pDev, vFocusFx, vSunW, fMinZ, iSkyFx, fFxTime);
		}
	}
	if (CPythonSystem::Instance().GetGfxGodrays() == 0 && CPythonSystem::Instance().GetGfxProfile() != CPythonSystem::GFX_PROFILE_NEXTGEN)
		m_pyBackground.RenderAfterLensFlare();
	CPostProcessManager::Instance().EndScene3D(CGraphicBase::GetD3DDevice());
#else
	m_pyBackground.RenderAfterLensFlare();
#endif
#ifdef ENABLE_IKASHOP_RENEWAL
	m_pyOfflineshop.RenderEntityTexts();
#endif
}

void CPythonApplication::UpdateGame()
{
	POINT ptMouse;
	GetMousePosition(&ptMouse);

	CGraphicTextInstance::Hyperlink_UpdateMousePos(ptMouse.x, ptMouse.y);


	//!@# Alt+Tab Áß SetTransfor ¿¡¼­ Æ¨±è Çö»ó ÇØ°áÀ» À§ÇØ - [levites]
	//if (m_isActivateWnd)
	{
		CScreen s;
		float fAspect = UI::CWindowManager::Instance().GetAspect();
		float fFarClip = CPythonBackground::Instance().GetFarClip();

#ifdef ENABLE_FOV_OPTION
		s.SetPerspective(CPythonSystem::Instance().GetFOV(), fAspect, 100.0f, fFarClip);
#else
		s.SetPerspective(30.0f,fAspect, 100.0f, fFarClip);
#endif
		s.BuildViewFrustum();
	}

	TPixelPosition kPPosMainActor;
	m_pyPlayer.NEW_GetMainActorPosition(&kPPosMainActor);

	m_pyBackground.Update(kPPosMainActor.x, kPPosMainActor.y, kPPosMainActor.z);

	m_GameEventManager.SetCenterPosition(kPPosMainActor.x, kPPosMainActor.y, kPPosMainActor.z);
	m_GameEventManager.Update();
#ifdef ENABLE_IKASHOP_RENEWAL
	m_pyOfflineshop.UpdateEntities();
#endif

	m_kChrMgr.Update();

	m_kEftMgr.Update();
	m_kEftMgr.UpdateSound();
	
	m_FlyingManager.Update();
	m_pyItem.Update(ptMouse);
	m_pyPlayer.Update();

	// NOTE : Update µ¿¾È À§Ä¡ °ªÀÌ ¹Ù²î¹Ç·Î ´Ù½Ã ¾ò¾î ¿É´Ï´Ù - [levites]
	//        ÀÌ ºÎºÐ ¶§¹®¿¡ ¸ÞÀÎ ÄÉ¸¯ÅÍÀÇ Sound°¡ ÀÌÀü À§Ä¡¿¡¼­ ÇÃ·¹ÀÌ µÇ´Â Çö»óÀÌ ÀÖ¾úÀ½.
	m_pyPlayer.NEW_GetMainActorPosition(&kPPosMainActor);
	SetCenterPosition(kPPosMainActor.x, kPPosMainActor.y, kPPosMainActor.z);
}

bool CPythonApplication::Process()
{
	ELTimer_SetFrameMSec();

	// 	m_Profiler.Clear();
	DWORD dwStart = ELTimer_GetMSec();

	///////////////////////////////////////////////////////////////////////////////////////////////////
	static DWORD	s_dwUpdateFrameCount = 0;
	static DWORD	s_dwRenderFrameCount = 0;
	static DWORD	s_dwFaceCount = 0;
	static UINT		s_uiLoad = 0;
	static DWORD	s_dwCheckTime = ELTimer_GetMSec();

	if (ELTimer_GetMSec() - s_dwCheckTime > 1000) [[unlikely]] {
		m_dwUpdateFPS		= s_dwUpdateFrameCount;
		m_dwRenderFPS		= s_dwRenderFrameCount;
		m_dwLoad			= s_uiLoad;

		m_dwFaceCount		= s_dwFaceCount / std::max(1ul, s_dwRenderFrameCount);

		s_dwCheckTime		= ELTimer_GetMSec();

		s_uiLoad = s_dwFaceCount = s_dwUpdateFrameCount = s_dwRenderFrameCount = 0;
	}

	// Update Time (true real-time QPC delta)
	static LARGE_INTEGER s_liFrameFreq = {};
	static LARGE_INTEGER s_liFrameStart = {};
	if (s_liFrameFreq.QuadPart == 0)
		QueryPerformanceFrequency(&s_liFrameFreq);
	QueryPerformanceCounter(&s_liFrameStart);

#ifdef __PERFORMANCE_CHECK__
	DWORD dwUpdateTime1=ELTimer_GetMSec();
#endif
	CTimer& rkTimer=CTimer::Instance();
	rkTimer.Advance();

	m_fGlobalTime = rkTimer.GetCurrentSecond();
	m_fGlobalElapsedTime = rkTimer.GetElapsedSecond();

	DWORD updatestart = ELTimer_GetMSec();
#ifdef __PERFORMANCE_CHECK__
	DWORD dwUpdateTime2=ELTimer_GetMSec();
#endif
	// Network I/O	
	m_pyNetworkStream.Process();	
	//m_pyNetworkDatagram.Process();

	m_kGuildMarkUploader.Process();

	m_kGuildMarkDownloader.Process();
	m_kAccountConnector.Process();

#ifdef __PERFORMANCE_CHECK__		
	DWORD dwUpdateTime3=ELTimer_GetMSec();
#endif
	//////////////////////
	// Input Process
	// Keyboard
	UpdateKeyboard();
#ifdef __PERFORMANCE_CHECK__
	DWORD dwUpdateTime4=ELTimer_GetMSec();
#endif
	// Mouse
	POINT Point;
	if (GetCursorPos(&Point)) [[likely]] {
		ScreenToClient(m_hWnd, &Point);
		OnMouseMove(Point.x, Point.y);		
	}
	//////////////////////
#ifdef __PERFORMANCE_CHECK__
	DWORD dwUpdateTime5=ELTimer_GetMSec();
#endif
	//!@# Alt+Tab Áß SetTransfor ¿¡¼­ Æ¨±è Çö»ó ÇØ°áÀ» À§ÇØ - [levites]
	//if (m_isActivateWnd)
	__UpdateCamera();
#ifdef __PERFORMANCE_CHECK__
	DWORD dwUpdateTime6=ELTimer_GetMSec();
#endif
	// Update Game Playing
	CResourceManager::Instance().Update();
#ifdef __PERFORMANCE_CHECK__
	DWORD dwUpdateTime7=ELTimer_GetMSec();
#endif
	OnCameraUpdate();
#ifdef __PERFORMANCE_CHECK__
	DWORD dwUpdateTime8=ELTimer_GetMSec();
#endif
	OnMouseUpdate();
#ifdef __PERFORMANCE_CHECK__
	DWORD dwUpdateTime9=ELTimer_GetMSec();
#endif
	OnUIUpdate();
#if defined(__BL_RENDER_TARGET__)
	CPythonIllustratedManager::Instance().UpdateModel();
	CPythonMyShopDecoManager::Instance().UpdateModel();
	CPythonYutnoriManager::Instance().UpdateModel();
	CPythonItemPreviewManager::Instance().UpdateModel();
#endif

#ifdef __PERFORMANCE_CHECK__		
	DWORD dwUpdateTime10=ELTimer_GetMSec();

	if (dwUpdateTime10-dwUpdateTime1>10)
	{			
		static FILE* fp=fopen("perf_app_update.txt", "w");

		fprintf(fp, "AU.Total %d (Time %d)\n", dwUpdateTime9-dwUpdateTime1, ELTimer_GetMSec());
		fprintf(fp, "AU.TU %d\n", dwUpdateTime2-dwUpdateTime1);
		fprintf(fp, "AU.NU %d\n", dwUpdateTime3-dwUpdateTime2);
		fprintf(fp, "AU.KU %d\n", dwUpdateTime4-dwUpdateTime3);
		fprintf(fp, "AU.MP %d\n", dwUpdateTime5-dwUpdateTime4);
		fprintf(fp, "AU.CP %d\n", dwUpdateTime6-dwUpdateTime5);
		fprintf(fp, "AU.RU %d\n", dwUpdateTime7-dwUpdateTime6);
		fprintf(fp, "AU.CU %d\n", dwUpdateTime8-dwUpdateTime7);
		fprintf(fp, "AU.MU %d\n", dwUpdateTime9-dwUpdateTime8);
		fprintf(fp, "AU.UU %d\n", dwUpdateTime10-dwUpdateTime9);			
		fprintf(fp, "----------------------------------\n");
		fflush(fp);
	}		
#endif

	//UpdateÇÏ´Âµ¥ °É¸°½Ã°£.delta°ª
	m_dwCurUpdateTime = ELTimer_GetMSec() - updatestart;

	if (true)
	{
		//		static double pos=0.0f;
		//		CGrannyMaterial::TranslateSpecularMatrix(fabs(sin(pos)*0.005), fabs(cos(pos)*0.005), 0.0f);
		//		pos+=0.01f;

		const float fSpecDelta = g_specularSpd * (m_fGlobalElapsedTime * 60.0f);
		CGrannyMaterial::TranslateSpecularMatrix(fSpecDelta, fSpecDelta, 0.0f);

		DWORD dwRenderStartTime = ELTimer_GetMSec();		

		bool canRender = true;

		if (m_isMinimizedWnd) [[unlikely]] {
			canRender = false;
		}
		else [[likely]] {
			if (m_pyGraphic.IsLostDevice()) [[unlikely]] {
				CPythonBackground& rkBG = CPythonBackground::Instance();
				rkBG.ReleaseCharacterShadowTexture();
#if defined(__BL_RENDER_TARGET__)
				CRenderTargetManager::Instance().ReleaseRenderTargetTextures();
#endif

				if (m_pyGraphic.RestoreDevice())
				{
					rkBG.CreateCharacterShadowTexture();
#if defined(__BL_RENDER_TARGET__)
					CRenderTargetManager::Instance().CreateRenderTargetTextures();
#endif
				}
				else
					canRender = false;
			}
		}

		if (canRender) [[likely]]
		{
			// RestoreLostDevice
			CCullingManager::Instance().Update();
			if (m_pyGraphic.Begin()) [[likely]] {

				m_pyGraphic.ClearDepthBuffer();

#ifdef _DEBUG
				m_pyGraphic.SetClearColor(0.3f, 0.3f, 0.3f);
				m_pyGraphic.Clear();
#endif

				/////////////////////
				// Interface
				m_pyGraphic.SetInterfaceRenderState();

				OnUIRender();
				OnMouseRender();
				/////////////////////

				m_pyGraphic.End();

				//DWORD t1 = ELTimer_GetMSec();
				m_pyGraphic.Show();
				//DWORD t2 = ELTimer_GetMSec();

				DWORD dwRenderEndTime = ELTimer_GetMSec();

				static DWORD s_dwRenderCheckTime = dwRenderEndTime;
				static DWORD s_dwRenderRangeTime = 0;
				static DWORD s_dwRenderRangeFrame = 0;

				m_dwCurRenderTime = dwRenderEndTime - dwRenderStartTime;			
				s_dwRenderRangeTime += m_dwCurRenderTime;				
				++s_dwRenderRangeFrame;			

				if (dwRenderEndTime-s_dwRenderCheckTime>1000) [[unlikely]] {
					m_fAveRenderTime=float(double(s_dwRenderRangeTime)/double(s_dwRenderRangeFrame));

					s_dwRenderCheckTime=ELTimer_GetMSec();
					s_dwRenderRangeTime=0;
					s_dwRenderRangeFrame=0;
				}										

				DWORD dwCurFaceCount=m_pyGraphic.GetFaceCount();
				m_pyGraphic.ResetFaceCount();
				s_dwFaceCount += dwCurFaceCount;

				if (dwCurFaceCount > 5000)
				{
					m_dwFaceAccCount += dwCurFaceCount;
					m_dwFaceAccTime += m_dwCurRenderTime;

					m_fFaceSpd=(m_dwFaceAccCount/m_dwFaceAccTime);

					// °Å¸® ÀÚµ¿ Á¶Àý
					if (-1 == m_iForceSightRange)
					{
						static float s_fAveRenderTime = 16.0f;
						float fRatio=0.3f;
						s_fAveRenderTime=(s_fAveRenderTime*(100.0f-fRatio)+std::max(16.0f, (float)m_dwCurRenderTime)*fRatio)/100.0f;


						float fFar=25600.0f;
						float fNear=MIN_FOG;
						double dbAvePow=double(1000.0f/s_fAveRenderTime);
						double dbMaxPow=60.0;
						float fDistance=std::max((float)(fNear+(fFar-fNear)*(dbAvePow)/dbMaxPow), fNear);
						m_pyBackground.SetViewDistanceSet(0, fDistance);
					}
					// °Å¸® °­Á¦ ¼³Á¤½Ã
					else
					{
						m_pyBackground.SetViewDistanceSet(0, float(m_iForceSightRange));
					}
				}
				else
				{
					// 10000 Æú¸®°ï º¸´Ù ÀûÀ»¶§´Â °¡Àå ¸Ö¸® º¸ÀÌ°Ô ÇÑ´Ù
					m_pyBackground.SetViewDistanceSet(0, 25600.0f);
				}

				++s_dwRenderFrameCount;
			}
		}
	}

	if (m_iFPS > 0 && s_liFrameFreq.QuadPart > 0)
	{
		const double dTargetFrameSec = 1.0 / static_cast<double>(m_iFPS);
		LARGE_INTEGER liNow;
		QueryPerformanceCounter(&liNow);
		double dElapsed = static_cast<double>(liNow.QuadPart - s_liFrameStart.QuadPart) / static_cast<double>(s_liFrameFreq.QuadPart);
		double dRemaining = dTargetFrameSec - dElapsed;

		if (dRemaining > 0.0)
		{
			const DWORD dwSleepMs = static_cast<DWORD>(dRemaining * 1000.0);
			if (dwSleepMs > 0)
				s_uiLoad -= dwSleepMs;

			while (dRemaining > 0.002)
			{
				Sleep(1);
				QueryPerformanceCounter(&liNow);
				dElapsed = static_cast<double>(liNow.QuadPart - s_liFrameStart.QuadPart) / static_cast<double>(s_liFrameFreq.QuadPart);
				dRemaining = dTargetFrameSec - dElapsed;
			}
			while (dRemaining > 0.0)
			{
				SwitchToThread();
				QueryPerformanceCounter(&liNow);
				dElapsed = static_cast<double>(liNow.QuadPart - s_liFrameStart.QuadPart) / static_cast<double>(s_liFrameFreq.QuadPart);
				dRemaining = dTargetFrameSec - dElapsed;
			}
		}
	}

	++s_dwUpdateFrameCount;

	s_uiLoad += ELTimer_GetMSec() - dwStart;
	//m_Profiler.ProfileByScreen();	
	return true;
}

void CPythonApplication::UpdateClientRect()
{
	RECT rcApp;
	GetClientRect(&rcApp);
	OnSizeChange(rcApp.right - rcApp.left, rcApp.bottom - rcApp.top);
}

void CPythonApplication::SetMouseHandler(PyObject* poMouseHandler)
{	
	m_poMouseHandler = poMouseHandler;
}

int CPythonApplication::CheckDeviceState()
{
	CGraphicDevice::EDeviceState e_deviceState = m_grpDevice.GetDeviceState();

	switch (e_deviceState)
	{
		// µð¹ÙÀÌ½º°¡ ¾øÀ¸¸é ÇÁ·Î±×·¥ÀÌ Á¾·á µÇ¾î¾ß ÇÑ´Ù.
	case CGraphicDevice::DEVICESTATE_NULL:
		return DEVICE_STATE_FALSE;

		// DEVICESTATE_BROKENÀÏ ¶§´Â ´ÙÀ½ ·çÇÁ¿¡¼­ º¹±¸ µÉ ¼ö ÀÖµµ·Ï ¸®ÅÏ ÇÑ´Ù.
		// ±×³É ÁøÇàÇÒ °æ¿ì DrawPrimitive °°Àº °ÍÀ» ÇÏ¸é ÇÁ·Î±×·¥ÀÌ ÅÍÁø´Ù.
	case CGraphicDevice::DEVICESTATE_BROKEN:
		return DEVICE_STATE_SKIP;

	case CGraphicDevice::DEVICESTATE_NEEDS_RESET:
		if (!m_grpDevice.Reset())
			return DEVICE_STATE_SKIP;

		break;
	}

	return DEVICE_STATE_OK;
}

bool CPythonApplication::CreateDevice(int width, int height, int Windowed, int bit, int frequency)
{
	int iRet;

	m_grpDevice.InitBackBufferCount(2);
	iRet = m_grpDevice.Create(GetWindowHandle(), width, height, Windowed ? true : false, bit, frequency);

	switch (iRet)
	{
		case CGraphicDevice::CREATE_OK:
			return true;

		case CGraphicDevice::CREATE_REFRESHRATE:
			return true;

		case CGraphicDevice::CREATE_ENUM:
		case CGraphicDevice::CREATE_DETECT:
			SET_EXCEPTION(CREATE_NO_APPROPRIATE_DEVICE);
			TraceError("CreateDevice: Enum & Detect failed");
			return false;

		case CGraphicDevice::CREATE_NO_DIRECTX:
			SET_EXCEPTION(CREATE_NO_DIRECTX);
			TraceError("CreateDevice: DirectX 8.1 or greater required to run game");
			return false;

		case CGraphicDevice::CREATE_DEVICE:
			SET_EXCEPTION(CREATE_DEVICE);
			TraceError("CreateDevice: GraphicDevice create failed");
			return false;

		case CGraphicDevice::CREATE_FORMAT:
			SET_EXCEPTION(CREATE_FORMAT);
			TraceError("CreateDevice: Change the screen format");
			return false;

		case CGraphicDevice::CREATE_GET_DEVICE_CAPS:
			PyErr_SetString(PyExc_RuntimeError, "GetDevCaps failed");
			TraceError("CreateDevice: GetDevCaps failed");
			return false;

		case CGraphicDevice::CREATE_GET_DEVICE_CAPS2:
			PyErr_SetString(PyExc_RuntimeError, "GetDevCaps2 failed");
			TraceError("CreateDevice: GetDevCaps2 failed");
			return false;

		default:
			if (iRet & CGraphicDevice::CREATE_OK)
			{
				if (iRet & CGraphicDevice::CREATE_NO_TNL)
				{
					CGrannyLODController::SetMinLODMode(true);
				}
				return true;
			}

			SET_EXCEPTION(UNKNOWN_ERROR);
			TraceError("CreateDevice: Unknown Error!");
			return false;
	}
}

void CPythonApplication::SetUserMovingMainWindow(bool flag)
{
	if (flag && !GetCursorPos(&m_InitialMouseMovingPoint))
		return;

	m_IsMovingMainWindow = flag;
}

bool CPythonApplication::IsUserMovingMainWindow() const
{
	return m_IsMovingMainWindow;
}

void CPythonApplication::UpdateMainWindowPosition()
{
	POINT finalPoint{};
	if (GetCursorPos(&finalPoint))
	{
		LONG xDiff = finalPoint.x - m_InitialMouseMovingPoint.x;
		LONG yDiff = finalPoint.y - m_InitialMouseMovingPoint.y;

		RECT r{};
		GetWindowRect(&r);

		SetPosition(r.left + xDiff, r.top + yDiff);
		m_InitialMouseMovingPoint = finalPoint;
	}
}

void CPythonApplication::Loop()
{	
	while (1)
	{	
		if (IsUserMovingMainWindow())
			UpdateMainWindowPosition();
		
		if (IsMessage())
		{
			if (!MessageProcess())
				break;
		}
		else
		{
			if (!Process())
				break;

			m_dwLastIdleTime=ELTimer_GetMSec();
		}
	}
}

bool LoadLocaleData(const char* localePath)
{
	CPythonNonPlayer&	rkNPCMgr	= CPythonNonPlayer::Instance();
	CItemManager&		rkItemMgr	= CItemManager::Instance();	
	CPythonSkill&		rkSkillMgr	= CPythonSkill::Instance();
	CPythonNetworkStream& rkNetStream = CPythonNetworkStream::Instance();

	char szItemList[256];
	char szItemProto[256];
	char szItemDesc[256];
#ifdef ENABLE_SHINING_SYSTEM
	char szShiningTable[256];
#endif
	char szMobProto[256];
	char szSkillDescFileName[256];
	char szSkillTableFileName[256];
	char szInsultList[256];

	snprintf (szItemList,	sizeof (szItemList),	"%s/item_list.txt", GetLocalePathCommon());
	snprintf (szItemProto,	sizeof (szItemProto),	"%s/item_proto",	localePath);
	snprintf (szItemDesc,	sizeof (szItemDesc),	"%s/itemdesc.txt",	localePath);
#ifdef ENABLE_SHINING_SYSTEM
	snprintf (szShiningTable, sizeof (szShiningTable), "%s/shiningtable.txt", GetLocalePathCommon());
#endif
	snprintf (szMobProto,	sizeof (szMobProto),	"%s/mob_proto",		localePath);
	snprintf (szSkillDescFileName, sizeof (szSkillDescFileName),	"%s/SkillDesc.txt", localePath);
	snprintf (szSkillTableFileName, sizeof (szSkillTableFileName),	"%s/SkillTable.txt", GetLocalePathCommon());
	snprintf (szInsultList,	sizeof (szInsultList),	"%s/insult.txt", localePath);

	rkNPCMgr.Destroy();
	rkItemMgr.Destroy();
	rkSkillMgr.Destroy();

	if (!rkItemMgr.LoadItemList(szItemList))
	{
		TraceError("LoadLocaleData - LoadItemList(%s) Error", szItemList);
	}

	if (!rkItemMgr.LoadItemTable(szItemProto))
	{
		TraceError("LoadLocaleData - LoadItemProto(%s) Error", szItemProto);
		return false;
	}

	if (!rkItemMgr.LoadItemDesc(szItemDesc))
	{
		Tracenf("LoadLocaleData - LoadItemDesc(%s) Error", szItemDesc);
	}
#ifdef ENABLE_SHINING_SYSTEM
	if (!rkItemMgr.LoadShiningTable(szShiningTable))
	{
		Tracenf("LoadLocaleData - LoadShiningTable(%s) Error", szShiningTable);
	}
#endif

	if (!rkNPCMgr.LoadNonPlayerData(szMobProto))
	{
		TraceError("LoadLocaleData - LoadMobProto(%s) Error", szMobProto);
		return false;
	}

	if (!rkSkillMgr.RegisterSkillDesc(szSkillDescFileName))
	{
		TraceError("LoadLocaleData - RegisterSkillDesc(%s) Error", szMobProto);
		return false;
	}

	if (!rkSkillMgr.RegisterSkillTable(szSkillTableFileName))
	{
		TraceError("LoadLocaleData - RegisterSkillTable(%s) Error", szMobProto);
		return false;
	}

	if (!rkNetStream.LoadInsultList(szInsultList))
	{
		Tracenf("CPythonApplication - CPythonNetworkStream::LoadInsultList(%s)", szInsultList);
	}

	return true;
}

unsigned __GetWindowMode(bool windowed)
{
	if (windowed)
		return WS_OVERLAPPED | WS_CAPTION |   WS_SYSMENU | WS_MINIMIZEBOX;

	return WS_POPUP;
}

bool CPythonApplication::Create(PyObject * poSelf, const char * c_szName, int width, int height, int Windowed)
{
	// Initialize Game Thread Pool first - required by other systems
	CGameThreadPool* pThreadPool = CGameThreadPool::InstancePtr();
	if (pThreadPool)
	{
		pThreadPool->Initialize();
	}

	NANOBEGIN
		Windowed = CPythonSystem::Instance().IsWindowed() ? 1 : 0;

	bool bAnotherWindow = false;

	std::wstring wWindowName = Utf8ToWide(c_szName ? c_szName : "");

	if (FindWindowW(nullptr, wWindowName.c_str()))
		bAnotherWindow = true;

	m_dwWidth = width;
	m_dwHeight = height;

	// Window
	UINT WindowMode = __GetWindowMode(Windowed ? true : false);

	if (!CMSWindow::Create(c_szName, 4, 0, WindowMode, ::LoadIcon( GetInstance(), MAKEINTRESOURCE( IDI_METIN2 ) ), IDC_CURSOR_NORMAL))
	{
		TraceError("CMSWindow::Create failed");
		SET_EXCEPTION(CREATE_WINDOW);
		return false;
	}

	if (m_pySystem.IsUseDefaultIME())
	{
		CPythonIME::Instance().UseDefaultIME();
	}

#if defined(ENABLE_DISCORD_RPC)
	m_pyNetworkStream.Discord_Start();
#endif

	if (!m_pySystem.IsWindowed())
	{
		m_isWindowed = false;
		m_isWindowFullScreenEnable = TRUE;
		__SetFullScreenWindow(GetWindowHandle(), width, height, m_pySystem.GetBPP());

		Windowed = true;
	}
	else
	{
		AdjustSize(m_pySystem.GetWidth(), m_pySystem.GetHeight());

		if (Windowed)
		{
			m_isWindowed = true;

			if (bAnotherWindow)
			{
				RECT rc;

				GetClientRect(&rc);

				int windowWidth = rc.right - rc.left;
				int windowHeight = (rc.bottom - rc.top);

				CMSApplication::SetPosition(GetScreenWidth() - windowWidth, GetScreenHeight() - 60 - windowHeight);
			}
			SetPosition(-8, 0); //Fix
		}
		else
		{
			m_isWindowed = false;
			SetPosition(0, 0);
		}
	}

	NANOEND
		///////////////////////////////////////////////////////////////////////////////////////////////////////////////////
		///////////////////////////////////////////////////////////////////////////////////////////////////////////////////

		// Cursor
		if (!CreateCursors())
		{
			TraceError("CMSWindow::Cursors Create Error");
			SET_EXCEPTION("CREATE_CURSOR");
			return false;
		}

		if (!m_pySystem.IsNoSoundCard())
		{
			// Sound
			if (!m_SoundEngine.Initialize())
			{
				TraceError("Failed to initialize sound manager!");
				return false; // Is this important enough to stop the client?
			}
		}

		extern bool GRAPHICS_CAPS_SOFTWARE_TILING;

		if (!m_pySystem.IsAutoTiling())
			GRAPHICS_CAPS_SOFTWARE_TILING = m_pySystem.IsSoftwareTiling();

		// Device
		if (!CreateDevice(m_pySystem.GetWidth(), m_pySystem.GetHeight(), Windowed, m_pySystem.GetBPP(), m_pySystem.GetFrequency()))
			return false;

		GrannyCreateSharedDeformBuffer();

		if (m_pySystem.IsAutoTiling())
		{
			if (m_grpDevice.IsFastTNL())
			{
				m_pyBackground.ReserveSoftwareTilingEnable(false);
			}
			else
			{
				m_pyBackground.ReserveSoftwareTilingEnable(true);
			}
		}
		else
		{
			m_pyBackground.ReserveSoftwareTilingEnable(m_pySystem.IsSoftwareTiling());
		}

		SetVisibleMode(true);

		if (m_isWindowFullScreenEnable)
		{
			SetWindowPos(GetWindowHandle(), HWND_TOP, 0, 0, width, height, SWP_SHOWWINDOW);
		}

		if (!InitializeKeyboard(GetWindowHandle()))
			return false;

		m_pySystem.GetDisplaySettings();

		// Mouse
		if (m_pySystem.IsSoftwareCursor())
			SetCursorMode(CURSOR_MODE_SOFTWARE);
		else
			SetCursorMode(CURSOR_MODE_HARDWARE);

		// Network
		if (!m_netDevice.Create())
		{
			TraceError("NetDevice::Create failed");
			SET_EXCEPTION("CREATE_NETWORK");
			return false;
		}

		if (!m_grpDevice.IsFastTNL())
			CGrannyLODController::SetMinLODMode(true);

		m_pyItem.Create();

		// Other Modules
		DefaultFont_Startup();

		CPythonIME::Instance().Create(GetWindowHandle());
		CPythonIME::Instance().SetText("", 0);
		CPythonTextTail::Instance().Initialize();

		// Light Manager
		m_LightManager.Initialize();

		CGraphicImageInstance::CreateSystem(32);
#if defined(__BL_RENDER_TARGET__)
		if (!CRenderTargetManager::Instance().CreateX8R8G8B8Texture(m_dwWidth, m_dwHeight))
			return false;

		if (!CRenderTargetManager::Instance().CreateA8R8G8B8Texture(m_dwWidth, m_dwHeight, CRenderTargetManager::ERENDERTARGETINDEX::RENDER_TARGET_INDEX_MYSHOPDECO))
			return false;

		if (!CRenderTargetManager::Instance().CreateA8R8G8B8Texture(m_dwWidth, m_dwHeight, CRenderTargetManager::ERENDERTARGETINDEX::RENDER_TARGET_INDEX_YUTNORI))
			return false;

		if (!CRenderTargetManager::Instance().CreateX8R8G8B8Texture(m_dwWidth, m_dwHeight, CRenderTargetManager::ERENDERTARGETINDEX::RENDER_TARGET_INDEX_ITEMPREVIEW))
			return false;
#endif

		// ¹é¾÷
		STICKYKEYS sStickKeys;
		memset(&sStickKeys, 0, sizeof(sStickKeys));
		sStickKeys.cbSize = sizeof(sStickKeys);
		SystemParametersInfo( SPI_GETSTICKYKEYS, sizeof(sStickKeys), &sStickKeys, 0 );
		m_dwStickyKeysFlag = sStickKeys.dwFlags;

		// ¼³Á¤
		sStickKeys.dwFlags &= ~(SKF_AVAILABLE|SKF_HOTKEYACTIVE);
		SystemParametersInfo( SPI_SETSTICKYKEYS, sizeof(sStickKeys), &sStickKeys, 0 );

		// SphereMap
		CGrannyMaterial::CreateSphereMap(0, "d:/ymir work/special/spheremap.jpg");
		CGrannyMaterial::CreateSphereMap(1, "d:/ymir work/special/spheremap01.jpg");
		return true;
}

void CPythonApplication::SetGlobalCenterPosition(int32_t x, int32_t y)
{
	CPythonBackground& rkBG=CPythonBackground::Instance();
	rkBG.GlobalPositionToLocalPosition(x, y);

	float z = CPythonBackground::Instance().GetHeight(x, y);

	CPythonApplication::Instance().SetCenterPosition(x, y, z);
}

void CPythonApplication::SetCenterPosition(float fx, float fy, float fz)
{
	m_v3CenterPosition.x = +fx;
	m_v3CenterPosition.y = -fy;
	m_v3CenterPosition.z = +fz;
}

void CPythonApplication::GetCenterPosition(TPixelPosition * pPixelPosition)
{
	pPixelPosition->x = +m_v3CenterPosition.x;
	pPixelPosition->y = -m_v3CenterPosition.y;
	pPixelPosition->z = +m_v3CenterPosition.z;
}


void CPythonApplication::SetServerTime(time_t tTime)
{
	m_dwStartLocalTime	= ELTimer_GetMSec();
	m_tServerTime		= tTime;
	m_tLocalStartTime	= time(0);
}

time_t CPythonApplication::GetServerTime()
{
	return (ELTimer_GetMSec() - m_dwStartLocalTime) + m_tServerTime;
}

// 2005.03.28 - MALL ¾ÆÀÌÅÛ¿¡ µé¾îÀÖ´Â ½Ã°£ÀÇ ´ÜÀ§°¡ ¼­¹ö¿¡¼­ time(0) À¸·Î ¸¸µé¾îÁö´Â
//              °ªÀÌ±â ¶§¹®¿¡ ´ÜÀ§¸¦ ¸ÂÃß±â À§ÇØ ½Ã°£ °ü·Ã Ã³¸®¸¦ º°µµ·Î Ãß°¡
time_t CPythonApplication::GetServerTimeStamp()
{
	return (time(0) - m_tLocalStartTime) + m_tServerTime;
}

float CPythonApplication::GetGlobalTime()
{
	return m_fGlobalTime;
}

float CPythonApplication::GetGlobalElapsedTime()
{
	return m_fGlobalElapsedTime;
}

void CPythonApplication::SetFPS(int iFPS)
{
	m_iFPS = iFPS;
}

int CPythonApplication::GetWidth()
{
	return m_dwWidth;
}

int CPythonApplication::GetHeight()
{
	return m_dwHeight;
}

void CPythonApplication::SetConnectData(const char * c_szIP, int iPort)
{
	m_strIP = c_szIP;
	m_iPort = iPort;
}

void CPythonApplication::GetConnectData(std::string & rstIP, int & riPort)
{
	rstIP	= m_strIP;
	riPort	= m_iPort;
}

void CPythonApplication::EnableSpecialCameraMode()
{
	m_isSpecialCameraMode = TRUE;
}

void CPythonApplication::SetCameraSpeed(int iPercentage)
{
	m_fCameraRotateSpeed = c_fDefaultCameraRotateSpeed * float(iPercentage) / 100.0f;
	m_fCameraPitchSpeed = c_fDefaultCameraPitchSpeed * float(iPercentage) / 100.0f;
	m_fCameraZoomSpeed = c_fDefaultCameraZoomSpeed * float(iPercentage) / 100.0f;
}

void CPythonApplication::SetForceSightRange(int iRange)
{
	m_iForceSightRange = iRange;
}

void CPythonApplication::Clear()
{
	m_pySystem.Clear();
}

void CPythonApplication::Destroy()
{
	// SphereMap
	CGrannyMaterial::DestroySphereMap();

	m_kWndMgr.Destroy();

	CPythonSystem::Instance().SaveConfig();

	DestroyCollisionInstanceSystem();
#if defined(__BL_RENDER_TARGET__)
	m_kRenderTargetManager.Destroy();
	m_pyIllustratedManager.Destroy();
	m_pyMyShopDecoManager.Destroy();
	m_pyYutnoriManager.Destroy();
	m_pyItemPreviewManager.Destroy();
#endif

	m_pySystem.SaveInterfaceStatus();

	m_pyEventManager.Destroy();	
	m_FlyingManager.Destroy();

	m_pyMiniMap.Destroy();

	m_pyTextTail.Destroy();
	m_pyChat.Destroy();	
	m_kChrMgr.Destroy();
	m_RaceManager.Destroy();

	m_pyItem.Destroy();
	m_kItemMgr.Destroy();

	m_pyBackground.Destroy();

	m_kEftMgr.Destroy();
	m_LightManager.Destroy();

	// Game Thread Pool
	CGameThreadPool::Instance().Destroy();

	// DEFAULT_FONT
	DefaultFont_Cleanup();
	// END_OF_DEFAULT_FONT

	GrannyDestroySharedDeformBuffer();

	m_pyGraphic.Destroy();
	
#if defined(ENABLE_DISCORD_RPC)
	m_pyNetworkStream.Discord_Close();
#endif	
	
	//m_pyNetworkDatagram.Destroy();	

	m_pyRes.Destroy();

	m_kGuildMarkDownloader.Disconnect();

	CGrannyModelInstance::DestroySystem();
	CGraphicImageInstance::DestroySystem();

	m_grpDevice.Destroy();

	//CSpeedTreeForestDirectX::Instance().Clear();

	CAttributeInstance::DestroySystem();
	CTextFileLoader::DestroySystem();
	DestroyCursors();

	CMSApplication::Destroy();

	STICKYKEYS sStickKeys;
	memset(&sStickKeys, 0, sizeof(sStickKeys));
	sStickKeys.cbSize = sizeof(sStickKeys);
	sStickKeys.dwFlags = m_dwStickyKeysFlag;
	SystemParametersInfo( SPI_SETSTICKYKEYS, sizeof(sStickKeys), &sStickKeys, 0 );
}

#if defined(__BL_RENDER_TARGET__)
void CPythonApplication::IllustratedCreate()
{
	CPythonIllustratedManager::Instance().CreateBackground(m_dwWidth, m_dwHeight);
}

void CPythonApplication::MyShopDecoBGCreate()
{
	CPythonMyShopDecoManager::Instance().CreateBackground(m_dwWidth, m_dwHeight);
}

void CPythonApplication::YutnoriCreate()
{
	CPythonYutnoriManager::Instance().Create(m_dwWidth, m_dwHeight);
}
#endif

#ifdef ENABLE_DAMAGE_PRINT_IMPROVE
void CPythonApplication::RenderDamageEffect()
{
	m_kEftMgr.UpdateDamageEffect();
	m_pyGraphic.SetGameRenderState();
	m_kEftMgr.RenderDamageEffect();
}
#endif
