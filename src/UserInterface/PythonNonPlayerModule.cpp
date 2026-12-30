#include "StdAfx.h"
#include "PythonNonPlayer.h"

#include "InstanceBase.h"
#include "PythonCharacterManager.h"
#ifdef ENABLE_SEND_TARGET_INFO
#include "../GameLib/ItemManager.h"
#endif

PyObject * nonplayerGetEventType(PyObject * poSelf, PyObject * poArgs)
{
	int iVirtualNumber;
	if (!PyTuple_GetInteger(poArgs, 0, &iVirtualNumber))
		return Py_BuildException();

	BYTE iType = CPythonNonPlayer::Instance().GetEventType(iVirtualNumber);

	return Py_BuildValue("i", iType);
}

PyObject * nonplayerGetEventTypeByVID(PyObject * poSelf, PyObject * poArgs)
{
	int iVirtualID;
	if (!PyTuple_GetInteger(poArgs, 0, &iVirtualID))
		return Py_BuildException();

	BYTE iType = CPythonNonPlayer::Instance().GetEventTypeByVID(iVirtualID);

	return Py_BuildValue("i", iType);
}

PyObject * nonplayerGetLevelByVID(PyObject * poSelf, PyObject * poArgs)
{
	int iVirtualID;
	if (!PyTuple_GetInteger(poArgs, 0, &iVirtualID))
		return Py_BuildException();

	CInstanceBase * pInstance = CPythonCharacterManager::Instance().GetInstancePtr(iVirtualID);

	if (!pInstance)
		return Py_BuildValue("i", -1);

	const CPythonNonPlayer::TMobTable * pMobTable = CPythonNonPlayer::Instance().GetTable(pInstance->GetVirtualNumber());

	if (!pMobTable)
		return Py_BuildValue("i", -1);

	float fAverageLevel = pMobTable->bLevel;//(float(pMobTable->abLevelRange[0]) + float(pMobTable->abLevelRange[1])) / 2.0f;
	fAverageLevel = floor(fAverageLevel + 0.5f);
	return Py_BuildValue("i", int(fAverageLevel));
}

PyObject * nonplayerGetGradeByVID(PyObject * poSelf, PyObject * poArgs)
{
	int iVirtualID;
	if (!PyTuple_GetInteger(poArgs, 0, &iVirtualID))
		return Py_BuildException();

	CInstanceBase * pInstance = CPythonCharacterManager::Instance().GetInstancePtr(iVirtualID);

	if (!pInstance)
		return Py_BuildValue("i", -1);

	const CPythonNonPlayer::TMobTable * pMobTable = CPythonNonPlayer::Instance().GetTable(pInstance->GetVirtualNumber());

	if (!pMobTable)
		return Py_BuildValue("i", -1);

	return Py_BuildValue("i", pMobTable->bRank);
}


PyObject * nonplayerGetMonsterName(PyObject * poSelf, PyObject * poArgs)
{
	int iVNum;
	if (!PyTuple_GetInteger(poArgs, 0, &iVNum))
		return Py_BuildException();

	CPythonNonPlayer& rkNonPlayer=CPythonNonPlayer::Instance();
	return Py_BuildValue("s", rkNonPlayer.GetMonsterName(iVNum));
}

PyObject * nonplayerLoadNonPlayerData(PyObject * poSelf, PyObject * poArgs)
{
	char * szFileName;
	if(!PyTuple_GetString(poArgs, 0, &szFileName))
		return Py_BuildException();

	CPythonNonPlayer::Instance().LoadNonPlayerData(szFileName);
	return Py_BuildNone();
}

