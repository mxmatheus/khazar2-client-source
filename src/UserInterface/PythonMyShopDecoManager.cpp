/*
* blackdragonx61 / Mali
*/

#include "StdAfx.h"

#include "PythonApplication.h"
#include "PythonMyShopDecoManager.h"
#include "../eterLib/Camera.h"
#include "../EterBase/Stl.h"

CPythonMyShopDecoManager::CPythonMyShopDecoManager()
{
	Initialize();
}

CPythonMyShopDecoManager::~CPythonMyShopDecoManager()
{
	Destroy();
}

void CPythonMyShopDecoManager::Initialize()
{
	m_pBackgroundImage = nullptr;
	m_pModelInstance = nullptr;
	m_bShow = false;
	m_fRot = 0.0f;
}

void CPythonMyShopDecoManager::Destroy()
{
	m_bShow = false;
	m_fRot = 0.0f;
	m_pModelInstance = nullptr;

	if (m_pBackgroundImage)
	{
		delete m_pBackgroundImage;
		m_pBackgroundImage = nullptr;
	}

	stl_wipe_second(m_ModelInstanceMap);
}

bool CPythonMyShopDecoManager::CreateBackground(DWORD dwWidth, DWORD dwHeight)
{
	if (!m_pBackgroundImage)
	{
		CResource* pResource = CResourceManager::Instance().GetResourcePointer("d:/ymir work/ui/game/myshop_deco/model_view_bg.sub");
		if (pResource && !pResource->IsEmpty())
		{
			m_pBackgroundImage = new CGraphicImageInstance;
			m_pBackgroundImage->SetImagePointer(static_cast<CGraphicImage*>(pResource));
			m_pBackgroundImage->SetScale(static_cast<float>(dwWidth) / 190.0f, static_cast<float>(dwHeight) / 210.0f);
		}
	}

	return true;
}

void CPythonMyShopDecoManager::RenderBackground() const
{
	if (!m_bShow)
		return;

	RECT rectRender;
	if (!CRenderTargetManager::instance().GetRenderTargetRect(CRenderTargetManager::ERENDERTARGETINDEX::RENDER_TARGET_INDEX_MYSHOPDECO, &rectRender))
		return;

	if (!CRenderTargetManager::instance().ChangeRenderTarget(CRenderTargetManager::ERENDERTARGETINDEX::RENDER_TARGET_INDEX_MYSHOPDECO))
		return;

	CRenderTargetManager::instance().ClearRenderTarget();
	CPythonGraphic::Instance().SetInterfaceRenderState();

	if (m_pBackgroundImage)
		m_pBackgroundImage->Render();

	CRenderTargetManager::instance().ResetRenderTarget();
}

bool CPythonMyShopDecoManager::CreateModelInstance(DWORD dwVnum)
{
	if (GetModelInstance(dwVnum))
		return true;

	CInstanceBase::SCreateData kCreateData;
	memset(&kCreateData, 0, sizeof(kCreateData));
	kCreateData.m_bType = CActorInstance::TYPE_OBJECT;
	kCreateData.m_dwRace = dwVnum;

	CInstanceBase* pModel = new CInstanceBase();
	if (!pModel->Create(kCreateData))
	{
		delete pModel;
		return false;
	}

	m_ModelInstanceMap.emplace(dwVnum, pModel);
	return true;
}

CInstanceBase* CPythonMyShopDecoManager::GetModelInstance(DWORD dwVnum) const
{
	const auto it = m_ModelInstanceMap.find(dwVnum);
	if (m_ModelInstanceMap.end() == it)
		return nullptr;

	return it->second;
}

