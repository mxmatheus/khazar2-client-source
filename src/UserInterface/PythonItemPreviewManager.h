#pragma once

#include "InstanceBase.h"
#include <memory>

class CPythonItemPreviewManager : public CSingleton<CPythonItemPreviewManager>
{
public:
	CPythonItemPreviewManager();
	virtual ~CPythonItemPreviewManager();

	void Initialize();
	void Destroy();

	bool CreateBackground(const char* c_szImgPath, DWORD dwWidth, DWORD dwHeight);
	void RenderBackground() const;

	bool SelectModel(DWORD dwVnum);
	void SetArmor(DWORD dwVnum);
	void SetWeapon(DWORD dwVnum);
	void ChangeHair(DWORD dwVnum);
	void SetAcce(DWORD dwVnum);

	void UpdateModel();
	void DeformModel() const;
	void RenderModel() const;

	void SetVisibility(bool bShow);
	void SetRotation(float fRot);

private:
	std::unique_ptr<CInstanceBase> m_pModel;
	std::unique_ptr<CGraphicImageInstance> m_pBackground;
	DWORD m_dwCurrentVnum;
	DWORD m_dwTexWidth;
	DWORD m_dwTexHeight;
	float m_fModelHeight;
	float m_fModelRotation;
	bool m_bVisible;
};