#ifdef ENABLE_SEND_TARGET_INFO
namespace
{
	class CDropGrid
	{
	public:
		CDropGrid(int w, int h) : m_w(w), m_h(h), m_cells(w * h, 0) {}
		void Clear() { std::fill(m_cells.begin(), m_cells.end(), 0); }
		int FindBlank(int h) const
		{
			if (h <= 0 || h > m_h) return -1;
			for (int y = 0; y <= m_h - h; ++y)
			{
				for (int x = 0; x < m_w; ++x)
				{
					bool ok = true;
					for (int k = 0; k < h; ++k)
					{
						if (m_cells[(y + k) * m_w + x]) { ok = false; break; }
					}
					if (ok) return y * m_w + x;
				}
			}
			return -1;
		}
		void Put(int pos, int h)
		{
			const int x = pos % m_w;
			const int y = pos / m_w;
			for (int k = 0; k < h && (y + k) < m_h; ++k)
				m_cells[(y + k) * m_w + x] = 1;
		}
	private:
		int m_w, m_h;
		std::vector<uint8_t> m_cells;
	};
}

PyObject* nonplayerGetRaceByVID(PyObject* poSelf, PyObject* poArgs)
{
	int iVID;
	if (!PyTuple_GetInteger(poArgs, 0, &iVID))
		return Py_BuildException();

	CInstanceBase* pInstance = CPythonCharacterManager::Instance().GetInstancePtr(iVID);
	if (!pInstance)
		return Py_BuildValue("i", -1);

	const CPythonNonPlayer::TMobTable* pMobData = CPythonNonPlayer::Instance().GetTable(pInstance->GetVirtualNumber());
	if (!pMobData)
		return Py_BuildValue("i", -1);

	return Py_BuildValue("i", pMobData->dwVnum);
}

PyObject* nonplayerSelectMob(PyObject* poSelf, PyObject* poArgs)
{
	int iVnum;
	if (!PyTuple_GetInteger(poArgs, 0, &iVnum))
		return Py_BadArgument();

	if (!CPythonNonPlayer::Instance().SelectMobData(iVnum))
		TraceError("Cannot select mob data by race %d", iVnum);

	return Py_BuildNone();
}

PyObject* nonplayerIsEnemy(PyObject* poSelf, PyObject* poArgs)
{
	const CPythonNonPlayer::TMobTable* pMobData = CPythonNonPlayer::Instance().GetSelectedMobDataPointer();
	if (!pMobData)
		return Py_BuildException("Cannot select mob data.");
	return Py_BuildValue("b", pMobData->bType == CActorInstance::TYPE_ENEMY);
}

PyObject* nonplayerIsStone(PyObject* poSelf, PyObject* poArgs)
{
	const CPythonNonPlayer::TMobTable* pMobData = CPythonNonPlayer::Instance().GetSelectedMobDataPointer();
	if (!pMobData)
		return Py_BuildException("Cannot select mob data.");
	return Py_BuildValue("b", pMobData->bType == CActorInstance::TYPE_STONE);
}

PyObject* nonplayerGetLevel(PyObject* poSelf, PyObject* poArgs)
{
	const CPythonNonPlayer::TMobTable* pMobData = CPythonNonPlayer::Instance().GetSelectedMobDataPointer();
	if (!pMobData)
		return Py_BuildException("Cannot select mob data.");
	return Py_BuildValue("i", pMobData->bLevel);
}

PyObject* nonplayerGetExp(PyObject* poSelf, PyObject* poArgs)
{
	const CPythonNonPlayer::TMobTable* pMobData = CPythonNonPlayer::Instance().GetSelectedMobDataPointer();
	if (!pMobData)
		return Py_BuildException("Cannot select mob data.");
	return Py_BuildValue("i", pMobData->dwExp);
}

PyObject* nonplayerGetMaxHP(PyObject* poSelf, PyObject* poArgs)
{
	const CPythonNonPlayer::TMobTable* pMobData = CPythonNonPlayer::Instance().GetSelectedMobDataPointer();
	if (!pMobData)
		return Py_BuildException("Cannot select mob data.");
	return Py_BuildValue("i", pMobData->dwMaxHP);
}

