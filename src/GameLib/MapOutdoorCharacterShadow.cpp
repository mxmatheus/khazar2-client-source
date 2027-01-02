#include "StdAfx.h"
#include "EterLib/StateManager.h"
#include "EterLib/Camera.h"
#ifdef ENABLE_NEXTGEN_GRAPHICS
#include "EterLib/PostProcessManager.h"
#include "SpeedTreeLib/SpeedTreeForestDirectX.h"
#endif

#include "MapOutdoor.h"

static int recreate = false;

void CMapOutdoor::SetShadowTextureSize(WORD size)
{
	if (m_wShadowMapSize != size)
	{
		recreate = true;
		Tracenf("ShadowTextureSize changed %d -> %d", m_wShadowMapSize, size);
	}

	m_wShadowMapSize = size;
}

void CMapOutdoor::CreateCharacterShadowTexture()
{
	extern bool GRAPHICS_CAPS_CAN_NOT_DRAW_SHADOW;

	if (GRAPHICS_CAPS_CAN_NOT_DRAW_SHADOW)
		return;

	ReleaseCharacterShadowTexture();

	if (IsLowTextureMemory())
		SetShadowTextureSize(128);

	m_ShadowMapViewport.X = 1;
	m_ShadowMapViewport.Y = 1;
	m_ShadowMapViewport.Width = m_wShadowMapSize - 2;
	m_ShadowMapViewport.Height = m_wShadowMapSize - 2;
	m_ShadowMapViewport.MinZ = 0.0f;
	m_ShadowMapViewport.MaxZ = 1.0f;

	if (FAILED(ms_lpd3dDevice->CreateTexture(m_wShadowMapSize, m_wShadowMapSize, 1, D3DUSAGE_RENDERTARGET, D3DFMT_R5G6B5, D3DPOOL_DEFAULT, &m_lpCharacterShadowMapTexture, nullptr)))
	{
		TraceError("CMapOutdoor Unable to create Character Shadow render target texture\n");
		return;
	}

	if (FAILED(m_lpCharacterShadowMapTexture->GetSurfaceLevel(0, &m_lpCharacterShadowMapRenderTargetSurface)))
	{
		TraceError("CMapOutdoor Unable to GetSurfaceLevel Character Shadow render target texture\n");
		return;
	}

	if (FAILED(ms_lpd3dDevice->CreateDepthStencilSurface(m_wShadowMapSize, m_wShadowMapSize, D3DFMT_D16, D3DMULTISAMPLE_NONE, 0, TRUE, &m_lpCharacterShadowMapDepthSurface, nullptr)))
	{
		TraceError("CMapOutdoor Unable to create Character Shadow depth Surface\n");
		return;
	}
}

void CMapOutdoor::ReleaseCharacterShadowTexture()
{
	SAFE_RELEASE(m_lpCharacterShadowMapRenderTargetSurface);
	SAFE_RELEASE(m_lpCharacterShadowMapDepthSurface);
	SAFE_RELEASE(m_lpCharacterShadowMapTexture);
}

DWORD dwLightEnable = FALSE;

static D3DXVECTOR3 s_v3LastShadowEye(0.0f, 0.0f, 0.0f);
static D3DXVECTOR3 s_v3LastShadowTarget(0.0f, 0.0f, 0.0f);
static D3DXMATRIX  s_matLastLightView;
static D3DXMATRIX  s_matLastLightProj;

