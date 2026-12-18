#include "TutorlumeNative.h"

#include "HAL/PlatformProcess.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"

FTutorlumeNative& FTutorlumeNative::Get()
{
	static FTutorlumeNative Instance;
	return Instance;
}

bool FTutorlumeNative::Load()
{
	if (Handle)
	{
		return true;
	}
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("TutorlumeTutorial"));
	if (!Plugin.IsValid())
	{
		return false;
	}
	const FString Path = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Binaries/ThirdParty/Win64/tutorlume_tutorial.dll"));
	Handle = FPlatformProcess::GetDllHandle(*Path);
	if (!Handle)
	{
		return false;
	}
	bool bAll = true;
#define TUTORLUME_BIND(Name) \
	Name = reinterpret_cast<decltype(Name)>(FPlatformProcess::GetDllExport(Handle, TEXT(#Name))); \
	bAll = bAll && Name != nullptr;
	TUTORLUME_BIND(rte_version)
	TUTORLUME_BIND(rte_create)
	TUTORLUME_BIND(rte_destroy)
	TUTORLUME_BIND(rte_last_error)
	TUTORLUME_BIND(rte_start)
	TUTORLUME_BIND(rte_restart)
	TUTORLUME_BIND(rte_post_event)
	TUTORLUME_BIND(rte_tick)
	TUTORLUME_BIND(rte_show_me)
	TUTORLUME_BIND(rte_do_it)
	TUTORLUME_BIND(rte_confirm_action)
	TUTORLUME_BIND(rte_skip)
	TUTORLUME_BIND(rte_save)
	TUTORLUME_BIND(rte_restore)
	TUTORLUME_BIND(rte_snapshot)
	TUTORLUME_BIND(rte_localize)
	TUTORLUME_BIND(rte_set_profile)
	TUTORLUME_BIND(rte_choose_locale)
#undef TUTORLUME_BIND
	if (!bAll)
	{
		Unload();
	}
	return bAll;
}

void FTutorlumeNative::Unload()
{
	if (Handle)
	{
		FPlatformProcess::FreeDllHandle(Handle);
		Handle = nullptr;
	}
}