PyObject* nonplayerGetRegenCycle(PyObject* poSelf, PyObject* poArgs)
{
	const CPythonNonPlayer::TMobTable* pMobData = CPythonNonPlayer::Instance().GetSelectedMobDataPointer();
	if (!pMobData)
		return Py_BuildException("Cannot select mob data.");
	return Py_BuildValue("i", pMobData->bRegenCycle);
}

PyObject* nonplayerGetRegenPercent(PyObject* poSelf, PyObject* poArgs)
{
	const CPythonNonPlayer::TMobTable* pMobData = CPythonNonPlayer::Instance().GetSelectedMobDataPointer();
	if (!pMobData)
		return Py_BuildException("Cannot select mob data.");
	return Py_BuildValue("i", pMobData->bRegenPercent);
}

PyObject* nonplayerGetMinGold(PyObject* poSelf, PyObject* poArgs)
{
	const CPythonNonPlayer::TMobTable* pMobData = CPythonNonPlayer::Instance().GetSelectedMobDataPointer();
	if (!pMobData)
		return Py_BuildException("Cannot select mob data.");
	return Py_BuildValue("i", pMobData->dwGoldMin);
}

PyObject* nonplayerGetMaxGold(PyObject* poSelf, PyObject* poArgs)
{
	const CPythonNonPlayer::TMobTable* pMobData = CPythonNonPlayer::Instance().GetSelectedMobDataPointer();
	if (!pMobData)
		return Py_BuildException("Cannot select mob data.");
	return Py_BuildValue("i", pMobData->dwGoldMax);
}

PyObject* nonplayerGetAIFlag(PyObject* poSelf, PyObject* poArgs)
{
	const CPythonNonPlayer::TMobTable* pMobData = CPythonNonPlayer::Instance().GetSelectedMobDataPointer();
	if (!pMobData)
		return Py_BuildException("Cannot select mob data.");
	return Py_BuildValue("i", pMobData->dwAIFlag);
}

PyObject* nonplayerGetRaceFlag(PyObject* poSelf, PyObject* poArgs)
{
	const CPythonNonPlayer::TMobTable* pMobData = CPythonNonPlayer::Instance().GetSelectedMobDataPointer();
	if (!pMobData)
		return Py_BuildException("Cannot select mob data.");
	return Py_BuildValue("i", pMobData->dwRaceFlag);
}

PyObject* nonplayerGetImmuneFlag(PyObject* poSelf, PyObject* poArgs)
{
	const CPythonNonPlayer::TMobTable* pMobData = CPythonNonPlayer::Instance().GetSelectedMobDataPointer();
	if (!pMobData)
		return Py_BuildException("Cannot select mob data.");
	return Py_BuildValue("i", pMobData->dwImmuneFlag);
}

PyObject* nonplayerGetEnchant(PyObject* poSelf, PyObject* poArgs)
{
	BYTE bEnchantNum;
	if (!PyTuple_GetByte(poArgs, 0, &bEnchantNum))
		return Py_BuildException();
	const CPythonNonPlayer::TMobTable* pMobData = CPythonNonPlayer::Instance().GetSelectedMobDataPointer();
	if (!pMobData)
		return Py_BuildException("Cannot select mob data.");
	if (bEnchantNum >= CPythonNonPlayer::MOB_ENCHANTS_MAX_NUM)
		return Py_BuildValue("i", 0);
	return Py_BuildValue("i", pMobData->cEnchants[bEnchantNum]);
}

PyObject* nonplayerGetResist(PyObject* poSelf, PyObject* poArgs)
{
	BYTE bResistNum;
	if (!PyTuple_GetByte(poArgs, 0, &bResistNum))
		return Py_BuildException();
	const CPythonNonPlayer::TMobTable* pMobData = CPythonNonPlayer::Instance().GetSelectedMobDataPointer();
	if (!pMobData)
		return Py_BuildException("Cannot select mob data.");
	if (bResistNum >= CPythonNonPlayer::MOB_RESISTS_MAX_NUM)
		return Py_BuildValue("i", 0);
	return Py_BuildValue("i", pMobData->cResists[bResistNum]);
}

