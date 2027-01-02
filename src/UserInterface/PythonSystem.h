#pragma once

class CPythonSystem : public CSingleton<CPythonSystem>
{
	public:
		enum EWindow
		{
			WINDOW_STATUS,
			WINDOW_INVENTORY,
			WINDOW_ABILITY,
			WINDOW_SOCIETY,
			WINDOW_JOURNAL,
			WINDOW_COMMAND,

			WINDOW_QUICK,
			WINDOW_GAUGE,
			WINDOW_MINIMAP,
			WINDOW_CHAT,

			WINDOW_MAX_NUM,
		};

		enum
		{
			FREQUENCY_MAX_NUM  = 30,
			RESOLUTION_MAX_NUM = 100
		};

		typedef struct SResolution
		{
			DWORD	width;
			DWORD	height;
			DWORD	bpp;		// bits per pixel (high-color = 16bpp, true-color = 32bpp)

			DWORD	frequency[20];
			BYTE	frequency_count;
		} TResolution;

		typedef struct SWindowStatus
		{
			int		isVisible;
			int		isMinimized;

			int		ixPosition;
			int		iyPosition;
			int		iHeight;
		} TWindowStatus;

		typedef struct SConfig
		{
			DWORD			width;
			DWORD			height;
			DWORD			bpp;
			DWORD			frequency;

			bool			is_software_cursor;
			bool			is_object_culling;
			int				iDistance;
			int				iShadowLevel;
			// MR-14: Fog update by Alaric
			int 			iFogLevel;
			// MR-14: -- END OF -- Fog update by Alaric

			FLOAT			music_volume;
			FLOAT			voice_volume;

			int				gamma;

			int				isSaveID;
			char			SaveID[20];

			bool			bWindowed;
			bool			bDecompressDDS;
			bool			bNoSoundCard;
			bool			bUseDefaultIME;
			BYTE			bSoftwareTiling;
			bool			bViewChat;
			bool			bAlwaysShowName;
			bool			bShowDamage;
			bool			bShowSalesText;
#if defined(WJ_SHOW_MOB_INFO) && defined(ENABLE_SHOW_MOBAIFLAG)
			bool			bShowMobAIFlag;
#endif
#if defined(WJ_SHOW_MOB_INFO) && defined(ENABLE_SHOW_MOBLEVEL)
			bool			bShowMobLevel;
#endif
#if defined(__BL_HIDE_EFFECT__)
			bool			bBuffEffect;
			bool			bSkillEffect;
#endif
#ifdef ENABLE_IKASHOP_RENEWAL
#ifdef EXTEND_IKASHOP_PRO
			float			shopRangeView = 5000.f;
#endif
#endif
#ifdef ENABLE_FOV_OPTION
			float			fFOV;
#endif
#ifdef ENABLE_NEXTGEN_GRAPHICS
			int				iGfxProfile;        // 0: Klasik, 1: Yeni Nesil, 2: Ozel
			int				iGfxSky;            // 0: Klasik, 1: Gercekci Gunduz, 2: Gun Batimi, 3: Gece
			bool			bGfxSkyFog;         // 0/1
			int				iGfxViewDistance;   // 0: Yakin, 1: Orta, 2: Uzak
			int				iGfxGodrays;        // 0: Kapali, 1: Dusuk, 2: Yuksek
			int				iGfxBloom;          // 0: Kapali, 1: Yumusak, 2: Guclu
			int				iGfxColorGrading;   // 0: Kapali, 1: Canli, 2: Sinematik
			int				iGfxShadowQuality;  // 0: Kapali, 1: Dusuk, 2: Orta, 3: Yuksek
			bool			bGfxRimLight;       // 0/1
			int				iGfxDoF;            // 0: Kapali, 1: Hafif
			int				iGfxAniso;          // 0: Kapali, 1: 4x, 2: 8x, 3: 16x
			int				iGfxSharpen;        // 0: Kapali, 1: Dusuk, 2: Orta
			int				iGfxWater;          // 0: Klasik, 1: Yeni Nesil
			bool			bGfxWind;           // 0/1
			int				iGfxMSAA;           // 0: Kapali, 1: 2x, 2: 4x
			int				iGfxWeather;        // 0: Acik, 1: Yagmur
			bool			bGfxHeightFog;      // 0/1 (Yukseklik Sisi)
			bool			bGfxFXAA;           // 0/1 (Anlik FXAA)
			bool			bGfxSSAO;           // 0/1 (Faz 4B)
			bool			bGfxPointLights;    // 0/1 (Faz 4B)
			int				iFPSLimit;          // 0: Sinirsiz, 60, 144, 240
#endif
		} TConfig;

