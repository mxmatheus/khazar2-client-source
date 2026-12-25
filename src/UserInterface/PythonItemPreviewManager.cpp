#include "StdAfx.h"
#include "PythonApplication.h"
#include "PythonItemPreviewManager.h"
#include "../EterLib/Camera.h"
#include "../EterLib/RenderTargetManager.h"

CPythonItemPreviewManager::CPythonItemPreviewManager()
{
	Initialize();
}

CPythonItemPreviewManager::~CPythonItemPreviewManager()
{
	Destroy();
}

void CPythonItemPreviewManager::Initialize()
{
	m_pModel.reset();
	m_pBackground.reset();
	m_dwCurrentVnum = 0;
	m_dwTexWidth = 190;
	m_dwTexHeight = 210;
	m_fModelHeight = 170.0f;
	m_fModelRotation = 0.0f;
	m_bVisible = false;
}

void CPythonItemPreviewManager::Destroy()
{
	m_bVisible = false;
	m_pModel.reset();
	m_pBackground.reset();
	m_dwCurrentVnum = 0;
	m_fModelRotation = 0.0f;
}

bool CPythonItemPreviewManager::CreateBackground(const char* c_szImgPath, DWORD dwWidth, DWORD dwHeight)
{
	if (!c_szImgPath || !*c_szImgPath)
		return false;

	m_dwTexWidth = dwWidth ? dwWidth : 190;
	m_dwTexHeight = dwHeight ? dwHeight : 210;

	if (m_pBackground)
		return true;

	CResource* pResource = CResourceManager::Instance().GetResourcePointer(c_szImgPath);
	if (!pResource)
		return false;

	CGraphicImage* pImage = dynamic_cast<CGraphicImage*>(pResource);
	if (!pImage)
		return false;

	if (pImage->IsEmpty())
		pImage->Load();

	const float fImgW = static_cast<float>(pImage->GetWidth());
	const float fImgH = static_cast<float>(pImage->GetHeight());
	if (fImgW <= 0.0f || fImgH <= 0.0f)
		return false;

	m_pBackground = std::make_unique<CGraphicImageInstance>();
	m_pBackground->SetImagePointer(pImage);
	m_pBackground->SetScale(
		static_cast<float>(m_dwTexWidth) / fImgW,
		static_cast<float>(m_dwTexHeight) / fImgH
	);
	return true;
}

void CPythonItemPreviewManager::RenderBackground() const
{
	if (!m_bVisible)
		return;

	RECT rectRender;
	if (!CRenderTargetManager::Instance().GetRenderTargetRect(CRenderTargetManager::RENDER_TARGET_INDEX_ITEMPREVIEW, &rectRender))
		return;

	if (!CRenderTargetManager::Instance().ChangeRenderTarget(CRenderTargetManager::RENDER_TARGET_INDEX_ITEMPREVIEW))
		return;

	CRenderTargetManager::Instance().ClearRenderTarget(0xFF141414);
	CPythonGraphic::Instance().SetInterfaceRenderState();

	if (m_pBackground)
		m_pBackground->Render();

	CRenderTargetManager::Instance().ResetRenderTarget();
}

bool CPythonItemPreviewManager::SelectModel(DWORD dwVnum)
{
	if (m_dwCurrentVnum == dwVnum && m_pModel)
	{
		m_fModelRotation = 0.0f;
		m_pModel->SetRotation(0.0f);
		return true;
	}

	CInstanceBase::SCreateData kCreateData{};
	kCreateData.m_bType = (dwVnum <= 7) ? CActorInstance::TYPE_PC : CActorInstance::TYPE_NPC;
	kCreateData.m_dwRace = dwVnum;

	auto model = std::make_unique<CInstanceBase>();
	if (!model->Create(kCreateData))
	{
		m_pModel.reset();
		m_dwCurrentVnum = 0;
		return false;
	}

	m_pModel = std::move(model);
	m_dwCurrentVnum = dwVnum;
	m_fModelRotation = 0.0f;

	m_pModel->NEW_SetPixelPosition(TPixelPosition(0.0f, 0.0f, 0.0f));
	if (m_pModel->GetGraphicThingInstancePtr())
		m_pModel->GetGraphicThingInstancePtr()->ClearAttachingEffect();

	m_pModel->Refresh(CRaceMotionData::NAME_WAIT, true);
	m_pModel->SetLoopMotion(CRaceMotionData::NAME_WAIT, 0.0f, 0.0f);
	m_pModel->SetLODLimits(0, 100.0f);
	m_pModel->SetAlwaysRender(true);
	m_pModel->SetRotation(0.0f);

	float fHeight = 170.0f;
	if (m_pModel->GetGraphicThingInstancePtr())
	{
		const float h = m_pModel->GetGraphicThingInstanceRef().GetHeight();
		if (h > 10.0f)
			fHeight = h;
	}
	m_fModelHeight = fHeight;

	CCameraManager& rkCamMgr = CCameraManager::Instance();
	rkCamMgr.SetCurrentCamera(CCameraManager::DEFAULT_MYSHOPDECO_CAMERA);
	if (CCamera* pCam = rkCamMgr.GetCurrentCamera())
		pCam->SetTargetHeight((dwVnum <= 7) ? 110.0f : (m_fModelHeight * 0.5f));
	rkCamMgr.ResetToPreviousCamera();
	return true;
}