PyObject* nonplayerGetDamage(PyObject* poSelf, PyObject* poArgs)
{
	const CPythonNonPlayer::TMobTable* pMobData = CPythonNonPlayer::Instance().GetSelectedMobDataPointer();
	if (!pMobData)
		return Py_BuildException("Cannot select mob data.");
	return Py_BuildValue("ii", pMobData->dwDamageRange[0], pMobData->dwDamageRange[1]);
}

PyObject* nonplayerGetDamMultiply(PyObject* poSelf, PyObject* poArgs)
{
	const CPythonNonPlayer::TMobTable* pMobData = CPythonNonPlayer::Instance().GetSelectedMobDataPointer();
	if (!pMobData)
		return Py_BuildException("Cannot select mob data.");
	return Py_BuildValue("f", pMobData->fDamMultiply);
}

PyObject* nonplayerGetST(PyObject* poSelf, PyObject* poArgs)
{
	const CPythonNonPlayer::TMobTable* pMobData = CPythonNonPlayer::Instance().GetSelectedMobDataPointer();
	if (!pMobData)
		return Py_BuildException("Cannot select mob data.");
	return Py_BuildValue("i", pMobData->bStr);
}

PyObject* nonplayerGetDX(PyObject* poSelf, PyObject* poArgs)
{
	const CPythonNonPlayer::TMobTable* pMobData = CPythonNonPlayer::Instance().GetSelectedMobDataPointer();
	if (!pMobData)
		return Py_BuildException("Cannot select mob data.");
	return Py_BuildValue("i", pMobData->bDex);
}

PyObject* nonplayerGetHT(PyObject* poSelf, PyObject* poArgs)
{
	const CPythonNonPlayer::TMobTable* pMobData = CPythonNonPlayer::Instance().GetSelectedMobDataPointer();
	if (!pMobData)
		return Py_BuildException("Cannot select mob data.");
	return Py_BuildValue("i", pMobData->bCon);
}

PyObject* nonplayerGetIQ(PyObject* poSelf, PyObject* poArgs)
{
	const CPythonNonPlayer::TMobTable* pMobData = CPythonNonPlayer::Instance().GetSelectedMobDataPointer();
	if (!pMobData)
		return Py_BuildException("Cannot select mob data.");
	return Py_BuildValue("i", pMobData->bInt);
}

static int __CreateDropPage(CPythonNonPlayer::TMobDropItemVec* pVec, PyObject* poList)
{
	int iPageCount = 0;
	CDropGrid grid(CPythonNonPlayer::MAX_MOB_ITEM_DROP_GRID_SLOT_X, CPythonNonPlayer::MAX_MOB_ITEM_DROP_GRID_SLOT_Y);

	if (pVec && !pVec->empty())
	{
		for (const auto& rItem : *pVec)
		{
			CItemData* pItemData = nullptr;
			if (!CItemManager::Instance().GetItemDataPointer(rItem.dwVnum, &pItemData))
				continue;

			const int iItemSize = static_cast<int>(pItemData->GetSize());
			if (iItemSize <= 0 || iItemSize > CPythonNonPlayer::MAX_MOB_ITEM_DROP_GRID_SLOT_Y)
				continue;

			int iPos = grid.FindBlank(iItemSize);
			if (iPos < 0)
			{
				grid.Clear();
				++iPageCount;
				iPos = grid.FindBlank(iItemSize);
			}

			if (iPos >= 0)
			{
				grid.Put(iPos, iItemSize);
				PyObject* pItemTuple = Py_BuildValue("iiii", iPageCount, iPos, rItem.dwVnum, rItem.wCount);
				if (pItemTuple)
				{
					PyList_Append(poList, pItemTuple);
					Py_DECREF(pItemTuple);
				}
			}
		}
	}

	return iPageCount;
}

