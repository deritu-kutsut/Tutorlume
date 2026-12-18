// Ruvyxo Tutorial Engine - localization: string tables that overlay a tutorial's texts.
//
// A string table is a JSON document next to the tutorial:
//   { "schemaVersion": "1.0", "kind": "strings", "tutorialId": "first-object", "locale": "es-MX",
//     "title": "...", "description": "...",
//     "messages": { "manualFallback": "...", "manualOnly": "...", "actionCancelled": "...", "actionFailed": "...", "endlessLoop": "..." },
//     "steps": { "<step id>": { "title": "...", "description": "...", "hint": "..." } } }
// Ids, goals, actions and branches are never localized, so every language runs the same tutorial.
#pragma once

#include "model.hpp"

#include <string>
#include <vector>

namespace ruvyxo::tutorial {

// Overlays the table onto the tutorial. Texts missing from the table keep their current value.
// Errors: l10n.wrong_document, l10n.wrong_tutorial, l10n.wrong_type. Warning: l10n.unknown_step.
// Info (once per step): l10n.untranslated_step. Returns false when nothing was applied.
bool applyStrings(Tutorial& tutorial, const json::Value& strings, Diagnostics& diagnostics);

// Picks the best locale: exact match, then the same language ("es-MX" -> "es"), then any regional variant
// of the language ("es" -> "es-ES"), then `fallback`. Comparison ignores case and treats '_' as '-'.
std::string chooseLocale(const std::string& requested, const std::vector<std::string>& available, const std::string& fallback);

} // namespace ruvyxo::tutorial
