#include "StdAfx.h"
#include "Timer.h"

static LARGE_INTEGER gs_liTickCountPerSec;
static LARGE_INTEGER gs_liBaseCounter;
static bool gs_bUseQPC = false;
static bool gs_bTimerPeriodSet = false;
static DWORD gs_dwBaseTime=0;
static DWORD gs_dwServerTime=0;
static DWORD gs_dwClientTime=0;
static DWORD gs_dwFrameTime=0;

#pragma comment(lib, "winmm.lib")

BOOL ELTimer_Init()
{
	if (!gs_bTimerPeriodSet)
	{
		timeBeginPeriod(1);
		gs_bTimerPeriodSet = true;
	}

	gs_liTickCountPerSec.QuadPart = 0;
	if (QueryPerformanceFrequency(&gs_liTickCountPerSec) && gs_liTickCountPerSec.QuadPart > 0)
	{
		QueryPerformanceCounter(&gs_liBaseCounter);
		gs_bUseQPC = true;
	}
	else
	{
		gs_bUseQPC = false;
		gs_dwBaseTime = timeGetTime();
	}
	return 1;
}

VOID ELTimer_Shutdown()
{
	if (gs_bTimerPeriodSet)
	{
		timeEndPeriod(1);
		gs_bTimerPeriodSet = false;
	}
}

static double ELTimer_GetSecondsDouble()
{
	if (gs_bUseQPC)
	{
		LARGE_INTEGER liNow;
		QueryPerformanceCounter(&liNow);
		return static_cast<double>(liNow.QuadPart - gs_liBaseCounter.QuadPart) / static_cast<double>(gs_liTickCountPerSec.QuadPart);
	}
	return static_cast<double>(timeGetTime() - gs_dwBaseTime) / 1000.0;
}

DWORD ELTimer_GetMSec()
{
	if (gs_bUseQPC)
		return static_cast<DWORD>(ELTimer_GetSecondsDouble() * 1000.0);
	return timeGetTime() - gs_dwBaseTime;
}

VOID	ELTimer_SetServerMSec(DWORD dwServerTime)
{
	NANOBEGIN
	if (0 != dwServerTime) // nanomite를 위한 더미 if
	{
		gs_dwServerTime = dwServerTime;
		gs_dwClientTime = CTimer::instance().GetCurrentMillisecond();
	}
	NANOEND
}

DWORD	ELTimer_GetServerMSec()
{
	return CTimer::instance().GetCurrentMillisecond() - gs_dwClientTime + gs_dwServerTime;
	//return ELTimer_GetMSec() - gs_dwClientTime + gs_dwServerTime;
}

DWORD	ELTimer_GetFrameMSec()
{
	return gs_dwFrameTime;
}

DWORD	ELTimer_GetServerFrameMSec()
{
	return ELTimer_GetFrameMSec() - gs_dwClientTime + gs_dwServerTime;
}

VOID	ELTimer_SetFrameMSec()
{
	gs_dwFrameTime = ELTimer_GetMSec();
}

CTimer::CTimer()
{
	ELTimer_Init();

	NANOBEGIN
	if (this) // nanomite를 위한 더미 if
	{
		m_dwCurrentTime = 0;
		m_bUseRealTime = true;
		m_index = 0;
	
		m_dwElapsedTime = 0;
		m_dCurrentTime = 0.0;
		m_dElapsedTime = 0.0;
		m_liLastCounter.QuadPart = 0;

		m_fCurrentTime = 0.0f;
	}
	NANOEND
}

CTimer::~CTimer()
{
	ELTimer_Shutdown();
}

void CTimer::SetBaseTime()
{
	m_dwCurrentTime = 0;
	m_dCurrentTime = 0.0;
	m_liLastCounter.QuadPart = 0;
}

void CTimer::Advance()
{
	if (!m_bUseRealTime)
	{
		++m_index;

		if (m_index == 1)
			m_index = -1;

		m_dwCurrentTime += 16 + (m_index & 1);
		m_fCurrentTime = m_dwCurrentTime / 1000.0f;
		m_dCurrentTime = static_cast<double>(m_dwCurrentTime) / 1000.0;
		m_dElapsedTime = static_cast<double>(16 + (m_index & 1)) / 1000.0;
	}
	else
	{
		double dNow = ELTimer_GetSecondsDouble();
		if (gs_bUseQPC)
		{
			LARGE_INTEGER liNow;
			QueryPerformanceCounter(&liNow);
			if (m_liLastCounter.QuadPart == 0)
			{
				m_liLastCounter = liNow;
				m_dElapsedTime = 0.0;
			}
			else
			{
				m_dElapsedTime = static_cast<double>(liNow.QuadPart - m_liLastCounter.QuadPart) / static_cast<double>(gs_liTickCountPerSec.QuadPart);
				m_liLastCounter = liNow;
			}
		}
		else
		{
			if (m_dCurrentTime == 0.0)
				m_dElapsedTime = 0.0;
			else
				m_dElapsedTime = dNow - m_dCurrentTime;
		}

		// Clamp delta time to prevent Alt+Tab / stall teleport spikes (max 100ms)
		if (m_dElapsedTime < 0.0)
			m_dElapsedTime = 0.0;
		else if (m_dElapsedTime > 0.1)
			m_dElapsedTime = 0.1;

		m_dCurrentTime = dNow;
		m_dwElapsedTime = static_cast<DWORD>(m_dElapsedTime * 1000.0);
		m_dwCurrentTime = static_cast<DWORD>(m_dCurrentTime * 1000.0);
	}
}

void CTimer::Adjust(int iTimeGap)
{
	m_dwCurrentTime += iTimeGap;
	m_dCurrentTime += static_cast<double>(iTimeGap) / 1000.0;
}

float CTimer::GetCurrentSecond()
{
	if (m_bUseRealTime)
		return static_cast<float>(ELTimer_GetSecondsDouble());

	return m_fCurrentTime;
}

DWORD CTimer::GetCurrentMillisecond()
{
	if (m_bUseRealTime)
		return static_cast<DWORD>(ELTimer_GetSecondsDouble() * 1000.0);

	return m_dwCurrentTime;
}

float CTimer::GetElapsedSecond()
{
	if (!m_bUseRealTime)
		return GetElapsedMilliecond() / 1000.0f;

	return static_cast<float>(m_dElapsedTime);
}

DWORD CTimer::GetElapsedMilliecond()
{
	if (!m_bUseRealTime)
		return 16 + (m_index & 1);

	return m_dwElapsedTime;
}

void CTimer::UseCustomTime()
{
	m_bUseRealTime = false;
}
