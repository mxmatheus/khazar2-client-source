#include "StdAfx.h"
#include "PythonNetworkStream.h"
#include "Packet.h"
#include <vector>

// Adapted from Official-Cube-Renewal's PythonCubeRenewal module.
namespace
{
	std::vector<TCubeRenewalRecipe> recipes;

	PyObject* CountDates(PyObject*, PyObject*)
	{
		return PyLong_FromSize_t(recipes.size());
	}

	PyObject* GetDates(PyObject*, PyObject* args)
	{
		Py_ssize_t index;
		if (!PyArg_ParseTuple(args, "n", &index))
			return nullptr;
		if (index < 0 || static_cast<size_t>(index) >= recipes.size())
		{
			PyErr_SetString(PyExc_IndexError, "cube recipe index");
			return nullptr;
		}
		const auto& r = recipes[index];
		return Py_BuildValue("(IIIIIIIIIIIIIII)", r.reward, r.rewardCount, unsigned(r.stackable),
			r.materials[0], r.counts[0], r.materials[1], r.counts[1],
			r.materials[2], r.counts[2], r.materials[3], r.counts[3],
			r.materials[4], r.counts[4], r.gold, unsigned(r.percent));
	}

	PyObject* MakeItem(PyObject*, PyObject* args)
	{
		unsigned index, count;
		if (!PyArg_ParseTuple(args, "II", &index, &count))
			return nullptr;
		if (index >= recipes.size() || count == 0 || count > 99)
			return PyErr_Format(PyExc_ValueError, "invalid cube recipe or quantity");
		return PyBool_FromLong(CPythonNetworkStream::Instance().SendCubeRenewal(index, static_cast<uint16_t>(count)));
	}

	PyObject* CloseCube(PyObject*, PyObject*)
	{
		recipes.clear();
		return PyBool_FromLong(CPythonNetworkStream::Instance().SendCubeRenewal(0, 0));
	}
}

bool CPythonNetworkStream::SendCubeRenewal(uint32_t index, uint16_t count)
{
	TPacketCGCubeRenewal packet{CG::CUBE_RENEWAL, sizeof(TPacketCGCubeRenewal), index, count};
	return Send(sizeof(packet), &packet);
}

bool CPythonNetworkStream::RecvCubeRenewal()
{
	TPacketGCCubeRenewal header{};
	if (!Recv(sizeof(header), &header) || header.length < sizeof(header))
		return false;
	const size_t bytes = header.length - sizeof(header);
	if (bytes % sizeof(TCubeRenewalRecipe))
		return false;
	std::vector<TCubeRenewalRecipe> incoming(bytes / sizeof(TCubeRenewalRecipe));
	if (bytes && !Recv(static_cast<int>(bytes), incoming.data()))
		return false;
	recipes.swap(incoming);
	PyCallClassMemberFunc(m_apoPhaseWnd[PHASE_WINDOW_GAME], "BINARY_CUBE_RENEWAL_LOADING", Py_BuildValue("()"));
	return true;
}

void initCubeRenewal()
{
	static PyMethodDef methods[] = {
		{"CountDates", CountDates, METH_NOARGS, nullptr},
		{"GetDates", GetDates, METH_VARARGS, nullptr},
		{"CubeRenewalMakeItem", MakeItem, METH_VARARGS, nullptr},
		{"CubeRenewalClose", CloseCube, METH_NOARGS, nullptr},
		{nullptr, nullptr, 0, nullptr}
	};
	Py_InitModule("cube_renewal", methods);
}
