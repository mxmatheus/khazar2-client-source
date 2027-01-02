#pragma once

#include <d3d9.h>
#include <d3dx9.h>
#include <cstdint>

class CPostProcessManager
{
public:
	struct Settings
	{
		int   iGodrays      = 0;   // 0: off, 1: low, 2: high
		int   iBloom        = 0;   // 0: off, 1: soft, 2: strong
		int   iColorGrading = 0;   // 0: off, 1: vibrant, 2: cinematic
		int   iSharpen      = 0;   // 0: off, 1: low, 2: medium
		int   iDoF          = 0;   // 0: off, 1: light
		int   iSkyMode      = 0;   // 0: classic, 1: day, 2: sunset, 3: night
		int   iAniso        = 0;   // 0: off, 1: 4x, 2: 8x, 3: 16x
		int   iWater        = 0;   // 0: classic, 1: nextgen
		bool  bRimLight     = false;
		bool  bWind         = false;
		int   iWeather      = 0;   // 0: clear, 1: rain
		bool  bHeightFog    = false;
		bool  bFXAA         = false;
		bool  bSSAO         = false;
		bool  bPointLights  = false;
		float fSunScreenX   = 0.5f;
		float fSunScreenY   = 0.18f;
		float fSunVisible   = 1.0f;
		float fTime         = 0.0f;
	};

	static CPostProcessManager& Instance();

	void Initialize(LPDIRECT3DDEVICE9EX pDevice);
	void Destroy();

	void OnLostDevice();
	void OnResetDevice(LPDIRECT3DDEVICE9EX pDevice, UINT uWidth, UINT uHeight);

	void SetSettings(const Settings& s) { m_Settings = s; }
	const Settings& GetSettings() const { return m_Settings; }

	// Sun/Moon direction & sky mode synced before shadow map rendering
	void SetSunContext(int iSkyMode, const D3DXVECTOR3& vSunDir, bool bDynamicEnvShadows = false)
	{
		m_Settings.iSkyMode = iSkyMode;
		m_vSunDir = vSunDir;
		m_bDynamicEnvShadows = bDynamicEnvShadows;
	}
	const D3DXVECTOR3& GetSunDir() const { return m_vSunDir; }
	bool IsDynamicEnvShadows() const { return m_bDynamicEnvShadows; }

	bool IsActive() const;

	// Global fog override enforced inside CStateManager::SetRenderState
	void SetFogOverride(bool bOverrideColor, DWORD dwFogColor, bool bOverrideRange, float fFogStart, float fFogEnd);
	void FilterRenderState(D3DRENDERSTATETYPE Type, DWORD& Value) const;

	// Procedural FOV-independent Skydome (5-octave FBM clouds, storm clouds during rain, craters moon, stars, Mie sun)
	void RenderSkydome(LPDIRECT3DDEVICE9EX pDevice, const D3DXVECTOR3& vCamPos, const D3DXVECTOR3& vSunDir, int iSkyMode, float fTime, float fRainIntensity = 0.0f);

	// Next-gen HLSL Water Pixel Shader wrapper around CMapOutdoor::RenderWater()
	void BeginWaterPass(LPDIRECT3DDEVICE9EX pDevice, const D3DXVECTOR3& vSunDir, int iSkyMode, float fTime);
	void EndWaterPass(LPDIRECT3DDEVICE9EX pDevice);

	// Smooth rain intensity (0->1 over ~7s) & gradual surface wetness (0->1 over ~18s)
	float UpdateRainIntensity(int iWeather, float fTime);
	float GetRainIntensity() const { return m_fRainIntensity; }
	float GetWetness() const { return m_fWetness; }
	void  CaptureSceneForSSR(LPDIRECT3DDEVICE9EX pDevice);

	// Faz 4A/4B: World-Space Rain, Terrain SSR Puddles & Cloud Shadows, Volumetric Height Fog
	typedef float (*TGetHeightFn)(float x, float y, void* pUser);
	void RenderWeather(LPDIRECT3DDEVICE9EX pDevice, const D3DXVECTOR3& vFocusPos, int iWeather, int iSkyMode, float fTime);
	void RenderWeatherTerrain(LPDIRECT3DDEVICE9EX pDevice, const D3DXVECTOR3& vFocusPos, const D3DXVECTOR3& vSunDir, int iWeather, int iSkyMode, float fTime, TGetHeightFn fnGetHeight, void* pUser);
	void RenderHeightFog(LPDIRECT3DDEVICE9EX pDevice, const D3DXVECTOR3& vAnchorXY, const D3DXVECTOR3& vSunDir, float fFixedWorldZ, int iSkyMode, float fTime);

	// Apply Anisotropic Filtering immediately to texture samplers
	void ApplyAnisotropicFiltering(LPDIRECT3DDEVICE9EX pDevice, int iAnisoLevel);

