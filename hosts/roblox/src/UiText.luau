--!nocheck
-- Ruvyxo Tutorial Engine - Roblox host. Panel labels: English built in, other languages from ui tables (kind "ui").
local UiText = {}
UiText.__index = UiText

UiText.DEFAULTS = {
	stepOf = "Step {0} of {1}",
	showMe = "Show me",
	doItForMe = "Do it for me",
	confirmStep = "Confirm step",
	skip = "Skip",
	restart = "Restart",
	allTutorials = "All tutorials",
	start = "Start",
	chooseTutorial = "Choose a tutorial",
	openFile = "Open file…",
	noTutorials = "No *.tutorial.json found",
	pickAndStart = "Pick a tutorial and press Start.",
	fileUnreadable = "The tutorial file could not be read.",
	invalidTutorial = "The tutorial is not valid:",
	language = "Language",
	level = "Level",
	hints = "Hints",
	languageAuto = "Auto",
	languageDefault = "Tutorial's own text",
	beginner = "Beginner",
	intermediate = "Intermediate",
	advanced = "Advanced",
	completedTitle = "Tutorial completed!",
	completedBody = "Nice work. You can restart it or pick another tutorial.",
	tutorialStopped = "The tutorial stopped.",
	confirmAction = "This action changes your place (you can undo it with Ctrl+Z). Let the tutorial do it?",
	confirmYes = "Yes, do it",
	confirmNo = "No",
	actionFailed = "The automatic action failed. Do this step by hand.",
	handOnly = "This step has to be done by hand.",
	lookAt = "Look at: {0}",
	windowExplorer = "the Explorer window",
	windowProperties = "the Properties window",
	windowOutput = "the Output window",
	commandsHelp = "Commands: [s]how me  [d]o it for me  [c]onfirm step  s[k]ip  [q]uit. Press Enter to refresh.",
	terminalStep = "Step {0}/{1}: {2}",
	terminalConfirm = "Run '{0}' for you? It changes your project.",
	terminalCompleted = "Tutorial completed!",
	terminalStopped = "Tutorial stopped: {0}",
	terminalYesNo = "[y/N]",
}

-- strings: optional { key = text } overriding the defaults.
function UiText.new(strings)
	return setmetatable({ strings = strings or {} }, UiText)
end

-- t:get("stepOf", 2, 5) -> "Step 2 of 5"; {0}, {1}... are replaced by the extra arguments.
function UiText:get(key, ...)
	local text = self.strings[key] or UiText.DEFAULTS[key] or key
	local args = { ... }
	return (string.gsub(text, "{(%d+)}", function(i) return tostring(args[tonumber(i) + 1] or "") end))
end

return UiText