	public:
		CPythonSystem();
		virtual ~CPythonSystem();

		void Clear();
		void SetInterfaceHandler(PyObject * poHandler);
		void DestroyInterfaceHandler();

		// Config
		void							SetDefaultConfig();
		bool							LoadConfig();
		bool							SaveConfig();
		void							ApplyConfig();
		void							SetConfig(TConfig * set_config);
		TConfig *						GetConfig();
		void							ChangeSystem();

		// Interface
		bool							LoadInterfaceStatus();
		void							SaveInterfaceStatus();
		bool							isInterfaceConfig();
		const TWindowStatus &			GetWindowStatusReference(int iIndex);

		DWORD							GetWidth();
		DWORD							GetHeight();
		DWORD							GetBPP();
		DWORD							GetFrequency();
		bool							IsSoftwareCursor();
		bool							IsWindowed();
		bool							IsViewChat();
		bool							IsAlwaysShowName();
		bool							IsShowDamage();
		bool							IsShowSalesText();
		bool							IsUseDefaultIME();
		bool							IsNoSoundCard();
		bool							IsAutoTiling();
		bool							IsSoftwareTiling();
		void							SetSoftwareTiling(bool isEnable);
		void							SetViewChatFlag(int iFlag);
		void							SetAlwaysShowNameFlag(int iFlag);
		void							SetShowDamageFlag(int iFlag);
		void							SetShowSalesTextFlag(int iFlag);
#if defined(WJ_SHOW_MOB_INFO) && defined(ENABLE_SHOW_MOBAIFLAG)
		bool							IsShowMobAIFlag();
		void							SetShowMobAIFlagFlag(int iFlag);
#endif
#if defined(WJ_SHOW_MOB_INFO) && defined(ENABLE_SHOW_MOBLEVEL)
		bool							IsShowMobLevel();
		void							SetShowMobLevelFlag(int iFlag);
#endif
#if defined(__BL_HIDE_EFFECT__)
		bool							GetBLEffectOption(std::uint8_t idx);
		void							SetBLEffectOption(std::uint8_t idx, bool ret);
#endif
#ifdef ENABLE_IKASHOP_RENEWAL
#ifdef EXTEND_IKASHOP_PRO
		void							SetShopRangeView(float distance) { m_Config.shopRangeView = MINMAX(600.0f, distance, 5000.f); }
		float							GetShopRangeView() const { return m_Config.shopRangeView; }
#endif
#endif
#ifdef ENABLE_FOV_OPTION
		float							GetFOV();
		void							SetFOV(float fFOV);
		bool							IsExtendedFOV();
		void							SetExtendedFOV(int iFlag);
#endif
#ifdef ENABLE_NEXTGEN_GRAPHICS
		enum EGfxProfile
		{
			GFX_PROFILE_CLASSIC = 0,
			GFX_PROFILE_NEXTGEN = 1,
			GFX_PROFILE_CUSTOM  = 2,
		};

		void							ApplyGraphicsProfile(int iProfile);
		int								GetGfxProfile() const { return m_Config.iGfxProfile; }
		void							SetGfxProfile(int v) { ApplyGraphicsProfile(v); }