	// Call at the beginning of 3D world rendering (before RenderSky)
	bool BeginScene3D(LPDIRECT3DDEVICE9EX pDevice);

	// Call at the end of 3D world rendering (BEFORE 2D UI rendering)
	void EndScene3D(LPDIRECT3DDEVICE9EX pDevice);

private:
	CPostProcessManager() = default;
	~CPostProcessManager();

	bool EnsureShaders(LPDIRECT3DDEVICE9EX pDevice);
	bool EnsureRenderTargets(LPDIRECT3DDEVICE9EX pDevice, UINT uWidth, UINT uHeight);
	void ReleaseRenderTargets();
	void ReleaseShaders();
	void DrawFullscreenQuad(LPDIRECT3DDEVICE9EX pDevice, UINT uWidth, UINT uHeight);

	Settings m_Settings{};

	// Fog override state (checked inside CStateManager::SetRenderState)
	bool  m_bOverrideFogColor = false;
	DWORD m_dwFogColor        = 0;
	bool  m_bOverrideFogRange = false;
	float m_fFogStart         = 8500.0f;
	float m_fFogEnd           = 21000.0f;

	LPDIRECT3DDEVICE9EX m_pDevice = nullptr;

	// D3DPOOL_DEFAULT render targets (recreated on lost/reset/resize)
	IDirect3DSurface9* m_pSavedBackBuffer = nullptr;
	IDirect3DTexture9* m_pSceneTex        = nullptr;
	IDirect3DSurface9* m_pSceneSurf       = nullptr;
	IDirect3DTexture9* m_pBloomTexA       = nullptr;
	IDirect3DSurface9* m_pBloomSurfA      = nullptr;
	IDirect3DTexture9* m_pBloomTexB       = nullptr;
	IDirect3DSurface9* m_pBloomSurfB      = nullptr;
	IDirect3DTexture9* m_pPostTex         = nullptr;
	IDirect3DSurface9* m_pPostSurf        = nullptr;
	IDirect3DTexture9* m_pReflectTex      = nullptr;
	IDirect3DSurface9* m_pReflectSurf     = nullptr;
	IDirect3DTexture9* m_pSSAOTex         = nullptr;
	IDirect3DSurface9* m_pSSAOSurf        = nullptr;

	// Compiled HLSL shaders (embedded source, no external files)
	IDirect3DPixelShader9*     m_pPSBright         = nullptr;
	IDirect3DPixelShader9*     m_pPSBlur           = nullptr;
	IDirect3DPixelShader9*     m_pPSComposite      = nullptr;
	IDirect3DPixelShader9*     m_pPSSkydome        = nullptr;
	IDirect3DPixelShader9*     m_pPSWater          = nullptr;
	IDirect3DPixelShader9*     m_pPSFXAA           = nullptr;
	IDirect3DPixelShader9*     m_pPSWeatherTerrain = nullptr;
	IDirect3DPixelShader9*     m_pPSSSAO           = nullptr;
	IDirect3DPixelShader9*     m_pPSHeightFog      = nullptr;
	IDirect3DVertexShader9*    m_pVSWater          = nullptr;
	IDirect3DVertexShader9*    m_pVSWeatherTerrain = nullptr;
	IDirect3DVertexShader9*    m_pVSHeightFog      = nullptr;
	IDirect3DVertexDeclaration9* m_pWaterDecl      = nullptr;
	IDirect3DVertexDeclaration9* m_pWTerrainDecl   = nullptr;
	IDirect3DVertexDeclaration9* m_pHFogDecl       = nullptr;

	// Saved water shader state
	bool m_bInWaterPass = false;
	IDirect3DPixelShader9*       m_pOldWaterPS   = nullptr;
	IDirect3DVertexShader9*      m_pOldWaterVS   = nullptr;
	IDirect3DVertexDeclaration9* m_pOldWaterDecl = nullptr;
	DWORD m_dwOldWaterZWrite = TRUE;
	DWORD m_dwOldWaterAlpha  = FALSE;
	DWORD m_dwOldWaterSrc    = D3DBLEND_SRCALPHA;
	DWORD m_dwOldWaterDst    = D3DBLEND_INVSRCALPHA;

	UINT  m_uWidth          = 0;
	UINT  m_uHeight         = 0;
	D3DXVECTOR3 m_vSunDir   = D3DXVECTOR3(0.35f, 0.65f, 0.62f);
	bool  m_bDynamicEnvShadows = false;
	float m_fRainIntensity  = 0.0f;
	float m_fWetness        = 0.0f;
	float m_fLastRainTime   = -1.0f;
	bool  m_bInScene3D      = false;
	bool  m_bShaderTried    = false;
	bool  m_bShaderOK       = false;
};
