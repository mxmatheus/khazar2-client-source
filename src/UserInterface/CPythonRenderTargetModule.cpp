#include "StdAfx.h"
#include "PythonApplication.h"
#include "PythonItemPreviewManager.h"

#if defined(__BL_RENDER_TARGET__)
PyObject* renderTargetSelectModel(PyObject* poSelf, PyObject* poArgs)
{
	int index = 0;
	int modelIndex = 0;
	if (!PyTuple_GetInteger(poArgs, 0, &index))
		return Py_BadArgument();
	if (!PyTuple_GetInteger(poArgs, 1, &modelIndex))
		return Py_BadArgument();

	CPythonItemPreviewManager::Instance().SelectModel(static_cast<DWORD>(modelIndex));
	return Py_BuildNone();
}

PyObject* renderTargetSetArmor(PyObject* poSelf, PyObject* poArgs)
{
	int index = 0;
	int modelIndex = 0;
	if (!PyTuple_GetInteger(poArgs, 0, &index))
		return Py_BadArgument();
	if (!PyTuple_GetInteger(poArgs, 1, &modelIndex))
		return Py_BadArgument();

	CPythonItemPreviewManager::Instance().SetArmor(static_cast<DWORD>(modelIndex));
	return Py_BuildNone();
}

PyObject* renderTargetSetWeapon(PyObject* poSelf, PyObject* poArgs)
{
	int index = 0;
	int modelIndex = 0;
	if (!PyTuple_GetInteger(poArgs, 0, &index))
		return Py_BadArgument();
	if (!PyTuple_GetInteger(poArgs, 1, &modelIndex))
		return Py_BadArgument();

	CPythonItemPreviewManager::Instance().SetWeapon(static_cast<DWORD>(modelIndex));
	return Py_BuildNone();
}

PyObject* renderTargetSetHair(PyObject* poSelf, PyObject* poArgs)
{
	int index = 0;
	int modelIndex = 0;
	if (!PyTuple_GetInteger(poArgs, 0, &index))
		return Py_BadArgument();
	if (!PyTuple_GetInteger(poArgs, 1, &modelIndex))
		return Py_BadArgument();

	CPythonItemPreviewManager::Instance().ChangeHair(static_cast<DWORD>(modelIndex));
	return Py_BuildNone();
}

PyObject* renderTargetSetAcce(PyObject* poSelf, PyObject* poArgs)
{
	int index = 0;
	int modelIndex = 0;
	if (!PyTuple_GetInteger(poArgs, 0, &index))
		return Py_BadArgument();
	if (!PyTuple_GetInteger(poArgs, 1, &modelIndex))
		return Py_BadArgument();

	CPythonItemPreviewManager::Instance().SetAcce(static_cast<DWORD>(modelIndex));
	return Py_BuildNone();
}

PyObject* renderTargetSetVisibility(PyObject* poSelf, PyObject* poArgs)
{
	int index = 0;
	bool isShow = false;
	if (!PyTuple_GetInteger(poArgs, 0, &index))
		return Py_BadArgument();
	if (!PyTuple_GetBoolean(poArgs, 1, &isShow))
		return Py_BadArgument();

	CPythonItemPreviewManager::Instance().SetVisibility(isShow);
	return Py_BuildNone();
}

PyObject* renderTargetSetBackground(PyObject* poSelf, PyObject* poArgs)
{
	int index = 0;
	char* szPathName = nullptr;
	if (!PyTuple_GetInteger(poArgs, 0, &index))
		return Py_BadArgument();
	if (!PyTuple_GetString(poArgs, 1, &szPathName))
		return Py_BadArgument();

	CPythonItemPreviewManager::Instance().CreateBackground(
		szPathName,
		CPythonApplication::Instance().GetWidth(),
		CPythonApplication::Instance().GetHeight()
	);
	return Py_BuildNone();
}

void initRenderTarget()
{
	static PyMethodDef s_methods[] =
	{
		{ "SelectModel",		renderTargetSelectModel,		METH_VARARGS },
		{ "SetVisibility",		renderTargetSetVisibility,		METH_VARARGS },
		{ "SetBackground",		renderTargetSetBackground,		METH_VARARGS },
		{ "SetArmor",			renderTargetSetArmor,			METH_VARARGS },
		{ "SetWeapon",			renderTargetSetWeapon,			METH_VARARGS },
		{ "SetAcce",			renderTargetSetAcce,			METH_VARARGS },
		{ "SetHair",			renderTargetSetHair,			METH_VARARGS },
		{ nullptr,				nullptr,						0 },
	};

	Py_InitModule("renderTarget", s_methods);
}
#endif
