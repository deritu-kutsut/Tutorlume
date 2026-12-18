/* Ruvyxo Tutorial Engine - C ABI. Lets any host (C#, Luau bridges, C++ engines) drive the C++ core.
 *
 * All strings are UTF-8 JSON. Strings returned by the core stay valid until the next call on the same handle.
 * The host implements one callback, `request`, that answers JSON requests about the editor (see docs/CORE_CONTRACTS.md). */
#ifndef RUVYXO_TUTORIAL_H
#define RUVYXO_TUTORIAL_H

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32) && defined(RTE_SHARED)
#  ifdef RTE_BUILDING
#    define RTE_API __declspec(dllexport)
#  else
#    define RTE_API __declspec(dllimport)
#  endif
#else
#  define RTE_API
#endif

typedef struct rte_runtime rte_runtime;

typedef struct rte_host {
    void* user;
    const char* name;
    /* Receives a JSON request and returns a JSON answer owned by the host (valid until the next request).
     *   {"op":"capabilities"}                                -> {"selection.read":"native", ...}
     *   {"op":"resolve","object":{"name","objectType"}}      -> {"status":"found|not_found|ambiguous|unavailable|unsupported","handle":"..","confidence":1}
     *   {"op":"selection"}                                   -> {"handle":".."}
     *   {"op":"has_component","handle":"..","component":".."} -> {"result":true}
     *   {"op":"get_property","handle","component","property"} -> {"found":true,"value":..}
     *   {"op":"execute","action":"editor.add_component","args":{..}} -> {"ok":true,"error":""} */
    const char* (*request)(void* user, const char* request_json);
} rte_host;

/* Outcome codes returned by rte_show_me, rte_do_it and rte_confirm_action. */
enum { RTE_EXECUTED = 0, RTE_NEEDS_CONFIRMATION = 1, RTE_DENIED = 2, RTE_FAILED = 3, RTE_UNSUPPORTED = 4 };

RTE_API const char* rte_version(void);

/* Returns NULL on failure; rte_last_error(NULL) then describes why (JSON array of diagnostics). */
RTE_API rte_runtime* rte_create(const char* tutorial_json, const rte_host* host);
RTE_API void rte_destroy(rte_runtime* runtime);
RTE_API const char* rte_last_error(rte_runtime* runtime_or_null);

RTE_API int rte_start(rte_runtime* runtime);
RTE_API void rte_restart(rte_runtime* runtime);
RTE_API int rte_post_event(rte_runtime* runtime, const char* event_json); /* {"type":"..","payload":{..}} */
RTE_API const char* rte_tick(rte_runtime* runtime);                       /* JSON array of UI commands */
RTE_API int rte_show_me(rte_runtime* runtime);
RTE_API int rte_do_it(rte_runtime* runtime);
RTE_API int rte_confirm_action(rte_runtime* runtime, int accept);
RTE_API void rte_skip(rte_runtime* runtime);
RTE_API const char* rte_save(rte_runtime* runtime);
RTE_API int rte_restore(rte_runtime* runtime, const char* state_json);
RTE_API const char* rte_snapshot(rte_runtime* runtime);
RTE_API const char* rte_diagnostics(rte_runtime* runtime);

/* Localization and learner profile (M9). Call before rte_start; both may also be called later.
 * rte_localize: applies a string table (kind "strings"); returns 1 when applied, 0 otherwise (see rte_diagnostics).
 * rte_set_profile: {"level":"beginner|intermediate|advanced","showHints":true}; returns 1 when valid.
 * rte_choose_locale: picks the best of a JSON array of available locales for `requested`; returns the fallback if none fit. */
RTE_API int rte_localize(rte_runtime* runtime, const char* strings_json);
RTE_API int rte_set_profile(rte_runtime* runtime, const char* profile_json);
RTE_API const char* rte_choose_locale(rte_runtime* runtime, const char* requested, const char* available_json, const char* fallback);

#ifdef __cplusplus
}
#endif
#endif
