/* Drives the C ABI with a tiny fake editor written in plain C, then checks the tutorial completes. */
#include "tutorlume/tutorial/tutorlume_tutorial.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int created, selected, has_body, mass_set;

static const char* request(void* user, const char* req) {
    (void)user;
    if (getenv("RTE_TRACE")) printf("  host <- %s\n", req);
    if (strstr(req, "\"op\":\"capabilities\""))
        return "{\"selection.read\":\"native\",\"objects.inspect\":\"native\",\"ui.highlight\":\"native\",\"actions.execute\":\"native\",\"events.subscribe\":\"native\"}";
    if (strstr(req, "\"op\":\"resolve\"")) return created ? "{\"status\":\"found\",\"handle\":\"p1\",\"confidence\":1}" : "{\"status\":\"not_found\"}";
    if (strstr(req, "\"op\":\"selection\"")) return selected ? "{\"handle\":\"p1\"}" : "{\"handle\":\"\"}";
    if (strstr(req, "\"op\":\"has_component\"")) return has_body ? "{\"result\":true}" : "{\"result\":false}";
    if (strstr(req, "\"op\":\"get_property\"")) return mass_set ? "{\"found\":true,\"value\":2}" : "{\"found\":false}";
    if (strstr(req, "\"op\":\"execute\"")) {
        if (strstr(req, "editor.create_object")) created = 1;
        else if (strstr(req, "editor.select_object")) selected = 1;
        else if (strstr(req, "editor.add_component")) has_body = 1;
        else if (strstr(req, "editor.set_property")) mass_set = 1;
        else if (strstr(req, "editor.focus_element")) {}
        else return "{\"ok\":false,\"error\":\"unsupported\"}";
        return "{\"ok\":true,\"error\":\"\"}";
    }
    return "{}";
}

static int failures;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL %s\n", msg); ++failures; } else printf("ok   %s\n", msg); } while (0)

int main(int argc, char** argv) {
    if (argc < 2) { printf("usage: rte_c_abi_test <tutorial.json>\n"); return 2; }
    FILE* f = fopen(argv[1], "rb");
    if (!f) { printf("cannot open %s\n", argv[1]); return 2; }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char* text = (char*)malloc((size_t)size + 1);
    size_t got = fread(text, 1, (size_t)size, f);
    text[got] = 0;
    fclose(f);

    rte_host host;
    host.user = NULL;
    host.name = "c-test-host";
    host.request = request;

    CHECK(rte_create("{not json", &host) == NULL && strstr(rte_last_error(NULL), "definition.parse"), "a broken definition reports a diagnostic");
    rte_runtime* rt = rte_create(text, &host);
    free(text);
    CHECK(rt != NULL, "the example tutorial loads");
    if (!rt) return 1;
    CHECK(strcmp(rte_version(), "0.1.0") == 0, "version");
    CHECK(rte_set_profile(rt, "{\"level\":\"advanced\",\"showHints\":false}") == 1, "profile accepted");
    CHECK(rte_set_profile(rt, "{\"level\":\"expert\"}") == 0, "unknown level refused");
    CHECK(rte_localize(rt, "{\"schemaVersion\":\"1.0\",\"kind\":\"strings\",\"tutorialId\":\"first-object\",\"locale\":\"en-XA\",\"steps\":{\"create-object\":{\"title\":\"[XA] Create Player\"}}}") == 1, "strings applied");
    CHECK(rte_localize(rt, "{\"schemaVersion\":\"1.0\",\"kind\":\"strings\",\"tutorialId\":\"nope\",\"locale\":\"en-XA\"}") == 0, "strings of another tutorial refused");
    CHECK(strcmp(rte_choose_locale(rt, "en-XA", "[\"en\",\"en-XA\"]", "en"), "en-XA") == 0, "locale negotiation");
    CHECK(rte_start(rt) == 1, "start");
    CHECK(strstr(rte_tick(rt), "[XA] Create Player") != NULL, "tick returns the first step, localized");
    rte_restart(rt);
    rte_tick(rt);
    CHECK(rte_show_me(rt) == RTE_EXECUTED, "show me");
    for (int i = 0; i < 3; ++i) { CHECK(rte_do_it(rt) == RTE_EXECUTED, "do it for me"); rte_tick(rt); }
    CHECK(rte_do_it(rt) == RTE_NEEDS_CONFIRMATION, "modifying a property needs confirmation");
    CHECK(rte_confirm_action(rt, 1) == RTE_EXECUTED, "confirm");
    rte_tick(rt);
    CHECK(strstr(rte_snapshot(rt), "\"step\":\"finish\"") != NULL, "reaches the last step");
    CHECK(rte_post_event(rt, "{\"type\":\"step.confirm\"}") == 1, "post event");
    rte_tick(rt);
    CHECK(strstr(rte_snapshot(rt), "\"session\":\"completed\"") != NULL, "tutorial completes");
    rte_destroy(rt);
    printf(failures == 0 ? "c abi test passed\n" : "c abi test failed\n");
    return failures == 0 ? 0 : 1;
}