bool CPythonMyShopDecoManager::SelectModel(DWORD dwVnum)
{
	if (!dwVnum)
	{
		m_pModelInstance = nullptr;
		return false;
	}

	if (!CreateModelInstance(dwVnum))
	{
		m_pModelInstance = nullptr;
		return false;
	}

	m_pModelInstance = GetModelInstance(dwVnum);
	if (!m_pModelInstance)
		return false;

	m_pModelInstance->GetGraphicThingInstancePtr()->ClearAttachingEffect();
	m_fRot = 0.0f;

	m_pModelInstance->Refresh(CRaceMotionData::NAME_WAIT, true);
	m_pModelInstance->SetLoopMotion(CRaceMotionData::NAME_WAIT, 0.0f, 0.0f);
	m_pModelInstance->SetLODLimits(0, 100.0f);
	m_pModelInstance->SetAlwaysRender(true);
	m_pModelInstance->SetRotation(0.0f);
	m_pModelInstance->NEW_SetPixelPosition(TPixelPosition(0.0f, 0.0f, 0.0f));

	CCameraManager::instance().SetCurrentCamera(CCameraManager::DEFAULT_MYSHOPDECO_CAMERA);
	CCamera* pCam = CCameraManager::instance().GetCurrentCamera();
	if (pCam)
		pCam->SetTargetHeight(110.0f);
	CCameraManager::instance().ResetToPreviousCamera();

	return true;
}

void CPythonMyShopDecoManager::UpdateModel()
{
	if (!m_bShow)
		return;

	if (!m_pModelInstance)
		return;

	if (m_fRot < 360.0f)
		m_fRot += 1.0f;
	else
		m_fRot = 0.0f;

	m_pModelInstance->SetRotation(m_fRot);
	m_pModelInstance->Transform();

	CActorInstance& rkModelActor = m_pModelInstance->GetGraphicThingInstanceRef();
	rkModelActor.RotationProcess();
}

void CPythonMyShopDecoManager::DeformModel() const
{
	if (!m_bShow)
		return;

	if (!m_pModelInstance)
		return;

	m_pModelInstance->Deform();
}

void CPythonMyShopDecoManager::RenderModel() const
{
	if (!m_bShow)
		return;

	RECT rectRender;
	if (!CRenderTargetManager::instance().GetRenderTargetRect(CRenderTargetManager::ERENDERTARGETINDEX::RENDER_TARGET_INDEX_MYSHOPDECO, &rectRender))
		return;

	const float fWidth = static_cast<float>(rectRender.right - rectRender.left);
	const float fHeight = static_cast<float>(rectRender.bottom - rectRender.top);
	if (fWidth <= 0.0f || fHeight <= 0.0f)
		return;

	if (!CRenderTargetManager::instance().ChangeRenderTarget(CRenderTargetManager::ERENDERTARGETINDEX::RENDER_TARGET_INDEX_MYSHOPDECO))
		return;

	if (!m_pModelInstance)
	{
		CRenderTargetManager::instance().ResetRenderTarget();
		return;
	}

	CPythonGraphic::Instance().ClearDepthBuffer();

	const float fFov = CPythonGraphic::Instance().GetFOV();
	const float fAspect = CPythonGraphic::Instance().GetAspect();
	const float fNearY = CPythonGraphic::Instance().GetNearY();
	const float fFarY = CPythonGraphic::Instance().GetFarY();

#if defined(__BL_FOG_FIX__)
	const BOOL bIsFog = CPythonBackground::Instance().GetFogMode();
#else
	const BOOL bIsFog = STATEMANAGER.GetRenderState(D3DRS_FOGENABLE);
#endif
	STATEMANAGER.SetRenderState(D3DRS_FOGENABLE, 0);

	CCameraManager::instance().SetCurrentCamera(CCameraManager::DEFAULT_MYSHOPDECO_CAMERA);
	CCamera* pCam = CCameraManager::instance().GetCurrentCamera();

	CPythonGraphic::Instance().PushState();

	if (pCam)
	{
		pCam->SetViewParams(
			D3DXVECTOR3(0.0f, -1500.0f, 600.0f),
			D3DXVECTOR3(0.0f, 0.0f, 0.0f),
			D3DXVECTOR3(0.0f, 0.0f, 1.0f)
		);
	}

	CPythonApplication::Instance().SetMyShopDecoCameraPosition();

	CPythonGraphic::Instance().SetPerspective(10.0f, fWidth / fHeight, 100.0f, 15000.0f);

	m_pModelInstance->Render();

	CCameraManager::instance().ResetToPreviousCamera();
	CPythonGraphic::Instance().PopState();
	CPythonGraphic::Instance().SetPerspective(fFov, fAspect, fNearY, fFarY);
	CRenderTargetManager::instance().ResetRenderTarget();
	STATEMANAGER.SetRenderState(D3DRS_FOGENABLE, bIsFog);
}

void CPythonMyShopDecoManager::SetShow(bool bShow)
{
	m_bShow = bShow;
}