PyObject* nonplayerHasMonsterItemDrop(PyObject* poSelf, PyObject* poArgs)
{
	int iRaceVnum;
	if (!PyTuple_GetInteger(poArgs, 0, &iRaceVnum))
		return Py_BadArgument();

	auto* pVec = CPythonNonPlayer::Instance().GetItemDropVec(static_cast<DWORD>(iRaceVnum));
	return Py_BuildValue("b", (pVec && !pVec->empty()));
}

PyObject* nonplayerGetMonsterItemDrop(PyObject* poSelf, PyObject* poArgs)
{
	int iRaceVnum;
	if (!PyTuple_GetInteger(poArgs, 0, &iRaceVnum))
		return Py_BadArgument();

	PyObject* poList = PyList_New(0);
	if (!poList)
		return Py_BuildException();

	auto* pVec = CPythonNonPlayer::Instance().GetItemDropVec(static_cast<DWORD>(iRaceVnum));
	const int iPageCount = __CreateDropPage(pVec, poList);

	PyObject* pResult = Py_BuildValue("iO", iPageCount, poList);
	Py_DECREF(poList);
	return pResult ? pResult : Py_BuildException();
}

PyObject* nonplayerGetDropMetinStone(PyObject* poSelf, PyObject* poArgs)
{
	return Py_BuildValue("b", CPythonNonPlayer::Instance().GetDropMetinStone());
}
#endif

#if defined(WJ_SHOW_MOB_INFO_EX) || defined(ENABLE_ELEMENTAL_TARGET)
PyObject * nonplayerGetVnumByVID(PyObject * poSelf, PyObject * poArgs)
{
	int iVirtualID;
	if (!PyTuple_GetInteger(poArgs, 0, &iVirtualID))
		return Py_BuildException();

	CInstanceBase * pInstance = CPythonCharacterManager::Instance().GetInstancePtr(iVirtualID);
	if (!pInstance)
		return Py_BuildValue("i", -1);

	return Py_BuildValue("i", pInstance->GetVirtualNumber());
}

PyObject* nonplayerGetMonsterRaceFlag(PyObject* poSelf, PyObject* poArgs)
{
	int iVNum;
	if (!PyTuple_GetInteger(poArgs, 0, &iVNum))
		return Py_BuildException();

	CPythonNonPlayer& rkNonPlayer = CPythonNonPlayer::Instance();
	const CPythonNonPlayer::TMobTable* pkTab = rkNonPlayer.GetTable(iVNum);
	if (!pkTab)
		return Py_BuildValue("i", 0);

	return Py_BuildValue("i", pkTab->dwRaceFlag);
}
#endif

