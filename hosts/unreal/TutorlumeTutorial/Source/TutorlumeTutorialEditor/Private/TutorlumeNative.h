// Tutorlume - Unreal host. Dynamic binding of the core's C ABI (tutorlume_tutorial.h).
// The core lives in its own DLL with a static CRT, so it never mixes with the engine's runtime.
#pragma once

#include "CoreMinimal.h"

struct FTutorlumeNativeHost
{
	void* User = nullptr;
	const char* Name = nullptr;
	const char* (*Request)(void* User, const char* RequestJson) = nullptr;
};

class FTutorlumeNative
{
public:
	static FTutorlumeNative& Get();

	bool Load();
	void Unload();
	bool IsLoaded() const { return Handle != nullptr; }

	const char* (*rte_version)() = nullptr;
	void* (*rte_create)(const char*, const FTutorlumeNativeHost*) = nullptr;
	void (*rte_destroy)(void*) = nullptr;
	const char* (*rte_last_error)(void*) = nullptr;
	int (*rte_start)(void*) = nullptr;
	void (*rte_restart)(void*) = nullptr;
	int (*rte_post_event)(void*, const char*) = nullptr;
	const char* (*rte_tick)(void*) = nullptr;
	int (*rte_show_me)(void*) = nullptr;
	int (*rte_do_it)(void*) = nullptr;
	int (*rte_confirm_action)(void*, int) = nullptr;
	void (*rte_skip)(void*) = nullptr;
	const char* (*rte_save)(void*) = nullptr;
	int (*rte_restore)(void*, const char*) = nullptr;
	const char* (*rte_snapshot)(void*) = nullptr;
	int (*rte_localize)(void*, const char*) = nullptr;
	int (*rte_set_profile)(void*, const char*) = nullptr;
	const char* (*rte_choose_locale)(void*, const char*, const char*, const char*) = nullptr;

private:
	void* Handle = nullptr;
};