		int								GetGfxSky() const { return m_Config.iGfxSky; }
		void							SetGfxSky(int v);
		bool							IsGfxSkyFog() const { return m_Config.bGfxSkyFog; }
		void							SetGfxSkyFog(int v);
		int								GetGfxViewDistance() const { return m_Config.iGfxViewDistance; }
		void							SetGfxViewDistance(int v);
		int								GetGfxGodrays() const { return m_Config.iGfxGodrays; }
		void							SetGfxGodrays(int v);
		int								GetGfxBloom() const { return m_Config.iGfxBloom; }
		void							SetGfxBloom(int v);
		int								GetGfxColorGrading() const { return m_Config.iGfxColorGrading; }
		void							SetGfxColorGrading(int v);
		int								GetGfxShadowQuality() const { return m_Config.iGfxShadowQuality; }
		void							SetGfxShadowQuality(int v);
		bool							IsGfxRimLight() const { return m_Config.bGfxRimLight; }
		void							SetGfxRimLight(int v);
		int								GetGfxDoF() const { return m_Config.iGfxDoF; }
		void							SetGfxDoF(int v);
		int								GetGfxAniso() const { return m_Config.iGfxAniso; }
		void							SetGfxAniso(int v);
		int								GetGfxSharpen() const { return m_Config.iGfxSharpen; }
		void							SetGfxSharpen(int v);
		int								GetGfxWater() const { return m_Config.iGfxWater; }
		void							SetGfxWater(int v);
		bool							IsGfxWind() const { return m_Config.bGfxWind; }
		void							SetGfxWind(int v);
		int								GetGfxMSAA() const { return m_Config.iGfxMSAA; }
		void							SetGfxMSAA(int v);
		int								GetGfxWeather() const { return m_Config.iGfxWeather; }
		void							SetGfxWeather(int v);
		bool							IsGfxHeightFog() const { return m_Config.bGfxHeightFog; }
		void							SetGfxHeightFog(int v);
		bool							IsGfxFXAA() const { return m_Config.bGfxFXAA; }
		void							SetGfxFXAA(int v);
		bool							IsGfxSSAO() const { return m_Config.bGfxSSAO; }
		void							SetGfxSSAO(int v);
		bool							IsGfxPointLights() const { return m_Config.bGfxPointLights; }
		void							SetGfxPointLights(int v);
#endif
		int								GetFPSLimit() const { return m_Config.iFPSLimit; }
		void							SetFPSLimit(int iLimit);

		// Window
		void							SaveWindowStatus(int iIndex, int iVisible, int iMinimized, int ix, int iy, int iHeight);

		// SaveID
		int								IsSaveID();
		const char *					GetSaveID();
		void							SetSaveID(int iValue, const char * c_szSaveID);

		/// Display
		void							GetDisplaySettings();

		int								GetResolutionCount();
		int								GetFrequencyCount(int index);
		bool							GetResolution(int index, OUT DWORD *width, OUT DWORD *height, OUT DWORD *bpp);
		bool							GetFrequency(int index, int freq_index, OUT DWORD *frequncy);
		int								GetResolutionIndex(DWORD width, DWORD height, DWORD bpp);
		int								GetFrequencyIndex(int res_index, DWORD frequency);
		bool							isViewCulling();

		// Sound
		float							GetMusicVolume();
		float							GetSoundVolume();
		void							SetMusicVolume(float fVolume);
		void							SetSoundVolume(float fVolume);

		int								GetDistance();
		int								GetShadowLevel();
		void							SetShadowLevel(unsigned int level);

		// MR-14: Fog update by Alaric
		int								GetFogLevel();
		void							SetFogLevel(unsigned int level);
		// MR-14: -- END OF -- Fog update by Alaric

	protected:
		TResolution						m_ResolutionList[RESOLUTION_MAX_NUM];
		int								m_ResolutionCount;

		TConfig							m_Config;
		TConfig							m_OldConfig;

		bool							m_isInterfaceConfig;
		PyObject *						m_poInterfaceHandler;
		TWindowStatus					m_WindowStatus[WINDOW_MAX_NUM];
};