void CPythonItemPreviewManager::SetArmor(DWORD dwVnum)
{
	if (!m_bVisible || !m_pModel)
		return;
	m_pModel->ChangeArmor(dwVnum);
}

void CPythonItemPreviewManager::SetWeapon(DWORD dwVnum)
{
	if (!m_bVisible || !m_pModel)
		return;
	m_pModel->ChangeWeapon(dwVnum);
}

void CPythonItemPreviewManager::ChangeHair(DWORD dwVnum)
{
	if (!m_bVisible || !m_pModel)
		return;
	m_pModel->ChangeHair(dwVnum);
}

void CPythonItemPreviewManager::SetAcce(DWORD dwVnum)
{
	// Acce/Sash system is not enabled on this base; kept as safe no-op.
	(void)dwVnum;
}

void CPythonItemPreviewManager::SetVisibility(bool bShow)
{
	m_bVisible = bShow;
}

void CPythonItemPreviewManager::SetRotation(float fRot)
{
	m_fModelRotation = fRot;
}

void CPythonItemPreviewManager::UpdateModel()
{
	if (!m_bVisible || !m_pModel)
		return;

	m_fModelRotation += 0.8f;
	if (m_fModelRotation >= 360.0f)
		m_fModelRotation -= 360.0f;

	m_pModel->SetRotation(m_fModelRotation);
	m_pModel->Transform();
	m_pModel->GetGraphicThingInstanceRef().RotationProcess();
}

void CPythonItemPreviewManager::DeformModel() const
{
	if (!m_bVisible || !m_pModel)
		return;

	m_pModel->Deform();
}

void CPythonItemPreviewManager::RenderModel() const
{
	if (!m_bVisible || !m_pModel)
		return;

	RECT rectRender;
	if (!CRenderTargetManager::Instance().GetRenderTargetRect(CRenderTargetManager::RENDER_TARGET_INDEX_ITEMPREVIEW, &rectRender))
		return;

	const float fWidth = static_cast<float>(rectRender.right - rectRender.left);
	const float fHeight = static_cast<float>(rectRender.bottom - rectRender.top);
	if (fWidth <= 0.0f || fHeight <= 0.0f)
		return;

	if (!CRenderTargetManager::Instance().ChangeRenderTarget(CRenderTargetManager::RENDER_TARGET_INDEX_ITEMPREVIEW))
		return;

	CPythonGraphic& rkGraphic = CPythonGraphic::Instance();
	rkGraphic.ClearDepthBuffer();

	const float fFov = rkGraphic.GetFOV();
	const float fAspect = rkGraphic.GetAspect();
	const float fNearY = rkGraphic.GetNearY();
	const float fFarY = rkGraphic.GetFarY();

	const BOOL bIsFog = STATEMANAGER.GetRenderState(D3DRS_FOGENABLE);
	STATEMANAGER.SetRenderState(D3DRS_FOGENABLE, FALSE);

	rkGraphic.PushState();
	rkGraphic.SetGameRenderState();

	CCameraManager& rkCamMgr = CCameraManager::Instance();
	rkCamMgr.SetCurrentCamera(CCameraManager::DEFAULT_MYSHOPDECO_CAMERA);
	CCamera* pCam = rkCamMgr.GetCurrentCamera();

	if (pCam)
	{
		if (m_dwCurrentVnum <= 7)
		{
			pCam->SetViewParams(
				D3DXVECTOR3(0.0f, -1500.0f, 600.0f),
				D3DXVECTOR3(0.0f, 0.0f, 95.0f),
				D3DXVECTOR3(0.0f, 0.0f, 1.0f)
			);
		}
		else
		{
			const float fDist = m_fModelHeight * 8.9f;
			pCam->SetViewParams(
				D3DXVECTOR3(0.0f, -fDist, m_fModelHeight * 0.45f),
				D3DXVECTOR3(0.0f, 0.0f, m_fModelHeight * 0.45f),
				D3DXVECTOR3(0.0f, 0.0f, 1.0f)
			);
		}
	}

	rkGraphic.UpdateViewMatrix();
	rkGraphic.SetPerspective(10.0f, fWidth / fHeight, 100.0f, 15000.0f);

	m_pModel->Render();

	rkCamMgr.ResetToPreviousCamera();
	rkGraphic.PopState();
	rkGraphic.SetPerspective(fFov, fAspect, fNearY, fFarY);
	CRenderTargetManager::Instance().ResetRenderTarget();
	STATEMANAGER.SetRenderState(D3DRS_FOGENABLE, bIsFog);
}
