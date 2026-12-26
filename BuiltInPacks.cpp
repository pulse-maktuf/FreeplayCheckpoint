#include "pch.h"
#include "BuiltInPacks.h"
#include <windows.h>

static std::string readResource(int id) {
	HMODULE plugin = nullptr;
	if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			reinterpret_cast<LPCSTR>(&readResource), &plugin)) {
		return "";
	}
	HRSRC found = FindResourceA(plugin, MAKEINTRESOURCEA(id), MAKEINTRESOURCEA(10)); // RCDATA
	HGLOBAL loaded = found ? LoadResource(plugin, found) : nullptr;
	const void* bytes = loaded ? LockResource(loaded) : nullptr;
	return bytes ? std::string(static_cast<const char*>(bytes), SizeofResource(plugin, found)) : "";
}

std::string builtInPack(size_t index) {
	return readResource(BuiltInPacks::FirstResource + static_cast<int>(index));
}

std::string personalPack() {
	return readResource(BuiltInPacks::PersonalResource);
}