void initNonPlayer()
{
	static PyMethodDef s_methods[] =
	{
		{ "GetEventType",				nonplayerGetEventType,				METH_VARARGS },
		{ "GetEventTypeByVID",			nonplayerGetEventTypeByVID,			METH_VARARGS },
		{ "GetLevelByVID",				nonplayerGetLevelByVID,				METH_VARARGS },
		{ "GetGradeByVID",				nonplayerGetGradeByVID,				METH_VARARGS },
		{ "GetMonsterName",				nonplayerGetMonsterName,			METH_VARARGS },
#ifdef ENABLE_SEND_TARGET_INFO
		{ "GetRaceByVID",				nonplayerGetRaceByVID,				METH_VARARGS },
		{ "SelectMob",					nonplayerSelectMob,					METH_VARARGS },
		{ "IsEnemy",					nonplayerIsEnemy,					METH_VARARGS },
		{ "IsStone",					nonplayerIsStone,					METH_VARARGS },
		{ "GetLevel",					nonplayerGetLevel,					METH_VARARGS },
		{ "GetAIFlag",					nonplayerGetAIFlag,					METH_VARARGS },
		{ "GetRaceFlag",				nonplayerGetRaceFlag,				METH_VARARGS },
		{ "GetImmuneFlag",				nonplayerGetImmuneFlag,				METH_VARARGS },
		{ "GetEnchant",					nonplayerGetEnchant,				METH_VARARGS },
		{ "GetResist",					nonplayerGetResist,					METH_VARARGS },
		{ "GetDamage",					nonplayerGetDamage,					METH_VARARGS },
		{ "GetDamMultiply",				nonplayerGetDamMultiply,			METH_VARARGS },
		{ "GetST",						nonplayerGetST,						METH_VARARGS },
		{ "GetDX",						nonplayerGetDX,						METH_VARARGS },
		{ "GetHT",						nonplayerGetHT,						METH_VARARGS },
		{ "GetIQ",						nonplayerGetIQ,						METH_VARARGS },
		{ "GetMaxHP",					nonplayerGetMaxHP,					METH_VARARGS },
		{ "GetRegenCycle",				nonplayerGetRegenCycle,				METH_VARARGS },
		{ "GetRegenPercent",			nonplayerGetRegenPercent,			METH_VARARGS },
		{ "GetMinGold",					nonplayerGetMinGold,				METH_VARARGS },
		{ "GetMaxGold",					nonplayerGetMaxGold,				METH_VARARGS },
		{ "GetExp",						nonplayerGetExp,					METH_VARARGS },
		{ "HasMonsterItemDrop",			nonplayerHasMonsterItemDrop,		METH_VARARGS },
		{ "GetMonsterItemDrop",			nonplayerGetMonsterItemDrop,		METH_VARARGS },
		{ "GetDropMetinStone",			nonplayerGetDropMetinStone,			METH_VARARGS },
#endif

#if defined(WJ_SHOW_MOB_INFO_EX) || defined(ENABLE_ELEMENTAL_TARGET)
		{ "GetVnumByVID",				nonplayerGetVnumByVID,				METH_VARARGS },
		{ "GetMonsterRaceFlag",			nonplayerGetMonsterRaceFlag,		METH_VARARGS },
#endif
		{ "LoadNonPlayerData",			nonplayerLoadNonPlayerData,			METH_VARARGS },

		{ NULL,							NULL,								NULL		 },
	};

	PyObject * poModule = Py_InitModule("nonplayer", s_methods);

	PyModule_AddIntConstant(poModule, "ON_CLICK_EVENT_NONE",		CPythonNonPlayer::ON_CLICK_EVENT_NONE);
	PyModule_AddIntConstant(poModule, "ON_CLICK_EVENT_BATTLE",		CPythonNonPlayer::ON_CLICK_EVENT_BATTLE);
	PyModule_AddIntConstant(poModule, "ON_CLICK_EVENT_SHOP",		CPythonNonPlayer::ON_CLICK_EVENT_SHOP);
	PyModule_AddIntConstant(poModule, "ON_CLICK_EVENT_TALK",		CPythonNonPlayer::ON_CLICK_EVENT_TALK);
	PyModule_AddIntConstant(poModule, "ON_CLICK_EVENT_VEHICLE",		CPythonNonPlayer::ON_CLICK_EVENT_VEHICLE);

	PyModule_AddIntConstant(poModule, "PAWN", 0);
	PyModule_AddIntConstant(poModule, "S_PAWN", 1);
	PyModule_AddIntConstant(poModule, "KNIGHT", 2);
	PyModule_AddIntConstant(poModule, "S_KNIGHT", 3);
	PyModule_AddIntConstant(poModule, "BOSS", 4);
	PyModule_AddIntConstant(poModule, "KING", 5);
#ifdef WJ_SHOW_MOB_INFO_EX
	PyModule_AddIntConstant(poModule, "IMMUNE_STUN", CPythonNonPlayer::IMMUNE_STUN);
	PyModule_AddIntConstant(poModule, "IMMUNE_SLOW", CPythonNonPlayer::IMMUNE_SLOW);
	PyModule_AddIntConstant(poModule, "IMMUNE_FALL", CPythonNonPlayer::IMMUNE_FALL);
	PyModule_AddIntConstant(poModule, "IMMUNE_CURSE", CPythonNonPlayer::IMMUNE_CURSE);
	PyModule_AddIntConstant(poModule, "IMMUNE_POISON", CPythonNonPlayer::IMMUNE_POISON);
	PyModule_AddIntConstant(poModule, "IMMUNE_TERROR", CPythonNonPlayer::IMMUNE_TERROR);
	PyModule_AddIntConstant(poModule, "IMMUNE_REFLECT", CPythonNonPlayer::IMMUNE_REFLECT);

	PyModule_AddIntConstant(poModule, "RACE_FLAG_ANIMAL", CPythonNonPlayer::RACE_FLAG_ANIMAL);
	PyModule_AddIntConstant(poModule, "RACE_FLAG_UNDEAD", CPythonNonPlayer::RACE_FLAG_UNDEAD);
	PyModule_AddIntConstant(poModule, "RACE_FLAG_DEVIL", CPythonNonPlayer::RACE_FLAG_DEVIL);
	PyModule_AddIntConstant(poModule, "RACE_FLAG_HUMAN", CPythonNonPlayer::RACE_FLAG_HUMAN);
	PyModule_AddIntConstant(poModule, "RACE_FLAG_ORC", CPythonNonPlayer::RACE_FLAG_ORC);
	PyModule_AddIntConstant(poModule, "RACE_FLAG_MILGYO", CPythonNonPlayer::RACE_FLAG_MILGYO);
	PyModule_AddIntConstant(poModule, "RACE_FLAG_INSECT", CPythonNonPlayer::RACE_FLAG_INSECT);
	PyModule_AddIntConstant(poModule, "RACE_FLAG_FIRE", CPythonNonPlayer::RACE_FLAG_FIRE);
	PyModule_AddIntConstant(poModule, "RACE_FLAG_ICE", CPythonNonPlayer::RACE_FLAG_ICE);
	PyModule_AddIntConstant(poModule, "RACE_FLAG_DESERT", CPythonNonPlayer::RACE_FLAG_DESERT);
	PyModule_AddIntConstant(poModule, "RACE_FLAG_TREE", CPythonNonPlayer::RACE_FLAG_TREE);
	PyModule_AddIntConstant(poModule, "RACE_FLAG_ATT_ELEC", CPythonNonPlayer::RACE_FLAG_ATT_ELEC);
	PyModule_AddIntConstant(poModule, "RACE_FLAG_ATT_FIRE", CPythonNonPlayer::RACE_FLAG_ATT_FIRE);
	PyModule_AddIntConstant(poModule, "RACE_FLAG_ATT_ICE", CPythonNonPlayer::RACE_FLAG_ATT_ICE);
	PyModule_AddIntConstant(poModule, "RACE_FLAG_ATT_WIND", CPythonNonPlayer::RACE_FLAG_ATT_WIND);
	PyModule_AddIntConstant(poModule, "RACE_FLAG_ATT_EARTH", CPythonNonPlayer::RACE_FLAG_ATT_EARTH);
	PyModule_AddIntConstant(poModule, "RACE_FLAG_ATT_DARK", CPythonNonPlayer::RACE_FLAG_ATT_DARK);
#endif
#ifdef ENABLE_SEND_TARGET_INFO
	PyModule_AddIntConstant(poModule, "MAX_MOB_ITEM_DROP_GRID_SLOT_X", CPythonNonPlayer::MAX_MOB_ITEM_DROP_GRID_SLOT_X);
	PyModule_AddIntConstant(poModule, "MAX_MOB_ITEM_DROP_GRID_SLOT_Y", CPythonNonPlayer::MAX_MOB_ITEM_DROP_GRID_SLOT_Y);
	PyModule_AddIntConstant(poModule, "MAX_MOB_ITEM_DROP_GRID_SIZE", CPythonNonPlayer::MAX_MOB_ITEM_DROP_GRID_SIZE);
#endif
}