bool CMapOutdoor::BeginRenderCharacterShadowToTexture()
{
	D3DXMATRIX matLightView, matLightProj;
	
	CCamera* pCurrentCamera = CCameraManager::Instance().GetCurrentCamera();

	if (!pCurrentCamera)
		return false;

	if (recreate)
	{
		CreateCharacterShadowTexture();
		recreate = false;
	}

	D3DXVECTOR3 v3Target = pCurrentCamera->GetTarget();

	D3DXVECTOR3 v3Eye(v3Target.x - 1.732f * 1250.0f,
					  v3Target.y - 1250.0f,
					  v3Target.z + 2.0f * 1.732f * 1250.0f);
	DWORD dwShadowFactor = 0xFF808080;
	float fOrthoSize = 2550.0f;

#ifdef ENABLE_NEXTGEN_GRAPHICS
	{
		auto& pp = CPostProcessManager::Instance();
		const int iSkyMode = pp.GetSettings().iSkyMode;
		if (iSkyMode > 0)
		{
			D3DXVECTOR3 vSun = pp.GetSunDir();
			if (vSun.z < 0.30f)
				vSun.z = 0.30f; // prevent grazing-angle clipping at sunset
			D3DXVec3Normalize(&vSun, &vSun);
			v3Eye = v3Target + vSun * 4000.0f;

			if (pp.IsDynamicEnvShadows())
				fOrthoSize = 4800.0f; // wide frustum so tall trees & buildings cast full shadows

			// Shadow opacity per sky mode & rain overcast (255 = invisible, 128 = crisp)
			float fGray = (iSkyMode == 3) ? 196.0f : ((iSkyMode == 2) ? 152.0f : 128.0f);
			const float fRain = pp.GetRainIntensity();
			if (fRain > 0.01f)
			{
				const float fRainFade = (fRain > 0.5f) ? std::min(1.0f, (fRain - 0.5f) * 2.0f) : 0.0f;
				const float fSoftTarget = 228.0f;
				fGray = fGray + (fSoftTarget - fGray) * (fRain * 0.35f + fRainFade * 0.50f);
			}
			const DWORD c = static_cast<DWORD>(std::max(64.0f, std::min(245.0f, fGray)));
			dwShadowFactor = D3DCOLOR_ARGB(0xFF, c, c, c);
		}
	}
#endif

	const auto vv = D3DXVECTOR3(0.0f, 0.0f, 1.0f);
	D3DXMatrixLookAtRH(&matLightView,
					   &v3Eye,
					   &v3Target,
					   &vv);
	
	D3DXMatrixOrthoRH(&matLightProj, fOrthoSize, fOrthoSize, 1.0f, 15000.0f);

	s_v3LastShadowEye = v3Eye;
	s_v3LastShadowTarget = v3Target;
	s_matLastLightView = matLightView;
	s_matLastLightProj = matLightProj;

	STATEMANAGER.SaveTransform(D3DTS_VIEW, &matLightView);
	STATEMANAGER.SaveTransform(D3DTS_PROJECTION, &matLightProj);

	dwLightEnable = STATEMANAGER.GetRenderState(D3DRS_LIGHTING);
	STATEMANAGER.SetRenderState(D3DRS_LIGHTING, FALSE);
	
	STATEMANAGER.SaveRenderState(D3DRS_TEXTUREFACTOR, dwShadowFactor);
	STATEMANAGER.SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
	STATEMANAGER.SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TFACTOR);
	STATEMANAGER.SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
	STATEMANAGER.SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	
	ms_lpd3dDevice->GetDepthStencilSurface(&m_lpBackupDepthSurface);
	ms_lpd3dDevice->GetRenderTarget(0, &m_lpBackupRenderTargetSurface);

	ms_lpd3dDevice->SetRenderTarget(0, m_lpCharacterShadowMapRenderTargetSurface);
	ms_lpd3dDevice->SetDepthStencilSurface(m_lpCharacterShadowMapDepthSurface);
	
	ms_lpd3dDevice->Clear(0, NULL, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xFFFFFFFF, 1.0f, 0);
	
	ms_lpd3dDevice->GetViewport(&m_BackupViewport);
	ms_lpd3dDevice->SetViewport(&m_ShadowMapViewport);
	
	return true;
}

void CMapOutdoor::RenderEnvironmentShadowToTexture()
{
#ifdef ENABLE_NEXTGEN_GRAPHICS
	if (!CPostProcessManager::Instance().IsDynamicEnvShadows())
		return;

	const DWORD dwOldFog = STATEMANAGER.GetRenderState(D3DRS_FOGENABLE);
	STATEMANAGER.SetRenderState(D3DRS_FOGENABLE, FALSE);
	STATEMANAGER.SetRenderState(D3DRS_LIGHTING, FALSE);

	// 1. Nearby static map objects & buildings
	if (IsVisiblePart(PART_OBJECT))
	{
		static std::vector<CGraphicThingInstance*> s_kVct_ShadowObj;
		s_kVct_ShadowObj.clear();
		s_kVct_ShadowObj.reserve(256);

		for (int i = 0; i < AROUND_AREA_NUM; ++i)
		{
			CArea* pArea = nullptr;
			if (GetAreaPointer(i, &pArea) && pArea)
				pArea->CollectRenderingObject(s_kVct_ShadowObj);
		}

		const float fMaxDistSq = 3600.0f * 3600.0f;
		for (CGraphicThingInstance* pInst : s_kVct_ShadowObj)
		{
			if (!pInst)
				continue;
			const D3DXVECTOR3& vPos = pInst->GetPosition();
			const float dx = vPos.x - s_v3LastShadowTarget.x;
			const float dy = vPos.y - s_v3LastShadowTarget.y;
			if (dx * dx + dy * dy > fMaxDistSq)
				continue;
			pInst->RenderToShadowMap();
		}
	}

	// 2. Nearby SpeedTree trees (branches, fronds & alpha-tested leaves)
	if (IsVisiblePart(PART_TREE))
	{
		CSpeedTreeForestDirectX& rkForest = CSpeedTreeForestDirectX::Instance();
		rkForest.UpdateCompundMatrix(s_v3LastShadowEye, s_matLastLightView, s_matLastLightProj);
		rkForest.Render(Forest_RenderBranches | Forest_RenderFronds | Forest_RenderLeaves | Forest_RenderToShadow);

		// Restore fixed-function shadow stage state
		STATEMANAGER.SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TFACTOR);
		STATEMANAGER.SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
		STATEMANAGER.SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
		STATEMANAGER.SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	}

	STATEMANAGER.SetRenderState(D3DRS_FOGENABLE, dwOldFog);
#endif
}

void CMapOutdoor::EndRenderCharacterShadowToTexture()
{
	ms_lpd3dDevice->SetViewport(&m_BackupViewport);

	ms_lpd3dDevice->SetDepthStencilSurface(m_lpBackupDepthSurface);
	ms_lpd3dDevice->SetRenderTarget(0, m_lpBackupRenderTargetSurface);

	SAFE_RELEASE(m_lpBackupRenderTargetSurface);
	SAFE_RELEASE(m_lpBackupDepthSurface);

	STATEMANAGER.RestoreTransform(D3DTS_VIEW);
	STATEMANAGER.RestoreTransform(D3DTS_PROJECTION);

	// Restore Device Context
	STATEMANAGER.SetRenderState(D3DRS_LIGHTING, dwLightEnable);
	STATEMANAGER.RestoreRenderState(D3DRS_TEXTUREFACTOR);
}
