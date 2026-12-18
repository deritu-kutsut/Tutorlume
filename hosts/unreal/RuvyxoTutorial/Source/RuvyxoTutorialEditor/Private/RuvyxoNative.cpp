#include "RuvyxoNative.h"

#include "HAL/PlatformProcess.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"

FRuvyxoNative& FRuvyxoNative::Get()
{
	static FRuvyxoNative Instance;
	return Instance;
}

bool FRuvyxoNative::Load()
{
	if (Handle)
	{
		return true;
	}
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("RuvyxoTutorial"));
	if (!Plugin.IsValid())
	{
		return false;
	}
	const FString Path = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Binaries/ThirdParty/Win64/ruvyxo_tutorial.dll"));
	Handle = FPlatformProcess::GetDllHandle(*Path);
	if (!Handle)
	{
		return false;
	}
	bool bAll = true;
#define RUVYXO_BIND(Name) \
	Name = reinterpret_cast<decltype(Name)>(FPlatformProcess::GetDllExport(Handle, TEXT(#Name))); \
	bAll = bAll && Name != nullptr;
	RUVYXO_BIND(rte_version)
	RUVYXO_BIND(rte_create)
	RUVYXO_BIND(rte_destroy)
	RUVYXO_BIND(rte_last_error)
	RUVYXO_BIND(rte_start)
	RUVYXO_BIND(rte_restart)
	RUVYXO_BIND(rte_post_event)
	RUVYXO_BIND(rte_tick)
	RUVYXO_BIND(rte_show_me)
	RUVYXO_BIND(rte_do_it)
	RUVYXO_BIND(rte_confirm_action)
	RUVYXO_BIND(rte_skip)
	RUVYXO_BIND(rte_save)
	RUVYXO_BIND(rte_restore)
	RUVYXO_BIND(rte_snapshot)
	RUVYXO_BIND(rte_localize)
	RUVYXO_BIND(rte_set_profile)
	RUVYXO_BIND(rte_choose_locale)
#undef RUVYXO_BIND
	if (!bAll)
	{
		Unload();
	}
	return bAll;
}

void FRuvyxoNative::Unload()
{
	if (Handle)
	{
		FPlatformProcess::FreeDllHandle(Handle);
		Handle = nullptr;
	}
}
